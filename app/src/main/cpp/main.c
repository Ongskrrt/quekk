/* Android entry (NativeActivity + native_app_glue). All UI/logic is C (ui/, core/).
 * Not compiled in the authoring sandbox: no Android NDK was available (syntax-checked against stub headers only). */
#include <android_native_app_glue.h>
#include <android/configuration.h>
#include <android/log.h>
#include <android/keycodes.h>
#include <jni.h>
#include <pthread.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <stdio.h>
#include "../../../../ui/app.h"
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "Quell", __VA_ARGS__)
static struct android_app *g_app;
static int g_dirty = 1, g_ready = 0, g_fwd = 0;   /* g_fwd: current touch sequence belongs to the native EditText */
static uint32_t *g_fb; static int g_fbn;

/* ---------- Java -> C events (arrive on the UI thread; queued, applied on the render thread) ---------- */
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static char g_in_text[1100]; static int g_in_text_pending, g_in_done_pending, g_kb_px, g_kb_pending;
static ALooper *g_looper;
static void wake(void) { if (g_looper) ALooper_wake(g_looper); }
JNIEXPORT void JNICALL Java_com_quell_app_MainActivity_nativeText(JNIEnv *env, jclass c, jbyteArray a) {
    (void)c; jsize n = (*env)->GetArrayLength(env, a); if (n > 1024) n = 1024;
    pthread_mutex_lock(&g_mu); (*env)->GetByteArrayRegion(env, a, 0, n, (jbyte *)g_in_text); g_in_text[n] = 0; g_in_text_pending = 1; pthread_mutex_unlock(&g_mu); wake();
}
JNIEXPORT void JNICALL Java_com_quell_app_MainActivity_nativeDone(JNIEnv *env, jclass c) {
    (void)env; (void)c; pthread_mutex_lock(&g_mu); g_in_done_pending = 1; pthread_mutex_unlock(&g_mu); wake();
}
JNIEXPORT void JNICALL Java_com_quell_app_MainActivity_nativeKeyboard(JNIEnv *env, jclass c, jint px) {
    (void)env; (void)c; pthread_mutex_lock(&g_mu); g_kb_px = (int)px; g_kb_pending = 1; pthread_mutex_unlock(&g_mu); wake();
}
static void drain_java_events(void) {
    char text[1100]; int t, d, k, kpx;
    pthread_mutex_lock(&g_mu); t = g_in_text_pending; d = g_in_done_pending; k = g_kb_pending; kpx = g_kb_px;
    if (t) { memcpy(text, g_in_text, sizeof text); }
    g_in_text_pending = g_in_done_pending = g_kb_pending = 0; pthread_mutex_unlock(&g_mu);
    if (t) { app_text_changed(text); g_dirty = 1; }
    if (k) { app_keyboard_height(kpx); g_dirty = 1; }
    if (d) { app_input_done(); g_dirty = 1; }
}

/* ---------- C -> Java ---------- */
static JNIEnv *attach(void) { JNIEnv *e; (*g_app->activity->vm)->AttachCurrentThread(g_app->activity->vm, &e, NULL); return e; }
static jmethodID method(JNIEnv *env, const char *name, const char *sig) {
    return (*env)->GetMethodID(env, (*env)->GetObjectClass(env, g_app->activity->clazz), name, sig);
}
static void clear_exc(JNIEnv *env) { if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionDescribe(env); (*env)->ExceptionClear(env); } }
static jbyteArray bytes(JNIEnv *env, const char *s) {
    jsize n = (jsize)strlen(s); jbyteArray a = (*env)->NewByteArray(env, n); if (a) (*env)->SetByteArrayRegion(env, a, 0, n, (const jbyte *)s); return a;
}
/* Exact-URL open via the Java bridge (ACTION_VIEW). 0 = launched. */
static int open_url(const char *url) {
    JNIEnv *env = attach(); jobject act = g_app->activity->clazz;
    jmethodID m = method(env, "openUrl", "(Ljava/lang/String;)Z");
    jstring js = (*env)->NewStringUTF(env, url); jboolean ok = (*env)->CallBooleanMethod(env, act, m, js);
    (*env)->DeleteLocalRef(env, js); if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); ok = 0; }
    return ok ? 0 : -1;
}
static int clipboard(char *buf, int n) {
    JNIEnv *env = attach(); jobject act = g_app->activity->clazz;
    jmethodID m = method(env, "clipboardText", "()Ljava/lang/String;");
    jstring js = (jstring)(*env)->CallObjectMethod(env, act, m);
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); return -1; }
    if (!js) return -1;
    const char *c = (*env)->GetStringUTFChars(env, js, NULL); snprintf(buf, (size_t)n, "%s", c); int len = (int)strlen(buf);
    (*env)->ReleaseStringUTFChars(env, js, c); (*env)->DeleteLocalRef(env, js); return len;
}
static void input_begin(const char *text, const char *hint, int kind, int multi, float tpx, float padx, float pady, float rad) {
    JNIEnv *env = attach(); static jmethodID m;
    if (!m) m = method(env, "inputBegin", "([BLjava/lang/String;IZFFFF)V");
    jbyteArray t = bytes(env, text); jstring h = (*env)->NewStringUTF(env, hint);
    jvalue a[8]; memset(a, 0, sizeof a);
    a[0].l = t; a[1].l = h; a[2].i = (jint)kind; a[3].z = (jboolean)(multi ? 1 : 0);
    a[4].f = (jfloat)tpx; a[5].f = (jfloat)padx; a[6].f = (jfloat)pady; a[7].f = (jfloat)rad;
    (*env)->CallVoidMethodA(env, g_app->activity->clazz, m, a);
    (*env)->DeleteLocalRef(env, t); (*env)->DeleteLocalRef(env, h); clear_exc(env);
}
static void input_rect(int x, int y, int w, int h, int vis) {
    JNIEnv *env = attach(); static jmethodID m; if (!m) m = method(env, "inputRect", "(IIIIZ)V");
    (*env)->CallVoidMethod(env, g_app->activity->clazz, m, (jint)x, (jint)y, (jint)w, (jint)h, (jboolean)(vis ? 1 : 0)); clear_exc(env);
}
static void input_text(const char *text) {
    JNIEnv *env = attach(); static jmethodID m; if (!m) m = method(env, "inputText", "([B)V");
    jbyteArray t = bytes(env, text); (*env)->CallVoidMethod(env, g_app->activity->clazz, m, t); (*env)->DeleteLocalRef(env, t); clear_exc(env);
}
static void input_end(void) {
    JNIEnv *env = attach(); static jmethodID m; if (!m) m = method(env, "inputEnd", "()V");
    (*env)->CallVoidMethod(env, g_app->activity->clazz, m); clear_exc(env);
}
static void forward_touch(int action, float x, float y, long down_ms, long when_ms) {
    JNIEnv *env = attach(); static jmethodID m; if (!m) m = method(env, "forwardTouch", "(IFFJJ)V");
    jvalue a[5]; memset(a, 0, sizeof a);
    a[0].i = (jint)action; a[1].f = (jfloat)x; a[2].f = (jfloat)y;
    a[3].j = (jlong)down_ms; a[4].j = (jlong)when_ms;
    (*env)->CallVoidMethodA(env, g_app->activity->clazz, m, a); clear_exc(env);
}

/* ---------- rendering ---------- */
static long now_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (long)(ts.tv_sec * 1000L + ts.tv_nsec / 1000000L); }
static void render(void) {
    ANativeWindow *w = g_app->window; if (!w || !g_ready) return;
    ANativeWindow_Buffer b; if (ANativeWindow_lock(w, &b, NULL) != 0) return;
    int W = b.width, H = b.height; if (W * H > g_fbn) { free(g_fb); g_fb = malloc((size_t)W * H * 4); g_fbn = g_fb ? W * H : 0; }
    if (g_fb) {
        float dpi = (float)AConfiguration_getDensity(g_app->config); float scale = (dpi > 0 && dpi < 1000 ? dpi : 320) / 160.0f;
        app_resize(W, H, scale); app_draw(g_fb);          /* renders in RGBA_8888 byte order (QUELL_ABGR) */
        if (b.stride == W) memcpy(b.bits, g_fb, (size_t)W * H * 4);
        else for (int y = 0; y < H; y++) memcpy((uint32_t *)b.bits + (size_t)y * b.stride, g_fb + (size_t)y * W, (size_t)W * 4);
    }
    ANativeWindow_unlockAndPost(w);
}
static int32_t on_input(struct android_app *app, AInputEvent *ev) {
    (void)app;
    if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_MOTION) {
        int a = AMotionEvent_getAction(ev) & AMOTION_EVENT_ACTION_MASK; float x = AMotionEvent_getX(ev, 0), y = AMotionEvent_getY(ev, 0);
        long t = (long)(AMotionEvent_getEventTime(ev) / 1000000LL), down = (long)(AMotionEvent_getDownTime(ev) / 1000000LL);
        if (a == AMOTION_EVENT_ACTION_DOWN) g_fwd = app_hit_input(x, y);
        if (g_fwd) {   /* NativeActivity owns the input queue, so hand touches on the text box to the real EditText (cursor, long-press Paste) */
            forward_touch(a, x, y, down, t);
            if (a == AMOTION_EVENT_ACTION_UP || a == AMOTION_EVENT_ACTION_CANCEL) g_fwd = 0;
            return 1;
        }
        if (a == AMOTION_EVENT_ACTION_DOWN) app_touch_ex(0, x, y, t); else if (a == AMOTION_EVENT_ACTION_MOVE) app_touch_ex(1, x, y, t);
        else if (a == AMOTION_EVENT_ACTION_UP) app_touch_ex(2, x, y, t); else if (a == AMOTION_EVENT_ACTION_CANCEL) app_touch_ex(1, x, y, t);
        g_dirty = 1; return 1;
    }
    if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_KEY && AKeyEvent_getKeyCode(ev) == AKEYCODE_BACK) {
        if (AKeyEvent_getAction(ev) == AKEY_EVENT_ACTION_UP && app_back()) g_dirty = 1;
        else if (AKeyEvent_getAction(ev) == AKEY_EVENT_ACTION_UP) return 0;   /* at Home: let the system leave the app */
        return 1;
    }
    return 0;
}
static void on_cmd(struct android_app *app, int32_t cmd) {
    switch (cmd) {
    case APP_CMD_INIT_WINDOW: ANativeWindow_setBuffersGeometry(app->window, 0, 0, WINDOW_FORMAT_RGBA_8888); g_ready = 1; g_dirty = 1; break;
    case APP_CMD_TERM_WINDOW: g_ready = 0; break;
    case APP_CMD_WINDOW_RESIZED: case APP_CMD_WINDOW_REDRAW_NEEDED: case APP_CMD_CONTENT_RECT_CHANGED:
    case APP_CMD_RESUME: case APP_CMD_GAINED_FOCUS: g_dirty = 1; break;   /* returning from the browser: state is intact */
    case APP_CMD_PAUSE: case APP_CMD_SAVE_STATE: app_save(); break;
    }
}
void android_main(struct android_app *app) {
    g_app = app; g_looper = app->looper; app->onAppCmd = on_cmd; app->onInputEvent = on_input;
    char path[600]; snprintf(path, sizeof path, "%s/quell.db.txt", app->activity->internalDataPath);   /* app-private storage */
    Platform pf = {0}; pf.open_url = open_url; pf.clipboard = clipboard; pf.input_begin = input_begin; pf.input_rect = input_rect; pf.input_text = input_text; pf.input_end = input_end;
    if (app_init(path, pf, (long)time(NULL)) != 0) LOG("app_init failed");
    for (;;) {
        /* Sleep until something happens. Only wake on a timer while a session/toast is showing; never spin when idle. */
        int timeout = (g_dirty || app_animating()) ? 0 : (app_needs_timer() ? 250 : -1);
        int ev; struct android_poll_source *src;
        while (ALooper_pollAll(timeout, NULL, &ev, (void **)&src) >= 0) {
            if (src) src->process(app, src);
            if (app->destroyRequested) { app_shutdown(); return; }
            timeout = 0;                                  /* drain whatever else is queued, then go draw */
        }
        drain_java_events();
        if (app_tick((long)time(NULL))) g_dirty = 1;       /* clock tick / toast expiry */
        if (app_animating() && app_frame(now_ms())) g_dirty = 1;   /* scroll fling */
        if (g_dirty) { g_dirty = 0; render(); }            /* lock/post blocks to vsync, so this is paced at the display rate */
    }
}

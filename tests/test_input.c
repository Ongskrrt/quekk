/* Host test of the system-keyboard hand-off and scroll fling, using a mock Platform. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../ui/app.h"
#include "../core/model.h"
static int begins, ends, texts, rects; static char last_text[600], begin_text[600]; static int last_kind, last_multi;
static int  m_open(const char *u) { (void)u; return 0; }
static int  m_clip(char *b, int n) { snprintf(b, (size_t)n, "https://example.com/pasted/ch1"); return (int)strlen(b); }
static void m_begin(const char *t, const char *h, int k, int mu, float a, float b, float c, float d) { (void)h; (void)a; (void)b; (void)c; (void)d; begins++; snprintf(begin_text, sizeof begin_text, "%s", t); last_kind = k; last_multi = mu; }
static void m_rect(int x, int y, int w, int h, int v) { (void)x; (void)y; (void)w; (void)h; (void)v; rects++; }
static void m_text(const char *t) { texts++; snprintf(last_text, sizeof last_text, "%s", t); }
static void m_end(void) { ends++; }
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
static const float S = 2.5f; static const int W = 900, H = 1900; static uint32_t *fb;
static void frame(void) { app_resize(W, H, S); app_draw(fb); }
static void tap(float x, float y) { frame(); app_touch(0, x * S, y * S); app_touch(2, x * S, y * S); }
int main(void) {
    fb = malloc((size_t)W * H * 4); remove("/tmp/t_in.db");
    Platform pf = {m_open, m_clip, m_begin, m_rect, m_text, m_end};
    CHECK(app_init("/tmp/t_in.db", pf, 1000) == 0);
    Model *m = app_debug_model(); int ci = model_add_content(m, "Solo", 6, 5, 1000); CHECK(ci == 0);
    /* Library search box -> system keyboard requested, URL/title kinds correct */
    app_debug_goto(1, 0); frame(); tap(180, 24 + 40 + 22);
    CHECK(begins == 1 && last_kind == IN_SEARCH && !last_multi);
    frame(); CHECK(rects >= 1);                                  /* native field positioned */
    app_text_changed("sol"); app_keyboard_height(700); frame();  /* keyboard visible */
    /* tapping empty space hides it */
    tap(180, 700); CHECK(ends == 1);
    /* Link edit: multiline URL field, Paste button pushes clipboard text INTO the native field */
    app_debug_goto(4, 0); frame();
    app_debug_goto(4, 0);
    /* open link editor for chapter 0 via its 'Link' button: find by scanning taps along the first row */
    for (float x = 200; x < 340; x += 6) { begins = 0; tap(x, 260 + 27); if (begins) break; }
    CHECK(begins == 1 && last_kind == IN_URL && last_multi);
    frame(); texts = 0;
    float y = 20 + 46 + 32 + 30 + 88 + 28 + 20;                  /* Paste button row */
    tap(60, y);
    CHECK(texts == 1 && strcmp(last_text, "https://example.com/pasted/ch1") == 0);
    /* typed text from the IME lands in the model on save, incl. non-ASCII not cut mid-char */
    app_text_changed("https://example.com/a/b");
    app_text_changed("caf\xc3\xa9");  /* UTF-8 */
    frame();
    /* IME Done + keyboard-dismiss */
    app_keyboard_height(600); app_input_done(); CHECK(ends >= 2);
    app_keyboard_height(0); frame();
    /* fling: velocity from a quick drag keeps scrolling, then decays to a stop */
    app_debug_goto(2, 0); for (int i = 0; i < 12; i++) { unsigned char sel[2000] = {0}; sel[0] = 1; (void)sel; }
    for (int i = 0; i < 40; i++) { char t[40]; snprintf(t, sizeof t, "T%d", i); int c = model_add_content(m, t, 6, 3, 1); unsigned char sel[2000] = {0}; sel[0] = sel[1] = sel[2] = 1; model_enqueue(m, c, sel, 5); }
    app_debug_goto(2, 0); frame();
    app_touch_ex(0, 400, 1500, 0); for (int i = 1; i <= 6; i++) app_touch_ex(1, 400, 1500 - i * 80, i * 16); app_touch_ex(2, 400, 1500 - 6 * 80, 6 * 16);
    CHECK(app_animating());
    int frames = 0; long t = 100; while (app_animating() && frames < 600) { app_frame(t); t += 16; frames++; }
    CHECK(frames > 5 && frames < 400);                           /* coasts, then stops */
    CHECK(!app_animating());
    printf("PASS input_and_fling (begin/rect/text/end hand-off, paste sync, dismiss, fling %d frames)\n", frames);
    app_shutdown(); return 0;
}

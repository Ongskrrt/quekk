/* Quell UI: immediate-mode screens drawn with gfx.c, driven by touch events.
 * Single instance (file-static state). Platform glue supplies URL opening, clipboard, time and
 * the SYSTEM text input (a native EditText overlay: real phone keyboard, paste, suggestions). */
#ifndef QUELL_APP_H
#define QUELL_APP_H
#include <stdint.h>
typedef struct {
    int  (*open_url)(const char *url);          /* 0 ok. Exact URL, via ACTION_VIEW on Android */
    int  (*clipboard)(char *buf, int n);        /* copies clipboard text, returns length or -1 */
    /* System keyboard. All optional (NULL on host tools). Sizes/rects are device pixels. */
    void (*input_begin)(const char *text, const char *hint, int kind, int multiline,
                        float text_px, float pad_x_px, float pad_y_px, float radius_px);
    void (*input_rect)(int x, int y, int w, int h, int visible);   /* where the native field sits */
    void (*input_text)(const char *text);       /* app changed the text (Paste/Clear buttons) */
    void (*input_end)(void);                    /* hide keyboard + field */
} Platform;
enum { IN_TEXT = 0, IN_SEARCH = 1, IN_URL = 2, IN_SELECT = 3 };
int  app_init(const char *data_path, Platform pf, long now);   /* 0 ok */
void app_shutdown(void);
void app_resize(int w, int h, float scale);
void app_touch(int action, float x, float y);   /* 0 down, 1 move, 2 up (pixels) */
void app_touch_ex(int action, float x, float y, long t_ms);   /* same, with event time for fling velocity */
int  app_back(void);                             /* 1 if consumed */
int  app_tick(long now);                         /* ~4x/s while running; returns 1 if a redraw is needed */
int  app_frame(long ms);                         /* per-frame while app_animating(); returns 1 if redraw needed */
int  app_animating(void);                        /* 1 while a scroll fling needs per-frame redraws */
int  app_needs_timer(void);                      /* 1 while a session/toast needs a ~250 ms wakeup */
void app_draw(uint32_t *px);                     /* renders one frame (w*h pixels) */
void app_save(void);
/* system keyboard -> app (call on the main loop thread) */
void app_text_changed(const char *utf8);         /* text of the focused field changed */
void app_input_done(void);                       /* IME "Done" pressed */
int  app_hit_input(float px, float py);          /* 1 if a touch (px) lands on the visible native text field */
void app_keyboard_height(int px);                /* >0 = keyboard visible, 0 = hidden (window itself is resized by the system) */
/* test/screenshot helpers */
void app_debug_goto(int screen, int arg);
void *app_debug_model(void);   /* host tools only */
#endif

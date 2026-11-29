/* Host screenshot tool: renders screens to PPM. Seeds a throwaway library (host only, never shipped). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../ui/app.h"
#include "../core/model.h"
static int fake_open(const char *u) { printf("OPEN %s\n", u); return 0; }
static int fake_clip(char *b, int n) { const char *t = "https://reader.example/solo/ch1\nhttps://reader.example/solo/ch2\nhttps://reader.example/solo/ch3\nnot-a-link\nhttps://reader.example/solo/ch5\n"; strncpy(b, t, (size_t)n - 1); b[n - 1] = 0; return (int)strlen(b); }
static const float S = 2.5f; static const int W = 900, H = 1900;
static uint32_t *g_fb;
static void redraw(void) { if (!g_fb) g_fb = malloc((size_t)W * H * 4); app_resize(W, H, S); app_draw(g_fb); }
static void dump(const char *name) {
    static uint32_t *fb; free(fb); fb = malloc((size_t)W * H * 4); app_resize(W, H, S); app_draw(fb);
    char p[128]; snprintf(p, sizeof p, "/tmp/shots/%s.ppm", name); FILE *f = fopen(p, "wb"); fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) { unsigned char c[3] = {(fb[i] >> 16) & 255, (fb[i] >> 8) & 255, fb[i] & 255}; fwrite(c, 1, 3, f); } fclose(f);
}
static void redraw(void);
static void tap(float x, float y) { redraw(); app_touch(0, x * S, y * S); app_touch(2, x * S, y * S); }
int main(void) {
    system("mkdir -p /tmp/shots"); remove("/tmp/shots/q.db");
    app_init("/tmp/shots/q.db", (Platform){fake_open, fake_clip}, 1000);
    dump("00_home_empty"); app_debug_goto(1, 0); dump("01_library_empty");
    tap(360 - 16 - 27, H / S - 60 - 72 + 27);           /* FAB -> Add screen, keyboard open */
    app_text_changed("test"); dump("02_add_typing");   /* system keyboard delivers text */
    Model *m = app_debug_model();
    app_input_done();                                    /* IME Done */
    tap(180, H / S - 70 + 24); dump("03_after_create");   /* Create -> detail */
    printf("contents after UI create: %d title=%s\n", m->n, m->n ? m->c[0].title : "-");
    /* seed more titles directly */
    int a = model_add_content(m, "Solo Leveling", 6, 24, 1100), b = model_add_content(m, "Dune", 0, 40, 1200), c = model_add_content(m, "Frieren", 4, 28, 1300);
    (void)b; for (int i = 0; i < 6; i++) { char u[64]; snprintf(u, sizeof u, "https://reader.example/solo/ch%d", i + 1); model_set_url(m, a, i, u); }
    for (int i = 0; i < 4; i++) { char u[64]; snprintf(u, sizeof u, "https://watch.example/frieren/%d", i + 1); model_set_url(m, c, i, u); }
    unsigned char sel[2000] = {0}; for (int i = 0; i < 6; i++) sel[i] = 1; model_enqueue(m, a, sel, 1500);
    memset(sel, 0, sizeof sel); for (int i = 0; i < 3; i++) sel[i] = 1; model_enqueue(m, c, sel, 1501);
    long q0 = queue_at(&m->q, 0)->id, q1 = queue_at(&m->q, 6)->id;
    model_queue_open(m, q0, 1600); model_queue_bump(m, q0, 40); model_queue_open(m, q1, 1700); model_queue_bump(m, q1, 70); model_queue_pause(m, q1);
    m->c[a].ch[0].done = 0; model_toggle_done(m, a, 5, 0);
    app_debug_goto(0, 0); dump("04_home"); app_debug_goto(1, 0); dump("05_library"); app_debug_goto(2, 0); dump("06_queue");
    int before = (int)queue_size(&m->q);
    app_debug_goto(4, a); tap(85, 176);                                  /* None */
    for (int r = 6; r < 9; r++) tap(40, 260 + 62 * r + 27 - 0);        /* rows 7-9 are off-screen on purpose? use 1-3 below */
    app_debug_goto(4, a);
    for (int r = 0; r < 3; r++) tap(40, 260 + 62 * r + 27);
    dump("07_detail_selected");
    tap(180, 663); printf("queue %d -> %d (rows 1-3 were already queued => dupes skipped, expect +0)\n", before, (int)queue_size(&m->q));
    app_debug_goto(4, a); tap(85, 176); for (int r = 6; r < 8; r++) { (void)r; }
    tap(150, 176); /* tap Paste links with nothing selected => maps over all */
    app_debug_goto(4, a); tap(40, 260 + 0 * 62 + 27); tap(40, 260 + 62 + 27); tap(40, 260 + 124 + 27); tap(40, 260 + 186 + 27); tap(40, 260 + 248 + 27);
    tap(150, 178); dump("09_bulk");
    tap(300, 20 + 46 + 32 + 22 + 44 + 4 * 62 + 6 + 23 + 0); printf("(save blocked: invalid link present)\n");
    app_debug_goto(3, 0); app_tick(2000); dump("10_session_idle");
    tap(180, 479); app_tick(2000 + 300); dump("11_session_running");
    app_tick(2000 + 1805); dump("12_session_limit");
    tap(300 + 0, 20); printf("lib items: %d, queue: %zu\n", m->n, queue_size(&m->q));
    app_save(); app_shutdown(); return 0;
}

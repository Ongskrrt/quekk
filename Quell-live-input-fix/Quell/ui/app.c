#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <strings.h>
#include "gfx.h"
#include "../core/model.h"
#include "../core/progress.h"

/* palette */
#define C_BG RGB(15, 18, 32)
#define C_SURF RGB(27, 31, 51)
#define C_SURF2 RGB(40, 46, 74)
#define C_BTN RGB(58, 66, 104)
#define C_TEXT RGB(242, 243, 248)
#define C_MUTE RGB(154, 160, 188)
#define C_ACC RGB(124, 92, 255)
#define C_CORAL RGB(255, 122, 89)
#define C_OK RGB(61, 214, 140)
#define C_WARN RGB(255, 200, 87)
#define C_BAD RGB(255, 93, 108)
#define PAD 16.0f
#define TABH 60.0f

enum { SC_HOME, SC_LIB, SC_QUEUE, SC_SESS, SC_DETAIL, SC_ADD, SC_LINK, SC_BULK };
enum { A_NONE, A_TAB, A_DETAIL, A_BACK, A_FOCUS, A_FILTER, A_SORT, A_ADD,
       A_ADD_TYPE, A_ADD_N, A_CREATE, A_SEL, A_SEL_ALL, A_SEL_NONE, A_SEL_RANGE, A_ENQ, A_OPEN_CH, A_EDIT_LINK,
       A_LINK_PASTE, A_LINK_CLEAR, A_LINK_SAVE, A_LINK_TEST, A_BULK, A_BULK_SWAP, A_BULK_SAVE, A_DONE_TOGGLE,
       A_QOPEN, A_QPAUSE, A_QBUMP, A_QDONE, A_QREM, A_QCLEAR_ASK, A_PRESET, A_CUSTOM, A_S_START, A_S_PAUSE, A_S_STOP,
       A_YES, A_NO, A_DEL_ASK, A_NOOP };
typedef struct { float x, y, w, h, c0, c1; int act, arg; } Hit;

static struct {
    Gfx g; int W_px, H_px; float W, H;       /* W,H in dp */
    Model m; Platform pf; char path[600]; long now;
    int scr, tab, ci, chi; float scroll[8], maxscroll;
    Hit hits[900]; int nh; float c0, c1;
    /* text input */
    char tb[4][512]; int tcap[4]; int kt, kb_on; char jtext[512]; int kbh_px, kb_seen, reveal, redo, field_seen; int lx, ly, lw, lh, lvis;
    /* library */
    int filter, sort;
    /* add */
    int add_type, add_n;
    /* detail selection */
    unsigned char sel[2000];
    /* bulk */
    LinkMap bmap[2000]; int bidx[2000], bn; size_t bexcess;
    /* session */
    Session sess; long sess_start; int sess_min; int limit_banner;
    /* ui */
    int dialog; char toast[100]; long toast_until;
    int touching, scrolling; float ty0, tlast, tx0; long tlast_ms; float vel; long frame_ms;
    uint32_t *fb;
} S;

static const char *TAB_NAMES[4] = {"Home", "Library", "Queue", "Timer"};
static void persist(void) { if (S.path[0]) model_save(&S.m, S.path); }
void app_save(void) { persist(); }
static void toast(const char *s) { snprintf(S.toast, sizeof S.toast, "%s", s); S.toast_until = S.now + 3; }

/* ---------- drawing helpers ---------- */
static void clipdp(float a, float b) { S.c0 = a; S.c1 = b; gfx_clip(&S.g, a, b); }
static void hit(float x, float y, float w, float h, int act, int arg) {
    if (S.nh >= 900 || y + h < S.c0 || y > S.c1) return;
    S.hits[S.nh++] = (Hit){x, y, w, h, S.c0, S.c1, act, arg};
}
static void text(float x, float y, float sz, int bold, const char *s, uint32_t c) { gfx_text(&S.g, x, y, sz, bold, s, c); }
static void etext(float x, float y, float maxw, float sz, int bold, const char *s, uint32_t c) {
    char b[200]; snprintf(b, sizeof b, "%s", s);
    if (gfx_text_w(sz, bold, b) > maxw) { int n = (int)strlen(b); while (n > 1 && gfx_text_w(sz, bold, b) + gfx_text_w(sz, bold, "...") > maxw) b[--n] = 0; strcat(b, "..."); }
    text(x, y, sz, bold, b, c);
}
static float wrap(float x, float y, float maxw, float sz, int bold, const char *s, uint32_t c) {
    float cy = y, lh = sz * 1.3f; int start = 0, last = -1, len = (int)strlen(s);
    for (int i = 0; i <= len; i++) {
        if (s[i] == ' ') last = i;
        char tmp[256]; int l = i - start; if (l > 250) l = 250; memcpy(tmp, s + start, (size_t)l); tmp[l] = 0;
        if (s[i] == 0 || gfx_text_w(sz, bold, tmp) > maxw) {
            int end = i;
            if (s[i] != 0) end = last > start ? last : (i > start + 1 ? i - 1 : i);
            l = end - start; if (l > 250) l = 250; memcpy(tmp, s + start, (size_t)l); tmp[l] = 0;
            text(x, cy, sz, bold, tmp, c); cy += lh;
            if (s[i] == 0) break;
            start = end; while (s[start] == ' ') start++;
            i = start - 1; last = -1;
        }
    }
    return cy - y;
}
static void card(float x, float y, float w, float h, uint32_t c) { gfx_rect(&S.g, x, y, w, h, 14, c); }
static void btn(float x, float y, float w, float h, const char *t, uint32_t bg, uint32_t fg, float sz, int act, int arg) {
    gfx_rect(&S.g, x, y, w, h, h / 2 > 12 ? 12 : h / 2, bg);
    text(x + (w - gfx_text_w(sz, 1, t)) / 2, y + (h - sz * 1.15f) / 2, sz, 1, t, fg); hit(x, y, w, h, act, arg);
}
static float chip(float x, float y, const char *t, int on, int act, int arg) {
    float w = gfx_text_w(12, 1, t) + 22;
    gfx_rect(&S.g, x, y, w, 28, 14, on ? C_ACC : C_SURF2); text(x + 11, y + 6, 12, 1, t, on ? C_TEXT : C_MUTE);
    hit(x, y, w, 28, act, arg); return w;
}
static void bar(float x, float y, float w, float f, uint32_t c) {
    gfx_rect(&S.g, x, y, w, 6, 3, C_SURF2); if (f > 0) gfx_rect(&S.g, x, y, w * (f > 1 ? 1 : f) < 6 ? 6 : w * (f > 1 ? 1 : f), 6, 3, c);
}
static uint32_t cover_col(const char *t) {
    static const uint32_t pal[6] = {RGB(124, 92, 255), RGB(255, 122, 89), RGB(46, 178, 210), RGB(233, 90, 150), RGB(61, 190, 130), RGB(235, 170, 50)};
    unsigned h = 7; for (; *t; t++) h = h * 31 + (unsigned char)*t; return pal[h % 6];
}
static void cover(float x, float y, float sz, const char *title) {
    gfx_rect(&S.g, x, y, sz, sz, sz * 0.26f, cover_col(title));
    char b[2] = {(char)toupper((unsigned char)title[0]), 0}; text(x + (sz - gfx_text_w(sz * 0.5f, 1, b)) / 2, y + sz * 0.22f, sz * 0.5f, 1, b, C_TEXT);
}
static void section(float x, float *y, const char *t) { text(x, *y, 16, 1, t, C_TEXT); *y += 26; }
static const char *status_name(QStatus s) { static const char *n[] = {"Waiting", "In progress", "Paused", "Completed", "No link"}; return n[s]; }
static uint32_t status_col(QStatus s) { return s == Q_IN_PROGRESS ? C_OK : s == Q_PAUSED ? C_WARN : s == Q_UNAVAILABLE ? C_BAD : C_ACC; }
static void badge(float x, float y, const char *t, uint32_t c) {
    float w = gfx_text_w(10, 1, t) + 14; gfx_rect(&S.g, x, y, w, 18, 9, WITH_ALPHA(c, 60));
    text(x + 7, y + 3, 10, 1, t, c);
}
static int ci_unit_done(const Content *c) { int d = 0; for (int i = 0; i < c->n; i++) d += c->ch[i].done; return d; }

static float area_bottom(void);
/* ---------- text input (system keyboard) ---------- */
static const char *field_hint(int t) { static const char *h[4] = {"e.g. Solo Leveling", "Search titles", "https://...", "Select: 1-5,8,10-12"}; return h[t]; }
static void kb_hide(void) { if (S.kb_on && S.pf.input_end) S.pf.input_end(); S.kb_on = 0; S.kb_seen = 0; S.jtext[0] = 0; }
static void focus(int t) {
    S.kt = t; S.kb_on = 1; S.kb_seen = S.kbh_px > 0; S.reveal = 1; S.lw = 0;
    snprintf(S.jtext, sizeof S.jtext, "%s", S.tb[t]);
    if (S.pf.input_begin) {
        int kind = t == 0 ? IN_TEXT : t == 1 ? IN_SEARCH : t == 2 ? IN_URL : IN_SELECT; float s = S.g.s;
        S.pf.input_begin(S.tb[t], field_hint(t), kind, t == 2, (t == 2 ? 13 : 14) * s, 12 * s, (t == 2 ? 8 : 0) * s, 12 * s);
    }
}
/* push app-side edits (Paste / Clear buttons) into the native field */
static void sync_input(void) {
    if (S.kb_on && S.pf.input_text && strcmp(S.tb[S.kt], S.jtext)) { snprintf(S.jtext, sizeof S.jtext, "%s", S.tb[S.kt]); S.pf.input_text(S.tb[S.kt]); }
}
static void field(float x, float y, float w, const char *hint, int t, int multiline) {
    float h = multiline ? 74 : 44; int on = S.kb_on && S.kt == t;
    gfx_rect(&S.g, x, y, w, h, 12, C_SURF2);
    if (on) {
        gfx_rect(&S.g, x, y + h - 3, w, 3, 1.5f, C_ACC); S.field_seen = 1;
        /* Draw the live value in the native surface as well as forwarding it to
           Android's EditText. NativeActivity's Surface can cover child views on
           some devices, which otherwise makes typed characters appear only
           after the IME closes and the unfocused field is drawn. */
        if (S.tb[t][0]) {
            if (multiline) wrap(x + 12, y + 8, w - 24, 13, 0, S.tb[t], C_TEXT);
            else etext(x + 12, y + 13, w - 24, 14, 0, S.tb[t], C_TEXT);
        } else {
            text(x + 12, y + 13, 14, 0, hint, C_MUTE);
        }
        /* keep the focused field above the keyboard */
        float ab = area_bottom();
        if (S.reveal && y + h + 12 > ab) { S.scroll[S.scr] += y + h + 12 - ab; S.reveal = 0; S.redo = 1; }
        else if (S.reveal && S.kbh_px > 0) S.reveal = 0;   /* keyboard is up and the field is already visible */
        float s = S.g.s; int vis = y >= 0 && y + h <= ab && !S.dialog;
        int nx = (int)(x * s), ny = (int)(y * s), nw = (int)(w * s), nh = (int)(h * s);
        if (nx != S.lx || ny != S.ly || nw != S.lw || nh != S.lh || vis != S.lvis) {
            S.lx = nx; S.ly = ny; S.lw = nw; S.lh = nh; S.lvis = vis;
            if (S.pf.input_rect) S.pf.input_rect(nx, ny, nw, nh, vis);
        }
    } else {
        const char *v = S.tb[t];
        if (!*v) text(x + 12, y + 13, 14, 0, hint, C_MUTE);
        else if (multiline) wrap(x + 12, y + 8, w - 24, 13, 0, v, C_TEXT); else etext(x + 12, y + 13, w - 24, 14, 0, v, C_TEXT);
    }
    hit(x, y, w, h, A_FOCUS, t);
}

/* ---------- screens ---------- */
static float area_bottom(void) { return S.kb_on ? S.H : S.H - (S.scr >= SC_ADD ? 0 : TABH); }   /* system resizes the window for the IME */
static const QueueEntry *recent_unfinished(int skip_mask, int *which) {
    const QueueEntry *best = NULL; int bi = -1;
    for (size_t i = 0; i < queue_size(&S.m.q) && i < 31; i++) {
        const QueueEntry *e = queue_at(&S.m.q, i);
        if ((skip_mask >> i) & 1) continue;
        if ((e->status == Q_IN_PROGRESS || e->status == Q_PAUSED) && (!best || e->last_open > best->last_open)) { best = e; bi = (int)i; }
    }
    *which = bi; return best;
}
static void entry_progress(const QueueEntry *e, char *buf, size_t n, float *frac) {
    double p = progress_percent(e->pos_sec, e->dur_sec);
    if (p < 0) { snprintf(buf, n, "No progress"); *frac = 0; } else { snprintf(buf, n, "%.0f%%", p); *frac = (float)(p / 100.0); }
}
static void scr_home(void) {
    float y = 24 - S.scroll[SC_HOME], w = S.W - 2 * PAD;
    text(PAD, y, 28, 1, "Quell", C_TEXT); y += 36; text(PAD, y, 13, 0, "Your read & watch-later shelf", C_MUTE); y += 30;
    float tw = (w - 20) / 3; char b[32]; const char *lab[3] = {"Titles", "In queue", "Finished"};
    int val[3] = {S.m.n, (int)queue_size(&S.m.q), S.m.nhist};
    for (int i = 0; i < 3; i++) {
        card(PAD + i * (tw + 10), y, tw, 66, C_SURF); snprintf(b, sizeof b, "%d", val[i]);
        text(PAD + i * (tw + 10) + 12, y + 10, 24, 1, b, i == 1 ? C_CORAL : C_TEXT); text(PAD + i * (tw + 10) + 12, y + 42, 11, 0, lab[i], C_MUTE);
    }
    y += 86; section(PAD, &y, "Continue");
    int mask = 0, shown = 0;
    for (int k = 0; k < 3; k++) {
        int wi; const QueueEntry *e = recent_unfinished(mask, &wi); if (!e) break; mask |= 1 << wi; shown++;
        card(PAD, y, w, 76, C_SURF); cover(PAD + 12, y + 14, 48, e->title);
        etext(PAD + 72, y + 12, w - 72 - 92, 14, 1, e->title, C_TEXT);
        char pb[48], sb[160]; float f; entry_progress(e, pb, sizeof pb, &f); snprintf(sb, sizeof sb, "%s  -  %s", e->unit, pb);
        text(PAD + 72, y + 32, 12, 0, sb, C_MUTE); bar(PAD + 72, y + 54, w - 72 - 92, f, C_ACC);
        btn(PAD + w - 80, y + 22, 68, 32, "Resume", C_ACC, C_TEXT, 12, A_QOPEN, (int)e->id); y += 86;
    }
    if (!shown) { card(PAD, y, w, 64, C_SURF); wrap(PAD + 14, y + 12, w - 28, 13, 0, "Nothing in progress. Open an item from the queue and it will show up here.", C_MUTE); y += 76; }
    y += 6; section(PAD, &y, "Up next");
    const QueueEntry *f = queue_front(&S.m.q);
    if (f) {
        card(PAD, y, w, 70, C_SURF2); cover(PAD + 12, y + 11, 48, f->title); badge(PAD + 72, y + 10, "NEXT IN LINE", C_CORAL);
        etext(PAD + 72, y + 32, w - 84, 14, 1, f->title, C_TEXT); char sb[200]; snprintf(sb, sizeof sb, "%s  -  %s", f->unit, status_name(f->status)); text(PAD + 72, y + 50, 11, 0, sb, C_MUTE);
        hit(PAD, y, w, 70, A_TAB, 2); y += 82;
    } else { card(PAD, y, w, 56, C_SURF); text(PAD + 14, y + 20, 13, 0, "Queue is empty.", C_MUTE); y += 68; }
    y += 6; section(PAD, &y, "Recently added");
    if (!S.m.n) { card(PAD, y, w, 56, C_SURF); text(PAD + 14, y + 20, 13, 0, "No titles yet. Add one from Library.", C_MUTE); y += 68; }
    for (int k = 0; k < 3 && k < S.m.n; k++) {
        int ci = S.m.n - 1 - k; Content *c = &S.m.c[ci]; card(PAD, y, w, 60, C_SURF); cover(PAD + 10, y + 10, 40, c->title);
        etext(PAD + 62, y + 11, w - 76, 14, 1, c->title, C_TEXT); char sb[64]; snprintf(sb, sizeof sb, "%s  -  %d %ss", TYPE_NAMES[c->type], c->n, model_unit_word(c)); text(PAD + 62, y + 32, 12, 0, sb, C_MUTE);
        hit(PAD, y, w, 60, A_DETAIL, ci); y += 70;
    }
    S.maxscroll = y + 24 - area_bottom();
}
static int lower_contains(const char *h, const char *n) {
    size_t hl = strlen(h), nl = strlen(n); if (!nl) return 1;
    for (size_t i = 0; i + nl <= hl; i++) { size_t k = 0; while (k < nl && tolower((unsigned char)h[i + k]) == tolower((unsigned char)n[k])) k++; if (k == nl) return 1; }
    return 0;
}
static void scr_lib(void) {
    float y = 24 - S.scroll[SC_LIB], w = S.W - 2 * PAD;
    text(PAD, y, 26, 1, "Library", C_TEXT); y += 40;
    field(PAD, y, w, "Search titles", 1, 0); y += 54;
    char b[48]; snprintf(b, sizeof b, "Type: %s", S.filter < 0 ? "All" : TYPE_NAMES[S.filter]);
    float cw = chip(PAD, y, b, S.filter >= 0, A_FILTER, 0); chip(PAD + cw + 8, y, S.sort ? "Sort: A-Z" : "Sort: Recent", 0, A_SORT, 0); y += 42;
    static int idx[4096]; int n = 0;
    for (int i = 0; i < S.m.n && n < 4096; i++) { int ii = S.sort ? i : S.m.n - 1 - i; if ((S.filter < 0 || S.m.c[ii].type == S.filter) && lower_contains(S.m.c[ii].title, S.tb[1])) idx[n++] = ii; }
    if (S.sort) for (int a = 1; a < n; a++) { int v = idx[a], k = a - 1; while (k >= 0 && strcasecmp(S.m.c[idx[k]].title, S.m.c[v].title) > 0) { idx[k + 1] = idx[k]; k--; } idx[k + 1] = v; }
    if (!n) { card(PAD, y, w, 84, C_SURF); wrap(PAD + 14, y + 14, w - 28, 13, 0, S.m.n ? "No titles match your search or filter." : "Your library is empty. Tap + to add your first title.", C_MUTE); y += 96; }
    for (int k = 0; k < n; k++) {
        if (y > S.c1 || y + 86 < S.c0) { y += 86; continue; }
        Content *c = &S.m.c[idx[k]]; card(PAD, y, w, 76, C_SURF); cover(PAD + 12, y + 14, 48, c->title);
        etext(PAD + 72, y + 12, w - 84, 14, 1, c->title, C_TEXT);
        char sb[80]; snprintf(sb, sizeof sb, "%s  -  %d/%d done", TYPE_NAMES[c->type], ci_unit_done(c), c->n); text(PAD + 72, y + 32, 12, 0, sb, C_MUTE);
        bar(PAD + 72, y + 56, w - 84, c->n ? (float)ci_unit_done(c) / c->n : 0, cover_col(c->title)); hit(PAD, y, w, 76, A_DETAIL, idx[k]); y += 86;
    }
    S.maxscroll = y + 90 - area_bottom();
    float by = area_bottom() - 72; clipdp(0, S.H); gfx_rect(&S.g, S.W - PAD - 54, by, 54, 54, 27, C_CORAL);
    text(S.W - PAD - 54 + 19, by + 8, 32, 1, "+", C_TEXT); hit(S.W - PAD - 54, by, 54, 54, A_ADD, 0);
}
static void scr_queue(void) {
    float y = 24 - S.scroll[SC_QUEUE], w = S.W - 2 * PAD;
    text(PAD, y, 26, 1, "Queue", C_TEXT); y += 34;
    char sb[64]; snprintf(sb, sizeof sb, "%zu in line  -  first in, first out", queue_size(&S.m.q)); text(PAD, y, 13, 0, sb, C_MUTE); y += 28;
    if (queue_is_empty(&S.m.q)) { card(PAD, y, w, 84, C_SURF); wrap(PAD + 14, y + 14, w - 28, 13, 0, "Nothing queued. Open a title, select chapters or episodes, and add them here.", C_MUTE); y += 96; }
    for (size_t i = 0; i < queue_size(&S.m.q); i++) {
        const QueueEntry *e = queue_at(&S.m.q, i); int id = (int)e->id; float h = 138;
        if (y > S.c1 || y + h < S.c0) { y += h + 10; continue; }
        card(PAD, y, w, h, i == 0 ? C_SURF2 : C_SURF); cover(PAD + 12, y + 12, 44, e->title);
        float tx = PAD + 66; etext(tx, y + 10, w - 80, 14, 1, e->title, C_TEXT);
        char ub[96]; snprintf(ub, sizeof ub, "%s  -  %s", e->unit, e->type); text(tx, y + 29, 12, 0, ub, C_MUTE);
        float bx = tx; if (i == 0) { badge(bx, y + 46, "NEXT", C_CORAL); bx += 52; }
        badge(bx, y + 46, status_name(e->status), status_col(e->status));
        char pb[48]; float f; entry_progress(e, pb, sizeof pb, &f); bar(PAD + 12, y + 76, w - 24 - 80, f, C_ACC); text(PAD + w - 12 - gfx_text_w(11, 0, pb), y + 71, 11, 0, pb, C_MUTE);
        float bw = (w - 24 - 4 * 6) / 5, bx0 = PAD + 12, by = y + 94;
        btn(bx0, by, bw, 34, e->status == Q_IN_PROGRESS || e->status == Q_PAUSED ? "Resume" : "Open", *e->url ? C_ACC : C_SURF2, *e->url ? C_TEXT : C_MUTE, 11, A_QOPEN, id);
        btn(bx0 + (bw + 6), by, bw, 34, "+10%", C_BTN, C_TEXT, 11, A_QBUMP, id);
        btn(bx0 + 2 * (bw + 6), by, bw, 34, "Pause", C_BTN, C_TEXT, 11, A_QPAUSE, id);
        btn(bx0 + 3 * (bw + 6), by, bw, 34, "Done", C_OK, RGB(10, 30, 20), 11, A_QDONE, id);
        btn(bx0 + 4 * (bw + 6), by, bw, 34, "Remove", C_BTN, C_BAD, 11, A_QREM, id);
        y += h + 10;
    }
    if (!queue_is_empty(&S.m.q)) { btn(PAD, y, w, 40, "Clear queue", C_SURF, C_BAD, 13, A_QCLEAR_ASK, 0); y += 50; }
    S.maxscroll = y + 20 - area_bottom();
}
static void fmt_time(char *b, size_t n, long s) { snprintf(b, n, "%02ld:%02ld", s / 60, s % 60); }
static void scr_sess(void) {
    float y = 24 - S.scroll[SC_SESS], w = S.W - 2 * PAD;
    text(PAD, y, 26, 1, "Session timer", C_TEXT); y += 34; text(PAD, y, 13, 0, "Plan a watch or read block", C_MUTE); y += 30;
    int running = S.sess.state == S_RUNNING || S.sess.state == S_PAUSED;
    float cx = S.W / 2, cy = y + 100; long planned = running ? S.sess.planned_sec : S.sess_min * 60L;
    float frac = running && planned ? (float)S.sess.elapsed_sec / planned : 0;
    gfx_ring(&S.g, cx, cy, 92, 12, frac > 1 ? 1 : frac, C_SURF2, S.limit_banner ? C_CORAL : C_ACC);
    char t[40]; fmt_time(t, sizeof t, running ? session_remaining(&S.sess) : planned);
    text(cx - gfx_text_w(34, 1, t) / 2, cy - 24, 34, 1, t, C_TEXT);
    text(cx - gfx_text_w(12, 0, running ? "remaining" : "planned") / 2, cy + 18, 12, 0, running ? "remaining" : "planned", C_MUTE);
    y += 214;
    if (S.limit_banner) { card(PAD, y, w, 54, WITH_ALPHA(C_CORAL, 60)); wrap(PAD + 14, y + 10, w - 28, 12, 1, "Time is up. Keep going or stop and save. Quell can't pause other apps.", C_CORAL); y += 66; }
    const QueueEntry *cur = NULL; for (size_t i = 0; i < queue_size(&S.m.q); i++) { const QueueEntry *e = queue_at(&S.m.q, i); if (e->status == Q_IN_PROGRESS) { cur = e; break; } }
    if (!cur) cur = queue_front(&S.m.q);
    card(PAD, y, w, 50, C_SURF); if (cur) { char s[200]; snprintf(s, sizeof s, "%s  -  %s", cur->title, cur->unit); etext(PAD + 14, y + 16, w - 28, 13, 1, s, C_TEXT); } else text(PAD + 14, y + 16, 13, 0, "No queued item. Session will be untitled.", C_MUTE);
    y += 62;
    if (!running) {
        float x = PAD; for (int i = 0; i < 5; i++) { char b[16]; snprintf(b, sizeof b, "%d min", SESSION_PRESETS_MIN[i]); x += chip(x, y, b, S.sess_min == SESSION_PRESETS_MIN[i], A_PRESET, SESSION_PRESETS_MIN[i]) + 6; } y += 40;
        char cb[40]; snprintf(cb, sizeof cb, "Custom: %d min", S.sess_min); text(PAD, y + 11, 13, 1, cb, C_TEXT);
        btn(S.W - PAD - 100, y, 46, 36, "-5", C_SURF2, C_TEXT, 14, A_CUSTOM, -5); btn(S.W - PAD - 46, y, 46, 36, "+5", C_SURF2, C_TEXT, 14, A_CUSTOM, 5); y += 52;
        btn(PAD, y, w, 46, "Start session", C_ACC, C_TEXT, 15, A_S_START, 0); y += 58;
    } else {
        float hw = (w - 10) / 2; btn(PAD, y, hw, 46, S.sess.state == S_RUNNING ? "Pause" : "Resume", C_SURF2, C_TEXT, 14, A_S_PAUSE, 0);
        btn(PAD + hw + 10, y, hw, 46, "Stop & save", C_CORAL, C_TEXT, 14, A_S_STOP, 0); y += 58;
    }
    y += 8; section(PAD, &y, "Recent sessions");
    if (!S.m.nsess) { card(PAD, y, w, 50, C_SURF); text(PAD + 14, y + 17, 13, 0, "No saved sessions yet.", C_MUTE); y += 62; }
    for (int k = 0; k < 5 && k < S.m.nsess; k++) {
        SessItem *s = &S.m.sess[S.m.nsess - 1 - k]; int ci = model_find(&S.m, s->content_id); char b[220];
        snprintf(b, sizeof b, "%s  -  %ld of %ld min", ci >= 0 ? S.m.c[ci].title : "Untitled", s->actual / 60, s->planned / 60);
        card(PAD, y, w, 44, C_SURF); etext(PAD + 14, y + 14, w - 28, 12, 0, b, C_TEXT); y += 52;
    }
    S.maxscroll = y + 20 - area_bottom();
}
static int sel_count(const Content *c) { int k = 0; for (int i = 0; i < c->n; i++) k += S.sel[i]; return k; }
static void scr_detail(void) {
    Content *c = &S.m.c[S.ci]; float y = 20 - S.scroll[SC_DETAIL], w = S.W - 2 * PAD;
    btn(PAD, y, 64, 32, "< Back", C_SURF2, C_TEXT, 12, A_BACK, 0); btn(S.W - PAD - 64, y, 64, 32, "Delete", C_SURF2, C_BAD, 12, A_DEL_ASK, 0); y += 46;
    cover(PAD, y, 64, c->title); float h = wrap(PAD + 78, y + 2, w - 78, 20, 1, c->title, C_TEXT);
    char b[80]; snprintf(b, sizeof b, "%s  -  %d/%d done", TYPE_NAMES[c->type], ci_unit_done(c), c->n); text(PAD + 78, y + 6 + h, 12, 0, b, C_MUTE); y += 80;
    bar(PAD, y, w, c->n ? (float)ci_unit_done(c) / c->n : 0, C_OK); y += 20;
    float x = PAD; x += chip(x, y, "All", 0, A_SEL_ALL, 0) + 6; x += chip(x, y, "None", 0, A_SEL_NONE, 0) + 6; chip(x, y, "Paste links", 0, A_BULK, 0); y += 38;
    field(PAD, y, w - 78, "Select: 1-5,8,10-12", 3, 0); btn(PAD + w - 70, y, 70, 44, "Apply", C_ACC, C_TEXT, 12, A_SEL_RANGE, 0); y += 56;
    for (int i = 0; i < c->n; i++) {
        if (y > S.c1 || y + 54 < S.c0) { y += 62; continue; }
        Chapter *h2 = &c->ch[i]; float ry = y;
        card(PAD, ry, w, 54, S.sel[i] ? WITH_ALPHA(C_ACC, 70) : C_SURF);
        gfx_rect(&S.g, PAD + 12, ry + 16, 22, 22, 6, S.sel[i] ? C_ACC : C_SURF2); if (S.sel[i]) text(PAD + 17, ry + 17, 16, 1, "x", C_TEXT);
        hit(PAD, ry, 130, 54, A_SEL, i);
        text(PAD + 46, ry + 8, 14, 1, h2->label, C_TEXT);
        char sb[48]; double p = progress_percent(h2->pos, h2->dur);
        if (h2->done) snprintf(sb, sizeof sb, "Done"); else if (!*h2->url) snprintf(sb, sizeof sb, "No link"); else if (p > 0) snprintf(sb, sizeof sb, "Link set - %.0f%%", p); else snprintf(sb, sizeof sb, "Link set");
        text(PAD + 46, ry + 29, 11, 0, sb, h2->done ? C_OK : *h2->url ? C_MUTE : C_WARN);
        float bx = PAD + w - 6;
        bx -= 46; btn(bx, ry + 11, 46, 32, h2->done ? "Undo" : "Done", C_SURF2, C_TEXT, 10, A_DONE_TOGGLE, i);
        bx -= 50; btn(bx, ry + 11, 46, 32, "Link", C_SURF2, C_TEXT, 10, A_EDIT_LINK, i);
        bx -= 50; if (*h2->url) btn(bx, ry + 11, 46, 32, "Open", C_ACC, C_TEXT, 10, A_OPEN_CH, i);
        y += 62;
    }
    S.maxscroll = y + 90 - area_bottom();
    int k = sel_count(c); char bt[48]; snprintf(bt, sizeof bt, k ? "Add %d to queue" : "Select items to queue", k);
    clipdp(0, S.H); float by = area_bottom() - 60; gfx_rect(&S.g, 0, by - 8, S.W, 70, 0, WITH_ALPHA(C_BG, 235));
    btn(PAD, by, w, 46, bt, k ? C_CORAL : C_SURF2, k ? C_TEXT : C_MUTE, 14, A_ENQ, 0);
}
static void scr_add(void) {
    float y = 20, w = S.W - 2 * PAD; btn(PAD, y, 64, 32, "< Back", C_SURF2, C_TEXT, 12, A_BACK, 0); y += 46;
    text(PAD, y, 24, 1, "Add title", C_TEXT); y += 40;
    text(PAD, y, 12, 1, "TITLE", C_MUTE); y += 18; field(PAD, y, w, "e.g. Solo Leveling", 0, 0); y += 58;
    text(PAD, y, 12, 1, "TYPE", C_MUTE); y += 18; float x = PAD, rowy = y;
    for (int i = 0; i < NUM_TYPES; i++) { float cw = gfx_text_w(12, 1, TYPE_NAMES[i]) + 22; if (x + cw > S.W - PAD) { x = PAD; rowy += 36; } x += chip(x, rowy, TYPE_NAMES[i], S.add_type == i, A_ADD_TYPE, i) + 6; }
    y = rowy + 44; char b[64]; snprintf(b, sizeof b, "%s", model_type_is_video(S.add_type) ? "EPISODES" : "CHAPTERS"); text(PAD, y, 12, 1, b, C_MUTE); y += 18;
    float bw = (w - 94) / 4; const char *nm[4] = {"-10", "-1", "+1", "+10"}; int dv[4] = {-10, -1, 1, 10};
    btn(PAD, y, bw, 40, nm[0], C_SURF2, C_TEXT, 13, A_ADD_N, dv[0]); btn(PAD + bw + 6, y, bw, 40, nm[1], C_SURF2, C_TEXT, 13, A_ADD_N, dv[1]);
    snprintf(b, sizeof b, "%d", S.add_n); text(PAD + 2 * (bw + 6) + (70 - gfx_text_w(18, 1, b)) / 2, y + 9, 18, 1, b, C_TEXT);
    btn(PAD + 2 * (bw + 6) + 76, y, bw, 40, nm[2], C_SURF2, C_TEXT, 13, A_ADD_N, dv[2]); btn(PAD + 3 * (bw + 6) + 76, y, bw, 40, nm[3], C_SURF2, C_TEXT, 13, A_ADD_N, dv[3]);
    y += 56; wrap(PAD, y, w, 12, 0, "Links are added per chapter or episode after creating the title.", C_MUTE);
    if (!S.kb_on) btn(PAD, S.H - 70, w, 48, "Create", S.tb[0][0] ? C_ACC : C_SURF2, S.tb[0][0] ? C_TEXT : C_MUTE, 15, A_CREATE, 0);
    else btn(S.W - PAD - 110, area_bottom() - 56, 110, 44, "Create", S.tb[0][0] ? C_ACC : C_SURF2, S.tb[0][0] ? C_TEXT : C_MUTE, 13, A_CREATE, 0);
}
static void scr_link(void) {
    Content *c = &S.m.c[S.ci]; Chapter *h = &c->ch[S.chi]; float y = 20, w = S.W - 2 * PAD;
    btn(PAD, y, 64, 32, "< Back", C_SURF2, C_TEXT, 12, A_BACK, 0); y += 46;
    text(PAD, y, 22, 1, "Edit link", C_TEXT); y += 32; char b[140]; snprintf(b, sizeof b, "%s  -  %s", c->title, h->label); etext(PAD, y, w, 13, 0, b, C_MUTE); y += 30;
    field(PAD, y, w, "https://...", 2, 1); y += 88;
    const char *u = S.tb[2]; const char *msg = !*u ? "Empty: this item will have no link" : links_validate(u) ? "Valid link" : "Not a valid http(s) link";
    text(PAD, y, 12, 1, msg, !*u ? C_MUTE : links_validate(u) ? C_OK : C_BAD); y += 28;
    float bw = (w - 12) / 3; btn(PAD, y, bw, 40, "Paste", C_SURF2, C_TEXT, 13, A_LINK_PASTE, 0); btn(PAD + bw + 6, y, bw, 40, "Clear", C_SURF2, C_TEXT, 13, A_LINK_CLEAR, 0); btn(PAD + 2 * (bw + 6), y, bw, 40, "Test open", C_SURF2, C_TEXT, 13, A_LINK_TEST, 0); y += 52;
    btn(PAD, y, w, 46, "Save link", C_ACC, C_TEXT, 14, A_LINK_SAVE, 0);
}
static void scr_bulk(void) {
    Content *c = &S.m.c[S.ci]; float y = 20 - S.scroll[SC_BULK], w = S.W - 2 * PAD;
    btn(PAD, y, 64, 32, "< Back", C_SURF2, C_TEXT, 12, A_BACK, 0); y += 46;
    text(PAD, y, 22, 1, "Review links", C_TEXT); y += 32;
    int ok = 0, bad = 0, miss = 0; for (int i = 0; i < S.bn; i++) { ok += S.bmap[i].state == LINK_OK; bad += S.bmap[i].state == LINK_INVALID; miss += S.bmap[i].state == LINK_MISSING; }
    char b[140]; snprintf(b, sizeof b, "%d ok  -  %d invalid  -  %d missing  -  %zu extra", ok, bad, miss, S.bexcess); text(PAD, y, 12, 1, b, bad ? C_BAD : C_MUTE); y += 22;
    wrap(PAD, y, w, 11, 0, "Links map in order onto the selected items (or all items if none selected). Use Swap to fix the order. Nothing is saved until you confirm.", C_MUTE); y += 56;
    for (int i = 0; i < S.bn; i++) {
        if (y > S.c1 || y + 54 < S.c0) { y += 62; continue; }
        card(PAD, y, w, 54, C_SURF); text(PAD + 12, y + 8, 13, 1, c->ch[S.bidx[i]].label, C_TEXT);
        const char *u = S.bmap[i].url; uint32_t sc = S.bmap[i].state == LINK_OK ? C_OK : S.bmap[i].state == LINK_INVALID ? C_BAD : C_WARN;
        etext(PAD + 12, y + 30, w - 90, 11, 0, *u ? u : "(no link in paste)", *u ? C_MUTE : C_WARN);
        badge(PAD + w - 70, y + 8, S.bmap[i].state == LINK_OK ? "OK" : S.bmap[i].state == LINK_INVALID ? "INVALID" : "MISSING", sc);
        if (i + 1 < S.bn) btn(PAD + w - 66, y + 28, 54, 20, "Swap v", C_SURF2, C_TEXT, 9, A_BULK_SWAP, i);
        y += 62;
    }
    float hw = (w - 10) / 2; y += 6; btn(PAD, y, hw, 46, "Cancel", C_SURF2, C_TEXT, 14, A_BACK, 0);
    btn(PAD + hw + 10, y, hw, 46, "Save links", bad ? C_SURF2 : C_ACC, bad ? C_MUTE : C_TEXT, 14, A_BULK_SAVE, 0); y += 60;
    S.maxscroll = y - area_bottom();
}
static void tabbar(void) {
    clipdp(0, S.H); float y = S.H - TABH; gfx_rect(&S.g, 0, y, S.W, TABH, 0, RGB(20, 23, 40)); float tw = S.W / 4;
    for (int i = 0; i < 4; i++) {
        int on = (S.tab == i); if (on) gfx_rect(&S.g, i * tw + tw / 2 - 16, y + 6, 32, 4, 2, C_ACC);
        text(i * tw + (tw - gfx_text_w(12, on, TAB_NAMES[i])) / 2, y + 22, 12, on, TAB_NAMES[i], on ? C_TEXT : C_MUTE); hit(i * tw, y, tw, TABH, A_TAB, i);
    }
}
static void overlays(void) {
    clipdp(0, S.H);
    if (S.toast_until > S.now && S.toast[0]) { float tw = gfx_text_w(12, 1, S.toast) + 32; gfx_rect(&S.g, (S.W - tw) / 2, area_bottom() - 56 - (S.scr == SC_DETAIL ? 60 : 0), tw, 36, 18, RGB(60, 66, 100)); text((S.W - tw) / 2 + 16, area_bottom() - 56 - (S.scr == SC_DETAIL ? 60 : 0) + 10, 12, 1, S.toast, C_TEXT); }
    if (S.dialog) {
        gfx_rect(&S.g, 0, 0, S.W, S.H, 0, WITH_ALPHA(RGB(0, 0, 0), 170)); hit(0, 0, S.W, S.H, A_NOOP, 0);
        float w = S.W - 56, x = 28, y = S.H / 2 - 80; gfx_rect(&S.g, x, y, w, 160, 18, C_SURF);
        const char *t = S.dialog == 1 ? "Delete this title?" : "Clear the whole queue?";
        const char *d = S.dialog == 1 ? "Its chapters, links and queue entries will be removed." : "Items go back to unqueued. Progress on each item is kept.";
        text(x + 20, y + 18, 17, 1, t, C_TEXT); wrap(x + 20, y + 46, w - 40, 12, 0, d, C_MUTE);
        btn(x + 20, y + 104, (w - 50) / 2, 40, "Cancel", C_SURF2, C_TEXT, 13, A_NO, 0); btn(x + 30 + (w - 50) / 2, y + 104, (w - 50) / 2, 40, "Confirm", C_CORAL, C_TEXT, 13, A_YES, 0);
    }
}

/* ---------- actions ---------- */
static void goto_scr(int s) { S.scr = s; kb_hide(); S.dialog = 0; if (s < 4) S.tab = s; if (s >= 4) { /* keep origin tab */ } S.scroll[s < 8 ? s : 0] = 0; }
static void open_detail(int ci) { S.ci = ci; memset(S.sel, 0, sizeof S.sel); S.tb[3][0] = 0; goto_scr(SC_DETAIL); }
static void handle(int act, int arg) {
    Content *c = (S.ci >= 0 && S.ci < S.m.n) ? &S.m.c[S.ci] : NULL; char b[160];
    switch (act) {
    case A_TAB: goto_scr(arg); break;
    case A_DETAIL: open_detail(arg); break;
    case A_BACK:
        if (S.scr == SC_LINK || S.scr == SC_BULK) goto_scr(SC_DETAIL); else { goto_scr(S.tab); } break;
    case A_FOCUS: focus(arg); break;
    case A_FILTER: S.filter = S.filter + 1 >= NUM_TYPES ? -1 : S.filter + 1; break;
    case A_SORT: S.sort = !S.sort; break;
    case A_ADD: S.tb[0][0] = 0; S.add_type = 5; S.add_n = 12; goto_scr(SC_ADD); focus(0); break;
    case A_ADD_TYPE: S.add_type = arg; break;
    case A_ADD_N: S.add_n += arg; if (S.add_n < 1) S.add_n = 1; if (S.add_n > 2000) S.add_n = 2000; break;
    case A_CREATE: if (S.tb[0][0]) { int ci = model_add_content(&S.m, S.tb[0], S.add_type, S.add_n, S.now); if (ci >= 0) { persist(); open_detail(ci); toast("Title added"); } else toast("Could not add title"); } break;
    case A_SEL: if (arg >= 0 && arg < 2000) S.sel[arg] ^= 1; break;
    case A_SEL_ALL: if (c) memset(S.sel, 1, (size_t)c->n); break;
    case A_SEL_NONE: memset(S.sel, 0, sizeof S.sel); break;
    case A_SEL_RANGE: if (c) { int k = selection_parse(S.tb[3], (size_t)c->n, S.sel); if (k < 0) { memset(S.sel, 0, sizeof S.sel); toast("Invalid selection"); } else { snprintf(b, sizeof b, "%d selected", k); toast(b); } kb_hide(); } break;
    case A_ENQ: if (c) { int k = sel_count(c); if (!k) break; int a = model_enqueue(&S.m, S.ci, S.sel, S.now); persist();
        snprintf(b, sizeof b, a == k ? "%d added to queue" : "%d added (others already queued)", a); toast(b); memset(S.sel, 0, sizeof S.sel); } break;
    case A_OPEN_CH: if (c && arg < c->n && S.pf.open_url) { if (S.pf.open_url(c->ch[arg].url) != 0) toast("No app can open this link"); } break;
    case A_EDIT_LINK: S.chi = arg; snprintf(S.tb[2], 512, "%s", c->ch[arg].url); goto_scr(SC_LINK); focus(2); break;
    case A_LINK_PASTE: if (S.pf.clipboard) { char t[512]; int n = S.pf.clipboard(t, sizeof t); if (n > 0) { t[strcspn(t, "\r\n")] = 0; snprintf(S.tb[2], 512, "%s", t); } else toast("Clipboard is empty"); } break;
    case A_LINK_CLEAR: S.tb[2][0] = 0; break;
    case A_LINK_TEST: if (links_validate(S.tb[2]) && S.pf.open_url) S.pf.open_url(S.tb[2]); else toast("Enter a valid link first"); break;
    case A_LINK_SAVE: if (model_set_url(&S.m, S.ci, S.chi, S.tb[2]) == 0) { persist(); toast(S.tb[2][0] ? "Link saved" : "Link cleared"); goto_scr(SC_DETAIL); } else toast("Not a valid http(s) link"); break;
    case A_BULK: if (c && S.pf.clipboard) {
        static char clip[40000]; int n = S.pf.clipboard(clip, sizeof clip); if (n <= 0) { toast("Clipboard is empty"); break; }
        int cnt = 0; for (int i = 0; i < c->n; i++) if (S.sel[i]) S.bidx[cnt++] = i;
        if (!cnt) for (int i = 0; i < c->n; i++) S.bidx[cnt++] = i;
        S.bn = cnt; links_bulk_preview(clip, (size_t)cnt, S.bmap, &S.bexcess); goto_scr(SC_BULK); } break;
    case A_BULK_SWAP: links_swap(S.bmap, (size_t)S.bn, (size_t)arg, (size_t)arg + 1); break;
    case A_BULK_SAVE: { int bad = 0; for (int i = 0; i < S.bn; i++) bad += S.bmap[i].state == LINK_INVALID;
        if (bad) { toast("Fix invalid links first"); break; }
        if (model_apply_links(&S.m, S.ci, S.bidx, S.bmap, S.bn) == 0) { persist(); toast("Links saved"); goto_scr(SC_DETAIL); } break; }
    case A_DONE_TOGGLE: model_toggle_done(&S.m, S.ci, arg, S.now); persist(); break;
    case A_QOPEN: { QueueEntry *e = NULL; for (size_t i = 0; i < queue_size(&S.m.q); i++) if (queue_at(&S.m.q, i)->id == arg) e = queue_at(&S.m.q, i);
        if (!e || !*e->url) { toast("This item has no link yet"); break; }
        if (model_queue_open(&S.m, arg, S.now) == 0) { persist(); if (S.pf.open_url && S.pf.open_url(e->url) != 0) toast("No app can open this link"); } break; }
    case A_QPAUSE: model_queue_pause(&S.m, arg); persist(); break;
    case A_QBUMP: model_queue_bump(&S.m, arg, 10); persist(); break;
    case A_QDONE: model_queue_complete(&S.m, arg, S.now); persist(); toast("Marked complete"); break;
    case A_QREM: queue_remove_id(&S.m.q, arg); persist(); break;
    case A_QCLEAR_ASK: S.dialog = 2; break;
    case A_DEL_ASK: S.dialog = 1; break;
    case A_NO: S.dialog = 0; break;
    case A_YES: if (S.dialog == 1) { model_delete_content(&S.m, S.ci); persist(); S.dialog = 0; goto_scr(S.tab); toast("Title deleted"); } else { queue_clear(&S.m.q); persist(); S.dialog = 0; } break;
    case A_PRESET: S.sess_min = arg; break;
    case A_CUSTOM: S.sess_min += arg; if (S.sess_min < 5) S.sess_min = 5; if (S.sess_min > 600) S.sess_min = 600; break;
    case A_S_START: { long cid = 0; const QueueEntry *f = queue_front(&S.m.q); if (f) cid = f->content_id; session_start(&S.sess, S.sess_min * 60L, cid, S.now); S.sess_start = S.now; S.limit_banner = 0; break; }
    case A_S_PAUSE: if (S.sess.state == S_RUNNING) session_pause(&S.sess, S.now); else session_resume(&S.sess, S.now); break;
    case A_S_STOP: session_stop(&S.sess, S.now); model_session_save(&S.m, &S.sess, S.sess_start); persist(); S.sess.state = S_IDLE; S.limit_banner = 0; toast("Session saved"); break;
    default: break;
    }
}

/* ---------- public API ---------- */
int app_init(const char *path, Platform pf, long now) {
    memset(&S, 0, sizeof S); S.pf = pf; S.now = now; S.filter = -1; S.add_type = 5; S.add_n = 12; S.sess_min = 30; S.ci = -1;
    if (path) snprintf(S.path, sizeof S.path, "%s", path);
    S.tcap[0] = 96; S.tcap[1] = 48; S.tcap[2] = 512; S.tcap[3] = 64;
    if (model_init(&S.m)) return -1;
    if (S.path[0] && model_load(&S.m, S.path) != 0) return -1;
    return 0;
}
void app_shutdown(void) { persist(); model_free(&S.m); }
void app_resize(int w, int h, float scale) { if (S.kb_on && h != S.H_px) S.reveal = 1; S.W_px = w; S.H_px = h; S.g.w = w; S.g.h = h; S.g.s = scale; S.W = w / scale; S.H = h / scale; }
int app_tick(long now) {
    int redraw = 0; long old = S.now; S.now = now;
    if (S.sess.state == S_RUNNING) { session_tick(&S.sess, now); if (session_limit_reached(&S.sess) && !S.limit_banner) S.limit_banner = 1; if (now != old) redraw = 1; }
    if (S.toast[0] && now >= S.toast_until) { S.toast[0] = 0; redraw = 1; }
    return redraw;
}
int app_animating(void) { return S.vel > 0.02f || S.vel < -0.02f; }
int app_needs_timer(void) { return S.sess.state == S_RUNNING || (S.toast[0] && S.toast_until > S.now); }
int app_back(void) {
    if (S.dialog) { S.dialog = 0; return 1; } if (S.kb_on) { kb_hide(); return 1; }
    if (S.scr >= SC_DETAIL) { handle(A_BACK, 0); return 1; } if (S.scr != SC_HOME) { goto_scr(SC_HOME); return 1; } return 0;
}
/* fling: exponential decay, ~60 fps independent */
int app_frame(long ms) {
    long dt = S.frame_ms ? ms - S.frame_ms : 16; S.frame_ms = ms; if (dt < 1) dt = 1; if (dt > 50) dt = 50;
    if (!app_animating()) { S.vel = 0; S.frame_ms = 0; return 0; }
    float *sc = &S.scroll[S.scr]; *sc -= S.vel * dt;
    if (*sc < 0) { *sc = 0; S.vel = 0; } if (*sc > S.maxscroll) { *sc = S.maxscroll; S.vel = 0; }
    float k = 1.0f; for (long i = 0; i < dt; i++) k *= 0.9955f; S.vel *= k;   /* ~0.93 per 16 ms */
    if (!app_animating()) { S.vel = 0; S.frame_ms = 0; }
    return 1;
}
void app_text_changed(const char *u) {
    if (!S.kb_on) return;
    char *t = S.tb[S.kt]; int cap = S.tcap[S.kt]; size_t n = strlen(u);
    if ((int)n > cap - 1) { n = (size_t)cap - 1; while (n > 0 && ((unsigned char)u[n] & 0xC0) == 0x80) n--; }   /* never cut a UTF-8 char */
    memcpy(t, u, n); t[n] = 0; snprintf(S.jtext, sizeof S.jtext, "%s", t);
}
void app_input_done(void) { kb_hide(); }
int app_hit_input(float px, float py) { return S.kb_on && S.lvis && S.lw > 0 && px >= S.lx && px <= S.lx + S.lw && py >= S.ly && py <= S.ly + S.lh; }
void app_keyboard_height(int px) {
    S.kbh_px = px;
    if (px > 0) { S.kb_seen = 1; S.reveal = 1; }
    else if (S.kb_on && S.kb_seen) kb_hide();       /* user dismissed the keyboard (back/swipe) */
}
void app_debug_goto(int screen, int arg) { if (screen == SC_DETAIL) open_detail(arg); else goto_scr(screen); }
static void draw_screen(void) {
    S.nh = 0; gfx_clear(&S.g, C_BG); float ab = area_bottom(); S.maxscroll = 0; S.field_seen = 0; clipdp(0, ab);
    switch (S.scr) {
    case SC_HOME: scr_home(); break; case SC_LIB: scr_lib(); break; case SC_QUEUE: scr_queue(); break; case SC_SESS: scr_sess(); break;
    case SC_DETAIL: scr_detail(); break; case SC_ADD: scr_add(); break; case SC_LINK: scr_link(); break; case SC_BULK: scr_bulk(); break;
    }
    float *sc = &S.scroll[S.scr]; if (S.maxscroll < 0) S.maxscroll = 0; if (*sc > S.maxscroll) *sc = S.maxscroll; if (*sc < 0) *sc = 0;
    if (S.scr < SC_ADD && !S.kb_on) tabbar();
    overlays();
}
void app_draw(uint32_t *fb) {
    S.g.px = fb; S.redo = 0; draw_screen();
    if (S.redo) { S.redo = 0; draw_screen(); }          /* scroll adjusted to reveal the focused field */
    if (S.kb_on && !S.field_seen && S.lvis) { S.lvis = 0; if (S.pf.input_rect) S.pf.input_rect(S.lx, S.ly, S.lw, S.lh, 0); }
}
void app_touch(int action, float px, float py) { app_touch_ex(action, px, py, 0); }
void app_touch_ex(int action, float px, float py, long t_ms) {
    float x = px / S.g.s, y = py / S.g.s;
    if (action == 0) { S.touching = 1; S.scrolling = 0; S.tx0 = x; S.ty0 = y; S.tlast = y; S.tlast_ms = t_ms; S.vel = 0; S.frame_ms = 0; return; }
    if (!S.touching) return;
    if (action == 1) {
        if (!S.scrolling && (y - S.ty0 > 8 || S.ty0 - y > 8)) S.scrolling = 1;
        if (S.scrolling && !S.dialog) {
            S.scroll[S.scr] -= (y - S.tlast); if (S.scroll[S.scr] < 0) S.scroll[S.scr] = 0; if (S.scroll[S.scr] > S.maxscroll) S.scroll[S.scr] = S.maxscroll;
            long dt = t_ms - S.tlast_ms; if (t_ms && dt > 0) { float v = (y - S.tlast) / (float)dt; S.vel = S.vel * 0.4f + v * 0.6f; }   /* dp/ms, smoothed */
        }
        S.tlast = y; S.tlast_ms = t_ms; return;
    }
    S.touching = 0;
    if (S.scrolling) { if (t_ms && S.tlast_ms && t_ms - S.tlast_ms > 80) S.vel = 0; if (S.dialog || S.vel > 4 || S.vel < -4) S.vel = 0; return; }
    S.vel = 0;
    for (int i = S.nh - 1; i >= 0; i--) {
        Hit *h = &S.hits[i];
        if (x >= h->x && x <= h->x + h->w && y >= h->y && y <= h->y + h->h && y >= h->c0 && y <= h->c1) { handle(h->act, h->arg); sync_input(); return; }
    }
    if (S.kb_on) kb_hide();       /* tap on empty space dismisses the keyboard */
}
void *app_debug_model(void) { return &S.m; }

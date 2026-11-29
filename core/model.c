#include "model.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
const char *TYPE_NAMES[NUM_TYPES] = {"Book", "Article", "Movie", "TV Show", "Anime", "Manga", "Manhwa", "Webtoon", "Video", "Podcast"};
static void cp(char *d, size_t n, const char *s) { strncpy(d, s ? s : "", n - 1); d[n - 1] = 0; }
int model_type_is_video(int t) { return t == 2 || t == 3 || t == 4 || t == 8 || t == 9; }
const char *model_unit_word(const Content *c) { return model_type_is_video(c->type) ? "Ep" : "Ch"; }
int model_init(Model *m) { memset(m, 0, sizeof *m); m->next_id = 1; return queue_init(&m->q, 16); }
void model_free(Model *m) {
    for (int i = 0; i < m->n; i++) free(m->c[i].ch);
    free(m->c); free(m->hist); free(m->sess); queue_free(&m->q); memset(m, 0, sizeof *m);
}
static void *grow(void *p, int *cap, int n, size_t sz) {
    if (n < *cap) return p;
    int nc = *cap ? *cap * 2 : 8;
    void *np = realloc(p, (size_t)nc * sz);
    if (np) *cap = nc;
    return np;
}
int model_find(const Model *m, long id) { for (int i = 0; i < m->n; i++) if (m->c[i].id == id) return i; return -1; }
int model_add_content(Model *m, const char *title, int type, int units, long now) {
    if (!title || !*title || type < 0 || type >= NUM_TYPES || units < 1 || units > 2000) return -1;
    Content *nc = grow(m->c, &m->cap, m->n, sizeof *m->c); if (!nc) return -1; m->c = nc;
    Content *c = &m->c[m->n]; memset(c, 0, sizeof *c);
    c->ch = calloc((size_t)units, sizeof *c->ch); if (!c->ch) return -1;
    c->id = m->next_id++; c->type = type; c->n = c->cap = units; c->added = now; cp(c->title, sizeof c->title, title);
    for (int i = 0; i < units; i++) { c->ch[i].id = m->next_id++; snprintf(c->ch[i].label, sizeof c->ch[i].label, "%s %d", model_unit_word(c), i + 1); }
    return m->n++;
}
int model_delete_content(Model *m, int ci) {
    if (ci < 0 || ci >= m->n) return -1;
    long id = m->c[ci].id;
    for (size_t i = 0; i < queue_size(&m->q);) { QueueEntry *e = queue_at(&m->q, i); if (e->content_id == id) queue_remove_id(&m->q, e->id); else i++; }
    free(m->c[ci].ch); memmove(&m->c[ci], &m->c[ci + 1], (size_t)(m->n - ci - 1) * sizeof *m->c); m->n--; return 0;
}
static void resync(Model *m, int ci, int chi) { /* queue entries follow link changes */
    Content *c = &m->c[ci];
    for (size_t i = 0; i < queue_size(&m->q); i++) {
        QueueEntry *e = queue_at(&m->q, i);
        if (e->content_id != c->id || strcmp(e->unit, c->ch[chi].label)) continue;
        cp(e->url, sizeof e->url, c->ch[chi].url);
        if (e->status == Q_UNAVAILABLE && *e->url) e->status = Q_WAITING;
        if (!*e->url && e->status != Q_COMPLETED) e->status = Q_UNAVAILABLE;
    }
}
int model_set_url(Model *m, int ci, int chi, const char *url) {
    if (ci < 0 || ci >= m->n || chi < 0 || chi >= m->c[ci].n) return -1;
    if (url && *url && !links_validate(url)) return -1;
    cp(m->c[ci].ch[chi].url, 512, url); resync(m, ci, chi); return 0;
}
int model_apply_links(Model *m, int ci, const int *chi, const LinkMap *map, int n) {
    if (ci < 0 || ci >= m->n) return -1;
    for (int k = 0; k < n; k++) if (map[k].state == LINK_INVALID || chi[k] < 0 || chi[k] >= m->c[ci].n) return -1;
    for (int k = 0; k < n; k++) if (map[k].state == LINK_OK) model_set_url(m, ci, chi[k], map[k].url);
    return 0;
}
int model_enqueue(Model *m, int ci, const unsigned char *sel, long now) {
    if (ci < 0 || ci >= m->n) return 0;
    Content *c = &m->c[ci]; int added = 0;
    for (int i = 0; i < c->n; i++) {
        if (!sel[i] || c->ch[i].done) continue;
        int dup = 0;
        for (size_t k = 0; k < queue_size(&m->q); k++) { QueueEntry *e = queue_at(&m->q, k); if (e->content_id == c->id && !strcmp(e->unit, c->ch[i].label)) dup = 1; }
        if (dup) continue;
        QueueEntry e; memset(&e, 0, sizeof e);
        e.id = m->next_id++; e.content_id = c->id; e.created = now; cp(e.title, sizeof e.title, c->title);
        cp(e.type, sizeof e.type, TYPE_NAMES[c->type]); cp(e.unit, sizeof e.unit, c->ch[i].label); cp(e.url, sizeof e.url, c->ch[i].url);
        e.pos_sec = c->ch[i].pos; e.dur_sec = c->ch[i].dur; e.status = *e.url ? Q_WAITING : Q_UNAVAILABLE;
        if (queue_enqueue(&m->q, &e)) break;
        added++;
    }
    return added;
}
static QueueEntry *qfind(Model *m, long qid) { for (size_t i = 0; i < queue_size(&m->q); i++) { QueueEntry *e = queue_at(&m->q, i); if (e->id == qid) return e; } return NULL; }
int model_queue_open(Model *m, long qid, long now) {
    QueueEntry *e = qfind(m, qid); if (!e || !*e->url) return -1;
    e->status = Q_IN_PROGRESS; e->last_open = now; return 0;   /* stays in queue */
}
int model_queue_pause(Model *m, long qid) { QueueEntry *e = qfind(m, qid); if (!e) return -1; if (e->status == Q_IN_PROGRESS) e->status = Q_PAUSED; return 0; }
int model_queue_bump(Model *m, long qid, double d) {
    QueueEntry *e = qfind(m, qid); if (!e) return -1;
    if (e->dur_sec <= 0) { e->dur_sec = 100; e->pos_sec = 0; }  /* manual mode: pos is percent */
    e->pos_sec += d; if (e->pos_sec < 0) e->pos_sec = 0; if (e->pos_sec > e->dur_sec) e->pos_sec = e->dur_sec;
    int ci = model_find(m, e->content_id);
    if (ci >= 0) for (int i = 0; i < m->c[ci].n; i++) if (!strcmp(m->c[ci].ch[i].label, e->unit)) { m->c[ci].ch[i].pos = e->pos_sec; m->c[ci].ch[i].dur = e->dur_sec; }
    return 0;
}
int model_queue_complete(Model *m, long qid, long now) {
    QueueEntry *e = qfind(m, qid); if (!e) return -1;
    HistItem *h = grow(m->hist, &m->caphist, m->nhist, sizeof *m->hist); if (!h) return -1; m->hist = h;
    HistItem *it = &m->hist[m->nhist++]; it->content_id = e->content_id; it->at = now; cp(it->title, 96, e->title); cp(it->unit, 32, e->unit);
    int ci = model_find(m, e->content_id);
    if (ci >= 0) for (int i = 0; i < m->c[ci].n; i++) if (!strcmp(m->c[ci].ch[i].label, e->unit)) { m->c[ci].ch[i].done = 1; if (m->c[ci].ch[i].dur > 0) m->c[ci].ch[i].pos = m->c[ci].ch[i].dur; }
    return queue_remove_id(&m->q, qid);
}
int model_toggle_done(Model *m, int ci, int chi, long now) {
    (void)now; if (ci < 0 || ci >= m->n || chi < 0 || chi >= m->c[ci].n) return -1;
    m->c[ci].ch[chi].done ^= 1; return 0;   /* each unit independent; never completes the series implicitly */
}
int model_session_save(Model *m, const Session *s, long start) {
    SessItem *p = grow(m->sess, &m->capsess, m->nsess, sizeof *m->sess); if (!p) return -1; m->sess = p;
    m->sess[m->nsess++] = (SessItem){s->content_id, start, s->planned_sec, s->elapsed_sec}; return 0;
}
/* ---- persistence: tab-separated lines, queue order = line order ---- */
int model_save(const Model *m, const char *path) {
    char tmp[700]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w"); if (!f) return -1;
    fprintf(f, "V\t1\t%ld\n", m->next_id);
    for (int i = 0; i < m->n; i++) {
        const Content *c = &m->c[i]; fprintf(f, "C\t%ld\t%d\t%ld\t%d\t%s\n", c->id, c->type, c->added, c->n, c->title);
        for (int k = 0; k < c->n; k++) { const Chapter *h = &c->ch[k]; fprintf(f, "H\t%ld\t%s\t%.3f\t%.3f\t%d\t%s\n", h->id, h->label, h->pos, h->dur, h->done, h->url); }
    }
    for (size_t i = 0; i < queue_size((Queue *)&m->q); i++) {
        const QueueEntry *e = queue_at((Queue *)&m->q, i);
        fprintf(f, "Q\t%ld\t%ld\t%ld\t%ld\t%d\t%.3f\t%.3f\t%d\t%s\t%s\t%s\t%s\n", e->id, e->content_id, e->created, e->last_open, e->season, e->pos_sec, e->dur_sec, (int)e->status, e->type, e->unit, e->title, e->url);
    }
    for (int i = 0; i < m->nhist; i++) fprintf(f, "Y\t%ld\t%ld\t%s\t%s\n", m->hist[i].content_id, m->hist[i].at, m->hist[i].unit, m->hist[i].title);
    for (int i = 0; i < m->nsess; i++) fprintf(f, "S\t%ld\t%ld\t%ld\t%ld\n", m->sess[i].content_id, m->sess[i].start, m->sess[i].planned, m->sess[i].actual);
    if (fflush(f) || ferror(f)) { fclose(f); remove(tmp); return -1; }
    fclose(f); return rename(tmp, path);
}
static char *fld(char **p) { char *s = *p; if (!s) return ""; char *t = strchr(s, '\t'); if (t) { *t = 0; *p = t + 1; } else *p = NULL; return s; }
int model_load(Model *m, const char *path) {
    FILE *f = fopen(path, "r"); if (!f) return 0;   /* no file yet = empty library, not an error */
    char line[1400]; Content *cur = NULL; int hi = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0; char *p = line + 2; char t = line[0];
        if (t == 'V') { fld(&p); m->next_id = atol(fld(&p)); }
        else if (t == 'C') {
            long id = atol(fld(&p)); int type = atoi(fld(&p)); long added = atol(fld(&p)); int n = atoi(fld(&p));
            if (type < 0 || type >= NUM_TYPES || n < 0 || n > 2000) { fclose(f); return -1; }
            Content *nc = grow(m->c, &m->cap, m->n, sizeof *m->c); if (!nc) { fclose(f); return -1; } m->c = nc;
            cur = &m->c[m->n++]; memset(cur, 0, sizeof *cur); cur->id = id; cur->type = type; cur->added = added;
            cur->ch = calloc((size_t)(n ? n : 1), sizeof *cur->ch); cur->n = cur->cap = n; cp(cur->title, 96, fld(&p)); hi = 0;
        } else if (t == 'H' && cur && hi < cur->n) {
            Chapter *h = &cur->ch[hi++]; h->id = atol(fld(&p)); cp(h->label, 32, fld(&p)); h->pos = atof(fld(&p)); h->dur = atof(fld(&p)); h->done = atoi(fld(&p)); cp(h->url, 512, fld(&p));
        } else if (t == 'Q') {
            QueueEntry e; memset(&e, 0, sizeof e);
            e.id = atol(fld(&p)); e.content_id = atol(fld(&p)); e.created = atol(fld(&p)); e.last_open = atol(fld(&p)); e.season = atoi(fld(&p));
            e.pos_sec = atof(fld(&p)); e.dur_sec = atof(fld(&p)); e.status = (QStatus)atoi(fld(&p));
            cp(e.type, 24, fld(&p)); cp(e.unit, 32, fld(&p)); cp(e.title, 128, fld(&p)); cp(e.url, 512, fld(&p));
            if (queue_enqueue(&m->q, &e)) { fclose(f); return -1; }
        } else if (t == 'Y') {
            HistItem *h = grow(m->hist, &m->caphist, m->nhist, sizeof *m->hist); if (!h) { fclose(f); return -1; } m->hist = h;
            HistItem *it = &m->hist[m->nhist++]; it->content_id = atol(fld(&p)); it->at = atol(fld(&p)); cp(it->unit, 32, fld(&p)); cp(it->title, 96, fld(&p));
        } else if (t == 'S') {
            SessItem *s = grow(m->sess, &m->capsess, m->nsess, sizeof *m->sess); if (!s) { fclose(f); return -1; } m->sess = s;
            m->sess[m->nsess++] = (SessItem){atol(fld(&p)), atol(fld(&p)), atol(fld(&p)), atol(fld(&p))};
        }
    }
    fclose(f); return 0;
}

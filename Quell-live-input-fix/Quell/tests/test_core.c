#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../core/queue.h"
#include "../core/progress.h"
#include "../core/links.h"
#include "../core/sessions.h"
#include "../core/model.h"
#include <stdio.h>
static int passed;
#define T(name) static void name(void)
#define RUN(name) do { name(); passed++; printf("PASS %s\n", #name); } while (0)
static QueueEntry mk(long id) { QueueEntry e; memset(&e, 0, sizeof e); e.id = id; snprintf(e.title, sizeof e.title, "Item %ld", id); return e; }

T(queue_fifo_order) {
    Queue q; assert(queue_init(&q, 2) == 0); assert(queue_is_empty(&q));
    assert(!queue_front(&q) && !queue_rear(&q)); QueueEntry o; assert(queue_dequeue(&q, &o) == -1);
    for (long i = 1; i <= 50; i++) { QueueEntry e = mk(i); assert(queue_enqueue(&q, &e) == 0); } /* forces growth */
    assert(queue_size(&q) == 50 && queue_front(&q)->id == 1 && queue_rear(&q)->id == 50);
    for (long i = 1; i <= 50; i++) { assert(queue_dequeue(&q, &o) == 0); assert(o.id == i); }
    assert(queue_is_empty(&q)); queue_free(&q);
}
T(queue_wraparound_and_remove_move) {
    Queue q; queue_init(&q, 4); QueueEntry o;
    for (long i = 1; i <= 4; i++) { QueueEntry e = mk(i); queue_enqueue(&q, &e); }
    queue_dequeue(&q, &o); queue_dequeue(&q, &o); /* head advanced */
    for (long i = 5; i <= 6; i++) { QueueEntry e = mk(i); queue_enqueue(&q, &e); } /* wraps */
    assert(queue_size(&q) == 4 && queue_at(&q, 0)->id == 3 && queue_at(&q, 3)->id == 6);
    assert(queue_remove_id(&q, 4) == 0 && queue_at(&q, 1)->id == 5 && queue_remove_id(&q, 99) == -1);
    assert(queue_move(&q, 2, 0) == 0 && queue_at(&q, 0)->id == 6 && queue_at(&q, 1)->id == 3);
    queue_clear(&q); assert(queue_is_empty(&q)); queue_free(&q);
}
T(progress_math) {
    assert(fabs(progress_percent(30, 60) - 50) < 1e-9);
    assert(fabs(progress_percent(12, 24) - 50) < 1e-9);
    assert(progress_percent(5, 0) == -1 && progress_percent(5, -1) == -1 && progress_percent(-1, 10) == -1);
    assert(progress_percent(0, 10) == 0 && progress_percent(10, 10) == 100 && progress_percent(99, 10) == 100);
    assert(progress_is_complete(10, 10) && !progress_is_complete(9, 10));
    assert(progress_remaining(30, 60) == 30 && progress_remaining(70, 60) == 0 && progress_remaining(1, 0) == -1);
}
T(link_validation) {
    assert(links_validate("https://example.com/ep/1")); assert(links_validate("http://a.b"));
    assert(!links_validate("")); assert(!links_validate("ftp://x.com")); assert(!links_validate("https://"));
    assert(!links_validate("https://exa mple.com")); assert(!links_validate("example.com")); assert(!links_validate(NULL));
}
T(bulk_mapping) {
    LinkMap m[3]; size_t ex;
    links_bulk_preview("https://a.com/1\n\n  https://a.com/2  \nnot a url\nhttps://a.com/4\n", 3, m, &ex);
    assert(m[0].state == LINK_OK && m[1].state == LINK_OK && m[2].state == LINK_INVALID && ex == 1);
    assert(!strcmp(m[1].url, "https://a.com/2"));
    links_bulk_preview("https://a.com/1", 3, m, &ex);
    assert(m[0].state == LINK_OK && m[1].state == LINK_MISSING && m[2].state == LINK_MISSING && ex == 0);
    links_bulk_preview("https://a.com/1\nhttps://a.com/2", 2, m, &ex);
    assert(links_swap(m, 2, 0, 1) == 0 && !strcmp(m[0].url, "https://a.com/2") && links_swap(m, 2, 0, 5) == -1);
}
T(selection) {
    unsigned char s[20];
    assert(selection_parse("1-5,8,10-12", 20, s) == 9 && s[0] && s[4] && !s[5] && s[7] && s[11]);
    assert(selection_parse("all", 20, s) == 20); assert(selection_parse("", 20, s) == 0);
    assert(selection_parse("0", 20, s) == -1 && selection_parse("21", 20, s) == -1 && selection_parse("5-2", 20, s) == -1 && selection_parse("a", 20, s) == -1);
    assert(selection_parse("7", 20, s) == 1); /* custom quantity beyond 1..5 */
}
T(session_timing) {
    assert(SESSION_PRESETS_MIN[0] == 20 && SESSION_PRESETS_MIN[4] == 90);
    Session s; session_start(&s, 1800, 7, 1000);
    session_tick(&s, 1600); assert(s.elapsed_sec == 600 && session_remaining(&s) == 1200 && !session_limit_reached(&s));
    session_pause(&s, 1700); session_tick(&s, 5000); assert(s.elapsed_sec == 700); /* paused: no accrual */
    session_resume(&s, 5000); session_tick(&s, 6200);
    assert(s.elapsed_sec == 1900 && session_remaining(&s) == 0);
    assert(session_limit_reached(&s) == 1 && session_limit_reached(&s) == 0); /* notify once */
    session_stop(&s, 6300); assert(s.state == S_STOPPED);
}

T(model_flow_and_persistence) {
    Model m; assert(model_init(&m) == 0);
    int ci = model_add_content(&m, "Solo Leveling", 6, 12, 1000); assert(ci == 0 && m.c[0].n == 12);
    assert(model_add_content(&m, "", 0, 1, 0) == -1);
    assert(model_set_url(&m, ci, 0, "https://x.com/c1") == 0 && model_set_url(&m, ci, 1, "nope") == -1);
    unsigned char sel[12] = {0}; assert(selection_parse("1-3", 12, sel) == 3);
    assert(model_enqueue(&m, ci, sel, 1001) == 3 && model_enqueue(&m, ci, sel, 1002) == 0); /* dupes skipped */
    assert(queue_at(&m.q, 0)->status == Q_WAITING && queue_at(&m.q, 1)->status == Q_UNAVAILABLE);
    assert(model_set_url(&m, ci, 1, "https://x.com/c2") == 0 && queue_at(&m.q, 1)->status == Q_WAITING); /* resync */
    long first = queue_front(&m.q)->id;
    assert(model_queue_open(&m, first, 1003) == 0 && queue_size(&m.q) == 3 && queue_front(&m.q)->id == first); /* open keeps it queued */
    assert(model_queue_open(&m, queue_at(&m.q, 2)->id, 1) == -1);  /* no link -> cannot open */
    assert(model_queue_bump(&m, first, 30) == 0 && fabs(progress_percent(queue_front(&m.q)->pos_sec, queue_front(&m.q)->dur_sec) - 30) < 1e-9);
    LinkMap lm[2]; int idx[2] = {3, 4}; size_t ex; links_bulk_preview("https://x.com/a\nbad", 2, lm, &ex);
    assert(model_apply_links(&m, ci, idx, lm, 2) == -1 && m.c[0].ch[3].url[0] == 0); /* all-or-nothing */
    assert(model_save(&m, "/tmp/quell_test.db") == 0);
    Model r; model_init(&r); assert(model_load(&r, "/tmp/quell_test.db") == 0);
    assert(r.n == 1 && !strcmp(r.c[0].title, "Solo Leveling") && queue_size(&r.q) == 3);
    assert(queue_front(&r.q)->id == first && queue_front(&r.q)->status == Q_IN_PROGRESS && !strcmp(r.c[0].ch[0].url, "https://x.com/c1"));
    assert(model_queue_complete(&r, first, 2000) == 0 && queue_size(&r.q) == 2 && r.nhist == 1 && r.c[0].ch[0].done && !r.c[0].ch[1].done);
    assert(model_delete_content(&r, 0) == 0 && r.n == 0 && queue_is_empty(&r.q));
    model_free(&r); model_free(&m); remove("/tmp/quell_test.db");
}
int main(void) {
    RUN(queue_fifo_order); RUN(queue_wraparound_and_remove_move); RUN(progress_math);
    RUN(link_validation); RUN(bulk_mapping); RUN(selection); RUN(session_timing); RUN(model_flow_and_persistence);
    printf("%d/8 test groups passed\n", passed); return 0;
}

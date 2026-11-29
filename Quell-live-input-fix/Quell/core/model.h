/* In-memory library model + text-file persistence. UI-independent and host-testable. */
#ifndef QUELL_MODEL_H
#define QUELL_MODEL_H
#include "queue.h"
#include "links.h"
#include "sessions.h"
#define NUM_TYPES 10
extern const char *TYPE_NAMES[NUM_TYPES];
typedef struct { long id; char label[32]; char url[512]; double pos, dur; int done; } Chapter;
typedef struct { long id; int type; char title[96]; Chapter *ch; int n, cap; long added; } Content;
typedef struct { long content_id, at; char title[96], unit[32]; } HistItem;
typedef struct { long content_id, start, planned, actual; } SessItem;
typedef struct {
    Content *c; int n, cap;
    Queue q;
    HistItem *hist; int nhist, caphist;
    SessItem *sess; int nsess, capsess;
    long next_id;
} Model;
int  model_init(Model *m);
void model_free(Model *m);
int  model_type_is_video(int type);                       /* unit label "Ep" vs "Ch" */
int  model_add_content(Model *m, const char *title, int type, int units, long now); /* index or -1 */
int  model_delete_content(Model *m, int ci);               /* also purges its queue entries */
int  model_set_url(Model *m, int ci, int chi, const char *url); /* ""=clear; 0 ok, -1 invalid */
/* All-or-nothing: rejects if any slot is LINK_INVALID. chi[k] gets m[k] when LINK_OK. */
int  model_apply_links(Model *m, int ci, const int *chi, const LinkMap *map, int n);
int  model_enqueue(Model *m, int ci, const unsigned char *sel, long now); /* returns #added; skips dupes */
int  model_queue_open(Model *m, long qid, long now);       /* -> IN_PROGRESS, last_open; no dequeue */
int  model_queue_pause(Model *m, long qid);
int  model_queue_bump(Model *m, long qid, double delta_pct); /* manual progress, 0..100 */
int  model_queue_complete(Model *m, long qid, long now);   /* deliberate completion -> history */
int  model_toggle_done(Model *m, int ci, int chi, long now);
int  model_session_save(Model *m, const Session *s, long start);
int  model_find(const Model *m, long content_id);
const char *model_unit_word(const Content *c);
int  model_save(const Model *m, const char *path);         /* atomic (tmp+rename) */
int  model_load(Model *m, const char *path);
#endif

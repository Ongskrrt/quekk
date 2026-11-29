/* Quell FIFO queue: circular array, grows on demand. Items go in at the rear,
 * come out at the front. Chosen over a linked list for cache locality and
 * O(1) index access (needed by the UI list and by SQLite sequence numbers). */
#ifndef QUELL_QUEUE_H
#define QUELL_QUEUE_H
#include <stddef.h>
typedef enum { Q_WAITING, Q_IN_PROGRESS, Q_PAUSED, Q_COMPLETED, Q_UNAVAILABLE } QStatus;
typedef struct {
    long id, content_id, created, last_open; /* unix seconds */
    char title[128], type[24], unit[32]; /* unit = "Ch 5", "S1E3" ... */
    int season;
    char url[512], provider[48];
    double pos_sec, dur_sec;
    QStatus status;
} QueueEntry;
typedef struct { QueueEntry *buf; size_t cap, head, size; } Queue;

int  queue_init(Queue *q, size_t cap);           /* 0 ok, -1 alloc fail */
void queue_free(Queue *q);
int  queue_enqueue(Queue *q, const QueueEntry *e); /* rear; 0 ok, -1 fail */
int  queue_dequeue(Queue *q, QueueEntry *out);     /* front; -1 if empty */
const QueueEntry *queue_front(const Queue *q);     /* NULL if empty */
const QueueEntry *queue_rear(const Queue *q);
QueueEntry *queue_at(Queue *q, size_t i);          /* traverse: 0 = front */
size_t queue_size(const Queue *q);
int  queue_is_empty(const Queue *q);
int  queue_remove_id(Queue *q, long id);           /* order of others kept */
int  queue_move(Queue *q, size_t from, size_t to); /* explicit manual reorder */
void queue_clear(Queue *q);
#endif

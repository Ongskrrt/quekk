#include "queue.h"
#include <stdlib.h>
#include <string.h>
static size_t idx(const Queue *q, size_t i) { return (q->head + i) % q->cap; }
int queue_init(Queue *q, size_t cap) {
    if (!cap) cap = 16;
    q->buf = calloc(cap, sizeof *q->buf);
    q->cap = q->buf ? cap : 0; q->head = q->size = 0;
    return q->buf ? 0 : -1;
}
void queue_free(Queue *q) { free(q->buf); q->buf = NULL; q->cap = q->head = q->size = 0; }
static int grow(Queue *q) {
    size_t ncap = q->cap * 2;
    QueueEntry *nb = calloc(ncap, sizeof *nb);
    if (!nb) return -1;
    for (size_t i = 0; i < q->size; i++) nb[i] = q->buf[idx(q, i)];
    free(q->buf); q->buf = nb; q->cap = ncap; q->head = 0;
    return 0;
}
int queue_enqueue(Queue *q, const QueueEntry *e) {
    if (!q->buf || !e) return -1;
    if (q->size == q->cap && grow(q) != 0) return -1;
    q->buf[idx(q, q->size)] = *e; q->size++;
    return 0;
}
int queue_dequeue(Queue *q, QueueEntry *out) {
    if (!q->size) return -1;
    if (out) *out = q->buf[q->head];
    q->head = (q->head + 1) % q->cap; q->size--;
    return 0;
}
const QueueEntry *queue_front(const Queue *q) { return q->size ? &q->buf[q->head] : NULL; }
const QueueEntry *queue_rear(const Queue *q) { return q->size ? &q->buf[idx(q, q->size - 1)] : NULL; }
QueueEntry *queue_at(Queue *q, size_t i) { return i < q->size ? &q->buf[idx(q, i)] : NULL; }
size_t queue_size(const Queue *q) { return q->size; }
int queue_is_empty(const Queue *q) { return q->size == 0; }
int queue_remove_id(Queue *q, long id) {
    for (size_t i = 0; i < q->size; i++)
        if (q->buf[idx(q, i)].id == id) {
            for (size_t j = i; j + 1 < q->size; j++) q->buf[idx(q, j)] = q->buf[idx(q, j + 1)];
            q->size--; return 0;
        }
    return -1;
}
int queue_move(Queue *q, size_t from, size_t to) {
    if (from >= q->size || to >= q->size) return -1;
    QueueEntry t = q->buf[idx(q, from)];
    if (from < to) for (size_t j = from; j < to; j++) q->buf[idx(q, j)] = q->buf[idx(q, j + 1)];
    else for (size_t j = from; j > to; j--) q->buf[idx(q, j)] = q->buf[idx(q, j - 1)];
    q->buf[idx(q, to)] = t; return 0;
}
void queue_clear(Queue *q) { q->head = q->size = 0; }

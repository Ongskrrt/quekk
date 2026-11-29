/* SQLite persistence. NOTE: written against the sqlite3 C API but NOT compiled
 * or tested in the authoring sandbox (no sqlite3.h available). */
#ifndef QUELL_DATABASE_H
#define QUELL_DATABASE_H
#include <sqlite3.h>
#include "queue.h"
#include "links.h"
int  db_open(sqlite3 **db, const char *path);   /* enables foreign keys, runs schema */
void db_close(sqlite3 *db);
long db_add_content(sqlite3 *db, const char *title, const char *type, const char *notes, const char *provider);
long db_add_chapter(sqlite3 *db, long content_id, int season, int number, const char *label);
int  db_set_chapter_url(sqlite3 *db, long chapter_id, const char *url); /* NULL clears */
/* Commit a previewed bulk mapping atomically: all slots or none. Rejects INVALID slots. */
int  db_assign_bulk(sqlite3 *db, const long *chapter_ids, const LinkMap *m, size_t n);
int  db_save_queue(sqlite3 *db, Queue *q);   /* transaction; order stored in seq */
int  db_load_queue(sqlite3 *db, Queue *q);   /* ORDER BY seq */
int  db_complete_entry(sqlite3 *db, long queue_id, long now); /* queue -> completion_history */
int  db_save_session(sqlite3 *db, long content_id, long start, long planned, long actual);
#endif

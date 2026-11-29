#include "database.h"
#include <string.h>
static const char *SCHEMA =
"PRAGMA foreign_keys=ON;"
"CREATE TABLE IF NOT EXISTS contents(id INTEGER PRIMARY KEY, title TEXT NOT NULL, type TEXT NOT NULL, notes TEXT, provider TEXT, cover TEXT, created INTEGER DEFAULT (strftime('%s','now')));"
"CREATE TABLE IF NOT EXISTS chapters(id INTEGER PRIMARY KEY, content_id INTEGER NOT NULL REFERENCES contents(id) ON DELETE CASCADE, season INTEGER DEFAULT 0, number INTEGER NOT NULL, label TEXT, url TEXT, pos_sec REAL DEFAULT 0, dur_sec REAL DEFAULT 0, completed INTEGER DEFAULT 0);"
"CREATE TABLE IF NOT EXISTS queue_entries(id INTEGER PRIMARY KEY, seq INTEGER NOT NULL, content_id INTEGER REFERENCES contents(id) ON DELETE CASCADE, title TEXT, type TEXT, unit TEXT, season INTEGER, url TEXT, provider TEXT, pos_sec REAL, dur_sec REAL, created INTEGER, status INTEGER);"
"CREATE TABLE IF NOT EXISTS collections(id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE);"
"CREATE TABLE IF NOT EXISTS collection_items(collection_id INTEGER REFERENCES collections(id) ON DELETE CASCADE, content_id INTEGER REFERENCES contents(id) ON DELETE CASCADE, PRIMARY KEY(collection_id,content_id));"
"CREATE TABLE IF NOT EXISTS sessions(id INTEGER PRIMARY KEY, content_id INTEGER REFERENCES contents(id) ON DELETE SET NULL, started INTEGER, planned_sec INTEGER, actual_sec INTEGER);"
"CREATE TABLE IF NOT EXISTS completion_history(id INTEGER PRIMARY KEY, content_id INTEGER, title TEXT, unit TEXT, completed_at INTEGER);";

int db_open(sqlite3 **db, const char *path) {
    if (sqlite3_open(path, db) != SQLITE_OK) return -1;
    return sqlite3_exec(*db, SCHEMA, 0, 0, 0) == SQLITE_OK ? 0 : -1;
}
void db_close(sqlite3 *db) { sqlite3_close(db); }
static int run(sqlite3 *db, const char *sql) { return sqlite3_exec(db, sql, 0, 0, 0) == SQLITE_OK ? 0 : -1; }

long db_add_content(sqlite3 *db, const char *t, const char *ty, const char *n, const char *p) {
    sqlite3_stmt *s; if (sqlite3_prepare_v2(db, "INSERT INTO contents(title,type,notes,provider) VALUES(?,?,?,?)", -1, &s, 0)) return -1;
    sqlite3_bind_text(s, 1, t, -1, SQLITE_STATIC); sqlite3_bind_text(s, 2, ty, -1, SQLITE_STATIC);
    sqlite3_bind_text(s, 3, n, -1, SQLITE_STATIC); sqlite3_bind_text(s, 4, p, -1, SQLITE_STATIC);
    int rc = sqlite3_step(s); sqlite3_finalize(s);
    return rc == SQLITE_DONE ? (long)sqlite3_last_insert_rowid(db) : -1;
}
long db_add_chapter(sqlite3 *db, long cid, int season, int num, const char *label) {
    sqlite3_stmt *s; if (sqlite3_prepare_v2(db, "INSERT INTO chapters(content_id,season,number,label) VALUES(?,?,?,?)", -1, &s, 0)) return -1;
    sqlite3_bind_int64(s, 1, cid); sqlite3_bind_int(s, 2, season); sqlite3_bind_int(s, 3, num); sqlite3_bind_text(s, 4, label, -1, SQLITE_STATIC);
    int rc = sqlite3_step(s); sqlite3_finalize(s);
    return rc == SQLITE_DONE ? (long)sqlite3_last_insert_rowid(db) : -1;
}
int db_set_chapter_url(sqlite3 *db, long id, const char *url) {
    if (url && *url && !links_validate(url)) return -1;
    sqlite3_stmt *s; if (sqlite3_prepare_v2(db, "UPDATE chapters SET url=? WHERE id=?", -1, &s, 0)) return -1;
    if (url && *url) sqlite3_bind_text(s, 1, url, -1, SQLITE_STATIC); else sqlite3_bind_null(s, 1);
    sqlite3_bind_int64(s, 2, id); int rc = sqlite3_step(s); sqlite3_finalize(s);
    return rc == SQLITE_DONE && sqlite3_changes(db) == 1 ? 0 : -1;
}
int db_assign_bulk(sqlite3 *db, const long *ids, const LinkMap *m, size_t n) {
    for (size_t i = 0; i < n; i++) if (m[i].state == LINK_INVALID) return -1; /* never save bad links */
    if (run(db, "BEGIN")) return -1;
    for (size_t i = 0; i < n; i++)
        if (m[i].state == LINK_OK && db_set_chapter_url(db, ids[i], m[i].url)) { run(db, "ROLLBACK"); return -1; }
    return run(db, "COMMIT");
}
int db_save_queue(sqlite3 *db, Queue *q) {
    if (run(db, "BEGIN") || run(db, "DELETE FROM queue_entries")) { run(db, "ROLLBACK"); return -1; }
    sqlite3_stmt *s;
    if (sqlite3_prepare_v2(db, "INSERT INTO queue_entries(id,seq,content_id,title,type,unit,season,url,provider,pos_sec,dur_sec,created,status) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)", -1, &s, 0)) { run(db, "ROLLBACK"); return -1; }
    for (size_t i = 0; i < queue_size(q); i++) {
        const QueueEntry *e = queue_at(q, i);
        sqlite3_reset(s); sqlite3_bind_int64(s, 1, e->id); sqlite3_bind_int64(s, 2, (sqlite3_int64)i);
        sqlite3_bind_int64(s, 3, e->content_id); sqlite3_bind_text(s, 4, e->title, -1, SQLITE_STATIC);
        sqlite3_bind_text(s, 5, e->type, -1, SQLITE_STATIC); sqlite3_bind_text(s, 6, e->unit, -1, SQLITE_STATIC);
        sqlite3_bind_int(s, 7, e->season); sqlite3_bind_text(s, 8, e->url, -1, SQLITE_STATIC);
        sqlite3_bind_text(s, 9, e->provider, -1, SQLITE_STATIC); sqlite3_bind_double(s, 10, e->pos_sec);
        sqlite3_bind_double(s, 11, e->dur_sec); sqlite3_bind_int64(s, 12, e->created); sqlite3_bind_int(s, 13, e->status);
        if (sqlite3_step(s) != SQLITE_DONE) { sqlite3_finalize(s); run(db, "ROLLBACK"); return -1; }
    }
    sqlite3_finalize(s); return run(db, "COMMIT");
}
static void cp(char *d, size_t n, const unsigned char *s) { if (!s) s = (const unsigned char *)""; strncpy(d, (const char *)s, n - 1); d[n - 1] = 0; }
int db_load_queue(sqlite3 *db, Queue *q) {
    sqlite3_stmt *s; queue_clear(q);
    if (sqlite3_prepare_v2(db, "SELECT id,content_id,title,type,unit,season,url,provider,pos_sec,dur_sec,created,status FROM queue_entries ORDER BY seq", -1, &s, 0)) return -1;
    while (sqlite3_step(s) == SQLITE_ROW) {
        QueueEntry e; memset(&e, 0, sizeof e);
        e.id = (long)sqlite3_column_int64(s, 0); e.content_id = (long)sqlite3_column_int64(s, 1);
        cp(e.title, sizeof e.title, sqlite3_column_text(s, 2)); cp(e.type, sizeof e.type, sqlite3_column_text(s, 3));
        cp(e.unit, sizeof e.unit, sqlite3_column_text(s, 4)); e.season = sqlite3_column_int(s, 5);
        cp(e.url, sizeof e.url, sqlite3_column_text(s, 6)); cp(e.provider, sizeof e.provider, sqlite3_column_text(s, 7));
        e.pos_sec = sqlite3_column_double(s, 8); e.dur_sec = sqlite3_column_double(s, 9);
        e.created = (long)sqlite3_column_int64(s, 10); e.status = (QStatus)sqlite3_column_int(s, 11);
        if (queue_enqueue(q, &e)) { sqlite3_finalize(s); return -1; }
    }
    sqlite3_finalize(s); return 0;
}
int db_complete_entry(sqlite3 *db, long qid, long now) {
    if (run(db, "BEGIN")) return -1;
    sqlite3_stmt *s; if (sqlite3_prepare_v2(db, "INSERT INTO completion_history(content_id,title,unit,completed_at) SELECT content_id,title,unit,? FROM queue_entries WHERE id=?", -1, &s, 0)) { run(db, "ROLLBACK"); return -1; }
    sqlite3_bind_int64(s, 1, now); sqlite3_bind_int64(s, 2, qid);
    int rc = sqlite3_step(s); sqlite3_finalize(s);
    if (rc != SQLITE_DONE || sqlite3_changes(db) != 1) { run(db, "ROLLBACK"); return -1; }
    if (sqlite3_prepare_v2(db, "DELETE FROM queue_entries WHERE id=?", -1, &s, 0)) { run(db, "ROLLBACK"); return -1; }
    sqlite3_bind_int64(s, 1, qid); rc = sqlite3_step(s); sqlite3_finalize(s);
    return rc == SQLITE_DONE ? run(db, "COMMIT") : (run(db, "ROLLBACK"), -1);
}
int db_save_session(sqlite3 *db, long cid, long start, long planned, long actual) {
    sqlite3_stmt *s; if (sqlite3_prepare_v2(db, "INSERT INTO sessions(content_id,started,planned_sec,actual_sec) VALUES(?,?,?,?)", -1, &s, 0)) return -1;
    sqlite3_bind_int64(s, 1, cid); sqlite3_bind_int64(s, 2, start); sqlite3_bind_int64(s, 3, planned); sqlite3_bind_int64(s, 4, actual);
    int rc = sqlite3_step(s); sqlite3_finalize(s); return rc == SQLITE_DONE ? 0 : -1;
}

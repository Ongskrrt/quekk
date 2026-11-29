#ifndef QUELL_SESSIONS_H
#define QUELL_SESSIONS_H
typedef enum { S_IDLE, S_RUNNING, S_PAUSED, S_STOPPED } SessState;
typedef struct { SessState state; long planned_sec, elapsed_sec, last_tick, content_id; int limit_notified; } Session;
extern const int SESSION_PRESETS_MIN[5]; /* 20,30,45,60,90 */
void session_start(Session *s, long planned_sec, long content_id, long now);
void session_tick(Session *s, long now);   /* returns nothing; check session_limit_reached */
void session_pause(Session *s, long now);
void session_resume(Session *s, long now);
void session_stop(Session *s, long now);
long session_remaining(const Session *s);  /* never < 0 */
/* 1 exactly once, when planned time is first reached -> caller shows notification.
 * Playback of external media is never stopped by Quell. */
int  session_limit_reached(Session *s);
#endif

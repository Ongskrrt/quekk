#include "sessions.h"
#include <string.h>
const int SESSION_PRESETS_MIN[5] = {20, 30, 45, 60, 90};
void session_start(Session *s, long planned, long cid, long now) {
    memset(s, 0, sizeof *s); s->state = S_RUNNING; s->planned_sec = planned; s->content_id = cid; s->last_tick = now;
}
void session_tick(Session *s, long now) {
    if (s->state == S_RUNNING && now > s->last_tick) s->elapsed_sec += now - s->last_tick;
    s->last_tick = now;
}
void session_pause(Session *s, long now) { session_tick(s, now); if (s->state == S_RUNNING) s->state = S_PAUSED; }
void session_resume(Session *s, long now) { if (s->state == S_PAUSED) { s->state = S_RUNNING; s->last_tick = now; } }
void session_stop(Session *s, long now) { session_tick(s, now); s->state = S_STOPPED; }
long session_remaining(const Session *s) { long r = s->planned_sec - s->elapsed_sec; return r > 0 ? r : 0; }
int session_limit_reached(Session *s) {
    if (!s->limit_notified && s->planned_sec > 0 && s->elapsed_sec >= s->planned_sec) { s->limit_notified = 1; return 1; }
    return 0;
}

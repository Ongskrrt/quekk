#ifndef QUELL_PROGRESS_H
#define QUELL_PROGRESS_H
/* pct = pos/dur*100, clamped to 0..100. Returns -1 if dur<=0 or pos<0 (unknown). */
double progress_percent(double pos, double dur);
/* remaining seconds, or -1 if unknown */
double progress_remaining(double pos, double dur);
int    progress_is_complete(double pos, double dur); /* pct >= 100 */
#endif

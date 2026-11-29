#include "progress.h"
double progress_percent(double pos, double dur) {
    if (dur <= 0 || pos < 0) return -1;
    double p = pos / dur * 100.0;
    return p > 100 ? 100 : p;
}
double progress_remaining(double pos, double dur) {
    if (dur <= 0 || pos < 0) return -1;
    return pos >= dur ? 0 : dur - pos;
}
int progress_is_complete(double pos, double dur) { return progress_percent(pos, dur) >= 100.0; }

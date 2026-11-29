#ifndef QUELL_LINKS_H
#define QUELL_LINKS_H
#include <stddef.h>
typedef enum { LINK_OK, LINK_INVALID, LINK_MISSING } LinkState;
typedef struct { char url[512]; LinkState state; } LinkMap;
/* http(s)://host[/...], no spaces/control chars. 1 valid, 0 not. */
int links_validate(const char *url);
/* Parse one-URL-per-line text and map in order onto n_items slots.
 * Slots without a line -> LINK_MISSING. Extra lines counted in *excess (not stored).
 * Blank lines are skipped. Nothing is saved here: caller previews, then commits. */
void links_bulk_preview(const char *text, size_t n_items, LinkMap *out, size_t *excess);
/* Swap two mapped slots (manual correction of order). */
int links_swap(LinkMap *m, size_t n, size_t a, size_t b);
/* Selection like "1-5,8,10-12" or "all" over total items. sel[i]=1 if chosen.
 * Returns count selected, -1 on syntax error / out of range. */
int selection_parse(const char *spec, size_t total, unsigned char *sel);
#endif

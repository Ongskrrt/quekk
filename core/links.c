#include "links.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
int links_validate(const char *u) {
    if (!u) return 0;
    size_t off = !strncmp(u, "https://", 8) ? 8 : !strncmp(u, "http://", 7) ? 7 : 0;
    if (!off || strlen(u) >= 512) return 0;
    for (const char *p = u; *p; p++) if (isspace((unsigned char)*p) || iscntrl((unsigned char)*p)) return 0;
    const char *h = u + off;
    return *h && *h != '/' && *h != '?' && *h != '#' && strpbrk(h, ".") != NULL ? 1 : 0;
}
void links_bulk_preview(const char *text, size_t n, LinkMap *out, size_t *excess) {
    size_t slot = 0; if (excess) *excess = 0;
    for (size_t i = 0; i < n; i++) { out[i].url[0] = 0; out[i].state = LINK_MISSING; }
    const char *p = text ? text : "";
    while (*p) {
        const char *e = strchr(p, '\n'); size_t len = e ? (size_t)(e - p) : strlen(p);
        const char *s = p; size_t l = len;
        while (l && isspace((unsigned char)*s)) { s++; l--; }
        while (l && isspace((unsigned char)s[l - 1])) l--;
        if (l) {
            if (slot < n) {
                size_t c = l < 511 ? l : 511; memcpy(out[slot].url, s, c); out[slot].url[c] = 0;
                out[slot].state = (l < 512 && links_validate(out[slot].url)) ? LINK_OK : LINK_INVALID;
                slot++;
            } else if (excess) (*excess)++;
        }
        p += len + (e ? 1 : 0);
    }
}
int links_swap(LinkMap *m, size_t n, size_t a, size_t b) {
    if (a >= n || b >= n) return -1;
    LinkMap t = m[a]; m[a] = m[b]; m[b] = t; return 0;
}
int selection_parse(const char *spec, size_t total, unsigned char *sel) {
    memset(sel, 0, total);
    if (!spec) return -1;
    while (isspace((unsigned char)*spec)) spec++;
    if (!strcmp(spec, "all")) { memset(sel, 1, total); return (int)total; }
    if (!*spec) return 0;
    const char *p = spec;
    while (*p) {
        char *end; long a = strtol(p, &end, 10);
        if (end == p || a < 1 || (size_t)a > total) return -1;
        long b = a; p = end;
        if (*p == '-') { p++; b = strtol(p, &end, 10); if (end == p || b < a || (size_t)b > total) return -1; p = end; }
        for (long i = a; i <= b; i++) sel[i - 1] = 1;
        if (*p == ',') p++; else if (*p) return -1;
    }
    int c = 0; for (size_t i = 0; i < total; i++) c += sel[i];
    return c;
}

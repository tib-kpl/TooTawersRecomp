/* android_i18n.c -- (Android) the launcher's and the app's own words in the language: the "L:" lines of lang/<code>/text.txt (English
 * text, a tab, the translation), the same tables the F10 panel uses. The language is the Language setting of the ini (the launcher's
 * Language row; the device's language the first time, android_main.c default_language). Read for the app's own screens, whatever
 * the game text does (on the Europe disc the game's text comes from the disc). tta_tr(en) is the English text back when there is
 * no translation; the drawing code calls it for every string, so a screen needs no change to be translated. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "tt_android.h"

extern unsigned int GetPrivateProfileStringA(const char *sec, const char *key, const char *def, char *out, unsigned int n, const char *file);
extern const char *(*tta_tr_hook)(const char *en);

typedef struct { char *k, *v; } Ent;
static Ent *s_e; static int s_n;
static char s_code[32];
static long s_checked;

static int cmp(const void *a, const void *b) { return strcmp(((const Ent *)a)->k, ((const Ent *)b)->k); }

static void load(const char *code)
{
    char p[700];
    FILE *f;
    long n;
    char *b, *l, *nx;
    int i;
    for (i = 0; i < s_n; i++) { free(s_e[i].k); }
    free(s_e); s_e = NULL; s_n = 0;
    snprintf(s_code, sizeof s_code, "%s", code);
    if (!code[0] || !strcmp(code, "en")) return;
    snprintf(p, sizeof p, "%s/lang/%s/text.txt", g_tta_dir, code);
    if (!(f = fopen(p, "rb"))) return;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    b = (char *)malloc((size_t)n + 1);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); return; }
    fclose(f);
    b[n] = 0;
    for (l = b; l && *l; l = nx) {
        char *tab, *e;
        nx = strchr(l, '\n'); if (nx) *nx++ = 0;
        e = l + strlen(l); while (e > l && (e[-1] == '\r')) *--e = 0;
        if (l[0] != 'L' || l[1] != ':' || !(tab = strchr(l, '\t'))) continue;
        *tab = 0;
        s_e = (Ent *)realloc(s_e, sizeof(Ent) * (size_t)(s_n + 1));
        s_e[s_n].k = strdup(l + 2); s_e[s_n].v = strdup(tab + 1); s_n++;
    }
    free(b);
    qsort(s_e, (size_t)s_n, sizeof(Ent), cmp);
}

const char *tta_tr(const char *en)
{
    long now = (long)time(NULL);
    Ent q, *r;
    if (!en || !en[0]) return en;
    if (now != s_checked) {   /* (the Language row changed: looked at once a second) */
        char ini[700], v[32] = "";
        s_checked = now;
        snprintf(ini, sizeof ini, "%s/twotowers_recomp.ini", g_tta_dir);
        GetPrivateProfileStringA("Language", "language", "", v, sizeof v, ini);
        if (strcmp(v, s_code)) load(v);
    }
    if (!s_n) return en;
    q.k = (char *)en; q.v = NULL;
    r = (Ent *)bsearch(&q, s_e, (size_t)s_n, sizeof(Ent), cmp);
    return r ? r->v : en;
}

void tta_i18n_init(void) { tta_tr_hook = tta_tr; }

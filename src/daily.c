/* ANetSlots -- the Daily Challenge: the reels and the scores.  See daily.h. */
#include "daily.h"
#include "files.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PATH "data/daily.dat"
#define LOCK "data/daily.lock"
#define MAX 2048

static long number(long day)                                /* days since 1970, from yyyymmdd */
{
    long y = day / 10000, m = day / 100 % 100, d = day % 100, era, yoe, doy;
    if (m <= 2) { y--; m += 12; }
    era = y / 400; yoe = y - era * 400; doy = (153 * (m - 3) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
int daily_machine(long day) { long n = number(day) % MACHINES; return (int)(n < 0 ? n + MACHINES : n); }
void daily_reels(long day, int round, unsigned hold, int second, Reels *r)
{
    char seed[60];
    unsigned char all[ROUNDS * 2][REELS], stop[REELS];
    Seeded s;
    int i, j;
    snprintf(seed, sizeof seed, "anetslots-daily-%08ld", day); seed_from(&s, seed);
    for (i = 0; i < ROUNDS * 2; i++) for (j = 0; j < REELS; j++) all[i][j] = (unsigned char)rand_seeded(&s, STOPS);
    for (j = 0; j < REELS; j++) stop[j] = all[round * 2 + (second && !(hold >> j & 1))][j];
    reels_stop(daily_machine(day), stop, r); reels_score(daily_machine(day), 100, r);
}
long daily_points(const Reels *r)
{
    static const int BONUS[] = { 1000, 2500, 5000 };        /* the same on every machine */
    return r->pay - r->bonus_pay + (r->bonus >= 3 ? BONUS[r->bonus > 5 ? 2 : r->bonus - 3] : 0);
}
static int load(DailyRow *r)
{
    FILE *f = fopen(PATH, "r");
    char line[200];
    int n = 0, at;
    if (!f) return 0;
    while (n < MAX && fgets(line, sizeof line, f)) {
        DailyRow *p = &r[n];
        line[strcspn(line, "\r\n")] = 0; at = 0;
        if (sscanf(line, "%ld %ld %d %d %d %n", &p->day, &p->score, &p->round, &p->spun, &p->streak, &at) < 5 || !at || !line[at]) continue;
        if (p->round < 0 || p->round > ROUNDS || p->score < 0) continue;
        snprintf(p->name, sizeof p->name, "%.63s", line + at); n++;
    }
    fclose(f);
    return n;
}
static int store(const DailyRow *r, int n)
{
    FILE *f = fopen(PATH ".tmp", "w");
    int i, ok;
    if (!f) return 0;
    for (i = 0; i < n; i++) fprintf(f, "%ld %ld %d %d %d %s\n", r[i].day, r[i].score, r[i].round, r[i].spun, r[i].streak, r[i].name);
    ok = !ferror(f);
    if (fclose(f) || !ok) { remove(PATH ".tmp"); return 0; }
    return replace_file(PATH ".tmp", PATH);
}
void daily_get(const char *name, long day, DailyRow *r)
{
    DailyRow *a = malloc(sizeof *a * MAX);
    int i, n = a ? load(a) : 0, streak = 0;
    for (i = 0; i < n; i++) if (!strcmp(a[i].name, name)) {
        if (a[i].day == day) { *r = a[i]; free(a); return; }
        if (a[i].round == ROUNDS && number(day) - number(a[i].day) == 1) streak = a[i].streak;
    }
    free(a);
    memset(r, 0, sizeof *r); snprintf(r->name, sizeof r->name, "%s", name); r->day = day; r->streak = streak;
}
/* r was made from `was`: if the file no longer says so, another session has
 * been at it, and this one doesn't get to play the rounds over */
static int same(const DailyRow *a, const DailyRow *b) { return a->day == b->day && a->score == b->score && a->round == b->round && a->spun == b->spun; }
int daily_put(const DailyRow *was, const DailyRow *r)
{
    DailyRow *a = malloc(sizeof *a * MAX);
    void *l = a ? lock_file(LOCK) : NULL;
    int i, n, ok = 0;
    if (l) {
        n = load(a);
        for (i = 0; i < n; i++) if (!strcmp(a[i].name, r->name)) break;
        if (i < n && (a[i].day > r->day || (a[i].day == r->day && !same(&a[i], was)))) { unlock_file(l); free(a); return -1; }
        if (i == MAX) { int k; for (i = k = 0; k < n; k++) if (a[k].day < a[i].day) i = k; }      /* full: the one who was here longest ago */
        a[i] = *r; if (i == n) n++;
        ok = store(a, n);
        unlock_file(l);
    }
    free(a);
    return ok;
}
int daily_board(long day, DailyRow *r, int max)
{
    DailyRow *a = malloc(sizeof *a * MAX);
    int i, j, n = a ? load(a) : 0, k = 0;
    for (i = 0; i < n; i++) if (a[i].day == day && a[i].round == ROUNDS) {
        for (j = k < max ? k++ : max; j > 0 && r[j - 1].score < a[i].score; j--) if (j < max) r[j] = r[j - 1];
        if (j < max) r[j] = a[i];
    }
    free(a);
    return k;
}
void daily_rename(const char *from, const char *to)
{
    DailyRow *a = malloc(sizeof *a * MAX);
    void *l = a ? lock_file(LOCK) : NULL;
    int i, n;
    if (l) { n = load(a); for (i = 0; i < n; i++) if (!strcmp(a[i].name, from)) snprintf(a[i].name, sizeof a[i].name, "%s", to); store(a, n); unlock_file(l); }
    free(a);
}

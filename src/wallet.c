/* ANetSlots -- the house.  See wallet.h. */
#include "wallet.h"
#include "files.h"
#include "scorehub.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define PLAYERS "data/players.dat"
#define LOCK "data/house.lock"
#define POT "data/jackpot.dat"
#define WINNERS "data/jackpots.dat"
#define CHAMPIONS "data/champions.dat"
#define JACKPOT_ODDS 2000000L                               /* a $1 bet has one chance in this many */
const int BET[BETS] = { 10, 20, 50, 100, 200, 500, 1000, 2000 };
Config g_cfg = { "this BBS", 100, 1, 1, 100, 10, 500, 10, 25, 5, 5000, 100, 25, 25000, 100 };

long today_utc(void) { time_t t = time(NULL); struct tm *m = gmtime(&t); return m ? (m->tm_year + 1900) * 10000L + (m->tm_mon + 1) * 100L + m->tm_mday : 0; }
const char *money(Money v)
{
    static char ring[4][40];
    static int at;
    char d[32], *o = ring[at = (at + 1) & 3];
    int n = snprintf(d, sizeof d, "%lld", v < 0 ? -v : v), i, k = 0;
    if (v < 0) o[k++] = '-';
    o[k++] = '$';
    for (i = 0; i < n; i++) { if (i && (n - i) % 3 == 0) o[k++] = ','; o[k++] = d[i]; }
    o[k] = 0;
    return o;
}
/* ------------------------------------------------------------------ */
/*  The sysop's settings: anetslots.cfg, or a slots.cfg of 0.x          */
/* ------------------------------------------------------------------ */
static int within(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
void config_load(void)
{
    static const struct { const char *key; int *v, lo, hi; } K[] = {
        { "max_spins", &g_cfg.max_spins, 1, 100000 }, { "monthly_reset", &g_cfg.monthly_reset, 0, 1 }, { "mug_enabled", &g_cfg.mug_enabled, 0, 1 }, { "mug_chance_basis", &g_cfg.mug_chance, 0, 10000 }, { "mug_min_spins", &g_cfg.mug_min_spins, 0, 100000 },
        { "spin_speed", &g_cfg.spin_speed, 25, 400 }, { "mug_min_cash", &g_cfg.mug_min_cash, 0, 1000000000 }, { "mug_loss_min", &g_cfg.mug_loss_min, 0, 100 }, { "mug_loss_max", &g_cfg.mug_loss_max, 0, 100 },
        { "vault_fee", &g_cfg.vault_fee, 0, 50 }, { "loan_max", &g_cfg.loan_max, 0, 1000000 }, { "loan_fee_percent", &g_cfg.loan_fee, 0, 1000 }, { "loan_collection_percent", &g_cfg.loan_collect, 0, 100 } };
    FILE *f = fopen("anetslots.cfg", "r");
    char line[300];
    if (!f) f = fopen("slots.cfg", "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='), *k = line, *v, *e;
        size_t i;
        if (!eq || *line == '#' || *line == ';') continue;
        *eq = 0; v = eq + 1;
        while (*k == ' ' || *k == '\t') k++;
        for (e = eq; e > k && (e[-1] == ' ' || e[-1] == '\t'); ) *--e = 0;
        while (*v == ' ' || *v == '\t') v++;
        for (e = v + strlen(v); e > v && strchr(" \t\r\n", e[-1]); ) *--e = 0;
        if (!strcmp(k, "bbs_name") && *v) snprintf(g_cfg.bbs, sizeof g_cfg.bbs, "%.63s", v);
        else if (!strcmp(k, "jackpot_seed")) { long s = atol(v); if (s >= 0 && s <= 1000000000L) g_cfg.jackpot_seed = s; }
        else for (i = 0; i < sizeof K / sizeof K[0]; i++) if (!strcmp(k, K[i].key)) { char *end; long n = strtol(v, &end, 10); if (end != v) *K[i].v = within((int)within(n > 2000000000L ? 2000000000 : (int)n, -1, 2000000000), K[i].lo, K[i].hi); }
    }
    fclose(f);
    if (g_cfg.mug_loss_max < g_cfg.mug_loss_min) g_cfg.mug_loss_max = g_cfg.mug_loss_min;
}

/* ------------------------------------------------------------------ */
/*  The books                                                          */
/* ------------------------------------------------------------------ */
static int load(Player *a)                                  /* -1: there but unreadable */
{
    FILE *f = fopen(PLAYERS, "r");
    char line[600];
    int n = 0;
    if (!f) return errno == ENOENT ? 0 : -1;
    while (n < PLAYERS_MAX && fgets(line, sizeof line, f)) {
        Player *p = &a[n];
        int at = 0;
        line[strcspn(line, "\r\n")] = 0; memset(p, 0, sizeof *p);
        if (sscanf(line, "1 %lld %lld %lld %ld %ld %d %lld %lld %lld %lld %lld %d %d %ld %ld %lld %lld %lld %n", &p->cash, &p->safe, &p->debt, &p->day, &p->month, &p->spins, &p->won, &p->lost, &p->best_day, &p->best_month, &p->best,
                   &p->best_machine, &p->jackpots, &p->paid, &p->mug_day, &p->mugged, &p->fair_day, &p->fair_best, &at) < 18 || !at || !line[at]) continue;
        if (p->cash < 0 || p->safe < 0 || p->debt < 0 || p->best_machine < 0 || p->best_machine >= MACHINES) continue;
        snprintf(p->name, sizeof p->name, "%.63s", line + at); n++;
    }
    if (ferror(f)) n = -1;
    fclose(f);
    return n;
}
static int store(const Player *a, int n)
{
    FILE *f = fopen(PLAYERS ".tmp", "w");
    int i, ok;
    if (!f) return 0;
    for (i = 0; i < n; i++) {
        const Player *p = &a[i];
        fprintf(f, "1 %lld %lld %lld %ld %ld %d %lld %lld %lld %lld %lld %d %d %ld %ld %lld %lld %lld %s\n", p->cash, p->safe, p->debt, p->day, p->month, p->spins, p->won, p->lost, p->best_day, p->best_month, p->best, p->best_machine, p->jackpots, p->paid, p->mug_day, p->mugged, p->fair_day, p->fair_best, p->name);
    }
    ok = !fflush(f) && !ferror(f);
    if (fclose(f) || !ok) { remove(PLAYERS ".tmp"); return 0; }
    return replace_file(PLAYERS ".tmp", PLAYERS);
}
static Money pot_load(void)                                 /* in cents: a $10 bet adds 10 */
{
    FILE *f = fopen(POT, "r");
    Money v = -1;
    if (f) { if (fscanf(f, "%lld", &v) != 1) v = -1; fclose(f); }
    return v < 0 ? (Money)g_cfg.jackpot_seed * 100 : v;
}
static int pot_store(Money v)
{
    FILE *f = fopen(POT ".tmp", "w");
    int ok;
    if (!f) return 0;
    ok = fprintf(f, "%lld\n", v) > 0 && !fflush(f);
    if (fclose(f) || !ok) { remove(POT ".tmp"); return 0; }
    return replace_file(POT ".tmp", POT);
}
Money wallet_jackpot(void) { return pot_load() / 100; }

static Money add(Money a, Money b) { return a > MONEY_MAX - b ? MONEY_MAX : a + b; }
/* the month's best player, noted by whoever comes in first in the next one */
static void champion(const Player *a, int n, long month)
{
    FILE *f = fopen(CHAMPIONS, "r");
    char line[200];
    int i, best = -1;
    long m;
    if (f) { while (fgets(line, sizeof line, f)) if (sscanf(line, "%ld", &m) == 1 && m == month) { fclose(f); return; } fclose(f); }
    for (i = 0; i < n; i++) if (a[i].month == month && a[i].won > a[i].lost && (best < 0 || a[i].won - a[i].lost > a[best].won - a[best].lost)) best = i;
    if (best >= 0 && (f = fopen(CHAMPIONS, "a"))) { fprintf(f, "%ld %lld %s\n", month, a[best].won - a[best].lost, a[best].name); fclose(f); }
}
/* under the lock: the player's line, made or brought up to today */
static Player *seat(Player *a, int *n, const char *name, int *news)
{
    long day = today_utc(), month = day / 100;
    Player *p = NULL;
    int i, told = 0;
    for (i = 0; i < *n; i++) if (!strcmp(a[i].name, name)) p = &a[i];
    if (!p) {
        if (*n == PLAYERS_MAX) { for (i = 1, p = a; i < *n; i++) if (a[i].day < p->day) p = &a[i]; }      /* full: the one away longest gives up the seat */
        else p = &a[(*n)++];
        memset(p, 0, sizeof *p); snprintf(p->name, sizeof p->name, "%s", name);
        p->cash = START_CASH; p->day = day; p->month = month; told = NEWS_NEW;
    }
    if (p->month < month) {
        champion(a, *n, p->month);
        if (g_cfg.monthly_reset) { p->cash = START_CASH; p->safe = p->debt = 0; told |= NEWS_MONTH; }
        p->month = month; p->won = p->lost = p->best_month = 0;
    }
    if (p->day < day) {
        p->day = day; p->spins = 0; p->best_day = p->fair_day = 0;
        if (p->cash + p->safe < GIFT_UNDER) { p->cash += GIFT_CASH; told |= NEWS_GIFT; }
    }
    if (news) *news = told;
    return p;
}
typedef struct { Player *a; int n; void *lock; } Books;
static Player *open_books(Books *b, const char *name, int *news)
{
    b->a = malloc(sizeof *b->a * PLAYERS_MAX); b->lock = b->a ? lock_file(LOCK) : NULL;
    if (b->lock && (b->n = load(b->a)) >= 0) return seat(b->a, &b->n, name, news);
    unlock_file(b->lock); free(b->a); b->a = NULL; b->lock = NULL;
    return NULL;
}
static int close_books(Books *b, const Player *p, Player *out, int save)
{
    int ok = !save || store(b->a, b->n);
    if (ok) *out = *p;
    unlock_file(b->lock); free(b->a);
    return ok;
}
int wallet_open(const char *name, Player *out, int *news)
{
    Books b;
    Player *p = open_books(&b, name, news);
    return p ? close_books(&b, p, out, 1) : 0;
}
int wallet_spin(const char *name, int machine, long bet, Spin *s, SpinNews *n, Player *out)
{
    Books b;
    Player *p;
    Money pot, was_day, was_best, all, fair;
    int i, ok = 0, why = DEAL_OK;
    memset(n, 0, sizeof *n);
    for (i = 0; i < BETS; i++) ok |= BET[i] == bet;
    if (!ok || machine < 0 || machine >= MACHINES) return DEAL_NO;
    if (!random_secure()) return DEAL_CHANCE;
    if (!(p = open_books(&b, name, NULL))) return DEAL_BUSY;
    if (p->spins >= g_cfg.max_spins) why = DEAL_SPINS;
    else if (p->cash < bet) why = DEAL_CASH;
    if (why != DEAL_OK) { close_books(&b, p, out, 0); return why; }
    machine_spin(machine, bet, rand_secure, NULL, s);
    pot = pot_load() + bet;                                 /* one percent of the bet, in cents */
#ifdef AS_RIGGED                                            /* a build for looking at things; never one that's played on */
    { const char *r = getenv("RIG"); int tries = 0;
      while (r && ((strchr(r, 'b') && s->reels.bonus < 3) || (strchr(r, 'w') && s->reels.pay < 10 * bet) || (strchr(r, 'n') && s->total)) && tries++ < 1000000) machine_spin(machine, bet, rand_secure, NULL, s);
      if (r && strchr(r, 'j')) { s->jackpot = (long)(pot / 100); pot = (Money)g_cfg.jackpot_seed * 100; }
      if (r && strchr(r, 'm')) { g_cfg.mug_chance = 10000; g_cfg.mug_min_spins = 0; } }
#endif
    if ((long)rand_secure(NULL, (unsigned)(JACKPOT_ODDS / 10)) < bet / 10) { s->jackpot = (long)(pot / 100); pot = (Money)g_cfg.jackpot_seed * 100; }
    all = (Money)s->total + s->jackpot;
    was_day = p->fair_day; was_best = p->fair_best;
    p->cash -= bet; p->lost = add(p->lost, bet); p->spins++; p->paid++;
    p->won = add(p->won, all);
    if (p->debt && all) { n->collected = all * g_cfg.loan_collect / 100; if (n->collected > p->debt) n->collected = p->debt; p->debt -= n->collected; }
    p->cash = add(p->cash, all - n->collected);
    if (all > p->best_day) p->best_day = all;
    if (all > p->best_month) p->best_month = all;
    if (all > p->best) p->best = all;
    fair = p->spins <= FAIR_SPINS ? (Money)s->total * 100 / bet : 0;
    if (fair > p->fair_day) p->fair_day = fair;
    if (fair > p->fair_best) { p->fair_best = fair; p->best_machine = machine; }
    if (s->jackpot) p->jackpots++;
    if (g_cfg.mug_enabled && !s->jackpot && p->spins > g_cfg.mug_min_spins && p->mug_day != p->day && p->cash >= g_cfg.mug_min_cash && p->cash > 0
        && (int)rand_secure(NULL, 10000) < g_cfg.mug_chance) {
        int percent = g_cfg.mug_loss_min + (int)rand_secure(NULL, (unsigned)(g_cfg.mug_loss_max - g_cfg.mug_loss_min + 1));
        n->stolen = p->cash * percent / 100; p->cash -= n->stolen; p->mugged = add(p->mugged, n->stolen); p->mug_day = p->day;
    }
    /* the pot first: if the disk fills up in between, the house is out a cent, not the player */
    if (!pot_store(pot)) { close_books(&b, p, out, 0); return DEAL_BUSY; }
    if (s->jackpot) { FILE *f = fopen(WINNERS, "a"); if (f) { fprintf(f, "%ld %ld %d %s\n", today_utc(), s->jackpot, machine, name); fclose(f); } }
    { Player now = *p; if (!close_books(&b, p, out, 1)) return DEAL_BUSY; *out = now; }
    if (fair > was_day) hub_queue(name, (long)fair, HUB_BESTDAY);
    if (fair > was_best) hub_queue(name, (long)fair, HUB_CAREER);
    return DEAL_OK;
}
/* ------------------------------------------------------------------ */
/*  The vault and Vinnie                                               */
/* ------------------------------------------------------------------ */
static int deal(const char *name, int what, Money amount, Player *out)
{
    Books b;
    Player *p;
    int ok = 0;
    if (amount < 1 || amount > MONEY_MAX) return DEAL_NO;
    if (!(p = open_books(&b, name, NULL))) return DEAL_BUSY;
    if (what == 0 && amount <= p->cash) { Money fee = (amount * g_cfg.vault_fee + 99) / 100; if (fee < amount) { p->cash -= amount; p->safe = add(p->safe, amount - fee); ok = 1; } }
    else if (what == 1 && amount <= p->safe) { p->safe -= amount; p->cash = add(p->cash, amount); ok = 1; }
    else if (what == 2 && !p->debt && amount <= g_cfg.loan_max) { p->cash = add(p->cash, amount); p->debt = amount + amount * g_cfg.loan_fee / 100; ok = 1; }
    else if (what == 3 && p->debt && amount <= p->debt && amount <= p->cash) { p->cash -= amount; p->debt -= amount; ok = 1; }
    if (!close_books(&b, p, out, ok)) return DEAL_BUSY;
    return ok ? DEAL_OK : DEAL_NO;
}
int wallet_deposit(const char *n, Money a, Player *p) { return deal(n, 0, a, p); }
int wallet_withdraw(const char *n, Money a, Player *p) { return deal(n, 1, a, p); }
int wallet_borrow(const char *n, Money a, Player *p) { return deal(n, 2, a, p); }
int wallet_repay(const char *n, Money a, Player *p) { return deal(n, 3, a, p); }

/* ------------------------------------------------------------------ */
/*  Boards                                                             */
/* ------------------------------------------------------------------ */
static int by_score(const void *a, const void *b) { Money x = ((const BoardRow *)a)->score, y = ((const BoardRow *)b)->score; return x < y ? 1 : x > y ? -1 : strcmp(((const BoardRow *)a)->name, ((const BoardRow *)b)->name); }
int wallet_board(int board, BoardRow *r, int max)
{
    long day = today_utc();
    BoardRow *all;
    int i, n = 0, k;
    if (!(all = malloc(sizeof *all * PLAYERS_MAX))) return 0;
    if (board == BOARD_WINNERS) {                           /* the newest first */
        FILE *f = fopen(WINNERS, "r");
        char line[200];
        while (f && fgets(line, sizeof line, f)) {
            long d, v; int m, at = 0;
            line[strcspn(line, "\r\n")] = 0;
            if (sscanf(line, "%ld %ld %d %n", &d, &v, &m, &at) < 3 || !at || !line[at]) continue;
            if (n == PLAYERS_MAX) { memmove(all, all + 1, sizeof *all * (size_t)(n - 1)); n--; }
            snprintf(all[n].name, sizeof all[n].name, "%.63s", line + at); all[n].score = v; snprintf(all[n].note, sizeof all[n].note, "%04ld-%02ld-%02ld", d / 10000, d / 100 % 100, d % 100); n++;
        }
        if (f) fclose(f);
        for (i = 0; i < n / 2; i++) { BoardRow t = all[i]; all[i] = all[n - 1 - i]; all[n - 1 - i] = t; }
    } else {
        Player *a = malloc(sizeof *a * PLAYERS_MAX);
        k = a ? load(a) : 0;
        for (i = 0; i < k; i++) {
            const Player *p = &a[i];
            Money v = board == BOARD_EVER ? p->fair_best : p->month != day / 100 ? 0 : board == BOARD_MONTH ? p->best_month : board == BOARD_PROFIT ? p->won - p->lost : p->day == day ? p->fair_day : 0;
            if (v <= 0) continue;
            snprintf(all[n].name, sizeof all[n].name, "%s", p->name); all[n].score = v; snprintf(all[n].note, sizeof all[n].note, "%s", board == BOARD_EVER ? MACHINE_NAME[p->best_machine] : ""); n++;
        }
        free(a);
        if (n) qsort(all, (size_t)n, sizeof *all, by_score);
    }
    if (n > max) n = max;
    if (n > 0) memcpy(r, all, sizeof *r * (size_t)n);
    free(all);
    return n;
}
int wallet_has(const char *name)
{
    Player *a = malloc(sizeof *a * PLAYERS_MAX);
    int i, n = a ? load(a) : 0, yes = 0;
    for (i = 0; i < n; i++) yes |= !strcmp(a[i].name, name);
    free(a);
    return yes;
}
void wallet_rename(const char *from, const char *to)
{
    Player *a = malloc(sizeof *a * PLAYERS_MAX);
    void *l = a ? lock_file(LOCK) : NULL;
    int i, n;
    if (l && (n = load(a)) > 0) { for (i = 0; i < n; i++) if (!strcmp(a[i].name, from)) snprintf(a[i].name, sizeof a[i].name, "%s", to); store(a, n); }
    unlock_file(l); free(a);
}

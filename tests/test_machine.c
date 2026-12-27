/* The machines and the house's books: test_machine, in an empty folder with a data/ in it. */
#include "wallet.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
static long s_day, s_ever;
void hub_queue(const char *p, long s, const char *b) { (void)p; if (!strcmp(b, "daily")) s_day = s; else s_ever = s; }
/* what a machine pays, from its reels alone, checked against millions of spins of the real thing */
static double exact_lines(int m)
{
    static double c[REELS][SYMBOLS];
    double t = 0;
    int i, k, x;
    for (i = 0; i < REELS; i++) for (k = 0; k < SYMBOLS; k++) c[i][k] = 0;
    for (i = 0; i < REELS; i++) for (k = 0; k < STOPS; k++) c[i][g_strip[m][i][k]] += 1. / STOPS;
    for (x = 0; x < 59049; x++) {
        Reels r; double p = 1; int y = x;
        memset(&r, 0, sizeof r); memset(r.grid, SYM_BONUS, sizeof r.grid);
        for (i = 0; i < REELS; i++, y /= 9) { r.grid[i][1] = (unsigned char)(y % 9); p *= c[i][y % 9]; }
        if (p == 0) continue;
        reels_score(m, 10, &r);
        for (k = 0; k < r.wins; k++) if (r.win[k].line == 0) t += p * (double)r.win[k].pay;
    }
    return t;
}
int main(void)
{
    static Spin s;
    static Player a, b;
    Seeded sd, sd2;
    SpinNews n;
    int m, i, k, news;
    long spins = getenv("SPINS") ? atol(getenv("SPINS")) : 2000000;
    for (m = 0; m < MACHINES; m++) {
        double paid = 0, lines = 0, extra = 0, sq = 0; long hits = 0, bonuses = 0; double most = 0;
        seed_from(&sd, MACHINE_NAME[m]);
        for (i = 0; i < REELS; i++) for (k = 0; k < STOPS; k++) {               /* never two bonus symbols, nor the same one twice running, in a window */
            assert(g_strip[m][i][k] < SYMBOLS && g_strip[m][i][k] != g_strip[m][i][(k + 1) % STOPS]);
            if (g_strip[m][i][k] == SYM_BONUS) assert(g_strip[m][i][(k + 1) % STOPS] != SYM_BONUS && g_strip[m][i][(k + 2) % STOPS] != SYM_BONUS);
        }
        for (long q = 0; q < spins; q++) {
            double v; long sum = 0;
            machine_spin(m, 100, rand_seeded, &sd, &s);
            for (k = 0; k < s.reels.wins; k++) sum += s.reels.win[k].pay;
            assert(sum + s.reels.bonus_pay == s.reels.pay && s.total == s.reels.pay + s.extra && (s.reels.bonus >= 3) == (s.frees || s.tombs || s.wheel >= 0));
            v = (double)s.total / 100; paid += v; sq += v * v; lines += (double)(s.reels.pay - s.reels.bonus_pay) / 100; extra += (double)s.extra / 100; hits += s.total > 0; bonuses += s.reels.bonus >= 3; if (v > most) most = v;
        }
        paid /= (double)spins; sq = sqrt((sq / (double)spins - paid * paid) / (double)spins);
        printf("%-16s pays back %.4f (+/- %.4f)  lines %.4f, worked out %.4f  bonus %.4f 1 in %.0f  a win 1 in %.2f  biggest %.0fx\n", MACHINE_NAME[m], paid, sq, lines / (double)spins, exact_lines(m), extra / (double)spins, (double)spins / (double)bonuses, (double)spins / (double)hits, most);
        assert(fabs(paid * 100 - g_return[m]) < 1.6 && fabs(lines / (double)spins - exact_lines(m)) < .02 && paid > .92 && paid < .975);
    }
    seed_from(&sd, "one"); seed_from(&sd2, "one"); for (i = 0; i < 100; i++) assert(rand_seeded(&sd, 40) == rand_seeded(&sd2, 40));
    seed_from(&sd, "anetslots-daily-20270101"); printf("daily check:"); for (i = 0; i < 8; i++) { int v = (int)rand_seeded(&sd, 40); static const int W[8] = { 30, 2, 33, 18, 3, 11, 12, 23 }; printf(" %d", v); assert(v == W[i]); } printf("\n");      /* the same on every system, or the BBSes play different challenges */
    /* the books */
    g_cfg.mug_enabled = 0;
    assert(wallet_open("Ann", &a, &news) && news == NEWS_NEW && a.cash == START_CASH);
    assert(wallet_spin("Ann", 0, 15, &s, &n, &a) == DEAL_NO && wallet_spin("Ann", 0, 5000, &s, &n, &a) == DEAL_NO && a.cash == START_CASH);
    { Money cash = a.cash; for (i = 0; i < 100; i++) { assert(wallet_spin("Ann", i % 4, 100, &s, &n, &b) == DEAL_OK); cash += s.total + s.jackpot - 100; assert(b.cash == cash); } }
    assert(wallet_spin("Ann", 0, 10, &s, &n, &b) == DEAL_SPINS); a = b;
    assert(b.won - b.lost == b.cash - START_CASH);
    assert(wallet_deposit("Ann", 1000, &b) == DEAL_OK && b.safe == 950 && b.cash == a.cash - 1000 && wallet_deposit("Ann", 1, &b) == DEAL_NO && wallet_deposit("Ann", MONEY_MAX, &b) == DEAL_NO);
    assert(wallet_withdraw("Ann", 951, &b) == DEAL_NO && wallet_withdraw("Ann", 950, &b) == DEAL_OK && b.safe == 0);
    assert(wallet_borrow("Ann", 5001, &b) == DEAL_NO && wallet_borrow("Ann", 5000, &b) == DEAL_OK && b.debt == 10000 && wallet_borrow("Ann", 1, &b) == DEAL_NO);
    assert(wallet_repay("Ann", 4000, &b) == DEAL_OK && b.debt == 6000 && wallet_repay("Ann", 6001, &b) == DEAL_NO);
    /* Vinnie takes his quarter; the mugger leaves the safe alone */
    g_cfg.max_spins = 100000; g_cfg.mug_enabled = 1; g_cfg.mug_chance = 10000; int mugs = 0;
    wallet_open("Bob", &b, &news); wallet_deposit("Bob", 2000, &b); wallet_borrow("Bob", 1000, &b);
    for (i = 0; i < 300 && b.cash >= 10; i++) { Money cash = b.cash, debt = b.debt; assert(wallet_spin("Bob", i % 4, 10, &s, &n, &b) == DEAL_OK); assert(b.cash == cash - 10 + s.total + s.jackpot - n.collected - n.stolen && b.debt == debt - n.collected && b.safe == 1900 && n.collected <= (s.total + s.jackpot) / 4); if (n.stolen) { mugs++; assert(n.stolen >= (b.cash + n.stolen) * 10 / 100 && n.stolen <= (b.cash + n.stolen) * 25 / 100); } }
    assert(mugs == 1);                                      /* never twice in a day, however often it might have happened */
    /* six nodes at once, for the same player and others: nothing lost, nothing doubled */
    g_cfg.mug_enabled = 0;
    wallet_open("Cat", &a, &news);
    for (k = 0; k < 6; k++) if (!fork()) { char me[8]; snprintf(me, sizeof me, "P%d", k); wallet_open(me, &b, &news); for (i = 0; i < 60; i++) { if (wallet_spin("Cat", k % 4, 10, &s, &n, &b) != DEAL_OK) _exit(1); wallet_spin(me, 0, 10, &s, &n, &b); } _exit(0); }
    for (k = 0; k < 6; k++) { int st; wait(&st); assert(WIFEXITED(st) && !WEXITSTATUS(st)); }
    wallet_open("Cat", &b, &news); assert(b.spins == 360 && b.cash == START_CASH + b.won - b.lost && b.lost == 3600);
    for (k = 0; k < 6; k++) { char me[8]; snprintf(me, sizeof me, "P%d", k); wallet_open(me, &b, &news); assert(b.spins == 60); }
    /* a new month: the champion is noted, everybody starts afresh; a broke player gets breakfast */
    { FILE *f = fopen("data/players.dat", "w"); BoardRow r[20]; fprintf(f, "1 77777 5 3 20200131 202001 9 5000 100 4000 4000 4000 2 0 50 0 0 0 4000 Old Timer\n1 20 0 0 %ld %ld 3 0 10 0 0 9000 1 0 50 0 0 0 9000 Broke\ngarbage\n", today_utc() - 1, today_utc() / 100); fclose(f);
      wallet_open("Old Timer", &a, &news); assert(news == NEWS_MONTH && a.cash == START_CASH && !a.debt && !a.spins && a.best == 4000 && !a.best_month);
      wallet_open("Broke", &b, &news); assert(today_utc() % 100 == 1 || (news == NEWS_GIFT && b.cash == 1020));
      assert(wallet_board(BOARD_EVER, r, 20) == 2 && r[0].score == 9000 && !strcmp(r[1].name, "Old Timer")); f = fopen("data/champions.dat", "r"); assert(f); { long mm; Money v; char w[64]; assert(fscanf(f, "%ld %lld %63[^\n]", &mm, &v, w) == 3 && mm == 202001 && v == 4900); } fclose(f); }
    wallet_rename("Broke", "Rich"); assert(wallet_has("Rich") && !wallet_has("Broke"));
    /* the jackpot: with a chance of 1 in 1000 a bet of $2000, in the long run */
    { long won = 0; g_cfg.max_spins = 100000; { FILE *f = fopen("data/players.dat", "w"); fprintf(f, "1 900000000 0 0 %ld %ld 0 0 0 0 0 0 0 0 0 0 0 0 0 Whale\n", today_utc(), today_utc() / 100); fclose(f); } remove("data/jackpot.dat");
      for (i = 0; i < 6000; i++) { Money pot = wallet_jackpot(); assert(wallet_spin("Whale", 0, 2000, &s, &n, &b) == DEAL_OK); if (s.jackpot) { won++; assert(s.jackpot == pot + 20 && wallet_jackpot() == g_cfg.jackpot_seed); } else assert(wallet_jackpot() == pot + 20); }
      printf("jackpots in 6000 spins of $2000: %ld (6 expected)\n", won); assert(won < 20); { BoardRow r[50]; assert(wallet_board(BOARD_WINNERS, r, 50) == won); } }
    /* what other BBSes see: nothing a sysop can set, nor the size of the bet, makes it any bigger */
    { long best = 0; remove("data/players.dat"); g_cfg.jackpot_seed = 1000000000L; remove("data/jackpot.dat"); g_cfg.mug_enabled = 0; s_day = s_ever = 0; wallet_open("Eve", &b, &news);
      { FILE *f = fopen("data/players.dat", "w"); fprintf(f, "1 900000000 0 0 %ld %ld 0 0 0 0 0 0 0 0 0 0 0 0 0 Eve\n", today_utc(), today_utc() / 100); fclose(f); }
      for (i = 0; i < 5000; i++) { long bet = BET[i % BETS]; assert(wallet_spin("Eve", i % 4, bet, &s, &n, &b) == DEAL_OK); if (i < FAIR_SPINS && s.total * 100 / bet > best) best = s.total * 100 / bet; assert(s_day == best && s_ever == best && b.fair_best == best); }
      printf("5000 spins, up to $2000 each, jackpots of a billion won: %d; shared: %ld for a $100 bet\n", b.jackpots, best); }
    printf("all right\n");
    return 0;
}

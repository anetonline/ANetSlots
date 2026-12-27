/* ANetSlots -- the house: every player's money, the jackpot, the mugger and
 * Vinnie.  All play money.  Kept in data/players.dat, data/jackpot.dat and
 * data/jackpots.dat; every change is made under one lock and written before
 * anything is shown, so a dropped call or a second node can't lose or double
 * any of it. */
#ifndef AS_WALLET_H
#define AS_WALLET_H
#include "machine.h"
typedef long long Money;
#define MONEY_MAX 1000000000000LL
#define PLAYERS_MAX 4096
typedef struct {
    char name[64];
    Money cash, safe, debt;
    long day, month;                /* UTC, yyyymmdd and yyyymm: the last one played in */
    int spins;                      /* bought today */
    Money won, lost;                /* this month, on the machines */
    Money best_day, best_month, best;      /* the biggest single win */
    int best_machine, jackpots;
    /* The boards every BBS shares: a win worked out for a $100 bet, without the
     * jackpot, and only from a day's first FAIR_SPINS spins.  So nothing in
     * anetslots.cfg, and not how much money a player has, can help a score. */
    Money fair_day, fair_best;
    long paid, mug_day;             /* spins ever, and the day of the last mugging: never two in one */
    Money mugged;
} Player;
typedef struct {                    /* anetslots.cfg */
    char bbs[64];
    int max_spins, monthly_reset;
    int mug_enabled, mug_chance, mug_min_spins, mug_min_cash, mug_loss_min, mug_loss_max;      /* chance: in 10,000 */
    int vault_fee, loan_max, loan_fee, loan_collect;
    long jackpot_seed;
    int spin_speed;                 /* percent: 200 is twice as fast */
} Config;
extern Config g_cfg;
void config_load(void);

extern const int BET[]; enum { BETS = 8 };
enum { DEAL_OK, DEAL_SPINS, DEAL_CASH, DEAL_BUSY, DEAL_CHANCE, DEAL_NO };     /* no spins left, too little cash, the files or the system won't, not allowed */
enum { NEWS_NEW = 1, NEWS_MONTH = 2, NEWS_GIFT = 4 };       /* a first visit; a new month: fresh start; the house stands a broke player a meal */
#define FAIR_SPINS 100
#define START_CASH 10000
#define GIFT_UNDER 500
#define GIFT_CASH 1000
typedef struct { Money collected, stolen; } SpinNews;       /* what Vinnie took of the win; what the mugger got away with */
int  wallet_open(const char *name, Player *p, int *news);   /* 0: can't read or write the files */
int  wallet_spin(const char *name, int machine, long bet, Spin *s, SpinNews *n, Player *p);
int  wallet_deposit(const char *name, Money amount, Player *p);      /* the fee comes out of the amount */
int  wallet_withdraw(const char *name, Money amount, Player *p);
int  wallet_borrow(const char *name, Money amount, Player *p);
int  wallet_repay(const char *name, Money amount, Player *p);
Money wallet_jackpot(void);
enum { BOARD_MONTH, BOARD_PROFIT, BOARD_DAY, BOARD_EVER, BOARD_WINNERS, BOARDS };
typedef struct { char name[64]; Money score; char note[40]; } BoardRow;
int  wallet_board(int board, BoardRow *r, int max);
int  wallet_has(const char *name);
void wallet_rename(const char *from, const char *to);
long today_utc(void);                                       /* yyyymmdd */
const char *money(Money v);                                 /* "$12,345"; good for four at a time */
#endif

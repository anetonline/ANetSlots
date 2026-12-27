/* ANetSlots -- the machines: reels, pay tables, and what one spin does.
 *
 * A spin is worked out from start to end the moment it's bought: the reels,
 * and everything the bonus will give (every free spin, tomb and turn of the
 * wheel).  The screen then only shows it.  So hanging up loses nothing, and
 * nothing the player does while watching can change it. */
#ifndef AS_MACHINE_H
#define AS_MACHINE_H
#define REELS 5
#define ROWS 3
#define STOPS 40
#define LINES 10
#define SYMBOLS 9
#define FREE_MAX 20
#define WHEEL_PARTS 12
#define TOMB_PRIZES 9
#define TOMBS 12
enum { SEVENS, PHARAOH, COSMIC, PIRATE, MACHINES };
enum { SYM_WILD = 7, SYM_BONUS = 8 };
typedef struct { short pay[SYM_WILD + 1][3], bonus[3]; } PayTable;       /* 3, 4, 5 of a kind: times the line bet; bonus: times the bet */
extern const unsigned char g_strip[MACHINES][REELS][STOPS], g_line[LINES][REELS];
extern const PayTable g_pays[MACHINES];
extern const short g_wheel[WHEEL_PARTS], g_tomb[TOMB_PRIZES], g_return[MACHINES];      /* g_return: of every $100 bet, paid back in the long run, without the jackpot */

typedef struct { int line, symbol, count; long pay; } LineWin;
typedef struct {                                            /* the reels at rest */
    unsigned char stop[REELS], grid[REELS][ROWS];           /* grid: with any wilds that stayed */
    LineWin win[LINES];
    int wins, bonus;                                        /* bonus: how many bonus symbols show */
    long bonus_pay, pay;                                    /* pay: all of it */
} Reels;
typedef struct {
    int machine;
    long bet;                                               /* a multiple of 10: ten lines */
    Reels reels;
    int frees, twice;                                       /* free spins; twice: they pay double */
    Reels free[FREE_MAX];
    int tombs, tomb[TOMBS], tomb_rest[TOMBS];               /* opened, in this order: times the bet, 0 the mummy; rest: what the others held */
    int wheel, times;                                       /* wheel: the part it stops at, -1 none; times: tombs and wheel count this often */
    long extra;                                             /* what the bonus paid */
    long total;                                             /* and everything */
    long jackpot;                                           /* the house jackpot, over and above total */
} Spin;
typedef unsigned (*RandFn)(void *ctx, unsigned below);      /* 0 .. below - 1, evenly */

extern const char *const MACHINE_NAME[MACHINES], *const SYMBOL_NAME[MACHINES][SYMBOLS];
void reels_score(int machine, long bet, Reels *r);          /* fills in the wins from the grid */
void reels_stop(int machine, const unsigned char stop[REELS], Reels *r);       /* the grid from the stops */
void machine_spin(int machine, long bet, RandFn rnd, void *ctx, Spin *s);      /* no jackpot: that's the house's (wallet.h) */
int  random_secure(void);                                   /* 0: this system has no good source of chance */
unsigned rand_secure(void *unused, unsigned below);
typedef struct { unsigned long long s[2]; } Seeded;         /* the same for everybody: the Daily Challenge */
void seed_from(Seeded *r, const char *text);
unsigned rand_seeded(void *seeded, unsigned below);
#endif

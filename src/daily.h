/* ANetSlots -- the Daily Challenge: ten rounds on the same reels for every
 * caller on every BBS until midnight UTC.  Spin, hold what you like, spin the
 * rest once more.  Both spins of every round are fixed by the day, so only the
 * holds matter.  One try a day, kept round by round. */
#ifndef AS_DAILY_H
#define AS_DAILY_H
#include "machine.h"
#define ROUNDS 10
typedef struct { char name[64]; long day, score; int round, spun, streak; } DailyRow;      /* round: how many are done; spun: the first spin of the next one has been seen */
int  daily_machine(long day);
void daily_reels(long day, int round, unsigned hold, int second, Reels *r);      /* hold: bits, the reels that stay in the second spin */
long daily_points(const Reels *r);
void daily_get(const char *name, long day, DailyRow *r);      /* a fresh one if they haven't started */
int  daily_put(const DailyRow *was, const DailyRow *r);       /* was: as last read or written. 1; 0: disk trouble; -1: another session has played on */
int  daily_board(long day, DailyRow *r, int max);             /* who has finished, best first */
void daily_rename(const char *from, const char *to);
#endif

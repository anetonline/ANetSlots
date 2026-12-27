/* ANetSlots -- the reels on the screen: five windows of three symbols. */
#ifndef AS_REELS_H
#define AS_REELS_H
#include "machine.h"
#define RX(reel) (24 + (reel) * 80)                 /* units, see stage.h */
#define RY 80
#define RB (RY + ROWS * 64)
#define RCOL(reel) (4 + (reel) * 10)                /* text */
#define RROW(row) (6 + (row) * 4)
void reels_show(int machine, const Reels *r);       /* at rest; machine < 0: the jackpot on every one */
/* spun: bits, the reels that turn (the others stay); stuck: cells that don't move, or NULL.  A key hurries it. */
void reels_spin(int machine, const Reels *to, unsigned spun, unsigned char (*stuck)[ROWS], int fast);
void reels_line(int machine, const Reels *r, int win, int blink);      /* frames round one line's win; win == r->wins: round the bonus symbols; -1: none */
void reels_held(int machine, const Reels *r, unsigned hold);
void reels_lights(int phase);                       /* the marquee's bulbs: 0, 1, or -1 as they were */
void reels_party(int machine, const Reels *r, int ms, int coins);      /* lights, and coins raining down; a key ends it */
int  reels_lever(void);                             /* pulls it, and lets it go */
void reels_knob(void);
int  reels_ms(int ms);                              /* at the speed the sysop set: spin_speed */
void reels_pace(int ms);                            /* waits until another frame may go out */
int  reels_key(void);                               /* what was pressed meanwhile, or 0 */
void reels_banner(const char *big, const char *a, const char *b);      /* a box over the reels; b may be NULL */
#endif

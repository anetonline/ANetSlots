/* ANetSlots -- the screens. */
#ifndef AS_PLAY_H
#define AS_PLAY_H
#include "wallet.h"
int  play_machine(const char *name, int machine);     /* 0: the caller is gone */
int  play_challenge(const char *name);
int  play_vault(const char *name);
int  play_leaders(const char *name, int board);
void play_mugged(const Player *p, Money taken);       /* outside, in the street */
void help_pays(int machine);
void help_pages(void);
int  play_wait(int ms);                               /* a key, or that long */
int  ask_amount(int x, int y, const char *what, Money most, Money *v);
#endif

/* ANetSlots -- the machines.  See machine.h. */
#include "machine.h"
#include "sha256.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#endif
const char *const MACHINE_NAME[MACHINES] = { "Lucky Sevens", "Pharaoh's Gold", "Cosmic Cash", "Pirate's Plunder" };
const char *const SYMBOL_NAME[MACHINES][SYMBOLS] = {
    { "Cherries", "Lemon", "Plum", "Grapes", "Bell", "Bar", "Seven", "Wild", "Star" }, { "Urn", "Ankh", "Eye", "Scarab", "Cat", "Jackal", "Pharaoh", "Wild", "Pyramid" },
    { "Crystal", "Emerald", "Moon", "Planet", "Rocket", "Saucer", "Alien", "Wild", "Comet" }, { "Barrel", "Anchor", "Compass", "Cutlass", "Helm", "Ship", "Skull", "Wild", "Chest" } };

/* ------------------------------------------------------------------ */
/*  Chance                                                             */
/* ------------------------------------------------------------------ */
static int bytes(void *p, size_t n)
{
#ifdef _WIN32
    static HCRYPTPROV h;
    if (!h && !CryptAcquireContextA(&h, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT | CRYPT_SILENT)) return 0;
    return CryptGenRandom(h, (DWORD)n, (BYTE *)p) != 0;
#else
    static FILE *f;
    if (!f && !(f = fopen("/dev/urandom", "rb"))) return 0;
    return fread(p, 1, n, f) == n;
#endif
}
int random_secure(void) { uint32_t v; return bytes(&v, sizeof v); }
static unsigned evenly(uint32_t (*next)(void *), void *ctx, unsigned below)
{
    uint32_t v, top = UINT32_MAX - (uint32_t)(((uint64_t)UINT32_MAX + 1) % below);      /* the few at the end would make low numbers likelier */
    do v = next(ctx); while (v > top);
    return v % below;
}
static uint32_t next_secure(void *u) { uint32_t v = 0; (void)u; bytes(&v, sizeof v); return v; }
unsigned rand_secure(void *u, unsigned below) { return evenly(next_secure, u, below); }
static uint32_t next_seeded(void *p)                        /* splitmix64 over a counter, keyed by the seed */
{
    Seeded *r = p;
    uint64_t z = (r->s[0] += 0x9E3779B97F4A7C15ull) ^ r->s[1];
    z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull; z = (z ^ z >> 27) * 0x94D049BB133111EBull;
    return (uint32_t)((z ^ z >> 31) >> 16);
}
unsigned rand_seeded(void *p, unsigned below) { return evenly(next_seeded, p, below); }

/* ------------------------------------------------------------------ */
/*  The reels                                                          */
/* ------------------------------------------------------------------ */
void reels_stop(int m, const unsigned char stop[REELS], Reels *r)
{
    int i, j;
    memset(r, 0, sizeof *r); memcpy(r->stop, stop, REELS);
    for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) r->grid[i][j] = g_strip[m][i][(stop[i] + j) % STOPS];
}
void reels_score(int m, long bet, Reels *r)
{
    const PayTable *t = &g_pays[m];
    int l, i, j;
    r->wins = r->bonus = 0; r->pay = 0;
    for (l = 0; l < LINES; l++) {                           /* from the left; a wild stands in for anything but the bonus */
        int s[REELS], w = 0, n = 0, best = 0, symbol = 0, count = 0;
        for (i = 0; i < REELS; i++) s[i] = r->grid[i][g_line[l][i]];
        while (w < REELS && s[w] == SYM_WILD) w++;
        if (w >= 3) { best = t->pay[SYM_WILD][w - 3]; symbol = SYM_WILD; count = w; }
        if (w < REELS && s[w] != SYM_BONUS) {
            for (n = w; n < REELS && (s[n] == s[w] || s[n] == SYM_WILD); n++) ;
            if (n >= 3 && t->pay[s[w]][n - 3] > best) { best = t->pay[s[w]][n - 3]; symbol = s[w]; count = n; }
        }
        if (best) { LineWin *v = &r->win[r->wins++]; v->line = l; v->symbol = symbol; v->count = count; v->pay = best * (bet / LINES); r->pay += v->pay; }
    }
    for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) r->bonus += r->grid[i][j] == SYM_BONUS;
    r->bonus_pay = r->bonus >= 3 ? t->bonus[(r->bonus > 5 ? 5 : r->bonus) - 3] * bet : 0;
    r->pay += r->bonus_pay;
}
static void turn(int m, RandFn rnd, void *ctx, Reels *r)
{
    unsigned char stop[REELS];
    int i;
    for (i = 0; i < REELS; i++) stop[i] = (unsigned char)rnd(ctx, STOPS);
    reels_stop(m, stop, r);
}
void machine_spin(int m, long bet, RandFn rnd, void *ctx, Spin *s)
{
    int i, j, k, b;
    memset(s, 0, sizeof *s);
    s->machine = m; s->bet = bet; s->wheel = -1; s->times = 1;
    turn(m, rnd, ctx, &s->reels); reels_score(m, bet, &s->reels);
    b = s->reels.bonus > 5 ? 5 : s->reels.bonus;
    if (b >= 3) {
        static const int FREES[] = { 8, 12, 20 };
        if (m == SEVENS || m == COSMIC) {
            unsigned char stuck[REELS][ROWS] = { { 0 } };
            s->frees = FREES[b - 3]; s->twice = m == SEVENS;
            for (k = 0; k < s->frees; k++) {
                Reels *r = &s->free[k];
                turn(m, rnd, ctx, r);
                if (m == COSMIC) for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) {
                    if (stuck[i][j]) r->grid[i][j] = SYM_WILD;             /* wilds stay to the last free spin */
                    else if (r->grid[i][j] == SYM_WILD) stuck[i][j] = 1;
                }
                reels_score(m, bet, r);
                if (m == COSMIC) { r->pay -= r->bonus_pay; r->bonus_pay = 0; }      /* bonus symbols count for nothing here */
                s->extra += r->pay * (s->twice ? 2 : 1);
            }
        } else if (m == PHARAOH) {
            int all[TOMBS] = { 0 }, open = 1;
            for (i = 0; i < TOMB_PRIZES; i++) all[i] = g_tomb[i];           /* and three mummies */
            for (i = TOMBS - 1; i > 0; i--) { j = (int)rnd(ctx, (unsigned)i + 1); k = all[i]; all[i] = all[j]; all[j] = k; }
            s->times = b - 2;
            for (i = 0; i < TOMBS; i++) {
                if (open) { s->tomb[s->tombs++] = all[i]; s->extra += all[i] * bet * s->times; if (!all[i]) open = 0; }
                else s->tomb_rest[i - s->tombs] = all[i];
            }
        } else {
            s->times = b - 2; s->wheel = (int)rnd(ctx, WHEEL_PARTS); s->extra = g_wheel[s->wheel] * bet * s->times;
        }
    }
    s->total = s->reels.pay + s->extra;
}
void seed_from(Seeded *r, const char *text)
{
    SHA h;
    unsigned char d[32];
    int i;
    sha_init(&h); sha_add(&h, text, strlen(text)); sha_end(&h, d);
    r->s[0] = r->s[1] = 0;
    for (i = 0; i < 16; i++) r->s[i / 8] = r->s[i / 8] << 8 | d[i];
}

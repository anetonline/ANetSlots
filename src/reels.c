/* ANetSlots -- the reels on the screen.  See reels.h. */
#include <math.h>
#include <stdint.h>
#include "reels.h"
#include "snd.h"
#include "stage.h"
#include "ui.h"
#include "wallet.h"
#include <stdio.h>
#include <string.h>
static signed char s_mark[REELS][ROWS];                     /* what frame is on it: 0 none */
static int symbol(int m, int s) { return m < 0 ? HD_JACKPOT : HD_SYMBOLS + m * SYMBOLS + s; }
/* half blocks are too small for the words */
static void label(int m, int reel, int row, int s)
{
    const char *t = m < 0 ? " A-NET " : s == SYM_WILD ? " WILD " : s == SYM_BONUS ? m == SEVENS ? " FREE " : " BONUS " : m == SEVENS && s == 5 ? " BAR " : NULL;
    if (st_hd() || !t) return;
    scr_put(RCOL(reel) + (9 - (int)strlen(t)) / 2, RROW(row) + (m < 0 ? 1 : 2), t, m < 0 ? ATTR(WHITE, RED) : s == SYM_WILD ? ATTR(YELLOW, RED) : s == SYM_BONUS ? ATTR(WHITE, BLUE) : ATTR(WHITE, BLACK));
    if (m < 0) scr_put(RCOL(reel), RROW(row) + 2, " JACKPOT ", ATTR(YELLOW, RED));
}
static void frame(int id, int reel, int row) { st_put(id, RX(reel), RY + row * SYM_H); }
static void cell(int m, const Reels *r, int reel, int row) { st_tile(symbol(m, r->grid[reel][row]), RX(reel), RY + row * SYM_H, RY, RB); }
static void gaps(void) { int i; for (i = 0; i + 1 < REELS; i++) { st_clear(RX(i) + SYM_W, RY, 8, RB - RY); st_fill(RX(i) + SYM_W, RY, 8, RB - RY, TC_RGB(84, 84, 84)); } }      /* between the reels: a coin or a banner may have been there */
void reels_show(int m, const Reels *r)
{
    int i, j;
    gaps();
    for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) { cell(m, r, i, j); s_mark[i][j] = 0; }
    st_show();
    for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) label(m, i, j, r->grid[i][j]);
}
int reels_ms(int ms) { return ms * 100 / g_cfg.spin_speed; }
static int s_key;                                           /* pressed while something moved */
void reels_pace(int ms)                                     /* the terminal's answer, "drawn", comes in with the keys */
{
    static uint64_t next;                                   /* frames keep time by the clock; a slow line may make them fewer, a fast one never makes them more */
    uint64_t now;
    for (;;) {
        int k = ui_poll();
        if (k != KEY_NONE) s_key = k;
        now = term_now();
        if ((now >= next && term_pace_ready(ms)) || !term_online()) break;
        if (k == KEY_NONE) term_sleep(now < next && next - now < 4 ? (int)(next - now) : 4);
    }
    next = now < next + (uint64_t)ms ? next + (uint64_t)ms : now + (uint64_t)ms;
}
int reels_key(void) { int k = s_key; s_key = 0; return k; }
static void send(void) { st_show(); scr_flush(); term_pace_sent(); }

void reels_spin(int m, const Reels *to, unsigned spun, unsigned char (*stuck)[ROWS], int fast)
{
    const int SLIDE = reels_ms(300);
    int stop[REELS], done[REELS] = { 0 }, i, j, left = 0, at = reels_ms(fast ? 330 : 620), seen = 0, worry = 0, hurry = 0;
    uint64_t start = term_now();
    for (i = 0; i < REELS; i++) {
        stop[i] = 0; done[i] = !(spun >> i & 1);
        if (!done[i]) {
            if (seen >= 2 && m >= 0 && !stuck && !fast) { at += reels_ms(750); worry |= 1 << i; }      /* one more would do it */
            stop[i] = at; at += reels_ms(fast ? 90 : 260); left++;
        }
        for (j = 0; j < ROWS; j++) { seen += to->grid[i][j] == SYM_BONUS; s_mark[i][j] = 0; }
    }
    snd_sfx(SFX_SPIN); term_pace_reset(); reels_key();
    while (left && term_online()) {
        int t, landed = 0, k;
        reels_pace(st_hd() ? 40 : 50);
        t = (int)(term_now() - start);
        if ((k = reels_key()) && !hurry) { hurry = 1; for (i = 0; i < REELS; i++) if (!done[i] && stop[i] > t + SLIDE + 20) stop[i] = t + SLIDE + 20; }
        for (i = 0; i < REELS; i++) {
            if (done[i]) continue;
            if (t >= stop[i]) {
                for (j = 0; j < ROWS; j++) cell(m, to, i, j);
                done[i] = 1; left--; landed |= 1 << i;
            } else if (t > stop[i] - SLIDE) {               /* the last few symbols: past the stop a little, and back */
                double u = (double)(t - stop[i] + SLIDE) / SLIDE, v = 1 - u;
                int d = (int)(180 * v * v - 26 * sin(3.14159 * u) * u);
                for (j = -4; j <= ROWS; j++) {
                    int y = RY + j * SYM_H - d + (d > 0 ? 0 : 0);
                    if (y > RY - SYM_H && y < RB) st_tile(symbol(m, g_strip[m][i][(to->stop[i] + j + STOPS) % STOPS]), RX(i), y, RY, RB);
                }
            } else {
                int o = (int)((long)t * 9 / 8 * g_cfg.spin_speed / 100 + i * 37) % (3 * SYM_H);
                for (j = -3; j < ROWS; j++) { int y = RY + j * SYM_H + o; if (y > RY - SYM_H && y < RB) st_tile(HD_BLUR + m * 3 + (j + 3) % 3, RX(i), y, RY, RB); }
            }
            if (stuck) for (j = 0; j < ROWS; j++) if (stuck[i][j]) { st_tile(symbol(m, SYM_WILD), RX(i), RY + j * SYM_H, RY, RB); frame(HD_FRAME + 1, i, j); }
        }
        st_show();
        for (i = 0; i < REELS; i++) if (landed >> i & 1) for (j = 0; j < ROWS; j++) label(m, i, j, to->grid[i][j]);
        scr_flush(); term_pace_sent();
        for (i = 0; i < REELS; i++) if (landed >> i & 1) {
            int b = 0;
            for (j = 0; j < ROWS; j++) b |= to->grid[i][j] == SYM_BONUS;
            snd_sfx(b && !stuck ? SFX_LAND : SFX_STOP);
            if (i + 1 < REELS && worry >> (i + 1) & 1 && !hurry) snd_sfx(SFX_WORRY);
        }
    }
    reels_show(m, to); scr_flush();
}
void reels_line(int m, const Reels *r, int win, int blink)
{
    int i, j;
    signed char want[REELS][ROWS] = { { 0 } };
    if (win >= 0 && win < r->wins) for (i = 0; i < r->win[win].count; i++) want[i][g_line[r->win[win].line][i]] = (signed char)(1 + blink);
    else if (win >= 0) for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) if (r->grid[i][j] == SYM_BONUS) want[i][j] = (signed char)(1 + blink);
    for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) if (want[i][j] != s_mark[i][j]) { cell(m, r, i, j); if (want[i][j]) frame(HD_FRAME + want[i][j] - 1, i, j); }
    st_show();
    for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) if (want[i][j] != s_mark[i][j]) { label(m, i, j, r->grid[i][j]); s_mark[i][j] = want[i][j]; }
}
void reels_held(int m, const Reels *r, unsigned hold)
{
    int i, j;
    for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) { int w = hold >> i & 1 ? 3 : 0; if (s_mark[i][j] != w) { cell(m, r, i, j); if (w) frame(HD_HELD, i, j); } }
    st_show();
    for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) { int w = hold >> i & 1 ? 3 : 0; if (s_mark[i][j] != w) { label(m, i, j, r->grid[i][j]); s_mark[i][j] = (signed char)w; } }
}
void reels_lights(int phase)
{
    if (!st_hd()) return;                                   /* no bulbs there */
    st_back(56, 0, 528, 16); st_back(56, 52, 528, 16);
    if (phase >= 0) { st_put(HD_LIT_TOP + phase, 60, 2); st_put(HD_LIT_LOW + phase, 60, 54); }
}
void reels_party(int m, const Reels *r, int ms, int coins)
{
    static struct { int x, y, v, k; } c[24];
    uint64_t start = term_now();
    int i, j, t, n = coins > 24 ? 24 : coins, phase = -1;
    reels_key();
    for (i = 0; i < n; i++) { c[i].x = 24 + (int)rand_secure(NULL, 368); c[i].y = -(int)rand_secure(NULL, 260); c[i].v = 5 + (int)rand_secure(NULL, 6); c[i].k = (int)rand_secure(NULL, 4); }
    term_pace_reset();
    while ((t = (int)(term_now() - start)) < ms && term_online()) {
        reels_pace(st_hd() ? 70 : 90);
        if (reels_key() && t > 500) break;
        if (phase != t / 220 % 2) { phase = t / 220 % 2; reels_lights(phase); }
        if (n) {
            gaps(); for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) cell(m, r, i, j);
            for (i = 0; i < n; i++) {
                static const int TURN[] = { 0, 1, 2, 1 };
                int y = c[i].y += c[i].v * 2;
                if (y > RB - RY - 24 && t < ms - 900) { c[i].y = -24; c[i].x = 24 + (int)rand_secure(NULL, 368); }
                if (y >= 0 && y <= RB - RY - 24) st_put(HD_COIN + TURN[(c[i].k + t / 90) % 4], c[i].x, RY + y);
            }
        }
        send();
    }
    reels_lights(-1); reels_show(m, r); scr_flush();
}
/* ------------------------------------------------------------------ */
#define KNOB_X 422
static void knob(int y) { static int was = 96; st_back(KNOB_X, was - (was % 8), 24, 32); st_put(HD_KNOB, KNOB_X, y); was = y; }
void reels_knob(void) { knob(96); }
int reels_lever(void)
{
    static const int Y[] = { 112, 152, 200, 232, 232, 184, 128, 96 };
    unsigned i;
    snd_sfx(SFX_LEVER); term_pace_reset();
    for (i = 0; i < sizeof Y / sizeof Y[0]; i++) { reels_pace(reels_ms(36)); knob(Y[i]); send(); }
    return 1;
}
void reels_banner(const char *big, const char *a, const char *b)
{
    const char *t[] = { "", big, "", a, b, "" };
    int i, w = 0, y = 9;
    for (i = 1; i < 5; i++) if (t[i] && (int)strlen(t[i]) > w) w = (int)strlen(t[i]);
    if ((w += 6) > 49) w = 49;
    for (i = 0; i < 6; i++) if (t[i]) {
        char c[60];
        int n = (int)strlen(t[i]); if (n > w) n = w;
        memset(c, ' ', sizeof c); memcpy(c + (w - n) / 2, t[i], (size_t)n); c[w] = 0;
        st_text(4 + (49 - w) / 2, y++, c, ATTR(i == 1 ? YELLOW : WHITE, RED));
    }
}

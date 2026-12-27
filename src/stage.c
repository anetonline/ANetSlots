/* ANetSlots -- pictures and what moves on them.  See stage.h.
 *
 * HD: image buffer 1 holds the sprites (caps.c), buffer 0 a clean copy of the
 * picture.  Whatever was put since the last time goes out in one synchronized
 * update, so nothing flickers.  Half blocks: a canvas, of which only the cells
 * that were touched are sent on. */
#include "stage.h"
#include "caps.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#define APC "\x1b_SyncTERM:"
#define ST  "\x1b\\"
#define PW 80
#define PH (SCR_H * 2)
static int s_hd;
static char s_frame[60000];
static size_t s_len;
static Color s_px[PH][PW], s_bg[PH][PW];
static unsigned char s_touched[SCR_H][PW];

/* The nearest of 256 colors, but keeping the hue: plain nearest turns every
 * dark brown and green gray. */
Color st_shade(Color c)
{
    static short memo[4096];                 /* by 4 bits of each; 0: not worked out yet */
    static const unsigned char L[6] = { 0, 95, 135, 175, 215, 255 };
    int r = TC_R(c), g = TC_G(c), b = TC_B(c), k = (r >> 4) << 8 | (g >> 4) << 4 | b >> 4, i, best = 16;
    long least = 1L << 30;
    if (term_24bit()) return c;
    for (i = 0; i < TWINS; i++) if (g_twin[i].rgb == c) return term_256() ? g_twin[i].x256 : g_twin[i].dos;
    if (memo[k]) return (Color)memo[k];
    r = (r & 0xF0) + 8; g = (g & 0xF0) + 8; b = (b & 0xF0) + 8;
    for (i = 16; i < 256; i++) {
        int R = i < 232 ? L[(i - 16) / 36] : 8 + (i - 232) * 10, G = i < 232 ? L[(i - 16) / 6 % 6] : R, B = i < 232 ? L[(i - 16) % 6] : R;
        int y = (r * 3 + g * 6 + b) / 10 - (R * 3 + G * 6 + B) / 10, u = (r - g) - (R - G), v = (g - b) - (G - B);
        long d = 2L * y * y + 2L * u * u + 2L * v * v;
        if (r - g > 14 && g - b > 14 && (R <= G || G <= B)) d += 40L * (r - b) * (r - b) / 4;
        if (d < least && i != 255) { least = d; best = i; }
    }
    memo[k] = (short)best;
    return (Color)best;
}

int st_hd(void) { return s_hd; }
static void out(const char *fmt, ...)
{
    char b[300];
    int n;
    va_list ap;
    va_start(ap, fmt); n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (n > 0 && (size_t)n < sizeof b && s_len + (size_t)n < sizeof s_frame) { memcpy(s_frame + s_len, b, (size_t)n + 1); s_len += (size_t)n; }
}
static int down8(int v) { return v >= 0 ? (v + 4) / 8 : -((-v + 3) / 8); }
static int px(int x) { return x * g_hds->cw / 8; }          /* units to pixels */
static int py(int y) { return y * g_hds->ch / 16; }
static void dot(int x, int y, Color c)
{
    if (x < 0 || x >= PW || y < 0 || y >= PH) return;
    s_px[y][x] = c; s_touched[y / 2][x] = 1;
}
static void start(void)
{
    scr_clear(ATTR(GRAY, BLACK));
    if (caps_hd_on()) scr_invalidate();                     /* a picture may be on the screen; without one, only what changed is sent */
    s_len = 0; s_frame[0] = 0; memset(s_touched, 0, sizeof s_touched);
}
void st_blank(void)
{
    int x, y;
    s_hd = caps_hd_on(); start();
    for (y = 0; y < PH; y++) for (x = 0; x < PW; x++) s_px[y][x] = s_bg[y][x] = BLACK;
}
void st_picture(int picture)
{
    const LoArt *a = &g_lo_picture[picture];
    const unsigned *p = term_24bit() ? a->px : a->flat;
    int x, y;
    s_hd = caps_hd_on() && caps_picture_ready(picture);
    start();
    for (y = 0; y < PH; y++) for (x = 0; x < PW; x++) s_px[y][x] = s_bg[y][x] = y < a->h ? p[y * PW + x] : (Color)BLACK;
    if (s_hd) {
        const HdPicture *h = &g_hd_picture[g_hds - g_hd_sheets][picture];
        char b[80];
        scr_hole(1, 1, SCR_W, a->h / 2); caps_draw_picture(picture, 1, a->h / 2);
        snprintf(b, sizeof b, APC "P;Copy;B=0;X=0;Y=0;W=%d;H=%d" ST, h->w, h->h); scr_pre(b);
        return;
    }
    for (y = 0; y < a->h / 2; y++) memset(s_touched[y], 1, PW);
    st_show();
}
void st_put(int id, int x, int y)
{
    if (id < 0 || id >= HD_COUNT) return;
    if (s_hd) {
        const HdRect *r = &g_hds->rect[id];
        int X = px(x), Y = py(y), w = r->w, h = r->h, sx = 0, sy = 0;
        if (X < 0) { sx = -X; X = 0; }
        if (Y < 0) { sy = -Y; Y = 0; }
        if (X + w - sx > SCR_W * g_hds->cw) w = SCR_W * g_hds->cw - X + sx;
        if (Y + h - sy > SCR_H * g_hds->ch) h = SCR_H * g_hds->ch - Y + sy;
        if (w <= sx || h <= sy) return;
        out(APC "P;Paste;B=1;MBUF;SX=%d;SY=%d;SW=%d;SH=%d;MX=%d;MY=%d;DX=%d;DY=%d" ST, r->x + sx, r->y + sy, w - sx, h - sy, r->x + sx, r->y + sy, X, Y);
    } else {
        const LoArt *a = &g_lo[id];
        const unsigned *p = term_24bit() ? a->px : a->flat;
        int i, j, X = down8(x), Y = down8(y);
        for (j = 0; j < a->h; j++) for (i = 0; i < a->w; i++) if (p[j * a->w + i]) dot(X + i, Y + j, p[j * a->w + i]);
    }
}
void st_tile(int id, int x, int y, int top, int bottom)
{
    if (s_hd) {
        const HdRect *r = &g_hds->rect[id];
        int Y = py(y), y0 = py(top), y1 = py(bottom), sy = 0, h = r->h;
        if (Y < y0) { sy = y0 - Y; h -= sy; Y = y0; }
        if (Y + h > y1) h = y1 - Y;
        if (h > 0) out(APC "P;Paste;B=1;SX=%d;SY=%d;SW=%d;SH=%d;DX=%d;DY=%d" ST, r->x, r->y + sy, r->w, h, px(x), Y);
    } else {
        const LoArt *a = &g_lo[id];
        const unsigned *p = term_24bit() ? a->px : a->flat;
        int i, j, X = down8(x), Y = down8(y);
        for (j = 0; j < a->h; j++) if (Y + j >= down8(top) && Y + j < down8(bottom)) for (i = 0; i < a->w; i++) dot(X + i, Y + j, p[j * a->w + i]);
    }
}
void st_back(int x, int y, int w, int h)
{
    if (s_hd) { int X = px(x), Y = py(y); out(APC "P;Paste;B=0;SX=%d;SY=%d;SW=%d;SH=%d;DX=%d;DY=%d" ST, X, Y, px(x + w) - X, py(y + h) - Y, X, Y); }
    else { int i, j; for (j = down8(y); j < down8(y + h); j++) for (i = down8(x); i < down8(x + w); i++) if (i >= 0 && i < PW && j >= 0 && j < PH) dot(i, j, s_bg[j][i]); }
}
void st_fill(int x, int y, int w, int h, Color c)
{
    int i, j;
    if (s_hd) return;
    for (j = down8(y); j < down8(y + h); j++) for (i = down8(x); i < down8(x + w); i++) if (i >= 0 && i < PW && j >= 0 && j < PH) dot(i, j, c);
}
void st_clear(int x, int y, int w, int h)
{
    if (s_hd) scr_hole(x / 8 + 1, y / 16 + 1, w / 8, h / 16);      /* whatever text was there is gone */
    st_back(x, y, w, h);
}
void st_hole(int x, int y, int w, int h) { if (s_hd) scr_hole(x / 8 + 1, y / 16 + 1, w / 8, h / 16); }
void st_show(void)
{
    int x, y;
    if (s_hd) { if (s_len) scr_pre(s_frame); s_len = 0; s_frame[0] = 0; return; }
    for (y = 0; y < SCR_H; y++) for (x = 0; x < PW; x++) if (s_touched[y][x]) { scr_putc2(x + 1, y + 1, 0xDF, st_shade(s_px[y * 2][x]), st_shade(s_px[y * 2 + 1][x])); s_touched[y][x] = 0; }
}
void st_text(int x, int y, const char *s, uint8_t attr)
{
    /* SyncTERM doesn't draw a character again that it has there already, even
     * with a picture pasted over it: the colors change a hair every time */
    static const unsigned char EGA[16][3] = { { 0, 0, 0 }, { 0, 0, 168 }, { 0, 168, 0 }, { 0, 168, 168 }, { 168, 0, 0 }, { 168, 0, 168 }, { 168, 84, 0 }, { 168, 168, 168 },
                                              { 84, 84, 84 }, { 84, 84, 255 }, { 84, 255, 84 }, { 84, 255, 255 }, { 255, 84, 84 }, { 255, 84, 255 }, { 255, 255, 84 }, { 255, 255, 255 } };
    static int hair;
    const unsigned char *f = EGA[attr & 15], *b = EGA[attr >> 4 & 7];
    int n = (int)strlen(s), i;
    if (!s_hd) { scr_put(x, y, s, attr); return; }
    hair = (hair + 1) % 3; scr_hole(x, y, n, 1);
    for (i = 0; i < n; i++) scr_putc2(x + i, y, (unsigned char)s[i], TC_RGB(f[0], f[1], f[2]), TC_RGB(b[0], b[1], b[2] + hair));
}

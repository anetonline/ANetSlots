/* ANetSlots -- the leaderboards: this BBS beside all of them. */
#include "daily.h"
#include "hot.h"
#include "play.h"
#include "scorehub.h"
#include "snd.h"
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ROWS_MAX 13
/* tabs, and which boards: BOARDS is the Daily Challenge */
static const struct { const char *tab, *about; int board; const char *hub; } T[] = {
    { " Today ", "Today's biggest win, worked out for a $100 bet. Jackpots don't count.", BOARD_DAY, HUB_BESTDAY }, { " Daily Challenge ", "Today's ten rounds, the same for everybody.", BOARDS, HUB_TODAY }, { " Best win ever ", "The biggest win ever, worked out for a $100 bet. Jackpots don't count.", BOARD_EVER, HUB_CAREER },
    { " This month ", "Won, less what was bet, since the first of the month.", BOARD_PROFIT, NULL }, { " Jackpots ", "Everybody who has won the A-Net Jackpot on this BBS.", BOARD_WINNERS, NULL } };
#define TABS ((int)(sizeof T / sizeof T[0]))
static int s_tab;
/* the hub's answer comes in by itself, from the sync running beside us */
static long file_sum(void) { HubRow r[ROWS_MAX]; long age, s = 0; int i, n = T[s_tab].hub ? hub_board(T[s_tab].hub, r, ROWS_MAX, &age) : 0; for (i = 0; i < n; i++) s = s * 31 + r[i].score + r[i].player[0]; return s + n; }
static long s_sum;
static int tick(void) { long n = file_sum(); int c = n != s_sum; s_sum = n; return c; }
static void rule(int x, int y, int n) { while (n--) scr_putc(x++, y, 0xC4, ATTR(DGRAY, BLACK)); }
/* what doesn't fit ends in two dots, so nobody takes it for the whole name */
static void shown(int x, int y, const char *s, int room, uint8_t attr)
{
    if ((int)strlen(s) <= room) scr_put(x, y, s, attr); else scr_printf(x, y, attr, "%.*s..", room - 2, s);
}
static int here(BoardRow *a, const char *name, char *line, size_t cap)
{
    int n = 0, i;
    Player p;
    if (T[s_tab].board == BOARDS) {
        DailyRow r[ROWS_MAX], me;
        n = daily_board(today_utc(), r, ROWS_MAX);
        for (i = 0; i < n; i++) { snprintf(a[i].name, sizeof a[i].name, "%.63s", r[i].name); a[i].score = r[i].score; a[i].note[0] = 0; }
        daily_get(name, today_utc(), &me);
        if (me.round < ROUNDS) snprintf(line, cap, "It waits for you on the casino floor, under the star.");
        else if (me.streak > 1) snprintf(line, cap, "You made %ld points. %d days in a row!", me.score, me.streak);
        else snprintf(line, cap, "You made %ld points. A new one starts at midnight UTC.", me.score);
        return n;
    }
    n = wallet_board(T[s_tab].board, a, ROWS_MAX);
    line[0] = 0;
    if (wallet_open(name, &p, NULL)) {
        if (T[s_tab].board == BOARD_DAY) snprintf(line, cap, p.fair_day ? "Yours today: %s for a $100 bet." : "You haven't won anything today. Yet.", money(p.fair_day));
        else if (T[s_tab].board == BOARD_EVER) snprintf(line, cap, p.fair_best ? "Yours: %s for a $100 bet, at %s." : "Win something, and you're on the board.", money(p.fair_best), MACHINE_NAME[p.best_machine]);
        else if (T[s_tab].board == BOARD_PROFIT) snprintf(line, cap, p.won >= p.lost ? "You're %s ahead this month." : "You're %s behind this month.", money(p.won > p.lost ? p.won - p.lost : p.lost - p.won));
        else snprintf(line, cap, "It stands at %s now.", money(wallet_jackpot()));
    }
    return n;
}
int play_leaders(const char *name, int board)
{
    int i, k;
    for (s_tab = i = 0; i < TABS; i++) if (T[i].board == board) s_tab = i;
    hub_spawn_sync();                                       /* what's new, in the background */
    for (;;) {
        BoardRow a[ROWS_MAX];
        HubRow h[ROWS_MAX];
        char line[120];
        int n, x = 7, cash = T[s_tab].board != BOARDS;
        long age;
        ui_page(" LEADERS ");
        for (i = 0; i < TABS; i++) { int w = (int)strlen(T[i].tab); ui_word(x, 3, T[i].tab, w, 2, i == s_tab); hot_area(x, 3, w, 1, 3000 + i); x += w + 1; }
        scr_center(4, T[s_tab].about, ATTR(DGRAY, BLACK));
        n = here(a, name, line, sizeof line);
        if (T[s_tab].hub) {                                 /* a BBS's name may have 20 letters, and they all fit */
            scr_put(3, 6, "THIS BBS", ATTR(LCYAN, BLACK)); scr_put(32, 6, "ALL BBSES", ATTR(LCYAN, BLACK)); rule(3, 7, 27); rule(32, 7, 47);
            for (i = 0; i < n; i++) {
                scr_printf(2, 8 + i, ATTR(DGRAY, BLACK), "%3d", i + 1); shown(6, 8 + i, a[i].name, 14, ATTR(strcmp(a[i].name, name) ? WHITE : YELLOW, BLACK));
                if (cash) scr_printf(20, 8 + i, ATTR(LGREEN, BLACK), "%10s", money(a[i].score)); else scr_printf(20, 8 + i, ATTR(LGREEN, BLACK), "%10ld", (long)a[i].score);
            }
            s_sum = file_sum(); k = hub_board(T[s_tab].hub, h, ROWS_MAX, &age);
            for (i = 0; i < k; i++) {
                scr_printf(32, 8 + i, ATTR(DGRAY, BLACK), "%2d", i + 1); shown(35, 8 + i, h[i].player, 13, ATTR(strcmp(h[i].player, name) ? WHITE : YELLOW, BLACK));
                if (cash) scr_printf(48, 8 + i, ATTR(LGREEN, BLACK), "%10s", money(h[i].score)); else scr_printf(48, 8 + i, ATTR(LGREEN, BLACK), "%10ld", h[i].score);
                shown(59, 8 + i, h[i].bbs, 20, ATTR(GRAY, BLACK));
            }
            if (!hub_enabled()) { scr_put(32, 9, "Score sharing isn't set up on this BBS.", ATTR(GRAY, BLACK)); scr_put(32, 10, "The sysop can turn it on.", ATTR(DGRAY, BLACK)); }
            else if (!k) scr_put(32, 9, age < 0 ? "Nothing from the hub yet." : "Nobody has shared one yet.", ATTR(GRAY, BLACK));
        } else {
            rule(16, 7, 48);
            for (i = 0; i < n; i++) { scr_printf(16, 8 + i, ATTR(DGRAY, BLACK), "%3d", i + 1); scr_printf(21, 8 + i, ATTR(strcmp(a[i].name, name) ? WHITE : YELLOW, BLACK), "%.18s", a[i].name); scr_printf(40, 8 + i, ATTR(LGREEN, BLACK), "%14s", money(a[i].score)); scr_put(56, 8 + i, a[i].note, ATTR(GRAY, BLACK)); }
        }
        if (!n) { x = T[s_tab].hub ? 3 : 16; scr_put(x, 9, "Nobody yet.", ATTR(GRAY, BLACK)); scr_put(x, 10, "The top spot is free.", ATTR(GRAY, BLACK)); }
        scr_center(22, line, ATTR(YELLOW, BLACK));
        ui_footer("~Left/~Right board   ~Q back"); scr_flush();
        g_ui_tick = tick;
        k = ui_key(IDLE_MS);
        if (k == KEY_TICK) continue;
        if (k == KEY_NONE) return 0;
        if (k == KEY_LEFT || k == KEY_RIGHT) s_tab = (s_tab + (k == KEY_LEFT ? TABS - 1 : 1)) % TABS;
        else if (k >= 3000 && k < 3000 + TABS) s_tab = k - 3000;
        else { for (i = 0; i < TABS; i++) if (k == T[i].tab[1]) break; if (i == TABS) return 1; s_tab = i; }
        snd_sfx(SFX_SELECT);
    }
}

/* ANetSlots -- pay tables and the rules. */
#include "hot.h"
#include "play.h"
#include "stage.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>
static void head(const char *t) { char b[90]; int n = (int)strlen(t); scr_fill(1, 1, 80, 1, ' ', ATTR(WHITE, RED)); snprintf(b, sizeof b, "%s", t); scr_put(41 - n / 2, 1, b, ATTR(YELLOW, RED)); }
void help_pays(int m)
{
    static const char *const RULE[MACHINES] = {
        "3, 4 or 5 stars anywhere: 8, 12 or 20 free spins, and every win pays double.", "3, 4 or 5 pyramids anywhere open the tombs: prizes until you wake a mummy, x1, x2 or x3.",
        "3, 4 or 5 comets anywhere: 8, 12 or 20 free spins. Every wild that lands stays.", "3, 4 or 5 chests anywhere spin the treasure wheel: up to 100 times your bet, x1, x2 or x3." };
    static const int ORDER[SYMBOLS] = { 7, 6, 5, 4, 3, 2, 1, 0, 8 };
    char b[100];
    int i, k;
    ui_forget(); st_blank(); snprintf(b, sizeof b, "%s: what it pays, times your bet", MACHINE_NAME[m]); head(b);
    for (i = 0; i < SYMBOLS; i++) st_hole((2 + i % 3 * 26) * 8, (2 + i / 3 * 5) * 16, SYM_W, SYM_H), st_put(HD_SYMBOLS + m * SYMBOLS + ORDER[i], (2 + i % 3 * 26) * 8, (2 + i / 3 * 5) * 16);
    st_show();
    for (i = 0; i < SYMBOLS; i++) {
        int s = ORDER[i], x = 13 + i % 3 * 26, y = 3 + i / 3 * 5;
        scr_put(x, y, SYMBOL_NAME[m][s], ATTR(YELLOW, BLACK));
        for (k = 2; k >= 0; k--) {
            if (s == SYM_BONUS) snprintf(b, sizeof b, "%d  %7d", k + 3, g_pays[m].bonus[k]);
            else snprintf(b, sizeof b, "%d  %5d.%d", k + 3, g_pays[m].pay[s][k] / LINES, g_pays[m].pay[s][k] % LINES);
            scr_put(x, y + 3 - k, b, ATTR(WHITE, BLACK));
        }
    }
    scr_center(18, "Ten lines, from the left. The best win on each line counts, and they add up.", ATTR(GRAY, BLACK));
    scr_center(19, "Wild stands in for anything but the bonus symbol, which pays anywhere.", ATTR(GRAY, BLACK));
    if (strlen(RULE[m]) <= 78) scr_center(20, RULE[m], ATTR(LCYAN, BLACK)); else ui_wrap(3, 20, 76, 2, RULE[m], ATTR(LCYAN, BLACK));
    ui_footer("~More help   ~Q back"); scr_flush();
    if (ui_key(IDLE_MS) == 'M') help_pages();
}
static void lines_page(void)
{
    int l, i, j;
    ui_page(" THE TEN LINES ");
    for (l = 0; l < LINES; l++) {
        int x = 5 + l % 5 * 15, y = 4 + l / 5 * 8;
        scr_printf(x, y, ATTR(YELLOW, BLACK), "Line %d", l + 1);
        for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) scr_put(x + i * 2, y + 1 + j, g_line[l][i] == j ? "\xDB\xDB" : "\xFA\xFA", ATTR(g_line[l][i] == j ? LGREEN : DGRAY, BLACK));
    }
    scr_center(20, "A win starts on the first reel and runs to the right along a line.", ATTR(GRAY, BLACK));
}
void help_pages(void)
{
    int page = 0, k, y;
    char b[400];
    for (;;) {
        if (page == 0) {
            ui_page(" HOW IT WORKS ");
            snprintf(b, sizeof b, "All of it is play money. You start with %s and may spin %d times a day; at midnight UTC you get a fresh set of spins.%s", money(START_CASH), g_cfg.max_spins, g_cfg.monthly_reset ? " On the first of the month everybody starts over with the same amount, and the month's best player goes into the books." : "");
            y = 3 + ui_wrap(4, 3, 73, 5, b, ATTR(GRAY, BLACK)) + 1;
            y += ui_wrap(4, y, 73, 3, "Choose a bet from $10 to $2,000 and pull the lever. Every machine has its own symbols and its own bonus: press P at a machine to see what it pays.", ATTR(GRAY, BLACK)) + 1;
            snprintf(b, sizeof b, "The vault: money in the safe can't be stolen. Putting it in costs %d%%, taking it out is free. Outside the casino there's somebody who would like the rest.", g_cfg.vault_fee);
            y += ui_wrap(4, y, 73, 3, b, ATTR(GRAY, BLACK)) + 1;
            snprintf(b, sizeof b, "Vinnie lends up to %s. You owe him %d%% on top, and he takes %d%% of what you win until it's paid.", money(g_cfg.loan_max), g_cfg.loan_fee, g_cfg.loan_collect);
            y += ui_wrap(4, y, 73, 3, b, ATTR(GRAY, BLACK)) + 1;
            ui_wrap(4, y, 73, 3, "The Daily Challenge: the same ten rounds for everybody on every BBS. Spin, hold what you like, spin the rest again. One try a day, and it costs nothing.", ATTR(LCYAN, BLACK));
        } else if (page == 1) {
            int i;
            ui_page(" THE ODDS ");
            y = 3 + ui_wrap(4, 3, 73, 3, "These machines are honest. Every stop of every reel is equally likely, on every spin, whatever happened before and whatever you bet.", ATTR(GRAY, BLACK)) + 1;
            scr_put(4, y, "Paid back in the long run, for every $100 bet:", ATTR(WHITE, BLACK));
            for (i = 0; i < MACHINES; i++) { scr_printf(8, y + 1 + i, ATTR(YELLOW, BLACK), "%-18s", MACHINE_NAME[i]); scr_printf(28, y + 1 + i, ATTR(LGREEN, BLACK), "$%d", g_return[i]); }
            y += MACHINES + 2;
            y += ui_wrap(4, y, 73, 4, "The A-Net Jackpot comes on top. One percent of every bet goes into it. A $10 bet has one chance in 200,000 of winning it, a $2,000 bet one in 1,000. Its symbols only show up when somebody really wins it.", ATTR(GRAY, BLACK)) + 1;
            ui_wrap(4, y, 73, 4, "A spin and everything its bonus will bring are decided, paid and written down before the reels move. If your line drops, nothing is lost: it's all in your cash when you call back.", ATTR(GRAY, BLACK));
            y += 4;
            ui_wrap(4, y, 73, 2, "Shared scores count every win as if you had bet $100, without jackpots, from each day's first 100 spins. No BBS's settings can change that.", ATTR(LCYAN, BLACK));
        } else lines_page();
        scr_printf(70, 22, ATTR(DGRAY, BLACK), "%d of 3", page + 1);
        ui_footer("~Left/~Right page   ~Q back"); scr_flush();
        k = ui_key(IDLE_MS);
        if (k == KEY_RIGHT || k == ' ' || k == KEY_ENTER) { if (page == 2 && k != KEY_RIGHT) return; page = (page + 1) % 3; }
        else if (k == KEY_LEFT) page = (page + 2) % 3;
        else return;
    }
}

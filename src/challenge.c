/* ANetSlots -- playing the Daily Challenge.  See daily.h. */
#include "daily.h"
#include "hot.h"
#include "play.h"
#include "reels.h"
#include "scorehub.h"
#include "snd.h"
#include "stage.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>
static DailyRow s_r;
static int s_m;
static void say(int row, const char *t, uint8_t attr) { char b[80]; int n; snprintf(b, sizeof b, "%.74s", t); n = (int)strlen(b); scr_fill(4, row, 74, 1, ' ', ATTR(GRAY, BLACK)); scr_put(41 - n / 2, row, b, attr); }
static void panel(long last)
{
    char b[40];
    scr_put(58, 6, "  DAILY CHALLENGE   ", ATTR(LCYAN, BLACK)); snprintf(b, sizeof b, "%04ld-%02ld-%02ld", s_r.day / 10000, s_r.day / 100 % 100, s_r.day % 100); scr_put(63, 7, b, ATTR(GRAY, BLACK));
    snprintf(b, sizeof b, "Round %8d of %d", s_r.round < ROUNDS ? s_r.round + 1 : ROUNDS, ROUNDS); scr_put(58, 10, b, ATTR(WHITE, BLACK));
    snprintf(b, sizeof b, "Score %14ld", s_r.score); scr_put(58, 12, b, ATTR(YELLOW, BLACK));
    snprintf(b, sizeof b, "In a row %11d", s_r.streak); scr_put(58, 14, b, ATTR(DGRAY, BLACK));
    scr_put(58, 16, "     THIS ROUND     ", ATTR(LGREEN, BLACK)); snprintf(b, sizeof b, "%ld", last); scr_fill(58, 17, 20, 1, ' ', ATTR(GRAY, BLACK)); if (last >= 0) scr_put(68 - (int)strlen(b) / 2, 17, b, last ? ATTR(YELLOW, BLACK) : ATTR(DGRAY, BLACK));
}
static void holds(unsigned hold, int asking)
{
    int i;
    scr_fill(4, 19, 74, 1, ' ', ATTR(GRAY, BLACK));
    for (i = 0; i < REELS && asking; i++) { char b[12]; snprintf(b, sizeof b, hold >> i & 1 ? "%d  HELD " : "%d  hold ", i + 1); ui_word(RCOL(i), 19, b, 9, 1, hold >> i & 1); }
}
static void buttons(int asking)
{
    int i;
    hot_clear();
    ui_footer(asking ? "~1-~5 hold or let go, or click a reel   ~Space spins the rest   ~Q leave" : "~Space spin   ~P pay table   ~Q leave");
    for (i = 0; i < REELS; i++) hot_area(RCOL(i), 6, 9, 14, asking ? '1' + i : ' ');
    hot_area(53, 6, 3, 12, ' ');
}
static void draw(const Reels *r, long last)
{
    ui_forget(); st_picture(PIC_SEVENS + s_m); reels_show(s_m, r); reels_knob(); st_show();
    scr_fill(58, 6, 20, 2, ' ', ATTR(GRAY, BLACK)); scr_fill(58, 9, 20, 6, ' ', ATTR(GRAY, BLACK)); scr_fill(58, 16, 20, 2, ' ', ATTR(GRAY, BLACK)); scr_fill(4, 19, 74, 4, ' ', ATTR(GRAY, BLACK));
    panel(last);
}
static int elsewhere(void)
{
    snd_sfx(SFX_BAD); holds(0, 0); say(20, "You came in again and played on there. Nothing is lost:", ATTR(YELLOW, BLACK)); say(21, "come back to the Daily Challenge from the menu.", ATTR(LCYAN, BLACK)); say(22, "", 0);
    ui_footer("~Enter goes on"); scr_flush(); ui_key(500); return ui_key(IDLE_MS) != KEY_NONE;
}
int play_challenge(const char *name)
{
    Reels now;
    long last = -1;
    char b[100];
    int k;
    daily_get(name, today_utc(), &s_r);
    if (s_r.round >= ROUNDS) return play_leaders(name, BOARDS);
    s_m = daily_machine(s_r.day); snd_music(MUS_BONUS);
    daily_reels(s_r.day, s_r.round, 0, 0, &now);
    if (!s_r.spun) reels_stop(s_m, (const unsigned char[REELS]){ 0, 7, 14, 21, 28 }, &now);
    draw(&now, last);
    while (s_r.round < ROUNDS) {
        unsigned hold = 0;
        if (!s_r.spun) {
            buttons(0);
            if (last < 0) { say(20, "Ten rounds. Spin, hold the reels you like, and spin the rest once more.", ATTR(WHITE, BLACK)); say(21, "The same reels for everybody on every BBS. Free, and one try a day!", ATTR(LCYAN, BLACK)); }
            scr_flush();
            do {
                k = ui_key(IDLE_MS);
                if (k == KEY_NONE) return 0;
                if (k == 'Q' || k == KEY_ESC) return 1;
                if (k == 'P') { help_pays(s_m); draw(&now, last); buttons(0); scr_flush(); }
            } while (k != ' ' && k != KEY_ENTER);
            { DailyRow r = s_r; r.spun = 1; if ((k = daily_put(&s_r, &r)) > 0) s_r = r; }
            if (k < 0) return elsewhere();
            if (!k) { snd_sfx(SFX_BAD); say(20, "The house is busy. Try again.", ATTR(LRED, BLACK)); scr_flush(); continue; }
            daily_reels(s_r.day, s_r.round, 0, 0, &now);
            say(20, "", 0); say(21, "", 0); say(22, "", 0); panel(-1); scr_flush();
            reels_lever(); reels_spin(s_m, &now, 31, NULL, 0);
        }
        {                                                   /* what to hold */
            long is = daily_points(&now);
            if (is) { snprintf(b, sizeof b, "Worth %ld as it is. Hold all five to keep it.", is); snd_sfx(SFX_WIN); } else snprintf(b, sizeof b, "Which reels do you hold?");
            say(20, b, ATTR(YELLOW, BLACK)); snprintf(b, sizeof b, "Three or more %s count 1,000, 2,500 or 5,000.", s_m == SEVENS ? "stars" : s_m == PHARAOH ? "pyramids" : s_m == COSMIC ? "comets" : "chests"); say(21, b, ATTR(DGRAY, BLACK));
            for (;;) {
                buttons(1); holds(hold, 1); reels_held(s_m, &now, hold); scr_flush();
                k = ui_key(IDLE_MS);
                if (k == KEY_NONE) return 0;
                if (k == 'Q' || k == KEY_ESC) return 1;
                if (k >= '1' && k <= '5') { hold ^= 1u << (k - '1'); snd_sfx(SFX_TICK); }
                else if (k == ' ' || k == KEY_ENTER) break;
            }
        }
        daily_reels(s_r.day, s_r.round, hold, 1, &now);
        {
            DailyRow r = s_r;
            last = daily_points(&now); r.score += last; r.round++; r.spun = 0; if (r.round == ROUNDS) r.streak++;
            if ((k = daily_put(&s_r, &r)) < 0) return elsewhere();
            if (!k) { daily_reels(s_r.day, s_r.round, 0, 0, &now); snd_sfx(SFX_BAD); say(20, "The house is busy. Try again.", ATTR(LRED, BLACK)); scr_flush(); continue; }
            s_r = r;
            if (r.round == ROUNDS && r.day == today_utc()) { hub_queue(name, r.score, HUB_TODAY); hub_spawn_sync(); }
        }
        holds(0, 0); say(20, "", 0); say(21, "", 0); scr_flush();
        if (hold != 31) { reels_lever(); reels_spin(s_m, &now, ~hold & 31, NULL, 0); } else reels_held(s_m, &now, 0);
        panel(last);
        if (last) { snprintf(b, sizeof b, "%ld points!", last); say(20, b, ATTR(YELLOW, BLACK)); snd_sfx(last >= 1000 ? SFX_BIG : last >= 300 ? SFX_NICE : SFX_WIN); reels_line(s_m, &now, now.wins ? 0 : now.wins, 0); if (last >= 1000) reels_party(s_m, &now, 2500, 14); }
        else say(20, "Nothing this round.", ATTR(GRAY, BLACK));
        if (s_r.round < ROUNDS) { snprintf(b, sizeof b, "%d to go. Space starts the next round.", ROUNDS - s_r.round); say(21, b, ATTR(DGRAY, BLACK)); }
        scr_flush();
    }
    if (!term_online()) return 0;
    snd_sfx(SFX_BONUS); snprintf(b, sizeof b, "Done: %ld points!%s", s_r.score, s_r.streak > 1 ? " And you never miss a day." : ""); say(20, b, ATTR(YELLOW, BLACK)); say(21, "Press a key to see how the others did.", ATTR(GRAY, BLACK));
    ui_footer("~Enter goes on"); scr_flush(); ui_key(500); ui_key(IDLE_MS);
    return play_leaders(name, BOARDS);
}

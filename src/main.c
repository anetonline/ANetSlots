/* ANetSlots -- a casino for BBSes.  All play money.
 * by StingRay - A-Net Online BBS
 *
 * Entry point: OpenDoors set-up, and the casino floor. */
#include "OpenDoor.h"
#include "caps.h"
#include "daily.h"
#include "door.h"
#include "files.h"
#include "hot.h"
#include "names.h"
#include "nodelay.h"
#include "play.h"
#include "prefs.h"
#include "reels.h"
#include "scorehub.h"
#include "snd.h"
#include "stage.h"
#include "ui.h"
#include "version.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char s_name[64];

static void options(void)
{
    static const char HOT[] = "DSMU";
    int sel = 0, k, i;
    for (;;) {
        const char *why = caps_hd_why_not();
        char t[4][70];
        int go = 0;
        snprintf(t[0], sizeof t[0], "Display    %s", caps_color_name(g_prefs.colors));
        snprintf(t[1], sizeof t[1], "Sound      %s", !snd_kind() ? "none on this terminal" : g_prefs.sound ? "on" : "off");
        snprintf(t[2], sizeof t[2], "Music      %s", !snd_music_ok() ? "none on this terminal" : g_prefs.music ? "on" : "off");
        snprintf(t[3], sizeof t[3], "Mouse      %s", !term_mouse_ok() ? "none on this terminal" : g_prefs.mouse ? "on" : "off");
        ui_page(" OPTIONS ");
        for (i = 0; i < 4; i++) {
            char b[80];
            snprintf(b, sizeof b, " %c  %-60.70s", HOT[i], t[i]);
            ui_word(8, 6 + i * 2, b, 64, 2, i == sel); hot_area(8, 6 + i * 2, 64, 1, HOT[i]);
        }
        scr_printf(8, 17, ATTR(DGRAY, BLACK), "Your terminal: %.56s", caps_describe());
        if (why) scr_put(8, 18, why, ATTR(YELLOW, BLACK));
        ui_footer("~Up/~Down   ~Enter changes it   ~Q back"); scr_flush();
        k = ui_key(IDLE_MS);
        if (k == KEY_UP) { sel = (sel + 3) % 4; continue; }
        if (k == KEY_DOWN) { sel = (sel + 1) % 4; continue; }
        if (k == KEY_ENTER || k == ' ' || k == KEY_LEFT || k == KEY_RIGHT) go = 1;
        for (i = 0; i < 4; i++) if (k == HOT[i]) { sel = i; go = 1; }
        if (!go) return;
        if (sel == 0) { g_prefs.colors = caps_next_color(g_prefs.colors); caps_set_color(g_prefs.colors); scr_invalidate(); }
        else if (sel == 1) { g_snd.sound = g_prefs.sound = !g_prefs.sound; snd_apply(); }
        else if (sel == 2) { g_snd.music = g_prefs.music = !g_prefs.music; snd_apply(); snd_music(MUS_MENU); }
        else g_prefs.mouse = !g_prefs.mouse;
        prefs_save(s_name); snd_sfx(SFX_SELECT);
    }
}
/* ------------------------------------------------------------------ */
/*  The casino floor                                                   */
/* ------------------------------------------------------------------ */
enum { VAULT, FIRST, DAILY = FIRST + MACHINES, PLACES };
static int s_at = FIRST;
static int spot(int p) { return p == VAULT ? 55 : p == DAILY ? 584 : 164 + (p - FIRST) * 104; }      /* its middle */
static void people(int x, int step)
{
    st_back(0, 0, 640, 304);
    if (st_hd()) { if (s_at == VAULT) st_put(HD_PICK_VAULT, 0, 90); else if (s_at == DAILY) st_put(HD_PICK_DAILY, 528, 108); else st_put(HD_PICK_MACHINE, spot(s_at) - 56, 60); }
    else if (s_at == VAULT) st_put(HD_PICK_VAULT, 0, 88); else if (s_at == DAILY) st_put(HD_PICK_DAILY, 520, 88); else st_put(HD_PICK_MACHINE, (13 + 13 * (s_at - FIRST)) * 8, 56);
    st_put(HD_GUEST + step, x - 16, 238); st_show();
    if (!st_hd()) {                                         /* half blocks are too small for the names: text, on the signs' own colors */
        static const struct { int x, y; const char *t; Color ink, sign; } N[] = {
            { 4, 8, "VAULT", TC_RGB(255, 218, 84), TC_RGB(0, 0, 0) }, { 18, 6, "LUCKY", TC_RGB(255, 255, 255), TC_RGB(140, 10, 30) }, { 18, 7, "SEVENS", TC_RGB(255, 218, 84), TC_RGB(140, 10, 30) },
            { 29, 6, "PHARAOH'S", TC_RGB(255, 255, 255), TC_RGB(22, 44, 136) }, { 32, 7, "GOLD", TC_RGB(255, 218, 84), TC_RGB(22, 44, 136) }, { 44, 6, "COSMIC", TC_RGB(255, 255, 255), TC_RGB(22, 44, 136) }, { 45, 7, "CASH", TC_RGB(112, 222, 255), TC_RGB(22, 44, 136) },
            { 56, 6, "PIRATE'S", TC_RGB(255, 255, 255), TC_RGB(66, 38, 22) }, { 56, 7, "PLUNDER", TC_RGB(255, 218, 84), TC_RGB(66, 38, 22) }, { 71, 15, "DAILY", TC_RGB(255, 218, 84), TC_RGB(22, 44, 136) }, { 70, 16, "CHALLENGE", TC_RGB(255, 255, 255), TC_RGB(22, 44, 136) } };
        size_t i;
        for (i = 0; i < sizeof N / sizeof N[0]; i++) scr_put2(N[i].x, N[i].y, N[i].t, st_shade(N[i].ink), st_shade(N[i].sign));
    }
}
static void about(const Player *p, const char *news)
{
    static const char *const TITLE[PLACES] = { "The Vault", "Lucky Sevens", "Pharaoh's Gold", "Cosmic Cash", "Pirate's Plunder", "The Daily Challenge" }, *const TEXT[PLACES] = {
        "Keep your money safe, or see Vinnie about a loan.", "The classic. Stars bring free spins that pay double.", "Open the tombs, but don't wake the mummies.", "Free spins, and the wild symbols stay.", "Find the chests and spin the treasure wheel.",
        "Ten rounds, the same for every caller on every BBS. One try a day." };
    char b[160];
    DailyRow d;
    scr_fill(1, 20, 80, 4, ' ', ATTR(GRAY, BLACK));
    scr_center(20, TITLE[s_at], ATTR(YELLOW, BLACK));
    if (s_at == DAILY && (daily_get(s_name, today_utc(), &d), d.round == ROUNDS)) { snprintf(b, sizeof b, "You made %ld points today. A new one starts at midnight UTC.", d.score); scr_center(21, b, ATTR(LCYAN, BLACK)); }
    else scr_center(21, TEXT[s_at], ATTR(LCYAN, BLACK));
    snprintf(b, sizeof b, "Cash %s    Safe %s    Jackpot %s    Spins left %d", money(p->cash), money(p->safe), money(wallet_jackpot()), g_cfg.max_spins > p->spins ? g_cfg.max_spins - p->spins : 0); scr_center(22, b, ATTR(WHITE, BLACK));
    scr_center(23, news, ATTR(LGREEN, BLACK));
}
static void doors(void)
{
    int i;
    hot_clear(); ui_footer("~Left/~Right walk   ~Enter play   ~Leaders   ~Options   ~Help   ~Quit");
    for (i = 0; i < PLACES; i++) hot_area(i == VAULT ? 1 : i == DAILY ? 67 : 15 + (i - FIRST) * 13, 4, i == VAULT ? 14 : i == DAILY ? 14 : 13, 18, 500 + i);
}
static int under(void) { int k = hot_at(g_mouse_x, g_mouse_y); return k >= 500 && k < 500 + PLACES ? k - 500 : -1; }
static int s_x, s_over;                                     /* where the player stands */
static Player s_p;
static char s_news[90];
static int s_next;                                          /* a key pressed on the way */
static void walk(void)                                      /* to s_at */
{
    int to = spot(s_at), step = 1, n = abs(to - s_x) / 8, i, from = s_x;
    if (n > 11) n = 11;
    about(&s_p, s_news); term_pace_reset();
    for (i = 1; i <= n && term_online(); i++) {
        reels_pace(55); if ((s_next = reels_key())) break;
        s_x = from + (to - from) * i / n; if (i % 2) step = 3 - step;
        people(s_x, i == n ? 0 : step); scr_flush(); term_pace_sent();
    }
    s_x = to; people(s_x, 0); scr_flush();
}
static void hover(void) { int p = under(); if (p >= 0 && p != s_at) s_over = p; }
static int over(void) { return s_over >= 0; }
static void casino(void)
{
    int k, news = 0, fresh = 1, alive = 1;
    if (!wallet_open(s_name, &s_p, &news)) { scr_clear(ATTR(GRAY, BLACK)); scr_center(11, "The casino can't open its books. Please tell the sysop.", ATTR(LRED, BLACK)); scr_flush(); term_sleep(4000); return; }
    if (news & NEWS_NEW) snprintf(s_news, sizeof s_news, "Welcome! The house gives you %s to start with. All of it is play money.", money(START_CASH));
    else if (news & NEWS_MONTH) snprintf(s_news, sizeof s_news, "A new month: everybody starts over with %s. Good luck!", money(START_CASH));
    else if (news & NEWS_GIFT) snprintf(s_news, sizeof s_news, "You look broke. The house slips you %s. Don't tell anybody.", money(GIFT_CASH));
    s_x = spot(s_at); s_over = -1;
    while (term_online() && alive) {
        int go = -1;
        if (fresh) { snd_music(MUS_MENU); ui_forget(); st_picture(PIC_FLOOR); people(s_x, 0); doors(); about(&s_p, s_news); fresh = 0; }
        scr_flush(); g_ui_hover = hover; g_ui_tick = over;
        if (s_next) { k = s_next >= 'a' && s_next <= 'z' ? s_next - 32 : s_next; s_next = 0; } else k = ui_key(IDLE_MS);
        if (k == KEY_TICK) { int p = s_over; s_over = -1; if (p >= 0 && p != s_at) { s_at = p; walk(); } continue; }
        if (k == KEY_NONE) return;
        s_over = -1;
        if (k == KEY_LEFT || k == KEY_RIGHT) { s_at = (s_at + (k == KEY_LEFT ? PLACES - 1 : 1)) % PLACES; snd_sfx(SFX_TICK); walk(); continue; }
        if (k == KEY_ENTER || k == ' ' || k == KEY_UP) go = s_at;
        else if (k >= 500 && k < 500 + PLACES) go = k - 500;
        else if (k >= '1' && k <= '4') go = FIRST + k - '1';
        else if (k == 'V') go = VAULT; else if (k == 'D') go = DAILY;
        else if (k == 'Q' || k == KEY_ESC) { snd_sfx(SFX_SELECT); return; }
        else if (k != 'L' && k != 'O' && k != 'H' && k != '?') continue;
        snd_sfx(SFX_SELECT); s_news[0] = 0;
        if (go >= 0) { if (go != s_at) { s_at = go; walk(); s_next = 0; } alive = go == VAULT ? play_vault(s_name) : go == DAILY ? play_challenge(s_name) : play_machine(s_name, go - FIRST); }
        else if (k == 'L') alive = play_leaders(s_name, BOARD_DAY);
        else if (k == 'O') options();
        else help_pages();
        wallet_open(s_name, &s_p, NULL); fresh = 1;
    }
}
/* ------------------------------------------------------------------ */
/*  Boards the BBS can show: bulletins/ANETSLOT.ANS and ANETDAY.ANS     */
/* ------------------------------------------------------------------ */
static void bulletin(const char *path, const char *title, int board)
{
    BoardRow r[10];
    int n = 0, i;
    char tmp[80];
    FILE *f;
    if (board < BOARDS) n = wallet_board(board, r, 10);
    else { DailyRow d[10]; n = daily_board(today_utc(), d, 10); for (i = 0; i < n; i++) { snprintf(r[i].name, sizeof r[i].name, "%.63s", d[i].name); r[i].score = d[i].score; } }
    snprintf(tmp, sizeof tmp, "%s.%ld", path, (long)(rand_secure(NULL, 1000000)));
    if (!(f = fopen(tmp, "wb"))) return;
    fprintf(f, "\x1b[0m\x1b[2J\x1b[H\r\n\x1b[1;33;41m  A-NET SLOTS  \x1b[0m  \x1b[1;37m%s\x1b[0m\x1b[36m  %.30s\x1b[0m\r\n\r\n", title, strcmp(g_cfg.bbs, "this BBS") ? g_cfg.bbs : "");
    for (i = 0; i < n; i++) { if (board < BOARDS) fprintf(f, "  \x1b[1;30m%2d  \x1b[1;37m%-30.30s \x1b[1;32m%18s\x1b[0m\r\n", i + 1, r[i].name, money(r[i].score)); else fprintf(f, "  \x1b[1;30m%2d  \x1b[1;37m%-30.30s \x1b[1;32m%18ld\x1b[0m\r\n", i + 1, r[i].name, (long)r[i].score); }
    if (!n) fprintf(f, "  Nobody yet. The top spot is free.\r\n");
    if (board < BOARDS) fprintf(f, "\r\n  \x1b[1;31mThe A-Net Jackpot stands at %s\x1b[0m\r\n", money(wallet_jackpot()));
    fprintf(f, "\r\n");
    if (fclose(f) || !replace_file(tmp, path)) remove(tmp);
}
static void bulletins(void)
{
    make_dir("bulletins");
    bulletin("bulletins/ANETSLOT.ANS", "Biggest winners this month", BOARD_MONTH);
    bulletin("bulletins/ANETDAY.ANS", "Today's Daily Challenge", BOARDS);
}
/* ------------------------------------------------------------------ */
/*  In and out                                                         */
/* ------------------------------------------------------------------ */
static int name_used(const char *n) { return wallet_has(n); }
static void name_moved(const char *from, const char *to) { wallet_rename(from, to); daily_rename(from, to); }
static void before_exit(void)                               /* a dropped line and an expired time limit come here too */
{
    snd_stop();
    caps_stop();
    term_shutdown();
}
int main(int argc, char *argv[])
{
    int i;
    if (argc == 2 && !strcmp(argv[1], "--version")) { printf("ANetSlots %s\n", SLOTS_VERSION); return 0; }
    go_home(argc, argv);
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);                               /* a hang-up reads as lost carrier, it doesn't kill the door */
#endif
    make_dir("data");
    if ((i = hub_cli(argc, argv)) >= 0) return i;
    fix_drop_file(argc, argv);
    od_parse_cmd_line(argc, argv);
    od_control.od_disable |= DIS_NAME_PROMPT | DIS_BPS_SETTING;
    snprintf(od_control.od_prog_name, sizeof od_control.od_prog_name, "ANetSlots");
    snprintf(od_control.od_prog_version, sizeof od_control.od_prog_version, "%s", SLOTS_VERSION);
    od_init();
    if (od_control.od_use_socket && od_control.baud) socket_nodelay((long)od_control.od_open_handle);
    drop_cleanup();
    { FILE *f = fopen(".anetslots-maintenance", "r"); if (f) { fclose(f); od_printf("ANetSlots is being updated. Please try again shortly.\n\r"); od_exit(0, FALSE); return 0; } }
    od_control.od_page_pausing = FALSE;
    od_control.od_inactivity = 0;                           /* our own idle timers */
    od_set_statusline(STATUS_NONE);
    config_load();
    { NamesHooks h = { "ANetSlots", name_used, name_moved }; names_choose(&h, s_name, sizeof s_name); }
    od_control.od_before_exit = before_exit;
    prefs_load(s_name);
    term_init();
    caps_detect();
    caps_start();
    caps_set_color(g_prefs.colors);
    g_snd.sound = g_prefs.sound; g_snd.music = g_prefs.music;
    snd_start();
    hub_spawn_sync();
    casino();
    if (term_online()) { ui_forget(); snd_music(MUS_NONE); scr_clear(ATTR(GRAY, BLACK)); scr_center(11, "Thanks for playing ANetSlots!", ATTR(YELLOW, BLACK)); scr_flush(); term_sleep(700); scr_clear(ATTR(GRAY, BLACK)); scr_flush(); }
    bulletins();
    hub_spawn_sync();
    od_exit(0, FALSE);
    return 0;
}

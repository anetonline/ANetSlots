/* ANetSlots -- playing a machine.
 *
 * wallet_spin() has already decided, paid and saved everything by the time
 * anything here moves. */
#include "play.h"
#include "hot.h"
#include "reels.h"
#include "snd.h"
#include "stage.h"
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
static int s_bet = 1, s_fast, s_machine;
static Player s_p;                                          /* what the panel shows */
static Reels s_rest;                                        /* what the reels show */

int play_wait(int ms) { int k = ui_key(ms); return k; }
static void line(int row, const char *t, uint8_t attr) { int n = (int)strlen(t); if (n > 74) n = 74; scr_fill(4, row, 74, 1, ' ', ATTR(GRAY, BLACK)); { char b[80]; snprintf(b, sizeof b, "%.74s", t); scr_put(41 - n / 2, row, b, attr); } }
static void say(const char *a, uint8_t attr, const char *b) { line(19, a, attr); line(20, b ? b : "", ATTR(GRAY, BLACK)); }
static void amount(int row, const char *what, Money v, uint8_t attr) { char b[40]; snprintf(b, sizeof b, "%-6s%14.14s", what, money(v)); scr_put(58, row, b, attr); }
static void won(Money v, uint8_t attr) { char b[24]; snprintf(b, sizeof b, "%.20s", money(v)); scr_fill(58, 17, 20, 1, ' ', ATTR(GRAY, BLACK)); scr_put(68 - (int)strlen(b) / 2, 17, b, attr); }
static void panel(void)
{
    char b[40];
    Money pot = wallet_jackpot();
    scr_put(58, 6, "    A-NET JACKPOT   ", ATTR(LRED, BLACK));
    snprintf(b, sizeof b, "%s", money(pot)); scr_fill(58, 7, 20, 1, ' ', ATTR(GRAY, BLACK)); scr_put(68 - (int)strlen(b) / 2, 7, b, ATTR(YELLOW, BLACK));
    amount(9, "Cash", s_p.cash, ATTR(WHITE, BLACK));
    amount(10, "Safe", s_p.safe, ATTR(GRAY, BLACK));
    if (s_p.debt) amount(11, "Owed", s_p.debt, ATTR(LRED, BLACK)); else scr_fill(58, 11, 20, 1, ' ', ATTR(GRAY, BLACK));
    amount(12, "Bet", BET[s_bet], ATTR(LCYAN, BLACK));
    snprintf(b, sizeof b, "Spins left%10d", g_cfg.max_spins > s_p.spins ? g_cfg.max_spins - s_p.spins : 0); scr_put(58, 13, b, ATTR(GRAY, BLACK));
    amount(14, "Today", s_p.best_day, ATTR(DGRAY, BLACK));
    scr_put(58, 16, "        WIN         ", ATTR(LGREEN, BLACK));
}
static void bets(void)
{
    int i, x = 13;
    scr_fill(4, 21, 74, 2, ' ', ATTR(GRAY, BLACK)); scr_put(8, 21, "Bet", ATTR(LCYAN, BLACK));
    for (i = 0; i < BETS; i++) { char b[16]; int n = snprintf(b, sizeof b, " $%d ", BET[i]); ui_word(x, 21, b, n, 0, i == s_bet); hot_area(x, 21, n, 1, 1000 + i); x += n + 1; }
}
static void footer(void) { ui_footer(s_fast ? "~Space spin   ~Left/~Right bet   ~A ten spins   ~F fast (on)   ~Pay table   ~Q floor" : "~Space spin   ~Left/~Right bet   ~A ten spins   ~F fast   ~Pay table   ~Q floor"); }
static void draw(void)
{
    ui_forget(); st_picture(PIC_SEVENS + s_machine);
    reels_show(s_machine, &s_rest); reels_knob(); st_show();
    scr_fill(58, 6, 20, 2, ' ', ATTR(GRAY, BLACK)); scr_fill(58, 9, 20, 6, ' ', ATTR(GRAY, BLACK)); scr_fill(58, 16, 20, 2, ' ', ATTR(GRAY, BLACK)); scr_fill(4, 19, 74, 4, ' ', ATTR(GRAY, BLACK));
    panel(); bets(); footer();
    hot_area(53, 6, 3, 12, ' '); hot_area(4, 6, 49, 12, ' ');
}
/* the win runs up; a key, and it's there */
static void count_up(Money from, Money to)
{
    int i, steps = to - from > BET[s_bet] * 10 ? 22 : 9;
    for (i = 1; i <= steps && term_online(); i++) {
        won(from + (to - from) * i / steps, ATTR(YELLOW, BLACK)); scr_flush();
        if (i % 3 == 1) snd_at(SFX_COIN, 70);
        if (ui_poll() != KEY_NONE) break;
        term_sleep(45);
    }
    won(to, ATTR(YELLOW, BLACK)); scr_flush();
}
static void tell_line(const Reels *r, int i, int twice)
{
    char b[90];
    if (i < r->wins) { const LineWin *w = &r->win[i]; snprintf(b, sizeof b, "Line %d: %d x %s pays %s", w->line + 1, w->count, SYMBOL_NAME[s_machine][w->symbol], money(w->pay * twice)); }
    else snprintf(b, sizeof b, "%d x %s pays %s", r->bonus, SYMBOL_NAME[s_machine][SYM_BONUS], money(r->bonus_pay * twice));
    line(20, b, ATTR(LGREEN, BLACK));
}
static int shown(const Reels *r) { return r->wins + (r->bonus_pay > 0); }
/* each of the lines in turn; all of them once, not longer than ms */
static void parade(const Reels *r, int twice, int ms)
{
    int n = shown(r), i;
    for (i = 0; i < n && term_online(); i++) { reels_line(s_machine, r, i < r->wins ? i : r->wins, 0); tell_line(r, i, twice); scr_flush(); if (play_wait(ms / n > 700 ? 700 : ms / n) != KEY_NONE) break; }
}
static void cheer(long win)
{
    long times = win / BET[s_bet];
    snd_sfx(times >= 25 ? SFX_BIG : times >= 5 ? SFX_NICE : SFX_WIN);
}
/* ------------------------------------------------------------------ */
/*  The bonuses                                                        */
/* ------------------------------------------------------------------ */
static void announce(const char *big, const char *a, const char *b)
{
    int i;
    snd_music(MUS_BONUS); snd_sfx(SFX_BONUS); scr_fill(4, 21, 74, 2, ' ', ATTR(GRAY, BLACK));
    reels_party(s_machine, &s_rest, 1500, 0);
    reels_banner(big, a, b);
    say("Press a key to start", ATTR(YELLOW, BLACK), NULL); hot_clear(); hot_area(1, 1, 80, 24, ' '); scr_flush();
    for (i = 0; i < 20 && term_online(); i++) if (play_wait(1000) != KEY_NONE) break;
}
static Money free_spins(const Spin *s, Money sum)
{
    static unsigned char stuck[REELS][ROWS];
    char b[90];
    int k, i, j;
    snprintf(b, sizeof b, "%d FREE SPINS", s->frees);
    announce(b, s->twice ? "Every win pays double." : "Wild symbols stay to the end.", NULL);
    memset(stuck, 0, sizeof stuck);
    for (k = 0; k < s->frees && term_online(); k++) {
        const Reels *r = &s->free[k];
        long pay = r->pay * (s->twice ? 2 : 1);
        snprintf(b, sizeof b, "Free spin %d of %d%s", k + 1, s->frees, s->twice ? ": wins pay double" : ""); say(b, ATTR(YELLOW, BLACK), NULL);
        reels_spin(s_machine, r, 31, s->twice ? NULL : stuck, s_fast);
        s_rest = *r;
        if (!s->twice) for (i = 0; i < REELS; i++) for (j = 0; j < ROWS; j++) stuck[i][j] |= r->grid[i][j] == SYM_WILD;
        if (pay) { cheer(pay); reels_line(s_machine, r, 0, 0); tell_line(r, 0, s->twice ? 2 : 1); count_up(sum, sum + pay); sum += pay; parade(r, s->twice ? 2 : 1, s_fast ? 500 : 1100); }
        else play_wait(reels_ms(s_fast ? 100 : 350));
    }
    return sum;
}
#define TX(c) (28 + (c) * 96)
#define TY(r) (RY + 2 + (r) * 64)
static void door(int i, int kind, int lit) { int c = i % 4, r = i / 4; st_clear(TX(c) - 4, RY + r * 64, 96, 64); st_put(HD_DOOR + kind, TX(c) - 4, TY(r)); if (lit) st_put(HD_FRAME, TX(c) + 8, RY + r * 64); }
static void price(int i, const char *t, uint8_t attr) { int n = (int)strlen(t); st_text(4 + i % 4 * 12 + (12 - n) / 2, 6 + i / 4 * 4 + 3, t, attr); }
static Money tombs(const Spin *s, Money sum)
{
    int opened = 0, shut[TOMBS], at = 5, was = -1, i, k, seen = 0;
    char b[90];
    snprintf(b, sizeof b, "Every prize counts %s!", s->times == 2 ? "twice" : "three times");
    announce("THE TOMBS OF THE PHARAOHS", "Open them until you wake a mummy.", s->times > 1 ? b : NULL);
    ui_forget(); st_clear(RX(0), RY, 392, 192); ui_footer("Arrows and ~Enter, or a click"); 
    for (i = 0; i < TOMBS; i++) { shut[i] = 1; door(i, 0, 0); hot_area(4 + i % 4 * 12, 6 + i / 4 * 4, 12, 4, 2000 + i); }
    st_show();
    while (opened < s->tombs && term_online()) {
        if (was != at) { if (was >= 0 && shut[was]) door(was, 0, 0); if (shut[at]) door(at, 0, 1); st_show(); was = at; }
        say("Which one?", ATTR(YELLOW, BLACK), opened ? "The next one could be a mummy..." : "Three of the twelve hold a mummy."); scr_flush();
        k = play_wait(30000);
        if (k == KEY_NONE) { if (!term_online()) break; while (!shut[at]) at = (at + 1) % TOMBS; k = KEY_ENTER; }       /* nobody there: it goes on by itself */
        if (k == KEY_LEFT) at = at % 4 ? at - 1 : at + 3;
        else if (k == KEY_RIGHT) at = at % 4 < 3 ? at + 1 : at - 3;
        else if (k == KEY_UP) at = (at + 8) % TOMBS;
        else if (k == KEY_DOWN) at = (at + 4) % TOMBS;
        else if (k >= 2000 && k < 2000 + TOMBS) { at = k - 2000; k = KEY_ENTER; }
        if ((k == KEY_ENTER || k == ' ') && shut[at]) {
            int v = s->tomb[opened++];
            shut[at] = 0; snd_sfx(SFX_DOOR); term_sleep(250); door(at, v ? 1 : 2, 0); st_show(); was = -1;
            if (v) { Money pay = (Money)v * s->bet * s->times; snprintf(b, sizeof b, " %s ", money(pay)); price(at, b, ATTR(YELLOW, BLACK)); snd_sfx(SFX_GOLD); count_up(sum, sum + pay); sum += pay; }
            else { price(at, " A mummy! ", ATTR(LRED, BLACK)); snd_sfx(SFX_MUMMY); scr_flush(); play_wait(900); }
        } else if (k != KEY_ENTER) snd_sfx(SFX_TICK);
    }
    for (i = 0; i < TOMBS; i++) if (shut[i]) {              /* what else there was */
        int v = s->tomb_rest[seen++];
        door(i, v ? 1 : 2, 0); snprintf(b, sizeof b, v ? "(%s)" : "(mummy)", money((Money)v * s->bet * s->times)); st_show(); price(i, b, ATTR(DGRAY, BLACK));
    }
    snprintf(b, sizeof b, "The tombs gave you %s.", money(s->extra)); say(b, ATTR(YELLOW, BLACK), "Press a key"); scr_flush();
    play_wait(8000);
    return sum;
}
static Money wheel(const Spin *s, Money sum)
{
    char b[90];
    double a, turns;
    uint64_t start;
    int bx, by, last = -1, i, ms = reels_ms(s_fast ? 2600 : 5200);
    snprintf(b, sizeof b, "The prize counts %s!", s->times == 2 ? "twice" : "three times");
    announce("THE TREASURE WHEEL", "Where will the ball stop?", s->times > 1 ? b : NULL);
    ui_forget(); st_clear(RX(0), RY, 392, 192); st_put(HD_WHEEL, RX(0), RY); st_show();
    if (!st_hd()) for (i = 0; i < WHEEL_PARTS; i++) { double t = (i * 30 - 90) * 3.14159265 / 180; int n = snprintf(b, sizeof b, "%d", g_wheel[i]); scr_put(4 + (int)((96 + 58 * cos(t)) / 8) - (n > 2), 6 + (int)((96 + 62 * sin(t)) / 16), b, ATTR(WHITE, BLACK)); }
    st_text(30, 8, "Your bet, times", ATTR(LCYAN, BLACK)); st_text(30, 9, "where it stops:", ATTR(LCYAN, BLACK));
    say("Round it goes...", ATTR(YELLOW, BLACK), NULL); scr_flush();
    turns = 4 + s->wheel / 12.0; start = term_now(); term_pace_reset();
    for (;;) {
        int t = (int)(term_now() - start), part;
        double u = t >= ms ? 1 : (double)t / ms, v = 1 - (1 - u) * (1 - u) * (1 - u);
        a = (v * turns * 360 - 90) * 3.14159265 / 180;
        if (!st_hd()) st_back(RX(0), RY, 192, 192);          /* the ball is a little wider than the rim there */
        st_put(HD_WHEEL, RX(0), RY);
        bx = RX(0) + 88 + (int)(86 * cos(a)); by = RY + 88 + (int)(86 * sin(a)); st_put(HD_BALL, bx, by); st_show();
        if (!st_hd()) for (i = 0; i < WHEEL_PARTS; i++) { double q = (i * 30 - 90) * 3.14159265 / 180; int n = snprintf(b, sizeof b, "%d", g_wheel[i]); scr_put(4 + (int)((96 + 58 * cos(q)) / 8) - (n > 2), 6 + (int)((96 + 62 * sin(q)) / 16), b, ATTR(WHITE, BLACK)); }
        part = (int)(v * turns * 12 + .5) % 12;
        if (part != last) { snprintf(b, sizeof b, "  x %d  ", g_wheel[part]); st_text(33, 11, "           ", ATTR(GRAY, BLACK)); st_text(34, 11, b, g_wheel[part] >= 30 ? ATTR(YELLOW, RED) : ATTR(WHITE, BLUE)); snd_sfx(SFX_TICK); last = part; }
        scr_flush(); term_pace_sent();
        if (u >= 1 || !term_online()) break;
        reels_pace(60);
        if (reels_key() && t > 400 && t < ms * 4 / 5) start = term_now() - (uint64_t)(ms * 4 / 5);
    }
    snd_sfx(s->extra >= s->bet * 30 ? SFX_BIG : SFX_GOLD);
    snprintf(b, sizeof b, "%d x %s%s = %s", g_wheel[s->wheel], money(s->bet), s->times == 3 ? ", three times" : s->times == 2 ? ", twice" : "", money(s->extra));
    say(b, ATTR(YELLOW, BLACK), "Press a key"); count_up(sum, sum + s->extra);
    play_wait(8000);
    return sum + s->extra;
}
static void jackpot(const Spin *s, Money sum)
{
    char b[90];
    Reels r = s_rest;
    int i;
    snd_music(MUS_NONE); snd_sfx(SFX_JACKPOT); scr_fill(4, 21, 74, 2, ' ', ATTR(GRAY, BLACK)); reels_show(-1, &r);
    snprintf(b, sizeof b, "You won the A-NET JACKPOT: %s!", money(s->jackpot)); say(b, ATTR(YELLOW, RED), "Every caller will see your name on the winners' board."); scr_flush();
    for (i = 0; i < 3 && term_online(); i++) { reels_party(-1, &r, 3000, 24); if (!i) count_up(sum, sum + s->jackpot); }
    play_wait(15000); snd_music(MUS_SEVENS + s_machine);
}
/* ------------------------------------------------------------------ */
/*  One spin                                                           */
/* ------------------------------------------------------------------ */
static int spin(const char *name)
{
    static Spin s;
    SpinNews n;
    Player after;
    Money sum = 0;
    char b[100];
    int bonus, why = wallet_spin(name, s_machine, BET[s_bet], &s, &n, &after);
    if (why != DEAL_OK) {
        snd_sfx(SFX_BAD);
        if (why == DEAL_SPINS) say("That was your last spin today. More at midnight UTC.", ATTR(YELLOW, BLACK), "The Daily Challenge on the casino floor doesn't use any.");
        else if (why == DEAL_CASH) say("You can't cover that bet.", ATTR(LRED, BLACK), s_p.safe ? "There's money in your safe: the vault is on the casino floor." : s_p.cash >= BET[0] ? "Choose a smaller one with the arrow keys." : "Vinnie lends money. He's in the vault, on the casino floor.");
        else say(why == DEAL_BUSY ? "The house is busy. Nothing was bet; try again." : "This machine is out of order. Please tell the sysop.", ATTR(LRED, BLACK), NULL);
        return 0;
    }
    { Money best = s_p.best_day; s_p = after; s_p.best_day = best; } s_p.cash = after.cash - s.total - s.jackpot + n.collected + n.stolen; s_p.debt = after.debt + n.collected;      /* before anything is won */
    say("Good luck!", ATTR(WHITE, BLACK), NULL); panel(); won(0, ATTR(DGRAY, BLACK)); scr_flush();
    reels_lever(); reels_spin(s_machine, &s.reels, 31, NULL, s_fast);
    s_rest = s.reels; bonus = s.reels.bonus >= 3;
    if (s.reels.pay) {
        cheer(s.reels.pay); snprintf(b, sizeof b, "You won %s!", money(s.reels.pay)); say(b, ATTR(YELLOW, BLACK), NULL);
        reels_line(s_machine, &s.reels, 0, 0); tell_line(&s.reels, 0, 1); count_up(0, s.reels.pay); sum = s.reels.pay;
        if (s.reels.pay >= 10 * s.bet) reels_party(s_machine, &s.reels, s.reels.pay >= 25 * s.bet ? 4500 : 2500, s.reels.pay >= 25 * s.bet ? 24 : 10);
        if (bonus) parade(&s.reels, 1, 1500);
    }
    if (bonus) {
        sum = s.frees ? free_spins(&s, sum) : s.tombs ? tombs(&s, sum) : wheel(&s, sum);
        if (!term_online()) return 0;
        draw(); won(sum, ATTR(YELLOW, BLACK)); scr_flush();
        if (s.extra >= 20 * s.bet) { snd_sfx(SFX_BIG); reels_party(s_machine, &s_rest, 3000, 20); }
        snd_music(MUS_SEVENS + s_machine);
    }
    if (s.jackpot) { jackpot(&s, sum); sum += s.jackpot; draw(); }
    s_p = after; s_p.cash += n.stolen; panel(); won(sum, ATTR(sum ? YELLOW : DGRAY, BLACK));
    if (sum) snprintf(b, sizeof b, "You won %s%s!", money(sum), bonus ? " in all" : ""); else snprintf(b, sizeof b, "Nothing this time.");
    say(b, sum ? ATTR(YELLOW, BLACK) : ATTR(GRAY, BLACK), NULL);
    if (n.collected) { snprintf(b, sizeof b, "Vinnie takes %s of it. %s", money(n.collected), s_p.debt ? "Business is business." : "You're even now."); line(20, b, ATTR(LRED, BLACK)); }
    scr_flush();
    if (n.stolen) { play_wait(1200); s_p = after; play_mugged(&after, n.stolen); draw(); say("Back inside, where it's warm.", ATTR(GRAY, BLACK), NULL); scr_flush(); return 0; }
    return bonus || s.jackpot || (sum >= 25 * s.bet) ? 2 : 1;
}
int play_machine(const char *name, int machine)
{
    static const char *const HELLO[] = { "Three or more stars: free spins, and every win pays double.", "Three or more pyramids open the tombs of the pharaohs.", "Three or more comets: free spins, and wild symbols stay.", "Three or more chests spin the treasure wheel." };
    int k, turn = 0, blink = 0, news, autos = 0, i;
    s_machine = machine;
    if (!wallet_open(name, &s_p, &news)) memset(&s_p, 0, sizeof s_p);
    { unsigned char stop[REELS]; for (i = 0; i < REELS; i++) stop[i] = (unsigned char)rand_secure(NULL, STOPS); reels_stop(machine, stop, &s_rest); }      /* wherever the last player left it */
    snd_music(MUS_SEVENS + machine);
    draw(); say("Pull the lever: press Space, or click it.", ATTR(WHITE, BLACK), HELLO[machine]); scr_flush();
    for (;;) {
        int n = shown(&s_rest);
        if (autos) k = play_wait(reels_ms(s_fast ? 350 : 900)) == KEY_NONE ? ' ' : KEY_NONE;
        else {
            uint64_t idle = term_now() + IDLE_MS;
            do {                                            /* the wins take turns until something is pressed */
                k = play_wait(n ? 1100 : 60000);
                if (k == KEY_NONE && n && term_online()) { turn = (turn + 1) % n; blink = n == 1 ? !blink : 0; reels_line(machine, &s_rest, turn < s_rest.wins ? turn : s_rest.wins, blink); scr_flush(); }
            } while (k == KEY_NONE && term_online() && term_now() < idle);
            if (k == KEY_NONE) return 0;
        }
        if (!term_online()) return 0;
        if (k == KEY_NONE) { autos = 0; say("Stopped.", ATTR(GRAY, BLACK), NULL); scr_flush(); continue; }
        if (k == ' ' || k == KEY_ENTER || k == KEY_DOWN) {
            int was = autos;
            reels_line(machine, &s_rest, -1, 0);
            k = spin(name); turn = 0; if (autos) autos--;
            if (!term_online()) return 0;
            if (k != 1 && was) autos = 0;
            if (autos) { char b[60]; snprintf(b, sizeof b, "%d more. A key stops it.", autos); scr_fill(4, 22, 74, 1, ' ', ATTR(GRAY, BLACK)); scr_put(29, 22, b, ATTR(DGRAY, BLACK)); } else scr_fill(4, 22, 74, 1, ' ', ATTR(GRAY, BLACK));
            scr_flush(); continue;
        }
        if (k == KEY_LEFT || k == KEY_RIGHT || (k >= 1000 && k < 1000 + BETS) || k == '+' || k == '-') {
            s_bet = k >= 1000 ? k - 1000 : k == KEY_LEFT || k == '-' ? (s_bet ? s_bet - 1 : 0) : s_bet < BETS - 1 ? s_bet + 1 : s_bet;
            snd_sfx(SFX_TICK); hot_clear(); bets(); footer(); hot_area(4, 6, 52, 12, ' '); panel(); scr_flush();
        } else if (k == 'F') { s_fast = !s_fast; hot_clear(); bets(); footer(); hot_area(4, 6, 52, 12, ' '); scr_flush(); }
        else if (k == 'A') autos = 10, ui_poll();
        else if (k == 'P' || k == '?' || k == 'H') { snd_sfx(SFX_SELECT); help_pays(machine); draw(); reels_line(machine, &s_rest, n ? 0 : -1, 0); say("Pull the lever: press Space, or click it.", ATTR(WHITE, BLACK), HELLO[machine]); scr_flush(); }
        else if (k == 'Q' || k == KEY_ESC) { snd_sfx(SFX_SELECT); return 1; }
    }
}
void play_mugged(const Player *p, Money taken)
{
    char b[120];
    ui_forget(); snd_music(MUS_NONE); st_picture(PIC_STREET); snd_sfx(SFX_MUG);
    scr_center(15, "You step outside for some air...", ATTR(GRAY, BLACK));
    snprintf(b, sizeof b, "\"Lucky night, friend? Hand it over!\" There goes %s.", money(taken)); scr_center(17, b, ATTR(LRED, BLACK));
    snprintf(b, sizeof b, p->safe ? "He never found out about the %s in your safe." : "Money in the casino's safe can't be stolen. The vault is on the floor.", money(p->safe)); scr_center(19, b, ATTR(YELLOW, BLACK));
    snprintf(b, sizeof b, "You have %s left on you.", money(p->cash)); scr_center(20, b, ATTR(GRAY, BLACK));
    ui_footer("~Enter back inside"); scr_flush(); play_wait(500); play_wait(60000);
    snd_music(MUS_SEVENS + s_machine);
}

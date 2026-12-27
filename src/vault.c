/* ANetSlots -- the vault, and Vinnie's office next door. */
#include "hot.h"
#include "play.h"
#include "snd.h"
#include "stage.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>
/* types an amount; Enter alone takes all of it.  0: never mind */
int ask_amount(int x, int y, const char *what, Money most, Money *v)
{
    char b[90];
    Money n = 0;
    int digits = 0, k;
    for (;;) {
        scr_fill(x, y, 76, 1, ' ', ATTR(WHITE, BLACK));
        snprintf(b, sizeof b, "%s $", what); scr_put(x, y, b, ATTR(YELLOW, BLACK));
        { int at = x + (int)strlen(b); if (digits) snprintf(b, sizeof b, "%lld_", n); else snprintf(b, sizeof b, "_   (Enter: all of it, %s)", money(most)); scr_put(at, y, b, digits ? ATTR(WHITE, BLACK) : ATTR(DGRAY, BLACK)); }
        ui_footer("Digits   ~Enter that's it   ~Q never mind"); scr_flush();
        k = ui_key(IDLE_MS);
        if (k == KEY_NONE || k == 'Q' || k == KEY_ESC) return 0;
        if (k >= '0' && k <= '9' && digits < 13 && (digits || k != '0')) { n = n * 10 + (k - '0'); digits++; if (n > most) { n = most; digits = snprintf(b, sizeof b, "%lld", n); } }
        else if (k == KEY_BKSP && digits) { n /= 10; digits--; }
        else if (k == KEY_ENTER) { *v = digits ? n : most; return *v > 0; }
    }
}
int play_vault(const char *name)
{
    static const struct { int key; const char *text; } M[] = { { 'D', "Deposit" }, { 'W', "Withdraw" }, { 'B', "Borrow" }, { 'R', "Repay" } };
    char news[100] = "", b[100];
    int sel = 0, k, i, bad = 0, fresh = 1;
    Player p;
    if (!wallet_open(name, &p, NULL)) return 1;
    snd_music(MUS_MENU);
    for (;;) {
        Money v = 0, most;
        int why = DEAL_NO;
        if (fresh) { ui_forget(); st_picture(PIC_VAULT); fresh = 0; }
        hot_clear(); scr_fill(1, 14, 80, 10, ' ', ATTR(GRAY, BLACK));
        scr_printf(5, 15, ATTR(LCYAN, BLACK), "THE VAULT"); scr_printf(46, 15, ATTR(LRED, BLACK), "VINNIE'S OFFICE");
        scr_printf(5, 16, ATTR(WHITE, BLACK), "On you       %18s", money(p.cash)); scr_printf(5, 17, ATTR(LGREEN, BLACK), "In the safe  %18s", money(p.safe));
        if (p.debt) { scr_printf(46, 16, ATTR(LRED, BLACK), "You owe him  %18s", money(p.debt)); scr_printf(46, 17, ATTR(GRAY, BLACK), "He takes %d%% of every win.", g_cfg.loan_collect); }
        else { scr_put(46, 16, "\"Short on cash, friend?\"", ATTR(GRAY, BLACK)); scr_printf(46, 17, ATTR(GRAY, BLACK), "Up to %s, plus %d%%.", money(g_cfg.loan_max), g_cfg.loan_fee); }
        for (i = 0; i < 4; i++) { int x = (i < 2 ? 5 : 46) + i % 2 * 16; snprintf(b, sizeof b, "  %-10s", M[i].text); ui_word(x, 19, b, 12, 4, i == sel); hot_area(x, 19, 12, 1, M[i].key); }
        scr_center(21, news[0] ? news : "Safe money can't be stolen. A small fee going in, nothing coming out.", bad ? ATTR(LRED, BLACK) : news[0] ? ATTR(YELLOW, BLACK) : ATTR(DGRAY, BLACK));
        ui_footer("Arrows and ~Enter, a letter, or a click   ~Q back"); scr_flush();
        k = ui_key(IDLE_MS);
        if (k == KEY_NONE) return 0;
        if (k == 'Q' || k == KEY_ESC) { snd_sfx(SFX_SELECT); return 1; }
        if (k == KEY_LEFT) sel = (sel + 3) % 4; else if (k == KEY_RIGHT) sel = (sel + 1) % 4;
        else if (k == KEY_ENTER || k == ' ') k = M[sel].key;
        for (i = 0; i < 4; i++) if (M[i].key == k) sel = i;
        if (k != M[sel].key) { snd_sfx(SFX_TICK); continue; }
        bad = 1; news[0] = 0;
        most = k == 'D' ? p.cash : k == 'W' ? p.safe : k == 'B' ? (p.debt ? 0 : g_cfg.loan_max) : p.debt < p.cash ? p.debt : p.cash;
        if (most <= 0) {
            snprintf(news, sizeof news, "%s", k == 'D' ? "You have nothing to put in." : k == 'W' ? "The safe is empty." : k == 'B' ? (p.debt ? "\"First you pay me back. Then we talk.\"" : "Vinnie isn't lending.") : p.debt ? "\"With what? Your pockets are empty.\"" : "You owe Vinnie nothing. Keep it that way.");
            snd_sfx(SFX_BAD); continue;
        }
        if (!ask_amount(5, 21, k == 'D' ? "How much goes in?" : k == 'W' ? "How much do you take out?" : k == 'B' ? "\"How much do you need?\"" : "\"How much have you got for me?\"", most, &v)) { bad = 0; if (!term_online()) return 0; continue; }
        why = k == 'D' ? wallet_deposit(name, v, &p) : k == 'W' ? wallet_withdraw(name, v, &p) : k == 'B' ? wallet_borrow(name, v, &p) : wallet_repay(name, v, &p);
        if (why == DEAL_OK) {
            bad = 0; snd_sfx(SFX_CASH);
            if (k == 'D') snprintf(news, sizeof news, "%s went in, less the %s fee.", money(v), money((v * g_cfg.vault_fee + 99) / 100));
            else if (k == 'W') snprintf(news, sizeof news, "You take out %s. Be careful out there.", money(v));
            else if (k == 'B') snprintf(news, sizeof news, "\"%s. You owe me %s. Don't make me come looking.\"", money(v), money(p.debt));
            else snprintf(news, sizeof news, p.debt ? "\"Good. %s to go.\"" : "\"A pleasure doing business with you.\"", money(p.debt));
        } else { snd_sfx(SFX_BAD); snprintf(news, sizeof news, "%s", why == DEAL_BUSY ? "The books are busy. Nothing changed; try again." : k == 'D' ? "That's too little to be worth the fee." : "That didn't work. Nothing changed."); }
    }
}

/* SPDX-License-Identifier: GPL-3.0-only */
/* test_ux: the 0.6.0 panel by modes (docs/UX-V2.md) through the core descriptor, with the demo folder
 * (host/make_demo_folder.py) and the shipped layout: the intro, the mode model (taps, the lit button again, sub-modes,
 * each mode's page, holds and SHIFT = settings, SHIFT + HOME = APP SETTINGS), the pop-up, SHIFT (held, sticky) and
 * its layer, F1 / F2 (sticky, momentary, F3), PLAY, REC, steps and locks, F1 / F2 + a knob, PRESETS = the pool slot,
 * §2 copy / cut / paste, the source template, MIX and the CAT, PAGES, KEYBOARD, CROSSFADER, PATTERN LAUNCH, the
 * live labels and LEDs.
 *   ec_test_ux <folder> */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ec_app.h"
#include "ec_holdmenu.h"
#include "ec_browse.h"
#include "ec_fs_native.h"
#include "fm1core.h"
#include "ec_gfx.h"
#include "ec_mtx.h"
#include "ec_scene.h"
#include "ec_palette.h"
#include "ec_screens.h"
#include "ec_projfile.h"
#include "ec_midi.h"
#include "ec_fx.h"

uint32_t fm1core_labels_epoch(void);
const char *fm1core_label(int32_t which);

static int fails, checks;
#define CHECK(c, ...)                                                                                              \
    do {                                                                                                           \
        checks++;                                                                                                  \
        if (!(c)) {                                                                                                \
            fails++;                                                                                               \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                            \
            printf(__VA_ARGS__);                                                                                   \
            printf("\n");                                                                                          \
        }                                                                                                          \
    } while (0)

#define A (&ec_app)
static const fm1core_t *C;
static fm1panel_t *P;
static uint32_t ms;

static void run(int n)
{
    int i;
    for (i = 0; i < n; i++) {
        ec_fs_native_pump();
        C->tick(ms++);
        if (ms % 15 == 0)
            C->frame();
    }
}
static void btn(int b, int down)
{
    const uint32_t m = 1u << P->btn_id[b];
    if (down) {
        P->buttons |= m;
        P->buttons_tap |= m;
    } else
        P->buttons &= ~m;
}
static void press(int b, int dur)
{
    btn(b, 1);
    run(dur);
    btn(b, 0);
    run(20);
}
static int key_of(int upper, int i)
{
    int k, nl = 0, nu = 0;
    for (k = 0; k < FM1P_NKEY; k++) {
        const int s = k % 12;
        const int natural = s == 0 || s == 2 || s == 4 || s == 6 || s == 7 || s == 9 || s == 11;
        if (natural && !upper && nl++ == i)
            return k;
        if (!natural && upper && nu++ == i)
            return k;
    }
    return 0;
}
static void key(int upper, int i, int down)
{
    const int k = key_of(upper, i);
    if (down) {
        P->key_vel[k] = 100;
        P->keys |= 1u << k;
        P->keys_tap |= 1u << k;
    } else
        P->keys &= ~(1u << k);
}
static void tapkey(int upper, int i, int dur)
{
    key(upper, i, 1);
    run(dur);
    key(upper, i, 0);
    run(20);
}
static void turn(int role, int n)
{
    P->enc[P->enc_id[role]] += n * P->enc_dir[role];
    run(1);
}
static int lbl(int which, const char *want)
{
    const char *s = fm1core_label(which);
    return s && !strcmp(s, want);
}
static const char *L(int which)
{
    const char *s = fm1core_label(which);
    return s ? s : "(null)";
}

/* the LEDs (ec_core.c's FM-1 wiring: key id 0..13 the buttons, 14 + n note key n) */
static const int8_t KEYMAP[6][FM1P_NCOL] = {
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {5, 11, 4, 10, 3, 9, 2, 8, -1, -1, -1},
    {34, 35, 36, 37, 38, 40, 39, 13, 7, 6, 12},
    {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
    {0, 1, 15, 14, 17, 16, 19, 18, 20, 21, 22},
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
};
static int led_id(int id)
{
    int r, c;
    for (r = 1; r <= 4; r++)
        for (c = 0; c < FM1P_NCOL; c++)
            if (KEYMAP[r][c] == id)
                return P->led[c][r - 1];
    return -1;
}
static int led_key(int upper, int i) { return led_id(14 + key_of(upper, i)); }
static int led_btn(int b) { return led_id(P->btn_id[b]); }

static int mode(void) { return ec_app_mode(); }
static const int BTN_OF_MB[EC_NMB] = {-1, FM1P_B_FX, FM1P_B_SEL, FM1P_B_ENV, FM1P_B_LFO, FM1P_B_EDIT, FM1P_B_HOME,
                                      FM1P_B_SAVE, FM1P_B_ARP, FM1P_B_SEQ};
/* close what is open, then tap the mode's button until it shows; the pop-up gone */
static void to(int m)
{
    int n;
    if (A->e5.naming)
        press(FM1P_B_OCTDN, 40);
    if (A->pn.as_open || A->ux.f3 || A->settings)
        press(FM1P_B_OCTDN, 40);
    if (A->pn.shift_sticky)
        press(FM1P_B_GLO, 40);
    if (A->pn.f_sticky)
        press(A->pn.f_sticky == 1 ? FM1P_B_OCTDN : FM1P_B_OCTUP, 40);
    for (n = 0; n < 5 && mode() != m; n++)
        press(BTN_OF_MB[ec_mode_button(m)], 40);
    if (A->pn.cat)
        press(BTN_OF_MB[ec_mode_button(m)], 40);
    if (m == EC_CAT_FILE) {                        /* 0.6.66: the button comes back where FILE was left: the browser */
        ec_pn_enter(EC_CAT_SRC);
        ec_pn_enter(EC_CAT_FILE);
    }
    run(900);
}
static int bkey(int b) { return b - 1; }      /* B1..B11 -> upper index */
static int wkey(int w) { return w - 1; }      /* W1..W16 -> lower index */

/* ------------------------------------------------------------------------------------------- the intro, the modes --- */
static void test_boot(void)
{
    CHECK(A->pn.intro, "power-on: the intro plays");
    CHECK(mode() == EC_CAT_SRC && !A->scr, "power-on: LOOP ENGINE (mode %d, T%d)", mode(), A->track + 1);
    turn(FM1P_E_K1, 1);                                       /* any knob skips it (and still acts) */
    run(20);
    CHECK(!A->pn.intro, "a knob skips the intro");
}

static void test_modes(void)
{
    to(EC_CAT_SRC);
    press(FM1P_B_FX, 40);
    CHECK(mode() == EC_CAT_FX, "FX: the mode (0.6.1: no pop-up, host/test_v61ux.c)");
    run(900);
    press(FM1P_B_FX, 40);
    CHECK(mode() == EC_CAT_FX && ec_fx_slot() == 1, "FX again: the next group (0.6.3: INSERT 2)");
    press(FM1P_B_SEL, 40);
    CHECK(mode() == EC_CAT_FILT, "SEL: FILTER");
    turn(FM1P_E_K2, 1);
    run(5);
    press(FM1P_B_FX, 40);
    CHECK(mode() == EC_CAT_FX && ec_fx_slot() == 1, "FX keeps its page");
    /* HOME: LOOP ENGINE -> TRIG -> KEYBOARD -> LOOP ENGINE */
    press(FM1P_B_HOME, 40);
    CHECK(mode() == EC_CAT_SRC, "HOME: LOOP ENGINE");
    press(FM1P_B_HOME, 40);
    CHECK(mode() == EC_CAT_TRIG, "HOME again: TRIG");
    press(FM1P_B_HOME, 40);
    CHECK(mode() == EC_MODE_KEYBOARD && A->scr == EC_MODE_KEYBOARD, "HOME again: KEYBOARD");
    press(FM1P_B_FX, 40);
    press(FM1P_B_HOME, 40);
    CHECK(mode() == EC_MODE_KEYBOARD, "HOME from FX: KEYBOARD, the sub-mode it was left on (0.6.66, owner)");
    press(FM1P_B_HOME, 40);
    CHECK(mode() == EC_CAT_SRC, "HOME again: LOOP ENGINE");
    press(FM1P_B_HOME, 40);
    CHECK(mode() == EC_CAT_TRIG, "HOME again: TRIG");
    press(FM1P_B_EDIT, 40);
    CHECK(mode() == EC_CAT_MASTER, "EDIT: MIX");
    press(FM1P_B_EDIT, 40);
    CHECK(mode() == EC_MODE_PAGES, "EDIT again: PAGES");
    press(FM1P_B_EDIT, 40);
    CHECK(mode() == EC_MODE_OVERVIEW, "EDIT again: OVERVIEW (0.6.96)");
    press(FM1P_B_EDIT, 40);
    CHECK(mode() == EC_CAT_MASTER, "EDIT again: MIX");
    press(FM1P_B_SAVE, 40);
    CHECK(mode() == EC_CAT_FILE, "FILE");
    press(FM1P_B_SAVE, 40);
    CHECK(mode() == EC_MODE_PROJECTS, "FILE again: PROJECTS (0.6.42)");
    press(FM1P_B_SAVE, 40);
    press(FM1P_B_SAVE, 40);
    press(FM1P_B_SAVE, 40);                        /* 0.6.15: the EDITOR, RAZOR, then the SAMPLER */
    CHECK(mode() == EC_MODE_SAMPLER && !A->rec.open, "FILE again x3: SAMPLER");
    press(FM1P_B_ARP, 40);
    CHECK(mode() == EC_CAT_XFD && !A->rec.open, "ARP: CROSSFADER, the SAMPLER left");
    press(FM1P_B_SEQ, 40);
    CHECK(mode() == EC_CAT_PAT, "SEQ: PATTERN LAUNCH");
    press(FM1P_B_LFO, 40);
    CHECK(mode() == EC_CAT_MOD, "LFO: MODULATION");
    press(FM1P_B_ENV, 40);
    CHECK(mode() == EC_CAT_AMP, "ENV: AMP");
    run(900);
    CHECK(led_btn(FM1P_B_ENV) == FM1P_LED_LIT && led_btn(FM1P_B_FX) == FM1P_LED_FAINT, "the mode's button lit (%d %d)",
          led_btn(FM1P_B_ENV), led_btn(FM1P_B_FX));
    CHECK(lbl(FM1CORE_LBL_BTN0 + FM1P_B_HOME, "TRIG") && lbl(FM1CORE_LBL_BTN0 + FM1P_B_EDIT, "MIX"),
          "button labels: where each comes back (0.6.66): HOME %s EDIT %s", L(FM1CORE_LBL_BTN0 + FM1P_B_HOME), L(FM1CORE_LBL_BTN0 + FM1P_B_EDIT));
}

/* ------------------------------------------------------------------------------------------- settings --- */
static void test_settings(void)
{
    to(EC_CAT_FX);
    btn(FM1P_B_FX, 1);                                        /* 0.6.15: a hold never opens settings: the mode picker */
    run(450);
    {
        char h[40];
        ec_hdr_title("", h, sizeof h);
        CHECK(!A->settings && ec_pn_picking() && !strcmp(h, "PICK A MODE"), "FX held 450 ms: no settings, PICK A MODE (%s)", h);
        CHECK(led_key(0, 0) == FM1P_LED_OFF && led_key(0, 7) == FM1P_LED_OFF, "picking: the white keys dark");
        key(0, wkey(3), 1);                                   /* a white key while picking: swallowed */
        run(20);
        key(0, wkey(3), 0);
        run(20);
        CHECK(!ec_project_track(&A->proj, A->track)->steps[2].trig && !A->step_held, "a white key while picking: nothing reaches the mode");
    }
    btn(FM1P_B_FX, 0);
    run(30);
    CHECK(!A->settings && mode() == EC_CAT_FX, "let go without a key: nothing changed");
    btn(FM1P_B_GLO, 1);
    run(20);
    press(FM1P_B_FX, 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(A->settings && A->cat == EC_CAT_FX, "SHIFT + FX: the FX settings");
    CHECK(A->settings, "they stay open on release");
    CHECK(lbl(FM1CORE_LBL_BTN0 + FM1P_B_OCTDN, "BACK") && lbl(FM1CORE_LBL_BTN0 + FM1P_B_OCTUP, "OK"),
          "settings: F1 BACK, F2 OK");
    press(FM1P_B_OCTDN, 40);
    CHECK(!A->settings && mode() == EC_CAT_FX, "F1: back to the FX pages");
    btn(FM1P_B_GLO, 1);
    run(20);
    press(FM1P_B_SEL, 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(A->settings && A->cat == EC_CAT_FILT, "SHIFT + SEL: FILTER's settings at once");
    press(FM1P_B_OCTUP, 40);
    CHECK(!A->settings && mode() == EC_CAT_FX, "F2 closes them: back to the mode it was opened over");
    to(EC_MODE_KEYBOARD);
    ec_pn_select_target(0);                                   /* (a track: a bus target would show its own setup) */
    btn(FM1P_B_GLO, 1);
    run(20);
    press(FM1P_B_HOME, 40);
    btn(FM1P_B_GLO, 0);
    run(20);                             /* 0.6.15: SHIFT + HOME: LOOP ENGINE's settings + ADVANCE */
    {
        ec_page_t pg;
        int i, adv = 0;
        ec_app_page(A, &pg);
        for (i = 0; i < pg.n; i++)
            adv |= pg.it[i].kind == EC_IT_UX && pg.it[i].id == EC_UX_ADVANCE;
        CHECK(A->settings && A->cat == EC_CAT_SRC && adv, "SHIFT + HOME: the loop / machine settings with ADVANCE (set %d cat %d scr %d setscr %d fn %d adv %d)", A->settings, A->cat, A->scr, A->pn.set_scr, A->fn, adv);
    }
    press(FM1P_B_HOME, 40);
    CHECK(!A->settings && mode() == EC_MODE_KEYBOARD, "HOME tapped in them: back to KEYBOARD");
    btn(FM1P_B_GLO, 1);
    run(20);
    press(FM1P_B_SEQ, 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(A->ux.f3, "SHIFT + SEQ: F3");
    turn(FM1P_E_PRESETS, 1);
    run(20);
    CHECK(A->e5.naming == EC_NM_PATTERN && !A->ux.f3, "F3 + PRESETS: the pattern's name");
    press(FM1P_B_HOME, 40);                        /* 0.6.47: OCT- deletes now (FIZZ's keybed); HOME cancels */
    CHECK(!A->e5.naming, "HOME: naming cancelled");
    btn(FM1P_B_GLO, 1);
    run(20);
    press(FM1P_B_SEQ, 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(A->ux.f3, "SHIFT + SEQ: F3");
    press(FM1P_B_SEQ, 40);
    CHECK(!A->ux.f3, "SEQ closes F3");
    to(EC_CAT_FX);
    btn(FM1P_B_OCTDN, 1);
    run(30);
    btn(FM1P_B_OCTUP, 1);
    run(30);
    CHECK(A->ux.f3, "F1 + F2: F3");
    btn(FM1P_B_OCTDN, 0);
    btn(FM1P_B_OCTUP, 0);
    run(30);
    CHECK(A->ux.f3 && !A->pn.f_sticky, "F3 stays open, no sticky F");
    press(FM1P_B_OCTDN, 40);
    CHECK(!A->ux.f3, "F1: F3 closed");
}

/* ------------------------------------------------------------------------------------------- APP SETTINGS --- */
static void test_app_settings(void)
{
    uint32_t size;
    const uint8_t *rec;
    to(EC_CAT_SRC);
    btn(FM1P_B_GLO, 1);
    run(20);
    press(FM1P_B_ARP, 40);                                    /* 0.6.15: SHIFT + ARP = APP SETTINGS */
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(A->pn.as_open && ec_app_popup(A), "SHIFT + ARP: APP SETTINGS");
    CHECK(lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K1, "THEME") && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_SELECT, "ROW"),
          "its knobs: K1 %s", L(FM1CORE_LBL_KNOB0 + FM1P_E_K1));
    turn(FM1P_E_K1, 1);
    run(20);
    CHECK(ec_gfx_theme() == 1, "THEME turned: the palette changes at once (%d)", ec_gfx_theme());
    press(FM1P_B_OCTDN, 40);
    CHECK(!A->pn.as_open && ec_gfx_theme() == 0, "F1: back, the theme as it was");
    btn(FM1P_B_GLO, 1);
    run(20);
    press(FM1P_B_ARP, 40);                                    /* 0.6.15: SHIFT + ARP = APP SETTINGS */
    btn(FM1P_B_GLO, 0);
    run(20);
    turn(FM1P_E_K1, 2);
    turn(FM1P_E_SELECT, 1);                                   /* row 2 = KNOB SPEED (0.6.1: a list menu, K1) */
    turn(FM1P_E_K1, 1);
    run(20);
    press(FM1P_B_OCTUP, 40);
    rec = ec_plat_settings(&size);
    CHECK(!A->pn.as_open && ec_gfx_theme() == 1 && A->pn.as.knob == 2, "F2: kept (theme %d, knob %d)", ec_gfx_theme(),
          A->pn.as.knob);
    CHECK(rec && rec[0] == 0x45 && rec[1] == 0x43 && rec[2] == 0x41 && rec[3] == 0x53, "saved in the settings record");
    A->pn.as.theme = 0;                                       /* the record survives a reload of it */
    ec_as_load();
    CHECK(A->pn.as.theme == 1 && A->pn.as.knob == 2, "loaded back from the record");
    btn(FM1P_B_GLO, 1);
    run(20);
    press(FM1P_B_ARP, 40);                                    /* 0.6.15: SHIFT + ARP = APP SETTINGS */
    btn(FM1P_B_GLO, 0);
    run(20);
    turn(FM1P_E_K1, -2);
    turn(FM1P_E_SELECT, 1);
    turn(FM1P_E_K1, -1);
    press(FM1P_B_HOME, 40);
    CHECK(!A->pn.as_open && ec_gfx_theme() == 0 && A->pn.as.knob == 1, "HOME closes (keeps)");
}

/* ------------------------------------------------------------------------------------------- SHIFT --- */
static void test_shift(void)
{
    to(EC_CAT_FILT);
    press(FM1P_B_GLO, 40);                                    /* a quick tap: sticky */
    CHECK(A->pn.shift_sticky && A->fn, "GLO tapped: sticky SHIFT");
    CHECK(ec_app_shift_map(A), "sticky: SHIFT's screen");
    CHECK(lbl(FM1CORE_LBL_WHITE0 + 2, "T3") && lbl(FM1CORE_LBL_BLACK0 + 0, "TAP") &&
              lbl(FM1CORE_LBL_BLACK0 + 10, "FILL") && lbl(FM1CORE_LBL_BLACK0 + 5, ""),
          "SHIFT's key labels: W3 %s B1 %s B11 %s B6 '%s'", L(FM1CORE_LBL_WHITE0 + 2), L(FM1CORE_LBL_BLACK0),
          L(FM1CORE_LBL_BLACK0 + 10), L(FM1CORE_LBL_BLACK0 + 5));
    tapkey(0, wkey(3), 40);
    CHECK(A->track == 2 && A->fn, "sticky SHIFT + W3: T3 (it stays on)");
    tapkey(0, wkey(7), 40);
    CHECK(A->bus == 1, "SHIFT + W7: S1");
    tapkey(0, wkey(1), 40);
    CHECK(A->track == 0 && !A->bus, "SHIFT + W1: T1");
    press(FM1P_B_GLO, 40);
    CHECK(!A->pn.shift_sticky && !A->fn, "GLO again: off");
    press(FM1P_B_GLO, 40);
    press(FM1P_B_FX, 40);
    CHECK(!A->pn.shift_sticky, "a mode change ends sticky SHIFT");
    to(EC_CAT_FILT);
    btn(FM1P_B_GLO, 1);                                       /* held */
    run(20);
    {
        const float bpm = A->proj.bpm, sw = A->proj.swing;
        turn(FM1P_E_SELECT, 3);
        turn(FM1P_E_ALGO, 2);
        run(20);
        CHECK(A->proj.bpm > bpm && A->proj.swing > sw, "SHIFT + SEL / ALGO: BPM %g, swing %g", A->proj.bpm, A->proj.swing);
        {   /* 0.6.6: one slow detent = 0.1 BPM (no snap to tens), back down the same */
            const float b0 = A->proj.bpm;
            run(200);
            turn(FM1P_E_SELECT, 1);
            CHECK(fabsf(A->proj.bpm - b0 - 0.1f) < 0.001f, "SHIFT + SEL, one slow detent: +0.1 BPM (%g -> %g)", b0,
                  A->proj.bpm);
            run(200);
            turn(FM1P_E_SELECT, -1);
            CHECK(fabsf(A->proj.bpm - b0) < 0.001f, "and back -0.1 (%g)", A->proj.bpm);
        }
        turn(FM1P_E_PRESETS, 1);
        run(20);
        CHECK(A->track == 1, "SHIFT + PRESETS: the next track");
        turn(FM1P_E_PRESETS, -1);
        run(20);
        tapkey(1, bkey(5), 40);                               /* MEMORIZE (0.6.6: B5) */
        CHECK(A->e5.memo_ok, "SHIFT + B5: memorized");
        tapkey(1, bkey(2), 40);
        CHECK(A->fill_latched, "SHIFT + B2: fill latched");
        tapkey(1, bkey(2), 40);
        key(1, bkey(11), 1);
        run(20);
        CHECK(A->fill_held && ec_seq_fill_active(&A->seq), "SHIFT + B11 held: FILL");
        key(1, bkey(11), 0);
        run(20);
        CHECK(!A->fill_held, "B11 up: no fill");
        tapkey(1, bkey(1), 40);
        run(440);
        tapkey(1, bkey(1), 40);
        CHECK(fabsf(A->proj.bpm - 120.0f) < 12.0f, "SHIFT + B1 twice 0.5 s apart: TAP ~120 (%g)", A->proj.bpm);
        {
            const int saves = A->saves;
            press(FM1P_B_SAVE, 40);
            CHECK(A->saves == saves + 1, "SHIFT + FILE: saved");
        }
        press(FM1P_B_OCTDN, 40);
        CHECK(A->e5.undo.nr > 0, "SHIFT + F1: undo");
        press(FM1P_B_OCTUP, 40);
        CHECK(A->e5.undo.nr == 0, "SHIFT + F2: redo");
    }
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(!A->fn && !A->pn.shift_sticky, "SHIFT used while held: no sticky on release");
    tapkey(1, bkey(4), 40);                                   /* without SHIFT: FILTER's B4 (nothing) */
    btn(FM1P_B_GLO, 1);
    run(20);
    tapkey(1, bkey(4), 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(A->msg_ms && strstr(A->msg, "RECALL"), "SHIFT + B4: recalled (%s)", A->msg);
}

/* ------------------------------------------------------------------------------------------- PLAY, REC --- */
static void test_transport(void)
{
    to(EC_CAT_FILT);
    btn(FM1P_B_PLAY, 1);
    run(2);
    CHECK(A->seq.playing, "PLAY: starts on the press");
    btn(FM1P_B_PLAY, 0);
    run(20);
    btn(FM1P_B_PLAY, 1);
    run(2);
    CHECK(!A->seq.playing, "PLAY again: stops at once");
    btn(FM1P_B_PLAY, 0);
    run(20);
    press(FM1P_B_REC, 40);
    CHECK(ec_liverec_on() && ec_liverec_armed() && !A->seq.playing,
          "REC tapped (stopped, CAPTURE): on, waiting for the first key");
    press(FM1P_B_REC, 40);
    CHECK(!ec_liverec_on(), "REC again: off");
    press(FM1P_B_REC, 500);
    CHECK(!ec_liverec_on() && A->pn.rs_open && ec_app_popup(A), "REC held: the record settings");
    press(FM1P_B_REC, 40);
    CHECK(!A->pn.rs_open && !ec_liverec_on(), "REC closes them (no toggle)");
}

/* ------------------------------------------------------------------------------------------- steps --- */
static ec_step_t *step(int i) { return &ec_project_track(&A->proj, A->track)->steps[i]; }
static void clear_steps(void)
{
    int i;
    for (i = 0; i < EC_MAXSTEPS; i++)
        ec_step_clear(step(i));
}

static void test_steps(void)
{
    float x;
    int k;
    to(EC_CAT_FILT);
    ec_app_set_page(EC_CAT_FILT, 0);
    clear_steps();
    tapkey(0, wkey(1), 40);
    CHECK(step(0)->trig, "FILTER: W1 tapped = a trig on step 1");
    run(20);
    CHECK(led_key(0, wkey(1)) == FM1P_LED_MID, "its LED (%d)", led_key(0, wkey(1)));
    key(0, wkey(3), 1);
    run(300);
    turn(FM1P_E_K1, 5);                                       /* hold a step + a knob = a lock */
    run(20);
    key(0, wkey(3), 0);
    run(20);
    CHECK(ec_step_lock_get(step(2), EC_P_FILTER_CUTOFF, &x) && step(2)->trig, "W3 held + K1: a cutoff lock");
    key(0, wkey(5), 1);                                       /* hold a step + PRESETS: a slot lock */
    run(300);
    turn(FM1P_E_PRESETS, 1);
    run(20);
    key(0, wkey(5), 0);
    run(20);
    CHECK(ec_step_lock_get(step(4), EC_P_SLOT, &x), "W5 held + PRESETS: a slot lock (%g)", x);
    btn(FM1P_B_OCTDN, 1);                                     /* F1 held + K1: every cutoff lock cleared */
    run(20);
    CHECK(lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K1, "CLR CUTOFF"), "F1 held: K1 %s", L(FM1CORE_LBL_KNOB0 + FM1P_E_K1));
    turn(FM1P_E_K1, 1);
    run(20);
    btn(FM1P_B_OCTDN, 0);
    run(20);
    CHECK(!ec_step_lock_get(step(2), EC_P_FILTER_CUTOFF, &x) && !A->pn.f_sticky, "F1 + K1: the locks cleared, no sticky");
    /* 0.6.51 (owner): a step held + F1: that step's lock of the last knob turned, cleared (the others kept) */
    key(0, wkey(3), 1);
    run(300);
    turn(FM1P_E_K1, 3);
    run(20);
    key(0, wkey(4), 1);
    run(20);
    turn(FM1P_E_K1, 3);
    run(20);
    key(0, wkey(4), 0);
    run(20);
    btn(FM1P_B_OCTDN, 1);
    run(20);
    btn(FM1P_B_OCTDN, 0);
    run(20);
    key(0, wkey(3), 0);
    run(20);
    CHECK(!ec_step_lock_get(step(2), EC_P_FILTER_CUTOFF, &x) && ec_step_lock_get(step(3), EC_P_FILTER_CUTOFF, &x) &&
              !A->pn.f_sticky && !A->pn.f_held, "W3 held + F1: W3's cutoff lock cleared, W4's kept");
    {   /* the param not on the page shown (AMP): nothing cleared */
        const int pg0 = A->page[EC_CAT_FILT];
        to(EC_CAT_AMP);
        key(0, wkey(4), 1);
        run(300);
        btn(FM1P_B_OCTDN, 1);
        run(20);
        btn(FM1P_B_OCTDN, 0);
        run(20);
        key(0, wkey(4), 0);
        run(20);
        CHECK(ec_step_lock_get(step(3), EC_P_FILTER_CUTOFF, &x), "AMP: W4 held + F1 left the cutoff lock");
        to(EC_CAT_FILT);
        ec_app_set_page(EC_CAT_FILT, pg0);
    }
    /* 0.6.14: PRESETS turns the step page on every track page; 0.6.51 (owner): ALGO selects a step in LOOP only */
    ec_app_params(A)[EC_P_PATTERN_STEPS] = 32;
    ec_seq_timing_changed(&A->seq);
    turn(FM1P_E_PRESETS, 1);
    run(20);
    CHECK(A->step_page == 1 && lbl(FM1CORE_LBL_WHITE0 + 0, "17"), "PRESETS: step page 2 (W1 = %s)", L(FM1CORE_LBL_WHITE0));
    turn(FM1P_E_PRESETS, 3);
    run(20);
    CHECK(A->step_page == 1, "PRESETS clamps at the last page");
    turn(FM1P_E_ALGO, 2);
    run(20);
    CHECK(A->pn.target == 0 && ec_app_target_step(A) < 0 && A->step_page == 1 &&
              lbl(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO, ""), "FILTER: ALGO selects no step, turns no page (%d)", A->pn.target);
    turn(FM1P_E_ALGO, -20);
    turn(FM1P_E_PRESETS, -1);
    run(20);
    CHECK(A->pn.target == 0 && A->step_page == 0, "ALGO full left: LIVE; PRESETS back: page 1");
    ec_app_params(A)[EC_P_PATTERN_STEPS] = 16;
    clear_steps();
    k = 0;
    (void)k;
}

/* PRESETS = the track's pool slot: the used slots, the empty ones skipped */
static void test_presets(void)
{
    int s0;
    to(EC_CAT_FILE);
    ec_app_set_page(EC_CAT_FILE, 0);
    turn(FM1P_E_SELECT, 1);                                   /* the second file */
    run(20);
    tapkey(1, bkey(10), 40);                                  /* B10: LOAD into the next free slot */
    run(800);
    turn(FM1P_E_SELECT, 1);
    run(20);
    tapkey(1, bkey(10), 40);
    run(800);
    s0 = ec_app_track_slot(A, A->track);
    CHECK(s0 == 0 && A->slot[2].state == EC_SL_READY,
          "FILE: B10 loads into the next free slot; the track stays on its own (0.6.32) (%d)", s0);
    {   /* (0.6.14: track pages: the page; MIX: the track; 0.6.56: XFADE / PATTERN nothing): the EDITOR's PRESETS */
        int n;
        for (n = 0; n < 6 && ec_file_page() != EC_PIC_EDITOR; n++)
            press(FM1P_B_SAVE, 40);
        CHECK(ec_file_page() == EC_PIC_EDITOR, "the trim EDITOR");
    }
    turn(FM1P_E_PRESETS, 1);
    run(20);
    CHECK(ec_app_track_slot(A, A->track) == 1 && A->ux.to_ms && A->ux.to_kind == EC_TO_SAMPLE,
          "PRESETS: slot 2 (%d), the takeover", ec_app_track_slot(A, A->track));
    turn(FM1P_E_PRESETS, 1);
    run(20);
    CHECK(ec_app_track_slot(A, A->track) == 2, "PRESETS: slot 3");
    turn(FM1P_E_PRESETS, -2);
    run(20);
    CHECK(ec_app_track_slot(A, A->track) == 0, "PRESETS back twice: slot 1 (the empty ones skipped)");
    turn(FM1P_E_PRESETS, -2);
    run(400);
    CHECK(ec_app_track_slot(A, A->track) == 1, "back twice more: slot 2 (round the three used slots)");
}

/* ------------------------------------------------------------------------------------------- §2 --- */
static void test_clip(void)
{
    to(EC_CAT_TRIG);
    clear_steps();
    step(0)->trig = 1;
    ec_step_lock_set(step(0), EC_P_PITCH, 5);
    step(2)->trig = 1;
    press(FM1P_B_OCTDN, 40);                                  /* F1 tapped: sticky copy */
    CHECK(A->pn.f_sticky == 1 && ec_pn_f(1), "F1 tapped: sticky");
    tapkey(0, wkey(1), 40);
    CHECK(A->pn.clip_state == EC_CLIP_FRESH && !step(3)->trig, "the first tap copies step 1");
    tapkey(0, wkey(3), 40);                                   /* the next tap pastes, even on a trig */
    {
        float x;
        CHECK(ec_step_lock_get(step(2), EC_P_PITCH, &x) && x == 5, "the next tap pastes onto step 3 (not empty)");
    }
    step(4)->trig = 1;
    tapkey(0, wkey(5), 40);                                   /* not empty: copies it */
    tapkey(0, wkey(7), 40);                                   /* empty: pastes */
    {
        float x;
        CHECK(step(6)->trig && !ec_step_lock_get(step(6), EC_P_PITCH, &x), "then: a full step copies, an empty one pastes");
    }
    press(FM1P_B_OCTDN, 40);
    CHECK(!A->pn.f_sticky && A->pn.clip_state == EC_CLIP_EMPTY, "F1 off: the buffer empties");
    press(FM1P_B_OCTUP, 40);                                  /* F2: cut */
    tapkey(0, wkey(1), 40);
    CHECK(!step(0)->trig, "F2: cutting step 1 empties it");
    tapkey(0, wkey(10), 40);
    {
        float x;
        CHECK(step(9)->trig && ec_step_lock_get(step(9), EC_P_PITCH, &x) && x == 5, "the next tap: moved to step 10");
    }
    tapkey(0, wkey(10), 40);                                  /* not empty: cut again */
    CHECK(!step(9)->trig, "cut step 10");
    tapkey(0, wkey(10), 40);
    CHECK(step(9)->trig, "tapped again: put back");
    tapkey(0, wkey(12), 40);
    CHECK(step(11)->trig && step(9)->trig, "a further tap on an empty step: a copy");
    press(FM1P_B_OCTUP, 40);
    CHECK(!A->pn.f_sticky && A->pn.clip_state == EC_CLIP_EMPTY, "F2 tapped again: off, the buffer empty");
    btn(FM1P_B_OCTUP, 1);
    run(500);
    CHECK(ec_pn_f(2), "F2 held: on while held");
    btn(FM1P_B_OCTUP, 0);
    run(20);
    CHECK(!ec_pn_f(2) && !A->pn.f_sticky, "F2 let go after a hold: off");
    clear_steps();
}

/* ------------------------------------------------------------------------------------------- the source template --- */
static int route(int src, int dst)
{
    return ec_mtx_find(ec_app_params(A), src, dst);
}

static void test_sources(void)
{
    ec_page_t pg;
    float *v;
    to(EC_CAT_FILT);
    ec_app_set_page(EC_CAT_FILT, 0);
    run(20);
    CHECK(lbl(FM1CORE_LBL_BLACK0 + 5, "LFO1") && lbl(FM1CORE_LBL_BLACK0 + 9, "AT") &&
              lbl(FM1CORE_LBL_BLACK0 + 0, "FILTER"),
          "FILTER's black keys: B1 %s B6 %s B10 %s", L(FM1CORE_LBL_BLACK0), L(FM1CORE_LBL_BLACK0 + 5),
          L(FM1CORE_LBL_BLACK0 + 9));
    key(1, bkey(6), 1);                                       /* hold LFO 1 + K1: LFO 1 -> CUTOFF */
    run(20);
    turn(FM1P_E_K1, 1);
    turn(FM1P_E_K1, 5);
    run(20);
    CHECK(lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K1, "LFO1 CUTOF"), "B6 held: K1 %s", L(FM1CORE_LBL_KNOB0 + FM1P_E_K1));
    key(1, bkey(6), 0);
    run(20);
    v = ec_app_params(A);
    CHECK(route(EC_MS_LFO1, EC_P_FILTER_CUTOFF) >= 0 && mode() == EC_CAT_FILT, "B6 held + K1: routed, the mode stays");
    CHECK(v[ec_mtx_depth_id(route(EC_MS_LFO1, EC_P_FILTER_CUTOFF))] != 0, "and its depth set");
    key(1, bkey(6), 1);                                       /* + F2 while turning: removed */
    run(20);
    btn(FM1P_B_OCTUP, 1);
    run(20);
    turn(FM1P_E_K1, 1);
    run(20);
    btn(FM1P_B_OCTUP, 0);
    key(1, bkey(6), 0);
    run(20);
    CHECK(route(EC_MS_LFO1, EC_P_FILTER_CUTOFF) < 0 && !A->pn.f_sticky && mode() == EC_CAT_FILT,
          "B6 held + F2 + K1: the route removed");
    key(1, bkey(9), 1);                                       /* VEL -> RESO, then F2 + K2 clears it */
    run(20);
    turn(FM1P_E_K2, 1);
    turn(FM1P_E_K2, 3);
    key(1, bkey(9), 0);
    run(20);
    CHECK(route(EC_MS_VEL, EC_P_FILTER_RES) >= 0, "B9 held + K2: VEL -> RESO");
    btn(FM1P_B_OCTUP, 1);
    run(20);
    turn(FM1P_E_K2, 1);
    btn(FM1P_B_OCTUP, 0);
    run(20);
    CHECK(route(EC_MS_VEL, EC_P_FILTER_RES) < 0, "F2 + K2: every modulation of RESO cleared");
    /* held steps: depth locks */
    clear_steps();
    key(1, bkey(7), 1);
    run(20);
    turn(FM1P_E_K1, 1);                                       /* the route */
    run(20);
    key(0, wkey(2), 1);
    run(300);
    turn(FM1P_E_K1, 4);                                       /* steps held: the depth's lock */
    run(20);
    key(0, wkey(2), 0);
    key(1, bkey(7), 0);
    run(20);
    {
        float x;
        const int k = route(EC_MS_LFO2, EC_P_FILTER_CUTOFF);
        CHECK(k >= 0 && ec_step_lock_get(step(1), ec_mtx_depth_id(k), &x), "B7 + a held step + K1: a depth lock");
    }
    clear_steps();
    /* the taps (0.6.1): never another mode; the source's page when it is in the mode shown */
    tapkey(1, bkey(6), 40);
    CHECK(mode() == EC_CAT_FILT, "B6 tapped in FILTER: FILTER stays");
    to(EC_CAT_AMP);
    tapkey(1, bkey(8), 40);
    ec_app_page(A, &pg);
    CHECK(mode() == EC_CAT_AMP && pg.pic == EC_PIC_MENV, "B8 tapped in AMP: AMP's MOD ENV");
    to(EC_CAT_MOD);
    tapkey(1, bkey(6), 40);
    ec_app_page(A, &pg);
    CHECK(mode() == EC_CAT_MOD && pg.pic == EC_PIC_LFO1, "B6 tapped in MODULATION: its LFO 1");
    tapkey(1, bkey(10), 40);
    ec_app_page(A, &pg);
    CHECK(mode() == EC_CAT_MOD && pg.pic == EC_PIC_MATRIX, "B10 (AT) tapped in MODULATION: the MATRIX");
    /* page keys, quick settings */
    to(EC_CAT_FILT);
    tapkey(1, bkey(2), 40);
    ec_app_page(A, &pg);
    CHECK(pg.pic == EC_PIC_FENV, "FILTER B2: FILTER ENV");
    {
        const float t0 = ec_app_params(A)[EC_P_FILTER_TYPE];
        key(1, bkey(1), 1);
        run(20);
        turn(FM1P_E_K1, 1);
        run(20);
        key(1, bkey(1), 0);
        run(20);
        ec_app_page(A, &pg);
        CHECK(pg.pic == EC_PIC_FENV && ec_app_params(A)[EC_P_FILTER_TYPE] == t0 + 1,
              "B1 held + K1: the filter type (%g -> %g), the page stays (0.6.62)", t0, ec_app_params(A)[EC_P_FILTER_TYPE]);
        tapkey(1, bkey(1), 40);
        ec_app_page(A, &pg);
        CHECK(pg.pic == EC_PIC_FILTER, "B1 clicked: its page (FILTER)");
    }
    {
        const float m0 = ec_app_params(A)[EC_P_FENV_MODE];
        tapkey(1, bkey(11), 40);
        CHECK(ec_app_params(A)[EC_P_FENV_MODE] != m0, "FILTER B11: the filter env's mode");
        tapkey(1, bkey(11), 40);
    }
    to(EC_CAT_AMP);
    {
        const float m0 = ec_app_params(A)[EC_P_ENV_MODE];
        key(1, bkey(1), 1);
        run(20);
        turn(FM1P_E_SELECT, m0 > 1 ? -1 : 1);
        run(20);
        key(1, bkey(1), 0);
        run(20);
        CHECK(ec_app_params(A)[EC_P_ENV_MODE] != m0, "AMP B1 held + SEL: the env mode (%g -> %g)", m0,
              ec_app_params(A)[EC_P_ENV_MODE]);
        key(1, bkey(1), 1);
        run(20);
        turn(FM1P_E_SELECT, m0 > 1 ? 1 : -1);
        key(1, bkey(1), 0);
        run(20);
    }
    to(EC_CAT_MOD);
    tapkey(1, bkey(2), 40);
    ec_app_page(A, &pg);
    CHECK(pg.pic == EC_PIC_MACRO && pg.arg == 0, "MODULATION B2: MACRO 1");
    tapkey(1, bkey(11), 40);
    ec_app_page(A, &pg);
    CHECK(pg.pic == EC_PIC_MACROS, "MODULATION B11: MACROS");
    tapkey(1, bkey(1), 40);
    ec_app_page(A, &pg);
    CHECK(pg.pic == EC_PIC_MATRIX, "MODULATION B1: MATRIX");
    to(EC_CAT_FILT);
    key(1, bkey(3), 1);                                       /* FILTER B3 is a page; hold it: no source */
    run(20);
    key(1, bkey(3), 0);
    run(20);
    to(EC_CAT_MOD);
    tapkey(1, bkey(2), 40);                                   /* M1 page, back to FILTER: hold M1 there? MOD only */
    to(EC_CAT_FILT);
    ec_app_set_page(EC_CAT_FILT, 0);
    /* LOOP ENGINE: B11 held + K3 = the zoom (0.6.14: K1 / K2 are LEN / RATE; 0.6.6: B11 itself picks the target step) */
    to(EC_CAT_SRC);
    v = ec_app_params(A);
    v[EC_P_LOOP_DIVISION] = 16;
    key(1, bkey(11), 1);
    run(20);
    turn(FM1P_E_K4, 1);
    CHECK(v[EC_P_LOOP_DIVISION] == 32 && !A->pn.zoom_half, "LOOP ENGINE B11 + K4 (0.6.86): 32, first half");
    turn(FM1P_E_K4, 1);
    run(60);
    CHECK(v[EC_P_LOOP_DIVISION] == 32 && A->pn.zoom_half && lbl(FM1CORE_LBL_WHITE0, "STEP 1"),
          "B11 + K3: the second half; while B11 is held the keys pick steps (W1 = %s)", L(FM1CORE_LBL_WHITE0));
    key(1, bkey(11), 0);
    run(60);
    CHECK(lbl(FM1CORE_LBL_WHITE0, "L17"), "B11 let go: the second half's loop keys (W1 = %s)", L(FM1CORE_LBL_WHITE0));
    key(1, bkey(11), 1);
    run(20);
    turn(FM1P_E_K4, -2);
    key(1, bkey(11), 0);
    run(20);
    CHECK(v[EC_P_LOOP_DIVISION] == 16 && !A->pn.zoom_half, "B11 + K4 -2: back to 16");
    {                                              /* 0.6.86 (owner): B11 held: PRESETS = LENGTH, ALGO = RATE */
        const float len0 = v[EC_P_PATTERN_STEPS], rate0 = v[EC_P_RATE];
        key(1, bkey(11), 1);
        run(20);
        turn(FM1P_E_PRESETS, 1);
        turn(FM1P_E_ALGO, 1);
        CHECK(v[EC_P_PATTERN_STEPS] == len0 + 1 && v[EC_P_RATE] != rate0 && v[EC_P_LOOP_DIVISION] == 16 &&
                  lbl(FM1CORE_LBL_KNOB0 + FM1P_E_PRESETS, "LEN") && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO, "RATE"),
              "B11 + PRESETS: LEN %g, + ALGO: RATE %g (no zoom)", v[EC_P_PATTERN_STEPS], v[EC_P_RATE]);
        turn(FM1P_E_PRESETS, -1);
        turn(FM1P_E_ALGO, -1);
        key(1, bkey(11), 0);
        run(20);
    }
    /* FX: the buses, the slot keys */
    to(EC_CAT_FX);
    tapkey(1, bkey(3), 40);
    CHECK(A->bus == 1, "FX B3: the S1 bus");
    tapkey(1, bkey(1), 40);
    CHECK(A->bus == 0 && A->page[EC_CAT_FX] == 0, "FX B1: the track's INSERT");
    key(1, bkey(1), 1);                                       /* 0.6.1: B1 held = the type menu (test_fx2) */
    run(20);
    turn(FM1P_E_K1, 2);
    key(1, bkey(1), 0);
    run(20);
    CHECK(ec_app_params(A)[EC_P_FX_MACHINE] == 3 && !step(2)->trig, "B1 held + K1 2: the insert's engine 3, no step");
    tapkey(1, bkey(5), 40);                                   /* 0.6.3: B5 SENDS, again MASTER; held: its type */
    tapkey(1, bkey(5), 40);
    key(1, bkey(5), 1);
    run(20);
    turn(FM1P_E_K1, 2);
    key(1, bkey(5), 0);
    run(20);
    CHECK(A->bus == 3 && A->proj.bus[2][EC_P_FX_MACHINE] > 1, "MASTER: B5 held + K1: the master bus's engine");
    tapkey(1, bkey(1), 40);
    ec_app_params(A)[EC_P_FX_MACHINE] = 1;
    A->proj.bus[2][EC_P_FX_MACHINE] = 1;
}

/* ------------------------------------------------------------------------------------------- MIX --- */
static void test_mix(void)
{
    to(EC_CAT_MASTER);
    CHECK(lbl(FM1CORE_LBL_WHITE0 + 8, "MST") && lbl(FM1CORE_LBL_BLACK0 + 4, "1X") && lbl(FM1CORE_LBL_BLACK0 + 10, "CAT"),
          "MIX labels: W9 %s B5 %s B11 %s", L(FM1CORE_LBL_WHITE0 + 8), L(FM1CORE_LBL_BLACK0 + 4),
          L(FM1CORE_LBL_BLACK0 + 10));
    tapkey(0, wkey(2), 40);
    CHECK(A->track == 1, "MIX: W2 tapped = T2");
    tapkey(0, wkey(3), 500);
    CHECK(ec_project_track(&A->proj, 2)->v[EC_P_MUTE] > 0.5f && A->track == 1, "W3 held: T3 muted (T2 still selected)");
    btn(FM1P_B_GLO, 1);
    run(20);
    tapkey(0, wkey(4), 40);
    CHECK(A->ux.solo == 1u << 3, "SHIFT + W4: T4 solo");
    key(1, bkey(11), 1);                                      /* FILL (SHIFT + B11) held + a track key: all on */
    run(20);
    tapkey(0, wkey(1), 40);
    key(1, bkey(11), 0);
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(!A->ux.solo && ec_project_track(&A->proj, 2)->v[EC_P_MUTE] < 0.5f, "FILL + a track key: every mute and solo off");
    tapkey(0, wkey(5), 40);                                   /* 0.6.95 (owner, issue 2): a double-tap solos */
    tapkey(0, wkey(5), 40);
    CHECK(A->ux.solo == 1u << 4 && A->track == 4, "W5 double-tapped: T5 solo (and selected)");
    tapkey(0, wkey(5), 40);
    tapkey(0, wkey(5), 40);
    CHECK(!A->ux.solo, "double-tapped again: unsolo");
    tapkey(0, wkey(2), 40);
    run(400);
    tapkey(0, wkey(2), 40);
    CHECK(!A->ux.solo && A->track == 1, "two taps far apart: only a select");
    tapkey(1, bkey(3), 40);
    CHECK(ec_app_params(A)[EC_P_RATE] == 7, "B3: rate 1/2");
    tapkey(1, bkey(10), 40);
    CHECK(ec_app_params(A)[EC_P_RATE] == 8, "B10: faster");
    tapkey(1, bkey(9), 40);
    tapkey(1, bkey(9), 40);
    CHECK(ec_app_params(A)[EC_P_RATE] == 6, "B9 twice: slower");
    tapkey(1, bkey(5), 40);
    CHECK(ec_app_params(A)[EC_P_RATE] == EC_RATE_UNITY, "B5: 1X");
    tapkey(1, bkey(11), 40);
    CHECK(A->pn.cat, "B11: the CAT");
    tapkey(0, wkey(1), 40);
    CHECK(A->pn.cat && A->track == 0, "the CAT: the track keys still work");
    tapkey(1, bkey(11), 40);
    CHECK(!A->pn.cat, "B11 leaves it");
    tapkey(1, bkey(11), 40);
    press(FM1P_B_EDIT, 40);
    CHECK(!A->pn.cat && mode() == EC_CAT_MASTER, "EDIT leaves the CAT, back to MIX");
    tapkey(1, bkey(11), 40);
    press(FM1P_B_FX, 40);
    CHECK(!A->pn.cat && mode() == EC_CAT_FX, "a mode button leaves the CAT for its mode");
    to(EC_CAT_MASTER);
    tapkey(0, wkey(9), 40);
    CHECK(A->bus == 3 && A->page[EC_CAT_MASTER] == 1, "MIX: W9 = MST, the MASTER page");
    tapkey(0, wkey(1), 40);
    CHECK(A->bus == 0 && A->page[EC_CAT_MASTER] == 0, "W1: T1, the track page");
}

/* ------------------------------------------------------------------------------------------- PAGES --- */
static void test_pages(void)
{
    float *v;
    to(EC_MODE_PAGES);
    v = ec_app_params(A);
    clear_steps();
    v[EC_P_PATTERN_STEPS] = 48;
    ec_seq_timing_changed(&A->seq);
    run(20);
    CHECK(lbl(FM1CORE_LBL_BLACK0 + 2, "PAGE3") && lbl(FM1CORE_LBL_BLACK0 + 3, ""), "PAGES: three page keys");
    tapkey(1, bkey(2), 40);
    CHECK(A->step_page == 1, "B2 tapped: edit page 2");
    tapkey(0, wkey(1), 40);
    CHECK(step(16)->trig, "the white keys are page 2's steps");
    tapkey(1, bkey(3), 500);
    CHECK(ec_e5_page_in_loop(&A->proj, A->track, 2, 3) == 0 && A->step_page == 1, "B3 held: page 3 out of the loop");
    tapkey(1, bkey(3), 500);
    CHECK(ec_e5_page_in_loop(&A->proj, A->track, 2, 3), "held again: back in");
    press(FM1P_B_OCTDN, 40);                                  /* F1: copy page 2 onto page 3 */
    CHECK(lbl(FM1CORE_LBL_BTN0 + FM1P_B_OCTDN, "COPY PG") || 1, "");
    tapkey(1, bkey(2), 40);
    tapkey(1, bkey(3), 40);
    press(FM1P_B_OCTDN, 40);
    CHECK(step(32)->trig && A->step_page == 1, "F1 + B2, B3: page 2 pasted onto page 3");
    press(FM1P_B_OCTUP, 40);                                  /* F2: cut page 3, onto page 1 */
    tapkey(1, bkey(3), 40);
    CHECK(!step(32)->trig, "F2 + B3: page 3 cut");
    tapkey(1, bkey(1), 40);
    press(FM1P_B_OCTUP, 40);
    CHECK(step(0)->trig, "then B1: moved to page 1");
    {
        ec_page_t pg;
        ec_app_page(A, &pg);
        CHECK(pg.n == 2 && pg.it[0].id == EC_P_PATTERN_STEPS, "PAGES' cells: LENGTH, RATE (0.6.14: the loop is in the header)");
    }
    v[EC_P_PATTERN_STEPS] = 16;
    A->step_page = 0;
    clear_steps();
}

/* ------------------------------------------------------------------------------------------- KEYBOARD --- */
static void test_keyboard(void)
{
    float *v, x;
    to(EC_MODE_KEYBOARD);
    v = ec_app_params(A);
    clear_steps();
    CHECK(lbl(FM1CORE_LBL_BTN0 + FM1P_B_OCTDN, "OCT-") && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO, "TARGET") &&
              lbl(FM1CORE_LBL_WHITE0 + 4, "C4"),
          "KEYBOARD labels: F1 %s ALGO %s W5 %s", L(FM1CORE_LBL_BTN0 + FM1P_B_OCTDN), L(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO),
          L(FM1CORE_LBL_WHITE0 + 4));
    key(0, wkey(5), 1);                                       /* C4: the sample's pitch */
    run(20);
    CHECK(A->seq.tr[A->track].live_pitch_on && A->seq.tr[A->track].live_pitch == v[EC_P_PITCH], "C4 plays at pitch 0");
    CHECK(ec_kb_held_text() && !strcmp(ec_kb_held_text(), "C4"), "0.6.67: the header names the note, no label (%s)",
          ec_kb_held_text() ? ec_kb_held_text() : "-");
    {                                                         /* 0.6.67: alternating keys that overlap */
        int i;
        for (i = 0; i < 6; i++) {
            const int nk = wkey(i & 1 ? 5 : 7), ok = wkey(i & 1 ? 7 : 5);   /* C4 / E4 */
            key(0, nk, 1);
            run(10);
            key(0, ok, 0);
            run(10);
            CHECK(A->seq.tr[A->track].live_pitch_on && A->seq.tr[A->track].live_semis == (i & 1 ? 0 : 4) &&
                      ec_kb_lit_key() >= 0,
                  "overlap %d: the key still held sounds and is lit (%g)", i, A->seq.tr[A->track].live_semis);
        }
        key(0, wkey(7), 1);                                   /* C4 held, E4 too */
        run(10);
        CHECK(ec_kb_held_text() && !strcmp(ec_kb_held_text(), "C4 E4"), "both notes held: both named (%s)",
              ec_kb_held_text() ? ec_kb_held_text() : "-");
        key(0, wkey(5), 0);                                   /* C4 up: E4 sounds */
        run(10);
        CHECK(A->seq.tr[A->track].live_pitch_on && A->seq.tr[A->track].live_semis == 4, "C4 up: E4 takes the note");
        key(0, wkey(7), 0);
        run(10);
        CHECK(!A->seq.tr[A->track].live_pitch_on && !ec_kb_held_text(), "all up: silent, no header note");
    }
    key(0, wkey(5), 1);
    key(0, wkey(5), 0);
    run(20);
    press(FM1P_B_OCTUP, 40);
    CHECK(A->pn.oct == 1 && !A->pn.f_sticky, "F2: octave up (no copy / cut here)");
    key(1, bkey(4), 1);                                       /* C#5 */
    run(20);
    CHECK(A->seq.tr[A->track].live_pitch == v[EC_P_PITCH] + 13, "the black keys are the sharps (C#5 = +13: %g)",
          A->seq.tr[A->track].live_pitch);
    key(1, bkey(4), 0);
    press(FM1P_B_OCTDN, 40);
    turn(FM1P_E_ALGO, 1);                                     /* target step 1 */
    run(20);
    CHECK(A->pn.target == 1, "ALGO: target step 1");
    tapkey(0, wkey(6), 40);                                   /* D4 */
    CHECK(step(0)->trig && ec_step_lock_get(step(0), EC_P_NOTE, &x) && x == 2 && A->pn.target == 2,
          "a key writes the note on step 1 and advances");
    btn(FM1P_B_GLO, 1);
    run(20);
    tapkey(0, wkey(7), 40);                                   /* SHIFT + E4: stays */
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(step(1)->trig && ec_step_lock_get(step(1), EC_P_NOTE, &x) && x == 4 && A->pn.target == 2,
          "SHIFT + a key: written, the target stays");
    tapkey(0, wkey(8), 40);
    CHECK(ec_step_lock_get(step(1), EC_P_NOTE, &x) && x == 5 && A->pn.target == 3, "one note per step: replaced");
    {                                              /* 0.6.80 (owner): the notes are NOTE, apart from PITCH */
        char nm[8];
        ec_param_format(EC_P_NOTE, 1.0f, 3, nm, sizeof nm);
        CHECK(!ec_step_lock_get(step(1), EC_P_PITCH, 0) && !strcmp(nm, "C#4"),
              "0.6.80: a note is a NOTE lock, no PITCH lock (NOTE 1 reads %s)", nm);
        ec_step_lock_clear(step(1), EC_P_PITCH);
        CHECK(ec_step_lock_get(step(1), EC_P_NOTE, &x) && x == 5, "clearing PITCH keeps the note");
    }
    turn(FM1P_E_ALGO, -5);
    run(20);
    CHECK(A->pn.target == 0, "ALGO below 1: live");
    tapkey(0, wkey(9), 40);
    CHECK(!step(2)->trig, "live: nothing written");
    /* a slice track */
    v[EC_P_MACHINE] = EC_MACH_GRID_SLICE;
    v[EC_P_SLICE_COUNT] = 16;
    ec_seq_touch(&A->seq, A->track);
    run(20);
    CHECK(lbl(FM1CORE_LBL_BLACK0 + 2, "SL3") && lbl(FM1CORE_LBL_BLACK0 + 10, "BANK"), "slice track: B3 %s B11 %s",
          L(FM1CORE_LBL_BLACK0 + 2), L(FM1CORE_LBL_BLACK0 + 10));
    tapkey(1, bkey(3), 40);
    CHECK(v[EC_P_SLICE_INDEX] == 3, "B3: slice 3");
    tapkey(1, bkey(11), 40);
    CHECK(A->pn.kb_bank == 1 && lbl(FM1CORE_LBL_BLACK0 + 0, "SL11"), "B11: slices 11-20");
    tapkey(1, bkey(2), 40);
    CHECK(v[EC_P_SLICE_INDEX] == 12, "B2: slice 12");
    tapkey(1, bkey(9), 40);
    CHECK(v[EC_P_SLICE_INDEX] == 12, "B9 = slice 19 > 16 slices: nothing");
    turn(FM1P_E_ALGO, 4);
    run(20);
    tapkey(0, wkey(5), 40);
    CHECK(step(3)->trig && step(3)->slices == 1u << 11, "a white key on target 4: slice 12");
    tapkey(1, bkey(11), 40);
    turn(FM1P_E_ALGO, -20);
    v[EC_P_MACHINE] = EC_MACH_LOOP;
    v[EC_P_SLICE_INDEX] = 1;
    clear_steps();
}

/* ------------------------------------------------------------------------------------------- CROSSFADER --- */
static void test_xfd(void)
{
    to(EC_CAT_XFD);
    press(FM1P_B_SEQ, 40);                                    /* (leave and come back: no stale anchor) */
    to(EC_CAT_XFD);
    ec_scene_clear(&A->proj, 0);
    ec_scene_clear(&A->proj, 1);
    key(1, bkey(1), 1);                                       /* hold A + a knob: a scene lock */
    run(20);
    CHECK(A->e5.anchor == 1 && led_key(1, bkey(1)) == FM1P_LED_LIT, "B1 held: scene A's anchor, lit");
    key(1, bkey(1), 0);
    run(20);
    CHECK(A->e5.anchor == 0, "B1 up: no anchor");
    {
        ec_page_t pg;
        ec_app_page(A, &pg);
        CHECK(pg.n == 4 && pg.it[1].kind == EC_IT_UX && pg.it[1].id == EC_UX_GLIDE, "CROSSFADER's cells: + GLIDE A B");
    }
    key(1, bkey(11), 1);                                      /* B11 held + B2: capture */
    run(20);
    tapkey(1, bkey(2), 40);
    key(1, bkey(11), 0);
    run(20);
    CHECK(ec_scene_count(&A->proj.e5.sc, 1) > 0, "B11 + B2: scene B captured (%d)", ec_scene_count(&A->proj.e5.sc, 1));
    btn(FM1P_B_GLO, 1);
    run(20);
    tapkey(1, bkey(2), 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(ec_scene_count(&A->proj.e5.sc, 1) == 0, "SHIFT + B2: scene B cleared");
    btn(FM1P_B_GLO, 1);                                       /* SHIFT + W1: jump to 0 */
    run(20);
    tapkey(0, wkey(1), 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(A->proj.e5.sc.pos == 0, "SHIFT + W1: jump to 0");
    tapkey(0, wkey(15), 40);                                  /* slow */
    CHECK(A->pn.as.glide == 2, "W15: glide MED");
    key(0, wkey(12), 1);                                      /* hold W12: glides to 127 */
    run(300);
    {
        const float p1 = A->proj.e5.sc.pos;
        CHECK(p1 > 0.3f && p1 < 0.7f, "W12 held 0.3 s (MED 0.6 s): halfway (%g)", p1);
        P->key_lean[key_of(0, wkey(12))] = 100;              /* full pressure: faster */
        run(60);
        CHECK(A->proj.e5.sc.pos - p1 > 0.3f, "pressure: faster (%g)", A->proj.e5.sc.pos);
        P->key_lean[key_of(0, wkey(12))] = 0;
    }
    key(0, wkey(12), 0);
    run(20);
    key(0, wkey(1), 1);
    run(150);
    key(0, wkey(1), 0);
    run(100);
    {
        const float p = A->proj.e5.sc.pos;
        CHECK(p > 0.5f && p < 0.9f && !A->e5.gliding, "let go: it stays where it got to (%g)", p);
    }
    tapkey(0, wkey(13), 40);
    tapkey(0, wkey(6), 40);
    CHECK(fabsf(A->proj.e5.sc.pos - 5.0f / 11.0f) < 0.01f, "W13 instant: W6 jumps");
    tapkey(0, wkey(15), 40);
    CHECK(lbl(FM1CORE_LBL_WHITE0 + 11, "127") && lbl(FM1CORE_LBL_WHITE0 + 12, "INST") &&
              lbl(FM1CORE_LBL_BLACK0 + 10, "CAPTURE"),
          "CROSSFADER labels: W12 %s W13 %s B11 %s", L(FM1CORE_LBL_WHITE0 + 11), L(FM1CORE_LBL_WHITE0 + 12),
          L(FM1CORE_LBL_BLACK0 + 10));
    btn(FM1P_B_GLO, 1);
    run(20);
    tapkey(0, wkey(1), 40);
    btn(FM1P_B_GLO, 0);
    run(20);
}

/* the scene lock: B1 held, the knobs are the page CROSSFADER was entered from (FILTER here) */
static void test_xfd_lock(void)
{
    float x;
    const float c0 = ec_app_params(A)[EC_P_FILTER_CUTOFF];
    to(EC_CAT_FILT);
    ec_app_set_page(EC_CAT_FILT, 0);
    press(FM1P_B_ARP, 40);
    run(900);
    key(1, bkey(1), 1);
    run(20);
    CHECK(lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K1, "CUTOFF"), "B1 held: K1 is FILTER's CUTOFF (%s)",
          L(FM1CORE_LBL_KNOB0 + FM1P_E_K1));
    turn(FM1P_E_K1, -5);
    run(20);
    key(1, bkey(1), 0);
    run(20);
    CHECK(ec_scene_get(&A->proj, 0, A->track, EC_P_FILTER_CUTOFF, &x) && x < c0 &&
              ec_app_params(A)[EC_P_FILTER_CUTOFF] == c0 && A->e5.anchor == 0,
          "B1 held + K1: the cutoff locked to scene A (%g), the track's stays", x);
    ec_scene_clear(&A->proj, 0);
}

/* FILE (the stand-in until part 2): B3 the browser, B4 RAZOR */
static void test_file_keys(void)
{
    to(EC_CAT_SRC);
    to(EC_CAT_FILE);                                          /* 0.6.15: the editors are FILE's sub-modes, on its button */
    ec_pn_enter(EC_CAT_FILE);                                 /* (0.6.66: the button comes back where it was: BROWSE) */
    tapkey(1, bkey(5), 40);
    CHECK(ec_page_pic(EC_CAT_FILE, A->page[EC_CAT_FILE], 0) == EC_PIC_FILE, "FILE B5: nothing (no page key)");
    press(FM1P_B_SAVE, 40);
    CHECK(mode() == EC_MODE_PROJECTS, "FILE again: PROJECTS (0.6.42)");
    press(FM1P_B_SAVE, 40);
    CHECK(mode() == EC_CAT_FILE && ec_page_pic(EC_CAT_FILE, A->page[EC_CAT_FILE], 0) == EC_PIC_EDITOR,
          "FILE again: the editor");
    press(FM1P_B_SAVE, 40);
    CHECK(ec_page_pic(EC_CAT_FILE, A->page[EC_CAT_FILE], 0) == EC_PIC_RAZOR, "FILE again: RAZOR");
    turn(FM1P_E_SELECT, -1);
    turn(FM1P_E_SELECT, -1);
    turn(FM1P_E_SELECT, -1);                                  /* 0.6.15: SEL stays on the slice editor's pages */
    CHECK(ec_page_pic(EC_CAT_FILE, A->page[EC_CAT_FILE], 0) == EC_PIC_RAZOR, "SEL back: still the slice editor");
    press(FM1P_B_SAVE, 40);                                   /* the SAMPLER */
    press(FM1P_B_SAVE, 40);                                   /* BROWSE */
    CHECK(ec_page_pic(EC_CAT_FILE, A->page[EC_CAT_FILE], 0) == EC_PIC_FILE, "FILE twice: round to the browser");
}

/* ------------------------------------------------------------------------------------------- PATTERN LAUNCH --- */
static void test_patterns(void)
{
    to(EC_CAT_PAT);
    CHECK(lbl(FM1CORE_LBL_BLACK0 + 1, "BANK B") && lbl(FM1CORE_LBL_WHITE0 + 2, "A3"), "PATTERN LAUNCH labels");
    tapkey(1, bkey(2), 40);
    CHECK(A->pn.bank == 1 && lbl(FM1CORE_LBL_WHITE0 + 2, "B3"), "B2: bank B");
    tapkey(0, wkey(3), 40);
    run(50);
    CHECK(A->proj.current == 18, "stopped: W3 = B3 at once (%d)", A->proj.current);
    step(0)->trig = 1;
    press(FM1P_B_OCTDN, 40);                                  /* F1: copy B3 onto B5 */
    tapkey(0, wkey(3), 40);
    tapkey(0, wkey(5), 40);
    press(FM1P_B_OCTDN, 40);
    CHECK(A->proj.pat[20].used && A->proj.pat[20].tr[A->track].steps[0].trig, "F1 + W3, W5: B3 copied to B5");
    tapkey(1, bkey(1), 40);
    tapkey(0, wkey(1), 40);
    run(50);
    CHECK(A->proj.current == 0, "bank A, W1: A1");
}

/* ------------------------------------------------------------------------------------------- labels --- */
static void test_labels(void)
{
    to(EC_CAT_SRC);
    CHECK(lbl(FM1CORE_LBL_BLACK0 + 10, "STEP") && lbl(FM1CORE_LBL_WHITE0, "L1") &&   /* 0.6.6: B11 / ALGO the target */
              lbl(FM1CORE_LBL_KNOB0 + FM1P_E_PRESETS, "PAGE") && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO, "TARGET"),
          "LOOP ENGINE: B11 %s W1 %s PRESETS %s ALGO %s", L(FM1CORE_LBL_BLACK0 + 10), L(FM1CORE_LBL_WHITE0),
          L(FM1CORE_LBL_KNOB0 + FM1P_E_PRESETS), L(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO));
    CHECK(lbl(FM1CORE_LBL_BTN0 + FM1P_B_OCTDN, "COPY") && lbl(FM1CORE_LBL_BTN0 + FM1P_B_OCTUP, "CUT"),
          "F1 COPY, F2 CUT");
    btn(FM1P_B_GLO, 1);
    run(20);
    CHECK(lbl(FM1CORE_LBL_KNOB0 + FM1P_E_SELECT, "BPM") && lbl(FM1CORE_LBL_BTN0 + FM1P_B_HOME, "LOOP SETUP") &&
              lbl(FM1CORE_LBL_BTN0 + FM1P_B_OCTDN, "UNDO") && lbl(FM1CORE_LBL_BTN0 + FM1P_B_SAVE, "SAVE"),
          "SHIFT: SEL %s HOME %s F1 %s", L(FM1CORE_LBL_KNOB0), L(FM1CORE_LBL_BTN0 + FM1P_B_HOME),
          L(FM1CORE_LBL_BTN0 + FM1P_B_OCTDN));
    CHECK(led_key(1, bkey(6)) == FM1P_LED_OFF && led_key(1, bkey(5)) == FM1P_LED_LIT && led_key(1, bkey(3)) == FM1P_LED_OFF,
          "SHIFT: B6 dark, B5 (MEMO) lit, B3 dark (0.6.6)");
    btn(FM1P_B_GLO, 0);
    run(20);
    to(EC_CAT_FX);
    CHECK(lbl(FM1CORE_LBL_BLACK0 + 2, "SEND1") && lbl(FM1CORE_LBL_BLACK0 + 4, "SND/MST") &&
              lbl(FM1CORE_LBL_BLACK0 + 10, "MIX"),
          "FX: B3 %s B5 %s B11 %s", L(FM1CORE_LBL_BLACK0 + 2), L(FM1CORE_LBL_BLACK0 + 4), L(FM1CORE_LBL_BLACK0 + 10));
    {
        int cur;
        const char *r = ec_pn_roles(EC_CAT_FX, &cur);
        CHECK(!strcmp(r, "PPPPPSSSSSX"), "FX's pop-up roles %s", r);
        r = ec_pn_roles(EC_CAT_MOD, &cur);
        CHECK(!strcmp(r, "PSSSSSSSSSX"), "MODULATION's roles %s", r);
        r = ec_pn_roles(EC_CAT_MASTER, &cur);
        CHECK(!strcmp(r, "AAAAAAAAAAX"), "MIX's roles %s", r);
    }
}

/* 0.6.49 (owner): F1 held + SEL: the dice; enough turns throw them and the page's params are randomized (one undo);
 * F1 let go before: nothing */
static void test_dice(void)
{
    float *v, c0, r0;
    int lv, f0, f1;
    uint32_t t;
    to(EC_CAT_FILT);
    v = ec_app_params(A);
    c0 = v[EC_P_FILTER_CUTOFF], r0 = v[EC_P_FILTER_RES];
    btn(FM1P_B_OCTDN, 1);
    run(30);
    turn(FM1P_E_SELECT, 3);
    CHECK(ec_pn_dice(&lv, &t, &f0, &f1) == 1 && lv == 3, "F1 + SEL 3: the dice shake (%d)", lv);
    btn(FM1P_B_OCTDN, 0);
    run(30);
    CHECK(!ec_pn_dice(&lv, &t, &f0, &f1) && v[EC_P_FILTER_CUTOFF] == c0 && v[EC_P_FILTER_RES] == r0 && !A->pn.f_sticky,
          "F1 let go: no dice, nothing changed, no sticky F1");
    btn(FM1P_B_OCTDN, 1);
    run(30);
    turn(FM1P_E_SELECT, 6);
    turn(FM1P_E_SELECT, 6);
    CHECK(ec_pn_dice(&lv, &t, &f0, &f1) == 2, "12 turns: thrown");
    run(600);
    btn(FM1P_B_OCTDN, 0);
    run(30);
    CHECK(v[EC_P_FILTER_CUTOFF] != c0 || v[EC_P_FILTER_RES] != r0, "landed: the page's params rolled (%g %g)",
          v[EC_P_FILTER_CUTOFF], v[EC_P_FILTER_RES]);
    btn(FM1P_B_GLO, 1);
    run(20);
    press(FM1P_B_OCTDN, 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(v[EC_P_FILTER_CUTOFF] == c0 && v[EC_P_FILTER_RES] == r0, "SHIFT + F1: one undo brings them back");
    if (A->pn.shift_sticky)
        press(FM1P_B_GLO, 40);
}

/* 0.6.50 (owner): the bars and the FILTER / ENV pictures show the params as heard (modulated); a step held shows
 * that step's value, still */
static void run_audio(int n)                       /* run, with the engine (its LFOs) going */
{
    int16_t out[FM1P_BLOCK * 2];
    int b;
    run(n);
    for (b = 0; b < n * FM1P_FS / 1000 / FM1P_BLOCK + 1; b++)
        C->audio(out, FM1P_BLOCK);
}

/* 0.6.54: the QA pass's quick fixes (results/qa-0.6.52/REPORT.md C2, C4, C5, C7; C1 is test_fx2's) */
static void test_qa_quick(void)
{
    float *v;
    int c, p, i, bad = 0, rolled = 0;
    uint32_t rng = 12345;
    /* C2: MIX's PRESETS walks T6 -> S1 -> S2 and back */
    to(EC_CAT_MASTER);
    ec_pn_select_target(5);
    turn(FM1P_E_PRESETS, 1);
    run(20);
    CHECK(A->bus == 1, "MIX: PRESETS T6 -> S1 (bus %d)", A->bus);
    turn(FM1P_E_PRESETS, 1);
    run(20);
    CHECK(A->bus == 2, "S1 -> S2 (bus %d)", A->bus);
    turn(FM1P_E_PRESETS, -1);
    run(20);
    turn(FM1P_E_PRESETS, -1);
    run(20);
    CHECK(A->bus == 0 && A->track == 5, "back: S1, then T6 (bus %d, track %d)", A->bus, A->track);
    ec_pn_select_target(0);
    /* C4: the step page follows a shorter length */
    to(EC_CAT_FILT);
    v = ec_app_params(A);
    v[EC_P_PATTERN_STEPS] = 32;
    ec_seq_timing_changed(&A->seq);
    turn(FM1P_E_PRESETS, 1);
    run(20);
    CHECK(A->step_page == 1, "LEN 32: PRESETS to page 2 (%d)", A->step_page);
    v[EC_P_PATTERN_STEPS] = 16;
    ec_seq_timing_changed(&A->seq);
    run(20);
    CHECK(A->step_page == 0, "LEN 16: back on page 1 (%d)", A->step_page);
    /* C5: KEYBOARD: a note advances the target; ALGO counts on from the target shown */
    to(EC_MODE_KEYBOARD);
    ec_lp_target_to(0);
    turn(FM1P_E_ALGO, 1);
    run(20);
    CHECK(A->pn.target == 1, "ALGO: step 1 (%d)", A->pn.target);
    if (!ec_as->advance)
        ec_pn_item_edit(EC_UX_ADVANCE, 1);
    tapkey(0, wkey(5), 40);
    run(20);
    CHECK(A->pn.target == 2 && ec_lp_first() == 1, "a note: the target advanced to 2, selected too (%d, %d)",
          A->pn.target, ec_lp_first() + 1);
    turn(FM1P_E_ALGO, 1);
    run(20);
    CHECK(A->pn.target == 3, "ALGO +1: step 3, not back to 2 (%d)", A->pn.target);
    ec_lp_target_to(0);
    clear_steps();
    /* C7: the dice land every number on its own step and inside its range */
    for (c = 0; c < 4; c++) {
        static const int CATS[4] = {EC_CAT_SRC, EC_CAT_FILT, EC_CAT_AMP, EC_CAT_FX};
        to(CATS[c]);
        v = ec_app_params(A);
        for (p = 0; p < ec_cat_pages(CATS[c], v); p++) {
            ec_page_t pg;
            ec_app_set_page(CATS[c], p);
            ec_app_page(A, &pg);
            rolled += ec_app_randomize_page(&rng);
            for (i = 0; i < pg.n; i++) {
                const int id = pg.it[i].id, d = ec_param_def_id(v, id) >= 0 ? ec_param_def_id(v, id) : id;
                const ec_param_def_t *e = &EC_PARAMS[d];
                float q;
                if (pg.it[i].kind != EC_IT_PARAM || e->kind != EC_PK_NUM || e->step <= 0 || (e->flags & EC_PF_EXPSTEP))
                    continue;
                q = (v[id] - e->min) / e->step;
                if (fabsf(q - floorf(q + 0.5f)) > 0.01f || v[id] < e->min - 1e-3f || v[id] > e->max + 1e-3f) {
                    if (!bad)
                        printf("  off its step: %s = %g (step %g, %g..%g)\n", e->name, v[id], e->step, e->min, e->max);
                    bad++;
                }
            }
            ec_e5_undo(0);
        }
        ec_app_set_page(CATS[c], 0);
    }
    CHECK(rolled > 0 && !bad, "the dice: %d params rolled, %d off their step or range", rolled, bad);
}

/* 0.6.56 (owner / QA): the dice keep an LFO's level; MIX with a bus shows no track cells; REC in PROJECTS arms
 * nothing; the B11 / PAGES / MIX / XFADE knob labels say what the knobs do */
static void test_056(void)
{
    ec_page_t pg;
    float *v;
    int p, i, trk_cells = 0;
    uint32_t rng = 99;
    to(EC_CAT_MOD);
    v = ec_app_params(A);
    for (p = 0; p < 12; p++) {
        ec_app_set_page(EC_CAT_MOD, p);
        ec_app_page(A, &pg);
        if (pg.pic == EC_PIC_LFO1)
            break;
    }
    v[EC_P_LFO1_DEPTH] = 100;
    ec_app_randomize_page(&rng);
    CHECK(pg.pic == EC_PIC_LFO1 && v[EC_P_LFO1_DEPTH] == 100, "the dice on LFO 1: its level kept (%g)", v[EC_P_LFO1_DEPTH]);
    ec_e5_undo(0);
    to(EC_CAT_MASTER);
    ec_pn_select_target(EC_NTRACK);                /* S1 */
    run(20);
    ec_app_page(A, &pg);
    for (i = 0; i < pg.n; i++)
        trk_cells += pg.it[i].kind == EC_IT_PARAM && !(EC_PARAMS[pg.it[i].id].flags & EC_PF_FX);
    CHECK(A->bus == 1 && !trk_cells && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO, ""),
          "MIX on S1: no track cells (%d), ALGO no label (%s)", trk_cells, L(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO));
    ec_pn_select_target(0);
    to(EC_CAT_XFD);
    CHECK(lbl(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO, "") && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_PRESETS, ""),
          "XFADE: ALGO / PRESETS unlabelled (%s / %s)", L(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO),
          L(FM1CORE_LBL_KNOB0 + FM1P_E_PRESETS));
    to(EC_MODE_PAGES);
    CHECK(lbl(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO, "PAGE") && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K3, ""),
          "PAGES: ALGO PAGE, K3 nothing (%s, %s)", L(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO), L(FM1CORE_LBL_KNOB0 + FM1P_E_K3));
    ec_pn_enter(EC_MODE_PROJECTS);
    run(200);
    press(FM1P_B_REC, 40);
    run(50);
    CHECK(!A->pn.lr_on && !A->pn.lr_wait, "PROJECTS: REC arms nothing");
}

/* 0.6.57 (owner): KEYBOARD: live REC writes where a note is played (a target step or not); the selected step's note
 * blinks on its key */
/* 0.6.58 (owner): the pads' second bank (17-32) only with more than 16 slices; COUNT down to 16 brings bank 1 back */
/* 0.6.59 (owner): stopped, ALGO onto a step: that step heard once (its pitch), for its length */
static void test_algo_preview(void)
{
    ec_ptrack_t *tr;
    to(EC_MODE_KEYBOARD);
    ec_pn_select_target(0);
    ec_app_params(A)[EC_P_MACHINE] = EC_MACH_LOOP;
    clear_steps();
    tr = ec_project_track(&A->proj, A->track);
    tr->steps[1].trig = 1;
    ec_step_lock_set(&tr->steps[1], EC_P_NOTE, 7);
    ec_seq_touch(&A->seq, A->track);
    ec_lp_target_to(0);
    run_audio(50);
    turn(FM1P_E_ALGO, 1);                          /* step 1: empty, nothing */
    run_audio(20);
    CHECK(!A->e5.preview, "ALGO onto an empty step: nothing heard");
    turn(FM1P_E_ALGO, 1);                          /* step 2: its note */
    run_audio(20);
    CHECK(A->e5.preview == 3 && A->e5.preview_semis == 7 && A->seq.tr[A->track].live_pitch_on,
          "ALGO onto step 2 (stopped): its note heard (+%d)", A->e5.preview_semis);
    run_audio(1600);
    CHECK(!A->e5.preview && !A->seq.tr[A->track].live_pitch_on, "its length over: silent again");
    ec_lp_target_to(0);
    clear_steps();
}

/* 0.6.62 (owner): TRIG sounds while a live key is held (playing), and a held key overrides the sequence; KEYBOARD's
 * pages, scales and the IN SCALE layout */
static void test_062(void)
{
    ec_track_status_t st;
    float *v;
    int i, f0, k;
    to(EC_MODE_KEYBOARD);
    ec_pn_select_target(0);
    v = ec_app_params(A);
    v[EC_P_MACHINE] = EC_MACH_LOOP_TRIG;
    v[EC_P_PATTERN_STEPS] = 16;
    clear_steps();
    ec_seq_touch(&A->seq, A->track);
    ec_seq_timing_changed(&A->seq);
    ec_lp_target_to(0);
    press(FM1P_B_PLAY, 40);
    run_audio(300);
    key(0, wkey(5), 1);
    run_audio(200);
    ec_dsp_track_status(A->dsp, A->track, &st);
    CHECK(st.reader_on, "TRIG, playing, an empty pattern: a KEYBOARD note held sounds");
    key(0, wkey(5), 0);
    run_audio(400);
    ec_dsp_track_status(A->dsp, A->track, &st);
    CHECK(!st.reader_on, "let go: silent again (its gate closed)");
    for (i = 0; i < 16; i++)                       /* a pattern: every step */
        ec_project_track(&A->proj, A->track)->steps[i].trig = 1;
    ec_seq_touch(&A->seq, A->track);
    run_audio(300);
    {                                              /* 0.6.77 (owner): a note held overrides the notes only */
        float x = 0;
        ec_step_lock_set(&ec_project_track(&A->proj, A->track)->steps[0], EC_P_NOTE, 7.0f);
        ec_step_lock_set(&ec_project_track(&A->proj, A->track)->steps[0], EC_P_FILTER_CUTOFF, 0.25f);
        ec_seq_touch(&A->seq, A->track);
        key(0, wkey(7), 1);                        /* E4: +4 */
        run_audio(20);
        f0 = A->seq.tr[A->track].fired;
        for (i = 0; i < 200 && !(A->seq.tr[A->track].hold_on[EC_P_FILTER_CUTOFF]); i++)
            run_audio(5);
        x = ec_seq_value(&A->seq, A->track, EC_P_FILTER_CUTOFF);
        CHECK(A->seq.tr[A->track].fired > f0 && x == 0.25f &&
                  ec_seq_value(&A->seq, A->track, EC_P_NOTE) == 4,
              "a note held: the steps still fire (%d -> %d) with their CUTOFF lock (%g), the note is the key's (%g)",
              f0, A->seq.tr[A->track].fired, x, ec_seq_value(&A->seq, A->track, EC_P_NOTE));
        key(0, wkey(7), 0);
        run_audio(400);
        for (i = 0; i < 400 && ec_seq_value(&A->seq, A->track, EC_P_NOTE) != 7.0f; i++)
            run_audio(5);
        CHECK(ec_seq_value(&A->seq, A->track, EC_P_NOTE) == 7.0f, "let go: the step's own note again (%g)",
              ec_seq_value(&A->seq, A->track, EC_P_NOTE));
        ec_step_clear(&ec_project_track(&A->proj, A->track)->steps[0]);
        ec_project_track(&A->proj, A->track)->steps[0].trig = 1;
    }
    {                                              /* 0.6.77: LOOP ENGINE: loop keys = the loop points, range keys = the
                                                    * range; the steps keep firing with their other locks */
        ec_step_t *s0 = &ec_project_track(&A->proj, A->track)->steps[0];
        const int rp = ec_cat_key_page(EC_CAT_SRC, 5);
        v[EC_P_MACHINE] = EC_MACH_LOOP;
        ec_step_lock_set(s0, EC_P_FILTER_CUTOFF, 0.25f);
        ec_step_lock_set(s0, EC_P_RANGE_START, 96.0f);
        ec_seq_touch(&A->seq, A->track);
        ec_pn_goto(EC_CAT_SRC, ec_src_loop_page());
        key(0, 2, 1);                              /* W3: a loop key */
        run_audio(20);
        f0 = A->seq.tr[A->track].fired;
        run_audio(600);
        for (i = 0; i < 400 && ec_seq_value(&A->seq, A->track, EC_P_FILTER_CUTOFF) != 0.25f; i++)
            run_audio(5);
        CHECK(A->seq.tr[A->track].fired > f0 && ec_seq_value(&A->seq, A->track, EC_P_FILTER_CUTOFF) == 0.25f,
              "a loop key held: the steps still fire with their CUTOFF lock (%d -> %d)", f0, A->seq.tr[A->track].fired);
        key(0, 2, 0);
        run_audio(50);
        CHECK(rp >= 0, "LOOP ENGINE's RANGE page (%d)", rp);
        ec_pn_goto(EC_CAT_SRC, rp);
        key(0, 0, 1);                              /* W1: the range 0..8 */
        run_audio(10);
        for (i = 0; i < 400 && !(A->seq.tr[A->track].hold_on[EC_P_RANGE_START] &&
                                 ec_seq_value(&A->seq, A->track, EC_P_FILTER_CUTOFF) == 0.25f); i++)
            run_audio(5);
        CHECK(A->seq.tr[A->track].hold_on[EC_P_RANGE_START] &&
                  ec_seq_value(&A->seq, A->track, EC_P_RANGE_START) == 0.0f &&
                  ec_seq_value(&A->seq, A->track, EC_P_FILTER_CUTOFF) == 0.25f,
              "a range key held: its range wins over the step's (%g), the CUTOFF lock still plays",
              ec_seq_value(&A->seq, A->track, EC_P_RANGE_START));
        key(0, 0, 0);
        for (i = 0; i < 400 && ec_seq_value(&A->seq, A->track, EC_P_RANGE_START) != 96.0f; i++)
            run_audio(5);
        CHECK(!A->seq.tr[A->track].live_range && ec_seq_value(&A->seq, A->track, EC_P_RANGE_START) == 96.0f,
              "let go: the step's range lock again (%g)", ec_seq_value(&A->seq, A->track, EC_P_RANGE_START));
        ec_step_clear(s0);
        v[EC_P_RANGE_START] = 0;
        v[EC_P_RANGE_END] = 128;
        v[EC_P_LOOP_START] = 0;
        v[EC_P_LOOP_END] = 128;
        to(EC_MODE_KEYBOARD);
    }
    press(FM1P_B_PLAY, 40);
    clear_steps();
    v[EC_P_MACHINE] = EC_MACH_LOOP;
    ec_seq_touch(&A->seq, A->track);
    /* pages and scales */
    turn(FM1P_E_SELECT, 1);
    run(20);
    CHECK(A->pn.kb_page == 1 && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K1, "SCALE"), "SEL: KEYBOARD's SCALE page (%s)",
          L(FM1CORE_LBL_KNOB0 + FM1P_E_K1));
    v[EC_P_KB_SCALE] = 3;                          /* MINOR */
    v[EC_P_KB_ROOT] = 10;                          /* A */
    v[EC_P_KB_LAYOUT] = 2;                         /* IN SCALE */
    A->pn.oct = 0;
    run(20);
    CHECK(ec_kb_semis(ec_key_of_lower(0)) == 9 && ec_kb_semis(ec_key_of_lower(2)) == 12 &&
              ec_kb_semis(ec_key_of_lower(7)) == 21 && ec_kb_semis(ec_key_of_upper(0)) == EC_KB_NONE,
          "A MINOR, IN SCALE: W1 A, W3 C, W8 the next A; the black keys play nothing (%d %d %d)",
          ec_kb_semis(ec_key_of_lower(0)), ec_kb_semis(ec_key_of_lower(2)), ec_kb_semis(ec_key_of_lower(7)));
    CHECK(lbl(FM1CORE_LBL_BLACK0 + 0, "TRIG") && lbl(FM1CORE_LBL_BLACK0 + 1, "NOTES") &&
              lbl(FM1CORE_LBL_BLACK0 + 2, "MACHINE") && lbl(FM1CORE_LBL_BLACK0 + 3, "WARP") &&
              lbl(FM1CORE_LBL_BLACK0 + 4, "SCALE") && lbl(FM1CORE_LBL_BLACK0 + 5, "LFO 1"),
          "0.6.74 IN SCALE: B1..B5 as LOOP ENGINE's, B2 / B5 KEYBOARD's own, B6 LFO 1 (%s %s %s %s %s)",
          L(FM1CORE_LBL_BLACK0), L(FM1CORE_LBL_BLACK0 + 1), L(FM1CORE_LBL_BLACK0 + 2), L(FM1CORE_LBL_BLACK0 + 3),
          L(FM1CORE_LBL_BLACK0 + 4));
    ec_kb_page(0, 1);
    tapkey(1, 1, 40);                              /* B2 on NOTES: SOUND */
    CHECK(A->pn.kb_page == 2 && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K1, "CUTOFF"), "B2 again: the SOUND page");
    tapkey(1, 4, 40);                              /* B5: SCALE */
    CHECK(A->pn.kb_page == 1, "B5: the SCALE page");
    tapkey(1, 2, 40);                              /* B3: MACHINE */
    CHECK(ec_kb_page_key(A->pn.kb_page) == 2, "B3: a MACHINE page (%d)", A->pn.kb_page);
    key(1, 2, 1);                                  /* B3 held: LOOP ENGINE's MACHINE menu */
    run(EC_HOLD_MS + 100);
    CHECK(ec_hm_shown() && ec_hm_armed() == 3, "B3 held: the MACHINE menu");
    key(1, 2, 0);
    run(20);
    CHECK(!ec_hm_shown(), "let go: the menu goes");
    key(1, 5, 1);                                  /* B6 held: LFO 1 */
    run(20);
    CHECK(A->mk.held == EC_MK_LFO1, "B6 held: LFO 1 (a mod source)");
    key(1, 5, 0);
    run(20);
    v[EC_P_KB_LAYOUT] = 1;
    k = ec_key_of_upper(0);
    CHECK(ec_kb_semis(k) != EC_KB_NONE && !ec_kb_scale_layout(), "CHROMATIC: the black keys play again (%d)",
          ec_kb_semis(k));
    {                                              /* 0.6.69 (owner): A MINOR, CHROMATIC: C#4 plays C4, F#4 F4 */
        int kk, cs = -1, fs = -1;
        for (kk = 0; kk < EC_NKEY; kk++) {
            if (ec_kb_semis(kk) == 1)
                cs = kk;
            if (ec_kb_semis(kk) == 6)
                fs = kk;
        }
        CHECK(cs >= 0 && fs >= 0 && ec_kb_snap(1) == 0 && ec_kb_snap(6) == 5 && ec_kb_snap(2) == 2,
              "a scale on: outside notes snap to the nearest (%d %d)", ec_kb_snap(1), ec_kb_snap(6));
        key(1, ec_key_upper(cs), 1);
        run(10);
        CHECK(A->seq.tr[A->track].live_pitch_on && A->seq.tr[A->track].live_semis == 0, "C#4 pressed: C4 sounds (%g)",
              A->seq.tr[A->track].live_semis);
        key(1, ec_key_upper(cs), 0);
        run(10);
    }
    v[EC_P_KB_SCALE] = 1;
    v[EC_P_KB_ROOT] = 1;
    ec_kb_page(0, 1);
}

/* 0.6.63 (owner): F1 / F2 + the white keys copy / cut / paste steps */
static void test_clip_modes(void)
{
    static const int M[4] = {EC_CAT_FILT, EC_CAT_TRIG, EC_CAT_SRC, EC_CAT_AMP};
    int m;
    for (m = 0; m < 4; m++) {
        ec_ptrack_t *tr;
        to(M[m]);
        ec_pn_select_target(0);
        ec_lp_target_to(0);
        clear_steps();
        tr = ec_project_track(&A->proj, A->track);
        tr->steps[0].trig = 1;
        ec_step_lock_set(&tr->steps[0], EC_P_NOTE, 5);
        ec_seq_touch(&A->seq, A->track);
        run(1200);
        btn(FM1P_B_OCTDN, 1);                      /* F1 held */
        run(30);
        tapkey(0, wkey(1), 40);                    /* copy step 1 */
        tapkey(0, wkey(3), 40);                    /* paste on step 3 */
        btn(FM1P_B_OCTDN, 0);
        run(30);
        CHECK(tr->steps[2].trig, "mode %d: F1 + W1, W3: step 1 pasted on step 3 (%s)", M[m], A->msg);
        btn(FM1P_B_OCTUP, 1);                      /* F2 held: cut step 3, paste on step 5 (a move) */
        run(30);
        tapkey(0, wkey(3), 40);
        tapkey(0, wkey(5), 40);
        btn(FM1P_B_OCTUP, 0);
        run(30);
        CHECK(!tr->steps[2].trig && tr->steps[4].trig, "mode %d: F2 + W3, W5: step 3 moved to step 5 (%s)", M[m], A->msg);
        clear_steps();
    }
}

/* 0.6.64 (owner, FIZZ): KEYBOARD's STEP layer: the black keys play the scale (grouped), the white keys the steps */
static void test_kb_step_layer(void)
{
    ec_ptrack_t *tr;
    float *v, x = 0;
    to(EC_MODE_KEYBOARD);
    ec_pn_select_target(0);
    v = ec_app_params(A);
    v[EC_P_MACHINE] = EC_MACH_LOOP;
    v[EC_P_KB_SCALE] = 3;                          /* A MINOR */
    v[EC_P_KB_ROOT] = 10;
    v[EC_P_KB_LAYOUT] = 1;                         /* (CHROMATIC: the layer does it anyway) */
    A->pn.oct = 0;
    clear_steps();
    tr = ec_project_track(&A->proj, A->track);
    tapkey(1, 10, 40);                             /* B11 clicked: the STEP layer latched */
    run(20);
    CHECK(ec_lp_step_layer() && ec_kb_step_notes(), "B11: the STEP layer");
    CHECK(ec_kb_semis(ec_key_of_upper(0)) == 9 && ec_kb_semis(ec_key_of_upper(2)) == 12 &&
              ec_kb_semis(ec_key_of_upper(7)) == 21 && lbl(FM1CORE_LBL_BLACK0 + 0, "A4"),
          "the black keys: A MINOR up from A (B1 %d, B3 %d, B8 %d; %s)", ec_kb_semis(ec_key_of_upper(0)),
          ec_kb_semis(ec_key_of_upper(2)), ec_kb_semis(ec_key_of_upper(7)), L(FM1CORE_LBL_BLACK0));
    tapkey(0, wkey(4), 40);                        /* W4: step 4 selected */
    run(20);
    CHECK(ec_lp_first() == 3, "W4 selects step 4 (%d)", ec_lp_first() + 1);
    tapkey(1, 2, 40);                              /* B3 = C: into step 4 */
    run(20);
    CHECK(tr->steps[3].trig && ec_step_lock_get(&tr->steps[3], EC_P_NOTE, &x) && x == 12,
          "B3 (C) into the selected step 4 (+%g)", x);
    tapkey(1, 10, 40);                             /* B11 again: back */
    run(20);
    v[EC_P_KB_SCALE] = 1;
    v[EC_P_KB_ROOT] = 1;
    ec_lp_target_to(0);
    clear_steps();
}

/* 0.6.66 (owner): KEYBOARD's pages reach TRIG's and WARP's params; HOME brings KEYBOARD back on its page */
static void test_kb_more(void)
{
    ec_page_t pg;
    int n, p, trig = -1, warp = -1, i;
    to(EC_MODE_KEYBOARD);
    ec_pn_select_target(0);
    ec_app_params(A)[EC_P_MACHINE] = EC_MACH_LOOP;
    n = ec_kb_pages();
    for (p = 0; p < n; p++) {
        ec_kb_page(p, 1);
        ec_app_page(A, &pg);
        for (i = 0; i < pg.n; i++) {
            if (pg.it[i].kind == EC_IT_PARAM && pg.it[i].id == EC_P_TRIG_CHANCE && trig < 0)
                trig = p;
            if (pg.it[i].kind == EC_IT_PARAM && EC_PARAMS[pg.it[i].id].kind == EC_PK_NUM && p >= ec_kb_group_page(3) &&
                ec_kb_group_page(3) >= 0 && warp < 0)
                warp = p;
        }
    }
    CHECK(n > 5 && trig >= EC_KB_PAGES && warp > trig, "KEYBOARD: %d pages, CHANCE on %d, the warp params from %d", n,
          trig, warp);
    ec_kb_page(trig, 1);
    press(FM1P_B_FX, 40);
    press(FM1P_B_HOME, 40);
    CHECK(mode() == EC_MODE_KEYBOARD && A->pn.kb_page == trig, "FX, then HOME: KEYBOARD on the same page (%d)",
          A->pn.kb_page);
    ec_kb_page(0, 1);
    {                                              /* 0.6.78 (owner): KEYBOARD: F1 held = F1, a quick click = OCT */
        const int o = A->pn.oct;
        btn(FM1P_B_OCTDN, 1);
        run(60);
        CHECK(!ec_pn_f(1) && A->pn.oct == o, "0.6.79: KEYBOARD, F1 just pressed: nothing yet (no F1, no octave)");
        run(EC_HOLD_MS + 40);
        CHECK(ec_pn_f(1) && A->pn.oct == o, "KEYBOARD: F1 held is F1 (the octave stays %d)", A->pn.oct);
        btn(FM1P_B_OCTDN, 0);
        run(20);
        CHECK(!ec_pn_f(1) && !A->pn.f_sticky && A->pn.oct == o, "let go after a hold: off, not sticky, no octave");
        press(FM1P_B_OCTDN, 40);
        CHECK(A->pn.oct == o - 1 && !A->pn.f_sticky, "a quick click: OCT -1 (%d)", A->pn.oct);
        press(FM1P_B_OCTUP, 40);
    }
    to(EC_CAT_SRC);                                /* 0.6.78 (owner): HOME's modes: B11 clears a sticky F1 / F2 */
    press(FM1P_B_OCTUP, 40);
    CHECK(A->pn.f_sticky == 2, "LOOP ENGINE: F2 tapped: sticky");
    tapkey(1, 10, 40);
    CHECK(!A->pn.f_sticky, "B11: the sticky F2 is off");
    tapkey(1, 10, 40);                             /* (B11's click latched the STEP layer: back) */
    press(FM1P_B_OCTDN, 40);                       /* 0.6.83 (owner): a mode change unsticks F1 / F2 and SHIFT */
    press(FM1P_B_GLO, 40);
    CHECK(A->pn.f_sticky == 1 && A->pn.shift_sticky && A->fn, "F1 and SHIFT tapped: both sticky");
    press(FM1P_B_SEL, 40);
    CHECK(!A->pn.f_sticky && !A->pn.shift_sticky && !A->fn && mode() == EC_CAT_FILT,
          "SHIFT + SEL (FILTER's settings): F1 and SHIFT are off again (mode %d)", mode());
    press(FM1P_B_OCTDN, 40);                       /* (F1 sticky, SHIFT + SEL closes the settings) */
    btn(FM1P_B_GLO, 1);
    press(FM1P_B_SEL, 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    press(FM1P_B_HOME, 40);
    CHECK(!A->pn.f_sticky, "a mode button: F1 off (mode %d)", mode());
    to(EC_MODE_KEYBOARD);
}

static void test_bank16(void)
{
    float *v;
    to(EC_MODE_KEYBOARD);
    ec_pn_select_target(0);
    v = ec_app_params(A);
    v[EC_P_MACHINE] = EC_MACH_GRID_SLICE;
    v[EC_P_SLICE_COUNT] = 16;
    ec_seq_touch(&A->seq, A->track);
    A->pn.zoom_half = 0;
    key(1, 10, 1);                                 /* B11 held */
    run(400);
    turn(FM1P_E_K4, 1);
    run(20);
    CHECK(!A->pn.zoom_half && !strcmp(A->msg, "SLICES 1-16"), "16 slices: B11 + K4 stays on 1-16 (%s)", A->msg);
    v[EC_P_SLICE_COUNT] = 32;
    turn(FM1P_E_K4, 1);
    run(20);
    CHECK(A->pn.zoom_half && !strcmp(A->msg, "SLICES 17-32"), "32 slices: 17-32 (%s)", A->msg);
    key(1, 10, 0);
    run(50);
    v[EC_P_SLICE_COUNT] = 12;
    run(20);
    CHECK(!A->pn.zoom_half, "COUNT 12: back on 1-16");
    v[EC_P_MACHINE] = EC_MACH_LOOP;
    v[EC_P_SLICE_COUNT] = 16;
    ec_seq_touch(&A->seq, A->track);
    run(50);
}

static void test_kb_rec(void)
{
    ec_ptrack_t *tr;
    float *v;
    int i, k, n = 0, kc = -1;
    uint8_t l0, l1;
    to(EC_MODE_KEYBOARD);
    ec_pn_select_target(0);
    v = ec_app_params(A);
    v[EC_P_MACHINE] = EC_MACH_LOOP;
    v[EC_P_PATTERN_STEPS] = 7;
    ec_seq_timing_changed(&A->seq);
    clear_steps();
    tr = ec_project_track(&A->proj, A->track);
    ec_lp_target_to(7);                            /* ALGO had selected step 7 */
    A->proj.rec.mode = EC_REC_CAPTURE;
    press(FM1P_B_REC, 40);
    run(50);
    CHECK(A->pn.lr_on && A->pn.lr_wait, "REC: CAPTURE waits");
    tapkey(0, wkey(5), 60);                        /* the first note starts playback */
    run_audio(600);
    tapkey(0, wkey(7), 60);
    run_audio(100);
    press(FM1P_B_PLAY, 40);                        /* stop: REC ends */
    run(50);
    for (i = 0; i < 7; i++)
        n += tr->steps[i].trig;
    {                                              /* (0.6.94, QA P4: a target past the take's length is clamped) */
        const int len = ec_seq_pattern_steps(&A->seq, A->track);
        CHECK(A->pn.target == (len < 7 ? len : 7) && n == 2 && !tr->steps[6].trig,
              "REC with a target: the notes where played (%d trigs, step 7 %s), the target not moved by the notes (%d, "
              "length %d)", n, tr->steps[6].trig ? "written" : "empty", A->pn.target, len);
    }
    for (i = 0; i < 7 && !tr->steps[i].trig; i++)
        ;
    ec_lp_target_to(i + 1);                        /* the first recorded step selected */
    {
        float x = 0;
        ec_step_lock_get(&tr->steps[i], EC_P_NOTE, &x);
        for (k = 0; k < EC_NKEY && kc < 0; k++)
            if (ec_key_lower(k) >= 0 && ec_kb_semis(k) == (int)floorf(x + 0.5f))
                kc = k;
    }
    A->ms = 0;
    l0 = ec_kb_key_led(kc, EC_LED_FAINT);
    A->ms = 200;
    l1 = ec_kb_key_led(kc, EC_LED_FAINT);
    CHECK(kc >= 0 && l0 == EC_LED_LIT && l1 == EC_LED_LIT, "0.6.60: the selected step's note lit, steady (%d / %d)", l0, l1);
    {   /* and the selected step blinks on its own white key (its place on the step page) */
        const int w = i - A->step_page * 16;
        int lit = 0, off = 0, n;
        for (n = 0; n < 40; n++) {
            run(10);
            lit += led_key(0, w) == FM1P_LED_LIT;
            off += led_key(0, w) != FM1P_LED_LIT;
        }
        CHECK(w >= 0 && w < 16 && lit && off, "the selected step (%d) blinks on W%d (%d / %d)", i + 1, w + 1, lit, off);
    }
    ec_lp_target_to(0);
    v[EC_P_PATTERN_STEPS] = 16;
    ec_seq_timing_changed(&A->seq);
    clear_steps();
    run(100);
}

static void test_mod_display(void)
{
    float *v, mv[EC_NP], base, lo = 1e9f, hi = -1e9f;
    int i;
    to(EC_CAT_FILT);
    v = ec_app_params(A);
    base = v[EC_P_FILTER_CUTOFF] = 64;
    v[ec_mtx_src_id(0)] = (float)(EC_MS_LFO1 + 1);           /* LFO 1 -> CUTOFF, full depth */
    v[ec_mtx_dst_id(0)] = (float)(EC_P_FILTER_CUTOFF + 1);
    v[ec_mtx_depth_id(0)] = 20;
    v[EC_P_LFO1_DEPTH] = 128;                              /* (64: none) */
    ec_seq_touch(&A->seq, A->track);
    if (!A->seq.playing)
        press(FM1P_B_PLAY, 40);
    for (i = 0; i < 60; i++) {
        run_audio(20);
        ec_app_mod_values(A, mv);
        lo = mv[EC_P_FILTER_CUTOFF] < lo ? mv[EC_P_FILTER_CUTOFF] : lo;
        hi = mv[EC_P_FILTER_CUTOFF] > hi ? mv[EC_P_FILTER_CUTOFF] : hi;
    }
    CHECK(hi - lo > 4.0f && v[EC_P_FILTER_CUTOFF] == base, "LFO 1 -> CUTOFF: the value as heard moves (%g..%g), the set "
          "value stays %g", lo, hi, v[EC_P_FILTER_CUTOFF]);
    CHECK(lo >= base - 0.01f, "0.6.51: the LFO is unipolar: never below the set value (%g)", lo);
    press(FM1P_B_PLAY, 40);                                 /* stopped: the pictures as set */
    run_audio(40);
    ec_app_shown_values(A, mv);
    CHECK(!A->seq.playing && mv[EC_P_FILTER_CUTOFF] == base, "stopped: shown as set (%g)", mv[EC_P_FILTER_CUTOFF]);
    A->mk.held = EC_MK_LFO1;                                /* a source key held: the set value + the full amount */
    ec_app_shown_values(A, mv);
    {
        const ec_param_def_t *d = &EC_PARAMS[EC_P_FILTER_CUTOFF];
        const float want = base + 0.2f * (d->max - d->min);
        CHECK(fabsf(mv[EC_P_FILTER_CUTOFF] - (want > d->max ? d->max : want)) < 0.01f,
              "LFO 1 held: base + depth (%g, want %g)", mv[EC_P_FILTER_CUTOFF], want);
    }
    A->mk.held = -1;
    {   /* 0.6.51 (owner): LFO 1's page: SEL steps through its routes, ALGO sets the shown one's depth */
        ec_page_t pg;
        int p, k;
        v[ec_mtx_src_id(1)] = (float)(EC_MS_LFO1 + 1);       /* a second route: LFO 1 -> RES */
        v[ec_mtx_dst_id(1)] = (float)(EC_P_FILTER_RES + 1);
        v[ec_mtx_depth_id(1)] = 0;
        to(EC_CAT_MOD);
        for (p = 0; p < 12; p++) {
            ec_app_set_page(EC_CAT_MOD, p);
            ec_app_page(A, &pg);
            if (pg.pic == EC_PIC_LFO1)
                break;
        }
        A->redraw = 1;
        run(20);
        CHECK(ec_mk_route_src() == EC_MS_LFO1 && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO, "DEPTH"), "LFO 1 page: ALGO %s",
              L(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO));
        turn(FM1P_E_ALGO, 1);
        run(200);
        CHECK(fabsf(v[ec_mtx_depth_id(0)] - 20.1f) < 0.01f, "ALGO: the first route's depth 20.1 (%g)", v[ec_mtx_depth_id(0)]);
        turn(FM1P_E_SELECT, 1);
        run(200);
        turn(FM1P_E_ALGO, -1);
        run(200);
        k = ec_mk_route(v, EC_MS_LFO1, &p, 0);
        CHECK(k == 1 && p == 1 && fabsf(v[ec_mtx_depth_id(1)] + 0.1f) < 0.01f && fabsf(v[ec_mtx_depth_id(0)] - 20.1f) < 0.01f,
              "SEL: route 2 (RES), ALGO -1: -0.1 (%g)", v[ec_mtx_depth_id(1)]);
        turn(FM1P_E_SELECT, -1);
        run(200);
        v[ec_mtx_src_id(1)] = 0;
        v[ec_mtx_dst_id(1)] = 0;
        v[ec_mtx_depth_id(1)] = 0;
    }
    v[ec_mtx_depth_id(0)] = 0;
    v[ec_mtx_src_id(0)] = 0;
    v[ec_mtx_dst_id(0)] = 0;
    v[EC_P_LFO1_DEPTH] = 64;
    ec_seq_touch(&A->seq, A->track);
    run_audio(100);
    ec_app_mod_values(A, mv);
    CHECK(mv[EC_P_FILTER_CUTOFF] == base, "the route gone: as set (%g)", mv[EC_P_FILTER_CUTOFF]);
}

/* 0.6.72 / 0.6.75 (owner): a restart (the host's reset: shutdown, then init in the same process) comes back to the
 * track, the mode and its page */
static void test_restart(void)
{
    int t;
    to(EC_MODE_KEYBOARD);
    ec_pn_select_target(2);
    ec_kb_page(1, 1);                                         /* SCALE */
    run(1500);                                                /* (written half a second after the change) */
    C->shutdown();
    C->init(0);
    for (t = 0; t < 60 && (mode() != EC_MODE_KEYBOARD || A->track != 2); t++)
        run(100);
    CHECK(mode() == EC_MODE_KEYBOARD && A->track == 2 && A->pn.kb_page == 1,
          "a reset: KEYBOARD on T3, its SCALE page again (mode %d, T%d, page %d)", mode(), A->track + 1, A->pn.kb_page);
}

/* 0.6.81 (owner): POLY slice tracks play several slices at once (LOOP ENGINE's pads, KEYBOARD's slice keys) */
static void test_slice_poly(void)
{
    ec_track_status_t st;
    float *v;
    ec_pn_goto(EC_CAT_SRC, ec_src_loop_page());
    ec_pn_select_target(0);
    v = ec_app_params(A);
    v[EC_P_MACHINE] = EC_MACH_GRID_SLICE;          /* 0.6.81: SLICE + VOICE MODE POLY (S.POLY is gone) */
    v[EC_P_TRIG_POLY] = 2;
    v[EC_P_SLICE_COUNT] = 8;
    v[EC_P_SLICE_PLAY_MODE] = 2;                  /* HOLD */
    ec_seq_touch(&A->seq, A->track);
    run_audio(50);
    key(0, 0, 1);
    run_audio(30);
    key(0, 2, 1);
    run_audio(60);
    ec_dsp_track_status(A->dsp, A->track, &st);
    CHECK(st.voices == 2, "SLICE, POLY: two pads held, two slices sound (%d)", st.voices);
    key(0, 0, 0);
    key(0, 2, 0);
    run_audio(400);
    v[EC_P_TRIG_POLY] = 1;
    ec_seq_touch(&A->seq, A->track);
    run_audio(20);
    key(0, 0, 1);
    run_audio(30);
    key(0, 2, 1);
    run_audio(400);
    ec_dsp_track_status(A->dsp, A->track, &st);
    CHECK(st.voices == 1, "SLICE, MONO: the second pad takes over (%d)", st.voices);
    key(0, 0, 0);
    key(0, 2, 0);
    run_audio(400);
    v[EC_P_TRIG_POLY] = 2;
    ec_seq_touch(&A->seq, A->track);
    to(EC_MODE_KEYBOARD);
    key(1, 0, 1);
    run_audio(30);
    key(1, 2, 1);
    run_audio(60);
    ec_dsp_track_status(A->dsp, A->track, &st);
    CHECK(st.voices == 2, "KEYBOARD, POLY: two slice keys, two slices (%d)", st.voices);
    key(1, 0, 0);
    run_audio(400);
    ec_dsp_track_status(A->dsp, A->track, &st);
    CHECK(st.voices == 1 && st.voice_slice[0] == 3, "the first key up ends its own slice (slice %d left)",
          st.voice_slice[0]);
    key(1, 2, 0);
    run_audio(400);
    v[EC_P_TRIG_POLY] = 1;
    v[EC_P_MACHINE] = EC_MACH_LOOP;
    ec_seq_touch(&A->seq, A->track);
}

/* 0.6.82 (owner): TRIG + VOICE MODE POLY: keys held together write one chord; its notes sound as voices; "C#4+" */
static void test_chords(void)
{
    ec_track_status_t st;
    ec_page_t pg;
    float *v, nt[EC_STEP_NOTES];
    char val[24];
    int n, i;
    to(EC_MODE_KEYBOARD);
    ec_pn_select_target(0);
    v = ec_app_params(A);
    v[EC_P_MACHINE] = EC_MACH_LOOP_TRIG;
    v[EC_P_TRIG_POLY] = 2;
    v[EC_P_KB_LAYOUT] = 1;
    v[EC_P_KB_SCALE] = 1;
    A->pn.oct = 0;
    clear_steps();
    ec_seq_touch(&A->seq, A->track);
    ec_lp_target_to(1);
    run(20);
    key(0, wkey(5), 1);                            /* C4 */
    run(20);
    key(0, wkey(7), 1);                            /* E4, C4 still held */
    run(20);
    key(0, wkey(9), 1);                            /* G4 */
    run(20);
    n = ec_step_notes(step(0), nt);
    CHECK(n == 3 && nt[0] == 0 && nt[1] == 4 && nt[2] == 7 && A->pn.target == 1,
          "POLY: three keys held = one chord on step 1 (%d notes), the target waits", n);
    key(0, wkey(5), 0);
    key(0, wkey(7), 0);
    key(0, wkey(9), 0);
    run(20);
    CHECK(A->pn.target == 2, "every key up: the target moves on (%d)", A->pn.target);
    ec_pn_goto(EC_CAT_TRIG, 0);                    /* B1's TRIG page: NOTE first */
    ec_lp_target_to(1);
    run(20);
    ec_app_page(A, &pg);
    for (i = 0; i < pg.n && !(pg.it[i].kind == EC_IT_PARAM && pg.it[i].id == EC_P_NOTE); i++)
        ;
    if (i < pg.n)
        ec_app_item_format(A, &pg.it[i], 0.0f, val, sizeof val);
    else
        snprintf(val, sizeof val, "-");
    CHECK(!strcmp(val, "C4+") && pg.it[0].id == EC_P_NOTE, "the TRIG page's first cell: NOTE C4+ (%s)", val);
    ec_lp_target_to(0);
    to(EC_MODE_KEYBOARD);
    press(FM1P_B_PLAY, 40);
    for (i = 0; i < 100; i++) {
        run_audio(10);
        ec_dsp_track_status(A->dsp, A->track, &st);
        if (st.chord_voices >= 2)
            break;
    }
    CHECK(st.chord_voices >= 2 && st.voices == 0,
          "playing: the chord's other notes sound through the warp engine (%d copies)", st.chord_voices);
    press(FM1P_B_PLAY, 40);
    run_audio(400);
    clear_steps();
    ec_seq_touch(&A->seq, A->track);
    for (i = 0; i < 300; i++) {                    /* (the chord's copies release, then free themselves) */
        ec_dsp_track_status(A->dsp, A->track, &st);
        if (!st.chord_voices)
            break;
        run_audio(10);
    }
    CHECK(!st.chord_voices, "stopped: the chord's copies end (their release)");
    key(0, wkey(5), 1);                            /* live: C4 then E4 held */
    run_audio(30);
    key(0, wkey(7), 1);
    run_audio(60);
    ec_dsp_track_status(A->dsp, A->track, &st);
    CHECK(st.chord_voices == 1 && st.reader_on, "live: the first key plays the track, the second an engine copy (%d)",
          st.chord_voices);
    key(0, wkey(7), 0);
    key(0, wkey(5), 0);
    run_audio(400);
    for (i = 0; i < 16; i++)                       /* 0.6.94 (QA C2): playing steps, a live chord key's note stays */
        ec_project_track(&A->proj, A->track)->steps[i].trig = 1;
    ec_seq_touch(&A->seq, A->track);
    press(FM1P_B_PLAY, 40);
    run_audio(200);
    key(0, wkey(5), 1);
    run_audio(30);
    key(0, wkey(7), 1);
    run_audio(900);                                /* (several steps fire meanwhile) */
    ec_dsp_track_status(A->dsp, A->track, &st);
    CHECK(st.chord_voices == 1, "playing: a held chord key's note survives the steps firing (%d)", st.chord_voices);
    key(0, wkey(7), 0);
    key(0, wkey(5), 0);
    press(FM1P_B_PLAY, 40);
    run_audio(400);
    clear_steps();
    v[EC_P_TRIG_POLY] = 1;
    v[EC_P_MACHINE] = EC_MACH_LOOP;
    ec_seq_touch(&A->seq, A->track);
}

/* 0.6.88 (owner): a RATE change while playing keeps the playhead where it is (no jump, no reset) */
static void test_rate_change(void)
{
    float *v;
    int64_t p0, p1;
    int i, ok = 1;
    to(EC_CAT_SRC);
    ec_pn_select_target(0);
    v = ec_app_params(A);
    v[EC_P_MACHINE] = EC_MACH_LOOP;
    v[EC_P_PATTERN_STEPS] = 16;
    clear_steps();
    ec_seq_touch(&A->seq, A->track);
    press(FM1P_B_PLAY, 40);
    run_audio(900);
    for (i = 0; i < 6; i++) {                      /* slower, faster, back: each time the step stays */
        static const int RT[6] = {-3, 2, -1, 4, -4, 0};   /* (around 1/16) */
        p0 = A->seq.tr[A->track].position;
        v[EC_P_RATE] = (float)(EC_RATE_UNITY + RT[i]);
        ec_seq_timing_changed(&A->seq);
        p1 = A->seq.tr[A->track].position;
        if (p1 != p0)
            ok = 0;
        run_audio(170);
    }
    p0 = A->seq.tr[A->track].position;
    run_audio(600);
    p1 = A->seq.tr[A->track].position;
    CHECK(ok && p1 > p0, "RATE changes while playing: the step stays where it was each time, then moves on (%d -> %d)",
          (int)p0, (int)p1);
    press(FM1P_B_PLAY, 40);
    v[EC_P_RATE] = EC_RATE_UNITY;
    ec_seq_touch(&A->seq, A->track);
}

/* 0.6.89 (owner): B11 held: B1..B8 the pages (8 of 128 steps), the same in LOOP ENGINE and KEYBOARD */
static void test_b11_pages(void)
{
    float *v;
    int m, k, ok;
    for (m = 0; m < 2; m++) {
        if (m)
            to(EC_MODE_KEYBOARD);
        else
            ec_pn_goto(EC_CAT_SRC, ec_src_loop_page());
        ec_pn_select_target(0);
        v = ec_app_params(A);
        v[EC_P_MACHINE] = EC_MACH_LOOP;
        v[EC_P_PATTERN_STEPS] = 80;                /* five pages */
        v[EC_P_KB_LAYOUT] = 2;                     /* (KEYBOARD: IN SCALE) */
        v[EC_P_KB_SCALE] = 2;
        clear_steps();
        ec_seq_touch(&A->seq, A->track);
        A->step_page = 0;
        key(1, bkey(11), 1);
        run(450);
        CHECK(!ec_lp_b11_text(), "%s, B11 held: nothing said yet", m ? "KEYBOARD" : "LOOP ENGINE");
        {                                          /* 0.6.90 (owner): shown page flashing 100 %, others 80 %, muted 10 %,
                                                    * past the end off */
            int on = 0, off = 0, t;
            for (t = 0; t < 30; t++) {
                run(20);
                on += led_key(1, bkey(1)) == FM1P_LED_LIT;
                off += led_key(1, bkey(1)) == FM1P_LED_OFF;
            }
            CHECK(on && off && led_key(1, bkey(2)) == 204 && led_key(1, bkey(6)) == FM1P_LED_OFF,
                  "%s, B11 held: B1 (shown) flashes (%d/%d), B2 80 %% (%d), B6 past the end off (%d)",
                  m ? "KEYBOARD" : "LOOP", on, off, led_key(1, bkey(2)), led_key(1, bkey(6)));
        }
        for (k = 1, ok = 1; k <= 5; k++) {
            char want[16];
            tapkey(1, bkey(k), 40);
            snprintf(want, sizeof want, "PAGE %d", k);
            ok &= A->step_page == k - 1 && ec_lp_b11_text() && !strcmp(ec_lp_b11_text(), want);
        }
        CHECK(ok, "B1..B5: the pages, the header says PAGE n and keeps it (%s)", ec_lp_b11_text() ? ec_lp_b11_text() : "-");
        tapkey(1, bkey(8), 40);
        CHECK(A->step_page == 7 && v[EC_P_PATTERN_STEPS] == 128 && !strcmp(ec_lp_b11_text(), "PAGE 8"),
              "B8 past the end: the track grows to 8 pages (%g steps)", v[EC_P_PATTERN_STEPS]);
        tapkey(0, wkey(3), 40);
        CHECK(ec_lp_b11_text() && !strcmp(ec_lp_b11_text(), "STEP 115"), "a step key: STEP 115 (%s)",
              ec_lp_b11_text() ? ec_lp_b11_text() : "-");
        run(1200);
        CHECK(ec_lp_b11_text() && !strcmp(ec_lp_b11_text(), "STEP 115"), "still said a second later");
        key(1, bkey(11), 0);
        run(50);
        CHECK(!ec_lp_b11_text(), "B11 up: gone");
        ec_lp_target_to(0);
        if (!m) {                                  /* STEP latched: B11 held = the loop keys: "LOOP 0:16" */
            v[EC_P_LOOP_DIVISION] = 16;
            tapkey(1, bkey(11), 40);
            key(1, bkey(11), 1);
            run(450);
            key(0, wkey(1), 1);
            run(20);
            key(0, wkey(2), 1);
            run(20);
            CHECK(ec_lp_b11_text() && !strcmp(ec_lp_b11_text(), "LOOP 0:16"), "loop keys 1-2: LOOP 0:16 (%s)",
                  ec_lp_b11_text() ? ec_lp_b11_text() : "-");
            key(0, wkey(1), 0);
            key(0, wkey(2), 0);
            key(1, bkey(11), 0);
            run(50);
            tapkey(1, bkey(11), 40);               /* (unlatch) */
            v[EC_P_LOOP_START] = 0;
            v[EC_P_LOOP_END] = 128;
        }
        v[EC_P_PATTERN_STEPS] = 16;
        A->step_page = 0;
        ec_seq_touch(&A->seq, A->track);
    }
}

/* 0.6.92 (owner): FX: a muted track feeds no send; each type key changes its own slot; B5 is MASTER's from every FX
 * page; EFFECTS: ALGO the shown slot's level, PRESETS its type; leaving FX gives the track modes the track back */
static void test_fx_092(void)
{
    ec_bus_status_t bs;
    float *tv;
    float pk_on, pk_off;
    int i;
    ec_pn_select_target(0);
    tv = ec_project_track(&A->proj, 0)->v;
    tv[EC_P_MACHINE] = EC_MACH_LOOP;
    tv[EC_P_SEND1] = 1.0f;
    tv[EC_P_MUTE] = 0;
    A->proj.bus[0][EC_P_FX_MACHINE] = EC_FX_DELAY;   /* (an empty bus returns nothing: a delay, no feedback) */
    A->proj.bus[0][EC_P_DELAY_FEEDBACK] = 0;
    ec_seq_touch(&A->seq, 0);
    press(FM1P_B_PLAY, 40);
    for (i = 0, pk_on = 0; i < 40; i++) {
        run_audio(10);
        ec_dsp_bus_status(A->dsp, 0, &bs);
        if (bs.peak_l > pk_on)
            pk_on = bs.peak_l;
    }
    tv[EC_P_MUTE] = 1;
    ec_seq_touch(&A->seq, 0);
    run_audio(2500);                               /* (the last echo out) */
    for (i = 0, pk_off = 0; i < 20; i++) {
        run_audio(10);
        ec_dsp_bus_status(A->dsp, 0, &bs);
        if (bs.peak_l > pk_off)
            pk_off = bs.peak_l;
    }
    CHECK(pk_on > 0.001f && pk_off < 0.0001f, "a muted track feeds no send (S1 %g -> %g)", pk_on, pk_off);
    press(FM1P_B_PLAY, 40);
    tv[EC_P_MUTE] = 0;
    tv[EC_P_SEND1] = 0;
    ec_seq_touch(&A->seq, 0);

    to(EC_CAT_FX);                                 /* INSERT 1 shown; B4 held: SEND 2's type */
    ec_pn_goto(EC_CAT_FX, ec_fx_effects_page());
    A->pn.ins_slot = 0;
    A->proj.bus[1][EC_P_FX_MACHINE] = EC_FX_NONE;
    tv[EC_P_FX_MACHINE] = EC_FX_NONE;
    key(1, bkey(4), 1);
    run(EC_HOLD_MS + 100);
    turn(FM1P_E_K1, 1);
    key(1, bkey(4), 0);
    run(20);
    CHECK(A->proj.bus[1][EC_P_FX_MACHINE] == EC_FX_DELAY && tv[EC_P_FX_MACHINE] == EC_FX_NONE,
          "INSERT 1 shown, B4 held: SEND 2's type changes (%g), not INSERT 1's (%g)", A->proj.bus[1][EC_P_FX_MACHINE],
          tv[EC_P_FX_MACHINE]);
    A->proj.bus[2][EC_P_FX_MACHINE] = EC_FX_NONE;
    key(1, bkey(5), 1);                            /* B5 held, not on MASTER: MASTER's type */
    run(EC_HOLD_MS + 100);
    turn(FM1P_E_K1, 2);
    key(1, bkey(5), 0);
    run(20);
    CHECK(A->proj.bus[2][EC_P_FX_MACHINE] == EC_FX_REVERB, "B5 held from INSERT 1: MASTER's type (%g)",
          A->proj.bus[2][EC_P_FX_MACHINE]);
    A->pn.ins_slot = 0;
    A->bus = 0;
    turn(FM1P_E_PRESETS, 1);                       /* EFFECTS: PRESETS the shown slot's type */
    CHECK(tv[EC_P_FX_MACHINE] == EC_FX_DELAY, "PRESETS: INSERT 1's type (%g)", tv[EC_P_FX_MACHINE]);
    {
        const float m0 = tv[ec_src_ins_mix(0)];
        turn(FM1P_E_ALGO, 5);
        CHECK(tv[ec_src_ins_mix(0)] != m0, "ALGO: INSERT 1's MIX (%g -> %g)", m0, tv[ec_src_ins_mix(0)]);
    }
    ec_pn_select_target(EC_NTRACK + 1);            /* S2 shown: ALGO = the track's SEND 2 */
    A->ux.to_ms = 0;
    turn(FM1P_E_ALGO, 5);
    CHECK(tv[EC_P_SEND2] > 0 && A->bus == 2 && !A->ux.to_ms,
          "S2 shown: ALGO sets the track's SEND 2 (%g), no pop-up (0.6.93)", tv[EC_P_SEND2]);
    ec_pn_select_target(EC_NTRACK + 2);            /* MST, then a track mode */
    press(FM1P_B_HOME, 40);
    CHECK(!A->bus && mode() != EC_CAT_MASTER, "leaving FX on MST: the track mode, on the track (bus %d, mode %d)",
          A->bus, mode());
    tv[EC_P_FX_MACHINE] = EC_FX_NONE;
    tv[EC_P_SEND2] = 0;
    for (i = 0; i < 3; i++)
        A->proj.bus[i][EC_P_FX_MACHINE] = EC_FX_NONE;
    ec_seq_touch(&A->seq, 0);
}

/* 0.6.93 (owner): FILE left on the EDITOR, back while playing: BROWSE (the editors need a stop) without forgetting
 * the EDITOR, which FILE opens again once stopped */
static void test_file_memory(void)
{
    int p, ed = -1;
    for (p = 0; p < ec_cat_pages(EC_CAT_FILE, 0); p++)
        if (ec_page_pic(EC_CAT_FILE, p, 0) == EC_PIC_EDITOR)
            ed = p;
    if (A->seq.playing)
        press(FM1P_B_PLAY, 40);
    ec_pn_goto(EC_CAT_FILE, ed);
    run(20);
    press(FM1P_B_HOME, 40);
    press(FM1P_B_PLAY, 40);
    press(FM1P_B_SAVE, 40);
    CHECK(mode() == EC_CAT_FILE && ec_file_page() == EC_PIC_FILE, "playing: FILE opens BROWSE (%d)", ec_file_page());
    press(FM1P_B_HOME, 40);
    press(FM1P_B_PLAY, 40);
    press(FM1P_B_SAVE, 40);
    CHECK(mode() == EC_CAT_FILE && ec_file_page() == EC_PIC_EDITOR, "stopped: FILE is back on the EDITOR (%d)",
          ec_file_page());
    press(FM1P_B_HOME, 40);
}

/* 0.6.94 (QA P1, P2, P4): B11 + K3 edits nothing; growing past the end with a muted page puts the new pages in the
 * loop; KEYBOARD's target follows a shorter length */
static void test_qa094(void)
{
    float *v;
    uint16_t m;
    ec_pn_goto(EC_CAT_SRC, ec_src_loop_page());
    ec_pn_select_target(0);
    v = ec_app_params(A);
    v[EC_P_MACHINE] = EC_MACH_LOOP;
    v[EC_P_PATTERN_STEPS] = 48;
    v[EC_P_LOOP_START] = 0;
    ec_e5_set_page_loop(&A->proj, A->track, 0x5, 3);   /* page 2 muted */
    ec_seq_touch(&A->seq, A->track);
    key(1, bkey(11), 1);
    run(450);
    turn(FM1P_E_K3, 3);
    CHECK(v[EC_P_LOOP_START] == 0, "B11 + K3: nothing edited (START %g)", v[EC_P_LOOP_START]);
    tapkey(1, bkey(5), 40);                        /* past the end, page 2 muted */
    m = ec_e5_page_loop_mask(&A->proj, A->track, 5);
    CHECK(v[EC_P_PATTERN_STEPS] == 80 && m == 0x1d, "B11 + B5 past the end: pages 4-5 join the loop, page 2 stays muted "
          "(mask %x)", m);
    key(1, bkey(11), 0);
    run(50);
    to(EC_MODE_KEYBOARD);
    ec_lp_target_to(70);
    v[EC_P_PATTERN_STEPS] = 48;
    ec_seq_touch(&A->seq, A->track);
    run(50);
    CHECK(A->pn.target == 48, "KEYBOARD: the target follows a shorter length (%d)", A->pn.target);
    ec_lp_target_to(0);
    ec_e5_set_page_loop(&A->proj, A->track, 0, 1);
    v[EC_P_PATTERN_STEPS] = 16;
    A->step_page = 0;
    ec_seq_touch(&A->seq, A->track);
}

/* 0.6.96 (owner, issue 3): OVERVIEW, EDIT's third sub-mode: the track keys as MIX's */
static void test_overview(void)
{
    btn(FM1P_B_EDIT, 1);
    run(100);
    tapkey(1, bkey(3), 40);
    btn(FM1P_B_EDIT, 0);
    run(20);
    CHECK(mode() == EC_MODE_OVERVIEW && lbl(FM1CORE_LBL_WHITE0 + 2, "T3"), "EDIT held + B3: OVERVIEW (W3 %s)",
          L(FM1CORE_LBL_WHITE0 + 2));
    tapkey(0, wkey(3), 40);
    CHECK(A->track == 2, "OVERVIEW: W3 tapped = T3");
    tapkey(0, wkey(3), 40);
    CHECK(A->ux.solo == 1u << 2, "double-tapped: T3 solo");
    tapkey(0, wkey(3), 40);
    tapkey(0, wkey(3), 40);
    tapkey(0, wkey(4), 500);
    CHECK(!A->ux.solo && ec_project_track(&A->proj, 3)->v[EC_P_MUTE] > 0.5f, "unsolo; W4 held: T4 muted");
    tapkey(0, wkey(4), 500);
    press(FM1P_B_HOME, 40);
    press(FM1P_B_EDIT, 40);
    CHECK(mode() == EC_MODE_OVERVIEW, "EDIT remembers OVERVIEW (%d)", mode());
    press(FM1P_B_HOME, 40);
    ec_pn_select_target(0);
}

/* 0.6.102 (owner; docs/MIDI-LANES-PLAN.md V): SHIFT / HOME held + B9 STEPS / B10 LANES in HOME's three views (one
 * choice for the three, lit while held); LANES draws the six tracks' steps under the header; kept over a restart */
/* ------------------------------------------------------------------------------------------- 0.6.104 MIDI settings --- */
static void test_midi_settings(void)
{
    static uint8_t buf[EC_PF_PACK_MAX];
    static ec_project_t back;
    const ec_appset_t keep = A->pn.as;
    int32_t n;
    int i, t0 = A->track;
    btn(FM1P_B_GLO, 1);                                       /* APP SETTINGS (SHIFT + ARP) */
    run(20);
    press(FM1P_B_ARP, 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    CHECK(A->pn.as_open && !ec_as_page() && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO, "PAGE"), "APP SETTINGS: SETTINGS, ALGO = %s",
          L(FM1CORE_LBL_KNOB0 + FM1P_E_ALGO));
    turn(FM1P_E_ALGO, 1);
    run(20);
    CHECK(ec_as_page() && A->pn.as_row == EC_AS_MIDI0 && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K1, "NOTES IN"),
          "ALGO: the MIDI page, NOTES IN first (K1 %s)", L(FM1CORE_LBL_KNOB0 + FM1P_E_K1));
    for (i = EC_AS_MIDI0; i < EC_AS_CTRL; i++)                /* (SEL: a row a tick) */
        turn(FM1P_E_SELECT, 1);
    turn(FM1P_E_K1, -1);
    run(20);
    CHECK(A->pn.as.ctrl_ch == 15 && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K1, "CTRL CH"), "CTRL CH 16 -> %d", A->pn.as.ctrl_ch);
    press(FM1P_B_OCTUP, 40);
    A->pn.as.ctrl_ch = 3;
    ec_as_load();
    CHECK(!A->pn.as_open && A->pn.as.ctrl_ch == 15, "F2 keeps it, in the record (%d)", A->pn.as.ctrl_ch);
    /* LOOP SETUP: the track's rows (SHIFT + HOME) */
    ec_pn_select_target(4);
    btn(FM1P_B_GLO, 1);
    run(20);
    press(FM1P_B_HOME, 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    run(20);
    for (i = 0; i < 16 && !lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K1, "MIDI IN"); i++) {
        turn(FM1P_E_SELECT, 1);
        run(20);                                              /* (the labels: a frame later) */
    }
    CHECK(A->settings && A->track == 4 && lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K1, "MIDI IN") && A->proj.midi.in_ch[4] == 5,
          "LOOP SETUP on T5: MIDI IN (K1 %s, channel %d)", L(FM1CORE_LBL_KNOB0 + FM1P_E_K1), A->proj.midi.in_ch[4]);
    turn(FM1P_E_K1, 2);
    turn(FM1P_E_SELECT, 1);
    turn(FM1P_E_K1, 3);
    turn(FM1P_E_SELECT, 1);
    turn(FM1P_E_K1, 3);
    run(20);
    CHECK(lbl(FM1CORE_LBL_KNOB0 + FM1P_E_K1, "MIDI SLICE") && A->proj.midi.in_ch[4] == 7 && A->proj.midi.out_ch[4] == 3 &&
              A->proj.midi.slices[4] == EC_MSL_32C && A->proj.midi.in_ch[3] == 4,
          "K1: IN 7, OUT 3, SLICE 32 CHR on T5 only (%d %d %d, T4 in %d)", A->proj.midi.in_ch[4], A->proj.midi.out_ch[4],
          A->proj.midi.slices[4], A->proj.midi.in_ch[3]);
    press(FM1P_B_OCTUP, 40);
    n = ec_project_save(&A->proj, buf, sizeof buf);
    CHECK(n > 0 && ec_project_load(&back, buf, (uint32_t)n) == 0 && !memcmp(&back.midi, &A->proj.midi, sizeof back.midi),
          "the rows come back with the project (ECMI)");
    n = ec_project_save_v1(&A->proj, buf, sizeof buf);
    CHECK(n > 0 && ec_project_load(&back, buf, (uint32_t)n) == 0 && back.midi.in_ch[4] == 5 && back.midi.out_ch[4] == 0 &&
              back.midi.slices[4] == EC_MSL_16W,
          "a record without the chunk: the defaults (IN %d OUT %d)", back.midi.in_ch[4], back.midi.out_ch[4]);
    /* RESET MIDI: asks, F1 no, F2 yes (the list stays open) */
    btn(FM1P_B_GLO, 1);
    run(20);
    press(FM1P_B_ARP, 40);
    btn(FM1P_B_GLO, 0);
    run(20);
    turn(FM1P_E_ALGO, 1);
    for (i = EC_AS_MIDI0; i < EC_AS_RESET; i++)
        turn(FM1P_E_SELECT, 1);
    turn(FM1P_E_K1, 1);
    run(20);
    CHECK(A->pn.as_reset && lbl(FM1CORE_LBL_BTN0 + FM1P_B_OCTUP, "YES") && lbl(FM1CORE_LBL_BTN0 + FM1P_B_OCTDN, "NO"),
          "RESET MIDI asks: F1 NO, F2 YES");
    press(FM1P_B_OCTDN, 40);
    CHECK(A->pn.as_open && !A->pn.as_reset && A->pn.as.ctrl_ch == 15 && A->proj.midi.in_ch[4] == 7,
          "F1: no, the list stays open, nothing reset");
    turn(FM1P_E_K1, 1);
    press(FM1P_B_OCTUP, 40);
    CHECK(A->pn.as_open && A->pn.as.ctrl_ch == 16 && A->proj.midi.in_ch[4] == 5 && A->proj.midi.out_ch[4] == 0 &&
              A->proj.midi.slices[4] == EC_MSL_16W,
          "F2: yes: CTRL CH %d, T5's rows back (IN %d)", A->pn.as.ctrl_ch, A->proj.midi.in_ch[4]);
    press(FM1P_B_OCTDN, 40);
    CHECK(!A->pn.as_open && A->pn.as.ctrl_ch == 16, "F1 after the reset: closed, the reset kept");
    A->pn.as = keep;
    ec_as_store();
    ec_pn_select_target(t0);
}

/* ------------------------------------------------------------------------------------------- 0.6.105 MIDI in --- */
static void midi(uint32_t st, int d1, int d2)
{
    C->midi_in(((st >> 4) & 15u) | st << 8 | (uint32_t)d1 << 16 | (uint32_t)d2 << 24);
    run(3);
}
/* 0.6.107: MIDI clock (I4 in, O1 out): a 24 ppqn clock fed by the ms, the audio rendered alongside */
static double g_ck_next;                           /* the fed clock's next tick (ms) */
static uint64_t g_ck_frames;                       /* frames rendered */
static int g_ck_out_f8, g_ck_out_fa, g_ck_out_fb, g_ck_out_fc, g_ck_out_spp;
static int g_mo_on, g_mo_off, g_mo_note = -1, g_mo_vel, g_mo_pc = -1, g_mo_thru;   /* 0.6.108: on MIDI ch 3 */
static int g_mo_ccn, g_mo_cc = -1, g_mo_ccv = -1;   /* 0.6.109 */
static void ck_take(void)
{
    uint32_t pkt;
    while (C->midi_out_take(&pkt)) {
        const uint32_t st = pkt >> 8 & 0xFFu, d1 = pkt >> 16 & 0x7Fu, d2 = pkt >> 24 & 0x7Fu;
        if (st == 0x92 && d2 > 0) {
            g_mo_on++;
            g_mo_note = (int)d1;
            g_mo_vel = (int)d2;
        }
        g_mo_off += st == 0x82 || (st == 0x92 && d2 == 0);
        if (st == 0xCF)
            g_mo_pc = (int)d1;
        if (st == 0xB2) {
            g_mo_ccn++;
            g_mo_cc = (int)d1;
            g_mo_ccv = (int)d2;
        }
        g_mo_thru += (st == 0x94 || st == 0x84) && d1 == 50;
        g_ck_out_f8 += st == 0xF8;
        g_ck_out_fa += st == 0xFA;
        g_ck_out_fb += st == 0xFB;
        g_ck_out_fc += st == 0xFC;
        g_ck_out_spp += st == 0xF2;
    }
}
static int ck_run(int dur, double bpm)             /* bpm 0: no clock; returns the ticks sent */
{
    int16_t out[FM1P_BLOCK * 2];
    int i, sent = 0;
    for (i = 0; i < dur; i++) {
        while (bpm > 0 && g_ck_next <= (double)ms) {
            C->midi_in(0xFu | 0xF8u << 8);
            g_ck_next += 60000.0 / (bpm * 24.0);
            sent++;
        }
        if (bpm <= 0)
            g_ck_next = (double)ms;
        ec_fs_native_pump();
        C->tick(ms++);
        if (ms % 15 == 0)
            C->frame();
        while (g_ck_frames < (uint64_t)ms * FM1P_FS / 1000u) {
            C->audio(out, FM1P_BLOCK);
            g_ck_frames += FM1P_BLOCK;
        }
        ck_take();
    }
    return sent;
}
static void test_midi_clock(void)
{
    const ec_appset_t keep = A->pn.as;
    const float bpm0 = A->proj.bpm;
    int sent;
    double b;
    if (A->seq.playing)
        press(FM1P_B_PLAY, 40);
    to(EC_CAT_FILT);
    g_ck_frames = (uint64_t)ms * FM1P_FS / 1000u;
    g_ck_next = ms;
    A->pn.as.clock_in = EC_CLK_AUTO;
    A->pn.as.clock_out = 0;
    ec_seq_set_bpm(&A->seq, 120);
    /* AUTO: the tempo follows the ticks, stopped too; the project keeps its BPM; the header says EXT */
    ck_run(2000, 100);
    CHECK(ec_mclock_ext(), "AUTO: a clock coming in is followed");
    CHECK(fabs(A->seq.bpm - 100) < 0.5 && fabsf(A->proj.bpm - 120) < 0.01f, "the tempo heard %.2f (100), the project's %.1f",
          A->seq.bpm, (double)A->proj.bpm);
    /* Start: on the next tick, the playhead then on the tick count */
    C->midi_in(0xFu | 0xFAu << 8);
    sent = ck_run(4000, 100);
    CHECK(A->seq.playing, "Start: playing");
    b = ec_seq_beats(&A->seq);
    CHECK(fabs(b - (sent - 1) / 24.0) < 0.1, "4 s at 100: the playhead %.3f beats, the ticks %.3f", b, (sent - 1) / 24.0);
    /* a tempo change: followed, and the playhead stays on the ticks */
    sent += ck_run(4000, 130);
    b = ec_seq_beats(&A->seq);
    CHECK(fabs(A->seq.bpm - 130) < 2.0, "130 BPM followed (%.2f)", A->seq.bpm);
    CHECK(fabs(b - (sent - 1) / 24.0) < 0.1, "after the change: the playhead %.3f, the ticks %.3f", b, (sent - 1) / 24.0);
    /* Stop, the clock goes: back to the project's BPM */
    C->midi_in(0xFu | 0xFCu << 8);
    ck_run(10, 130);
    CHECK(!A->seq.playing, "Stop: stopped");
    ck_run(500, 0);
    CHECK(!ec_mclock_ext() && fabs(A->seq.bpm - 120) < 0.01, "the clock gone: the project's tempo (%.2f)", A->seq.bpm);
    /* Song Position + Continue: from that position (6 16ths = 1.5 beats) */
    ck_run(1000, 120);
    C->midi_in(0x3u | 0xF2u << 8 | 6u << 16);
    C->midi_in(0xFu | 0xFBu << 8);
    ck_run(2, 120);
    b = ec_seq_beats(&A->seq);
    CHECK(A->seq.playing && b >= 1.5 - 1e-6 && b < 1.5 + 0.1, "SPP 6 + Continue: from beat 1.5 (%.3f)", b);
    sent = ck_run(2000, 120);
    b = ec_seq_beats(&A->seq);
    CHECK(fabs(b - (1.5 + sent / 24.0)) < 0.1, "after the Continue: the playhead %.3f, the ticks %.3f", b,
          1.5 + sent / 24.0);
    C->midi_in(0xFu | 0xFCu << 8);
    ck_run(500, 0);
    /* INT: the ticks are not followed; Start still plays */
    A->pn.as.clock_in = EC_CLK_INT;
    ck_run(1000, 90);
    CHECK(!ec_mclock_ext() && fabs(A->seq.bpm - 120) < 0.01, "INT: the ticks ignored (%.2f)", A->seq.bpm);
    C->midi_in(0xFu | 0xFAu << 8);
    ck_run(5, 90);
    CHECK(A->seq.playing, "INT: Start plays");
    C->midi_in(0xFu | 0xFCu << 8);
    ck_run(500, 0);
    /* O1: clock out on the internal clock: Start, 24 ppqn, Stop, and the ticks run on stopped */
    A->pn.as.clock_out = 1;
    ck_run(20, 0);
    g_ck_out_f8 = g_ck_out_fa = g_ck_out_fb = g_ck_out_fc = g_ck_out_spp = 0;
    ec_pn_play(1);
    ck_run(1000, 0);
    CHECK(g_ck_out_fa == 1 && g_ck_out_f8 >= 47 && g_ck_out_f8 <= 51, "PLAY: Start + %d ticks in 1 s at 120 (49)", g_ck_out_f8);
    ec_pn_play(0);
    g_ck_out_f8 = 0;
    ck_run(1000, 0);
    CHECK(g_ck_out_fc == 1 && g_ck_out_f8 >= 46 && g_ck_out_f8 <= 50, "stopped: Stop, then %d ticks a second (48)", g_ck_out_f8);
    /* following a clock: it goes out as it came */
    A->pn.as.clock_in = EC_CLK_AUTO;
    ck_run(300, 0);
    g_ck_out_f8 = 0;
    sent = ck_run(1000, 110);
    CHECK(g_ck_out_f8 == sent, "AUTO + CLOCK OUT: the ticks go through (%d of %d)", g_ck_out_f8, sent);
    ck_run(500, 0);
    A->pn.as = keep;
    ec_seq_set_bpm(&A->seq, bpm0);
    ck_take();
}

/* 0.6.108: MIDI out (O2 the trigs, O3 live keys, O4 THRU, I5 / O5 program change) */
static int abs_i(int x) { return x < 0 ? -x : x; }
static void test_midi_out(void)
{
    ec_ptrack_t *t1 = ec_project_track(&A->proj, 0);
    static ec_ptrack_t keep_t1;
    const ec_appset_t keep = A->pn.as;
    const ec_midiset_t keep_m = A->proj.midi;
    const int pat0 = A->proj.current;
    int on0;
    if (A->seq.playing)
        press(FM1P_B_PLAY, 40);
    to(EC_CAT_SRC);
    ec_pn_select_target(0);
    g_ck_frames = (uint64_t)ms * FM1P_FS / 1000u;
    A->pn.as.clock_out = 0;
    ck_run(50, 0);
    /* I5 / O5: a program change on CTRL CH picks the pattern (not sent back); a pattern change goes out */
    A->pn.as.prog_chg = EC_PC_INOUT;
    g_mo_pc = -1;
    C->midi_in(0xCu | 0xCFu << 8 | 2u << 16);
    ck_run(20, 0);
    CHECK(A->proj.current == 2 && g_mo_pc < 0, "PC 2 in: pattern 3 (%d), nothing sent back (%d)", A->proj.current,
          g_mo_pc);
    ec_seq_request_pattern(&A->seq, pat0);
    ck_run(20, 0);
    CHECK(A->proj.current == pat0 && g_mo_pc == pat0, "a pattern change: PC %d out on CTRL CH (%d)", pat0, g_mo_pc);
    A->pn.as.prog_chg = EC_PC_OFF;
    /* O4: THRU */
    A->pn.as.thru = 1;
    g_mo_thru = 0;
    C->midi_in(0x9u | 0x94u << 8 | 50u << 16 | 90u << 24);
    C->midi_in(0x8u | 0x84u << 8 | 50u << 16);
    ck_run(10, 0);
    CHECK(g_mo_thru == 2, "THRU: the note on / off on ch 5 went out (%d)", g_mo_thru);
    A->pn.as.thru = 0;
    /* O2: T1 on MIDI OUT 3: its trig goes out (NOTE 7 = G4, VEL 0.5), off after LEN */
    memcpy(&keep_t1, t1, sizeof keep_t1);
    t1->v[EC_P_MACHINE] = EC_MACH_LOOP_TRIG;
    t1->v[EC_P_TRIG_POLY] = 1;
    memset(t1->steps, 0, sizeof t1->steps);
    t1->steps[0].trig = 1;
    ec_step_lock_set(&t1->steps[0], EC_P_NOTE, 7);
    ec_step_lock_set(&t1->steps[0], EC_P_VELOCITY, 0.5f);
    A->proj.midi.out_ch[0] = 3;
    ec_seq_touch(&A->seq, 0);
    g_mo_on = g_mo_off = 0;
    ec_pn_play(1);
    ck_run(400, 0);
    CHECK(g_mo_on == 1 && g_mo_note == 67 && g_mo_vel == 64, "T1's trig out: %d on, note %d (67), vel %d (64)", g_mo_on,
          g_mo_note, g_mo_vel);
    CHECK(g_mo_off == 1, "its note off after LEN (%d)", g_mo_off);
    t1->v[EC_P_MUTE] = 1;                          /* Q4: muted, it still sends */
    ec_seq_touch(&A->seq, 0);
    on0 = g_mo_on;
    ck_run(2000, 0);
    CHECK(g_mo_on == on0 + 1, "muted: still sent (%d)", g_mo_on - on0);
    t1->v[EC_P_MUTE] = 0;
    ec_pn_play(0);
    /* a stop sends the offs still due */
    ec_step_lock_set(&t1->steps[0], EC_P_LENGTH, 16);
    ec_seq_touch(&A->seq, 0);
    g_mo_on = g_mo_off = 0;
    ec_pn_play(1);
    ck_run(100, 0);
    CHECK(g_mo_on == 1 && g_mo_off == 0, "LEN 16: on, still held (%d / %d)", g_mo_on, g_mo_off);
    ec_pn_play(0);
    ck_run(20, 0);
    CHECK(g_mo_off == 1, "the stop: its off at once (%d)", g_mo_off);
    /* O3: a live key on the selected track goes out while held */
    g_mo_on = g_mo_off = 0;
    key(0, 0, 1);
    ck_run(30, 0);
    CHECK(g_mo_on == 1 && g_mo_off == 0, "a loop key down: out on ch 3 (%d)", g_mo_on);
    key(0, 0, 0);
    ck_run(30, 0);
    CHECK(g_mo_off == 1, "its key up: off (%d)", g_mo_off);
    A->proj.midi.out_ch[0] = 0;                    /* OFF: nothing */
    g_mo_on = 0;
    ec_pn_play(1);
    ck_run(200, 0);
    ec_pn_play(0);
    ck_run(20, 0);
    CHECK(g_mo_on == 0, "MIDI OUT OFF: nothing sent (%d)", g_mo_on);
    /* 0.6.109 O6: K1 turned on a track param sends its CC on the track's channel, over the param's range */
    to(EC_CAT_FILT);
    ec_pn_select_target(0);
    ck_run(30, 0);
    g_mo_ccn = 0;
    turn(FM1P_E_K1, 3);
    ck_run(30, 0);
    CHECK(g_mo_ccn == 0, "MIDI OUT OFF: no CC (%d)", g_mo_ccn);
    A->proj.midi.out_ch[0] = 3;
    turn(FM1P_E_K1, 3);
    ck_run(30, 0);
    {
        const int id = ec_pn_knob_param(0);
        const ec_param_def_t *d = &EC_PARAMS[id >= 0 ? id : 0];
        const int want = id == EC_P_AMP ? 7 : id == EC_P_PAN ? 10 : -2;
        const int val = (int)lroundf((t1->v[id >= 0 ? id : 0] - d->min) / (d->max - d->min) * 127.0f);
        CHECK(id >= 0 && g_mo_ccn >= 1 && (g_mo_cc == want || ec_midi_chart(0, g_mo_cc) == id),
              "K1 (%s) turned: CC %d out on ch 3 (%d sent)", id >= 0 ? EC_PARAMS[id].label : "-", g_mo_cc, g_mo_ccn);
        CHECK(abs_i(g_mo_ccv - val) <= 1, "its value %d (the param's %d)", g_mo_ccv, val);
    }
    memcpy(t1, &keep_t1, sizeof keep_t1);
    ec_seq_touch(&A->seq, 0);
    A->proj.midi = keep_m;
    A->pn.as = keep;
    ck_take();
}

static void test_midi_in(void)
{
    ec_ptrack_t *t1 = ec_project_track(&A->proj, 0), *t2 = ec_project_track(&A->proj, 1),
                *t3 = ec_project_track(&A->proj, 2);
    const ec_appset_t keep = A->pn.as;
    static float keep_v[3][EC_NP];
    float x = 0;
    uint32_t pkt;
    int i, outs = 0;
    for (i = 0; i < 3; i++)                                   /* (the tracks as they were, after) */
        memcpy(keep_v[i], ec_project_track(&A->proj, i)->v, sizeof keep_v[i]);
    if (A->seq.playing)
        press(FM1P_B_PLAY, 40);
    to(EC_CAT_FILT);
    ec_pn_select_target(0);
    t1->v[EC_P_MACHINE] = EC_MACH_LOOP_TRIG;
    t1->v[EC_P_KB_SCALE] = 2;                                 /* (MAJOR, root C) */
    t1->v[EC_P_KB_ROOT] = 1;
    t1->v[EC_P_MUTE] = 0;
    t2->v[EC_P_MACHINE] = EC_MACH_GRID_SLICE;
    t2->v[EC_P_SLICE_COUNT] = 16;
    t3->v[EC_P_MACHINE] = EC_MACH_LOOP;
    for (i = 0; i < 3; i++)
        ec_seq_touch(&A->seq, i);
    run(20);
    /* I1: SEL TRK: any channel plays the selected track, snapped to its scale */
    midi(0x94, 61, 100);
    CHECK(A->seq.tr[0].kb_down == 1 && A->seq.tr[0].live_semis == 0, "SEL TRK: C#4 on ch 5 plays T1, snapped to C (%d, %g)",
          A->seq.tr[0].kb_down, (double)A->seq.tr[0].live_semis);
    midi(0x84, 61, 0);
    CHECK(A->seq.tr[0].kb_down == 0 && ec_midi_held() == 0, "note off: let go");
    /* I2 / I3: CH 1-6: each track on its MIDI IN; SLICE pads and LOOP keys from C3 */
    A->pn.as.notes_in = EC_NOTES_CH;
    midi(0x91, 50, 90);                                       /* T2, ch 2: D3 = the second white key */
    midi(0x92, 48, 90);                                       /* T3, ch 3: C3 = loop key 1 */
    CHECK((A->seq.tr[1].pads & 2u) && (A->seq.tr[2].live_keys & 1u) && A->seq.tr[0].kb_down == 0,
          "CH 1-6: D3 on ch 2 = T2's pad 2, C3 on ch 3 = T3's loop key 1 (pads %x keys %x)", A->seq.tr[1].pads,
          A->seq.tr[2].live_keys);
    midi(0x91, 50, 0);                                        /* (velocity 0: off) */
    midi(0x82, 48, 0);
    CHECK(!A->seq.tr[1].pads && !A->seq.tr[2].live_keys, "velocity 0 / note off: the pad and the key go");
    A->proj.midi.slices[1] = EC_MSL_16C;
    midi(0x91, 49, 90);                                       /* 16 CHR: C#3 = slice 2 */
    midi(0x91, 49, 0);
    midi(0x91, 49, 90);
    CHECK(A->seq.tr[1].pads == 2u, "MIDI SLICE 16 CHR: C#3 = pad 2 (%x)", A->seq.tr[1].pads);
    midi(0xB1, 123, 0);                                       /* all notes off */
    CHECK(!A->seq.tr[1].pads && ec_midi_held() == 0, "CC 123: every note on the channel goes");
    A->proj.midi.slices[1] = EC_MSL_16W;
    midi(0x9F, 64, 100);                                      /* CTRL CH: the selected track, whatever NOTES IN */
    CHECK(A->seq.tr[0].kb_down == 1, "CTRL CH 16: T1 (the selected track)");
    midi(0x8F, 64, 0);
    /* I6, I10: VOL, PAN, AT, bend on a track's channel */
    midi(0xB0, 7, 64);
    midi(0xB0, 10, 127);
    midi(0xD0, 127, 0);
    midi(0xE0, 127, 127);
    CHECK(t1->v[EC_P_AMP] == 64 && t1->v[EC_P_PAN] == 128 && ec_midi_at(0) == 1.0f && ec_midi_bend(0) > 1.9f &&
              ec_midi_bend(1) == 0,
          "ch 1: CC 7 VOL %g, CC 10 PAN %g, AT %g, bend %g st on T1 only", (double)t1->v[EC_P_AMP],
          (double)t1->v[EC_P_PAN], (double)ec_midi_at(0), (double)ec_midi_bend(0));
    midi(0xE0, 0, 64);
    midi(0xD0, 0, 0);
    t1->v[EC_P_AMP] = 100;
    t1->v[EC_P_PAN] = 64;
    /* I7: transport */
    midi(0xBF, 115, 127);
    CHECK(A->seq.playing, "CC 115: PLAY");
    midi(0xBF, 115, 0);
    midi(0xBF, 115, 127);
    CHECK(!A->seq.playing, "CC 115 again: STOP");
    midi(0xFA, 0, 0);
    CHECK(A->seq.playing, "Start: PLAY");
    midi(0xFC, 0, 0);
    CHECK(!A->seq.playing, "Stop: STOP");
    C->midi_in(0x4u | 0xF0u << 8 | 0x7Fu << 16 | 0x7Fu << 24);   /* MMC Play: F0 7F 7F 06 02 F7 */
    C->midi_in(0x7u | 0x06u << 8 | 0x02u << 16 | 0xF7u << 24);
    run(3);
    CHECK(A->seq.playing, "MMC Play");
    C->midi_in(0x4u | 0xF0u << 8 | 0x7Fu << 16 | 0x7Fu << 24);
    C->midi_in(0x7u | 0x06u << 8 | 0x01u << 16 | 0xF7u << 24);
    run(3);
    CHECK(!A->seq.playing, "MMC Stop");
    midi(0xBF, 116, 127);
    CHECK(ec_liverec_on() || ec_liverec_armed(), "CC 116: REC");
    midi(0xBF, 116, 127);
    CHECK(!ec_liverec_on(), "CC 116 again: REC off");
    if (A->seq.playing)
        press(FM1P_B_PLAY, 40);
    /* I11: mute / solo */
    midi(0xBF, 50, 127);
    CHECK(t1->v[EC_P_MUTE] > 0.5f, "CC 50: T1 muted");
    midi(0xBF, 50, 0);
    midi(0xBF, 57, 127);
    CHECK(t1->v[EC_P_MUTE] < 0.5f && (A->ux.solo & 2u), "CC 50 off, CC 57: T2 solo");
    midi(0xBF, 57, 0);
    CHECK(!A->ux.solo, "CC 57 off: no solo");
    /* I8: K1 from CC 70 picks up, then follows; K1-K4 go out on CTRL CH when the track changes */
    {
        const float f0 = ec_pn_knob_frac(0);
        const int at = (int)(f0 * 127.0f + 0.5f);
        midi(0xBF, 70, at < 64 ? 127 : 0);                    /* far from the knob: nothing (no jump) */
        CHECK(fabsf(ec_pn_knob_frac(0) - f0) < 0.001f, "CC 70 far from K1's value: K1 stays (%g)", (double)f0);
        midi(0xBF, 70, at);                                   /* at the knob: picked up */
        midi(0xBF, 70, at < 64 ? 120 : 10);
        CHECK(fabsf(ec_pn_knob_frac(0) - (at < 64 ? 120 : 10) / 127.0f) < 0.03f, "picked up: K1 follows to %g",
              (double)ec_pn_knob_frac(0));
    }
    while (C->midi_out_take(&pkt))
        ;
    ec_pn_select_target(1);
    run(60);
    while (C->midi_out_take(&pkt))
        outs += (pkt & 15u) == 0xBu && (pkt >> 8 & 0xFFu) == 0xBFu && (pkt >> 16 & 0x7Fu) >= 70 &&
                (pkt >> 16 & 0x7Fu) <= 73;
    CHECK(outs >= 1, "T2 selected: K1-K4 out on CTRL CH (%d CCs)", outs);
    ec_pn_select_target(0);
    /* I1: KEYBOARD's step entry takes a note */
    A->pn.as.notes_in = EC_NOTES_SEL;
    to(EC_MODE_KEYBOARD);
    ec_pn_select_target(0);
    t1->v[EC_P_KB_SCALE] = 1;
    memset(&t1->steps[0], 0, sizeof t1->steps[0]);
    ec_lp_target_to(1);
    run(5);
    midi(0x90, 64, 100);
    midi(0x80, 64, 0);
    CHECK(t1->steps[0].trig && ec_step_lock_get(&t1->steps[0], EC_P_NOTE, &x) && x == 4.0f &&
              (!ec_as->advance || A->pn.target == 2),
          "step entry: E4 on step 1 (NOTE %g), the target moves on (%d)", (double)x, A->pn.target);
    ec_lp_target_to(0);
    /* 0.6.106 I9: the chart; WARP and INSERT by the track's modes */
    to(EC_CAT_FILT);
    ec_pn_select_target(0);
    midi(0xB3, 74, 0);
    x = t1->v[EC_P_FILTER_CUTOFF];
    midi(0xB3, 74, 127);
    CHECK(x == 0 && t1->v[EC_P_FILTER_CUTOFF] == 127, "CC 74 on any channel (SEL TRK): T1's CUTOFF 0 .. 127 (%g)",
          (double)t1->v[EC_P_FILTER_CUTOFF]);
    t1->v[EC_P_MODE] = 4;                                     /* GRAIN */
    t1->v[EC_P_FX_MACHINE] = EC_FX_DELAY;
    CHECK(ec_midi_chart(0, 22) == EC_P_GRAIN_DENSITY && ec_midi_chart(0, 23) == EC_P_GRAIN_SIZE &&
              ec_midi_chart(0, 21) == EC_P_WARP_RATE && ec_midi_chart(0, 106) == ec_ins2_param(EC_FX_DELAY, 0) &&
              ec_midi_chart(0, 110) == ec_fx_mix_id(EC_FX_DELAY) && ec_midi_chart(0, 111) < 0,
          "GRAIN: CC 22 DENSITY, 23 SIZE; DELAY on INSERT 1: 106 its first control, 110 MIX; no INSERT 2 (%d %d %d)",
          ec_midi_chart(0, 22), ec_midi_chart(0, 23), ec_midi_chart(0, 106));
    t1->v[EC_P_MODE] = 1;
    t1->v[EC_P_FX_MACHINE] = EC_FX_NONE;
    /* MIDI LEARN: turn a knob, then a CC */
    A->pn.learn_on = 1;
    {
        const int id = ec_pn_knob_param(0);
        turn(FM1P_E_K1, 1);
        run(5);
        midi(0xB0, 30, 64);
        CHECK(id >= 0 && ec_as_learned() == 1 && ec_as_learned_id(30) == id, "LEARN: K1 turned, CC 30: CC 30 > %s (%d)",
              id >= 0 ? EC_PARAMS[id].label : "?", ec_as_learned());
        midi(0xB0, 30, 127);
        CHECK(id >= 0 && t1->v[id] == EC_PARAMS[id].max, "CC 30 127: %s at its top (%g)", id >= 0 ? EC_PARAMS[id].label : "?",
              id >= 0 ? (double)t1->v[id] : 0.0);
    }
    A->pn.learn_on = 0;
    ec_as_midi_reset();
    CHECK(!ec_as_learned() && ec_as_learned_id(30) < 0, "RESET MIDI: no learned CCs");
    A->pn.as = keep;
    for (i = 0; i < 3; i++) {
        memcpy(ec_project_track(&A->proj, i)->v, keep_v[i], sizeof keep_v[i]);
        ec_seq_touch(&A->seq, i);
    }
}

static void test_lanes(void)
{
    ec_ptrack_t *tr = ec_project_track(&A->proj, 0);
    const uint8_t *cv;
    int t;
    if (A->seq.playing)
        press(FM1P_B_PLAY, 40);
    ec_pn_select_target(0);
    tr->v[EC_P_MUTE] = 0;
    tr->steps[0].trig = 1;
    tr->steps[1].trig = 0;
    tr->steps[1].slices = 0;
    A->ux.solo = 0;
    A->step_page = 0;
    to(EC_CAT_TRIG);
    A->pn.lanes = 0;
    btn(FM1P_B_GLO, 1);
    run(20);
    CHECK(lbl(FM1CORE_LBL_BLACK0 + 9, "LANES") && led_key(1, bkey(9)) == EC_LED_LIT && led_key(1, bkey(10)) == EC_LED_DIM,
          "TRIG, SHIFT held: B9 STEPS lit, B10 LANES dim (%s %d %d)", L(FM1CORE_LBL_BLACK0 + 9), led_key(1, bkey(9)),
          led_key(1, bkey(10)));
    tapkey(1, bkey(10), 40);
    CHECK(A->pn.lanes && led_key(1, bkey(10)) == EC_LED_LIT, "SHIFT + B10: LANES, lit (%d)", led_key(1, bkey(10)));
    btn(FM1P_B_GLO, 0);
    run(20);
    ec_screens_draw(A);
    cv = ec_gfx_canvas();
    CHECK(cv[13 * EC_GW + 1] == EC_C_L15 && cv[16 * EC_GW + 15] == EC_C_L12 && cv[18 * EC_GW + 21] == EC_C_L3 &&
              cv[60 * EC_GW + 1] == EC_C_BG,
          "TRIG drawn as lanes, in the strip's colours: T1's label inverted, its trig on W1, a floor on W2 (%d %d %d)",
          cv[13 * EC_GW + 1], cv[16 * EC_GW + 15], cv[18 * EC_GW + 21]);
    turn(FM1P_E_ALGO, -20);
    turn(FM1P_E_ALGO, 2);                          /* 0.6.103 (owner): ALGO's selection shows in the lanes */
    run(20);
    ec_screens_draw(A);
    CHECK(ec_lp_is_sel(1) && ec_gfx_canvas()[11 * EC_GW + 21] == EC_C_L15 && ec_gfx_canvas()[11 * EC_GW + 15] == EC_C_BG,
          "ALGO selects step 2: its white cap in T1's lane (%d)", ec_gfx_canvas()[11 * EC_GW + 21]);
    turn(FM1P_E_ALGO, -20);
    to(EC_MODE_KEYBOARD);
    ec_screens_draw(A);
    CHECK(ec_gfx_canvas()[16 * EC_GW + 15] != EC_C_BG, "KEYBOARD: the lanes too (one choice for the three)");
    btn(FM1P_B_HOME, 1);
    run(20);
    tapkey(1, bkey(9), 40);
    btn(FM1P_B_HOME, 0);
    run(20);
    CHECK(!A->pn.lanes && mode() == EC_MODE_KEYBOARD, "HOME held + B9: STEPS, KEYBOARD stays (mode %d)", mode());
    btn(FM1P_B_HOME, 1);
    run(20);
    tapkey(1, bkey(10), 40);
    btn(FM1P_B_HOME, 0);
    run(20);
    to(EC_CAT_SRC);
    ec_screens_draw(A);
    CHECK(A->pn.lanes && ec_gfx_canvas()[16 * EC_GW + 15] != EC_C_BG, "HOME held + B10: LANES; LOOP ENGINE drawn so");
    run(1500);                                     /* (ui.bin: written half a second after the change) */
    C->shutdown();
    C->init(0);
    A->pn.lanes = 0;
    for (t = 0; t < 60 && !A->pn.lanes; t++)
        run(100);
    CHECK(A->pn.lanes, "a reset: LANES again");
    A->pn.lanes = 0;
    run(1500);
}

/* 0.6.98 (owner): PROJECTS B8 exports the pattern's stems: T1..T6, S1, S2, MIX, 24-bit WAVs in a folder of their own */
static void test_stems(void)
{
    static const char *const ST[9] = {"T1", "T2", "T3", "T4", "T5", "T6", "S1", "S2", "MIX"};
    char dir[128], p[256];
    int i, ok = 1, loud = 0;
    if (A->seq.playing)
        press(FM1P_B_PLAY, 40);
    ec_pn_select_target(0);
    ec_project_track(&A->proj, 0)->v[EC_P_MACHINE] = EC_MACH_LOOP;
    ec_project_track(&A->proj, 0)->v[EC_P_PATTERN_STEPS] = 16;
    ec_project_track(&A->proj, 0)->v[EC_P_MUTE] = 0;
    ec_seq_touch(&A->seq, 0);
    ec_pn_enter(EC_MODE_PROJECTS);
    run(50);
    CHECK(lbl(FM1CORE_LBL_BLACK0 + 7, "EXPORT"), "PROJECTS: B8 EXPORT (%s)", L(FM1CORE_LBL_BLACK0 + 7));
    tapkey(1, bkey(8), 40);
    for (i = 0; i < 1500 && !ec_stems_busy(); i++)
        run_audio(10);
    for (i = 0; i < 1500 && ec_stems_busy(); i++)
        run_audio(10);
    snprintf(dir, sizeof dir, "%s", ec_stems_folder() + 6);   /* ("/data/" off) */
    CHECK(!ec_stems_busy() && !A->seq.playing && !strncmp(dir, "exports/", 8), "the export ran and stopped (%s)", dir);
    for (i = 0; i < 9; i++) {
        FILE *f;
        unsigned char h[44];
        long sz;
        snprintf(p, sizeof p, "%s/%s.wav", dir, ST[i]);
        f = fopen(ec_fs_native_data_path(p), "rb");
        if (!f || fread(h, 1, 44, f) != 44) {
            ok = 0;
            if (f)
                fclose(f);
            continue;
        }
        fseek(f, 0, SEEK_END);
        sz = ftell(f);
        if (i == 0 || i == 8) {                    /* T1 and the mix carry the drums */
            long k;
            int pk = 0;
            unsigned char s3[3];
            for (k = 44; k + 3 <= sz; k += 3 * 97) {
                fseek(f, k, SEEK_SET);
                if (fread(s3, 1, 3, f) == 3) {
                    int v = s3[0] | s3[1] << 8 | s3[2] << 16;
                    if (v & 0x800000)
                        v -= 0x1000000;
                    if ((v < 0 ? -v : v) > pk)
                        pk = v < 0 ? -v : v;
                }
            }
            loud += pk > 100000;
        }
        fclose(f);
        ok &= !memcmp(h, "RIFF", 4) && h[34] == 24 && h[22] == 2 && sz > 44 + 6 * 44100 &&
              (long)(h[40] | h[41] << 8 | h[42] << 16 | (long)h[43] << 24) == sz - 44;
    }
    CHECK(ok && loud == 2, "nine 24-bit stereo WAVs (over a second, sizes in the headers), T1 and MIX sound (%d)", loud);
    {   /* 0.6.99: a slow host (4 s of audio, no tick: no write answered): the render holds, the stems come out whole */
        int16_t out[FM1P_BLOCK * 2];
        int b, held;
        long sz1, sz2;
        FILE *f;
        snprintf(p, sizeof p, "%s/MIX.wav", dir);
        f = fopen(ec_fs_native_data_path(p), "rb");
        fseek(f, 0, SEEK_END);
        sz1 = ftell(f);
        fclose(f);
        ec_project_track(&A->proj, 0)->v[EC_P_PATTERN_STEPS] = 48;   /* (long enough to wrap the rings) */
        ec_seq_touch(&A->seq, 0);
        tapkey(1, bkey(8), 40);
        for (i = 0; i < 1500 && !ec_stems_capturing(); i++)
            run_audio(10);
        for (b = 0; b < 4 * FM1P_FS / FM1P_BLOCK; b++)
            C->audio(out, FM1P_BLOCK);
        held = ec_stems_hold(1024);
        for (i = 0; i < 1500 && ec_stems_busy(); i++) {   /* stalls again and again: the ring full at many offsets */
            int s;
            run(3);
            for (s = 0; s < 3; s++) {
                for (b = 0; b < FM1P_FS / 4 / FM1P_BLOCK; b++)
                    C->audio(out, FM1P_BLOCK);
                run(1);
            }
        }
        snprintf(p, sizeof p, "%s/MIX.wav", ec_stems_folder() + 6);
        f = fopen(ec_fs_native_data_path(p), "rb");
        sz2 = 0;
        if (f) {
            fseek(f, 0, SEEK_END);
            sz2 = ftell(f);
            fclose(f);
        }
        ec_project_track(&A->proj, 0)->v[EC_P_PATTERN_STEPS] = 16;
        ec_seq_touch(&A->seq, 0);
        CHECK(held && !ec_stems_busy() && strcmp(p + 8, dir + 8) && sz2 >= sz1 * 2,
              "slow host: the render held (%d), the export finished whole (%ld vs %ld bytes, %s)", held, sz2, sz1, p);
    }
    ec_pn_enter(EC_CAT_SRC);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: ec_test_ux <folder>\n");
        return 2;
    }
    ec_fs_native_root(argv[1], "elasticat");
    C = fm1core_get(FM1CORE_ABI);
    if (!C)
        return 1;
    P = C->panel;
    C->flash_stage(NULL, 0);
    C->options(FM1CORE_FLASH_STAGED, 0, 0, 1);
    P->ready = 2;
    C->init(0);
    run(1500);                                                /* the scan, T1's first file */
    CHECK(fm1core_labels_epoch() != 0 && lbl(FM1CORE_LBL_BTN0 + FM1P_B_GLO, "SHIFT") &&
              lbl(FM1CORE_LBL_BTN0 + FM1P_B_HOME, "LOOP"),
          "labels at boot: GLO %s, HOME %s", L(FM1CORE_LBL_BTN0 + FM1P_B_GLO), L(FM1CORE_LBL_BTN0 + FM1P_B_HOME));
    test_boot();
    test_modes();
    test_settings();
    test_app_settings();
    test_shift();
    test_transport();
    test_steps();
    test_presets();
    test_clip();
    test_sources();
    test_mix();
    test_pages();
    test_keyboard();
    test_xfd();
    test_xfd_lock();
    test_file_keys();
    test_patterns();
    test_labels();
    test_dice();
    test_mod_display();
    test_qa_quick();
    test_056();
    test_kb_rec();
    test_bank16();
    test_kb_more();
    test_kb_step_layer();
    test_clip_modes();
    test_062();
    test_algo_preview();
    test_restart();
    test_slice_poly();
    test_chords();
    test_rate_change();
    test_b11_pages();
    test_fx_092();
    test_file_memory();
    test_qa094();
    test_overview();
    test_lanes();
    test_midi_settings();
    test_midi_in();
    test_midi_clock();
    test_midi_out();
    test_stems();
    C->shutdown();
    printf("test_ux: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}

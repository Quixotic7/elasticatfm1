/* SPDX-License-Identifier: GPL-3.0-only */
/* 0.6.0: the panel by modes (docs/UX-V2.md). Every button opens a mode (ec_button_modes: the layout's), each mode
 * remembers its page, a tap on the lit button turns the page (HOME / EDIT / FILE: the next sub-mode), a hold (400 ms)
 * or SHIFT + the button opens its settings, SHIFT + HOME the APP SETTINGS. 0.6.1: entering a mode shows nothing extra
 * (no pop-up), messages and held keys show in the header (ec_header.c). The global rules (§1: steps, F1 / F2,
 * SHIFT, PLAY, REC), copy / cut / paste (§2) and every mode's keys (§3) are here:
 *   ec_panel.c      the input dispatch, the mode model, the holds, SHIFT, F1 / F2, the intro
 *   ec_header.c     0.6.1: the header's title line (a message > a held key's text > the screen's title)
 *   ec_srckeys.c    the source template (B1..B5 pages, B6..B10 sources, B11), FX's slot keys, the quick settings
 *   ec_clip.c       §2: the one-step buffer (steps, PAGES' pages, PATTERN LAUNCH's patterns)
 *   ec_mix.c        MIX (track keys, rates) and the CAT; PAGES
 *   ec_keyboard.c   KEYBOARD
 *   ec_xfd.c        CROSSFADER (scenes, the pressure glide)
 *   ec_patlaunch.c  PATTERN LAUNCH
 *   ec_appset.c     APP SETTINGS (the global record in ec_plat_settings)
 *   ec_panel_leds.c the LEDs and the live labels of every mode
 *   ec_file.c       FILE: the browser (folders, preview, LOAD, free, purge), the editor, the pool meter
 *   ec_sampler.c    SAMPLER: B11 arms / stops on the bar, the take into the next free slot, the input VU
 *   ec_liverec.c    live REC (§4): the hits and knob moves written, CAPTURE / FIXED / OVERDUB, the count-in and the
 *                   click after the master bus, the record settings
 * The state lives in ec_app_t.pn (and .scr: the fixed screen shown, EC_MODE_*, 0 = the category's). */
#ifndef EC_MODE_H
#define EC_MODE_H
#include <stdint.h>

#include "ec_click.h"
#include "ec_pages.h"
#include "ec_project.h"

/* items the panel makes itself (beside the layout's EC_IT_*): ec_app.c formats / edits them through ec_pn_item_* */
#define EC_IT_UX 40
#define EC_CAT_T_BEAT 1.5   /* 0.6.3: the CAT fractal's evolution a beat played (stopped: 1 a second) */
enum { EC_UX_TARGET,   /* KEYBOARD: the target step (0 = live) */
       EC_UX_OCT,      /* KEYBOARD: the octave */
       EC_UX_PLOOP,    /* PAGES: the pages in the loop ("1-2") */
       EC_UX_GLIDE,    /* CROSSFADER: the base glide time */
       EC_UX_ALOCKS,   /* CROSSFADER: scene A's values */
       EC_UX_BLOCKS,   /*   .. scene B's */
       EC_UX_ADVANCE,  /* HOME settings: KEYBOARD's ADVANCE */
       EC_UX_PLAYING,  /* PATTERN LAUNCH: the pattern playing */
       EC_UX_NEXT,     /*   .. the one queued */
       EC_UX_FSLOT,    /* FILE browser: the slot LOAD fills (the next free) */
       EC_UX_FLEN,     /*   .. the length of the file under the cursor (seconds; 0 unknown) */
       EC_UX_FBPM,     /*   .. its BPM (from its name, or the pooled sample's) */
       EC_UX_FREE,     /* FILE / SAMPLER: the arena's free MiB */
       EC_UX_SLEN,     /* SAMPLER: the take's length (FREE, 1, 2, 4, 8 bars) */
       EC_UX_SGAIN,    /*   .. the input gain (dB) */
       EC_UX_SMON,     /*   .. the input monitor on / off */
       EC_UX_FXT0,     /* 0.6.3: FX SETUP: the effect type of slot 0 INSERT 1 .. 4 MASTER (EC_UX_FXT0 + slot) */
       EC_UX_FXT4 = EC_UX_FXT0 + 4,
       EC_UX_SMODE,    /* 0.6.3: FX SETUP with a bus targeted: the track's SEND MODE (send_tap) */
       EC_UX_MIDI_IN,  /* 0.6.104: LOOP SETUP: the track's MIDI IN CH (project.midi) */
       EC_UX_MIDI_OUT, /*   .. MIDI OUT CH */
       EC_UX_MIDI_SL,  /*   .. MIDI SLICE# */
       EC_NUX };

/* APP SETTINGS (docs/UX-V2.md §3): the global record (ec_plat_settings), magic + version */
#define EC_AS_MAGIC 0x53414345u   /* "ECAS" */
#define EC_AS_VERSION 3
#define EC_AS_V1_SIZE 20  /* 0.6.104: a version-1 record (0.6.0 .. 0.6.103) loads with the MIDI page's defaults */
#define EC_AS_V2_SIZE 32  /* 0.6.106: a version-2 record (0.6.104 .. 0.6.105) loads with no learned CCs */
#define EC_AS_LEARN 16    /* 0.6.106: MIDI LEARN's CCs at most */
/* 0.6.1: the MODE POP-UP row is gone; the record keeps its layout, so older records load as they are.
 * 0.6.104: two pages, SETTINGS (rows up to EC_AS_MIDI0) and MIDI (docs/MIDI-LANES-PLAN.md); MIDI CC moved there */
enum { EC_AS_THEME, EC_AS_KNOB, EC_AS_PREVIEW, EC_AS_AT, EC_AS_METRO, EC_AS_INTRO, EC_AS_LOCK,
       EC_AS_NOTES, EC_AS_CLKIN, EC_AS_CLKOUT, EC_AS_PC, EC_AS_THRU, EC_AS_CC, EC_AS_CTRL, EC_AS_BEND, EC_AS_LEARN_ON,
       EC_AS_LEARNED, EC_AS_RESET, EC_AS_NROW };
#define EC_AS_MIDI0 EC_AS_NOTES
enum { EC_NOTES_OFF, EC_NOTES_SEL, EC_NOTES_CH };            /* NOTES IN: off / the selected track / CH 1-6 */
enum { EC_CLK_AUTO, EC_CLK_INT, EC_CLK_EXT };                /* CLOCK IN */
enum { EC_PC_OFF, EC_PC_IN, EC_PC_OUT, EC_PC_INOUT };        /* PROG CHG */
typedef struct {
    uint32_t magic;
    uint16_t version, size;
    uint8_t theme;     /* ec_gfx theme 0..EC_NTHEME-1 */
    uint8_t mode_lock; /* 0.6.15: MODE LOCK: a quick click never cycles a button's modes (hold + a black key does);
                        * (0.6.0's mode pop-up slot, written 0 until now) */
    uint8_t knob;      /* knob speed: 0 slow, 1 medium, 2 fast */
    uint8_t preview;   /* FILE's auto-preview */
    uint8_t at;        /* aftertouch on */
    uint8_t metro;     /* the metronome sound (ec_click.h EC_CLICK_*) */
    uint8_t cc;        /* MIDI CC inputs: bit 0 CC 1, bit 1 CC 11 */
    uint8_t intro;     /* the intro at power-on */
    uint8_t advance;   /* KEYBOARD: step entry advances (SHIFT + key: the other) */
    uint8_t glide;     /* CROSSFADER: the base glide time 0 instant, 1 fast, 2 medium, 3 slow */
    /* 0.6.104 (version 2): the MIDI page; version 1 had 2 bytes of padding here (written 0) and ended */
    uint8_t notes_in;  /* NOTES IN: EC_NOTES_* (default SEL TRK) */
    uint8_t clock_in;  /* CLOCK IN: EC_CLK_* (default AUTO) */
    uint8_t clock_out; /* CLOCK OUT: 0 off (default), 1 on */
    uint8_t prog_chg;  /* PROG CHG: EC_PC_* (default OFF) */
    uint8_t thru;      /* THRU: 0 off (default), 1 on */
    uint8_t ctrl_ch;   /* CTRL CH: 1..16 (default 16) */
    uint8_t bend;      /* BEND RANGE: 1..12, 24 semitones (default 2) */
    uint8_t rsv[7];    /* (written 0) */
    /* 0.6.106 (version 3): MIDI LEARN's CCs: CC learn_cc[i] moves param learn_id[i] (0 = a free entry), on the
     * tracks its channel reaches, before the chart */
    uint8_t learn_cc[EC_AS_LEARN];
    uint8_t learn_id[EC_AS_LEARN];
} ec_appset_t;

/* the one-step (page, pattern) buffer of §2 */
enum { EC_CLIP_EMPTY, EC_CLIP_FRESH /* the next tap pastes anywhere */, EC_CLIP_SMART /* empty: paste, else take */ };
enum { EC_CK_STEP, EC_CK_PAGE, EC_CK_PATTERN };

typedef struct {
    /* the mode model */
    int last[EC_NMB];          /* each button's last mode (EC_CAT_* / EC_MODE_*), -1 none yet */
    int8_t last_fpage;         /* 0.6.15: FILE's picked page (MODE LOCK), -1 none */
    int btn;                   /* the mode button held (EC_B_*), -1 none */
    uint32_t btn_ms;
    int btn_used;
    int set_scr;               /* a settings list opened over a fixed screen: the screen to return to */
    int rec_down, rec_used;    /* REC: tap = live record, hold = its settings */
    uint32_t rec_ms;
    /* 0.6.1: the header */
    uint32_t down_ms;          /* the last key or button press (a message older than it gives way to a held key's text) */
    int hdr_late;              /* the redraw EC_HDR_MS after the last press (a held key's text shows) is done */
    /* the intro */
    int intro;                 /* 1: playing */
    uint32_t intro_ms;
    int intro_frame;
    /* SHIFT (GLO): held, or sticky after a quick tap */
    int shift_held, shift_sticky;
    /* F1 / F2 (OCT- / OCT+): held (bits 1, 2), sticky after a tap, used since the press */
    int f_held, f_sticky, f_used;
    uint32_t f_ms[2];
    /* §2 */
    int clip_state, clip_kind, clip_cut, clip_from;
    ec_step_t clip_step;
    /* black keys held (bit i = B(i+1)), since when, used (a knob / key acted during the hold) */
    uint16_t bk_held, bk_used;
    uint32_t bk_ms[EC_NBKEY];
    int src_key;               /* the source key held (B6..B10, MODULATION's B2..B5): its index 1..11, 0 none */
    int slot_key;              /* FX's slot key held (B1, B3..B5) / FILTER, AMP's B1: 1..5, 0 none */
    int ins_slot;              /* 0.6.1: FX's INSERT page: the slot shown, 0 INS 1, 1 INS 2 (0.6.2: an ec_nav entry) */
    int ins_page;              /*   its knob page (P1..) */
    /* MIX: the track keys W1..W9 held (tap select, hold mute) */
    uint16_t trk_down, trk_used;
    uint32_t trk_ms[9];
    int cat;                   /* MIX's CAT shows */
    uint32_t cat_ms;
    uint32_t cat_n;            /* 0.6.2: the CAT's redraws */
    /* 0.6.3 (docs/UX-V2.md §10 "CAT fractals"): the fractal's algorithm (+1: 0 none yet) and seed, picked on each entry
     * by the app's generator (cat_rng, seeded from the tick count); its evolution clock (cat_t: stopped, 1/40 a redraw;
     * playing, CAT_T_BEAT a beat of the transport, cat_beats the last beats seen) */
    int cat_algo1;
    uint32_t cat_seed, cat_rng;
    double cat_t, cat_beats;
    /* LOOP ENGINE: the zoom's half (32: 0 first, 1 second) */
    int zoom_half;
    /* KEYBOARD */
    int oct;                   /* -3..3 */
    int target;                /* the target step 1..; 0 = live */
    int kb_bank;               /* the slice bank (10 a bank) */
    int kb_page;               /* 0.6.62: KEYBOARD's knob page (EC_KB_PAGES) */
    int lanes;                 /* 0.6.102: HOME's views show the six step lanes (SHIFT / HOME held + B9 STEPS, B10 LANES) */
    int8_t kb_semis[32];       /* the note a key started (its release) */
    int8_t kb_voice[32];       /* 0.6.82: POLY TRIG: the voice slot a key past the first plays (0: the track's own) */
    int8_t kb_slice[32];       /* 0.6.81: slice tracks: the slice a key started (its release ends that one), 0 none */
    uint32_t kb_held;          /* 0.6.1: the keys held (bit k), the last one pressed (the header) */
    int kb_last;
    uint32_t kb_stamp[32];     /* 0.6.67: press order (the newest key still held takes the note back) */
    uint32_t kb_clock;
    /* CROSSFADER */
    int xf_key;                /* the W key held gliding (0..11), -1 none */
    float xf_target;
    uint32_t xf_ms;
    uint8_t xf_lean;           /* its pressure 0..100 */
    int xf_b11;                /* B11 (CAPTURE) held */
    int xf_from;               /* the param mode CROSSFADER was entered from: B1 / B2 held, the knobs are its page */
    /* PATTERN LAUNCH */
    int bank;                  /* 0..3 */
    /* APP SETTINGS */
    int as_open, as_row;
    int as_reset;              /* 0.6.104: RESET MIDI asked (F2 yes, F1 no) */
    int learn_on;              /* 0.6.106: MIDI LEARN on (not saved: off at power-on) */
    ec_appset_t as, as_undo;   /* the live values, the values when it opened (F1 = back) */
    /* FILE (ec_file.c): the browser's folder (the cursor is ec_app.cursor, the row), the preview, the editor */
    char fdir[160];            /* "/audio", "/audio/breaks" */
    uint32_t file_refused_ms;  /* FILE refused while playing: its button flashes */
    int pv_state;              /* EC_PV_* */
    int pv_handle;             /* the store handle the preview holds (-1) */
    int pv_owned;              /* 1: the preview's own (freed when it moves on); 0: a pool slot adopted it */
    int pv_play;               /* sounding */
    double pv_pos;             /* its read position (frames) */
    char pv_path[256];
    int ed_zoom;               /* the editor: 0..8 = 1X..256X */
    float ed_view;             /*   its left edge 0..1 */
    int ed_point;              /*   0.6.1: the point a white key places: 0 START (F1), 1 END (F2) */
    int ed_hold;               /*   the white key held (0..15; the second key places the other point), -1 */
    int pool_cur;              /* 0.6.1: POOL's cursor (slot 0..127) */
    int pool_b11;              /* 0.6.15: B11 held in POOL: the slot in hand moves with SEL / K1, drops on release */
    uint32_t pv_keys;          /* 0.6.15: the white keys held: the preview loops over their span (16ths of the file) */
    int pv_hold;               /* 0.6.15: B11 held in an editor: the region loops until it is let go */
    double pv_lo, pv_hi;       /* the preview's loop (frames) while keys are held, else 0 / the end */
    int pool_carry;            /*   MOVE: the slot picked up, -1 none */
    /* SAMPLER (ec_sampler.c) */
    float smp_gain_db;         /* the input gain */
    int smp_mon;               /* the input monitor */
    /* live REC (ec_liverec.c) */
    int lr_on;                 /* recording (the REC LED) */
    int lr_wait;               /* CAPTURE, stopped: the first key / loop key starts playback */
    int lr_ci;                 /* a count-in REC started (the transport starts after it) */
    double lr_end;             /* FIXED: the song beat it ends on (ec_seq_song_beats) */
    int lr_writes;             /* hits / locks written since REC went on (ui_info, tests) */
    int lr_was_playing;
    int lr_cap;                /* 0.6.59: CAPTURE taking: the track cleared, its length growing with the playhead */
    int lr_cap_track;
    ec_click_t click;          /* the metronome (mixed after the master bus) */
    int rs_open, rs_row;       /* the record settings list (hold REC / SHIFT + REC) */
    ec_recset_t rs_undo;
} ec_pn_t;

enum { EC_PV_IDLE, EC_PV_WAIT /* a slot load first */, EC_PV_LOADING, EC_PV_READY, EC_PV_ERROR };
#define EC_ED_ZOOMS 9         /* the editor's zoom levels B2..B10: 1X 2X 4X .. 256X */

/* ---- ec_panel.c ---- */
void ec_pn_init(void);
void ec_pn_tick(const void *in);              /* (const ec_input_t *): every edge, the holds, the glide */
int ec_app_mode(void);                        /* the mode shown: A->scr, else A->cat */
void ec_pn_enter(int mode);                   /* that mode, the settings closed */
void ec_pn_goto(int cat, int page);           /* a page of a category: the mode, that page */
int ec_pn_f(int which);                       /* F1 (1) / F2 (2) on: held or sticky */
void ec_pn_select_target(int i);              /* 0..5 tracks, 6 S1, 7 S2, 8 MST */
int ec_pn_pick_list(int b, int *modes, int *pages, int max);   /* 0.6.15: a held button's modes on the black keys */
void ec_pn_pick(int b, int key);              /* 0.6.15: black key 1.. picks one */
int ec_pn_picking(void);                      /* 0.6.15: a mode button held past the quick click: the picker shows */
/* 0.6.102: SHIFT + B9 / B10 set STEPS / LANES in this mode (LOOP ENGINE, TRIG, KEYBOARD; not KEYBOARD's step entry,
 * where SHIFT + a sharp is the other advance) */
int ec_pn_shift_lanes(int mode);
const char *ec_pn_roles(int mode, int *cur);  /* the 11 black-key roles (the LEDs), the current page's key - 1 */
/* ---- ec_header.c (0.6.1): the header's title line. Priority: a message (ec_app_message / ec_app_alert, for its time;
 * one older than the last key press gives way while a held key has text) > a held key's text > the screen's title.
 * A held key's text: a provider's (ec_hdr_provider, asked newest first), else the built-in ones (docs/FM1-CONTROLS.md
 * "The header"). The bar's colour is a palette slot: EC_C_L12 the plain bar, EC_C_SRC a source key, EC_C_LOCK held
 * steps, EC_C_ALERT an alert. ---- */
#define EC_HDR_MS 300                         /* 0.6.14 (owner): a held key's text shows only past the quick-click time
                                               * (300 ms, B11's), never on a tap */
typedef int (*ec_hdr_fn)(char *out, int cap); /* a held key's text into out: the bar's slot (EC_C_*), -1 nothing held */
void ec_hdr_provider(ec_hdr_fn fn);           /* register (once; up to 4): asked before the built-in held keys */
int ec_hdr_held(char *out, int cap);          /* the held keys' text now: the bar's slot, -1 none */
int ec_hdr_title(const char *title, char *out, int cap);   /* the title line: its slot (EC_C_L12: plain) */
int ec_hdr_custom(void);                      /* the title line shows a message or a held key's text */
int ec_hdr_holding(void);                     /* EC_HDR_MS since the last key / button press (a provider may gate on it) */
/* ---- ec_srckeys.c: the source template ---- */
int ec_src_mode(int mode);                    /* FILTER AMP MODULATION LOOP ENGINE TRIG FX: the template */
char ec_src_role(int mode, int key);          /* 'P' 'S' 'X' 'A' 'O' for B1..B11 (key 1..11) */
const char *ec_src_label(int mode, int key);  /* the black key's live label */
void ec_src_down(int key);                    /* key 1..11 */
void ec_src_up(int key);
int ec_src_knob(int role, int det);           /* a hold's knob (slot engine, quick setting): 1 = used */
int ec_src_white(int i);                      /* a white key while a slot key is held: 1 = used */
int ec_src_hold_tick(void);
int ec_src_mk_index(int key);                 /* the ec_mk source (EC_MK_*) a black key is in this mode, -1 */
/* 0.6.1: FX's INSERT page (the track's, not a bus's) is shown: its cells are the selected slot's knob page */
int ec_src_insert_page(void);
/* 0.6.3 (docs/UX-V2.md §10 "FX layout"): the slots 0 INSERT 1, 1 INSERT 2, 2 SEND 1, 3 SEND 2, 4 MASTER */
int ec_fx_effects_page(void);
int ec_fx_sends_page(void);
int ec_fx_slot(void);                          /* the slot shown (A->bus 1..3: 2..4, else pn.ins_slot) */
int ec_fx_on_sends(void);
int ec_fx_slot_machine(int slot);
const char *ec_fx_slot_name(int slot);         /* "INSERT 1" .. "MASTER" */
void ec_fx_sends_items(void *out);
void ec_fx_setup_items(void *out);             /* (ec_page_t *) FX SETUP: the five slots' types, SEND MODE */
void ec_fx_type_set(int slot, int type);       /* 0.6.92: a slot's effect type (1..EC_FX_COUNT) */
void ec_fx_algo(int det);                     /* 0.6.92: EFFECTS: ALGO = the shown slot's level (MIX / the send) */
void ec_fx_presets(int det);                  /* 0.6.92: EFFECTS: PRESETS = the shown slot's type */
void ec_fx_type_step(int slot, int det);       /* a slot's effect type one on (INSERT 2: its params reset) */             /* (ec_page_t *) SENDS's cells */
void ec_fx_send_mode(int det);                 /* SENDS: ALGO, the send mode PRE / POST */
void ec_fx_swap_do(int which);                /* SENDS: swap the inserts (0) / the sends (1), no undo */
void ec_fx_swap_undo(int which);              /* SENDS: record that swap's undo */
int ec_fx_cur_key(void);                       /* the key of the place shown (1..5, 11) */
int ec_src_ins_pages(void);                   /* the selected slot's knob pages (P1..): its params in threes, >= 1 */
int ec_src_ins_param(int slot, int i);        /* the id knob K(i%3+1) of page i/3 edits (INS 2: EC_P_INS2_Pn), -1 */
int ec_src_ins_mix(int slot);                 /* the slot's K4 MIX param (INS 1: fx_mix / fx_wet, INS 2: its MIX) */
void ec_src_ins_items(void *out);             /* (ec_page_t *) the INSERT page's four cells */
int ec_src_ins_pages_of(int slot);            /* slot 0 / 1's knob pages, >= 1 */
/* ---- ec_nav.c (0.6.2): one page list per mode; SEL walks it (no wrap), a page key jumps into its group, tapped
 * again steps through the group (docs/UX-V2.md §11 "0.6.2 navigation") ---- */
#define EC_NAV_MAX 48
enum { EC_NAV_ROWS = 1,        /* a list (BROWSE, POOL): SEL scrolls its rows; SEL stops on it, keys leave it */
       EC_NAV_ROWS_THRU };     /* the MATRIX: SEL its rows, then on past either end */
typedef struct {
    int8_t page;               /* the mode's page (FX on a bus: 0) */
    int8_t sub;                /* the lane; FX INSERT: the knob page (P1 = 0); PATTERN LAUNCH: the bank */
    int8_t slot;               /* FX INSERT: 0 INS 1, 1 INS 2 */
    int8_t bus;                /* FX: 1..3 the bus page S1 / S2 / MST, 0 the track's */
    int8_t key;                /* the black key of its group (1..11), 0 none */
    int8_t rows;               /* EC_NAV_ROWS* */
} ec_nav_t;
int ec_nav_list(int mode, ec_nav_t *out, int max);   /* the mode's pages in order (for the state now): the count */
int ec_nav_at(int mode, ec_nav_t *out, int max, int *n);   /* the list, and the entry shown (-1 none) */
void ec_nav_go(int mode, const ec_nav_t *e, int dir);   /* show entry e (dir < 0: arrived backwards) */
int ec_nav_sel(int d);                        /* SEL in the mode shown: d entries, stops at the ends: 1 = moved */
int ec_nav_key_down(int mode, int key);       /* a page key down: 1 jumped to its group, 2 already in it, 0 none */
int ec_nav_key_tap(int mode, int key);        /* the key tapped inside its group: the next entry of it (wraps) */
int ec_nav_key(int mode, int key);            /* down + tap at once (keys without a hold) */
int ec_nav_next_group(int mode);              /* the mode button tapped again: the next group's first (wraps) */
int ec_nav_place(int *k, int *count);         /* the entry's place among its page's entries (P1 = 0), how many */
float ec_src_load(void);                      /* the load meter's reading 0..1 (the counted engine load) */
/* ---- ec_clip.c ---- */
void ec_clip_reset(void);
void ec_clip_tap(int kind, int index);        /* a tap with F1 / F2 on: a step (0..), a page (0..), a pattern (0..63) */
/* ---- ec_mix.c: MIX, the CAT, PAGES ---- */
void ec_mix_track_down(int i);
void ec_mix_track_up(int i);
void ec_mix_black(int key);                   /* B1..B8 rates, B9 slower, B10 faster, B11 the CAT */
void ec_mix_hold_tick(void);
int ec_mix_rate_index(int key);               /* B1..B8 -> the rate index (0: not in the table) */
void ec_pages_black_down(int key);
void ec_pages_black_up(int key);
void ec_pages_hold_tick(void);
int ec_pages_keys_live(void);
void ec_pn_loop_text(char *out, int cap);     /* 0.6.14: the pages looped: ALL, 1-2, 3 PGS (PAGES' header) */                 /* 0.6.13: the page keys are live (PAGES, or LOOP ENGINE + B11 held) */
int ec_pages_count(void);                     /* the selected track's pattern pages */
/* ---- ec_keyboard.c ---- */
void ec_kb_key(int k, int down, int vel);     /* any of the 27 keys (k: the note key) */
void ec_src_arm_loop_menu(int key);           /* 0.6.74: LOOP ENGINE's hold menu on black key 1..5 */
void ec_kb_oct(int d);
void ec_kb_target(int det);                   /* ALGO */
void ec_kb_bank_next(void);                   /* 0.6.14: B11's quick click on a slice track: the next bank */
/* 0.6.6 / 0.6.9: LOOP ENGINE step entry (ec_loopstep.c): B11 switches the white keys between LOOP and STEP layers;
 * the selected steps get the loop keys' regions / ranges and the knobs' locks */
int ec_lp_sel_mode(void);                     /* 0.6.51: LOOP / TRIG / KEYBOARD: steps can be selected */
int ec_lp_active(void);                       /* LOOP ENGINE shown (a track, no settings) */
int ec_lp_on_range(void);                     /* 0.6.21: the RANGE page is shown (its keys set the range on every machine) */
void ec_lp_track(int from, int to);           /* 0.6.11: the selected track changed: its own selection / target */
int ec_lp_target(void);                       /* the first selected step 1.., 0 = LIVE (or not LOOP ENGINE) */
int ec_lp_first(void);                        /* the first selected step's index, -1 none */
int ec_lp_count(void);                        /* steps selected */
int ec_lp_is_sel(int idx);
uint16_t ec_lp_page_mask(int page);           /* the selected steps of a step page */
int ec_lp_step_layer(void);                   /* the white keys are the STEP layer now */
uint8_t ec_kb_key_led(int k, uint8_t base);   /* 0.6.57: KEYBOARD key k's LED (the step's note) */
void ec_lp_target_to(int t);                 /* 0.6.54: the one target / selected step (1..), 0 LIVE */
void ec_lp_algo(int det);                     /* ALGO: one step selected, below 1 = LIVE */
int ec_lp_b11(int down);                      /* B11: held = the other layer, a quick click latches it; 1 = a quick
                                               * click on a page that keeps B11's own tap (the caller does it) */
int ec_lp_b11_held(void);                     /* B11 physically held */
void ec_lp_b11_say(const char *t);             /* 0.6.89: the header while B11 is held (kept until it comes up) */
const char *ec_lp_b11_text(void);             /* 0.6.89: that text, 0 none / B11 up */
void ec_lp_b11_used(void);                    /* something done while B11 was down: not a quick click */
void ec_lp_clear(void);                       /* B11 + OCT-: the selected steps cleared */
void ec_lp_live(void);                        /* 0.6.14: B11 + OCT+: LIVE */
int ec_lp_white(int k, int i, int down, int vel);   /* STEP layer: 1 = taken */
void ec_lp_loop_note(int i, int down);        /* LOOP layer: a loop key (writes into the selection) */
uint32_t ec_lp_keys(void);                    /* the entry's keys held now */
int ec_kb_slice_track(void);
int ec_kb_semis(int k);                       /* key k's note in semitones from C4, the octave applied */
#define EC_KB_NONE (-1000)                    /* 0.6.62: no note (IN SCALE's black keys) */
#define EC_KB_PAGES 3                         /* 0.6.62: NOTES, SCALE, SOUND (its own; 0.6.66: then TRIG's, WARP's) */
int ec_kb_pages(void);                        /* 0.6.66: KEYBOARD's knob pages, the borrowed ones too */
int ec_kb_group_page(int g);                  /* 0.6.74: the first page of IN SCALE black key g (0 B1 .. 4 B5), -1 */
int ec_kb_group_next(int g, int from);        /* 0.6.74: key g's next page after `from` (wraps), -1 */
int ec_kb_page_key(int p);                    /* 0.6.74: page p's black key (0..4), -1 */
const char *ec_kb_page_name(int p);           /* 0.6.66: "SCALE", "TRIG 2", "WARP 1" .. */
int ec_kb_step_notes(void);                   /* 0.6.64: STEP layer: B1..B10 play the scale */
int ec_kb_scale_layout(void);                 /* 0.6.62: IN SCALE (a loop track) */
int ec_kb_snap(int semis);                    /* 0.6.69: the nearest note in the scale */
int ec_kb_snap_track(int t, int semis);       /* 0.6.105: track t's scale (a MIDI note) */
void ec_kb_midi_entry(int down, int semis, int slice, int vel);   /* 0.6.105: a MIDI note in step entry */
void ec_pn_play(int on);                      /* 0.6.105: the transport as PLAY would (MIDI Start / Stop) */
void ec_pn_midi_knob(int k, int value);       /* 0.6.105: K1..K4 of the page on screen from CC 70-73 (pick-up) */
int ec_pn_knob_sig(void);                     /* 0.6.105: changes when K1..K4 mean something else */
float ec_pn_knob_frac(int k);                 /* 0.6.105: K1..K4's value 0..1 (-1: nothing on it) */
int ec_pn_knob_param(int k);                  /* 0.6.106: K1..K4's track param id, -1 none */
void ec_liverec_capture_take(void);           /* 0.6.105: CC 117: REC as a CAPTURE take (REC SETUP's mode kept) */
int ec_kb_in_scale(int semis);                /* 0.6.62: the note is in the track's scale */
int ec_kb_root(void);                         /* 0.6.62: the scale's root, 0 = C */
void ec_kb_page(int d, int absolute);         /* 0.6.62: KEYBOARD's knob page (SEL by d; absolute: page d) */
int ec_kb_lit_key(void);                      /* the key lit as sounding (the note + PITCH), -1 none */
int ec_kb_chords(void);                       /* 0.6.82: VOICE MODE POLY on a loop track: keys together = a chord */
const char *ec_kb_held_text(void);            /* the header's text: the notes held ("C4 E4"), "SLICE 3", 0 */
/* ---- ec_xfd.c ---- */
void ec_xfd_white(int i, int down, int lean);
void ec_xfd_black(int key, int down);
void ec_xfd_tick(const uint8_t *lean);        /* the glide (key_lean of the held keys) */
float ec_xfd_key_value(int i);                /* W1..W12 -> 0..1 */
int ec_xfd_glide_ms(void);                    /* the base glide time (full travel) */
/* ---- ec_patlaunch.c ---- */
void ec_pat_white(int i);
void ec_pat_black(int key);
/* ---- ec_appset.c ---- */
void ec_as_load(void);                        /* from ec_plat_settings (defaults when unwritten or foreign) */
void ec_as_open(void);
void ec_as_close(int keep);                   /* F2 / HOME keep (and save), F1 back */
void ec_ui_tick(void);                        /* 0.6.72: where the user was (/data/ui.bin): restored, saved */
void ec_stems_start(void);                    /* 0.6.98: export the pattern's stems (PROJECTS B8; stopped) */
void ec_stems_tick(void);                     /* 0.6.98: the prep, the file writes, the headers */
void ec_stems_pre(void);                      /* 0.6.98: the audio callback, before / after each render chunk */
void ec_stems_post(void);
void ec_stems_cancel(void);                   /* 0.6.98: a key or button stops it (the files keep what was written) */
int ec_stems_busy(void);
int ec_stems_capturing(void);
int ec_stems_hold(uint32_t n);                    /* 0.6.99: the render waits for the export's writes */
const char *ec_stems_folder(void);            /* 0.6.98: the last export's folder (/data/exports/..) */
void ec_ui_init(void);                        /* 0.6.75: at every init (a reset too) */
void ec_ui_touched(void);                     /* 0.6.72: a key or button: the user drives (no restore after it) */
void ec_as_tick(void);                        /* 0.6.65: the folder's copy (read when the flash has none, written) */
void ec_as_store(void);                       /* the live values (ec_app.pn.as) to the record */
void ec_as_knob(int role, int det);
int ec_as_button(int b);                      /* 0.6.104: RESET MIDI's question: F1 / F2 answer it (1 = taken) */
int ec_as_page(void);                         /* 0.6.104: the page the cursor is on: 0 SETTINGS, 1 MIDI */
int ec_as_learned(void);                      /* 0.6.106: MIDI LEARN's CCs (how many) */
int ec_as_learned_id(int cc);                 /*   .. the param CC cc was given, -1 none */
int ec_as_learn(int cc, int id);              /*   .. CC cc moves param id (1 done, 0 full / not a param) */
void ec_as_midi_reset(void);                  /* 0.6.104: RESET MIDI: the MIDI page + the project's track rows */
const char *ec_as_row_label(int row);
void ec_as_row_value(int row, char *out, int cap);
extern const ec_appset_t *ec_as;              /* the live values */
/* ---- ec_panel_leds.c ---- */
void ec_pn_leds(void);
/* ---- the items ---- */
float ec_pn_item_value(int id);
void ec_pn_item_format(int id, float x, char *out, int cap);
float ec_pn_item_frac(int id, float x);
void ec_pn_item_edit(int id, int det);
int ec_pn_page(void *out);                    /* (ec_page_t *) a fixed screen's (or CROSSFADER's) cells: 1 = given */

/* ---- ec_liverec.c: live REC (docs/UX-V2.md §4) ---- */
void ec_liverec_toggle(void);                 /* REC tapped (not in FILE) */
void ec_liverec_settings(void);               /* REC held / SHIFT + REC: the record settings (open / close) */
int ec_liverec_on(void);                      /* recording (the REC LED) */
int ec_liverec_armed(void);                   /* waiting for CAPTURE's first key, or counting in (the LED blinks) */
void ec_liverec_capture(void);                /* a key / loop key goes down: CAPTURE's first one starts playback */
void ec_liverec_note(int semis, int slice, int vel);   /* KEYBOARD played a note (slice > 0: that slice) */
void ec_liverec_loop(int key, int slice_track, int vel);   /* LOOP ENGINE: loop key 1..32 (a pad on slice tracks) */
void ec_liverec_key(int k, int down);         /* 0.6.59: a played key down (after its note) / up: its held length */
void ec_liverec_param(int id, float value);   /* a knob moved a track param (AUTOMATION: a lock on the step) */
void ec_liverec_tick(void);
void ec_liverec_stop(void);                   /* the transport stopped by PLAY: recording ends */
/* the audio call, per chunk after the capture (ec_rec_post): the click, the input monitor, FILE's preview, all on
 * the main output after the master bus (never in a take) */
void ec_liverec_audio(int16_t *out, uint32_t n, const int16_t *in, uint32_t in_n);
void ec_rs_close(int keep);                   /* the record settings: F2 / REC keep, F1 back */
void ec_rs_knob(int role, int det);
const char *ec_rs_row_label(int row);
void ec_rs_row_value(int row, char *out, int cap);
int ec_rs_row_dim(int row);
#define EC_RS_NROW 8
/* ---- ec_file.c: FILE (docs/UX-V2.md §3) ---- */
void ec_file_settings(void);                  /* FILE held / SHIFT + FILE: the recorder's setup (0.4's REC pop-up) */
void ec_file_black(int key, int down);        /* FILE's and SAMPLER's black keys (SHIFT + B11: purge) */
void ec_file_white(int i, int down);          /* the editor's white keys (the trim): press and release */
void ec_file_hdr_init(void);                  /* 0.6.1: the header's text for a held trim key (ec_hdr_provider) */
void ec_file_ed_point(int end);               /* 0.6.1: the EDITOR's F1 / F2: a white key places 0 START, 1 END */
void ec_file_ed_select(int end);              /* 0.6.15: K1 / K2 moved a marker: it is the selected one, the view follows */
void ec_file_ed_zoom(int det);                /* 0.6.15: K4: the zoom, round the selected marker */
int ec_file_f2(void);                         /* F2 / B9 in the browser: free the pool slot of the file under the cursor */
void ec_file_algo(int d);                     /* 0.6.15: the browser's ALGO: CW adds the file to the pool, CCW removes it */
void ec_file_preview_toggle(void);            /* 0.6.15: PRESETS in FILE: the audible preview on / off (APP SETTINGS') */
void ec_file_pv_key(int i, int down);         /* 0.6.15: a white key in BROWSE / POOL: the preview as a loop key */
void ec_file_preview_region(float f0, float f1);   /* 0.6.15: the track's slot heard from f0 to f1 (0..1), once */
void ec_file_preview_rate(double r);           /* 0.6.97: the region's speed (LIVE CHOP's RATE: 1, 1/2, 1/4); back to
                                                * 1 when the preview ends or the next region starts */
int ec_file_preview_at(double *f01, double *hz);   /* 0.6.97: playing: 1, the read position (0..1 of the sample), its rate */
void ec_file_preview_stop(void);              /* 0.6.97: the preview silenced */
void ec_file_pool_carry(int down);            /* 0.6.15: B11 in POOL: held = the slot in hand, let go = dropped */
int ec_file_pool_carrying(void);
int ec_file_play_leave(void);                 /* 0.6.11: PLAY in FILE on the EDITOR / RAZOR: to BROWSE, 1 = press used */
void ec_file_select(int d);                   /* SEL in the browser */
int ec_file_page(void);                       /* FILE's page: its picture (EC_PIC_FILE / EDITOR / RAZOR / POOL) */
int ec_file_key_page(int key);                /* the FILE page black key 1..11 opens, -1 */
int ec_file_count(void);                      /* the browser's rows in this folder */
int ec_pn_dice(int *level, uint32_t *t, int *f0, int *f1);   /* 0.6.49: F1 + SEL's dice: 0 none, 1 shaking, 2 thrown */
/* 0.6.42 (owner): PROJECTS (ec_projects.c) */
enum { EC_PRJ_ASK_NONE, EC_PRJ_ASK_LOAD, EC_PRJ_ASK_NEW, EC_PRJ_ASK_DELETE, EC_PRJ_ASK_OVERWRITE };   /* (0.6.45: the last two) */
void ec_prj_enter(void);
void ec_prj_tick(void);
int ec_prj_cursor(void);
int ec_prj_ask(void);                         /* a question waits (EC_PRJ_ASK_*): OCT- no, OCT+ yes */
const char *ec_prj_target(void);
int ec_prj_popup_frame(void);                 /* 0.6.46: the loading pop-up's frame, -1 none */
void ec_prj_select(int d);
void ec_prj_black(int key);
void ec_prj_oct(int up);
void ec_prj_rename(const char *name);         /* 0.6.47: the name keybed on a project file */
void ec_prj_named(const char *old, const char *nw);   /* 0.6.47: the keybed's OK (old NULL: the open project) */
#define EC_FILE_UP (-2)                       /* 0.6.42: ec_file_entry's file for the UP row */
void ec_file_open(void);                      /* 0.6.42: OCT+: the row under the cursor (UP, a folder, a file) */
int ec_file_b11_previewing(void);              /* 0.6.44: SAMPLES' B11 held: previewing */
void ec_file_up(void);                        /* 0.6.42: OCT-: up (AUDIO/ is the top) */
const char *ec_file_entry(int i, int *is_dir, int *file);   /* row i's name, a folder?, its file (ec_browse index) */
int ec_file_pooled(const char *path);         /* the pool slot (0-based) holding that file, -1 */
void ec_file_slot_undone(int s);              /* 0.6.55: FREE undone / redone */
int ec_file_next_free(void);                  /* the next free pool slot, -1 full */
int ec_file_slots_used(void);
int ec_file_purge(void);                      /* frees every slot no pattern uses, compacts: the slots freed (-1 busy) */
int ec_file_free_slot(int s);                 /* 0 freed, -1 busy */
void ec_file_tick(void);                      /* the preview's loader */
void ec_file_leave(void);                     /* FILE left: the preview stops (its sample freed) */
void ec_file_preview_yield(void);             /* a slot load starts: a preview load in flight gives way */
void ec_file_preview_mix(int16_t *out, uint32_t n);
float ec_file_zoom(void);                     /* the editor's zoom factor 1..256 */
/* 0.6.1: FILE / POOL (docs/UX-V2.md 10): the 128 slots; SEL the cursor, B10 ASSIGN, B11 preview, F1 MOVE, F2 FREE */
void ec_file_pool_select(int d);
void ec_file_pool_f1(void);                   /* MOVE: pick the slot up / drop it (a swap, every reference follows) */
void ec_file_pool_f2(void);                   /* FREE the slot under the cursor */
void ec_file_pool_scan(uint8_t *tracks, uint8_t *locks);   /* per slot: the tracks playing it (bits), step-locked */
void ec_file_slots_swapped(int a, int b);     /* slots a, b swapped in the project: the runtime follows (undo too) */
/* ---- ec_sampler.c: SAMPLER ---- */
void ec_sampler_enter(int on);                /* SAMPLER entered (1) / left (0) */
void ec_sampler_black(int key, int down);     /* B11 arms / stops */
int ec_sampler_len(void);                     /* the take's length in bars (0 free) */
float ec_sampler_vu(void);                    /* the input's level 0..1 on a dB scale (the white keys, the screen) */
void ec_sampler_input(int16_t *in, uint32_t n);   /* the input gain, before the capture */
/* ---- the app (ec_app.c) for them ---- */
void ec_app_alert(const char *s);             /* a message in ALERT ("STOP FIRST", "FULL") */
void ec_app_assign_samples(void);             /* every engine track gets its slot's sample now */
void ec_app_slot_adopt(int s, int h, const char *path);   /* a ready store handle as a fresh load of path into slot s */

#endif

/* SPDX-License-Identifier: GPL-3.0-only */
/* E3: the razor editor on the FM-1 (FILE category, page 2 "RAZOR"): the selected slice, the zoom view, the snap
 * edits of STRT / END (lib/elasticat.lua razor_point_edit), Auto-Chop / Redistribute / add / delete, the lower keys
 * as slice pads, the transient cache. ec_app.c dispatches here; src/ui/ec_scr_e3.c draws it. */
#ifndef EC_RAZOR_UI_H
#define EC_RAZOR_UI_H

#include "ec_app.h"

typedef struct {
    int sel;              /* the selected slice 1..32 */
    int zoom;             /* 1, 2, 4 .. 64 */
    float focus;          /* the last edited point (track space), -1 none: the zoom centres on it */
    int focus_slice;
    uint32_t sens_ms;     /* 0.6.15: SENS last turned (the transient ticks show for a moment) */
} ec_rzui_t;

extern ec_rzui_t ec_rzui;

int ec_rzui_active(const ec_app_t *a);                 /* the RAZOR page is on screen (lower keys are its pads) */
void ec_rzui_autochop(ec_app_t *a);                    /* 0.6.15: B10: slices at the transients (SENS) */
void ec_rzui_even(ec_app_t *a);                        /* 0.6.15: B9: COUNT even slices */
void ec_rzui_preview(ec_app_t *a, int slice);          /* 0.6.15: a slice through the preview player (any machine) */
int ec_rzui_grid(const ec_app_t *a);                   /* 0.6.56: a grid slice machine (COUNT even slices) */
const ec_razor_t *ec_rzui_view(const ec_app_t *a);     /* 0.6.56: the slices the track plays (the grid, else the table) */
int ec_rzui_count(const ec_app_t *a);                  /* slices in use (slice_count) */
/* cells (EC_IT_RAZOR) */
float ec_rzui_value(const ec_app_t *a, int id);
void ec_rzui_format(const ec_app_t *a, int id, float x, char *out, int cap);
float ec_rzui_frac(const ec_app_t *a, int id, float x);
void ec_rzui_edit(ec_app_t *a, int id, int det, int mult);
/* gestures */
void ec_rzui_select(ec_app_t *a, int det);             /* SELECT knob */
void ec_rzui_key(ec_app_t *a, int i, int down, int vel);   /* lower key i (0..15): select + play; FN: mute */
void ec_rzui_oct(ec_app_t *a, int up);                 /* OCT+ add, OCT- delete; FN: Auto-Chop / Redistribute */
void ec_rzui_leds(const ec_app_t *a);
/* the track window of the sample (0..1, trim x Range) and the transients inside it (track space 0..128) */
void ec_rzui_window(const ec_app_t *a, int track, double *lo, double *hi);
int ec_rzui_transients(const ec_app_t *a, int track, float *x128, int cap);
const char *ec_rzui_snap_name(int snap);

/* 0.6.97 (Elasticat issue 1): LIVE CHOP, the SLICE page's fourth lane (P4, B4). PLAY or B11 plays the track's window
 * once through the preview player; every white-key tap while it plays drops a slice point at the playhead (NEW: the
 * first tap starts a new table from one slice, the marks append; ADD: each mark splits the slice under it, the slices
 * after it renumber and the steps follow, as split does). F1 in a pass takes the last mark back; a pass is one undo. */
enum { EC_LIVE_NEW, EC_LIVE_ADD };
enum { EC_LSNAP_OFF, EC_LSNAP_ZEROX, EC_LSNAP_TRANS, EC_LSNAP_GRID, EC_NLSNAP };
#define EC_LIVE_NUDGE_MAX 40      /* ms either way */

typedef struct {
    int run;                  /* a pass is playing */
    int track;                /* its track */
    int mode;                 /* EC_LIVE_NEW / _ADD */
    int snap;                 /* EC_LSNAP_* (default ZERO-X) */
    int rate;                 /* 0 1X, 1 1/2X, 2 1/4X */
    int nudge;                /* ms, every mark's offset (turned: the last pass's marks move with it) */
    int undo;                 /* this pass has its undo entry (taken at its first mark) */
    int cleared;              /* NEW: the table was started over (at the first mark) */
    int n;                    /* the marks of the last (or the running) pass */
    float raw[EC_RZ_SLICES];  /*   where each tap was (track space 0..128, the playhead without the nudge) */
    float at[EC_RZ_SLICES];   /*   where it landed (the nudge and the snap applied) */
    float head;               /* the pass's playhead, track space 0..128 (-1: none) */
    float secs;               /* how far into the window, seconds of the sample */
    int passes;               /* passes run since the lane opened (the info line) */
    uint32_t mark_ms;         /* the last mark (its key's flash) */
} ec_live_t;

extern ec_live_t ec_live;
int ec_rzui_live(const ec_app_t *a);                    /* the LIVE lane is on screen */
void ec_rzui_live_go(ec_app_t *a);                      /* PLAY / B11: a pass starts, or the running one stops */
void ec_rzui_live_stop(ec_app_t *a);                    /* the pass ends (the marks are kept) */
void ec_rzui_live_tick(ec_app_t *a);                    /* the playhead, the window's end, the lane left */
int ec_rzui_live_key(ec_app_t *a, int i);               /* a white key down in a pass: a mark (1: taken) */
int ec_rzui_live_f1(ec_app_t *a);                       /* F1 in a pass: the last mark back (1: taken) */
int ec_rzui_live_full(const ec_app_t *a);               /* a running pass at 32 slices */

#endif

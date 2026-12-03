/* SPDX-License-Identifier: GPL-3.0-only */
/* 0.6.0: the screens of the modes without param pages of their own (ec_scr_modes.h), in the approved mockups'
 * geometry (host/mock_ux2.c scr_pages, scr_keyboard, scr_crossfader, scr_patterns, scr_app_settings, scr_cat,
 * scr_intro): the 120x120 grid, palette slots only, the kit's header and cells. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ec_gfx.h"
#include "ec_scene.h"
#include "ec_scr_modes.h"
#include "ec_screens.h"
#include "ec_ui_kit.h"

#define W EC_GW
#define H EC_GH
#define R(c, x, y, w, h) ec_gfx_rect((x), (y), (w), (h), (c))
#define F(c, x, y, w, h) ec_gfx_frame((x), (y), (w), (h), (c))
#define T(c, s, x, y, al) ec_gfx_text_al((x), (y), (s), 1, (c), (al))
#define T2(c, s, x, y, al) ec_gfx_text_al((x), (y), (s), 2, (c), (al))

static int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static int iv(const float *v, int id) { return (int)floorf(v[id] + 0.5f); }
static const float *tv(const ec_app_t *a) { return a->proj.pat[a->proj.current].tr[a->track].v; }
static int blink(const ec_app_t *a, uint32_t p) { return (a->ms / p) & 1u; }

static void pat_name(int p, char *b, size_t cap)
{
    snprintf(b, cap, "%c%d", 'A' + p / EC_BANK_PATS, p % EC_BANK_PATS + 1);
}

/* ------------------------------------------------------------------------------------------- the CAT --- */
/* 0.6.1 (docs/UX-V2.md §10 "CAT stage"): the whole screen is the stage (no header, no track keys). Playing, the cat
 * and the fractal follow the transport's clock (5 frames a beat = 10 fps at 120 BPM); stopped, the cat dances on the
 * app's clock at the tempo and the fractal drifts on the CAT's redraw count (pn.cat_n, one per >= 25 ms) */
static void cat_screen(const ec_app_t *a)
{
    const int playing = a->seq.playing;
    const double beats = ec_seq_beats(&a->seq);
    const int frame = playing ? (int)floor(beats * EC_KIT_SPR_FPS / 2.0)
                              : (int)((float)a->ms * 0.001f * (float)EC_KIT_SPR_FPS * a->proj.bpm / 120.0f);
    ec_scr_cat(frame, beats, playing, a->pn.cat_t, a->pn.cat_algo1 - 1, a->pn.cat_seed);
}

/* ------------------------------------------------------------------------------------------- OVERVIEW --- */
/* 0.6.96 (owner, Elasticat issue 3; the "six lanes" mockup): one lane a track, 16 units high, 18 apart under the
 * header: its label (inverted: the track selected; blue: soloed), the trimmed sample's waveform (the range bright, the
 * rest dim; a muted / solo-silenced track all dim), the playing region's edges in blue (loop machines) and the
 * playhead. Positions are fractions of the whole sample, drawn over the trim. W1..W6 as MIX's. */
static void overview_screen(const ec_app_t *a)
{
    const int x0 = 14, x1 = 120;
    int t;
    ec_scr_header(a, ec_mode_name(EC_MODE_OVERVIEW), 0, "");
    for (t = 0; t < EC_NTRACK; t++) {
        const int y = 12 + t * 18, top = y, bot = y + 16;
        const float *v = a->proj.pat[a->proj.current].tr[t].v;
        const int slot = ec_app_track_slot(a, t);
        const ec_ss_sample_t *smp = ec_app_track_sample(a, t);
        const int solo = a->ux.solo >> t & 1u;
        const int silent = v[EC_P_MUTE] > 0.5f || (a->ux.solo && !solo);
        char n[4];
        snprintf(n, sizeof n, "T%d", t + 1);
        if (t == a->track && !a->bus) {
            R(EC_C_L15, 0, top, 12, 16);
            T(EC_C_BG, n, 6, top + 6, EC_AL_CENTER);
        } else
            T(solo ? EC_C_SRC : silent ? EC_C_L5 : EC_C_L12, n, 6, top + 6, EC_AL_CENTER);
        if (!smp || ec_app_track_off(a, t) || slot < 0 || slot >= EC_NSLOT) {   /* SLOT OFF / no sample */
            T(EC_C_L5, "OFF", (x0 + x1) / 2, top + 6, EC_AL_CENTER);
            continue;
        }
        {
            const ec_slot_t *sl = &a->proj.slot[slot];
            const float ts = sl->trim_start, te = sl->trim_end > sl->trim_start + 1e-4f ? sl->trim_end : ts + 1e-4f;
            const float r0 = ts + (te - ts) * ec_seq_value(&a->seq, t, EC_P_RANGE_START) / 128.0f;
            const float r1 = ts + (te - ts) * ec_seq_value(&a->seq, t, EC_P_RANGE_END) / 128.0f;
            const int lw = x1 - x0;
            uint8_t pk[53];
            ec_track_status_t st;
            int c, rs, re;
#define OV_X(f) (x0 + (int)(((f) - ts) / (te - ts) * (float)lw))
            for (c = 0; c < 53; c++) {             /* the trim's peaks from the sample's overview */
                const float f0 = ts + (te - ts) * (float)c / 53.0f, f1 = ts + (te - ts) * (float)(c + 1) / 53.0f;
                int i0 = (int)(f0 * EC_SS_OVERVIEW), i1 = (int)(f1 * EC_SS_OVERVIEW), m = 0, i;
                if (i1 <= i0)
                    i1 = i0 + 1;
                for (i = i0; i < i1 && i < EC_SS_OVERVIEW; i++)
                    if (i >= 0 && smp->overview[i] > m)
                        m = smp->overview[i];
                pk[c] = (uint8_t)m;
            }
            rs = clampi(OV_X(r0 < r1 ? r0 : r1), x0, x1) & ~1;
            re = clampi(OV_X(r0 < r1 ? r1 : r0), x0, x1);
            ec_kit_wave(pk, 53, x0, x1, top, bot, silent ? EC_C_L5 : EC_C_L15, EC_C_L3, rs, re);
            ec_dsp_track_status(a->dsp, t, &st);
            {
                const int m = (int)floorf(v[EC_P_MACHINE] + 0.5f);
                if ((m == EC_MACH_LOOP || m == EC_MACH_LOOP_TRIG) && st.region_end > st.region_start) {
                    R(EC_C_SRC, clampi(OV_X(st.region_start), x0, x1 - 2) & ~1, top, 2, 16);
                    R(EC_C_SRC, clampi(OV_X(st.region_end) - 2, x0, x1 - 2) & ~1, top, 2, 16);
                }
            }
            if (a->seq.playing && st.reader_on)
                R(EC_C_ACC, clampi(OV_X(st.pos_sample), x0, x1 - 2) & ~1, top, 2, 16);
#undef OV_X
        }
    }
}

/* ------------------------------------------------------------------------------------------- PAGES --- */
static void pages_screen(const ec_app_t *a)
{
    const ec_ptrack_t *tr = &a->proj.pat[a->proj.current].tr[a->track];
    const int len = ec_seq_pattern_steps(&a->seq, a->track);
    const int pages = (len + 15) / 16;
    const int play = ec_seq_step(&a->seq, a->track);
    const int first = clampi(a->step_page - 1, 0, pages > 4 ? pages - 4 : 0);
    ec_page_t pg;
    char r[8], lp[12], ri[20];
    int p, j;
    pat_name(a->proj.current, r, sizeof r);
    ec_pn_loop_text(lp, sizeof lp);                /* 0.6.14 (owner): the loop is not a knob's: the header, not a cell */
    snprintf(ri, sizeof ri, "%s LOOP %s", r, lp);
    ec_scr_header(a, ec_mode_name(EC_MODE_PAGES), a->step_page + 1, ri);
    for (p = first; p < first + 4 && p < pages; p++) {
        const int y = 13 + (p - first) * 15, sel = p == a->step_page;
        const int loop = ec_e5_page_in_loop(&a->proj, a->track, p, pages);
        const int cut = a->pn.clip_state != EC_CLIP_EMPTY && a->pn.clip_kind == EC_CK_PAGE && a->pn.clip_from == p;
        char n[4];
        snprintf(n, sizeof n, "%d", p + 1);
        if (sel) {                                 /* 0.6.1: 2 units round the number */
            R(EC_C_L15, 2, y - 1, 11, 14);
            T2(EC_C_BG, n, 8, y + 1, EC_AL_CENTER);
        } else
            T2(loop ? EC_C_L12 : EC_C_L5, n, 8, y + 1, EC_AL_CENTER);
        if (loop)
            R(EC_C_ACC, 14, y, 2, 12);             /* in the loop */
        for (j = 0; j < 16; j++) {
            const int idx = p * 16 + j, x = 18 + j * 6 + (j / 4);
            const int on = idx < len && (tr->steps[idx].trig || tr->steps[idx].slices);
            int c = on ? (loop ? EC_C_L12 : EC_C_L5) : EC_C_L3;
            if (idx == play && (a->seq.playing || a->seq.paused))
                c = EC_C_ACC;
            if (cut)
                c = blink(a, 120) ? EC_C_ACC : c;
            R(c, x, y + (on ? 1 : 8), 4, on ? 10 : 3);   /* 0.6.1: 2-unit gaps */
        }
    }
    if (pages > 4) {                               /* where the window is */
        R(EC_C_L3, W - 2, 13, 2, 57);
        R(EC_C_L12, W - 2, 13 + 57 * first / pages, 2, 57 * 4 / pages);
    }
    ec_app_page(a, &pg);
    ec_scr_cells(a, &pg);
}

/* ------------------------------------------------------------------------------------------- KEYBOARD --- */
/* 0.6.65: the note a drawn key stands for: IN SCALE its scale note, else its place on the keybed (chromatic), whatever
 * the black keys play (the STEP layer's scale notes are on them, not drawn) */
static int disp_semis(const ec_app_t *a, int k)
{
    if (ec_kb_scale_layout())
        return ec_kb_semis(k);
    return k - 7 + 12 * a->pn.oct;
}

static void keyboard_screen(const ec_app_t *a)
{
    const float *v = tv(a);
    const ec_ptrack_t *tr = &a->proj.pat[a->proj.current].tr[a->track];
    const int m = iv(v, EC_P_MACHINE);
    const int slice = !a->bus && m >= EC_MACH_GRID_SLICE && m <= EC_MACH_RAZOR_POLY;
    const int len = ec_seq_pattern_steps(&a->seq, a->track);
    const ec_ss_sample_t *smp = a->bus ? 0 : ec_app_track_sample(a, a->track);
    const int tpage = a->pn.target ? (a->pn.target - 1) / 16 : a->step_page;
    const int tint = a == &ec_app && ec_lp_step_layer() ? EC_C_SPECIAL
                     : a == &ec_app && ec_lp_first() >= 0 ? EC_C_ALERT : EC_C_SRC;   /* 0.6.14: as LOOP ENGINE's */
    ec_page_t pg;
    char b[24], pgs[8];
    int i;
    snprintf(pgs, sizeof pgs, "%d", a->pn.kb_bank + 1);
    ec_scr_header(a, ec_mode_name(EC_MODE_KEYBOARD), slice ? a->pn.kb_bank + 1 : 0, ec_machine_name(m));
    if (a->pn.lanes) {                             /* 0.6.102: LANES (the keys play as ever) */
        ec_scr_lanes(a, 1, 0, tint);
        ec_app_page(a, &pg);
        if (a == &ec_app && ec_lp_b11_held() && !a->bus)
            ec_scr_pages_panel(a);
        else
            ec_scr_cells(a, &pg);
        return;
    }
    snprintf(b, sizeof b, "OCT %+d", a->pn.oct);
    T(EC_C_L8, b, W - 2, 13, EC_AL_RIGHT);
    if (slice) {
        const int cnt = clampi(iv(v, EC_P_SLICE_COUNT), 1, 32), sel = clampi(iv(v, EC_P_SLICE_INDEX), 1, cnt);
        const int sx = 2 + 112 * (sel - 1) / cnt, ex = 2 + 112 * sel / cnt;
        snprintf(b, sizeof b, "SLICE %d/%d", sel, cnt);
        T(EC_C_L15, b, 2, 13, EC_AL_LEFT);
        R(EC_C_L3, sx, 20, ex - sx, 30);
        if (smp)
            ec_kit_wave(smp->overview, EC_SS_OVERVIEW, 2, 114, 20, 50, EC_C_L15, EC_C_L8, sx, ex);
        if (a == &ec_app && ec_lp_b11_held() && !a->bus) {   /* 0.6.58 (owner): B11 held: the pads' bank (1-16 /
                                                    * 17-32), a bar under its slices, as LOOP ENGINE shows it */
            const int lo = a->pn.zoom_half ? 16 : 0, hi = cnt < lo + 16 ? cnt : lo + 16;
            if (hi > lo) {
                const int bx = (2 + 112 * lo / cnt) & ~1, be = ((2 + 112 * hi / cnt) + 1) & ~1;
                R(ec_lp_step_layer() ? EC_C_SPECIAL : ec_lp_first() >= 0 ? EC_C_ALERT : EC_C_SRC, bx, 52, be - bx, 2);
            }
        }
        for (i = 0; i <= cnt; i++) {               /* the slices (an even grid; RAZOR's own points on FILE): */
            const int x = 2 + 112 * i / cnt, edge = i == sel - 1 || i == sel;   /* 2 units; too many: the selected's */
            if (edge || cnt <= 112 / 6)
                R(edge ? EC_C_ACC : EC_C_L5, x > 112 ? 112 : x, 18, 2, 34);
        }
    } else {                                       /* a keyboard (0.6.14, owner: whole keys filled, in the mode's
                                                    * colour: blue LIVE, red with steps selected, yellow on the STEP
                                                    * layer; the selected steps' notes white) */
        static const int GAP[11] = {0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14};
        const int lit = ec_kb_lit_key();
        int k;
        const int sl = a == &ec_app && ec_kb_scale_layout();   /* 0.6.62 (owner): IN SCALE: 16 keys, no sharps */
        {
            char nm[24];
            const int scl = (int)floorf(v[EC_P_KB_SCALE] + 0.5f);
            if (a->bus)
                snprintf(nm, sizeof nm, "TRACKS ONLY");
            else if (scl <= 1)
                snprintf(nm, sizeof nm, "KEYS");
            else {
                char sc[12], rt[8];
                ec_param_format(EC_P_KB_SCALE, v[EC_P_KB_SCALE], 0, sc, sizeof sc);
                ec_param_format(EC_P_KB_ROOT, v[EC_P_KB_ROOT], 0, rt, sizeof rt);
                snprintf(nm, sizeof nm, "%s %s", rt, sc);
            }
            T(EC_C_L15, nm, 2, 13, EC_AL_LEFT);
        }
        for (i = 0; i < 16; i++)                   /* the naturals (0.6.1: 2-unit gaps); 0.6.68: plain, the scale is
                                                    * the boxes below */
            R(EC_C_L12, 3 + i * 7, 20, 5, 30);
        for (i = 0; i < 11 && !sl; i++)            /* the sharps between the naturals (F# G# A# C# D#) */
            R(EC_C_BLACK, 3 + GAP[i] * 7 + 4, 20, 4, 18);
        {                                          /* 0.6.68 (owner): a box at the foot of each key in the scale:
                                                    * the lock colour, the root blue (no scale: the root only); 0.6.71: drawn first, a
                                                    * key sounding fills over it */
            const int scl = (int)floorf(v[EC_P_KB_SCALE] + 0.5f), root = a == &ec_app ? ec_kb_root() : 0;
            for (k = 0; k < EC_NKEY; k++) {
                const int lo = ec_key_lower(k), up = ec_key_upper(k), sm = disp_semis(a, k);
                int c;
                if (sm == EC_KB_NONE || (lo < 0 && (sl || up < 0 || up >= 11)))
                    continue;
                if (((sm - root) % 12 + 12) % 12 == 0)
                    c = EC_C_SRC;
                else if (a == &ec_app && scl > 1 && ec_kb_in_scale(sm))
                    c = EC_C_LOCK;                 /* 0.6.70 (owner): the parameter locks' colour */
                else
                    continue;
                if (lo >= 0)
                    R(c, 3 + lo * 7, 45, 5, 5);
                else
                    R(c, 3 + GAP[up] * 7 + 4, 34, 4, 4);
            }
        }
        for (k = 0; k < EC_NKEY; k++) {            /* each key: sounding = the mode's colour; a selected step's note =
                                                    * white (its PITCH lock) */
            const int lo = ec_key_lower(k), up = ec_key_upper(k);
            int c = -1, j;
            if (a == &ec_app && ec_lp_sel_mode() && ec_lp_first() >= 0)
                for (j = 0; j < len && c < 0; j++)
                    if (ec_lp_is_sel(j)) {
                        float x1;
                        if (ec_step_lock_get(&tr->steps[j], EC_P_NOTE, &x1) && (int)floorf(x1 + 0.5f) == disp_semis(a, k))
                            c = EC_C_L15;
                    }
            if (k == lit && c < 0)
                c = tint;
            if (c < 0)
                continue;
            if (lo >= 0)
                R(c, 3 + lo * 7, 20, 5, 30);
            else if (up >= 0 && up < 11)
                R(c, 3 + GAP[up] * 7 + 4, 20, 4, 18);
        }
    }
    if (!a->bus)                                   /* 0.6.73 (owner): LOOP ENGINE's own strip, every step in the
                                                    * layer's colour: blue LIVE, red steps selected, yellow STEP
                                                    * layer (the selected steps white) */
        ec_scr_loop_steps(a, tint);
    (void)tpage;
    ec_app_page(a, &pg);
    if (a == &ec_app && ec_lp_b11_held() && !a->bus)   /* 0.6.14: B11 held: the pages panel */
        ec_scr_pages_panel(a);
    else
        ec_scr_cells(a, &pg);
}

/* ------------------------------------------------------------------------------------------- CROSSFADER --- */
static void xfd_screen(const ec_app_t *a)
{
    static const char *const G[4] = {"INST", "FAST", "MED", "SLOW"};
    const float pos = a->proj.e5.sc.pos;
    const int x0 = 16, len = 88, kx = x0 + (int)(len * pos + 0.5f);
    const ec_scenes_t *sc = &a->proj.e5.sc;
    ec_page_t pg;
    char b[12];
    int i;
    ec_scr_header(a, ec_cat_tag(EC_CAT_XFD), 0, G[a->pn.as.glide & 3]);
    T2(a->e5.anchor == 1 ? EC_C_LOCK : EC_C_L15, "A", 3, 22, EC_AL_LEFT);
    T2(a->e5.anchor == 2 ? EC_C_LOCK : EC_C_L15, "B", W - 3, 22, EC_AL_RIGHT);
    R(EC_C_L3, x0, 26, len, 3);
    R(EC_C_L8, x0, 26, kx - x0, 3);
    if (a->e5.gliding) {                           /* gliding to the held key */
        const int tx = x0 + (int)(len * a->e5.glide_target + 0.5f);
        for (i = kx < tx ? kx + 5 : tx; i + 1 < (kx < tx ? tx : kx - 4); i += 4)
            R(EC_C_ACC, i, 26, 2, 3);
    }
    R(EC_C_L15, kx - 2, 20, 5, 15);
    for (i = 0; i < 12; i++) {                     /* W1..W12 */
        const int held = a->pn.xf_key == i;
        R(held ? EC_C_ACC : EC_C_L5, x0 + i * 8 - (i == 11 ? 1 : 0), 39, 2, held ? 5 : 3);
    }
    snprintf(b, sizeof b, "%d", (int)floorf(pos * 127.0f + 0.5f));
    T2(EC_C_L15, b, clampi(kx, 12, W - 12), 47, EC_AL_CENTER);
    snprintf(b, sizeof b, "%d", ec_scene_count(sc, 0));
    T2(EC_C_L8, b, 3, 62, EC_AL_LEFT);
    snprintf(b, sizeof b, "%d", ec_scene_count(sc, 1));
    T2(EC_C_L8, b, W - 3, 62, EC_AL_RIGHT);
    for (i = 0; i < 4; i++)                        /* W13..W16: the glide times */
        R(i == (a->pn.as.glide & 3) ? EC_C_L15 : EC_C_L3, 40 + i * 11, 64, 9, 6);
    ec_app_page(a, &pg);
    ec_scr_cells(a, &pg);
}

/* ------------------------------------------------------------------------------------------- PATTERNS --- */
static void patterns_screen(const ec_app_t *a)
{
    static const char *const Q[] = {"SEQ", "JUMP", "START", "TEMP"};
    const int bank = a->pn.bank;
    ec_page_t pg;
    char r[16], pgs[4];
    int i;
    snprintf(r, sizeof r, "Q %s", Q[clampi(a->proj.quant, 1, 4) - 1]);
    snprintf(pgs, sizeof pgs, "%c", 'A' + bank);
    {
        char t[24];
        const char *n = ec_e5_pattern_name(a->proj.current);
        snprintf(t, sizeof t, "%s", n[0] ? n : ec_cat_tag(EC_CAT_PAT));
        ec_scr_header_s(a, t, pgs, r);             /* 0.6.1: the shared header (messages, held keys) */
    }
    for (i = 0; i < 16; i++) {
        const int p = ec_pat_index(bank, i), col = i % 4, row = i / 4, x = 2 + col * 29, y = 11 + row * 15, w = 27,
                  h = 14;                          /* 0.6.1: 2 units round the name */
        const int cut = a->pn.clip_state != EC_CLIP_EMPTY && a->pn.clip_kind == EC_CK_PATTERN && a->pn.clip_from == p;
        char n[8];
        pat_name(p, n, sizeof n);
        if (p == a->proj.current) {
            R(EC_C_L15, x, y, w, h);
            T2(EC_C_BG, n, x + w / 2, y + 2, EC_AL_CENTER);
        } else if (p == a->seq.pending) {
            R(blink(a, 120) ? EC_C_ACC : EC_C_L5, x, y, w, h);
            T2(EC_C_BG, n, x + w / 2, y + 2, EC_AL_CENTER);
        } else {                                   /* 0.6.1: a dim block (a 2-unit frame would cut the name) */
            if (cut && blink(a, 120))
                R(EC_C_ACC, x, y, w, h);
            else if (a->proj.pat[p].used)
                R(EC_C_L3, x, y, w, h);
            T2(cut && blink(a, 120) ? EC_C_BG : a->proj.pat[p].used ? EC_C_L12 : EC_C_L5, n, x + w / 2, y + 2,
               EC_AL_CENTER);
        }
    }
    {   /* to the launch: the global cycle (a pending switch engages at its end) */
        const int gl = clampi(a->proj.glen, 1, 256);
        const int pos = a->seq.playing || a->seq.paused ? a->seq.global_pos : 0;
        R(EC_C_L3, 2, 71, W - 4, 2);
        R(a->seq.pending >= 0 ? EC_C_ACC : EC_C_L8, 2, 71, (W - 4) * (pos + 1) / gl, 2);
    }
    ec_app_page(a, &pg);
    ec_scr_cells(a, &pg);
}

/* ------------------------------------------------------------------------------------------- APP SETTINGS --- */
static void appset_screen(const ec_app_t *a)
{
    static char val[EC_AS_NROW][16];
    ec_kit_row_t rows[EC_AS_NROW];
    int ys[EC_AS_NROW];
    const int midi = a->pn.as_row >= EC_AS_MIDI0;  /* 0.6.104: two pages, SETTINGS and MIDI (ALGO: the other) */
    const int r0 = midi ? EC_AS_MIDI0 : 0, n = midi ? EC_AS_NROW - EC_AS_MIDI0 : EC_AS_MIDI0;
    int i;
    memset(rows, 0, sizeof rows);
    for (i = 0; i < n; i++) {
        ec_as_row_value(r0 + i, val[i], sizeof val[i]);
        rows[i].label = ec_as_row_label(r0 + i);
        rows[i].value = val[i];
    }
    if (!midi)
        rows[EC_AS_THEME].two = 1;                  /* 0.6.1: the theme's name on its own line (long names fit) */
    ec_scr_header(a, midi ? "APP/MIDI" : "APP/SETTINGS", 0, "");
    ec_kit_list(rows, n, a->pn.as_row - r0, 12, H, ys);
    if (!midi && ys[EC_AS_THEME] >= 0)              /* THEME: the six after its label, the current one marked */
        for (i = 0; i < ec_gfx_themes(); i++)
            R(i == a->pn.as.theme ? EC_C_L15 : EC_C_L5, 32 + i * 6, ys[EC_AS_THEME] + 3, 4,
              i == a->pn.as.theme ? 6 : 4);
}

/* ------------------------------------------------------------------------------------------- dispatch --- */
int ec_scr_modes_full(const ec_app_t *a)
{
    if (a->pn.as_open) {
        appset_screen(a);
        return 1;
    }
    if (a->pn.rs_open) {                           /* the record settings (hold REC) */
        ec_scr_record(a);
        return 1;
    }
    if (a->pn.cat && !a->settings) {
        cat_screen(a);
        return 1;
    }
    if (a->settings)
        return 0;
    switch (a->scr) {
    case EC_MODE_PAGES: pages_screen(a); return 1;
    case EC_MODE_OVERVIEW: overview_screen(a); return 1;   /* 0.6.96 */
    case EC_MODE_KEYBOARD: keyboard_screen(a); return 1;
    case EC_MODE_PROJECTS: ec_scr_projects(a); return 1;   /* 0.6.42 */
    case EC_MODE_SAMPLER:                          /* (FILE held: the recorder's setup, 0.4's REC pop-up) */
        if (a->rec.open)
            ec_scr_rec(a);
        else
            ec_scr_sampler(a);
        return 1;
    default: break;
    }
    if (a->scr)
        return 0;
    switch (a->cat) {
    case EC_CAT_XFD: xfd_screen(a); return 1;
    case EC_CAT_PAT: patterns_screen(a); return 1;
    default: return 0;
    }
}


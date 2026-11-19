/* SPDX-License-Identifier: GPL-3.0-only */
/* E3 screens: FILE / RAZOR (design/mockup/Display.dc.html mode "razor" on the 120x120 grid, Razor.dc.html) and the
 * neighbor machine's routing view on SRC. Same grid, palette and font as ec_screens.c. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ec_gfx.h"
#include "ec_razor_ui.h"
#include "ec_screens.h"
#include "ec_ui_kit.h"

#define W EC_GW
#define R(c, x, y, w, h) ec_gfx_rect((x), (y), (w), (h), (c))
#define T(c, s, x, y, al) ec_gfx_text_al((x), (y), (s), 1, (c), (al))
#define T2(c, s, x, y, al) ec_gfx_text_al((x), (y), (s), 2, (c), (al))
#define TW(s) (ec_gfx_text_w((s), 1))

static int iv(const float *v, int id) { return (int)floorf(v[id] + 0.5f); }
static const float *tv(const ec_app_t *a) { return a->proj.pat[a->proj.current].tr[a->track].v; }

/* the visible part of track space at the zoom: centred on the last edited point, else the selected slice */
static void view(const ec_app_t *a, float *v0, float *v1)
{
    const ec_razor_t *rz = ec_rzui_view(a);   /* 0.6.56: a grid track: its grid */
    const int k = ec_rzui.sel - 1;
    const float w = 128.0f / (float)ec_rzui.zoom;
    float c = ec_rzui.focus >= 0 && ec_rzui.focus_slice == ec_rzui.sel ? ec_rzui.focus
                                                                         : 0.5f * (rz->start[k] + rz->end[k]);
    float a0 = c - 0.5f * w;
    if (a0 < 0)
        a0 = 0;
    if (a0 + w > 128)
        a0 = 128 - w;
    *v0 = a0;
    *v1 = a0 + w;
}

/* which slice a track-space point is in (the last one that holds it), 0 none */
static int slice_at(const ec_razor_t *rz, int count, float x)
{
    int k, hit = 0;
    for (k = 0; k < count; k++)
        if (x >= rz->start[k] && x < rz->end[k])
            hit = k + 1;
    return hit;
}

/* 0.6.97 (Elasticat issue 1): LIVE CHOP, the SLICE page's P4: the whole window (no zoom), the slices' edges dark
 * behind the wave. A pass: the header bar on the accent (ALERT at 32 slices), the slice being cut a cream block up to
 * the playhead, what is still to come dim, ADD's new marks accent lines. Between passes: the selected slice's block,
 * every slice number that fits. */
static void live_screen(const ec_app_t *a, const ec_page_t *pg)
{
    const ec_razor_t *rz = ec_rzui_view(a);
    const ec_ss_sample_t *smp = ec_app_track_sample(a, a->track);
    const int run = ec_live.run;
    const int fresh = run && ec_live.mode == EC_LIVE_NEW && !ec_live.cleared;   /* NEW before its first mark: drawn
                                                    * as one slice (the table starts over at the first tap) */
    const int count = fresh ? 1 : ec_rzui_count(a);
    const int top = 22, bot = 57, x0 = 2, x1 = W - 2, span = x1 - x0;
    const float head = run ? ec_live.head : -1.0f;
    char t[32], r[16];
    double lo, hi;
    int k, cur, sel = ec_rzui.sel < 1 ? 1 : ec_rzui.sel > count ? count : ec_rzui.sel;
#define PX(x) (x0 + (int)((x) / 128.0f * (float)span))
    cur = fresh ? 1 : run ? slice_at(rz, count, head < 128 ? head : 127.99f) : sel;
    if (run)
        snprintf(r, sizeof r, "MARK %02d", ec_live.n);
    else if (ec_live.passes)
        snprintf(r, sizeof r, "%d SLICES", count);
    else
        snprintf(r, sizeof r, "READY");
    ec_scr_header_page(a, run ? "LIVE CHOP" : "FILE/LIVE", 2, r);
    if (run && !ec_hdr_custom()) {                 /* a pass: the title bar on the accent, ALERT when full */
        const int full = ec_rzui_live_full(a);
        R(full ? EC_C_ALERT : EC_C_ACC, 14, 0, W - 14 - 11, 10);
        T(EC_C_BG, "LIVE CHOP", 17, 3, EC_AL_LEFT);
        if (full)
            snprintf(r, sizeof r, "FULL %d", EC_RZ_SLICES);
        T(EC_C_BG, r, W - 14, 3, EC_AL_RIGHT);
    }
    if (run) {
        snprintf(t, sizeof t, "SLICES %02d/%02d", count, EC_RZ_SLICES);
        T(EC_C_L8, t, 2, 13, EC_AL_LEFT);
        snprintf(r, sizeof r, "%.2fS", (double)ec_live.secs);
        T(EC_C_L15, r, W - 2, 13, EC_AL_RIGHT);
    } else if (!ec_live.passes) {
        T(EC_C_L8, "PLAY/B11 GO", 2, 13, EC_AL_LEFT);
        T(EC_C_L8, "KEYS MARK", W - 2, 13, EC_AL_RIGHT);
    } else {
        snprintf(t, sizeof t, "SLICE %02d/%02d", sel, count);
        T(EC_C_L8, t, 2, 13, EC_AL_LEFT);
        T(EC_C_L8, "PLAY AGAIN", W - 2, 13, EC_AL_RIGHT);
    }
    ec_rzui_window(a, a->track, &lo, &hi);
    if (!smp) {
        ec_gfx_dots_h(x0, x1, (top + bot) / 2, 2, EC_C_L3);
        T2(EC_C_L5, "NO SAMPLE", W / 2, top + 10, EC_AL_CENTER);
    } else {
        const int mid = (top + bot) / 2, half = (bot - top) / 2;
        const double f0 = lo * smp->frames, f1 = hi * smp->frames;
        float b0 = 0, b1 = 0;                      /* the cream block (track space) */
        int c;
        if (cur >= 1) {
            b0 = fresh ? 0 : rz->start[cur - 1];
            b1 = run ? head : rz->end[cur - 1];
        }
        if (b1 > b0)
            R(EC_C_L15, PX(b0), top - 2, PX(b1) - PX(b0), bot - top + 4);
        for (k = 1; k < count; k++) {              /* the edges, dark, behind the wave */
            const int px = PX(rz->start[k]);
            if (k == cur - 1 || k == cur)
                continue;
            R(EC_C_L3, px & ~1, top - 2, 2, bot - top + 6);
        }
        for (c = 0; c + 1 < span; c += 2) {
            const double a0 = f0 + (f1 - f0) * c / span, a1 = f0 + (f1 - f0) * (c + 2) / span;
            uint32_t i0 = a0 < 0 ? 0 : (uint32_t)a0, i1 = a1 < 0 ? 0 : (uint32_t)a1, i, step;
            const float x = 128.0f * ((float)c + 1.0f) / (float)span;
            const int sl = slice_at(rz, count, x);
            int pk = 0, h, col;
            if (i1 >= smp->frames)
                i1 = smp->frames - 1;
            if (i1 < i0)
                i1 = i0;
            step = (i1 - i0) / 24 + 1;
            for (i = i0; i <= i1; i += step) {
                int l = smp->data[2 * (size_t)i], rr = smp->data[2 * (size_t)i + 1];
                l = l < 0 ? -l : l;
                rr = rr < 0 ? -rr : rr;
                pk = l > pk ? l : pk;
                pk = rr > pk ? rr : pk;
            }
            h = (int)((long)pk * (half - 1) / 32768);
            if (x >= b0 && x < b1)
                col = EC_C_BG;                     /* (inside the cream block) */
            else if (run)
                col = x > head ? EC_C_L5 : EC_C_L12;   /* still to come: dim */
            else
                col = !sl || rz->mute[sl - 1] ? EC_C_L5 : EC_C_L12;
            ec_gfx_rect(x0 + c, mid - h, 2, 2 * h + 2, col);
        }
        if (run && ec_live.mode == EC_LIVE_ADD)    /* ADD: this pass's marks, accent lines in front */
            for (k = 0; k < ec_live.n; k++)
                R(EC_C_ACC, PX(ec_live.at[k]), top - 2, 1, bot - top + 4);
        if (run)
            ec_kit_playhead(PX(head) > x1 - 2 ? x1 - 2 : PX(head), top - 2, bot + 2);
        int all = 1;                               /* the numbers: all of them when every one fits, else the current */
        for (k = 0; k < count && all; k++) {
            char n[4];
            snprintf(n, sizeof n, "%d", k + 1);
            if (PX(run && k == cur - 1 ? head : rz->end[k]) - PX(fresh ? 0 : rz->start[k]) < TW(n) + 2 &&
                !(run && rz->start[k] > head) && k != cur - 1)
                all = 0;
        }
        for (k = 0; k < count; k++) {             /* the slice numbers, where they fit */
            char n[4];
            const int pa = PX(fresh ? 0 : rz->start[k]), pb = PX(run && k == cur - 1 ? head : rz->end[k]);
            int col = k == cur - 1 ? EC_C_L15 : EC_C_L8, j;
            snprintf(n, sizeof n, "%d", k + 1);
            if (pb - pa < TW(n) + 2 || (run && rz->start[k] > head) || (!all && k != cur - 1))
                continue;
            if (run && ec_live.mode == EC_LIVE_ADD)
                for (j = 0; j < ec_live.n; j++)
                    if (fabsf(ec_live.at[j] - rz->start[k]) < 1e-3f && k != cur - 1)
                        col = EC_C_ACC;
            T(col, n, (pa + pb) / 2 + 1, bot + 5, EC_AL_CENTER);
        }
    }
    {                                              /* the pads strip: this bank (a pass: every cell, the free ones dark) */
        const float cw = (float)(W - 4) / 16.0f;
        const int bank = cur > 0 ? (cur - 1) / 16 : 0;
        for (k = 0; k < 16; k++) {
            const int sl = bank * 16 + k + 1, x = (int)(2 + k * cw + 0.5f), w = (int)(cw + 0.5f) - 2;
            if (sl == cur)
                R(EC_C_L15, x, 69, w, 3);
            else if (sl <= count && !(run && ec_live.mode == EC_LIVE_NEW && sl > cur))
                R(rz->mute[sl - 1] ? EC_C_L3 : EC_C_L8, x, 70, w, 2);
            else if (run)
                R(EC_C_L3, x, 70, w, 2);
        }
    }
#undef PX
    ec_scr_cells(a, pg);
}

void ec_scr_razor(const ec_app_t *a, const ec_page_t *pg)
{
    if (ec_rzui_live(a)) {                         /* 0.6.97: LIVE CHOP */
        live_screen(a, pg);
        return;
    }
    const ec_razor_t *rz = ec_rzui_view(a);   /* 0.6.56: a grid track: its grid */
    const ec_ss_sample_t *smp = ec_app_track_sample(a, a->track);
    const int count = ec_rzui_count(a);
    const int sel = ec_rzui.sel < 1 ? 1 : ec_rzui.sel > count ? count : ec_rzui.sel;
    const int top = 22, bot = 57, x0 = 2, x1 = W - 2;
    const int razor = ec_razor_is_razor(iv(tv(a), EC_P_MACHINE));
    char t[32], r[16];
    float v0, v1;
    double lo, hi;
    int k;
    snprintf(r, sizeof r, "ZOOM %dX", ec_rzui.zoom);
    ec_scr_header_page(a, "FILE/SLICE", 2, r);   /* 0.6.15 (owner): SLICE */
    snprintf(t, sizeof t, "SLICE %02d/%02d", sel, count);
    T(razor ? EC_C_L15 : EC_C_L8, t, 2, 13, EC_AL_LEFT);
    snprintf(r, sizeof r, "SNAP %s", ec_rzui_snap_name(rz->snap));
    T(EC_C_L8, r, W - 2, 13, EC_AL_RIGHT);
    (void)razor;  /* (the table is edited for any track; only the slice machines play it: the caption dim then) */
    view(a, &v0, &v1);
    ec_rzui_window(a, a->track, &lo, &hi);
    if (!smp) {
        ec_gfx_dots_h(x0, x1, (top + bot) / 2, 2, EC_C_L3);
        T2(EC_C_L5, "NO SAMPLE", W / 2, top + 10, EC_AL_CENTER);
    } else {
        /* the waveform, read from the sample: peak |L,R| per 2-unit column (0.6.1), at least 2 high */
        const int px0 = x0, pcols = x1 - x0, mid = (top + bot) / 2, half = (bot - top) / 2;
        const double f0 = (lo + (hi - lo) * v0 / 128.0) * smp->frames, f1 = (lo + (hi - lo) * v1 / 128.0) * smp->frames;
        int sx = x0 + (int)((rz->start[sel - 1] - v0) / (v1 - v0) * (float)(x1 - x0));
        int ex = x0 + (int)((rz->end[sel - 1] - v0) / (v1 - v0) * (float)(x1 - x0));
        int c;
        sx = sx < x0 ? x0 : sx;
        ex = ex > x1 ? x1 : ex;
        if (ex > sx)
            R(EC_C_L15, sx, top - 2, ex - sx, bot - top + 4);   /* the selected slice: a cream block (mockup) */
        else
            ec_gfx_dots_h(x0, x1, mid, 2, EC_C_L3);
        for (k = 0; k < count; k++) {              /* 0.6.15 (owner): the other slices' edges behind the wave, dark */
            const float e[2] = {rz->start[k], rz->end[k]};
            int j;
            if (k == sel - 1)
                continue;
            for (j = 0; j < 2; j++) {
                const int px = x0 + (int)((e[j] - v0) / (v1 - v0) * (float)(x1 - x0));
                if (j == 1 && k + 1 < count && fabsf(rz->start[k + 1] - e[1]) < 0.02f)
                    continue;
                if (px >= x0 && px <= x1)
                    R(EC_C_L3, px & ~1, top - 2, 2, bot - top + 6);
            }
        }
        for (c = 0; c + 1 < pcols; c += 2) {
            const double a0 = f0 + (f1 - f0) * c / pcols, a1 = f0 + (f1 - f0) * (c + 2) / pcols;
            uint32_t i0 = a0 < 0 ? 0 : (uint32_t)a0, i1 = a1 < 0 ? 0 : (uint32_t)a1, i, step;
            const float x = v0 + (v1 - v0) * ((float)c + 1.0f) / (float)pcols;
            const int sl = slice_at(rz, count, x);
            int pk = 0, h;
            int col;
            if (i1 >= smp->frames)
                i1 = smp->frames - 1;
            if (i1 < i0)
                i1 = i0;
            step = (i1 - i0) / 24 + 1;
            for (i = i0; i <= i1; i += step) {
                int l = smp->data[2 * (size_t)i], rr = smp->data[2 * (size_t)i + 1];
                l = l < 0 ? -l : l;
                rr = rr < 0 ? -rr : rr;
                if (l > pk)
                    pk = l;
                if (rr > pk)
                    pk = rr;
            }
            h = (int)((long)pk * (half - 1) / 32768);
            col = sl == sel ? EC_C_BG : !sl || rz->mute[sl - 1] ? EC_C_L5 : EC_C_L12;
            ec_gfx_rect(px0 + c, mid - h, 2, 2 * h + 2, col);
        }
        {                                          /* the selected slice's edges, in front */
            const float e[2] = {rz->start[sel - 1], rz->end[sel - 1]};
            int j;
            for (j = 0; j < 2; j++) {
                const int px = x0 + (int)((e[j] - v0) / (v1 - v0) * (float)(x1 - x0));
                if (px >= x0 && px <= x1)
                    R(EC_C_L15, px & ~1, top - 2, 2, bot - top + 6);
            }
        }
        /* the transients at the chop sensitivity: ticks over the waveform, only while SENS is being turned (0.6.15:
         * they were noise the rest of the time) */
        if (ec_rzui.sens_ms && a->ms - ec_rzui.sens_ms < 1500) {
            float tr[EC_RZ_ONSET_WINDOWS];
            const int n = ec_rzui_transients(a, a->track, tr, EC_RZ_ONSET_WINDOWS);
            for (k = 0; k < n; k++) {
                const int px = x0 + (int)((tr[k] - v0) / (v1 - v0) * (float)(x1 - x0));
                if (px >= x0 && px < x1)
                    R(EC_C_L8, px, top - 4, 2, 2);
            }
        }
        /* the sounding voices */
        {
            ec_track_status_t st;
            ec_dsp_track_status(a->dsp, a->track, &st);
            for (k = 0; k < st.voices && k < EC_MAX_VOICES_TRACK; k++) {
                const double x = (st.voice_pos[k] - lo) / (hi - lo) * 128.0;
                const int px = x0 + (int)((x - v0) / (v1 - v0) * (float)(x1 - x0));
                if (px >= x0 && px < x1)
                    ec_kit_playhead(px, top - 1, bot + 1);
            }
        }
        /* the slice numbers, where they fit (the selected one always) */
        for (k = 0; k < count; k++) {
            char n[4];
            const float c0 = rz->start[k] > v0 ? rz->start[k] : v0, c1 = rz->end[k] < v1 ? rz->end[k] : v1;
            const int px0s = x0 + (int)((c0 - v0) / (v1 - v0) * (float)(x1 - x0));
            const int px1s = x0 + (int)((c1 - v0) / (v1 - v0) * (float)(x1 - x0));
            snprintf(n, sizeof n, "%d", k + 1);
            if (c1 <= c0)
                continue;
            if (k == sel - 1)                      /* 0.6.15: only the selected slice's number (the rest was noise) */
                T(EC_C_L15, n, (px0s + px1s) / 2, bot + 5, EC_AL_CENTER);
        }
    }
    /* the zoom window over the whole track (zoomed in) */
    if (ec_rzui.zoom > 1) {
        const int zx = x0 + (int)(v0 / 128.0f * (float)(x1 - x0)), zw = (int)((v1 - v0) / 128.0f * (float)(x1 - x0));
        R(EC_C_L3, x0, 67, x1 - x0, 2);
        R(EC_C_L12, zx, 66, zw > 2 ? zw : 2, 3);
    }
    /* the pads: this bank of 16 slices on the lower keys */
    {
        const float cw = (float)(W - 4) / 16.0f;
        const int bank = (sel - 1) / 16;
        uint32_t on = a->seq.tr[a->track].pads;
        for (k = 0; k < 16; k++) {
            const int s = bank * 16 + k + 1, x = (int)(2 + k * cw + 0.5f), w = (int)(cw + 0.5f) - 2;
            if (s > count)
                continue;
            if (s == sel)                          /* (rows 69..71: the cells' lane marks are at 73) */
                R(EC_C_L15, x, 69, w, 3);
            else if (on >> (s - 1) & 1u)
                R(EC_C_ACC, x, 70, w, 2);
            else
                R(rz->mute[s - 1] ? EC_C_L3 : EC_C_L8, x, 70, w, 2);
        }
    }
    ec_scr_cells(a, pg);
}

/* the neighbor machine: no sample -- the left track feeding this one */
void ec_scr_neighbor(const ec_app_t *a, int top, int bot)
{
    const int left = a->track - 1;
    char l[8], r[8];
    int y0 = top + 4, h = bot - top - 14;
    if (left < 0) {
        T2(EC_C_ALERT, "NO LEFT TRACK", W / 2, top + 10, EC_AL_CENTER);
        return;
    }
    snprintf(l, sizeof l, "T%d", left + 1);
    snprintf(r, sizeof r, "T%d", a->track + 1);
    ec_gfx_frame(6, y0, 40, h, EC_C_L8);
    R(EC_C_L15, 74, y0, 40, h);
    T2(EC_C_L15, l, 26, y0 + h / 2 - 5, EC_AL_CENTER);
    T2(EC_C_BG, r, 94, y0 + h / 2 - 5, EC_AL_CENTER);
    /* the arrow */
    R(EC_C_L12, 48, y0 + h / 2 - 1, 18, 2);         /* 0.6.1: 2-unit steps */
    R(EC_C_L12, 66, y0 + h / 2 - 3, 2, 6);
    R(EC_C_L12, 68, y0 + h / 2 - 2, 2, 4);
    R(EC_C_L12, 70, y0 + h / 2 - 1, 2, 2);
    /* the levels: the left track's (heard only through this one) and this one's */
    {
        float pl = a->meter[left] > 1 ? 1 : a->meter[left], pr = a->meter[a->track] > 1 ? 1 : a->meter[a->track];
        R(EC_C_L3, 6, bot - 6, 40, 2);
        R(EC_C_L12, 6, bot - 6, (int)(40 * pl + 0.5f), 2);
        R(EC_C_L3, 74, bot - 6, 40, 2);
        R(EC_C_L12, 74, bot - 6, (int)(40 * pr + 0.5f), 2);
    }
    T(EC_C_L8, "NEIGHBOR", W / 2, top - 3 + 0, EC_AL_CENTER);
}

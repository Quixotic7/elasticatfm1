/* SPDX-License-Identifier: GPL-3.0-only */
/* E3: the razor editor's controls (ec_razor_ui.h). docs/FM1-CONTROLS.md "FILE / RAZOR" is the player's reference. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ec_razor_ui.h"

ec_rzui_t ec_rzui = {1, 1, -1.0f, 0};
#define U (&ec_rzui)

static int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
/* 0.6.97: LIVE CHOP's cells (below) */
static float live_value(int id);
static void live_format(int id, float x, char *out, int cap);
static float live_frac(int id, float x);
static void live_edit(ec_app_t *a, int id, int det);
static const float *tv(const ec_app_t *a) { return a->proj.pat[a->proj.current].tr[a->track].v; }

static void say(ec_app_t *a, const char *s)
{
    snprintf(a->msg, sizeof a->msg, "%s", s);
    a->msg_ms = a->ms ? a->ms : 1;
    a->msg_alert = 0;
    a->redraw = 1;
}
static void changed(ec_app_t *a)
{
    ec_seq_touch(&a->seq, a->track);
    a->dirty = 1;
    a->dirty_ms = a->ms;
    a->redraw = 1;
}

int ec_rzui_active(const ec_app_t *a)
{
    return ec_page_pic(a->cat, a->page[a->cat], a->bus) == EC_PIC_RAZOR && !a->settings && !a->bus && !a->scr &&
           !a->e5.naming;   /* (E5's naming screen covers it) */
}

int ec_rzui_count(const ec_app_t *a) { return clampi((int)floorf(tv(a)[EC_P_SLICE_COUNT] + 0.5f), 1, 32); }

static int sel(const ec_app_t *a)
{
    U->sel = clampi(U->sel, 1, ec_rzui_count(a));
    return U->sel;
}

const char *ec_rzui_snap_name(int snap)
{
    static const char *const N[EC_NSNAP] = {"GRID", "ZOOM", "ZERO-X", "TRANS", "FRIEND"};
    return N[clampi(snap, 1, EC_NSNAP) - 1];
}

/* ------------------------------------------------------------------------------------------- the sample --- */
void ec_rzui_window(const ec_app_t *a, int t, double *lo, double *hi)
{
    const float *v = a->proj.pat[a->proj.current].tr[t].v;
    const ec_slot_t *sl = &a->proj.slot[ec_app_track_slot(a, t)];
    const double span = (double)sl->trim_end - sl->trim_start;
    *lo = sl->trim_start + span * v[EC_P_RANGE_START] / 128.0;
    *hi = sl->trim_start + span * v[EC_P_RANGE_END] / 128.0;
    if (*hi <= *lo)
        *hi = *lo + 1e-6;
}

/* the onset envelopes of the last samples analysed (read_wav_onsets is cached at load in the original) */
static struct {
    const int16_t *data;
    uint32_t frames;
    ec_onsets_t on;
} g_cache[4];
static int g_next;

static const ec_onsets_t *onsets(const ec_ss_sample_t *s)
{
    int i;
    if (!s)
        return 0;
    for (i = 0; i < 4; i++)
        if (g_cache[i].data == s->data && g_cache[i].frames == s->frames)
            return &g_cache[i].on;
    i = g_next;
    g_next = (g_next + 1) & 3;
    g_cache[i].data = s->data;
    g_cache[i].frames = s->frames;
    ec_razor_onsets(s->data, s->frames, (float)s->rate, &g_cache[i].on);
    return &g_cache[i].on;
}

int ec_rzui_transients(const ec_app_t *a, int t, float *x128, int cap)
{
    const ec_ss_sample_t *s = ec_app_track_sample(a, t);
    float p[EC_RZ_ONSET_WINDOWS];
    double lo, hi;
    int n, i, k = 0;
    if (!s)
        return 0;
    n = ec_razor_transients(onsets(s), (float)a->proj.razor[t].sens / 100.0f, p, EC_RZ_ONSET_WINDOWS);
    ec_rzui_window(a, t, &lo, &hi);
    for (i = 0; i < n && k < cap; i++) {
        const double x = (p[i] - lo) / (hi - lo) * 128.0;
        if (x >= 0 && x < 128)
            x128[k++] = (float)x;
    }
    return k;
}

/* ------------------------------------------------------------------------------------------- cells --- */
float ec_rzui_value(const ec_app_t *a, int id)
{
    const ec_razor_t *rz = &a->proj.razor[a->track];
    const int k = sel(a) - 1;
    if (id >= EC_RZ_LMODE)
        return live_value(id);
    switch (id) {
    case EC_RZ_START: return rz->start[k];
    case EC_RZ_END: return rz->end[k];
    case EC_RZ_PLAY: return rz->play[k];
    case EC_RZ_ZOOM: return (float)U->zoom;
    case EC_RZ_SNAP: return rz->snap;
    case EC_RZ_CHOKE: return rz->choke[k];
    case EC_RZ_PITCH: return rz->pitch[k];
    default: return rz->sens;
    }
}

void ec_rzui_format(const ec_app_t *a, int id, float x, char *out, int cap)
{
    static const char *const PM[7] = {"TRACK", "1SHOT", "HOLD", "LOOP", "CONT", "PONG", "CLOOP"};
    (void)a;
    if (id >= EC_RZ_LMODE) {
        live_format(id, x, out, cap);
        return;
    }
    switch (id) {
    case EC_RZ_START:
    case EC_RZ_END: snprintf(out, (size_t)cap, "%.3f", (double)(x / 128.0f)); break;   /* 0..1 of the window */
    case EC_RZ_PLAY: snprintf(out, (size_t)cap, "%s", PM[clampi((int)x, 0, 6)]); break;
    case EC_RZ_ZOOM: snprintf(out, (size_t)cap, "%dX", (int)x); break;
    case EC_RZ_SNAP: snprintf(out, (size_t)cap, "%s", ec_rzui_snap_name((int)x)); break;
    case EC_RZ_CHOKE:
        if ((int)x <= 0)
            snprintf(out, (size_t)cap, "OFF");
        else
            snprintf(out, (size_t)cap, "%c", 'A' + (int)x - 1);
        break;
    case EC_RZ_PITCH: ec_param_format(EC_P_PITCH, x, 3, out, cap); break;
    default: snprintf(out, (size_t)cap, "%d%%", (int)x); break;
    }
}

float ec_rzui_frac(const ec_app_t *a, int id, float x)
{
    (void)a;
    if (id >= EC_RZ_LMODE)
        return live_frac(id, x);
    switch (id) {
    case EC_RZ_START:
    case EC_RZ_END: return x / 128.0f;
    case EC_RZ_PLAY: return x / 6.0f;
    case EC_RZ_ZOOM: return log2f(x > 1 ? x : 1) / 6.0f;
    case EC_RZ_SNAP: return (x - 1) / 4.0f;
    case EC_RZ_CHOKE: return x / 8.0f;
    case EC_RZ_PITCH: return (x + 24) / 48.0f;
    default: return x / 100.0f;
    }
}

/* razor_point_edit: one STRT / END turn under the snap mode. Without a snap the original moved 0.5 per detent; here
 * the ZOOM snap is the plain mode and its detent is 0.5 / zoom, so the marker moves the same visible amount at
 * every zoom (the original's FN fine nudge). */
static void undoable(ec_app_t *a, const char *label, uint32_t key)   /* 0.6.16: the table before an edit */
{
    ec_undo_razor(&a->e5.undo, &a->proj, a->track, label, key, a->ms);
}

/* 0.6.56 (owner, QA C16): a grid slice machine (SLICE, S.POLY) always plays COUNT even slices; the editor shows that
 * grid and its table edits say so instead of changing a table the track doesn't play */
int ec_rzui_grid(const ec_app_t *a)
{
    const int m = (int)floorf(tv(a)[EC_P_MACHINE] + 0.5f);
    return m >= EC_MACH_GRID_SLICE && m <= EC_MACH_RAZOR_POLY && !ec_razor_is_razor(m);
}

const ec_razor_t *ec_rzui_view(const ec_app_t *a)
{
    static ec_razor_t g;
    const ec_razor_t *rz = &a->proj.razor[a->track];
    int k;
    const int n = ec_rzui_count(a);
    if (!ec_rzui_grid(a))
        return rz;
    g = *rz;
    for (k = 0; k < EC_RZ_SLICES; k++) {
        g.start[k] = k < n ? 128.0f * (float)k / (float)n : 128.0f;
        g.end[k] = k < n ? 128.0f * (float)(k + 1) / (float)n : 128.0f;
    }
    return &g;
}

static int grid_refuses(ec_app_t *a)
{
    if (!ec_rzui_grid(a))
        return 0;
    say(a, "GRID SLICES");
    return 1;
}

static void edit_point(ec_app_t *a, int which, int det, int mult)
{
    ec_razor_t *rz = &a->proj.razor[a->track];
    const int s = sel(a), k = s - 1, count = ec_rzui_count(a);
    const float cur = which ? rz->end[k] : rz->start[k];
    undoable(a, which ? "SLCE END" : "SLCE START", 0x5E00u + (uint32_t)(which * 64 + k));
    const float step = 0.5f / (float)U->zoom;
    float x = cur + (float)(det * mult) * step;
    switch (rz->snap) {
    case EC_SNAP_GRID: {
        const float w = 128.0f / (float)count;
        int n;
        x = cur;
        for (n = 0; n < (det < 0 ? -det : det); n++)
            x = det > 0 ? (floorf(x / w + 1e-4f) + 1) * w : (ceilf(x / w - 1e-4f) - 1) * w;
    } break;
    case EC_SNAP_ZEROX: {
        const ec_ss_sample_t *smp = ec_app_track_sample(a, a->track);
        if (smp) {
            double lo, hi, p;
            ec_rzui_window(a, a->track, &lo, &hi);
            p = lo + (hi - lo) * clampf(x, 0, 128) / 128.0;
            p = ec_razor_zero_cross(smp->data, smp->frames, (float)smp->rate, p, 0.01);
            x = (float)((p - lo) / (hi - lo) * 128.0);
        }
    } break;
    case EC_SNAP_TRANSIENT: {
        float tr[EC_RZ_ONSET_WINDOWS];
        const int n = ec_rzui_transients(a, a->track, tr, EC_RZ_ONSET_WINDOWS);
        int i, hit = 0;
        if (det > 0) {
            for (i = 0; i < n && !hit; i++)
                if (tr[i] > cur + 0.05f)
                    x = tr[i], hit = 1;
        } else {
            for (i = n - 1; i >= 0 && !hit; i--)
                if (tr[i] < cur - 0.05f)
                    x = tr[i], hit = 1;
        }
        if (!hit)
            x = cur + (float)det * step * 0.25f;   /* none that way: a fine nudge */
    } break;
    default: break;   /* ZOOM, FRIENDS */
    }
    ec_razor_set_point(rz, s, which, x, rz->snap == EC_SNAP_FRIENDS, count);
    U->focus = which ? rz->end[k] : rz->start[k];
    U->focus_slice = s;
}

void ec_rzui_edit(ec_app_t *a, int id, int det, int mult)
{
    ec_razor_t *rz = &a->proj.razor[a->track];
    const int k = sel(a) - 1;
    if (id >= EC_RZ_LMODE) {
        live_edit(a, id, det);
        return;
    }
    if ((id == EC_RZ_START || id == EC_RZ_END) && grid_refuses(a))
        return;
    switch (id) {
    case EC_RZ_START: edit_point(a, 0, det, mult); break;
    case EC_RZ_END: edit_point(a, 1, det, mult); break;
    case EC_RZ_PLAY: undoable(a, "PLAY", 0x5F00u + (uint32_t)k); rz->play[k] = (int8_t)clampi(rz->play[k] + det, 0, 6); break;
    case EC_RZ_ZOOM: {
        int z = U->zoom;
        if (det > 0)
            z = z << (det > 6 ? 6 : det);
        else
            z = z >> (-det > 6 ? 6 : -det);
        U->zoom = clampi(z, 1, 64);
        a->redraw = 1;
        return;   /* (a view, not the project) */
    }
    case EC_RZ_SNAP: undoable(a, "SNAP", 0x5F40u); rz->snap = (uint8_t)clampi(rz->snap + det, 1, EC_NSNAP); break;
    case EC_RZ_CHOKE: undoable(a, "CHOKE", 0x5F80u + (uint32_t)k); rz->choke[k] = (int8_t)clampi(rz->choke[k] + det, 0, 8); break;
    case EC_RZ_PITCH: undoable(a, "PITCH", 0x5FC0u + (uint32_t)k); rz->pitch[k] = clampf(floorf(rz->pitch[k] + 0.5f) + (float)det, -24, 24); break;
    default:
        undoable(a, "SENS", 0x5F41u);
        rz->sens = (uint8_t)clampi(rz->sens + det * mult, 0, 100);
        ec_rzui.sens_ms = a->ms ? a->ms : 1;
        break;
    }
    changed(a);
}

#define LV_RUN_HERE(a) (ec_live.run && ec_rzui_live(a))   /* 0.6.97 */

/* ------------------------------------------------------------------------------------------- gestures --- */
static uint16_t g_pads;    /* lower keys playing a slice */

void ec_rzui_select(ec_app_t *a, int det)
{
    U->sel = clampi(sel(a) + det, 1, ec_rzui_count(a));
    U->focus = -1;
    a->redraw = 1;
}

static int is_slice_machine(const ec_app_t *a)
{
    const int m = (int)floorf(tv(a)[EC_P_MACHINE] + 0.5f);
    return m >= EC_MACH_GRID_SLICE && m <= EC_MACH_RAZOR_POLY;
}

void ec_rzui_key(ec_app_t *a, int i, int down, int vel)
{
    const int bank = (sel(a) - 1) / 16, slice = bank * 16 + i + 1;
    char m[32];
    if (!down) {
        if (g_pads >> i & 1u) {
            g_pads &= (uint16_t)~(1u << i);
            ec_seq_slice_pad(&a->seq, a->track, slice, 0, 0);
        }
        a->redraw = 1;
        return;
    }
    if (slice > ec_rzui_count(a))
        return;
    if (a->fn) {                                      /* FN + key: mute the slice (FN + slice key in the original) */
        ec_razor_t *rz = &a->proj.razor[a->track];
        undoable(a, "MUTE", 0);
        rz->mute[slice - 1] = !rz->mute[slice - 1];
        snprintf(m, sizeof m, "SLICE %d %s", slice, rz->mute[slice - 1] ? "MUTED" : "ON");
        say(a, m);
        changed(a);
        return;
    }
    U->sel = slice;
    U->focus = -1;
    if (is_slice_machine(a)) {
        ec_seq_slice_pad(&a->seq, a->track, slice, 1, (float)vel / 127.0f);
        g_pads |= (uint16_t)(1u << i);
    } else
        ec_rzui_preview(a, slice);                   /* 0.6.15 (owner): any machine: the slice heard as a preview */
    a->redraw = 1;
}

/* 0.6.15 (owner): B10: Auto-Chop at the transients; B9: COUNT even slices (0.6.55: SHIFT + OCT is undo / redo) */
void ec_rzui_autochop(ec_app_t *a)
{
    ec_razor_t *rz = &a->proj.razor[a->track];
    const ec_ss_sample_t *smp = ec_app_track_sample(a, a->track);
    float p[EC_RZ_ONSET_WINDOWS];
    double lo, hi;
    char m[32];
    if (grid_refuses(a))
        return;
    int n;
    if (!smp) {
        say(a, "NO SAMPLE");
        return;
    }
    n = ec_razor_transients(onsets(smp), (float)rz->sens / 100.0f, p, EC_RZ_ONSET_WINDOWS);
    ec_rzui_window(a, a->track, &lo, &hi);
    undoable(a, "CHOP", 0);
    n = ec_razor_autochop(&a->proj, a->track, p, n, lo, hi);
    if (!n) {
        say(a, "NO TRANSIENTS");
        return;
    }
    snprintf(m, sizeof m, "AUTO-CHOP %d", n);
    U->sel = 1;
    U->zoom = 1;
    U->focus = -1;
    say(a, m);
    changed(a);
}

void ec_rzui_even(ec_app_t *a)
{
    ec_razor_t *rz = &a->proj.razor[a->track];
    const int count = ec_rzui_count(a);
    char m[32];
    if (grid_refuses(a))
        return;
    undoable(a, "EVEN", 0);
    ec_razor_redistribute(rz, count);
    snprintf(m, sizeof m, "EVEN %d", count);
    U->focus = -1;
    say(a, m);
    changed(a);
}

/* the selected slice (or slice k) heard through the preview player (any machine): its span of the sample */
void ec_rzui_preview(ec_app_t *a, int slice)
{
    const ec_razor_t *rz = &a->proj.razor[a->track];
    const int count = ec_rzui_count(a);
    double lo, hi;
    if (slice < 1 || slice > count)
        return;
    ec_rzui_window(a, a->track, &lo, &hi);
    ec_file_preview_region((float)(lo + (hi - lo) * rz->start[slice - 1] / 128.0),   /* (the edges: 0..128 of the window) */
                           (float)(lo + (hi - lo) * rz->end[slice - 1] / 128.0));
}

void ec_rzui_oct(ec_app_t *a, int up)
{
    ec_razor_t *rz = &a->proj.razor[a->track];
    const int s = sel(a), count = ec_rzui_count(a);
    char m[32];
    if (grid_refuses(a))
        return;
    if (up) {                                  /* OCT+: split the slice at the focus (else its middle) */
        const float x = U->focus_slice == s ? U->focus : -1;
        if (count >= EC_RZ_SLICES) {
            say(a, "32 SLICES");
            return;
        }
        undoable(a, "SPLIT", 0);
        ec_razor_add(&a->proj, a->track, s, x);
        snprintf(m, sizeof m, "SPLIT %d", s);
        U->focus = -1;
    } else {                                          /* OCT-: delete the slice */
        if (count <= 1) {
            say(a, "LAST SLICE");
            return;
        }
        undoable(a, "DELETE", 0);
        ec_razor_delete(&a->proj, a->track, s);
        snprintf(m, sizeof m, "DELETE %d", s);
        U->sel = clampi(s, 1, count - 1);
        U->focus = -1;
    }
    say(a, m);
    changed(a);
}

void ec_rzui_leds(const ec_app_t *a)
{
    const ec_razor_t *rz = &a->proj.razor[a->track];
    const int count = ec_rzui_count(a), s = sel(a), bank = (s - 1) / 16;
    uint32_t sounding = a->seq.tr[a->track].pads;
    ec_track_status_t st;
    int i;
    if (LV_RUN_HERE(a)) {                         /* 0.6.97: LIVE CHOP, a pass: the slices cut dim, the one being cut
                                                    * lit, NEW's next one blinking (ADD: the rest dim) */
        int cur = 0, k;
        for (k = 0; k < count; k++)
            if (ec_live.head >= rz->start[k] && ec_live.head < rz->end[k])
                cur = k + 1;
        for (i = 0; i < EC_NLOWER; i++) {
            const int sl = (cur > 0 ? (cur - 1) / 16 : 0) * 16 + i + 1;
            uint8_t l = EC_LED_OFF;
            if (sl == cur)
                l = EC_LED_LIT;
            else if (sl < cur || (sl <= count && ec_live.mode == EC_LIVE_ADD))
                l = EC_LED_DIM;
            else if (sl == cur + 1 && sl <= EC_RZ_SLICES)
                l = (a->ms / 200u) & 1u ? EC_LED_MID : EC_LED_OFF;
            ec_plat_led_lower(i, l);
        }
        (void)s;
        (void)bank;
        (void)sounding;
        return;
    }
    ec_dsp_track_status(a->dsp, a->track, &st);
    for (i = 0; i < st.voices && i < EC_MAX_VOICES_TRACK; i++)
        if (st.voice_slice[i] >= 1 && st.voice_slice[i] <= 32)
            sounding |= 1u << (st.voice_slice[i] - 1);
    for (i = 0; i < EC_NLOWER; i++) {
        const int sl = bank * 16 + i + 1;
        uint8_t l = EC_LED_DIM;
        if (sl > count)
            l = EC_LED_OFF;
        else if (sl == s)
            l = EC_LED_LIT;
        else if (sounding >> (sl - 1) & 1u)
            l = EC_LED_MID;
        else if (rz->mute[sl - 1])
            l = EC_LED_FAINT;
        ec_plat_led_lower(i, l);
    }
    ec_plat_led_button(EC_B_OCTDN, EC_LED_DIM);       /* add / delete are there */
    ec_plat_led_button(EC_B_OCTUP, EC_LED_DIM);
}

/* ------------------------------------------------------------------------------- 0.6.97: LIVE CHOP (issue 1) --- */
ec_live_t ec_live = {0, 0, EC_LIVE_NEW, EC_LSNAP_ZEROX, 0, 0, 0, 0, 0, {0}, {0}, -1.0f, 0, 0, 0};
#define LV (&ec_live)
#define LIVE_LANE 3                                 /* P4 of the SLICE page */
#define LIVE_GAP_MS 10.0f                           /* a mark closer than this to an edge is ignored */
#define LIVE_TRANS_MS 30.0f                         /* TRANS: the nearest transient this close */

int ec_rzui_live(const ec_app_t *a) { return ec_rzui_active(a) && a->ux.lane[EC_CAT_FILE] == LIVE_LANE; }

int ec_rzui_live_full(const ec_app_t *a) { return LV->run && ec_rzui_count(a) >= EC_RZ_SLICES; }

/* track units (0..128 of the window) per ms of the sample: 0 without a sample */
static float live_upm(const ec_app_t *a)
{
    const ec_ss_sample_t *s = ec_app_track_sample(a, a->track);
    double lo, hi, secs;
    if (!s || !s->frames || !s->rate)
        return 0;
    ec_rzui_window(a, a->track, &lo, &hi);
    secs = (hi - lo) * (double)s->frames / (double)s->rate;
    return secs > 1e-4 ? (float)(128.0 / (secs * 1000.0)) : 0;
}

/* where a tap at track point x lands: the nudge, then the snap (OFF, ZERO-X, TRANS within 30 ms, GRID of 16) */
static float live_place(const ec_app_t *a, float x)
{
    const float upm = live_upm(a);
    x += (float)LV->nudge * upm;
    switch (LV->snap) {
    case EC_LSNAP_ZEROX: {
        const ec_ss_sample_t *smp = ec_app_track_sample(a, a->track);
        if (smp) {
            double lo, hi, p;
            ec_rzui_window(a, a->track, &lo, &hi);
            p = lo + (hi - lo) * clampf(x, 0, 128) / 128.0;
            p = ec_razor_zero_cross(smp->data, smp->frames, (float)smp->rate, p, 0.01);
            x = (float)((p - lo) / (hi - lo) * 128.0);
        }
    } break;
    case EC_LSNAP_TRANS: {
        float tr[EC_RZ_ONSET_WINDOWS], best = LIVE_TRANS_MS * upm;
        const int n = ec_rzui_transients(a, a->track, tr, EC_RZ_ONSET_WINDOWS);
        int i;
        float to = x;
        for (i = 0; i < n; i++)
            if (fabsf(tr[i] - x) <= best)
                best = fabsf(tr[i] - x), to = tr[i];
        x = to;
    } break;
    case EC_LSNAP_GRID: x = floorf(x / 8.0f + 0.5f) * 8.0f; break;
    default: break;
    }
    return clampf(x, 0, 128);
}

/* the slice (0-based) whose start is at x, -1 none */
static int live_slice_from(const ec_razor_t *rz, int count, float x)
{
    int k;
    for (k = 1; k < count; k++)
        if (fabsf(rz->start[k] - x) < 1e-3f)
            return k;
    return -1;
}

void ec_rzui_live_stop(ec_app_t *a)
{
    if (!LV->run)
        return;
    LV->run = 0;
    LV->head = -1;
    ec_file_preview_stop();
    if (LV->n) {
        char m[24];
        snprintf(m, sizeof m, "%d SLICES", ec_rzui_count(a));
        say(a, m);
    }
    a->redraw = 1;
}

void ec_rzui_live_go(ec_app_t *a)
{
    static const double RATE[3] = {1.0, 0.5, 0.25};
    double lo, hi;
    if (LV->run) {
        ec_rzui_live_stop(a);
        return;
    }
    if (grid_refuses(a))
        return;
    if (!ec_app_track_sample(a, a->track)) {
        say(a, "NO SAMPLE");
        return;
    }
    ec_rzui_window(a, a->track, &lo, &hi);
    ec_file_preview_region((float)lo, (float)hi);
    ec_file_preview_rate(RATE[clampi(LV->rate, 0, 2)]);
    if (!ec_file_preview_at(0, 0)) {               /* (the slot not ready: nothing plays) */
        say(a, "NOT READY");
        return;
    }
    LV->run = 1;
    LV->track = a->track;
    LV->undo = LV->cleared = 0;
    LV->n = 0;
    LV->head = 0;
    LV->secs = 0;
    LV->passes++;
    U->zoom = 1;
    U->focus = -1;
    a->redraw = 1;
}

void ec_rzui_live_tick(ec_app_t *a)
{
    double f, hz, lo, hi;
    const ec_ss_sample_t *s;
    if (!LV->run)
        return;
    if (!ec_rzui_live(a) || a->track != LV->track || a->seq.playing) {   /* the lane or the track left: it ends */
        ec_rzui_live_stop(a);
        return;
    }
    if (!ec_file_preview_at(&f, &hz) || (s = ec_app_track_sample(a, a->track)) == 0) {   /* the window's end */
        ec_rzui_live_stop(a);
        return;
    }
    ec_rzui_window(a, a->track, &lo, &hi);
    LV->head = clampf((float)((f - lo) / (hi - lo) * 128.0), 0, 128);
    LV->secs = (float)((f - lo) * (double)s->frames / hz);
    a->redraw = 1;
}

int ec_rzui_live_key(ec_app_t *a, int i)
{
    ec_razor_t *rz = &a->proj.razor[a->track];
    float *v = a->proj.pat[a->proj.current].tr[a->track].v;
    const float gap = LIVE_GAP_MS * live_upm(a) > 0.05f ? LIVE_GAP_MS * live_upm(a) : 0.05f;
    float raw, x;
    int count, k, hit = -1;
    (void)i;
    if (!LV->run || LV->head < 0)
        return 0;
    count = ec_rzui_count(a);
    if (count >= EC_RZ_SLICES || LV->n >= EC_RZ_SLICES)
        return 1;                                  /* FULL (the header says so) */
    raw = LV->head;
    x = live_place(a, raw);
    if (LV->mode == EC_LIVE_NEW && !LV->cleared) {
        if (x <= gap || x >= 128.0f - gap)
            return 1;
        if (!LV->undo) {
            undoable(a, "LIVE CHOP", 0);
            LV->undo = 1;
        }
        rz->start[0] = 0;                          /* the table starts over from one slice (slice 1 at 0) */
        rz->end[0] = 128;
        v[EC_P_SLICE_COUNT] = 1;
        count = 1;
        LV->cleared = 1;
    }
    for (k = 0; k < count; k++)
        if (x >= rz->start[k] && x < rz->end[k])
            hit = k;
    if (hit < 0 || x - rz->start[hit] < gap || rz->end[hit] - x < gap)
        return 1;                                  /* too close to an edge (or in a gap): no empty slices */
    if (!LV->undo) {
        undoable(a, "LIVE CHOP", 0);
        LV->undo = 1;
    }
    if (LV->mode == EC_LIVE_NEW && hit == count - 1) {   /* NEW: the marks append (the steps keep their numbers) */
        rz->end[hit] = x;
        rz->start[hit + 1] = x;
        rz->end[hit + 1] = 128;
        rz->mute[hit + 1] = 0;
        v[EC_P_SLICE_COUNT] = (float)(count + 1);
    } else
        ec_razor_add(&a->proj, a->track, hit + 1, x);   /* ADD (or a snap that went back): a split, steps follow */
    LV->raw[LV->n] = raw;
    LV->at[LV->n] = x;
    LV->n++;
    LV->mark_ms = a->ms ? a->ms : 1;
    U->sel = hit + 2;
    U->focus = -1;
    changed(a);
    return 1;
}

/* a mark taken back: the slice it started joins the one before (NEW's last slice simply goes) */
static void live_unmark(ec_app_t *a, float at)
{
    ec_razor_t *rz = &a->proj.razor[a->track];
    float *v = a->proj.pat[a->proj.current].tr[a->track].v;
    const int count = ec_rzui_count(a), k = live_slice_from(rz, count, at);
    if (k < 1)
        return;
    rz->end[k - 1] = rz->end[k];
    if (k == count - 1 && LV->mode == EC_LIVE_NEW)
        v[EC_P_SLICE_COUNT] = (float)(count - 1);
    else
        ec_razor_delete(&a->proj, a->track, k + 1);
}

int ec_rzui_live_f1(ec_app_t *a)
{
    if (!LV->run)
        return 0;
    if (LV->n > 0) {
        LV->n--;
        live_unmark(a, LV->at[LV->n]);
        U->sel = clampi(U->sel - 1, 1, ec_rzui_count(a));
        changed(a);
    }
    return 1;
}

/* NUDGE turned: the last pass's marks move with it (each re-snapped, kept between its neighbours) */
static void live_renudge(ec_app_t *a)
{
    ec_razor_t *rz = &a->proj.razor[a->track];
    const int count = ec_rzui_count(a);
    int j;
    if (a->track != LV->track)
        return;
    for (j = 0; j < LV->n; j++) {
        const int k = live_slice_from(rz, count, LV->at[j]);
        float x;
        if (k < 1)
            continue;
        x = live_place(a, LV->raw[j]);
        x = clampf(x, rz->start[k - 1] + 0.01f, rz->end[k] - 0.01f);
        if (fabsf(rz->end[k - 1] - rz->start[k]) < 1e-3f)
            rz->end[k - 1] = x;
        rz->start[k] = x;
        LV->at[j] = x;
    }
}

static float live_value(int id)
{
    switch (id) {
    case EC_RZ_LMODE: return (float)LV->mode;
    case EC_RZ_LSNAP: return (float)LV->snap;
    case EC_RZ_LRATE: return (float)LV->rate;
    default: return (float)LV->nudge;
    }
}

static void live_format(int id, float x, char *out, int cap)
{
    static const char *const SN[EC_NLSNAP] = {"OFF", "ZERO-X", "TRANS", "GRID"};
    static const char *const RT[3] = {"1X", "1/2X", "1/4X"};
    switch (id) {
    case EC_RZ_LMODE: snprintf(out, (size_t)cap, "%s", (int)x ? "ADD" : "NEW"); break;
    case EC_RZ_LSNAP: snprintf(out, (size_t)cap, "%s", SN[clampi((int)x, 0, EC_NLSNAP - 1)]); break;
    case EC_RZ_LRATE: snprintf(out, (size_t)cap, "%s", RT[clampi((int)x, 0, 2)]); break;
    default: snprintf(out, (size_t)cap, "%dMS", (int)x); break;
    }
}

static float live_frac(int id, float x)
{
    switch (id) {
    case EC_RZ_LMODE: return x;
    case EC_RZ_LSNAP: return x / (float)(EC_NLSNAP - 1);
    case EC_RZ_LRATE: return 1.0f - x / 2.0f;
    default: return (x + EC_LIVE_NUDGE_MAX) / (2.0f * EC_LIVE_NUDGE_MAX);
    }
}

static void live_edit(ec_app_t *a, int id, int det)
{
    switch (id) {
    case EC_RZ_LMODE: LV->mode = clampi(LV->mode + det, 0, 1); break;
    case EC_RZ_LSNAP: LV->snap = clampi(LV->snap + det, 0, EC_NLSNAP - 1); break;
    case EC_RZ_LRATE:
        if (LV->run)                               /* (the pass's speed is set when it starts) */
            say(a, "NEXT PASS");
        LV->rate = clampi(LV->rate + det, 0, 2);
        break;
    default: {
        const int was = LV->nudge;
        LV->nudge = clampi(LV->nudge + det, -EC_LIVE_NUDGE_MAX, EC_LIVE_NUDGE_MAX);
        if (LV->nudge != was && LV->n) {
            undoable(a, "NUDGE", 0x5F42u);
            live_renudge(a);
            changed(a);
        }
    } break;
    }
    a->redraw = 1;
}

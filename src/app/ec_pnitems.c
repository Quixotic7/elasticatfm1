/* SPDX-License-Identifier: GPL-3.0-only */
/* 0.6.0: the cells of the screens without params of their own (the approved mockups): KEYBOARD (SLICE or OCT, PITCH,
 * VEL, STEP), PAGES (LENGTH, RATE, LOOP), CROSSFADER (the layout's fader cell + GLIDE, A LOCKS, B LOCKS), FILE's
 * browser (SLOT LOAD fills, LENGTH, BPM, FREE), SAMPLER (LENGTH, GAIN, MONITOR, FREE), PATTERN LAUNCH (PLAYING,
 * NEXT, QUANT, LENGTH), and the panel's own items (EC_IT_UX) the cells and settings lists show. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ec_app.h"
#include "ec_browse.h"
#include "ec_scene.h"

#define A (&ec_app)
#define P (&ec_app.pn)

static int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

/* 0.6.66 (owner): KEYBOARD's knob pages past its own three (NOTES, SCALE, SOUND): every lane of TRIG mode's pages
 * (the trig, its conditions and ratchets, the playhead) and of LOOP ENGINE's WARP page (the track's warp mode) */
typedef struct { int cat, page, lane, key; } kbv_t;   /* key: the IN SCALE black key (0 B1 ..) */
#define KB_VIEWS 16
static int kb_views(kbv_t *o)
{
    const float *v = ec_app_params(A);
    int n = 0, p, l;
    ec_page_t t;
    for (p = 0; p < ec_cat_pages(EC_CAT_TRIG, v) && n < KB_VIEWS; p++) {
        ec_page_items(EC_CAT_TRIG, p, v, 0, &t);
        for (l = 0; l * 4 < t.n && n < KB_VIEWS; l++)
            o[n].cat = EC_CAT_TRIG, o[n].page = p, o[n].lane = l, o[n++].key = 0;
    }
    {                                              /* 0.6.74: LOOP ENGINE's MACHINE (B3), then WARP (B4) */
        static const int KEYS[2] = {3, 4};
        int j;
        for (j = 0; j < 2; j++) {
            p = ec_cat_key_page(EC_CAT_SRC, KEYS[j]);
            if (p < 0)
                continue;
            ec_page_items(EC_CAT_SRC, p, v, 0, &t);
            for (l = 0; l * 4 < t.n && n < KB_VIEWS; l++)
                o[n].cat = EC_CAT_SRC, o[n].page = p, o[n].lane = l, o[n++].key = KEYS[j] - 1;
        }
    }
    return n;
}

int ec_kb_pages(void)
{
    kbv_t o[KB_VIEWS];
    return EC_KB_PAGES + (A->bus ? 0 : kb_views(o));
}

/* 0.6.74 (owner): IN SCALE's black keys as LOOP ENGINE's: B1 TRIG, B3 MACHINE, B4 WARP; LOOP's B2 (LOOP) and B5
 * (RANGE) make no sense here, so they hold KEYBOARD's own pages: B2 NOTES then SOUND, B5 SCALE. Page p's key (0..4),
 * -1 none */
int ec_kb_page_key(int p)
{
    kbv_t o[KB_VIEWS];
    if (p == 0 || p == 2)
        return 1;
    if (p == 1)
        return 4;
    if (A->bus || p < EC_KB_PAGES || p - EC_KB_PAGES >= kb_views(o))
        return -1;
    return o[p - EC_KB_PAGES].key;
}

/* the first page of black key g (0..4) on IN SCALE, -1 none */
int ec_kb_group_page(int g)
{
    int p;
    if (g == 1)
        return 0;
    for (p = 0; p < ec_kb_pages(); p++)
        if (ec_kb_page_key(p) == g)
            return p;
    return -1;
}

/* the next page of key g after page `from` (wraps inside the key's pages), -1 none */
int ec_kb_group_next(int g, int from)
{
    const int n = ec_kb_pages();
    int i;
    for (i = 1; i <= n; i++) {
        const int p = ((from + i) % n + n) % n;
        if (ec_kb_page_key(p) == g)
            return p;
    }
    return -1;
}

const char *ec_kb_page_name(int p)
{
    static const char *const N[EC_KB_PAGES] = {"NOTES", "SCALE", "SOUND"};
    static char b[24];
    kbv_t o[KB_VIEWS];
    ec_page_t t;
    if (p < EC_KB_PAGES)
        return N[p < 0 ? 0 : p];
    if (A->bus || p - EC_KB_PAGES >= kb_views(o))
        return "";
    ec_page_items(o[p - EC_KB_PAGES].cat, o[p - EC_KB_PAGES].page, ec_app_params(A), 0, &t);
    snprintf(b, sizeof b, "%s %d", t.title ? t.title : "", o[p - EC_KB_PAGES].lane + 1);
    return b;
}

static void add(ec_page_t *o, int kind, int id, const char *label)
{
    ec_item_t *it;
    if (o->n >= EC_PAGE_ITEMS)
        return;
    it = &o->it[o->n++];
    it->kind = (uint8_t)kind;
    it->id = (uint8_t)id;
    it->flags = 0;
    it->label = label;
}

int ec_pn_page(void *vout)
{
    ec_page_t *o = (ec_page_t *)vout;
    switch (A->scr) {
    case EC_MODE_KEYBOARD:
        memset(o, 0, sizeof *o);
        o->title = "KEYBOARD";
        o->pic = EC_PIC_STEPS;
        if (A->bus)
            return 1;
        switch (P->kb_page) {                      /* 0.6.62 (owner): SEL (IN SCALE: B1..B3) turns the pages */
        case 1:
            add(o, EC_IT_PARAM, EC_P_KB_SCALE, "SCALE");
            add(o, EC_IT_PARAM, EC_P_KB_ROOT, "ROOT");
            add(o, EC_IT_PARAM, EC_P_KB_LAYOUT, "LAYOUT");
            add(o, EC_IT_PARAM, EC_P_LENGTH, "LEN");
            break;
        case 2:
            add(o, EC_IT_PARAM, EC_P_FILTER_CUTOFF, "CUTOFF");
            add(o, EC_IT_PARAM, EC_P_FILTER_RES, "RESO");
            add(o, EC_IT_PARAM, EC_P_ENV_ATTACK, "ATTACK");
            add(o, EC_IT_PARAM, EC_P_ENV_RELEASE, "RELEASE");
            break;
        case 0:
            if (ec_kb_slice_track())
                add(o, EC_IT_PARAM, EC_P_SLICE_INDEX, "SLICE");
            else
                add(o, EC_IT_UX, EC_UX_OCT, "OCTAVE");
            add(o, EC_IT_PARAM, EC_P_PITCH, "PITCH");
            add(o, EC_IT_PARAM, EC_P_VELOCITY, "VEL");
            add(o, EC_IT_UX, EC_UX_TARGET, "STEP");
            break;
        default: {                                 /* 0.6.66: a borrowed lane (TRIG, WARP) */
            kbv_t vw[KB_VIEWS];
            const int nv = kb_views(vw), k = P->kb_page - EC_KB_PAGES;
            ec_page_t t;
            int i;
            if (k < 0 || k >= nv)
                break;
            ec_page_items(vw[k].cat, vw[k].page, ec_app_params(A), 0, &t);
            for (i = vw[k].lane * 4; i < vw[k].lane * 4 + 4 && i < t.n && o->n < EC_PAGE_ITEMS; i++)
                o->it[o->n++] = t.it[i];
        } break;
        }
        return 1;
    case EC_MODE_OVERVIEW:                         /* 0.6.96 (issue 3): the screen is the six lanes, no cells */
        memset(o, 0, sizeof *o);
        o->title = "OVERVIEW";
        o->pic = EC_PIC_STEPS;
        return 1;
    case EC_MODE_PAGES:
        memset(o, 0, sizeof *o);
        o->title = "PAGES";
        o->pic = EC_PIC_STEPS;
        if (A->bus)
            return 1;
        add(o, EC_IT_PARAM, EC_P_PATTERN_STEPS, "LENGTH");
        add(o, EC_IT_PARAM, EC_P_RATE, "RATE");    /* 0.6.14 (owner): only a knob's parameter sits in a cell; the
                                                    * loop (set by the keys) is in the header (ec_pn_loop_text) */
        return 1;
    case EC_MODE_SAMPLER:
        memset(o, 0, sizeof *o);
        o->title = "SAMPLER";
        o->pic = EC_PIC_STEPS;
        add(o, EC_IT_UX, EC_UX_SLEN, "LENGTH");
        add(o, EC_IT_UX, EC_UX_SGAIN, "GAIN");
        add(o, EC_IT_UX, EC_UX_SMON, "MONITOR");
        add(o, EC_IT_UX, EC_UX_FREE, "FREE");
        return 1;
    default: break;
    }
    if (!A->scr && A->cat == EC_CAT_FILE && ec_page_pic(EC_CAT_FILE, A->page[EC_CAT_FILE], 0) == EC_PIC_FILE) {
        memset(o, 0, sizeof *o);                   /* the browser's (fixed) */
        o->title = "BROWSE";
        o->pic = EC_PIC_FILE;
        add(o, EC_IT_UX, EC_UX_FSLOT, "SLOT");
        add(o, EC_IT_UX, EC_UX_FLEN, "LENGTH");
        add(o, EC_IT_UX, EC_UX_FBPM, "BPM");
        add(o, EC_IT_UX, EC_UX_FREE, "FREE");
        return 1;
    }
    if (!A->scr && A->cat == EC_CAT_PAT && !A->bus) {   /* PATTERN LAUNCH (the mock's): PLAYING, NEXT, the layout's */
        ec_page_t lp;
        int i;
        ec_page_items(EC_CAT_PAT, A->page[EC_CAT_PAT], ec_app_params(A), 0, &lp);
        memset(o, 0, sizeof *o);
        o->title = lp.title;
        o->pic = lp.pic;
        add(o, EC_IT_UX, EC_UX_PLAYING, "PLAYING");
        add(o, EC_IT_UX, EC_UX_NEXT, "NEXT");
        for (i = 0; i < 2 && i < lp.n; i++)
            o->it[o->n++] = lp.it[i];
        return 1;
    }
    if (!A->scr && A->cat == EC_CAT_XFD && A->e5.anchor && !A->bus) {   /* A / B held: the page it came from */
        const int c = P->xf_from >= 0 && P->xf_from < EC_NCAT ? P->xf_from : EC_CAT_FILT;
        ec_page_items(c, A->page[c], ec_app_params(A), 0, o);
        if (ec_ux_lanes(o->n) > 1)                 /* (its active lane's four) */
            {
                const int l = A->ux.lane[c] < ec_ux_lanes(o->n) ? A->ux.lane[c] : 0;
                int i;
                for (i = 0; i < 4 && l * 4 + i < o->n; i++)
                    o->it[i] = o->it[l * 4 + i];
                o->n = i;
            }
        return 1;
    }
    if (!A->scr && A->cat == EC_CAT_XFD) {         /* the layout's fader cell, then the scene counts */
        int has_glide = 0, i;
        ec_page_items(EC_CAT_XFD, A->page[EC_CAT_XFD], ec_app_params(A), 0, o);
        for (i = 0; i < o->n; i++)
            has_glide |= o->it[i].kind == EC_IT_UX;
        if (!has_glide && o->n <= 1) {
            if (o->n == 1 && o->it[0].kind == EC_IT_E5 && o->it[0].id == EC_X_XFD)
                o->it[0].label = "POSITION";
            add(o, EC_IT_UX, EC_UX_GLIDE, "GLIDE");
            add(o, EC_IT_UX, EC_UX_ALOCKS, "A LOCKS");
            add(o, EC_IT_UX, EC_UX_BLOCKS, "B LOCKS");
        }
        return 1;
    }
    return 0;
}

void ec_pn_loop_text(char *out, int cap)
{
    const int pages = ec_pages_count();
    int i, first = -1, last = -1, n = 0;
    for (i = 0; i < pages && i < 16; i++)
        if (ec_e5_page_in_loop(&A->proj, A->track, i, pages)) {
            if (first < 0)
                first = i;
            last = i;
            n++;
        }
    if (n == pages || first < 0)
        snprintf(out, (size_t)cap, "ALL");
    else if (n == last - first + 1)
        snprintf(out, (size_t)cap, first == last ? "%d" : "%d-%d", first + 1, last + 1);
    else
        snprintf(out, (size_t)cap, "%d PGS", n);
}

/* FILE: the file under the browser's cursor: its pool slot's sample, or the preview's */
static const ec_ss_sample_t *cursor_sample(const char **path)
{
    int d, f, s;
    const char *p;
    ec_file_entry(A->cursor, &d, &f);
    p = !d && f >= 0 ? ec_browse_path(f) : 0;
    if (path)
        *path = p;
    if (!p)
        return 0;
    s = ec_file_pooled(p);
    if (s >= 0 && A->slot[s].handle >= 0 && ec_ss_ready(A->slot[s].handle))
        return ec_ss_ready(A->slot[s].handle);
    if (P->pv_state == EC_PV_READY && P->pv_handle >= 0 && !strcmp(P->pv_path, p))
        return ec_ss_ready(P->pv_handle);
    return 0;
}

static float free_mib(void) { return (float)ec_ss_free_frames() * 4.0f / 1048576.0f; }

float ec_pn_item_value(int id)
{
    switch (id) {
    case EC_UX_FSLOT: return (float)(ec_file_next_free() + 1);
    case EC_UX_FLEN: {
        const ec_ss_sample_t *x = cursor_sample(0);
        return x && x->rate ? (float)x->frames / (float)x->rate : 0;
    }
    case EC_UX_FBPM: {
        const char *p;
        const ec_ss_sample_t *x = cursor_sample(&p);
        const int s = p ? ec_file_pooled(p) : -1;
        if (s >= 0)
            return A->proj.slot[s].bpm;
        if (x && x->bpm > 0)
            return x->bpm;
        return p ? ec_bpm_from_name(strrchr(p, '/') ? strrchr(p, '/') + 1 : p) : 0;
    }
    case EC_UX_FREE: return free_mib();
    case EC_UX_SLEN: return (float)A->rec.len;
    case EC_UX_SGAIN: return P->smp_gain_db;
    case EC_UX_SMON: return (float)P->smp_mon;
    case EC_UX_TARGET: return (float)P->target;
    case EC_UX_OCT: return (float)P->oct;
    case EC_UX_GLIDE: return (float)ec_as->glide;
    case EC_UX_ALOCKS: return (float)ec_scene_count(&A->proj.e5.sc, 0);
    case EC_UX_BLOCKS: return (float)ec_scene_count(&A->proj.e5.sc, 1);
    case EC_UX_ADVANCE: return (float)ec_as->advance;
    case EC_UX_MIDI_IN: return (float)A->proj.midi.in_ch[A->track];
    case EC_UX_MIDI_OUT: return (float)A->proj.midi.out_ch[A->track];
    case EC_UX_MIDI_SL: return (float)A->proj.midi.slices[A->track];
    case EC_UX_PLAYING: return (float)A->proj.current;
    case EC_UX_FXT0:
    case EC_UX_FXT0 + 1:
    case EC_UX_FXT0 + 2:
    case EC_UX_FXT0 + 3:
    case EC_UX_FXT4: return (float)ec_fx_slot_machine(id - EC_UX_FXT0);
    case EC_UX_SMODE: return ec_app_params(A)[EC_P_SEND_TAP];
    case EC_UX_NEXT: return (float)A->seq.pending;
    default: return 0;
    }
}

void ec_pn_item_format(int id, float x, char *out, int cap)
{
    static const char *const G[4] = {"INST", "FAST", "MED", "SLOW"};
    const int n = (int)floorf(x + 0.5f);
    switch (id) {
    case EC_UX_TARGET:
        if (n <= 0)
            snprintf(out, (size_t)cap, "LIVE");
        else
            snprintf(out, (size_t)cap, "%d", n);
        break;
    case EC_UX_OCT: snprintf(out, (size_t)cap, "%+d", n); break;
    case EC_UX_PLOOP: ec_pn_loop_text(out, cap); break;
    case EC_UX_GLIDE: snprintf(out, (size_t)cap, "%s", G[clampi(n, 0, 3)]); break;
    case EC_UX_ADVANCE: snprintf(out, (size_t)cap, "%s", n ? "ON" : "OFF"); break;
    case EC_UX_MIDI_IN:
    case EC_UX_MIDI_OUT:
        if (n <= 0)
            snprintf(out, (size_t)cap, "OFF");
        else
            snprintf(out, (size_t)cap, "%d", n);
        break;
    case EC_UX_MIDI_SL: {
        static const char *const SL[EC_MSL_N] = {"16 WHT", "32 WHT", "16 CHR", "32 CHR"};
        snprintf(out, (size_t)cap, "%s", SL[clampi(n, 0, EC_MSL_N - 1)]);
    } break;
    case EC_UX_FSLOT:
        if (n <= 0)
            snprintf(out, (size_t)cap, "FULL");
        else
            snprintf(out, (size_t)cap, "%d", n);
        break;
    case EC_UX_FLEN:
        if (x <= 0)
            snprintf(out, (size_t)cap, "--");
        else
            snprintf(out, (size_t)cap, "%.1fS", (double)x);
        break;
    case EC_UX_FBPM:
        if (x <= 0)
            snprintf(out, (size_t)cap, "--");
        else if (fabsf(x - floorf(x + 0.5f)) < 0.05f)
            snprintf(out, (size_t)cap, "%d", n);
        else
            snprintf(out, (size_t)cap, "%.1f", (double)x);
        break;
    case EC_UX_FREE: snprintf(out, (size_t)cap, "%dM", (int)floorf(x)); break;
    case EC_UX_SLEN: {
        static const int B[6] = {0, 1, 2, 4, 8, 16};
        const int b = B[clampi(n, 0, 5)];
        if (b)
            snprintf(out, (size_t)cap, "%d BAR%s", b, b > 1 ? "S" : "");
        else
            snprintf(out, (size_t)cap, "FREE");
    } break;
    case EC_UX_SGAIN: snprintf(out, (size_t)cap, "%+dDB", n); break;
    case EC_UX_SMON: snprintf(out, (size_t)cap, "%s", n ? "ON" : "OFF"); break;
    case EC_UX_PLAYING:
    case EC_UX_NEXT:
        if (n < 0)
            snprintf(out, (size_t)cap, "--");
        else
            snprintf(out, (size_t)cap, "%c%d", 'A' + n / EC_BANK_PATS, n % EC_BANK_PATS + 1);
        break;
    case EC_UX_SMODE: snprintf(out, (size_t)cap, "%s", n == 2 ? "POST" : "PRE"); break;
    default:
        if (id >= EC_UX_FXT0 && id <= EC_UX_FXT4) {   /* 0.6.3 */
            snprintf(out, (size_t)cap, "%s", n <= EC_FX_NONE ? "NONE" : ec_fx_name(n));
            break;
        }
        snprintf(out, (size_t)cap, "%d", n);
        break;
    }
}

float ec_pn_item_frac(int id, float x)
{
    switch (id) {
    case EC_UX_TARGET: {
        const int len = ec_seq_pattern_steps(&A->seq, A->track);
        return len ? x / (float)len : 0;
    }
    case EC_UX_OCT: return (x + 3.0f) / 6.0f;
    case EC_UX_GLIDE: return x / 3.0f;
    case EC_UX_ALOCKS:
    case EC_UX_BLOCKS: return x > 64 ? 1.0f : x / 64.0f;
    case EC_UX_ADVANCE: return x;
    case EC_UX_MIDI_IN:
    case EC_UX_MIDI_OUT: return x / 16.0f;
    case EC_UX_MIDI_SL: return x / (float)(EC_MSL_N - 1);
    case EC_UX_PLAYING:
    case EC_UX_NEXT: return x < 0 ? 0 : x / (float)(EC_NPAT - 1);
    case EC_UX_FSLOT: return x / (float)EC_NSLOT;
    case EC_UX_FLEN: return x > 16 ? 1.0f : x / 16.0f;
    case EC_UX_FBPM: return x <= 0 ? 0 : (x - 20.0f) / 280.0f;
    case EC_UX_FREE: {
        const float cap = (float)ec_ss_capacity_bytes() / 1048576.0f;
        return cap > 0 ? x / cap : 0;
    }
    case EC_UX_SLEN: return x / 4.0f;
    case EC_UX_SGAIN: return (x + 24.0f) / 48.0f;
    case EC_UX_SMON: return x;
    case EC_UX_SMODE: return x - 1.0f;
    default:
        if (id >= EC_UX_FXT0 && id <= EC_UX_FXT4)
            return (x - 1.0f) / (float)(EC_FX_COUNT - 1);
        return 0;
    }
}

void ec_pn_item_edit(int id, int det)
{
    switch (id) {
    case EC_UX_TARGET: ec_kb_target(det); break;
    case EC_UX_OCT: ec_kb_oct(det > 0 ? 1 : -1); break;
    case EC_UX_GLIDE:
        P->as.glide = (uint8_t)clampi(P->as.glide + (det > 0 ? 1 : -1), 0, 3);
        ec_as_store();
        break;
    case EC_UX_ADVANCE:
        P->as.advance = det > 0;
        ec_as_store();
        break;
    case EC_UX_MIDI_IN:                            /* 0.6.104: the track's MIDI rows (the project's) */
    case EC_UX_MIDI_OUT:
    case EC_UX_MIDI_SL: {
        ec_midiset_t *m = &A->proj.midi;
        uint8_t *x = id == EC_UX_MIDI_IN ? &m->in_ch[A->track] : id == EC_UX_MIDI_OUT ? &m->out_ch[A->track]
                                                                                      : &m->slices[A->track];
        *x = (uint8_t)clampi(*x + det, 0, id == EC_UX_MIDI_SL ? EC_MSL_N - 1 : 16);
        ec_app_mark_dirty();
    } break;
    case EC_UX_SLEN:                               /* (not while a take is armed or running) */
        if (A->rec.state == EC_RS_IDLE)
            A->rec.len = clampi(A->rec.len + (det > 0 ? 1 : -1), 0, 4);
        break;
    case EC_UX_SGAIN: P->smp_gain_db = (float)clampi((int)P->smp_gain_db + det, -24, 24); break;
    case EC_UX_SMON: P->smp_mon = det > 0; break;
    case EC_UX_SMODE: {                            /* the track's (a bus targeted: the knob path would edit the bus) */
        float *v = ec_app_params(A);
        ec_e5_edit_param(A->track, EC_P_SEND_TAP, 0);
        v[EC_P_SEND_TAP] = det > 0 ? 2.0f : 1.0f;
        ec_seq_touch(&A->seq, A->track);
        ec_app_mark_dirty();
    } break;
    default:
        if (id >= EC_UX_FXT0 && id <= EC_UX_FXT4)
            ec_fx_type_step(id - EC_UX_FXT0, det);
        break;
    }
    A->redraw = 1;
}

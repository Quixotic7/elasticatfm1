/* SPDX-License-Identifier: GPL-3.0-only */
/* 0.6.105: MIDI in, docs/MIDI-LANES-PLAN.md step 3 (I1, I2, I3, I6, I7, I8, I10, I11).
 *
 * Which tracks a message reaches (APP SETTINGS > MIDI): on CTRL CH, the selected track (whatever NOTES IN says);
 * else NOTES IN: SEL TRK the selected track (any channel), CH 1-6 every track whose MIDI IN (LOOP SETUP) is the
 * channel, OFF none. A bus selected (S1 / S2 / MST): nothing on SEL.
 *
 * Notes: a TRIG (or any pitched) track plays the note (C4 = 60 = NOTE 0), snapped to its KEYBOARD scale; VOICE
 * MODE POLY on TRIG: a note past the first is its own chord voice. SLICE / RAZOR tracks play slice pads and LOOP
 * tracks loop keys from C3 (48) up, MIDI SLICE picking the keys (16 / 32, white keys or every key). On the selected
 * track a note is also what a key would be: KEYBOARD's step entry takes it (a target step, REC off), live REC
 * records it (with its held length).
 * Control: CC 7 VOL and CC 10 PAN, channel pressure (AT), pitch bend (BEND RANGE) on the tracks reached; on CTRL CH
 * CC 115 PLAY / STOP, 116 REC, 117 CAPTURE (a value >= 64 = a press), 70-73 K1-K4 of the page on screen (pick-up;
 * once one has come in, the four values go out on CTRL CH when K1-K4 change meaning), 50-55 mute T1-T6, 56-61
 * solo (>= 64 on); Start / Continue / Stop (0.6.107: with the clock, ec_mclock.c) and MMC Play / Stop / Record
 * work the transport; CC 120 / 123 let every
 * note on the channel go. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ec_app.h"
#include "ec_midi.h"
#include "ec_fx.h"
#include "ec_pages.h"

#define A (&ec_app)
#define P (&ec_app.pn)

enum { K_PITCH, K_CHORD, K_PAD, K_LOOP };
#define NN 32                                      /* notes held at once (live REC's key slots 32..63) */
typedef struct {
    uint8_t on, ch, note, track, kind, entry, rec;
    int8_t key;                                    /* the pad / loop key 1..32, or the chord slot */
    int8_t semis;
    uint32_t stamp;
} note_t;

static note_t g_n[NN];
static uint32_t g_stamp;
static float g_at[EC_NTRACK], g_bend[EC_NTRACK];
static int g_bend_sel = -1;                        /* the track SEL's bend went to */
static uint8_t g_sx[16];                           /* a SysEx message (MMC) */
static int g_sxn;
static int g_fb, g_fb_sig = -1;                    /* CC 70-73 seen: K1-K4 go out on a change of meaning */
static uint32_t g_fb_ms;

static int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static int iv(const float *v, int id) { return (int)floorf(v[id] + 0.5f); }
static float *tv(int t) { return ec_project_track(&A->proj, t)->v; }
static int is_slice(int m) { return m >= EC_MACH_GRID_SLICE && m <= EC_MACH_RAZOR_POLY; }

void ec_midi_init(void)
{
    int t;
    memset(g_n, 0, sizeof g_n);
    g_sxn = 0;
    g_fb = 0;
    g_fb_sig = -1;
    g_bend_sel = -1;
    for (t = 0; t < EC_NTRACK; t++) {
        g_at[t] = g_bend[t] = 0;
        ec_dsp_bend(A->dsp, t, 0);
    }
    ec_mclock_init();
    ec_mout_init();
}

float ec_midi_at(int t) { return t >= 0 && t < EC_NTRACK ? g_at[t] : 0; }
float ec_midi_bend(int t) { return t >= 0 && t < EC_NTRACK ? g_bend[t] : 0; }
int ec_midi_held(void)
{
    int i, n = 0;
    for (i = 0; i < NN; i++)
        n += g_n[i].on;
    return n;
}

/* the tracks a channel's message reaches (bit t); *sel: through the selected track (CTRL CH, SEL TRK) */
static unsigned targets(int ch, int *sel)
{
    unsigned m = 0;
    int t;
    *sel = 0;
    if (ch == ec_as->ctrl_ch - 1 || ec_as->notes_in == EC_NOTES_SEL) {
        *sel = 1;
        return A->bus ? 0 : 1u << A->track;
    }
    if (ec_as->notes_in == EC_NOTES_CH)
        for (t = 0; t < EC_NTRACK; t++)
            if (A->proj.midi.in_ch[t] == ch + 1)
                m |= 1u << t;
    return m;
}

/* MIDI SLICE: note n's key 1..16 / 1..32 from C3, 0 none */
static int key_of(int n, int mode)
{
    static const int8_t W[12] = {0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6};   /* a white key's index in its octave */
    const int keys = mode == EC_MSL_32W || mode == EC_MSL_32C ? 32 : 16;
    const int d = n - 48;
    int k;
    if (d < 0)
        return 0;
    if (mode == EC_MSL_16C || mode == EC_MSL_32C)
        k = d + 1;
    else {
        if (W[d % 12] < 0)
            return 0;
        k = d / 12 * 7 + W[d % 12] + 1;
    }
    return k <= keys ? k : 0;
}

/* the selected track, a target step, REC off, in KEYBOARD: step entry */
static int entry_on(int t) { return t == A->track && !A->bus && ec_app_mode() == EC_MODE_KEYBOARD && P->target && !ec_liverec_on(); }

static void release(int i)
{
    note_t *x = &g_n[i];
    const int t = x->track;
    int j, best = -1;
    if (!x->on)
        return;
    x->on = 0;
    switch (x->kind) {
    case K_PAD: ec_seq_slice_pad(&A->seq, t, x->key, 0, 0); break;
    case K_LOOP:
        if (A->seq.tr[t].live_keys >> (x->key - 1) & 1u)
            ec_seq_loop_key(&A->seq, t, x->key, 0);
        break;
    case K_CHORD: ec_seq_chord_key(&A->seq, t, x->key, 0, 0, 0); break;
    default:
        ec_seq_keyboard(&A->seq, t, (float)x->semis, 0, 0);
        for (j = 0; j < NN; j++)                   /* mono: the newest note still held sounds (as the keys) */
            if (g_n[j].on && g_n[j].track == t && g_n[j].kind == K_PITCH &&
                (best < 0 || g_n[j].stamp > g_n[best].stamp))
                best = j;
        if (best >= 0)
            ec_seq_keyboard_retune(&A->seq, t, (float)g_n[best].semis);
        break;
    }
    if (x->entry)
        ec_kb_midi_entry(0, 0, 0, 0);
    if (x->rec)
        ec_liverec_key(32 + i, 0);
    A->redraw = 1;
}

static int free_slot(void)
{
    int i, old = 0;
    for (i = 0; i < NN; i++) {
        if (!g_n[i].on)
            return i;
        if (g_n[i].stamp < g_n[old].stamp)
            old = i;
    }
    release(old);                                  /* (all held: the oldest goes) */
    return old;
}

static void play(int t, int ch, int n, int vel)
{
    const float *v = tv(t);
    const int m = iv(v, EC_P_MACHINE), sel = t == A->track && !A->bus;
    const float fv = (float)vel / 127.0f;
    const int i = free_slot();
    note_t *x = &g_n[i];
    memset(x, 0, sizeof *x);
    x->ch = (uint8_t)ch;
    x->note = (uint8_t)n;
    x->track = (uint8_t)t;
    x->stamp = ++g_stamp;
    if (is_slice(m) || m == EC_MACH_LOOP) {        /* I3: the keys from C3 */
        const int k = key_of(n, A->proj.midi.slices[t]);
        const int entry = sel && is_slice(m) && entry_on(t);
        if (!k || (is_slice(m) && k > clampi(iv(v, EC_P_SLICE_COUNT), 1, 32)))
            return;
        if (sel && !entry)
            ec_liverec_capture();                  /* (CAPTURE's first note starts playback) */
        if (is_slice(m)) {
            ec_seq_slice_pad(&A->seq, t, k, 1, fv);
            x->kind = K_PAD;
        } else {
            ec_seq_loop_key(&A->seq, t, k, 1);
            x->kind = K_LOOP;
        }
        x->key = (int8_t)k;
        if (entry) {
            ec_kb_midi_entry(1, 0, k, vel);
            x->entry = 1;
        } else if (sel) {
            ec_liverec_loop(k, is_slice(m), vel);
            ec_liverec_key(32 + i, 1);
            x->rec = 1;
        }
    } else {
        const int semis = clampi(ec_kb_snap_track(t, n - 60), -60, 60);
        const int entry = sel && entry_on(t);
        if (sel && !entry)
            ec_liverec_capture();
        x->semis = (int8_t)semis;
        if (m == EC_MACH_LOOP_TRIG && iv(v, EC_P_TRIG_POLY) == 2 && A->seq.tr[t].kb_down > 0) {
            int s, j, used;                        /* POLY: a voice of its own (slots 25..32: the keys count from 9) */
            for (s = 25; s <= 32; s++) {
                for (used = 0, j = 0; j < NN; j++)
                    used |= g_n[j].on && g_n[j].track == t && g_n[j].kind == K_CHORD && g_n[j].key == s;
                if (!used)
                    break;
            }
            if (s > 32)
                return;
            ec_seq_chord_key(&A->seq, t, s, (float)semis, 1, fv);
            x->kind = K_CHORD;
            x->key = (int8_t)s;
        } else {
            ec_seq_keyboard(&A->seq, t, (float)semis, 1, fv);
            x->kind = K_PITCH;
        }
        if (entry) {
            ec_kb_midi_entry(1, semis, 0, vel);
            x->entry = 1;
        } else if (sel) {
            ec_liverec_note(semis, 0, vel);
            ec_liverec_key(32 + i, 1);
            x->rec = 1;
        }
    }
    x->on = 1;
    A->redraw = 1;
}

static void note_off(int ch, int n)
{
    int i;
    for (i = 0; i < NN; i++)
        if (g_n[i].on && g_n[i].ch == ch && g_n[i].note == n)
            release(i);
}

static void all_off(int ch)
{
    int i;
    for (i = 0; i < NN; i++)
        if (g_n[i].on && (ch < 0 || g_n[i].ch == ch))
            release(i);
}

/* a track param from a CC over its whole range (CC 7, CC 10, the chart, MIDI LEARN; INS 2's P1..P8 over their mapped
 * param's) */
static void cc_param(int t, int id, int val)
{
    float *v = tv(t);
    const int did = ec_param_def_id(v, id);
    const ec_param_def_t *d = &EC_PARAMS[did >= 0 ? did : id];
    float x = d->min + (d->max - d->min) * (float)val / 127.0f;
    if (d->step >= 1)
        x = floorf(x + 0.5f);
    x = ec_param_clamp(did >= 0 ? did : id, x);
    if (v[id] == x)
        return;
    v[id] = x;
    ec_seq_touch(&A->seq, t);
    ec_app_mark_dirty();
    if (t == A->track && !A->bus)
        ec_liverec_param(id, x);                   /* (live REC's AUTOMATION, as a knob) */
    A->redraw = 1;
}

static void bend(unsigned m, int sel, int val)
{
    const float st = (float)(val - 8192) / 8192.0f * (float)ec_as->bend;
    int t;
    if (sel && g_bend_sel >= 0 && !(m >> g_bend_sel & 1u)) {   /* the selection moved on: the old track unbent */
        g_bend[g_bend_sel] = 0;
        ec_dsp_bend(A->dsp, g_bend_sel, 0);
    }
    for (t = 0; t < EC_NTRACK; t++)
        if (m >> t & 1u) {
            g_bend[t] = st;
            ec_dsp_bend(A->dsp, t, st);
            if (sel)
                g_bend_sel = t;
        }
}

/* 0.6.106, I9: the CC chart. WARP 22-28: the WARP page's controls for the track's warp mode, in page order (WARP
 * RATE is 21); INSERT 1 106-109 its first four controls (the layout's FX order), 110 its MIX; INSERT 2 111-114, 118 */
static int warp_param(int t, int k)
{
    const float *v = tv(t);
    const int np = ec_cat_pages(EC_CAT_SRC, v);
    ec_page_t pg;
    int p, i, j = 0;
    for (p = 0; p < np; p++) {
        ec_page_items_bus(EC_CAT_SRC, p, v, 0, 0, &pg);
        if (!pg.title || strcmp(pg.title, "WARP"))
            continue;
        for (i = 0; i < pg.n; i++)
            if (pg.it[i].kind == EC_IT_PARAM && pg.it[i].id != EC_P_WARP_RATE && j++ == k)
                return pg.it[i].id;
        return -1;
    }
    return -1;
}

int ec_midi_chart(int t, int cc)
{
    static const struct { uint8_t cc, id; } F[] = {
        {16, EC_P_PITCH}, {17, EC_P_LOOP_START}, {18, EC_P_LOOP_END}, {19, EC_P_XFADE}, {20, EC_P_SLICE_INDEX},
        {21, EC_P_WARP_RATE}, {74, EC_P_FILTER_CUTOFF}, {76, EC_P_FILTER_RES}, {77, EC_P_FILTER_DRIVE},
        {78, EC_P_FILTER_MORPH}, {79, EC_P_FILTER_MIX}, {80, EC_P_FILTER_BALANCE}, {81, EC_P_ENV_ATTACK},
        {82, EC_P_ENV_HOLD}, {83, EC_P_ENV_DECAY}, {84, EC_P_ENV_SUSTAIN}, {85, EC_P_ENV_RELEASE},
        {86, EC_P_MENV_ATTACK}, {87, EC_P_MENV_DECAY}, {88, EC_P_MENV_SUSTAIN}, {89, EC_P_MENV_RELEASE},
        {90, EC_P_MENV_DEPTH}, {102, EC_P_LFO1_SPEED}, {103, EC_P_LFO1_DEPTH}, {104, EC_P_LFO2_SPEED},
        {105, EC_P_LFO2_DEPTH}, {12, EC_P_SEND1}, {13, EC_P_SEND2}};
    const float *v = tv(t);
    int i;
    for (i = 0; i < (int)(sizeof F / sizeof F[0]); i++)
        if (F[i].cc == cc)
            return F[i].id;
    if (cc >= 22 && cc <= 28)
        return warp_param(t, cc - 22);
    if (cc >= 106 && cc <= 110) {
        const int m = iv(v, EC_P_FX_MACHINE);
        if (m <= EC_FX_NONE)
            return -1;
        return cc == 110 ? ec_fx_mix_id(m) : ec_ins2_param(m, cc - 106);
    }
    if ((cc >= 111 && cc <= 114) || cc == 118) {
        const int m = iv(v, EC_P_INS2_MACHINE);
        if (m <= EC_FX_NONE)
            return -1;
        if (cc == 118)
            return EC_P_INS2_MIX;
        return cc - 111 < ec_ins2_count(m) ? EC_P_INS2_P1 + cc - 111 : -1;
    }
    return -1;
}

/* MIDI LEARN (APP SETTINGS > MIDI): a knob turned on a param, then within 3 s a CC: that CC moves that param */
static int g_learn_id = -1;
static uint32_t g_learn_ms;
void ec_midi_knob_turned(int k)
{
    const int id = ec_pn_knob_param(k);
    if (!P->learn_on || id < 0)
        return;
    g_learn_id = id;
    g_learn_ms = A->ms;
}

static int reserved(int ch, int cc)                /* CTRL CH's own, the channel messages, MW / EXPR */
{
    if (cc >= 120 || cc == 1 || cc == 11)
        return 1;
    return ch == ec_as->ctrl_ch - 1 && ((cc >= 50 && cc <= 61) || (cc >= 70 && cc <= 73) || (cc >= 115 && cc <= 117));
}

static int learn_take(int ch, int cc)
{
    char b[32];
    if (!P->learn_on || g_learn_id < 0 || (int32_t)(A->ms - g_learn_ms) > 3000 || reserved(ch, cc))
        return 0;
    if (ec_as_learn(cc, g_learn_id))
        snprintf(b, sizeof b, "CC %d > %s", cc, EC_PARAMS[g_learn_id].label);
    else
        snprintf(b, sizeof b, "LEARN FULL");
    ec_app_message(b);
    g_learn_id = -1;
    A->redraw = 1;
    return 1;
}

static int rec_allowed(void) { return ec_app_mode() != EC_CAT_FILE && ec_app_mode() != EC_MODE_PROJECTS; }

static void ctrl_cc(int cc, int val)
{
    const int on = val >= 64;
    if (cc >= 70 && cc <= 73) {                    /* I8: K1-K4 of the page on screen */
        ec_pn_midi_knob(cc - 70, val);
        if (!g_fb) {
            g_fb = 1;
            g_fb_sig = ec_pn_knob_sig();           /* (the controller is where the knobs are) */
        }
    } else if (cc >= 50 && cc <= 55) {             /* I11: mute T1-T6 */
        const int t = cc - 50;
        if ((tv(t)[EC_P_MUTE] > 0.5f) != on)
            ec_app_toggle_mute(t);
    } else if (cc >= 56 && cc <= 61) {             /*   .. solo */
        const int t = cc - 56;
        if ((int)(A->ux.solo >> t & 1u) != on)
            ec_app_toggle_solo(t);
    } else if (cc == 115 && on)                    /* I7: PLAY / STOP, REC, CAPTURE */
        ec_pn_play(!A->seq.playing);
    else if (cc == 116 && on && rec_allowed()) {
        P->rec_ms = A->ms;
        ec_liverec_toggle();
    } else if (cc == 117 && on && rec_allowed())
        ec_liverec_capture_take();
}

static void sysex_end(void)
{
    /* MMC: F0 7F <device> 06 <command> F7: 01 stop, 02 play, 03 deferred play, 06 record strobe, 07 record exit */
    if (g_sxn >= 6 && g_sx[0] == 0xF0 && g_sx[1] == 0x7F && g_sx[3] == 0x06) {
        switch (g_sx[4]) {
        case 0x01: ec_pn_play(0); break;
        case 0x02:
        case 0x03: ec_pn_play(1); break;
        case 0x06:
            if (!ec_liverec_on() && rec_allowed()) {
                P->rec_ms = A->ms;
                ec_liverec_toggle();
            }
            break;
        case 0x07:
            if (ec_liverec_on()) {
                P->rec_ms = A->ms;
                ec_liverec_toggle();
            }
            break;
        default: break;
        }
    }
    g_sxn = 0;
}

static void sysex_bytes(const uint8_t *b, int n, int end)
{
    int i;
    for (i = 0; i < n; i++) {
        if (b[i] == 0xF0)
            g_sxn = 0;
        if (g_sxn < (int)sizeof g_sx)
            g_sx[g_sxn++] = b[i];
    }
    if (end)
        sysex_end();
}

static void packet(uint32_t pkt)
{
    const int cin = (int)(pkt & 15u), st = (int)(pkt >> 8 & 0xFFu), d1 = (int)(pkt >> 16 & 0x7Fu),
              d2 = (int)(pkt >> 24 & 0x7Fu), ch = st & 15;
    unsigned m;
    int sel, t;
    if (ec_as->thru && cin >= 0x8 && cin <= 0xE && (st & 0xF0) == cin << 4)
        ec_plat_midi_send(pkt);                    /* 0.6.108 O4: THRU, the channel messages as they came */
    switch (cin) {
    case 0x4:
    case 0x7: {                                    /* SysEx: 3 bytes on / 3 ending */
        const uint8_t b[3] = {(uint8_t)st, (uint8_t)(pkt >> 16), (uint8_t)(pkt >> 24)};
        sysex_bytes(b, 3, cin == 0x7);
        return;
    }
    case 0x5:
    case 0x6: {                                    /* SysEx ending with 1 / 2 bytes (0x5: also a 1-byte common) */
        const uint8_t b[2] = {(uint8_t)st, (uint8_t)(pkt >> 16)};
        sysex_bytes(b, cin == 0x5 ? 1 : 2, 1);
        return;
    }
    case 0xF:                                      /* realtime: 0.6.107 the clock and the transport (ec_mclock.c) */
        ec_mclock_rt(st);
        return;
    case 0x3:                                      /* 0.6.107: Song Position */
        if (st == 0xF2)
            ec_mclock_spp(d1 | d2 << 7);
        return;
    default: break;
    }
    if ((st & 0x80) == 0)
        return;
    switch (st & 0xF0) {
    case 0x90:
        if (d2 > 0) {
            m = targets(ch, &sel);
            for (t = 0; t < EC_NTRACK; t++)
                if (m >> t & 1u)
                    play(t, ch, d1, d2);
            break;
        }
        /* fall through (velocity 0: off) */
    case 0x80: note_off(ch, d1); break;
    case 0xB0:
        if (ch == ec_as->ctrl_ch - 1)
            ctrl_cc(d1, d2);
        if (d1 == 120 || d1 == 123) {
            all_off(ch);
            break;
        }
        if (learn_take(ch, d1))
            break;
        if (!reserved(ch, d1)) {                   /* I6 CC 7 VOL, CC 10 PAN; I9 the chart; MIDI LEARN's first */
            const int lid = ec_as_learned_id(d1);
            m = targets(ch, &sel);
            for (t = 0; t < EC_NTRACK; t++)
                if (m >> t & 1u) {
                    const int id = lid > 0 ? lid : d1 == 7 ? EC_P_AMP : d1 == 10 ? EC_P_PAN : ec_midi_chart(t, d1);
                    if (id >= 0)
                        cc_param(t, id, d2);
                }
        }
        break;
    case 0xC0:                                     /* 0.6.108 I5: a program change on CTRL CH = a pattern */
        if (ch == ec_as->ctrl_ch - 1 && (ec_as->prog_chg == EC_PC_IN || ec_as->prog_chg == EC_PC_INOUT) &&
            d1 < EC_NPAT) {
            char b[8];
            ec_mout_pc_in(d1);
            ec_seq_request_pattern(&A->seq, d1);   /* (the launch quantize, as the pattern keys; stopped: at once) */
            snprintf(b, sizeof b, "%c%d", 'A' + d1 / 16, d1 % 16 + 1);
            ec_app_message(b);
            ec_app_mark_dirty();
        }
        break;
    case 0xD0:                                     /* channel pressure: the matrix's AT */
        m = targets(ch, &sel);
        for (t = 0; t < EC_NTRACK; t++)
            if (m >> t & 1u)
                g_at[t] = (float)d1 / 127.0f;
        break;
    case 0xE0:                                     /* I10: bend */
        m = targets(ch, &sel);
        bend(m, sel, d1 | d2 << 7);
        break;
    default: break;
    }
}

/* I8: once a controller has sent CC 70-73, K1-K4's values go out on CTRL CH when they come to mean something else
 * (a page, a mode, a track), for LED rings and motor knobs */
static void feedback(void)
{
    int s, k;
    if (!g_fb || (int32_t)(A->ms - g_fb_ms) < 20)
        return;
    g_fb_ms = A->ms;
    s = ec_pn_knob_sig();
    if (s == g_fb_sig)
        return;
    g_fb_sig = s;
    for (k = 0; k < 4; k++) {
        const float f = ec_pn_knob_frac(k);
        if (f >= 0)
            ec_plat_midi_send(0xBu | (uint32_t)(0xB0 | (ec_as->ctrl_ch - 1)) << 8 | (uint32_t)(70 + k) << 16 |
                              (uint32_t)(int)(f * 127.0f + 0.5f) << 24);
    }
}

void ec_midi_tick(void)
{
    uint32_t pkt;
    int n = 0;
    while (n++ < 256 && ec_plat_midi_pop(&pkt)) {
        if (ec_stems_busy())                       /* (an export runs: nothing plays into it) */
            continue;
        packet(pkt);
    }
    if (ec_as->notes_in == EC_NOTES_OFF) {         /* (turned off with notes held: they go) */
        int i;
        for (i = 0; i < NN; i++)
            if (g_n[i].on && g_n[i].ch != ec_as->ctrl_ch - 1)
                release(i);
    }
    feedback();
    ec_mclock_tick();                              /* 0.6.107 */
    ec_mout_tick();                                /* 0.6.108 */
}

/* SPDX-License-Identifier: GPL-3.0-only */
/* 0.6.108: MIDI out, docs/MIDI-LANES-PLAN.md step 5 (O2 the tracks' trigs, O3 live keys, O5 program change; O4 THRU
 * and I5 program change in are in ec_midi.c).
 *
 * A track with a MIDI OUT channel (LOOP SETUP) sends its trigs as notes as they fire (ec_seq's note sink: trig
 * conditions, ratchets, a POLY chord's notes; a muted track still sends, and keeps playing its sample: Q4), each with
 * a note off after the step's LEN; a SLICE / LOOP key goes out as the key MIDI IN takes for it (MIDI SLICE, from C3).
 * The keys played on the selected track (LOOP ENGINE's loop keys / pads, KEYBOARD) go out on its channel while held.
 * 0.6.109 (O6): K1-K4 turned by hand on a track param send its CC (a learned CC first, else the chart's, ec_midi.c)
 * on the track's channel, over the param's whole range as a CC coming in sets it.
 * A stop sends the offs still due at once. The trigs come from inside the audio call and go out through its own queue
 * (ec_plat_midi_send_rt); the keys and program changes from the tick. */
#include <math.h>
#include <string.h>

#include "ec_app.h"
#include "ec_midi.h"

#define A (&ec_app)

#define NOFF 64
typedef struct {
    uint8_t on, ch, note;
    uint64_t at;                                   /* sample time of the note off */
} off_t_;
static off_t_ g_off[NOFF];                         /* (the audio call's) */
static volatile uint32_t g_flush;                  /* the tick asks the audio call to send every off now */
typedef struct {
    uint8_t on, ch, note;
} live_t;
static live_t g_live[EC_NKEY];                     /* (the tick's) a panel key's note */
static int g_was_playing, g_pat_last = -1, g_pc_in = -1;
static int8_t g_cc_sent[EC_NTRACK][128];           /* 0.6.109: the last CC value sent + 1 (0: none) */

static int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static uint32_t pkt3(int st, int d1, int d2)
{
    return (uint32_t)(st >> 4 & 15) | (uint32_t)st << 8 | (uint32_t)(d1 & 127) << 16 | (uint32_t)(d2 & 127) << 24;
}

int ec_mout_note_of(int t, int kind, int value)
{
    static const uint8_t WN[7] = {0, 2, 4, 5, 7, 9, 11};
    int m, i;
    if (t < 0 || t >= EC_NTRACK)
        return -1;
    if (kind == EC_NOUT_NOTE)
        return clampi(60 + value, 0, 127);
    if (value < 1 || value > 32)
        return -1;
    m = A->proj.midi.slices[t];
    i = value - 1;
    if (m == EC_MSL_16C || m == EC_MSL_32C)        /* (the inverse of ec_midi.c's key_of) */
        return clampi(48 + i, 0, 127);
    return clampi(48 + i / 7 * 12 + WN[i % 7], 0, 127);
}

/* ---- the audio call ---- */
static void off_now(off_t_ *o)
{
    ec_plat_midi_send_rt(pkt3(0x80 | o->ch, o->note, 0));
    o->on = 0;
}

void ec_mout_note(int t, int kind, int value, float vel, uint32_t len)
{
    const int ch = t >= 0 && t < EC_NTRACK ? A->proj.midi.out_ch[t] : 0;
    const int n = ec_mout_note_of(t, kind, value);
    int i, free = -1, early = 0;
    if (ch < 1 || ch > 16 || n < 0 || ec_stems_busy())
        return;
    for (i = 0; i < NOFF; i++) {
        if (g_off[i].on && g_off[i].ch == ch - 1 && g_off[i].note == n) {
            off_now(&g_off[i]);                    /* the same note again: off, then on */
            free = i;
            break;
        }
        if (!g_off[i].on && free < 0)
            free = i;
    }
    if (free < 0) {                                /* (full: the soonest off goes now) */
        for (i = 1; i < NOFF; i++)
            if (g_off[i].at < g_off[early].at)
                early = i;
        off_now(&g_off[early]);
        free = early;
    }
    ec_plat_midi_send_rt(pkt3(0x90 | (ch - 1), n, clampi((int)lroundf(vel * 127.0f), 1, 127)));
    g_off[free].on = 1;
    g_off[free].ch = (uint8_t)(ch - 1);
    g_off[free].note = (uint8_t)n;
    g_off[free].at = A->seq.now + (len > 0 ? len : 1u);
}

void ec_mout_process(int frames)
{
    const int all = __atomic_exchange_n(&g_flush, 0u, __ATOMIC_ACQ_REL) != 0;
    const uint64_t end = A->seq.now + (uint64_t)(frames > 0 ? frames : 0);
    int i;
    for (i = 0; i < NOFF; i++)
        if (g_off[i].on && (all || g_off[i].at < end))
            off_now(&g_off[i]);
}

/* ---- the tick ---- */
void ec_mout_init(void)
{
    memset(g_live, 0, sizeof g_live);
    __atomic_store_n(&g_flush, 1u, __ATOMIC_RELEASE);   /* (anything left from before a reset) */
    g_was_playing = 0;
    g_pat_last = -1;
    g_pc_in = -1;
    memset(g_cc_sent, 0, sizeof g_cc_sent);
}

void ec_mout_key(int k, int t, int kind, int value, float vel)
{
    const int ch = t >= 0 && t < EC_NTRACK ? A->proj.midi.out_ch[t] : 0;
    const int n = ec_mout_note_of(t, kind, value);
    if (k < 0 || k >= EC_NKEY)
        return;
    ec_mout_key_up(k);
    if (ch < 1 || ch > 16 || n < 0)
        return;
    ec_plat_midi_send(pkt3(0x90 | (ch - 1), n, clampi((int)lroundf(vel * 127.0f), 1, 127)));
    g_live[k].on = 1;
    g_live[k].ch = (uint8_t)(ch - 1);
    g_live[k].note = (uint8_t)n;
}

void ec_mout_key_up(int k)
{
    if (k < 0 || k >= EC_NKEY || !g_live[k].on)
        return;
    ec_plat_midi_send(pkt3(0x80 | g_live[k].ch, g_live[k].note, 0));
    g_live[k].on = 0;
}

void ec_mout_pc_in(int idx) { g_pc_in = idx; }

/* 0.6.109 O6: the CC that moves param id on track t (learned first, then the chart), -1 none */
static int cc_of(int t, int id)
{
    int cc;
    for (cc = 0; cc < 128; cc++)
        if (ec_as_learned_id(cc) == id)
            return cc;
    if (id == EC_P_AMP)
        return 7;
    if (id == EC_P_PAN)
        return 10;
    for (cc = 0; cc < 128; cc++)
        if (ec_midi_chart(t, cc) == id)
            return cc;
    return -1;
}


void ec_mout_knob(int k)
{
    const int t = A->track, id = ec_pn_knob_param(k);
    const int ch = !A->bus && t >= 0 && t < EC_NTRACK ? A->proj.midi.out_ch[t] : 0;
    const float *v;
    const ec_param_def_t *d;
    int did, cc, val;
    if (id < 0 || ch < 1 || ch > 16 || ec_app_held_step(A) >= 0)   /* (a held step: a lock, not the track) */
        return;
    cc = cc_of(t, id);
    if (cc < 0)
        return;
    v = ec_project_track(&A->proj, t)->v;
    did = ec_param_def_id(v, id);
    d = &EC_PARAMS[did >= 0 ? did : id];
    val = d->max > d->min ? (int)lroundf((v[id] - d->min) / (d->max - d->min) * 127.0f) : 0;
    val = clampi(val, 0, 127);
    if (g_cc_sent[t][cc] == val + 1)
        return;
    g_cc_sent[t][cc] = (int8_t)(val + 1);
    ec_plat_midi_send(pkt3(0xB0 | (ch - 1), cc, val));
}

void ec_mout_tick(void)
{
    const int pc = ec_as->prog_chg;
    if (g_was_playing && !A->seq.playing)          /* a stop: every note still on goes off */
        __atomic_store_n(&g_flush, 1u, __ATOMIC_RELEASE);
    g_was_playing = A->seq.playing;
    if (A->proj.current != g_pat_last) {           /* O5: the pattern changed (not the one a program change asked) */
        if (g_pat_last >= 0 && (pc == EC_PC_OUT || pc == EC_PC_INOUT) && A->proj.current != g_pc_in &&
            A->proj.current >= 0 && A->proj.current < 128)
            ec_plat_midi_send(0xCu | (uint32_t)(0xC0 | (ec_as->ctrl_ch - 1)) << 8 | (uint32_t)A->proj.current << 16);
        g_pat_last = A->proj.current;
        g_pc_in = -1;
    }
}

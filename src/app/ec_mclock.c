/* SPDX-License-Identifier: GPL-3.0-only */
/* 0.6.107: MIDI clock, docs/MIDI-LANES-PLAN.md step 4 (I4 clock in, O1 clock out).
 *
 * Clock in (APP SETTINGS > MIDI > CLOCK IN):
 *   INT   the clock's ticks are not followed; Start / Continue / Stop still work PLAY (as 0.6.105).
 *   AUTO  (default) while ticks come in (24 ppqn, the last one under CLOCK_LOST_MS ago) the tempo follows them; a Start
 *         waits for the next tick (up to ARM_MS) and the playhead then stays locked to the ticks. With no clock coming
 *         in a Start plays at once, and ticks that follow lock to it (the first is its beat).
 *   EXT   as AUTO, but a Start always waits for a tick.
 * The tempo heard comes from the ticks' spacing (two beats, smoothed) plus a small correction that keeps the playhead
 * on the tick count since the Start (at most CORR_MAX faster or slower). The project's BPM is not touched: BPM edits
 * go to the project and are heard again when the clock goes (stopped, CLOCK_LOST_MS without a tick; while playing
 * the last tempo stays until the stop). Song Position (stopped) sets where a Continue resumes; Stop stops (as PLAY),
 * so a Continue with no Song Position before it starts from the top.
 * Clock out (CLOCK OUT ON): following a clock, its ticks, Start / Continue / Stop and Song Position go out as they
 * came in; else the internal clock: 24 ppqn on the playhead while playing (Start with the first tick; a resume from
 * a Song Position sends it and Continue), Stop on the stop, and the ticks keep running at the BPM while stopped. */
#include <math.h>
#include <string.h>

#include "ec_app.h"
#include "ec_midi.h"

#define A (&ec_app)

#define CLOCK_LOST_MS 300u
#define ARM_MS 100u
#define CORR_MAX 0.08
#define NT 49                                      /* tick times kept: 48 spacings = two beats */

static uint32_t g_tms[NT];
static int g_tn, g_tw;                             /* ticks kept, the next slot */
static int g_seen;                                 /* a tick has come in */
static uint32_t g_last_ms;
static double g_est;                               /* the tempo the ticks give (0: none yet) */
static int g_arm;                                  /* 1 Start / 2 Continue waits for a tick (0 none) */
static uint32_t g_arm_ms;
static int g_spp;                                  /* Song Position (16ths) for the next Continue */
static int g_run;                                  /* started by the clock: the playhead locks to the ticks */
static double g_ref;                               /* the playhead's beats at the Start's tick */
static int64_t g_ticks;                            /* ticks since it */
static int g_first;                                /* started before its first tick: that one is tick 0 */
static uint32_t g_start_ms;
static int g_out_play = -1;                        /* clock out: the transport last seen (-1: not sending) */
static int64_t g_out_next;                         /* the next tick to send while playing (24ths of a beat) */
static double g_out_acc;                           /* stopped: ticks due, fraction */
static uint32_t g_out_ms;

static void send1(int st) { ec_plat_midi_send(0xFu | (uint32_t)st << 8); }
static void send_spp(int pos)
{
    pos = pos < 0 ? 0 : pos > 16383 ? 16383 : pos;
    ec_plat_midi_send(0x3u | 0xF2u << 8 | (uint32_t)(pos & 127) << 16 | (uint32_t)(pos >> 7) << 24);
}
static int out_on(void) { return ec_as->clock_out != 0; }
static int present(void) { return g_seen && A->ms - g_last_ms < CLOCK_LOST_MS; }

void ec_mclock_init(void)
{
    g_tn = g_tw = g_seen = g_arm = g_spp = g_run = 0;
    g_est = 0;
    g_out_play = -1;
}

int ec_mclock_ext(void)
{
    if (ec_as->clock_in == EC_CLK_INT)
        return 0;
    return present() || (g_run && A->seq.playing && A->seq.ext_bpm > 0);
}

double ec_mclock_bpm(void) { return ec_mclock_ext() && g_est > 0 ? g_est : A->seq.bpm; }

static void start(int how)
{
    g_arm = 0;
    if (how == 1 && A->seq.playing)                /* Start while playing: from the top again */
        ec_pn_play(0);
    if (!A->seq.playing) {
        ec_seq_locate(&A->seq, how == 2 ? g_spp / 4.0 : 0.0);
        ec_pn_play(1);
    }
    g_spp = 0;
    g_run = A->seq.playing && ec_as->clock_in != EC_CLK_INT;
    g_ref = ec_seq_beats(&A->seq);
    g_ticks = 0;
    g_first = 1;
    g_start_ms = A->ms;
}

static void tick_in(void)
{
    double cmd;
    g_seen = 1;
    g_last_ms = A->ms;
    g_tms[g_tw] = A->ms;
    g_tw = (g_tw + 1) % NT;
    if (g_tn < NT)
        g_tn++;
    if (g_arm) {
        start(g_arm);
        g_first = 0;                               /* (this tick is tick 0) */
    } else if (g_run && A->seq.playing) {
        if (g_first) {
            g_first = 0;
            if (A->ms - g_start_ms > ARM_MS)       /* (a clock long after the Start: its tempo only) */
                g_run = 0;
        } else
            g_ticks++;
    }
    if (g_tn >= 13) {                              /* half a beat at least */
        const uint32_t t0 = g_tms[(g_tw - g_tn + NT) % NT], t1 = g_tms[(g_tw - 1 + NT) % NT];
        if (t1 > t0) {
            const double e = 60000.0 * (g_tn - 1) / (24.0 * (double)(t1 - t0));
            g_est = g_est <= 0 ? e : g_est + 0.1 * (e - g_est);
        }
    }
    if (g_est <= 0)
        return;
    cmd = g_est;
    if (g_run && A->seq.playing) {                 /* the playhead on the tick count */
        const double err = g_ref + (double)g_ticks / 24.0 - ec_seq_beats(&A->seq);
        double c = err * 0.5;
        c = c < -CORR_MAX ? -CORR_MAX : c > CORR_MAX ? CORR_MAX : c;
        cmd *= 1.0 + c;
    }
    ec_seq_follow(&A->seq, cmd);
}

void ec_mclock_rt(int st)
{
    const int mode = ec_as->clock_in;
    if (out_on() && mode != EC_CLK_INT && (st == 0xF8 || (present() && (st == 0xFA || st == 0xFB || st == 0xFC))))
        send1(st);                                 /* (following: the clock goes on as it came) */
    switch (st) {
    case 0xF8:
        if (mode != EC_CLK_INT)
            tick_in();
        break;
    case 0xFA:
    case 0xFB:
        g_arm = st == 0xFA ? 1 : 2;                /* (EXT, AUTO with a clock: on the next tick) */
        g_arm_ms = A->ms;
        if (mode == EC_CLK_INT || (mode == EC_CLK_AUTO && !present()))
            start(g_arm);                          /* (AUTO, no clock yet: at once; a first tick soon after is
                                                    * the Start's beat) */
        break;
    case 0xFC:
        g_arm = 0;
        g_run = 0;
        ec_pn_play(0);
        break;
    default: break;
    }
}

void ec_mclock_spp(int pos)
{
    if (out_on() && ec_as->clock_in != EC_CLK_INT)
        send_spp(pos);
    if (!A->seq.playing)
        g_spp = pos;
}

static void clock_out(void)
{
    const int playing = A->seq.playing;
    int k = 0;
    if (!out_on() || ec_mclock_ext()) {            /* (following: forwarded as it comes) */
        g_out_play = -1;
        return;
    }
    if (g_out_play < 0) {                          /* (starting to send) */
        g_out_play = playing;
        g_out_ms = A->ms;
        g_out_acc = 0;
        g_out_next = (int64_t)ceil(ec_seq_beats(&A->seq) * 24.0 - 1e-6);
    }
    if (playing && !g_out_play) {
        const double b = ec_seq_beats(&A->seq);
        if (ec_seq_song_beats(&A->seq) > 0.02 && b > 0.02) {   /* a resume from a position */
            send_spp((int)floor(b * 4.0 + 1e-6));
            send1(0xFB);
        } else
            send1(0xFA);
        g_out_next = (int64_t)ceil(b * 24.0 - 1e-6);
    } else if (!playing && g_out_play) {
        send1(0xFC);
        g_out_acc = 0;
    }
    if (playing) {
        const int64_t due = (int64_t)floor(ec_seq_song_beats(&A->seq) * 24.0 + 1e-6);
        for (; g_out_next <= due && k < 8; g_out_next++, k++)
            send1(0xF8);
        if (g_out_next <= due)                     /* (a stall: no burst) */
            g_out_next = due + 1;
    } else {
        g_out_acc += (double)(A->ms - g_out_ms) * (A->seq.bpm > 1 ? A->seq.bpm : 120.0) * 24.0 / 60000.0;
        for (; g_out_acc >= 1.0 && k < 8; g_out_acc -= 1.0, k++)
            send1(0xF8);
        if (g_out_acc >= 1.0)
            g_out_acc = 0;
    }
    g_out_ms = A->ms;
    g_out_play = playing;
}

void ec_mclock_tick(void)
{
    const int mode = ec_as->clock_in;
    if (g_arm && (mode == EC_CLK_INT || (mode == EC_CLK_AUTO && A->ms - g_arm_ms >= ARM_MS)))
        start(g_arm);                              /* (the clock stopped as the Start came) */
    if (g_seen && A->ms - g_last_ms >= CLOCK_LOST_MS)
        g_tn = 0;                                  /* (the next ticks measure afresh) */
    if (mode == EC_CLK_INT || (!present() && !(g_run && A->seq.playing))) {
        if (A->seq.ext_bpm > 0)
            ec_seq_follow(&A->seq, 0);             /* the project's BPM again */
        if (!present())
            g_est = 0;
        if (!A->seq.playing)
            g_run = 0;
    }
    clock_out();
}

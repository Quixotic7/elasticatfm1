/* SPDX-License-Identifier: GPL-3.0-only */
/* 0.6.98 (owner): stem export. FILE > PROJECTS, B8 (stopped): the current pattern plays once from its start, then up to
 * EXP_TAIL_S more for the tails (it stops early once everything is silent for 1 s), and every stem goes to its own 24-bit
 * stereo WAV in a folder of its own, /data/exports/<PROJECT>-<PATTERN>-<nnn>/: T1..T6 (each track as it reaches the
 * master: its filter, inserts, level and pan, its mute; no send effect), S1 / S2 (the send effects' returns) and MIX
 * (the output, through the MASTER FX). Laid together the tracks and the sends make the mix before the MASTER FX.
 *
 * The engine renders in real time, so the export is a playback: the audio callback asks the engine for the stems
 * (ec_dsp_stems), packs them to 24 bits into one ring each, and the tick streams each ring to its file (one request a
 * file in flight). A ring that would overflow (the host's writes too slow) ends the export ("DISK TOO SLOW"); any key
 * or button stops it. Either way the WAV headers are finished with what was written. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ec_app.h"
#include "ec_fs.h"
#include "ec_projfile.h"

#define A (&ec_app)
#define NS EC_DSP_STEMS
#define RING (1u << 19)                            /* bytes a stem: ~2 s at 6 bytes a frame */
#define CHUNK 1024                                 /* frames a render chunk (ec_app_audio's) */
#define EXP_TAIL_S 4.0
#define SILENT 0.0001f                             /* -80 dB */

static const char *const STEM[NS] = {"T1", "T2", "T3", "T4", "T5", "T6", "S1", "S2", "MIX"};

enum { X_IDLE, X_MKDATA, X_MKEXP, X_PROBE, X_MKDIR, X_HDR, X_ARMED, X_RUN, X_FINISH, X_FINAL_HDR };

static struct {
    int st;
    int cap;                                       /* 1 while the audio callback captures */
    int start;                                     /* the audio callback starts the transport and the capture */
    int tail;                                      /* the pattern's pass is over: the tails */
    int failed;
    int mkdata;                                    /* /data made once (a host that had not made it) */
    int k;                                         /* the file the prep / the final headers are at */
    int num;
    uint64_t play_frames, tail_frames, frames, silent_frames;
    char base[64], dir[96], path[NS][112];
    uint8_t hdr[NS][44];
    uint32_t head[NS], tail_ix[NS], wlen[NS];
    uint64_t written[NS];
    ec_fsreq_t req, wreq[NS];
    uint32_t msg_ms;
    char done_msg[32];
} X;
static uint8_t g_ring[NS][RING];
static float g_stems[NS * 2 * CHUNK];

int ec_stems_busy(void) { return X.st != X_IDLE; }

static void wav_header(uint8_t *h, uint64_t data)
{
    const uint32_t d = data > 0xFFFFFFF0u - 36u ? 0xFFFFFFF0u - 36u : (uint32_t)data;
    const uint32_t rate = EC_FS, ba = 6, br = EC_FS * 6;
    memcpy(h, "RIFF", 4);
    h[4] = (uint8_t)(d + 36), h[5] = (uint8_t)((d + 36) >> 8), h[6] = (uint8_t)((d + 36) >> 16), h[7] = (uint8_t)((d + 36) >> 24);
    memcpy(h + 8, "WAVEfmt ", 8);
    h[16] = 16, h[17] = h[18] = h[19] = 0;
    h[20] = 1, h[21] = 0;                          /* PCM */
    h[22] = 2, h[23] = 0;                          /* stereo */
    h[24] = (uint8_t)rate, h[25] = (uint8_t)(rate >> 8), h[26] = (uint8_t)(rate >> 16), h[27] = (uint8_t)(rate >> 24);
    h[28] = (uint8_t)br, h[29] = (uint8_t)(br >> 8), h[30] = (uint8_t)(br >> 16), h[31] = (uint8_t)(br >> 24);
    h[32] = (uint8_t)ba, h[33] = 0;
    h[34] = 24, h[35] = 0;
    memcpy(h + 36, "data", 4);
    h[40] = (uint8_t)d, h[41] = (uint8_t)(d >> 8), h[42] = (uint8_t)(d >> 16), h[43] = (uint8_t)(d >> 24);
}

static void set_paths(void)
{
    int k;
    snprintf(X.dir, sizeof X.dir, "/data/exports/%s-%03d", X.base, X.num);
    for (k = 0; k < NS; k++)
        snprintf(X.path[k], sizeof X.path[k], "%s/%s.wav", X.dir, STEM[k]);
}

/* the pattern's one pass: its longest track, in frames at the tempo */
static uint64_t pass_frames(void)
{
    double beats = 0;
    int t;
    for (t = 0; t < EC_NTRACK; t++) {
        const double b = ec_seq_pattern_steps(&A->seq, t) * ec_seq_step_beats(&A->seq, t);
        if (b > beats)
            beats = b;
    }
    if (beats <= 0)
        beats = 4;
    return (uint64_t)(beats * 60.0 / (A->seq.bpm > 1 ? A->seq.bpm : 120.0) * EC_FS + 0.5);
}

void ec_stems_start(void)
{
    const char *pn = ec_pf_name();
    int i, n = 0;
    if (X.st != X_IDLE)
        return;
    if (A->seq.playing || ec_seq_counting_in(&A->seq) || ec_liverec_on()) {
        ec_app_alert("STOP FIRST");
        return;
    }
    memset(&X, 0, sizeof X);
    for (i = 0; pn && pn[i] && n < 40; i++) {     /* the project's name, folder-safe */
        const char c = pn[i];
        X.base[n++] = (char)((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ? c
                             : (c >= 'a' && c <= 'z') ? c - 32 : '_');
    }
    if (!n)
        n = snprintf(X.base, sizeof X.base, "UNTITLED");
    snprintf(X.base + n, sizeof X.base - (size_t)n, "-%c%d", 'A' + A->proj.current / EC_BANK_PATS,
             A->proj.current % EC_BANK_PATS + 1);
    X.num = 1;
    set_paths();
    X.st = X_MKEXP;
    ec_app_message("EXPORT: PREPARING");
}

/* the audio callback, around each render chunk: before (on), after (the n frames rendered) */
int ec_stems_capturing(void) { return X.cap || X.start; }

/* 0.6.99: a ring without room for the next chunk holds the whole render (silence out, the song paused) until the
   writes catch up: a slow host (the browser's site storage copies a file at each write) makes the export slower,
   never shorter */
int ec_stems_hold(uint32_t n)
{
    int k;
    if (!X.cap)
        return 0;
    for (k = 0; k < NS; k++)
        if (RING - (X.head[k] - X.tail_ix[k]) < n * 6u)
            return 1;
    return 0;
}

void ec_stems_pre(void)
{
    if (X.start) {                                 /* the pattern from its start, the capture with it */
        X.start = 0;
        ec_seq_stop(&A->seq);
        ec_seq_start(&A->seq);
        X.cap = 1;
        X.frames = 0;
    }
    if (X.cap)
        ec_dsp_stems(A->dsp, g_stems, CHUNK);
}

static void capture_end(void)
{
    X.cap = 0;
    ec_dsp_stems(A->dsp, 0, 0);
    if (A->seq.playing)
        ec_seq_stop(&A->seq);
    if (X.st == X_RUN || X.st == X_ARMED)
        X.st = X_FINISH;
}

void ec_stems_post(void)
{
    int k, quiet = 1;
    uint32_t i, n;
    if (!X.cap)
        return;
    n = (uint32_t)ec_dsp_stems_frames(A->dsp);
    for (k = 0; k < NS; k++) {
        const float *s = g_stems + (size_t)k * 2 * CHUNK;
        const uint32_t used = X.head[k] - X.tail_ix[k];
        if (RING - used < n * 6u) {                /* (ec_stems_hold keeps room: not reached) */
            X.failed = 1;
            snprintf(X.done_msg, sizeof X.done_msg, "DISK TOO SLOW");
            capture_end();
            return;
        }
        for (i = 0; i < 2 * n; i++) {
            float x = s[i];
            int32_t v;
            if (x > SILENT || x < -SILENT)
                quiet = 0;
            x = x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x;
            v = (int32_t)lrintf(x * 8388607.0f);
            {
                const uint32_t p = X.head[k] % RING;   /* (a byte stream: a sample may wrap) */
                g_ring[k][p] = (uint8_t)v;
                g_ring[k][(p + 1) % RING] = (uint8_t)(v >> 8);
                g_ring[k][(p + 2) % RING] = (uint8_t)(v >> 16);
                X.head[k] += 3;
            }
        }
    }
    X.frames += n;
    if (!X.tail && X.frames >= X.play_frames) {    /* the pass is over: the transport stops, the tails ring on */
        X.tail = 1;
        if (A->seq.playing)
            ec_seq_stop(&A->seq);
    }
    if (X.tail) {
        X.silent_frames = quiet ? X.silent_frames + n : 0;
        X.tail_frames += n;
        if (X.tail_frames >= (uint64_t)(EXP_TAIL_S * EC_FS) || X.silent_frames >= EC_FS)
            capture_end();
    }
}

void ec_stems_cancel(void)
{
    if (X.st == X_IDLE)
        return;
    snprintf(X.done_msg, sizeof X.done_msg, "EXPORT STOPPED");
    if (X.st < X_ARMED) {                          /* (nothing written yet) */
        ec_fs_cancel(&X.req);
        X.st = X_IDLE;
        ec_app_message(X.done_msg);
        return;
    }
    X.start = 0;
    capture_end();
}

/* one file's write: the ring's next contiguous run */
static void stream(int k)
{
    ec_fsreq_t *r = &X.wreq[k];
    if (r->state == EC_FSR_PENDING && ec_fs_update(r) != EC_FSR_DONE)
        return;
    if (r->state == EC_FSR_DONE) {
        const int32_t res = r->result;
        r->state = EC_FSR_IDLE;
        if (res == FS_EBUSY)
            ;                                      /* (again) */
        else if (res < 0 || (uint32_t)res != X.wlen[k]) {
            X.failed = 1;
            snprintf(X.done_msg, sizeof X.done_msg, "EXPORT: %s", res < 0 ? ec_fs_strerror(res) : "SHORT WRITE");
            X.tail_ix[k] = X.head[k];              /* (the rest is dropped) */
            if (X.cap)
                capture_end();
            return;
        } else {
            X.tail_ix[k] += X.wlen[k];
            X.written[k] += X.wlen[k];
        }
        X.wlen[k] = 0;
    }
    {
        const uint32_t pend = X.head[k] - X.tail_ix[k], p = X.tail_ix[k] % RING;
        uint32_t len = pend < RING - p ? pend : RING - p;
        if (!len || (X.cap && len < 131072u && len < RING - p))   /* (while capturing: runs of 128 KiB, a write's
                     cost grows with the file in a browser; a shorter run up to the ring's end goes as it is, or a
                     full ring holding the render would wait on it for ever) */
            return;
        if (len > FS_MAX_LEN)
            len = FS_MAX_LEN;
        X.wlen[k] = len;
        ec_fs_start(r, FS_WRITE, X.path[k], 44 + (int64_t)X.written[k], g_ring[k] + p, (int32_t)len);
    }
}

void ec_stems_tick(void)
{
    int k;
    if (X.st == X_IDLE)
        return;
    if (X.st >= X_ARMED && X.st <= X_FINISH)
        for (k = 0; k < NS; k++)
            stream(k);
    if (X.st == X_RUN && A->ms - X.msg_ms >= 300u) {   /* the progress */
        char b[32];
        X.msg_ms = A->ms;
        if (X.tail)
            snprintf(b, sizeof b, "EXPORT: TAILS");
        else
            snprintf(b, sizeof b, "EXPORT %d%%", (int)(X.frames * 100 / (X.play_frames ? X.play_frames : 1)));
        ec_app_message(b);
    }
    if (X.st == X_ARMED && !X.start && X.cap)
        X.st = X_RUN;
    if (X.st == X_FINISH) {                        /* everything written: the headers' sizes */
        for (k = 0; k < NS; k++)
            if (X.wreq[k].state != EC_FSR_IDLE || X.head[k] != X.tail_ix[k])
                return;
        X.st = X_FINAL_HDR;
        X.k = 0;
    }
    if (X.st < X_ARMED || X.st == X_FINAL_HDR) {   /* the prep and the final headers: one request at a time */
        int32_t res;
        if (X.req.state == EC_FSR_PENDING && ec_fs_update(&X.req) != EC_FSR_DONE)
            return;
        if (X.req.state != EC_FSR_DONE) {
            switch (X.st) {
            case X_MKDATA: ec_fs_start(&X.req, FS_MKDIR, "/data", 0, 0, 0); break;
            case X_MKEXP: ec_fs_start(&X.req, FS_MKDIR, "/data/exports", 0, 0, 0); break;
            case X_PROBE: ec_fs_start(&X.req, FS_STAT, X.dir, 0, X.hdr[0], 16); break;
            case X_MKDIR: ec_fs_start(&X.req, FS_MKDIR, X.dir, 0, 0, 0); break;
            case X_HDR:
                wav_header(X.hdr[X.k], 0);
                ec_fs_start(&X.req, FS_WRITE, X.path[X.k], -1, X.hdr[X.k], 44);
                break;
            case X_FINAL_HDR:
                wav_header(X.hdr[X.k], X.written[X.k]);
                ec_fs_start(&X.req, FS_WRITE, X.path[X.k], 0, X.hdr[X.k], 44);
                break;
            default: break;
            }
            return;
        }
        res = X.req.result;
        X.req.state = EC_FSR_IDLE;
        if (res == FS_EBUSY)
            return;
        switch (X.st) {
        case X_MKEXP:                              /* (/data itself is the host's: never written, as ec_rec) */
            if (res == FS_ENOFOLDER || res == FS_EACCES) {
                X.st = X_IDLE;
                ec_app_alert(res == FS_ENOFOLDER ? "NO FOLDER" : "NO ACCESS");
                return;
            }
            X.st = res == FS_ENOENT && !X.mkdata ? X_MKDATA : X_PROBE;
            break;
        case X_MKDATA:
            X.mkdata = 1;
            X.st = X_MKEXP;
            break;
        case X_PROBE:
            if (res >= 0 && X.num < 999) {         /* taken: the next number */
                X.num++;
                set_paths();
            } else if (res == FS_ENOENT)
                X.st = X_MKDIR;
            else {
                X.st = X_IDLE;
                ec_app_alert(ec_fs_strerror(res));
            }
            break;
        case X_MKDIR:
            if (res < 0) {
                X.st = X_IDLE;
                ec_app_alert(ec_fs_strerror(res));
                return;
            }
            X.st = X_HDR;
            X.k = 0;
            break;
        case X_HDR:
            if (res != 44) {
                X.st = X_IDLE;
                ec_app_alert(res < 0 ? ec_fs_strerror(res) : "SHORT WRITE");
                return;
            }
            if (++X.k == NS) {                     /* every file there: play */
                X.play_frames = pass_frames();
                X.st = X_ARMED;
                X.start = 1;
            }
            break;
        case X_FINAL_HDR:
            if (++X.k == NS) {
                char b[40];
                X.st = X_IDLE;
                if (X.done_msg[0])
                    snprintf(b, sizeof b, "%s", X.done_msg);
                else
                    snprintf(b, sizeof b, "SAVED %.12s-%03d", X.base, X.num);
                if (X.failed)
                    ec_app_alert(b);
                else
                    ec_app_message(b);
            }
            break;
        default: break;
        }
    }
}

const char *ec_stems_folder(void) { return X.dir; }

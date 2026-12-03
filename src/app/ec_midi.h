/* SPDX-License-Identifier: GPL-3.0-only */
/* 0.6.105: MIDI in (docs/MIDI-LANES-PLAN.md step 3): notes play the tracks, CTRL CH steers the panel */
#ifndef EC_MIDI_H
#define EC_MIDI_H

void ec_midi_init(void);       /* every power-on: no notes held, no bend */
void ec_midi_tick(void);       /* the panel's tick: what came in since the last one */
float ec_midi_at(int t);       /* channel pressure on track t, 0..1 (the matrix's AT, with the keys') */
float ec_midi_bend(int t);     /* track t's bend in semitones */
int ec_midi_held(void);        /* notes held from MIDI (all tracks) */
int ec_midi_chart(int t, int cc);   /* 0.6.106: the param the CC chart gives cc on track t, -1 none */
void ec_midi_knob_turned(int k);    /* 0.6.106: K(k+1) turned by hand (MIDI LEARN's knob) */

#endif

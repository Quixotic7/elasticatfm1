# MIDI in / out and the step lanes: plan (2026-12-03, proposal)

Design board: "Elasticat MIDI + Step Lanes" (https://claude.ai/artifact/8H9Cuv7d4zovRiTC2nRYk1), 120x120 mockups
at 2x next to today's real screens (rendered by ec_run from the QA song). Nothing is built until the owner answers
the cards; build only what is approved.

## Today
- MIDI in: `c_midi_in` (src/plat/ec_core.c) keeps CC 1 and CC 11 on any channel for the matrix's MW / EXPR
  (APP SETTINGS > MIDI CC). Everything else is taken and ignored.
- MIDI out: `c_midi_out_take` returns nothing.
- Hosts: the FM1VST plugin passes host MIDI to `midi_in` and `midi_out_take` packets to the plugin's MIDI out; the
  Move link uses a cart's MIDI out (clock). To check: the browser player and the iOS / Android apps routing a cart's
  MIDI out to a port.

## V: step lanes (owner's request; approved as drawn on the board, 2026-12-03; built in 0.6.102, lanes 10 apart from y 12)
- V1 SHIFT + B9 / B10, or HOME held + B9 / B10, in LOOP ENGINE, TRIG and KEYBOARD: B9 = STEPS (today), B10 = LANES.
  The lit key shows which is on while SHIFT / HOME is held. One choice for the three views, kept in ui.bin.
- V2 The lanes replace only the body (TRIG's step bars, KEYBOARD's keys, LOOP ENGINE's waveform); the header and the
  knob cells stay.
- V3 One lane a track (11 px each, rows 11..76): label (inverted = selected, blue = solo, dim = silenced), 16 steps
  (trig tall, locks a blue cap, empty a dash, past LEN blank, the playing step orange), page dots on the right.
- V4 Pages: playing, each lane on its own playhead's page; stopped, the selected track's shown page.
- V5 Input unchanged: the lanes only draw.

## I: MIDI in
- I1 Notes play the selected track like the panel keys (velocity, POLY chords, scale snap, REC / CAPTURE, KEYBOARD
  step entry).
- I2 Per-track MIDI IN CH (LOOP SETUP; T1 = 1 .. T6 = 6) with NOTES IN = CH 1-6.
- I3 SLICE and LOOP tracks: notes from C3 up = slices (SLICE) or loop positions (LOOP, as the live loop keys).
  MIDI SLICE# per track in LOOP SETUP (owner, 2026-12-03): 16 WHT (default) / 32 WHT / 16 CHR / 32 CHR.
  WHT = white keys only (16 = C3-D5, 32 = C3-F7); CHR = every key (16 = C3-D#4, 32 = C3-G5). 32 = 32 slices / the
  loop in 32.
- I4 Clock in: CLOCK IN AUTO / INT / EXT, 24 ppqn, Start / Stop / Continue, Song Position; header shows EXT.
- I5 Program change = pattern, queued to the bar.
- I6 CC 7 volume, CC 10 pan on a track's channel; channel pressure = AT; velocity = VEL. CC 1 / 11 as today.
- I7 (owner, 2026-12-03) Transport and recording from MIDI, even with CLOCK IN = INT: Start / Continue / Stop work
  PLAY; MMC Play / Stop / Record where the host passes SysEx; CCs on CTRL CH (APP SETTINGS > MIDI, default 16),
  value >= 64 = a press: CC 115 PLAY / STOP, CC 116 REC (as the button), CC 117 CAPTURE. Built in step 3.
- I8 (owner, 2026-12-03) CTRL CH follows your page (auto channel): its notes play the selected track whatever NOTES IN
  says; CC 70-73 turn K1-K4 of the page on screen (pick-up, no jump); on a page or track change the four values go out
  on CTRL CH (MIDI out on) for controllers with LED rings / motor knobs. Built in step 3.
- I9 (owner, 2026-12-03) CC map for the sound on each track's MIDI IN CH (CTRL CH = the selected track), absolute over
  the knob's range: SOURCE 16 PITCH, 17 LOOP START, 18 LOOP END, 19 XFADE, 20 SLICE; WARP 21 WARP RATE, 22-28 the
  warp mode's own controls in page order; FILTER 74 CUTOFF, 76 RES, 77 DRIVE, 78 MORPH, 79 MIX, 80 BALANCE; AMP ENV
  81-85 (A H D S R); MOD ENV 86-89 (A D S R), 90 DEPTH; LFO 102/103 LFO 1 SPEED/DEPTH, 104/105 LFO 2; FX 12/13
  SEND 1/2, 106-110 INSERT 1 (four controls + MIX), 111-114 + 118 INSERT 2. Machine / warp mode / filter machine / FX
  types not on CCs. O6 sends the same numbers out. Q7: the chart + MIDI LEARN (hold a knob, move a controller;
  learned CCs global, LEARNED count on the MIDI page). End of step 3.
- I10 (Q6) Pitch bend bends the selected track / each track on its channel; BEND RANGE 1..12, 24 (default 2).
- I11 (Q6) Mute / solo on CTRL CH: CC 50-55 mute T1-T6, CC 56-61 solo T1-T6 (>= 64 on), as the MIX keys.
- RESET MIDI (Q3, Q7): last row of the MIDI page; asks (F2 = yes); every MIDI setting back to default, learned CCs
  forgotten, the open project's per-track MIDI rows back to defaults.

## O: MIDI out
- O1 Clock out (24 ppqn, Start / Stop / SPP) on the internal clock.
- O2 Per-track MIDI OUT CH: the track's trigs also go out as notes (NOTE / chord, VEL, LEN, retrigs, conditions).
- O3 Live keys out on the selected track's OUT CH.
- O4 THRU.
- O5 Program change out on a pattern change.
- O6 Later: knob turns as CCs.

## Settings
- APP SETTINGS gets a MIDI page (global, the app-settings record): NOTES IN, CLOCK IN, CLOCK OUT, PROG CHG, THRU,
  MIDI CC.
- LOOP SETUP gets MIDI IN CH and MIDI OUT CH (per track, in the project; older projects load with the defaults).

## Build order
1. Step lanes (V1-V5): no MIDI, can ship first.
2. The settings rows (APP SETTINGS MIDI page, LOOP SETUP rows) and their records. Built in 0.6.104 (LEARNED waits for
   step 3; the LOOP SETUP rows are labelled MIDI IN / MIDI OUT / MIDI SLICE).
3. Notes in and control: I1, I2, I3, I6, I7, I8, I10, I11, then the CC map I9 with MIDI LEARN and RESET MIDI.
   I1-I3, I6-I8, I10, I11 built in 0.6.105 (I8's values out once a controller has sent CC 70-73).
   I9 + MIDI LEARN + LEARNED + RESET MIDI built in 0.6.106 (LEARN: MIDI LEARN ON, turn a knob, then a CC within 3 s:
   the FM-1's knobs can't be held).
4. Clock: I4, O1 (shared 24-ppqn timing; the tests feed a clock). Built in 0.6.107 (src/app/ec_mclock.c: AUTO
   follows a clock when present, EXT waits for it, INT ignores it; the project's BPM kept; clock out forwards a
   followed clock, else 24 ppqn from the playhead and free-running while stopped).
5. Notes out: O2, O3, O4; then I5 / O5. Built in 0.6.108 (src/app/ec_mout.c + the sequencer's note sink; program
   change on CTRL CH both ways).
6. Later: O6. Built in 0.6.109 (K1-K4 turns on the track's MIDI OUT channel; learned CC first, else the chart).
Each step: code, a focused test_ux check, a UX-V2 section, a release.

## Answers (owner, 2026-12-03)
Q1 one lanes choice for the three views; Q2 each lane follows its own playhead's page; Q3 global MIDI page + per-track
rows + RESET MIDI; Q4 a MIDI OUT track keeps playing its sample (mute it for MIDI only; a muted track still sends);
Q5 CLOCK IN defaults to AUTO; Q6 add pitch bend (I10) and mute / solo by MIDI (I11); Q7 fixed chart + MIDI LEARN,
RESET MIDI back to the chart. Still open: the CC numbers in I7, I9, I11 are proposals.

# Ghost: Design Specification (v1.3)

LowKei Audio. VST3 and CLAP plugin plus a Windows standalone.
Phase 1 (design) approved 2026-10-26. Phase 2 (build) delivered as v1.0.0. v1.1.0 brings Ghost up to the LowKei Audio family baseline: Easy/Pro views, CLAP, MIDI learn, A/B morph, an OS-following theme, the shared vendor code and three validators in CI. v1.2.0 adds Revenant (the backlog's "Echo of the Dead"), a Key (sidechain) input for the detectors and Breath, and Manifest Mode (the backlog's editable Manifest). v1.3.0 adds Banshee (vowel formants), Rigor (transient shaper), Ritual (a 16-step Haunt source) and Conjure (one-click, level-matched new sounds).

---

## 1. Identity

**Ghost is the plugin that lives in the silence.** Most effects work while you play. Ghost's signature is that it comes alive when you stop: tails bloom in the gaps, the wisp appears in the empty room, and Afterlife lets the effects through only when the input goes quiet.

This positions Ghost apart from its siblings: Hall of Illusions (ghost voices, echoes) and Cascade (granular and spectral).

---

## 2. Signal flow

```
input -> [32-sample grid FIFO] -> modulation sources (from the dry input, or the Key: 1.2)
key   -> [same grid FIFO] ----------^   (and Breath's Key mode)
      -> parameter bank (host value -> Spirit Board morph -> Manifest -> mod matrix)
      -> 8-slot chain (Seance: series | Parallel: summed differences)
      -> Room (pan + distance) -> global mix / Afterlife -> tilt
      -> Grave Grab overlay -> Rewind / Spirit Box / Banish -> output gain -> safety limiter
```

- Processing always happens in whole 32-sample chunks aligned to the absolute timeline. This makes renders bit-identical whatever the host's block size, so an offline bounce matches real-time playback. The cost is 32 samples of reported latency.
- All randomness is hashed from (seed, timeline position). **Reseed** changes every random choice, and renders stay repeatable.
- Ectoplasm adds latency equal to its frame size (2048 samples; 512 in Low Latency mode). The dry path, parallel branches and Feed splits are all compensated, and the host is told immediately when the latency changes.
- When the host bypasses Ghost, the dry signal is delayed by the same latency. Switching crossfades over 256 samples.

---

## 3. Modules

### Spirit (haunted)

| Module | Core | Key controls |
|---|---|---|
| Ectoplasm | STFT spectral body with a phase-vocoder frequency per bin. Max-hold swell, frequency-dependent decay, non-accumulating phase shimmer, sustain auto-gain. | Freeze, Smear, Decay (to infinite), Decay Shape, Tilt, Haunt Silence, Quality (Eco / HQ / Low Latency) |
| Apparition | Granular pitch from a 4.5 s buffer, up to 64 grains, scale quantisation. Formant mode: YIN pitch detection with sub-sample interpolation plus pitch-synchronous grains centred on pitch marks. | Pitch, Grain Size, Density, Pitch Spread, Reverse, Scale, Key, Delay, Feedback, Width, Formant, Quality |
| Phantasm | Through-zero flanger and 6-stage asymmetric phaser; Pass-Through (pan + Doppler + air loss sweep). | Mode, Sync, Rate, Depth, Feedback, Asymmetry, Stereo, Pass-Through, Pass Speed |
| Poltergeist | Transient detector (fast vs slow envelope) triggers bursts of crushed, pitched, panned, sometimes reversed echoes that stop dead. | Sensitivity, Bits, Downsample, Burst Length, Repeats, Spacing, Chaos, Decay |
| Veil | Distance and occlusion: Next Room, Behind Wall, Underwater, Old Radio. | Mode, Distance, Occlusion, Wobble |
| Banshee (1.3) | Three TPT band-pass formants per channel (F1-F3 of a tenor's A-E-I-O-U, interpolated; k x bp for unity gain at the centre), scaled by Voice (frequencies x 2^(st/12), bandwidths x its square root) and narrowed by Resonance (0.6x to 3x Q). Shriek: a high-Q band-pass at 1.35 x F3 through tanh drive. Whisper: xorshift noise, seeded from the timeline per chunk, shaped by a 4 ms / 80 ms envelope of the input, replaces part of the input. A 300 ms mean-square auto-gain (0 to +24 dB) holds the wet level near the input's. Coefficients per 32-sample chunk. | Vowel, Voice, Resonance, Shriek, Whisper |
| Revenant (1.2) | "Echo of the Dead". A 12 s stereo memory of what the slot hears. When Silence rises (input or Key), the phrase ending 100 ms after the last sample above the Silence threshold, `Length` beats long, is frozen and replayed: linear-interpolated varispeed, 10 ms edge fades, a 90 Hz high-pass and the Tone low-pass, each repeat quieter by Decay. Recording pauses while it speaks; sound returning stops it within 30 ms. A phrase is replayed once. | Length (1 beat to 4 bars), Direction, Pitch, Tone, Repeats, Decay |

### Body (everyday)

| Module | Core | Key controls |
|---|---|---|
| Shroud | TPT state-variable filter, 12/24 dB, drive, DJ mode (low-pass left of centre, high-pass right) | Type, Slope, Cutoff, Resonance, DJ Filter, Drive |
| Echo | Cubic-interpolated delay up to 6.5 s; Digital, Tape (glide, wow, flutter, saturation), Ping-Pong | Mode, Sync (13 note values), Time, Feedback, Low/High Cut, Wow, Ducking, Width |
| Crypt | 8-line FDN with Hadamard mixing, 4-stage input diffusion, damping, modulation | Type, Size, Decay (T60), Pre-Delay, Damping, Low Cut, Movement, Width |
| Haze | Chorus (quadrature), Ensemble (3 voices + shimmer), Vibrato | Mode, Rate, Depth, Delay, Feedback, Width |
| Wither | Tape, Tube (asymmetric, DC-blocked), Fold, Crush; 2x/4x polyphase oversampling | Mode, Drive, Tone, Bits, Downsample, Oversampling, Trim |
| Pulse | Tremolo, Auto-Pan, 16-step Gate with 8 patterns | Mode, Sync, Rate, Depth, Shape, Gate Pattern, Smooth, Stereo Phase |
| Breath | Beat-locked pump curve, or (1.2, Source Key) ducking from the Key's level: attack 1-30 ms (Duck Speed), release 60 ms-1.2 s (Recovery), -40 dBFS to -6 dBFS on the Key maps to no duck to full Depth. With no Key routed, Key falls back to the beat. | Rate, Depth, Duck Speed, Recovery, Offset, Source |
| Tether | Mid/side width, mid and side gain, Linkwitz-Riley mono-below, balance | Width, Mid, Side, Mono Below, Balance |
| Rigor (1.3) | Transient shaper on the linked (stereo max) level. Onset = (fast-attack env - Speed-attack env) / fast; tail = (slow-release env (20 x Speed) - fast-release env (2 x Speed)) / slow. Gain (dB) = Attack x 15 x onset + Sustain x 15 x tail, clamped to -30..+18, smoothed over 0.5 ms. Clip: transparent below 0.5, tanh-rounded into +-1. No latency; exact at 0 / 0. | Attack, Sustain, Speed, Clip |

**Common to every module:**
- **Mix.** Equal-power for decorrelated effects (Ectoplasm, Apparition, Phantasm, Echo, Crypt, Haze); linear where the wet signal is correlated with the dry.
- **Feed.** Full, Transients or Sustain. A split processes only that part of the signal, and the rest bypasses the module, latency-compensated.
- **Bypass.** Per slot.

A module can sit in only one slot. Choosing it for another slot moves it.

---

## 4. Modulation (Haunt)

| Source | Behaviour |
|---|---|
| Wanderer 1-4 | Smooth value noise (Catmull-Rom). Speed, Min, Max, Nerve (adds a faster layer). Phase integrates speed and is re-anchored to the timeline after a seek. |
| EVP / EVP Inverted | Envelope follower with attack and release. |
| Spectral Trigger | Band-passed envelope (low and high edges). |
| Silence | 1 when the input stays under the threshold for the hold time. |
| Transient | Pulse on each detected hit. |
| Slot 1-8 Level | What each slot adds to the signal (Cross-Haunt). |
| Detect From (1.2) | Input or Key. With Key, EVP, EVP Inverted, Spectral, Silence and Transient come from a second, identical detector on the Key (run whenever a Key is routed, so it is settled when you switch), and so do Afterlife, Haunt Silence and Revenant. Wanderers and the Feed splits stay on the input. No Key routed: Input. |
| Manifest, Planchette X/Y | The macro and the board position. |
| Ritual (1.3) | A 16-step sequencer read from the beat position: step = floor(beat / step length), with every second step delayed by Swing x half a step, modulo Steps, so it is locked to the timeline (bounces match, any block size). Glide: a one-pole at the chunk rate with a time constant of 3 ms (a hard step on a mix or a filter would click) up to the whole step. Rate 1/32 to 1 Bar. Appended as source 21. |

- **Routes.** 8 routes, each with a source, a target (118 destinations in 1.3; 108 in 1.2), a depth of -100% to +100%, and a bipolar switch.
- **Drag and drop.** Dragging a source chip onto a knob creates or reuses a route.
- **Knob display.** Each knob shows one coloured band per route and a live position dot.

---

## 5. Combos

- **Seance:** series routing.
- **Parallel:** every slot hears the input; the slots' differences are summed.
- **Cross-Haunt:** slot-level sources modulating other slots (for example the reverb level shrinking grain size).
- **Manifest Mode (1.2):** **Classic** (the default) drives the fixed targets below; **Routes Only** turns them off, so Manifest does only what the mod matrix routes from the Manifest source. This is the backlog's "user-editable Manifest", built on the matrix that already existed instead of a second editor.
- **Manifest (Classic):** fixed targets. At 100%:

| Target | At Manifest 100% |
|---|---|
| Echo feedback | 0.92 |
| Apparition feedback | 0.8 |
| Apparition pitch | -12 semitones from its current value |
| Apparition density | 40 |
| Apparition spread | 50% |
| Tether width | 200% |
| Ectoplasm decay | infinite |
| Ectoplasm smear | 90% |
| Phantasm depth | 100% |
| Phantasm feedback | 85% |
| Crypt decay | 12 s |
| Haze depth | 90% |
| Poltergeist chaos | 100% |
| Veil wobble | 80% |

- **Afterlife:** the global wet amount is multiplied by the Silence detector.
- **Spirit Board:** bilinear morph across corners A-D of all morphable parameters. Uncaptured corners follow the knobs. Summon creates seeded variations. Spirit Mode drives the planchette from Wanderers 1 and 2.

---

## 5b. Conjure (1.3)

`ghost::conjure()` (Source/core/Conjure) is a pure function: the current values, the slot locks, Keep or New chain and a seed in; a new sound out.

1. **Chain.** Keep, or New: 1-2 Spirit and 1-3 Body modules not already locked, sorted by a natural rank (Revenant, Rigor, Shroud, Wither, Banshee, Apparition, Poltergeist, Phantasm, Haze, Pulse, Breath, Echo, Veil, Ectoplasm, Crypt, Tether). Locked slots keep their place, module, settings and routes.
2. **Settings.** Every control of an unlocked module is drawn around its default (+-35% of its range), choices half the time, Feed 75% Full. Tamed: feedback at most 55% of its range, Ectoplasm and Crypt decay at most 70%, drive, resonance, Shriek, Whisper and Chaos at most 60%, Revenant 1-2 returns of at most 1 bar. Left alone: Freeze (off), Quality, Oversampling, Wither Trim, the DJ filter, Breath Source. A new chain also gets one or two routes (Wanderer 1-3, Ritual or EVP, depth 15-35%) onto non-Mix controls of its modules, with a fresh Ritual pattern when Ritual is chosen.
3. **Level.** The candidate is rendered by a scratch `Engine` (attached to its own atomics, so it runs off the message thread) through 3.5 s of hits and a voice, then 6 s of silence. Rejected: not finite, quieter than -30 dB, or louder than -45 dBFS in the last second of the silence. Output is set to the inverse of the measured level, re-measured, corrected once, and accepted within 2 dB and under 0 dBFS. Up to 8 attempts, later ones leaning on smaller chains.

The processor runs it on a worker thread and applies the result on the message thread (its timer) through the sound-change gate, clears the Spirit Board corners, and pushes the previous values and preset name onto a 16-deep undo stack. Locks and undo are session-only (not saved). About 0.7 s of CPU on the build machine.

---

## 6. Special FX (momentary, automatable)

| Pad | Behaviour |
|---|---|
| Banish | Captures the last beat, plays it backwards with a rising gain, then silence until released. |
| Possess | Forces Manifest to 100% (30 ms swell, 80 ms release). |
| Grave Grab | A dedicated Ectoplasm overlay captures the output spectrum (two frames, so the pitch is exact) and sustains it; 1.8 s release. Also triggered by holding the mist in the Room. |
| Spirit Box | Beat-synced stepped band-pass (320 Hz-3.8 kHz) with static and tuning gaps. |
| Rewind | Loops the last 1/2, 1 or 2 beats backwards, with seam fades. |

Right-click a pad to latch it.

---

## 7. Interface

- **Two views on one canvas** (the family convention, as in Compass). Both use the same components; switching only re-lays them out.
  - **Easy** (the default for a new instance): the Room at 800 px wide, Manifest and the five pads in a tall panel, one Mix knob per slot, the chain and the output. A chain click opens the module menu, because there is no module panel.
  - **Pro:** the full layout below.
  - The view is saved with the session (`UI/mode`). It is not a parameter and never part of a preset.
- **Theme.** Dark and light palettes, following the OS setting live (Follow system), or fixed to Dark or Light per user (`%APPDATA%\LowKei Audio\Ghost.settings`).
  - The Room and the Spirit Board are displays and stay dark in both themes.
  - Light keeps secondary text dark grey, never light grey on light, and accents are deepened to at least 4.5:1 contrast.
  - A theme change rebuilds the editor's components on the next frame, so no stale colour survives.
- **Size and scaling.**
  - Fixed 1180 x 760 layout (plus a 44 px standalone bar), scaled as a whole: 60-200%, fixed aspect ratio.
  - The first open fits the screen; your chosen size is remembered.
  - One 30 fps frame timer (15 fps with Reduced Motion), paused while the window is hidden.
  - Software rendering by default, with an optional Direct2D renderer on Windows.
- **The Room.**
  - Fog sprites generated once from fractal noise. Density follows the wet level, colour follows the spectral centroid, size follows 16 spectrum bands.
  - A wisp with a trail, drag and fling physics that writes the Room parameters, and a base-position marker when modulated.
  - Grain particles, hit cracks and jolt, a Grave Grab frost overlay, a Manifest slice glitch, and a face at full Manifest.
- **Right panel tabs:** Spirit Board, Haunt and Matrix.
- **Lower panels:** the module editor (generated from the parameter table; empty slots show a one-click module picker), Manifest and the FX pads, the chain strip (select, change, drag to reorder, bypass, live level), and the output section (tilt, mix, output, meters, limiter and latency readout).
- **Top bar:** presets (factory categories, user presets, save), A/B with copy and Morph, Afterlife, seed and reseed, EASY/PRO, settings (theme, size, reduced motion, GPU, MIDI).
- **Chain header:** Seance and Parallel (moved from the top bar in v1.1).
- **MIDI.**
  - MIDI learn on every knob and switch (right-click). The audio thread writes atomics; a 30 Hz message-thread timer applies the values with change gestures, so hosts record them as automation.
  - The CC map is stored by parameter id with the session.
  - Notes 36-40 hold the five pads, OR-ed with the pad parameters inside the engine, so a note and the parameter give sample-identical results.
- **A/B and morph.** Two parameter snapshots, with the momentary pads excluded. Morph interpolates continuous parameters and flips stepped ones (including slot modules) at 0.5. The blend is never written back into A or B. Both slots are saved with the session.
- **Standalone bar:** load audio, play, loop, BPM, tap. Live input is processed too.
- **Tooltips** on every control.

---

## 8. Decisions made during the build

1. **"Ouija" became "Spirit Board"** in the interface and parameter names. Ouija is a Hasbro trademark, a risk for a commercial product. The internal parameter ids are unchanged.
2. **The macro is called Manifest**, avoiding a clash with the Possession plugin.
3. **32-sample grid FIFO.** Bit-identical renders across block sizes cost 0.7 ms of always-on latency.
4. **Default chain:** Apparition, Phantasm, Echo, Crypt. Ghost makes sound on first load, with no latency-adding module.
5. **Level matching.** Module wet levels were calibrated by measurement, and the 43 presets sit within about 2 dB of the input. The limiter (ceiling -0.3 dBFS, instant attack, 80 ms release) is a safety net only.
6. **Ectoplasm sustain auto-gain** keeps long decays from piling up louder than the input. Freeze is exempt.
7. **Bypass** stays latency-aligned and crossfades.
8. **Vendor code `Lwki` (v1.1).** v1.0.x used `Lkau`. Ghost moved to the family code once, on purpose, before it had users; hosts list v1.1 as a new plugin.
9. **Presets hold the sound only (v1.1):** parameters, Spirit Board corners and the name. The view, MIDI map and A/B live in the session. v1.0 preset files that also carried view settings load their sound only.
10. **CLAP via clap-juce-extensions**, pinned to the family's commit, built from the same processor. The same tests apply, and clap-validator runs in CI.
11. **Ghost keeps its own clock (v1.1.1).** In v1.0-1.1.0, any host position that was not exactly the previous position plus the block length counted as a jump, which reset the 32-sample grid and every module. Serato Studio's position reports evidently triggered this on every block (every irregular pattern tested does: jitter, a frozen or slow-updating position, a rate mismatch). Apparition then spawned a grain per block, and its feedback built a loud tone (about 344 Hz, near 0 dBFS). Ghost now advances its own timeline and re-syncs only when playback starts, on a backward step of more than a block, or on a forward step of more than one block plus 50 ms. Renders in well-behaved hosts are unchanged, sample for sample.
12. **Apparition can never sustain itself (v1.1.1).** Grains spawn no faster than half the scheduled interval. The fed-back signal is scaled by the inverse of the grain gain, so one trip round the loop is at most the Feedback setting (below 1), whether grains are scattered or pitch-synchronous. The formant-mode overlap was also corrected (2 x ratio, not 2 / ratio). Preset levels moved by at most 1.2 dB and all stay within the level-matching range.
13. **Revenant is a module, not a global stage (v1.2).** As a slot it gets Mix, Feed, Bypass and a generated panel for free, and its position decides what haunts it (first in the chain: every module after it). Module types are saved by number, so it is appended to the enum (type 14) and listed with the Spirit family by `moduleMenuOrder()`.
14. **The Key rides the 32-sample grid (v1.2).** It goes through the same FIFO as the input, so Detect Key fed the input is bit-identical to Detect Input. Its detector runs whenever a Key is routed.
15. **Older sounds load at the defaults (v1.2).** APVTS leaves a parameter missing from a loaded state at its current value, so a 1.1 session loaded after Detect was set to Key would have stayed on Key. `applySoundTree` now adds every missing parameter at its default before loading.
16. **Release compatibility check (v1.2).** Every 1.1 preset and three saved 1.1 sessions were rendered by 1.1.3 and by 1.2 on one machine: all 46 identical. The check (`GhostTests compat`) is kept out of CI, because Ghost's feedback and pitch detection can grow a last-bit rounding difference between compilers.
17. **Ritual got its own tab (v1.3).** The plan put it beside the Wanderer tabs in Haunt, but that row is full and a grid there would have been 9 px a step. The fourth tab (SPIRIT BOARD | HAUNT | RITUAL | MATRIX) gives it a full panel. Its saved tab number is 3, so 1.2's numbers keep their meaning.
18. **Conjure lives in the chain strip (v1.3),** next to Seance and Parallel: it is visible in both views, and it acts on the chain. The top bar had about 8 px to spare.
19. **Banshee's auto-gain is RMS, up to +24 dB (v1.3).** Peak followers left a formant-filtered signal 4.7 dB quiet (its crest factor is far lower than broadband noise's); three narrow formants keep only a sliver of white noise, so +18 dB was not enough. Measured: within 0.1 dB on noise, -0.2 dB on music.
20. **Conjure renders with a scratch Engine, not a second processor (v1.3).** `ParamBank::attach (std::atomic<float>*)` lets an Engine run without an APVTS or a Timer, so the worker thread never touches the message thread.
21. **A Conjure lock follows its module (v1.3):** `swapSlots` swaps the locks too.
22. **Release compatibility check (v1.3).** Every 1.2 preset and three saved 1.2 sessions were rendered by 1.2.0 and by 1.3 on one machine: all 54 identical (`tests/data/compat_1_2_0.txt`).
23. **Modules hear about sound changes (v1.3).** `Module::soundChanged()` is called on every module at the instant the engine takes a new sound (the slots are silent and the output is dry). Only Banshee uses it: its 300 ms auto-gain was set for the old sound, so after a preset change it overshot for a moment (Banshee Wail to Demon Throat: 1.81x in the static check). It now re-measures with 15 ms followers for 0.1 s, hidden by the 30 ms fade-in.

---

## 9. Parameter rules

- 255 parameters, all automatable. v1.1 added none: views, theme, MIDI map and A/B are session or user state, not parameters. v1.2 added 11: Detect From, Manifest Mode, Breath Source and Revenant's eight. v1.3 added 33: Banshee's 7, Rigor's 6 and Ritual's 20 (Rate, Steps, Glide, Swing and 16 steps). The Ritual parameters are not mod targets (a route onto a step of its own source would be a loop).
- Parameter ids carry version hint 1 and are locked.
- New parameters go only at the end of `GHOST_PARAMS`, because the mod-target list is derived from table order.

---

- Adding a module or a mod target lengthens the Slot and Route Target choice lists. Sessions and presets store the index, so they are unaffected; a host automation lane drawn on a Slot or Route Target parameter would shift (no factory preset or test relies on one).

---

## 9b. Verification (1.3.0)

| Check | Result |
|---|---|
| GhostTests, full suite | 233 checks, all pass (it includes the 1.3 checks) |
| GhostTests 1.3 | 40 checks, all pass: Banshee's formants and level, Rigor's gains, Ritual's grid and swing, bit-identical renders, a 1.2 session at the 1.3 defaults, the 12 new presets within 0.6 dB, Conjure (24 draws within 1.22 dB, locks, Keep chain, Undo, the background path, save and load) |
| Static (every preset, loop wraps, restarts, host resets, sound changes) | 0 clicks over every preset (63) and every change; worst ratios wrap 1.00, restart 1.21, host reset 0.99, sound change 0.98. Found and fixed on the way: Banshee overshooting after a sound change (now re-measured quickly on the swap, the new `Module::soundChanged()`; Banshee Wail to Demon Throat 1.81 to 0.32), and Ritual Filter Gate's hard 4-octave filter steps (Glide 0.12; its sharpest step 5x lower) |
| Compatibility with 1.2.0 | 54 of 54 renders identical (worst difference 1.7e-18) |
| GhostHostCheck (VST3 host) | 45 checks, all pass (scan, 4 rates x 4 block sizes with automation, latency, bypass, state, MIDI, 63 programs, the Key bus, the editor, 8 instances) |
| pluginval, strictness 10 (Linux VST3) | All 25 test groups pass |
| CPU (one core, build machine) | Banshee 2.7%, Rigor 1.9%, eight heavy modules 16.9%. Conjure about 0.6-0.7 s per draw, on its own thread |

---

## 10. Backlog

- Done in 1.2: Echo of the Dead (Revenant), editable Manifest (Manifest Mode + the matrix).
- Done in 1.3: Banshee, Rigor, Ritual, Conjure.
- Conjure styles (genre-flavoured draws) and a "mutate" amount, held back from 1.3 to keep its scope.
- Spectral paint on a spectrogram.

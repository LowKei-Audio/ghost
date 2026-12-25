# Ghost: Design Specification (v1.10)

LowKei Audio. VST3 and CLAP plugin plus a Windows standalone.
Phase 1 (design) approved 2026-10-26. Phase 2 (build) delivered as v1.0.0. v1.1.0 brings Ghost up to the LowKei Audio family baseline: Easy/Pro views, CLAP, MIDI learn, A/B morph, an OS-following theme, the shared vendor code and three validators in CI. v1.2.0 adds Revenant (the backlog's "Echo of the Dead"), a Key (sidechain) input for the detectors and Breath, and Manifest Mode (the backlog's editable Manifest). v1.3.0 adds Banshee (vowel formants), Rigor (transient shaper), Ritual (a 16-step Haunt source) and Conjure (one-click, level-matched new sounds). v1.4.0 adds Casket (compressor, Self or Key detection), Grave (3-band EQ), a second Ritual lane with per-step Chance, and Conjure Styles and Mutate (the 1.3 backlog). v1.5.0 adds Wraith (reverse swell), Doppelganger (a drifting double), Band Feed (Lows, Mids, Highs), Spectral Paint for Ectoplasm (the backlog's spectral paint), Ritual ratchets, a gain-reduction bar on Casket's tile and preset search. v1.6.0 adds Hollow (a tuned resonator), Scenes (eight sounds switched on the beat or bar), Paint Sweep, the Lows, Mids and Highs mod sources, Undo and Redo for every edit, Dice per module and preset favourites. v1.7.0 adds Knocker (tempo-synced slice glitch), Limbo (granular drone with Freeze), Scene Morph (an XY pad across four Scenes), Mid/Side Feed, the MIDI mod sources, Euclidean Ritual with lane copy and paste, a named undo history and the Favourites Style for Conjure and Dice. v1.8.0 adds Shade (frequency shifter and ring modulator with a shifting feedback loop), Medium (vocoder), Knocker Hold and Tape Stop, slot Solo and Delta, Wanderer Sync, sample-accurate MIDI, rule-based preset tags and Scene copy and swap. v1.9.0 adds Ascension (shimmer reverb), Specter (filter-bank spectral delay), Crypt Spring and Gated, module presets, Medium's Key voice, Shade's Delay Sync, Ritual step slides and smooth stepped morphs (midpoint switches, slot crossfades). v1.10.0 adds Vortex (rotary speaker), Relic (vinyl, tape and wax aging), factory module presets and a remembered window size.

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
| Wraith (1.5) | A rising, gated reverb (the real-time "reverse reverb"). 4 all-pass diffusers per channel (142/107/379/277 samples at 48 kHz, the right channel 7% longer) into a 4-line Householder FDN (1557/1617/1491/1422 samples, fixed, so Size can be modulated without moving a read head), damped by a one-pole at 1.5 x Tone, output low-passed at Tone. T60 0.4 x 10^Size s. Gain = phase^e x sqrt(2e+1) x 0.65 (e = 0.6 + 3.4 x Rise; the factor undoes the curve's RMS), with a 4 ms raised-cosine cut at the segment's end. Beat: phase = frac(beat / Length) from the timeline. Hits: a segment starts when Ghost's transient detector exceeds 0.9 - 0.75 x Sensitivity (re-armed below half of it, 60 ms apart) and closes Length later. The reverb always runs, so a swell is never a cold start. No latency. | Trigger, Length, Size, Rise, Tone, Sensitivity |
| Doppelganger (1.5) | A mono double (L+R)/2 read from a 1.4 s line by a two-head rotating pitch shifter (50 ms window, Hann-crossfaded heads half a window apart, centred on Delay, so at 0 ct the double is exactly Delay late). Detune and Delay drift by value noise of the timeline (0.17 Hz, 0.13 Hz; Drift scales them up to 80% and 15%); Wander pans it by value noise at 0.09 Hz (equal power). The delay, detune and pan targets glide (30 ms one-pole per chunk), so a loop wrap or seek, which moves the noise to another time, slides the double instead of jolting it. Late Answer: per beat, unit(hash64(seed, beat)) < Late x 0.5 adds 250-600 ms, taken by the other of two voices with a 40 ms crossfade. Tone: one-pole high cut. | Delay, Detune, Drift, Wander, Late Answer, Tone |
| Knocker (1.7) | Slices of Grid (1/32 to 1/4 note) on the timeline; per slice, hash64(Seed ^ salt, slice) decides: knock (< Density), then reverse (< Reverse, the slice before backwards), bend (Pitch > 0 and < 0.25 + 0.5 Chaos: the slice before at 2^(st/12), st up to +-Pitch, Chaos > 0.6 may drop an octave) or stutter (the slice's first 1/R repeated, R from 2, 3, 4, 6, 8 up to Repeats, the largest at Chaos 0; each repeat down 18% x Chaos). Reads a 2-slice (3 s at 40 bpm) stereo record, positions counted in whole samples from the slice's first sample (the boundary is found from the beat, which can wobble back by a hair between chunks: ignored unless the host jumped). 2.5 ms raised-cosine edges on every repeat and on the dry/knock change; a jump keeps the old head 10 ms and crossfades. Linear Mix (a dry slice is the input exactly). | Grid, Density, Chaos, Repeats, Reverse, Pitch |
| Limbo (1.7) | A 3 s stereo record; grains (Hann, 24 at most, mono source) scheduled on the sample timeline at k x sr / Density, jittered +-17% by hash64(Seed, k); each reads Drift-scattered positions behind the input (live: 10 ms + the distance a faster grain closes, plus up to 50 ms + 0.7 s x Drift; frozen: anywhere in the held 0.9 s, clear of the last 30 ms). Pitch: +-Drift/4 semitone, and Voice Blend of the grains at the Voice (+12, -12, +7 or either octave). A grain's distance back moves by its rate each sample and by one with each recorded sample, applied with that sample's push (stopping the recording never skips a sample: that was a 1-sample hiccup, heard as a click). Freeze: the recording fades out over 20 ms (raised cosine) and stops; grains close behind the input fade out before they reach its end. Output 1 / sqrt(overlap x 0.375), a 1-pole Tone, equal-power Mix. | Freeze (a mod target), Grain Size, Density, Drift, Voices, Voice Blend, Spread, Tone |
| Shade (1.8) | Single-sideband shifter: a Niemitalo pair of 4-stage all-pass chains (coefficients squared: (c^2 + z^-2) / (1 + c^2 z^-2)), the first chain one sample late, gives re and im 90 degrees apart (the other sideband measured 49 dB down at 1 kHz); y = re cos(wt) + s im sin(wt), s = +1 up, -1 down; Both: left up, right down. Ring: y = x cos(wt). The shifter sits inside a feedback delay (5-800 ms, linear interpolation) with a DC block, a one-pole Tone and a soft clip in the loop, so each echo shifts once more (the barber pole). Spread: the right oscillator starts up to a quarter turn ahead (Shift) or runs up to 50% faster (Ring). Phases advance per sample in double and wrap; a reset or a discontinuity restarts them. Output x0.7. No latency. | Mode, Direction, Shift, Feedback, Delay, Tone, Spread |
| Medium (1.8) | Channel vocoder. 12, 20 or 32 log-spaced bands 120 Hz-7.5 kHz; per band two cascaded TPT band-passes on the modulator (the input) and on the carrier, the carrier's centres moved by Formant (2^(st/12)). Envelopes: one-pole rectifier, attack React, release 3 x React. Carrier: six PolyBLEP saws on the chord (Key, Scale, Register, as Hollow; MIDI: the latest notes, the pads 36-40 excluded) plus hash64 noise mixed by Whisper. Brightness tilts the band gains up to +-9 dB at the ends of the bank; Spread pans alternate bands (up to 80% left and right); the sum is scaled by sqrt(20 / bands). Output x9 (measured -0.6 dB wet against the reference material). Silence in is silence out (no carrier leaks). No latency. | Tuning, Key, Scale, Register, Bands, React, Whisper, Formant, Brightness, Spread |
| Ascension (1.9) | Shimmer reverb: an 8-line FDN (Hadamard, lines 31-79 ms x Size 0.6-1.6, 4 input all-passes g 0.7, damping 16 kHz x 0.16^Darken). Its output is pitch-shifted by the Interval (2, 1.5, 1.335, 4, 3, 0.5) with two crossfaded taps per channel (80 ms, sin^2 windows), DC-blocked, low-passed (0.7 x damping, at least 900 Hz) and fed back into the tank input at 0.55 x Shimmer^2 through a tanh. Freeze ramps (50 ms) the line gains to 1, the input and the shimmer to 0. Output taps x0.17 (measured +0.6 dB wet). Resets on a timeline restart. No latency. | Interval, Shimmer, Decay, Size, Pre-Delay, Darken, Movement, Freeze |
| Specter (1.9) | Spectral delay: the mid is split by a tree of Linkwitz-Riley 4th-order crossovers (two Butterworth sections each way, 7, 11 or 15 points log spaced 90 Hz-11 kHz), lowest band peeled off first. Each band has a mono delay (up to 2.5 s), time = base x 2^(Tilt x (4 pos - 2)) x (1 + 0.8 Scatter (hash - 0.5)), gliding a fifth of the way each chunk; feedback through a one-pole Tone; bands panned alternately by Width (equal power). Output x2.4 (mid only and panned: measured -1.0 dB wet on noise). No latency. | Bands, Sync, Time, Tilt, Scatter, Feedback, Tone, Width |
| Revenant (1.2) | "Echo of the Dead". A 12 s stereo memory of what the slot hears. When Silence rises (input or Key), the phrase ending 100 ms after the last sample above the Silence threshold, `Length` beats long, is frozen and replayed: linear-interpolated varispeed, 10 ms edge fades, a 90 Hz high-pass and the Tone low-pass, each repeat quieter by Decay. Recording pauses while it speaks; sound returning stops it within 30 ms. A phrase is replayed once. | Length (1 beat to 4 bars), Direction, Pitch, Tone, Repeats, Decay |

### Body (everyday)

| Module | Core | Key controls |
|---|---|---|
| Shroud | TPT state-variable filter, 12/24 dB, drive, DJ mode (low-pass left of centre, high-pass right) | Type, Slope, Cutoff, Resonance, DJ Filter, Drive |
| Echo | Cubic-interpolated delay up to 6.5 s; Digital, Tape (glide, wow, flutter, saturation), Ping-Pong | Mode, Sync (13 note values), Time, Feedback, Low/High Cut, Wow, Ducking, Width |
| Crypt | 8-line FDN with Hadamard mixing, 4-stage input diffusion, damping, modulation. 1.9 Spring: two tanks (L 26-60 ms by Size, R x1.13), each a feedback delay with 24 first-order all-passes (a = -0.62) in the loop for the chirp, a one-pole damp (1.2-4.5 kHz) in the loop and a second pole on the output, tanh on the feedback, Movement a +-0.6 ms wobble; output x1.8. 1.9 Gated: the FDN with a 4 s T60 and Plate-like diffusion, its wet cut by a gate (opens above -32 dB of input peak, 2 ms attack, hold 0.04 + 0.06 x Decay s clamped 0.08-1.2, 12 ms close, smoothstep). Either crossfades in and out over 40 ms; Room to Chamber run the 1.8 code path untouched. | Type, Size, Decay (T60), Pre-Delay, Damping, Low Cut, Movement, Width |
| Haze | Chorus (quadrature), Ensemble (3 voices + shimmer), Vibrato | Mode, Rate, Depth, Delay, Feedback, Width |
| Wither | Tape, Tube (asymmetric, DC-blocked), Fold, Crush; 2x/4x polyphase oversampling | Mode, Drive, Tone, Bits, Downsample, Oversampling, Trim |
| Pulse | Tremolo, Auto-Pan, 16-step Gate with 8 patterns | Mode, Sync, Rate, Depth, Shape, Gate Pattern, Smooth, Stereo Phase |
| Breath | Beat-locked pump curve, or (1.2, Source Key) ducking from the Key's level: attack 1-30 ms (Duck Speed), release 60 ms-1.2 s (Recovery), -40 dBFS to -6 dBFS on the Key maps to no duck to full Depth. With no Key routed, Key falls back to the beat. | Rate, Depth, Duck Speed, Recovery, Offset, Source |
| Tether | Mid/side width, mid and side gain, Linkwitz-Riley mono-below, balance | Width, Mid, Side, Mono Below, Balance |
| Casket (1.4) | Feed-forward compressor on the linked peak (Self: max of |L|, |R|; Key: the Key's per-sample peak, falling back to Self when no Key is routed). Soft-knee gain computer in dB, branching attack/release ballistics on the reduction itself. Auto Makeup: input energy and compressed energy followed alike (one-pole, 2 s), makeup = 10 log10 of their ratio, 0 to +18 dB, so it matches the programme's own level (deterministic; reset on a sound change, like the reduction). No latency; exact at 1:1. | Threshold, Ratio, Attack, Release, Knee, Makeup, Auto Makeup, Detect (Self / Key) |
| Grave (1.4) | Three Simper (trapezoidal) SVFs per channel with mixed outputs: low shelf and high shelf (Q 0.707, g scaled by sqrt A), bell (k = 1 / (Q A)). Frequencies (in log2) and gains smoothed per 32-sample chunk over 15 ms, coefficients recomputed when they move: modulation is zipper-free and stable. Exact pass-through at 0 dB. | Low, Low Freq, Mid, Mid Freq, Mid Width, High, High Freq, Output |
| Vortex (1.10) | Rotary speaker. Mid in, Drive tanh(g x)/g (g = 1 + 5 Drive), a Linkwitz-Riley crossover at 800 Hz: highs to the horn, lows to the drum, each a delay line (2 ms back) read by two mics at +-Spread x 90 degrees. Horn: delay swings 0.85 ms x Doppler with the rotation (nearer facing the mic), gain 0.6 + 0.4 facing, a 2.5 kHz one-pole blended out when facing; drum: 0.3 ms, gain 0.75 + 0.25 cos. Rates (horn 0.83 / 6.8, drum 0.67 / 5.9 Hz, Brake 0) glide per sample with tau 0.3-1.5 s (horn) and 1.2-5 s (drum) by Inertia, x1.4 slowing; phases continuous. Horn / Drum: gains sqrt(1 -+ b). Output x1.45 (measured -0.1 dB). A timeline restart resets the rotors. No latency. | Speed, Inertia, Horn / Drum, Doppler, Drive, Mic Spread |
| Relic (1.10) | Aging. A delay read 3 ms back, swung by wow (0.55 Hz sine plus smoothed value noise at 0.3 Hz, up to 2.5 ms) and flutter (9.5 Hz, 0.3 ms); tanh wear; two Butterworth low-passes and a one-pole high-pass closing in with Bandwidth (per medium: Vinyl 4-18 kHz / 25-180 Hz, Tape 3.5-18 kHz / 25-120 Hz, Wax 2.2-6.5 kHz / 250-500 Hz, Wax made up x1.5). Noise from hash64 of the sample position and Seed: clicks (up to 30/s, cubed amplitude, through a 3.2 kHz band-pass, 1.8 kHz on Wax) and dust (400/s, small), hiss (above 1.5 kHz), Vinyl rumble (25 Hz), Tape dropouts (up to -10 dB, 40 ms). Age scales the amounts by 0.2 + 1.6 Age and narrows the band. Noise Follows: the noise gain follows the input's peak (0.4 s release) x20, smoothed 50 ms. | Medium, Age, Crackle, Hiss, Wow, Flutter, Bandwidth, Wear, Noise Follows |
| Hollow (1.6) | Six feedback combs on the mono input, y = x sqrt(1 - g^2) + g LP(y[n - D]), D = sr / f minus the damping one-pole's low-frequency delay a / (1 - a) (otherwise the high notes ring flat, 35 cents at C4), g = 10^(-3 D / (T60 sr)) (at most 0.9995), cubic reads, D gliding 20 ms per chunk. Key: root = 36 + 12 x Register + Key, chord tones per Scale (Major 0 4 7 11 12 16, Minor 0 3 7 10 12 15, Pentatonic 0 2 4 7 9 12, Minor Pentatonic 0 3 5 7 10 12, Octaves 0 12 24 -12 12 24 with the doubles 3 cents sharp, Fifths 0 7 12 19 24 31). MIDI: the latest six notes (not 36-40, the pads), a chord kept after release, fewer doubled by octaves; the Key until a note. Combs panned alternately, wider with the comb number (Spread); output x 0.4, equal-power Mix. | Tuning, Key, Scale, Register, Decay, Brightness, Spread |
| Rigor (1.3) | Transient shaper on the linked (stereo max) level. Onset = (fast-attack env - Speed-attack env) / fast; tail = (slow-release env (20 x Speed) - fast-release env (2 x Speed)) / slow. Gain (dB) = Attack x 15 x onset + Sustain x 15 x tail, clamped to -30..+18, smoothed over 0.5 ms. Clip: transparent below 0.5, tanh-rounded into +-1. No latency; exact at 0 / 0. | Attack, Sustain, Speed, Clip |

**Common to every module:**
- **Mix.** Equal-power for decorrelated effects (Ectoplasm, Apparition, Phantasm, Echo, Crypt, Haze); linear where the wet signal is correlated with the dry.
- **Feed.** Full, Transients or Sustain, (1.5) Lows, Mids or Highs, and (1.7) M/S Mid or M/S Side: Mid feeds (L+R)/2 to both inputs and adds the module's output to the side (L-R)/2, untouched; Side feeds (s, -s) and keeps only the side part of the output, (oL - oR)/2, so the centre is exactly the input's. A split processes only that part of the signal, and the rest bypasses the module, latency-compensated. The bands are a Linkwitz-Riley LR4 split per slot (two global crossovers, 40 Hz-1 kHz and 1-12 kHz, the high one kept at least 1.5x the low): low = AP(f2)(LR4 low at f1), mid and high = LR4 at f2 of the LR4 high at f1, so the three sum to an all-pass (flat in level). Full, Transients and Sustain are unchanged.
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
| Lows, Mids, Highs (1.6) | The input (mono) split by its own LR4 at the Band Feed crossovers; peak followers, 5 ms attack, 120 ms release, as 0..1 over -60..0 dB. Sources 23-25. They follow the input even with Detect on Key. |
| MIDI Note, Velocity, Mod Wheel, Pitch Bend (1.7) | From the MIDI input (any channel): the last note-on (note / 127; pads 36-40 excluded) and its velocity, held; CC 1 / 127; pitch wheel / 16383. One-pole smoothed (5 ms) per chunk. Sources 26-29. Read at block start, like the pads and Hollow's notes. |
| Ritual ratchets (1.5) | Per step, per lane, 1 to 4 (32 parameters, default 1). A step with n > 1 is split into n pulses; the step's value for the first half of each, 0 for the second, evaluated per chunk from the position in the (swung) step. Skipped steps (Chance) hold without pulses. |
| Ritual 2 (1.4) | A second lane of the same sequencer (`Ritual` takes a lane index), with its own Rate, Steps (default 12, for a polyrhythm against 16), Glide, Swing and steps. Appended as source 22. |
| Step Chance (1.4) | Per step, per lane (32 parameters, default 100%). Absolute step a plays when unit(hash64(Seed ^ lane salt, a)) < its chance; a skipped step holds the value of the last step that played (a walk back, capped at 64 steps, redone only when the step changes). A pure function of seed, lane and timeline step: the same skips every pass, from any start point, at any block size. At 100% the lane is exactly the 1.3 Ritual. |

- **Routes.** 8 routes, each with a source, a target (171 destinations in 1.7; 156 in 1.6; 151 in 1.5; 139 in 1.4; 123 in 1.3), a depth of -100% to +100%, and a bipolar switch.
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

## 5c. Scenes (1.6)

Eight snapshots of every sound parameter (normalised; not the pads, the Scene number or the tempo), saved with the session (`SCENES`) and never in presets. A recall must land on the beat in every host, so the engine takes it itself:

1. The message thread writes the Scene's plain values into atomics, then bumps a request id (release ordering), with the quantise (now, beat, bar of 4 beats) and the morph (0, 1, 2, 4 or 8 beats).
2. On the audio thread, per 32-sample chunk, `runScene` reads the request, keeps the current values as `from`, and finds the switch: the next beat or bar from the chunk's beat position (now if the transport is stopped). A Scene that changes a stepped parameter (a module, a choice, a switch, a count) needs the gated swap: the engine's fade starts 22 ms before the beat, so the swap (output dry, slots silent) lands on it and the new sound fades in over 30 ms from the beat. Knobs only: from the beat, a morph (or a 10 ms glide), smoothstep in each parameter's normalised range.
3. The values are an overlay in `ParamBank`: `base()` returns the Scene's value while it is on, so everything downstream (modulation, Manifest, the board, latency) sees the Scene at once.
4. When the Scene is fully taken, the message thread (its 30 Hz timer) writes the values to the host parameters, sets the Scene parameter, and tells the engine, which then drops the overlay (now equal to the host values: nothing changes).

The **Scene** parameter (Int 0-8, not a sound parameter) is the host's way in: a change from the host (not from Ghost's own commit) is a recall request, taken on the message thread.

## 5e. Scene Morph (1.7)

Four corners (A top-left, B top-right, C bottom-left, D bottom-right), each a Scene by number (Morph Corner A-D, default 1-4). The processor hands the engine the corners' plain values when the corner choices or the Scenes change (a version count; the timer checks). Per chunk, while Morph is on and no Scene recall is running, the engine writes the overlay (the same one Scenes use): every Float sound parameter is the bilinear blend of the corners in normalised units, w = ((1-x)(1-y), x(1-y), (1-x)y, xy), x and y the effective Scene Morph X and Y (so they can be modulated); every other sound parameter is the nearest corner's. A change of nearest corner (with 0.08 of weight hysteresis) that changes a stepped parameter goes through the sound-change gate; the swap applies the new corner's stepped values. An empty corner plays the host's own values. Off: the engine keeps the morphed overlay and publishes it; the processor writes it to the host parameters (one undo step) and releases. A Scene recall switches Morph off; its machinery takes over the overlay from wherever the morph left it. Scene Morph's seven controls are not sound parameters (no undo, not in Scenes).

## 5f. Euclid, lane copy, history (1.7)

Euclid fills a lane's active steps with Bjorklund's pattern (hits spread over steps, the usual written form: E(3,8) = x..x..x., E(5,8) = x.xx.xx.), rotated later; in the view shown (Level 1/0, Chance 1/0, Ratchet 2/1). One undo step per Euclid box. Copy and paste carry a lane's 52 parameters. Each undo entry carries a label: a gesture-moment's single control by name (with its module), or what it changed (Ritual pattern, Spectral Paint, Slot n module, n controls); presets, Scenes, Conjure, Mutate, Dice, Euclid, paste and Morph label their own. Undo carries the label to Redo and back. undoSteps(n) / redoSteps(n) take several at once.

## 5g. Solo, Delta, sample-accurate MIDI (1.8)

Solo and Delta are two atomics (slot, mode) set from the panel; the engine captures the chosen slot's output (Solo) or output minus input (Delta) in both the series and parallel chains, crossfades between the normal output and the capture over 10 ms (smoothstep), and forces the global wet to 1 while listening (Mix still applies inside the slot). They are not parameters and not state: never saved, never in undo. GuiFeed publishes slot x 2 + mode for the banner.

MIDI: the processor queues every event with its sample offset (up to 512 per block) instead of applying it at the block's start. The engine splits a 32-sample chunk at each queued event (pads, notes, mod wheel, bend, all notes off) and applies it between the parts. With no events the chunk is processed in one call exactly as before, so renders without MIDI are bit-identical with 1.7 (the compatibility check). In host bypass, mod wheel, bend and all-off are applied directly so a source never sticks.

Wanderer Sync: synced, a Wanderer's phase is beat / cycle (1/16 to 8 bars) taken from the timeline each chunk; free, it runs as in 1.7. A jump (the phase more than 0.02 from where it should be) glides the output over about 15 ms.

Tags: rules on the sound (active modules, a few settings, Feed, routes from Ritual or a synced Wanderer), computed from a full parameter vector, so user presets get them the same way. The browser shows presets carrying all the chosen tags.

## 5h. Smooth stepped changes, slides, module presets (1.9)

A Scene or a morph corner whose only stepped differences are slot module types, where neither the old nor the new module has latency, both are on Full feed and neither moves between slots, swaps at once: each changed slot runs the old module beside the new one on the same input and crossfades their outputs (smoothstep) over 120 ms; the old module is not reset while it fades. Anything else stepped still goes through the sound-change gate. A Scene with a Morph length now holds its stepped values for the first half and changes them at t = 0.5 (crossfaded as above, or gated while the knobs keep blending). The XY morph's first corner still goes in through the gate.

Ritual slides: a 16-bit mask per lane (`rt_slides`, `r2_slides`) and a Slide Time per lane. On a sliding, playing, non-ratcheted step whose next step plays, the target moves linearly to the next step's value over the last Slide Time of the step, computed from the beat; the per-lane Glide still smooths it.

Medium's Key voice: the Key input's mid, levelled by a 300 ms RMS follower to 0.5 RMS (at most +30 dB), crossfades (20 ms) with the saws; with no Key routed the saws play and the 1.8 code path is used untouched.

Module presets: an XML file per module (`GHOSTMODULE`, the module name, each of its controls by id), in the user preset folder under Modules/<name>. Loading sets only the controls the file names, through the gate when a stepped one changes, as one undo step; a file for another module is refused.

## 5i. Factory module presets, remembered size (1.10)

Factory module presets are not stored: for a module, Ghost walks the factory presets in order and takes the module's controls from the first three that use it, skipping any that leave it at its defaults or repeat one already taken, named after the preset. Every module has at least two (tested). They load as the user's module presets do: only that module's controls, one undo step, through the gate when a stepped one changes.

The window size: the editor saves its scale to the shared settings file when it closes (if the user chose a size); a new instance with no size of its own opens at that size, clamped to fit the screen.

## 5d. Undo (1.6)

One history of whole-sound snapshots (normalised values and the preset name), 64 deep, for the session. A parameter gesture (every widget, draw and menu in Ghost makes one) opens a transaction with the values before it; the timer closes it at its next tick, so the changes of one moment are one step, and only if a sound parameter changed. Presets, Scenes, Conjure, Mutate and Dice push their own step and do not record their own writes. Host automation and modulation make no gestures and are never recorded; MIDI-learned moves are excluded on purpose. Undo and Redo apply a snapshot through the sound-change gate when a stepped parameter changes, directly otherwise. A new edit clears Redo. Conjure's 1.3 undo is this history now (`undoConjure` remains as a name).

## 5b. Conjure (1.3)

`ghost::conjure()` (Source/core/Conjure) is a pure function: the current values, the slot locks, Keep or New chain and a seed in; a new sound out.

1. **Chain.** Keep, or New: 1-2 Spirit and 1-3 Body modules not already locked, sorted by a natural rank (Revenant, Rigor, Shroud, Wither, Banshee, Apparition, Poltergeist, Phantasm, Haze, Pulse, Breath, Echo, Veil, Ectoplasm, Crypt, Tether). Locked slots keep their place, module, settings and routes.
2. **Settings.** Every control of an unlocked module is drawn around its default (+-35% of its range), choices half the time, Feed 75% Full. Tamed: feedback at most 55% of its range, Ectoplasm and Crypt decay at most 70%, drive, resonance, Shriek, Whisper and Chaos at most 60%, Revenant 1-2 returns of at most 1 bar. Left alone: Freeze (off), Quality, Oversampling, Wither Trim, the DJ filter, Breath Source. A new chain also gets one or two routes (Wanderer 1-3, Ritual or EVP, depth 15-35%) onto non-Mix controls of its modules, with a fresh Ritual pattern when Ritual is chosen.
3. **Level.** The candidate is rendered by a scratch `Engine` (attached to its own atomics, so it runs off the message thread) through 3.5 s of hits and a voice, then 6 s of silence. Rejected: not finite, quieter than -30 dB, or louder than -45 dBFS in the last second of the silence. Output is set to the inverse of the measured level, re-measured, corrected once, and accepted within 2 dB and under 0 dBFS. Up to 8 attempts, later ones leaning on smaller chains.

The processor runs it on a worker thread and applies the result on the message thread (its timer) through the sound-change gate, clears the Spirit Board corners, and pushes the previous values and preset name onto a 16-deep undo stack. Locks and undo are session-only (not saved). About 0.7 s of CPU on the build machine.

**Styles (1.4).** A Style weights the draw without replacement (`styleWeight`): Haunted favours Ectoplasm, Apparition, Revenant, Veil and Crypt and draws two Spirit modules 75% of the time; Lo-Fi favours Wither (x8), Veil, Poltergeist, Shroud and Haze, with Tape or Crush, a tape Echo and Old Radio; Ambient favours Crypt, Echo, Ectoplasm and Haze, wetter mixes, decays up to 85% and feedback up to 65% (the tail check still applies), slow Wanderers on the routes; Rhythmic favours Pulse (mostly the gate), Rigor, Poltergeist and Breath, always two routes from Ritual or Ritual 2 with fresh patterns and some Chance; Vocal favours Banshee (x10), formant-true Apparition, Haze, plates, Casket and Grave. Lo-Fi and Rhythmic draw at least two Body modules. Any is the 1.3 draw (plus the new modules and Ritual 2 as a route source).

**Favourites (1.7).** A Style, appended (CS_Favourites). The GUI hands the processor the starred names (a user setting, not the session) before Conjure or Dice; the request carries each one's plain values (a factory preset over the defaults, or a user preset file). Conjure picks one by the seed, keeps the locked slots (and empties a favourite's other slot with a locked module), and runs Mutate (Medium) around it with the favourite's own level as the target; if no mutation passes, the favourite as it is. Dice copies the module's settings from a starred preset that uses that module, or draws as Any. None starred: Any.

**Dice (1.6).** One slot's module is drawn as Conjure draws a module (in the Style), the rest untouched; the level target is the sound's own level before, as Mutate's; up to 8 attempts.

**Mutate (1.4).** Every unlocked module's continuous controls move by up to the amount (Subtle 8%, Medium 18%, Wild 35% of their range; Grave's gains 60% of that), never past a tame cap they were not already past; choices change with probability 0.6 x amount; route depths move by half the amount, and so do the steps of a Ritual lane that drives a route. Feed, Quality, Oversampling, Freeze, Casket Detect, Breath Source and the DJ filter stay. The level target is the sound's own level before (measured with its Output and Mix), not the input's: the Output is moved by the difference, re-measured and corrected once, accepted within 2 dB, under 0 dBFS, and with a tail no longer than before (or -45 dBFS). Up to 8 attempts, each 20% gentler. The corners are kept (it is the same sound, moved), and the preset name gains "(Mutated)". Undo is shared with Conjure.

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
- **Right panel tabs:** Spirit Board, Haunt, Ritual (1.3; two lanes with Level and Chance views in 1.4, a Ratchet view in 1.5) and Matrix.
- **Spectral Paint (1.5):** PAINT in Ectoplasm's header swaps its knobs for a 32-band paint view (20 Hz-20 kHz, log spaced) over the input's live band levels, which Ectoplasm publishes from its own analysis frames. Bands are interpolated across the FFT bins and weight the synthesised wet magnitudes; at 100% everywhere the step is skipped (exactly 1.4).
- **Scenes (1.6):** a fifth right-panel tab (BOARD | HAUNT | RITUAL | SCENES | MATRIX; its saved number is 4) with eight pads (one click stores into an empty pad or switches to a stored one; right-click stores over or clears), a When and a Morph menu. Easy shows the same eight as numbered buttons in the Slot Mix header.
- **Undo / Redo (1.6):** UNDO and REDO in the chain header; Ctrl+Z, Ctrl+Shift+Z, Ctrl+Y on the editor. DICE in each module's header.
- **Band split (1.5):** BANDS beside the module name, shown when the slot's Feed is a band: two drag boxes for the shared crossovers.
- **Preset search (1.5):** a click on the preset name opens a call-out inside the editor: a search box over every factory and user preset (every word must match the name or category), one click to audition, Enter to load and close, arrows to move. Right-click keeps the category menu.
- **Lower panels:** the module editor (generated from the parameter table; empty slots show a one-click module picker), Manifest and the FX pads, the chain strip (select, change, drag to reorder, bypass, live level), and the output section (tilt, mix, output, meters, limiter and latency readout).
- **Top bar:** presets (search, factory categories, user presets, save), A/B with copy and Morph, Afterlife, seed and reseed, EASY/PRO, settings (theme, size, reduced motion, GPU, MIDI).
- **Chain header:** Style, Conjure, Mutate (1.4) and Undo, then Seance and Parallel (moved from the top bar in v1.1). In both views.
- **Module header:** the tagline, or a live status where a module has one (1.4: Casket's gain reduction and what it detects from).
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
24. **Casket's Auto Makeup measures the programme (v1.4).** The first version gave back half the reduction a 0 dBFS signal would get (a common rule); on the test material it was 1.5 to 4.3 dB loud depending on the settings. Two identical 2 s energy followers (into Casket, and after the compression) give the level the compression really costs: within 0.4 dB at all four test settings. Both followers start together, so their ratio is valid from the first samples.
25. **Grave is built on SVFs, not biquads (v1.4).** Ghost's EQ bands are meant to be modulated (Ritual on Mid Freq), and an RBJ biquad whose coefficients jump every 32 samples zippers and can blow up at high Q. The trapezoidal SVF's mixed outputs give the same shelf and bell shapes with stable, smooth modulation, and an exact pass-through at 0 dB (so a Grave at rest nulls against an empty chain).
26. **A skipped Ritual step holds (v1.4).** The alternative (drop to 0) is a jump on every skip and depends on what 0 means for the target. Holding the last played value keeps a filter or a mix where it was. The walk back to that step is pure, so the value at any time does not depend on where playback started.
27. **Two Ritual lanes share one tab (v1.4).** RITUAL / RITUAL 2 and LEVEL / CHANCE switch what the grid shows, so the 16 steps keep their full width. The hint text moved to the panel's tooltip.
28. **Style and Mutate are in the chain strip, in both views (v1.4).** Next to CONJURE: still one click, and Easy users get them without a new panel. The chain label gave up the room (about 290 px left for it).
29. **The Ritual tab is restored on load (v1.4).** 1.3 saved tab 3 but clamped the loaded value to 0..2, so a project saved on the Ritual tab reopened on the Matrix.
30. **Release compatibility check (v1.4).** Every 1.3 preset and three saved 1.3 sessions were rendered by 1.3.0 and by 1.4 on one machine: all 66 identical (`tests/data/compat_1_3_0.txt`).
31. **Wraith rises after, not before (v1.5).** A real reversed tail before a hit needs the audio after it: up to a bar of latency, which no one can play live. The rising, gated reverb on the beat grid lands on the beat the same way on music that repeats, with no latency. Hits mode gives the after-the-hit swell for material that does not repeat.
32. **Doppelganger's Delay is exact (v1.5).** The pitch shifter's heads first read Delay plus up to a window (50 ms) back, so the double was 25 ms later than set at 0 ct. The heads are now centred on Delay (and kept at least 2 samples back where they fade out), so the measured delay matches to the millisecond.
33. **Band Feed rides the existing Feed switch (v1.5).** Three more choices instead of a separate band control: every module gets it, the rest of the signal already went around the module latency-aligned, and Full, Transients and Sustain stay bit-identical. The two crossovers are global (shared by every slot), so the bands mean the same thing across the chain.
34. **The paint is parameters (v1.5).** 32 plain, global parameters (not module controls, so the generated panel and Conjure leave them alone) are saved in presets and sessions like any control, can be automated, and load at 100% in older sessions.
35. **A ratchet is a pulse (v1.5).** Repeating a held value would change nothing, so a ratchet alternates the step's value and 0 within the step. Glide still rounds each edge.
36. **The preset browser lives inside the editor (v1.5).** A call-out parented to the editor takes its look and theme and closes with it, so a host closing the window never leaves a stray browser.
37. **Found by the static check (v1.5).** Three Wraith problems, each fixed at the source, the check unchanged: a loop wrap moved the swell's segment under a sounding reverb (1299x the sound's own sharpest moment; now 0.95 at worst, with the 30 ms continuation-and-crossfade); Size moved the reverb's read heads (a step that came round every 30 ms after a preset change, 4.8x; Size now sets the decay only, and a sound change empties the reverb); a 4 ms cut read as a click on the beat (now 12 ms). And one engine fix: a slot's split paths (the Feed's delay around a module) held whatever that slot last split, perhaps long ago and at another latency; a new module or Feed now starts them clean (Haunted Highs after a change: 1.25 to under 1). Doppelganger's drift targets now glide (Double Tracker on a loop wrap after a stopped block: 2.37 to 0.06).
38. **Release compatibility check (v1.5).** Every 1.4 preset and three saved 1.4 sessions were rendered by 1.4.0 and by 1.5 on one machine: all 78 identical (`tests/data/compat_1_4_0.txt`).
39. **Scenes are taken on the audio thread (v1.6).** A message-thread switch would land up to a timer tick (33 ms) late, and later still under load: never on the beat. The overlay in the parameter bank lets the engine take the values at the exact chunk, and the host catches up a moment later. The cost: the host's parameter display trails the sound by up to a tick, and a knob moved by hand during that moment is overwritten by the Scene.
40. **A Scene with a module change fades (v1.6).** Morphing a module (or a choice) is not possible, and swapping it under sound clicks; the gate's fade is timed to land the swap on the beat instead.
41. **Undo is built on gestures, not on the state tree (v1.6).** APVTS's UndoManager would record every value change, host automation included. Gestures are what a person does; a transaction per timer tick turns a drag or a draw (sixteen parameters) into one step.
42. **Hollow skips notes 36-40 (v1.6).** They are the performance pads (1.1), and FL Studio users play them from a controller; the resonator takes every other note.
43. **Hollow corrects its own damping (v1.6).** The one-pole in each comb's loop adds a / (1 - a) samples of delay at low frequencies; uncorrected, A4 rang 2% flat at the default Brightness. Measured after: 440.1 Hz.
44. **Release compatibility check (v1.6).** Every 1.5 preset and three saved 1.5 sessions were rendered by 1.5.0 and by 1.6 on one machine: all 90 identical (`tests/data/compat_1_5_0.txt`).
45. **Knocker reads whole samples from the slice's start (v1.7).** The slice boundary is found from the beat, in floating point, and a chunk's beat can land a hair before the last one ended: the boundary is taken once (a step back without a jump is ignored), and every read is counted in samples from the slice's first sample, so a stutter repeats exactly and a bounce matches at any block size.
46. **Limbo is not a second Ectoplasm (v1.7).** Ectoplasm freezes a spectrum: still, glassy. Limbo freezes grains: the held second keeps its texture and wanders. Both stay.
47. **A grain's distance back follows the push of the sample it reads (v1.7).** Advanced after the read assuming the next sample would be recorded, a grain skipped one sample when Freeze stopped the recording: a click (5.3 in the static check's restart of *Ritual Freeze*, where Ritual freezes during the stopped transport). Each sample now adds the push it actually made before the read.
48. **Scene Morph blends in normalised units (v1.7).** Half way between two corners is half way along each knob, as the Spirit Board and A/B morph do (for Output, -24..+12 dB on a skewed knob, half way between 0 and -12 dB is -5.3 dB, not -6).
49. **Euclid writes the view shown (v1.7).** The same box fills levels, chances or ratchets, so a Euclidean rhythm can gate a pattern (Chance) without redrawing its values.
50. **Favourites live in the user's settings, not the project (v1.7).** They are the user's taste across projects; the request copies the starred sounds so the Conjure thread reads nothing shared.
51. **Release compatibility check (v1.7).** Every 1.6 preset and three saved 1.6 sessions were rendered by 1.6.0 and by 1.7 on one machine: all 102 identical (`tests/data/compat_1_6_0.txt`).
52. **Shade's Hilbert pair, measured (v1.8).** The published coefficients are for z^-2 stages and must be squared, and it is the first chain that is taken one sample late. The first draft had both wrong: the other sideband was only 16-18 dB down. The test now asks for 30 dB; measured 49 dB.
53. **Medium is a vocoder, not a second Banshee (v1.8).** Banshee shapes the input with vowels; Medium replaces its pitch with a chord. It needs an input to speak: no carrier leaks through silence, so it never drones on its own.
54. **MIDI splits the chunk only when there is MIDI (v1.8).** Moving every event to its sample changes when pads and notes act (earlier by up to a block), which is the point; renders without MIDI keep the exact 1.7 code path, so presets and sessions null against 1.7.0.
55. **Solo and Delta are not saved (v1.8).** They are listening tools; a project that opened soloed would sound broken.
56. **Tags are rules, not a hand list (v1.8).** A hand list goes stale with every preset and cannot tag the user's own; the rules were tuned until every factory preset had a tag and every tag was used.
57. **Knocker Hold pauses the record (v1.8).** The held slice keeps its own clock while recording stops, so a hold of any length replays exactly the slice that was heard, and the release lands on a slice boundary.
58. **Release compatibility check (v1.8).** Every 1.7 preset and three saved 1.7 sessions were rendered by 1.7.0 and by 1.8 on one machine: all 114 identical (`tests/data/compat_1_7_0.txt`).
59. **Saves write the reload's fixed point (v1.8).** A plain value reloads through the 0..1 range; on a skewed range it can come back a few float steps away, so save, load, save was not byte-identical. Each saved value is iterated to where a reload lands (at most a few millionths of the value), and the state checks compare relatively.
60. **Slot crossfades instead of the gate for module-only changes (v1.9).** The gate dips the whole effect to dry for about 30 ms, which is what a morph across the middle of the pad sounded like. Running two modules for 120 ms costs a little CPU once; 40 ms clicked when a reverb came in (3.2 against the 2.5 limit), 120 ms measured 2.1.
61. **Stepped Scene changes at the midpoint (v1.9, always on).** At the start of a morph the new switches arrived before the knobs had moved, which sounded like a cut followed by a glide. This changes how 1.8 projects with morphing Scenes play, by choice; nothing else changed (compatibility check).
62. **Specter is a filter bank, not an FFT (v1.9).** No latency and about 2.2% CPU, with bands an octave-ish wide; an FFT would give finer bands but add Ectoplasm-like latency.
63. **Crypt's new types are appended and leave the old ones untouched (v1.9).** The Spring and Gated paths only run when chosen (or fading), so Room to Chamber are bit-identical with 1.8.
64. **Factory module presets come from the factory presets (v1.10).** Hand-writing two for each of 29 modules would be a second preset library to keep in step; taking them from the presets that use each module gives tested, level-matched starting points that grow as presets are added.
65. **Relic's noise follows the playing by default (v1.10).** Constant hiss and crackle make every tail endless (the presets' tail check, the Haunt Silence idea, and a bounce's end); a needle-lifting fade keeps the character while you play. Off is one switch.
66. **Relic's wow is unreported, like a chorus (v1.10).** Reporting 3 ms of latency would change Ghost's latency whenever Relic is in the chain and would keep it out of the slot crossfades; 3 ms is within what Haze and Doppelganger already do.

---

## 9. Parameter rules

- 517 parameters, all automatable; 215 mod targets. v1.10 added 19: Vortex's 8 and Relic's 11.
- v1.9: 498 parameters; 200 mod targets. v1.9 added 26: Ascension's 10, Specter's 10, Medium's Voice, Shade's Delay Sync, and per lane the Ritual slides and Slide Time. Module presets are files, not parameters.
- v1.8: 472 parameters; 185 mod targets. v1.8 added 27: Shade's 9, Medium's 12, Knocker Hold and Tape Stop, and the four Wanderer Syncs. Solo, Delta and tags are not parameters.
- v1.7 added 25: Knocker's 8, Limbo's 10 and Scene Morph's 7 (On, X, Y, Corners A-D). The Scenes view, the copied lane and the history are not parameters.
- v1.6 added 11: Hollow's 9, Paint Sweep and the Scene number. Scenes, the undo history and favourites are not parameters (session state, the session again, and the user's settings file).
- v1.5 added 82: Wraith's 8, Doppelganger's 8, the two Band split crossovers, 32 paint bands and 32 ratchets (16 per lane). The paint, the splits and the ratchets are not mod targets. The Feed choice lists gained Lows, Mids and Highs at the end.
- v1.4 added 72: Casket's 10, Grave's 10, Ritual 2's 20 and 32 step Chances (16 per lane). The Conjure Style, the Mutate amount and the Ritual lane shown are session state (saved with the project, never in a preset), not parameters.
- Earlier: 327 in 1.4, 255 in 1.3. v1.1 added none: views, theme, MIDI map and A/B are session or user state, not parameters. v1.2 added 11: Detect From, Manifest Mode, Breath Source and Revenant's eight. v1.3 added 33: Banshee's 7, Rigor's 6 and Ritual's 20 (Rate, Steps, Glide, Swing and 16 steps). The Ritual parameters are not mod targets (a route onto a step of its own source would be a loop).
- Parameter ids carry version hint 1 and are locked.
- New parameters go only at the end of `GHOST_PARAMS`, because the mod-target list is derived from table order.

---

- Adding a module or a mod target lengthens the Slot and Route Target choice lists. Sessions and presets store the index, so they are unaffected; a host automation lane drawn on a Slot or Route Target parameter would shift (no factory preset or test relies on one).

---

## 9b. Verification (1.10.0)

| Check | Result |
|---|---|
| GhostTests, full suite | 645 checks, all pass (it includes the 1.3 to 1.10 checks) |
| GhostTests 1.10 | 30 checks, all pass: Vortex (level -0.1 dB; the horn at 0.83 Hz Slow, 2.95 Hz 0.4 s into speeding up, 6.77 Hz Fast, 0.14 Hz 5 s into Brake, never more than 0.07 Hz a block; the highs swing 8.4 dB, left against right; Horn / Drum at -1 drops a 150 Hz tone 53 dB; speed changes under sound 0.01 and 0.02 against the 2.5 click limit; bit-identical at block sizes 512 and 37); Relic (Vinyl, Tape and Wax within 1 dB; with Noise Follows the output is silent 4 s after the music stops, without it the noise stays 27 dB under the music; 12 clicks a second at full Crackle; Wow moves a 1 kHz tone 8.4 Hz; narrow Bandwidth 36 dB down above 8 kHz, Wax 20 dB; the noise identical every render and at any block size); factory module presets (every module has at least two, the fewest three; loading one sets only that module, one undo step); 517 parameters, 215 mod targets; the 12 new presets within 2 dB |
| Static (every preset, loop wraps, restarts, host resets, sound changes) | 0 clicks over every preset (147) and every change; worst ratios wrap 1.95, restart 1.43, host reset 1.00, sound change 0.98 |
| Compatibility with 1.9.0 | 138 of 138 renders identical (worst difference 1.7e-18) |
| GhostHostCheck (VST3 host) | 45 checks, all pass (147 programs) |
| pluginval, strictness 10 (Linux VST3) | All 25 test groups pass |
| clap-validator 0.4.1 (Linux CLAP) | 34 passed, 0 failed |
| CPU (one core, build machine; shared, readings vary by about 1%) | Vortex 2.9%, Relic 3.0% (it was 4.0% before the wow drift was cached and the click hashes made lazy), eight heavy modules 15.9% |

The suite caught one thing: two new modules in Conjure's pool thinned the Rhythmic Style below its 6-of-8 check, so Vortex and Relic are weighted down for that Style.

1.9.0 for reference: 599 checks, 126 of 126 identical with 1.8.0, 135 presets.

---

## 9c. Verification (1.9.0)

| Check | Result |
|---|---|
| GhostTests, full suite | 599 checks, all pass (it includes the 1.3 to 1.9 checks) |
| GhostTests 1.9 | 44 checks, all pass: Ascension (wet +0.6 dB; the Octave, Fifth and Octave Down voices 16, 23 and 18 dB above no Shimmer; Freeze holds -16 dB from 2 s to 8 s, released it decays; full Shimmer at 30 s Decay peaks 0.97; bit-identical at block sizes 512 and 37); Specter (Tilt +1: 150 Hz back at 79 ms, 7 kHz at 690 ms, and the reverse at -1; Sync 1/4 puts both at 500 ms; wet -1.0 dB; full Feedback finite; bit-identical); Crypt Spring (+1.4 dB against a Room's +1.9; 15 dB darker above 7 kHz than a Plate; a click's 4 kHz 4.9 ms ahead of its 300 Hz) and Gated (the tail 164 dB down 0.55 s after a hit while a Hall rings at -11 dB), switching under sound 1.89 and 1.35 against the 2.5 click limit; Medium's Key voice (the Key's 196 Hz 47 dB over the chord; the saws with no Key); Shade Delay Sync (echoes at 251 and 501 ms for 1/8 and 1/4 at 120 bpm); Ritual slides (0.27 at 64% of a half-step slide, 0.63 sliding the whole step; the same every pass; lane copy); an XY morph from Shroud to Crypt crossfades the slot (no gate, click ratio 2.08, quietest moment -5.2 dB as the new reverb fills); a morphing Scene's switch at its midpoint; module presets; 498 parameters, 200 mod targets; the 12 new presets within 2 dB |
| Static (every preset, loop wraps, restarts, host resets, sound changes) | 0 clicks over every preset (135) and every change; worst ratios wrap 1.95, restart 1.43, host reset 1.00, sound change 0.98 |
| Compatibility with 1.8.0 | 126 of 126 renders identical (worst difference 1.7e-18) |
| GhostHostCheck (VST3 host) | 45 checks, all pass (135 programs) |
| pluginval, strictness 10 (Linux VST3) | All 25 test groups pass |
| clap-validator 0.4.1 (Linux CLAP) | 34 passed, 0 failed |
| CPU (one core, build machine; the machine is shared, readings vary by about 1%) | Ascension 2.3%, Specter 2.2%, Crypt 2.1%, eight heavy modules 10.7 to 16.7% |

1.8.0 for reference: 539 checks, 114 of 114 identical with 1.7.0, 123 presets.

---

## 9d. Verification (1.8.0)

| Check | Result |
|---|---|
| GhostTests, full suite | 539 checks, all pass (it includes the 1.3 to 1.8 checks) |
| GhostTests 1.8 | 40 checks, all pass: Shade (Shift Up and Down move 1 kHz by 100 Hz with the other sideband 49 dB down; Both; Ring keeps both sidebands with the carrier gone; each feedback echo 50 Hz higher; level within 2 dB; finite at full Feedback; bit-identical at block sizes 512 and 37); Medium (wet level within 3 dB; silence in, silence out; the C minor chord; a played A3; Formant raises the voice's centre; bit-identical); Knocker Tape Stop (the pitch sinks) and Hold (slices 5 to 9 replay slice 4 exactly, then the input again); Solo (the slot alone to 1e-4) and Delta (silence at Mix 0), not saved, no click; Wanderer Sync (the same place at beat 6.5 at 120 and 90 bpm and any block size); sample-accurate MIDI (renders identical at block sizes 512, 37 and 1024 with events inside blocks; a pad acts from its sample); tags; Scene copy and swap; 472 parameters, 185 mod targets; the 12 new presets within 2 dB |
| Static (every preset, loop wraps, restarts, host resets, sound changes) | 0 clicks over every preset (123) and every change; worst ratios wrap 1.95, restart 1.43, host reset 1.00, sound change 0.98. It caught a synced Wanderer jumping on a restart (2.32 on *Bar-Locked Drift*); a restart now glides too, over about 30 ms |
| Compatibility with 1.7.0 | 114 of 114 renders identical (worst difference 1.7e-18) |
| GhostHostCheck (VST3 host) | 45 checks, all pass (123 programs) |
| pluginval, strictness 10 (Linux VST3) | All 25 test groups pass. It caught Shade's Delay showing "10.0 ms" for a value that parses back as 10, fixed (the decimal goes by the rounded value) |
| clap-validator 0.4.1 (Linux CLAP) | 34 passed, 0 failed. It caught a save, load and save that was not byte-identical (a skewed float coming back a hair different); saves now write the reload's fixed point (decision 59) |
| CPU (one core, build machine) | Shade 2.2%, Medium 3.2% (3.17%, under the 4% target after processing band by band), eight heavy modules 13.6% |

1.7.0 for reference: 483 checks, 102 of 102 identical with 1.6.0, 111 presets.

---

## 9e. Verification (1.7.0)

| Check | Result |
|---|---|
| GhostTests, full suite | 483 checks, all pass (it includes the 1.3 to 1.7 checks) |
| GhostTests 1.7 | 50 checks, all pass: Knocker (Density 0 is the input within float rounding; a stutter repeats the slice start to 1e-7; a reverse is the slice before, backwards, to 1e-7; 52% of 528 slices knock at Density 0.5, all three kinds; level +0.1 dB; bit-identical at block sizes 512 and 37); Limbo (live -0.6 dB; frozen -0.1 dB 2 to 4 s after the input stopped, the cloud gone without it; still 438.8 Hz from 440; a 1 kHz input 53.6 dB under the held tone; Octave Up at 881.6 Hz; Freeze on and off 0.07 and 0.12 against the 2.5 click limit; bit-identical); Mid/Side Feed (the centre down 23.7 dB with the sides exact to 1e-6; the sides down 90 dB with the centre exact); the MIDI sources; Scene Morph (0, -5.3 and -12.0 dB at X 0, 0.5, 1; Off writes -5.30 dB; the nearest corner's module through the fade); Euclid E(3,8) and E(5,8), one undo step, lane paste and its undo; the named history; Favourites (Conjure level 0.0 dB, Dice from a starred Crypt); 445 parameters and 171 mod targets; the 12 new presets within 2 dB |
| Static (every preset, loop wraps, restarts, host resets, sound changes) | 0 clicks over every preset (111) and every change; worst ratios wrap 1.40, restart 1.39, host reset 1.00, sound change 0.98. It caught Limbo skipping a sample when Freeze stopped the recording (5.30 on *Ritual Freeze*'s restart; decision 47) |
| Compatibility with 1.6.0 | 102 of 102 renders identical (worst difference 1.7e-18) |
| GhostHostCheck (VST3 host) | 45 checks, all pass (111 programs) |
| pluginval, strictness 10 (Linux VST3) | All 25 test groups pass |
| clap-validator 0.4.1 (Linux CLAP) | 34 passed, 0 failed (state reproducibility included) |
| CPU (one core, build machine) | Knocker 2.1%, Limbo 2.4%, eight heavy modules 13.9% |

1.6.0 for reference: 416 checks, 90 of 90 identical with 1.5.0, 99 presets.

---

## 10. Backlog

- Done in 1.2: Echo of the Dead (Revenant), editable Manifest (Manifest Mode + the matrix).
- Done in 1.3: Banshee, Rigor, Ritual, Conjure.
- Done in 1.4: Conjure Styles and Mutate, Casket, Grave, Ritual 2, step Chance.
- Done in 1.5: Wraith, Doppelganger, Band Feed, Spectral Paint, Ritual ratchets, Casket's tile meter, preset search.
- Done in 1.6: Paint Sweep (the painted region as a modulation target), Hollow, Scenes, Band sources, Undo/Redo, Dice, favourites.
- Done in 1.7: Knocker, Limbo, Scene Morph, Mid/Side Feed, MIDI sources, Euclid, lane copy, the history list, Conjure from favourites.
- Done in 1.8: Shade, Medium, Knocker Hold and Tape Stop, Solo and Delta, Wanderer Sync, sample-accurate MIDI, preset tags, Scene copy and swap.
- Done in 1.9: Ascension, Specter, Crypt Spring and Gated, module presets, Medium's Key voice, Shade's Delay Sync, Ritual slides, smooth stepped morphs.
- Smooth stepped morphs for more than modules: crossfading modes inside a module (run two instances of it).
- Specter: an FFT mode for finer bands (with latency), and per-band feedback shaping.
- Done in 1.10: Vortex, Relic, factory module presets, remembered window size.
- Vortex: a tempo-synced speed for the Fast rotor (one turn per beat).
- Relic: a cleaner restoration mode (the reverse: take crackle out).
- A true reversed reverb as an option for offline work (it needs latency equal to its length).

# Ghost User Guide

**Haunted modulation, combo and special effects by LowKei Audio.**
VST3 and CLAP plugin plus a Windows standalone app, for Serato Studio, FL Studio, Ableton Live, Bitwig Studio, Reaper and other hosts.

Most effects work while you play. Ghost does its best work in the silence: stop playing and the sound you just made lingers, drifts and comes back to you.

| | |
|---|---|
| Version | 1.10.0 |
| Formats | VST3, CLAP and standalone app |
| System | Windows, 64-bit |
| Factory presets | 147 |
| Latency | 32 samples (0.7 ms at 48 kHz); more when Ectoplasm is in the chain |
| Sidechain input | Yes (optional) |

## Install

1. Close your DAW and run **Ghost-1.10.0-Windows-Setup.exe**.
2. Choose the plugins with the standalone app, or the plugins only.
3. Open your DAW and rescan your plugins. Ghost is listed under **LowKei Audio**.

Windows may show a SmartScreen notice the first time. Choose **More info > Run anyway**.

| Item | Location |
|---|---|
| VST3 | `Ghost.vst3` in `C:\Program Files\Common Files\VST3` |
| CLAP | `Ghost.clap` in `C:\Program Files\Common Files\CLAP` |
| Standalone app (optional) | `C:\Program Files\LowKei\Ghost` |
| This guide | `Ghost_User_Guide.pdf` in `C:\Program Files\LowKei\Ghost`, and **Ghost User Guide** in the Start menu |

To update, run the newer installer over the old version: your projects and presets keep working and sound the same. To remove Ghost, open **Windows Settings > Apps > Installed apps**.

### Add Ghost to your DAW

| DAW | Steps |
|---|---|
| **FL Studio** | Options > **Manage plugins** > **Find installed plugins**. Then add Ghost to a mixer insert slot. VST3 and CLAP both work; use one format per project. |
| **Serato Studio** | Setup (cog icon) > **Plugins**. Turn on **Default VST Folder** and click **Scan**. Show the FX panel for a deck or track, then drag Ghost onto an FX slot. Serato Studio uses the VST3. |
| **Ableton Live** | Options > Preferences > **Plug-Ins**. Turn on **Use VST3 Plug-In System Folders** and click **Rescan**. |
| **Reaper, Bitwig Studio** | Rescan in the plugin settings. VST3 and CLAP both work. |

**Coming from Ghost 1.0?** Your DAW lists this version as a new plugin, and the installer replaces 1.0. Projects saved with Ghost 1.0 still need version 1.0, and the two cannot be installed side by side.

## Quick start

![Easy view](images/guide-easy.jpg)

1. Put Ghost on a vocal, synth or drum loop. It opens in the **Easy** view.
2. Load a preset such as *Vocal Polish*, *Ascension* or *Prism Echo*, then stop playback and listen to what stays behind.
3. Turn **Manifest** up. One knob moves the whole sound from subtle to possessed.
4. Drag the glowing wisp in **the Room**: left and right pans the effect, up pushes it into the distance.
5. Hold one of the five special FX (**Banish**, **Possess**, **Grave Grab**, **Spirit Box** or **Rewind**). Right-click a button to latch it.
6. Press **CONJURE** for a new sound in one click. Press **MUTATE** to nudge the one you have, and **UNDO** to step back.

Switch to **Pro** when you want every control.

## The two views

![Pro view](images/guide-pro.jpg)

Switch views with **EASY / PRO** at the top of the window. Switching never changes the sound.

## At a glance

- **29 modules in an 8-slot chain.** Fifteen haunted "Spirit" modules plus fourteen everyday "Body" effects. Load any module into any slot; empty and bypassed slots cost no CPU.
- **Wraith and Doppelganger.** A reverse swell that rises into every beat and cuts off, and a drifting, detuned double that wanders the room and sometimes answers late.
- **Vortex and Relic.** A rotary speaker whose horn and drum speed up and slow down like the real cabinet, and a module that ages your sound like an old record, tape or wax cylinder, with crackle, hiss, wow and flutter.
- **Factory module presets:** ready-made settings for every module in its PRESET menu, and new windows open at the size you last chose.
- **Ascension and Specter.** A shimmer reverb whose tail rises an octave or a fifth as it rings (or freezes into a pad), and a spectral delay where every band of the sound echoes at its own time.
- **Crypt Spring and Gated, module presets, smoother Scene morphs, Ritual slides,** plus Medium speaking through your Key input and Shade's echoes on the beat.
- **Shade and Medium.** A frequency shifter and ring modulator with a feedback loop that climbs or sinks forever, and a vocoder that makes anything you feed it sing a chord in your key, or the notes you play.
- **Solo and Delta.** Hear one slot on its own, or only what it adds, with one click.
- **Knocker Hold and Tape Stop, Wanderer Sync, preset tags, Scene copy and swap,** and MIDI that lands on its exact sample.
- **Knocker and Limbo.** Slices that stutter, reverse or bend on the beat, and a drifting cloud of grains that Freeze holds as a drone.
- **Scene Morph.** An XY pad that blends four Scenes: drag it, automate it, or let a Wanderer or the mod wheel move it.
- **Mid/Side Feed and MIDI sources.** Haunt only the centre or only the sides, and play the haunting from your keyboard: note, velocity, mod wheel and pitch bend are mod sources.
- **Euclidean Ritual, undo history and Conjure from favourites.**
- **Scenes.** Store eight sounds and switch between them exactly on the next beat or bar, with an optional morph. Your DAW can switch them too.
- **Hollow.** A tuned resonator: drums and noise ring in your key, or in the notes you play.
- **Undo and Redo for every edit,** plus **Dice** for one module, and **favourite presets**.
- **Band Feed and Spectral Paint.** Haunt only the lows, mids or highs with any module, and paint exactly which frequencies Ectoplasm freezes.
- **Casket and Grave.** A compressor that can duck to the Key input (a real sidechain, in FL Studio too), and a musical 3-band EQ.
- **Conjure.** One click, a new sound: a fresh chain and settings, level-matched to your input. Pick a Style to steer it, or Mutate the sound you have. Lock the slots you like; Undo steps back.
- **Banshee and Rigor.** Make the sound talk, whisper or shriek, and punch or soften the hits.
- **Revenant.** Stop playing and your last phrase comes back, ghosted.
- **Two routings.** Seance runs the slots in series; Parallel lets every slot hear the input.
- **The Room.** Drag or fling the wisp to place the sound in space. Hold the mist to freeze the moment.
- **Spirit Board.** Morph between four captured sounds with a planchette, or let the spirits move it.
- **Haunt modulation.** Four Wanderers (free or synced to the beat), an EVP follower, a spectral trigger, silence and hit detection, the level of the lows, mids and highs, MIDI note, velocity, mod wheel and pitch bend, eight mod routes. Drag a source onto any knob.
- **Ritual.** Two 16-step patterns locked to the beat, as mod sources: draw them, then drag them onto any knob. Steps can skip by chance, the same way on every bounce, and roll with ratchets.
- **Key input.** Let another track decide when Ghost haunts: its silences, its level and its hits.
- **Manifest.** One knob that possesses everything, or only what you route it to.
- **Five performance effects.** Banish, Possess, Grave Grab, Spirit Box and Rewind. Hold to engage, right-click to latch.
- **147 factory presets.** All level-matched to within about 2 dB of the input. Click the preset name to search them, star your favourites and filter by tag.
- **Repeatable renders.** Every random choice is seeded from the timeline, so an exported bounce matches what you heard.
- **Easy and Pro views.** Easy shows the essentials around a big Room. Pro shows every control.
- **A/B compare with morph**, **MIDI learn**, MIDI-played pads, and a **light or dark theme** that follows Windows.

## The modules

### Spirit (haunted)

| Module | What it does |
|---|---|
| **Ectoplasm** | Spectral freeze and smear. *Haunt Silence* keeps it short while you play and lets it bloom when you stop. Eco, HQ and Low Latency quality. |
| **Apparition** | Granular pitch shadows quantised to a scale. Reverse probability, scatter and feedback. *Formant* mode detects the pitch and keeps vocals natural when shifted. |
| **Phantasm** | Through-zero flanger and asymmetric phaser. *Pass-Through* walks the sound past and through the listener. |
| **Poltergeist** | Reacts only to hits: each one is thrown back as a burst of crushed, jittery echoes that clatter and stop dead. |
| **Veil** | Next Room, Behind Wall, Underwater and Old Radio. |
| **Revenant** | *Echo of the Dead*. When the input goes quiet, the last phrase you played comes back: darker, optionally reversed and pitched down, repeating and fading. Play again and it stops at once. |
| **Banshee** | A singing, vowel-shaped resonance: the sound talks (A-E-I-O-U), whispers or shrieks. |
| **Wraith** | A reverse swell: a reverb that rises into every beat (or after every hit) and cuts off. No latency. |
| **Doppelganger** | Your double: a detuned, delayed copy that drifts, wanders around the room and now and then answers late. |
| **Knocker** | Knocks on the beat: on some slices of a 1/32 to 1/4 grid, the slice stutters, plays the slice before backwards, or replays it bent up or down. No latency. |
| **Shade** | A frequency shifter: every frequency moves up or down by the same number of hertz, so the sound turns inharmonic and metallic. Through its feedback loop each echo shifts again, an endless rising or falling stairway. **Ring** mode is a ring modulator. No latency. |
| **Medium** | A vocoder. Your input speaks through a chord of saws in the Key and Scale you set, or through the notes you play (MIDI), with a breath of noise (**Whisper**) for the consonants. No latency. |
| **Ascension** | A shimmer reverb: the tail is pitched up (or down) and fed back, so it rises into a choir as it rings. **Freeze** holds it as a pad. No latency. |
| **Specter** | A spectral delay: the sound is split into 8 to 16 bands and each echoes at its own time, so a hit comes back as a sweep or a falling smear. No latency. |
| **Limbo** | A drifting cloud of grains from the last moment you played. **Freeze** holds it as a drone that keeps moving. Some grains can sing an octave or a fifth away. No latency. |

### Body (everyday)

| Module | What it does |
|---|---|
| **Shroud** | Low-pass, high-pass, band-pass and notch filters at 12 or 24 dB, with drive, plus a one-knob **DJ filter**. |
| **Echo** | Tempo-synced delay: Digital, Tape (wow and flutter) or Ping-Pong. Filtered feedback and ducking. |
| **Crypt** | Reverb: Room, Plate, Hall or Chamber, plus **Spring** (a dripping spring tank) and **Gated** (the 80s drum reverb). |
| **Haze** | Chorus, ensemble and vibrato. |
| **Wither** | Tape, Tube, Wavefold and Bitcrush, with optional 2x/4x oversampling. |
| **Pulse** | Synced tremolo, auto-pan and a 16-step trance gate. |
| **Breath** | Sidechain-style pump. **Beat** locks it to the tempo, with no routing needed. **Key** ducks it from the Key input, like a real sidechain. |
| **Tether** | Stereo width (0-200%), mid/side balance and mono low end. |
| **Rigor** | Transient shaper: punch up or soften the hits, lengthen or tighten the tails. No latency. |
| **Casket** | Compressor: glue a bus, punch a drum, or duck to the Key input (sidechain). No latency. |
| **Grave** | 3-band EQ: a low shelf, a sweepable mid with a width, and a high shelf. No latency. |
| **Vortex** | A rotary speaker cabinet: a horn and a drum spinning **Slow**, **Fast** or stopped (**Brake**), speeding up and slowing down like the real motors. No latency. |
| **Relic** | Records and tapes, aged: **Vinyl**, **Tape** or **Wax Cylinder**, with crackle, hiss, wow, flutter, a narrowing band and wear. One **Age** knob ties them together. |
| **Hollow** | Tuned resonator: six ringing combs in your key and scale, or in the notes you play. No latency. |

Every module has a **Feed** switch:
- **Full** processes the whole signal.
- **Transients** processes only the hits.
- **Sustain** processes everything except the hits.
- **M/S Mid** and **M/S Side**. *Mid*: the module hears only the centre (what is the same in both speakers), and the sides pass around it untouched. *Side*: the module hears only the sides, and only the side part of what it makes is kept, so the centre (kick, bass, lead vocal) is never touched. Reverb or a double on the sides only widens without washing out the middle; saturation on the mid only thickens the centre.
- **Lows**, **Mids** and **Highs** process one band only. The rest of the sound passes around the module, time-aligned. When a slot's Feed is a band, **BANDS** appears beside the module name with the two split points (250 Hz and 2.5 kHz by default; drag left or right, double-click to reset). They are shared by every slot.

For example, send the drum hits to Poltergeist and only the tails to Ectoplasm, or reverb only the highs and keep the low end dry. The three bands add back flat in level; like any crossover they shift the phase a little, so a band-fed module at Mix 0 is not quite the same as an empty slot.

### Wraith in detail

| Control | What it does |
|---|---|
| Trigger | **Beat:** the swell rises through each Length of the beat grid and cuts off on the next one, so it pulls into every beat or bar. **Hits:** a swell starts at each hit and cuts off Length later |
| Length | 1/8, 1/4, 1/2 or 1 Bar, at your project tempo |
| Size | How long the reverb rings (0.4 to 4 s) |
| Rise | The curve: low rises early and gently, high rises late and steeply |
| Tone | The reverb's high cut |
| Sensitivity | How hard a hit must be to start a swell (Hits) |
| Feed, Mix | As every module |

A true reversed reverb would have to hear the future, which means up to a bar of latency. Wraith rises *after* a beat or a hit and cuts on the next, which sounds the same on music that repeats and works live, with no latency. Presets: *Reverse Swell*, *Rising Dead*, *Breath of the Dead*, *Stutter Swell*.

### Doppelganger in detail

| Control | What it does |
|---|---|
| Delay | How far behind you the double is (20 to 400 ms) |
| Detune | 0 to 50 cents sharp: a steady detune, like a second take |
| Drift | How much the detune and the delay drift over time |
| Wander | How far the double roams left and right |
| Late Answer | The chance, each beat, that the double answers 250 to 600 ms later; it crossfades, so it never clicks |
| Tone | The double's high cut |
| Feed, Mix | As every module |

The drift, the wandering and the late answers follow the Seed and your project's timeline, so a bounce matches what you heard. Presets: *Doppelganger Vocal*, *Someone Behind You*, *Double Tracker*.

### Banshee in detail

| Control | What it does |
|---|---|
| Vowel | Morphs through A, E, I, O and U. Route a Wanderer or Ritual onto it and the sound talks |
| Voice | The size of the throat, -12 to +12 semitones: from a deep demon to a child |
| Resonance | How narrow and ringing the vowels are |
| Shriek | Adds a screaming resonance above the vowel, through soft drive |
| Whisper | Replaces the sound with breath that follows its rhythm, so a drum loop whispers |
| Feed, Mix | As every module |

Banshee keeps its own level close to the input's, whatever the vowel. Presets: *Ritual Vowels*, *Banshee Choir*, *Whispering Walls*, *Banshee Wail*, *Demon Throat*.

### Rigor in detail

| Control | What it does |
|---|---|
| Attack | -100% to +100%: softens or punches up the start of each hit (up to 15 dB) |
| Sustain | -100% to +100%: tightens or lengthens the tail after each hit (up to 15 dB) |
| Speed | How long a hit's attack lasts (2 to 50 ms). Shorter for drums, longer for guitars and keys |
| Clip | Rounds off punched-up peaks smoothly instead of letting them overshoot |
| Feed, Mix | As every module |

At Attack 0 and Sustain 0, Rigor leaves the sound untouched. Presets: *Punch Drums*, *Tight Room*, *Long Tails*, *Rigor Mortis*.

### Casket in detail

| Control | What it does |
|---|---|
| Threshold | Where compression starts (-48 to 0 dB) |
| Ratio | How hard it compresses above the threshold (1:1 to 20:1) |
| Attack | How fast it clamps down (0.1 to 100 ms). Slower lets the hit's snap through |
| Release | How fast it lets go (10 ms to 1 s) |
| Knee | Softens the corner at the threshold (0 to 18 dB) |
| Makeup | Extra gain after compression (-12 to +24 dB) |
| Auto Makeup | On by default: gives back the level the compression takes, measured on your sound over about two seconds |
| Detect | **Self** listens to Casket's own input. **Key** listens to the Key (sidechain) input, so a kick on the Key ducks the sound |
| Feed, Mix | As every module. Mix below 100% is parallel ("New York") compression |

Casket's panel shows its gain reduction as it works, and what it is listening to. With Detect on **Key** and nothing routed, it listens to its own input and the panel says so. At 1:1 it leaves the sound untouched. Presets: *Glue Bus*, *Kick Duck*, *Coffin Crush*, *Vocal Polish*, *Choir in a Box*, *Dusty Breaks*, *Grave Robber*.

### Grave in detail

| Control | What it does |
|---|---|
| Low, Low Freq | A low shelf: -15 to +15 dB, from 20 Hz to 1 kHz |
| Mid, Mid Freq, Mid Width | A bell: -15 to +15 dB, from 100 Hz to 10 kHz; Mid Width from wide (0.3) to narrow (8) |
| High, High Freq | A high shelf: -15 to +15 dB, from 1 kHz to 20 kHz |
| Output | -12 to +12 dB after the EQ |
| Feed, Mix | As every module |

Every band can be modulated without zipper noise: route Ritual or a Wanderer onto Mid Freq for a wah. With every band at 0 dB, Grave leaves the sound untouched. Presets: *Vocal Polish*, *Telephone From Beyond*, *Ritual Wah*, *Dusty Breaks*, *Grave Robber*.

### Spectral Paint

Click **PAINT** in Ectoplasm's panel to paint where it works. The view shows 32 bands from 20 Hz to 20 kHz, with your input's spectrum live behind them:
- **Drag** across the bands: up for full Ectoplasm, down for none. A band painted down keeps your dry sound there (at Ectoplasm's Mix).
- **Double-click** a band to reset it. **RESET** paints every band back to 100%; **INVERT** swaps painted and unpainted.
- Click **PAINT** again to return to the knobs.

The paint is saved in presets and projects. At 100% everywhere (the default), Ectoplasm works across the whole spectrum. Presets: *Painted Mist*, *Spectral Air*.

**Paint Sweep** slides the whole painted curve up or down, up to 4 octaves each way. It is a modulation target: drag RITUAL or a Wanderer onto it (it is in every knob's *Modulate with* menu and the Matrix as *Paint Sweep*) and the painted region moves through the spectrum. Presets: *Sweeping Mist*, *Ritual Spectrum*.

### Hollow in detail

| Control | What it does |
|---|---|
| Tuning | **Key:** six notes from Key, Scale and Register. **MIDI:** the notes you play (see below) |
| Key | C to B |
| Scale | Major, Minor (the default), Pentatonic, Minor Pentatonic, Octaves or Fifths: the chord the six combs ring at |
| Register | Low, Mid or High: the octave of the root (C2, C3 or C4 for C) |
| Decay | How long it rings (50 ms to 6 s) |
| Brightness | Dark and woody to bright and metallic |
| Spread | The six combs from the centre out to both sides |
| Feed, Mix | As every module |

**Playing it.** Set Tuning to **MIDI** and play notes into Ghost (in FL Studio, route your controller or a Piano Roll to Ghost; in other DAWs, send MIDI to Ghost's track). The latest six notes tune the combs, and the chord keeps ringing after you let go. Fewer than six notes are doubled an octave up. Notes 36 to 40 (C1 to E1) still play the five performance pads and are never Hollow notes. Until you play a note, Hollow rings in its Key. Retuning glides over 20 ms, so a new chord slides in. Presets: *Hollow Body*, *Tuned Drums*, *Haunted Strings*, *Played Resonance*, *Grave Resonance*, *Phantom Sitar*, *Bell Tower*.

### Knocker in detail

| Control | What it does |
|---|---|
| Grid | The slice length: 1/32, 1/16 (the default), 1/8 or 1/4, on your project's beat |
| Density | How many slices knock (0: none, 100%: every one) |
| Chaos | How varied the knocks are: the number of repeats, repeats that fade, bends that drop an octave |
| Repeats | The most a stutter repeats (2 to 8). At Chaos 0 every stutter uses this many |
| Reverse | How many of the knocks play the slice before backwards |
| Pitch | How far a bent replay goes up or down (0 to 12 semitones). At 0 nothing bends |
| Feed, Mix | As every module. At Mix 100% (the default) a knocking slice replaces the dry one |

A **stutter** repeats the start of the slice; a **reverse** plays the slice before it backwards; a **bend** replays the slice before faster or slower. Which slices knock, and how, follows the Seed and the slice's place on the timeline: a loop knocks the same way each time round, and a bounce matches what you heard. Every repeat has short faded edges, so nothing clicks. Presets: *Knock Knock*, *Stutter Edit*, *Backwards Spirits*, *Tape Ghost Knocks*.

**Hold and Tape Stop.**
- **Hold** (a switch, also a mod target): from the next slice, Knocker repeats the slice you just heard, over and over, until you let go; at the next slice after that it is back to the live input. Drag **RITUAL** onto it for rhythmic holds (*Held Breath*), or MIDI-learn it.
- **Tape Stop** (0 to 100%): how many of the knocks are tape stops, the slice slowing to a halt as it fades. Presets: *Tape Stop Knocks*, *Held Breath*.

### Limbo in detail

| Control | What it does |
|---|---|
| Freeze | Stops recording and holds the last second as a drone. It can be automated, MIDI-learned, or driven by a mod route (above half way it holds): drag **RITUAL** onto it for rhythmic holds |
| Grain Size | 40 to 400 ms |
| Density | Grains per second (4 to 40) |
| Drift | How far the grains wander: in time (further back) and in pitch (up to a quarter tone) |
| Voices | Unison, Octave Up, Octave Down, Fifth Up or Octaves (either) |
| Voice Blend | How many grains play the voice (0: none) |
| Spread | How wide the grains are panned |
| Tone | The cloud's high cut |
| Feed, Mix | As every module |

Live, Limbo is a soft, smeared double of what you play, a few hundred milliseconds behind. Frozen, it keeps playing the held second for as long as you like, with its texture moving (Ectoplasm's Freeze is different: it holds a still spectrum). The grains follow the Seed and the timeline, so a bounce matches. Presets: *Limbo Drone*, *Ritual Freeze*, *Purgatory Choir*, *Octave Fog*.

### Shade in detail

| Control | What it does |
|---|---|
| Mode | **Shift** (a frequency shifter) or **Ring** (a ring modulator: both sidebands, the original gone) |
| Direction | **Up**, **Down** or **Both** (left up, right down). Shift mode only |
| Shift | 0.1 Hz to 2 kHz. A few hertz is a slow, phasey swirl; tens of hertz detune and clang; hundreds turn anything into bells |
| Feedback | How much of the shifted echo goes round again. Each time round it shifts once more, so echoes climb (or sink) like a barber pole |
| Delay | The echo time, 5 to 800 ms |
| Tone | The feedback loop's high cut, so climbing echoes fade as they rise |
| Spread | Left and right drift apart: their shifters start out of phase (Shift) or run at slightly different rates (Ring) |
| Feed, Mix | As every module |

The other sideband is about 49 dB down, so Shift Up really moves everything up (a 1 kHz tone shifted 100 Hz comes out at 1.1 kHz, not also at 900 Hz). Even at full Feedback the loop stays under control. Presets: *Endless Stairway*, *Sinking Voices*, *Ring of Bells*, *Haunted Detune*, *Bar-Locked Drift*, *Stairway on the Beat*.

**Delay Sync:** *Free* (the Delay knob) or a note value, so every shifted echo lands on the grid. Preset: *Stairway on the Beat*.

### Medium in detail

| Control | What it does |
|---|---|
| Tuning | **Key** (the chord from Key, Scale and Register) or **MIDI** (the notes you play) |
| Key, Scale, Register | The chord in Key mode: Major, Minor, Pentatonic, Minor Pentatonic, Octaves or Fifths, low, mid or high |
| Bands | 12 (rough and robotic), 20 or 32 (clearer words) |
| React | How fast the voice follows the input, 2 to 100 ms |
| Whisper | Noise blended into the voice, so consonants and breath come through. At 100% it is all whisper |
| Formant | Moves the voice's character up or down (up to 12 semitones) without changing the chord |
| Brightness | Tilts the voice darker or brighter |
| Spread | Pans the voice's bands across the stereo field |
| Feed, Mix | As every module |

**Voice:** *Saws* (the chord above) or *Key Input*: route another track (a synth pad, a chord stab) into Ghost's Key input and your sound speaks through it, like a classic vocoder. Medium levels the Key track for you (up to +30 dB), so a quiet pad works. With nothing routed to the Key, it uses the saws. Preset: *Sidechain Medium* (Keyed).

Medium needs something to speak: with silence in, it is silent. Feed it a vocal, drums or a pad. **Playing it:** set Tuning to MIDI and play notes into Ghost (as Hollow). The latest notes make the chord; until you play one, Medium sings its Key. Notes 36 to 40 still play the performance pads. Presets: *Medium Seance*, *Played Medium*, *Whispering Medium*, *Robot Spirit*, *Side Medium*.

### Ascension in detail

![Ascension in slot 1](images/ghost-ascension.png)

| Control | What it does |
|---|---|
| Interval | What each pass adds: an **Octave**, a **Fifth**, a **Fourth**, **Two Octaves**, an **Octave + Fifth** or an **Octave Down** |
| Shimmer | How much of the pitched tail goes round again. At 0 it is a plain, lush reverb; turned up, each pass climbs again |
| Decay | How long the tail rings, 0.5 to 30 s |
| Size | The size of the space |
| Pre-Delay | A gap before the tail starts, 0 to 250 ms |
| Darken | Dulls the tail and the climbing voices, so they melt away instead of whistling |
| Movement | A slow drift in the tail, for a chorused, living sound |
| Freeze | Holds the tail for as long as it is on: no new input, no decay. Off again, it fades away. Automate it, MIDI-learn it or drive it from a mod route |
| Feed, Mix | As every module |

Even at full Shimmer and the longest Decay it stays under control. Presets: *Ascension*, *Choir Above*, *Descent*.

### Specter in detail

| Control | What it does |
|---|---|
| Bands | 8, 12 or 16 bands (from about 90 Hz to 11 kHz) |
| Sync, Time | The echo time at the middle band: a note value, or *Free* and Time in milliseconds |
| Tilt | Spreads the band times: at +1 the highs come back last (up to four times Time), at -1 the lows do. At 0 every band echoes together |
| Scatter | Moves each band's time by a random amount (from the Seed: the same every time), for a shattered echo |
| Feedback | Each band repeats on its own time |
| Tone | Dulls the repeats |
| Width | Pans the bands alternately left and right |
| Feed, Mix | As every module |

The times glide when they change, so you can sweep Tilt or Time while it plays. Presets: *Prism Echo*, *Shattered Glass*, *Falling Bands*.

### Crypt's Spring and Gated

- **Spring:** two spring tanks (left and right). Every echo comes back as a chirp (the highs a few milliseconds ahead of the lows), the drip of a real spring reverb. It is dark by nature; **Damping** darkens it further, **Movement** wobbles the springs, **Size** sets their length and **Decay** how long they ring.
- **Gated:** a bright, dense reverb cut off by a gate that your sound opens. **Decay** sets how long the gate stays open (from about 0.1 s up to 1.2 s): short for a tight 80s snare, long for a big gated tom.
- Switching Type to or from them under sound crossfades, so it never clicks. Presets: *Surf Spring*, *Gated Snare Room*, *Haunted Tank*.

### Vortex in detail

![Vortex in slot 1](images/ghost-vortex.png)

| Control | What it does |
|---|---|
| Speed | **Slow** (the chorale), **Fast** (the tremolo) or **Brake** (stopped). MIDI-learn it to switch from a pedal or a pad |
| Inertia | How long the rotors take to change speed: the light horn takes about 0.3 to 1.5 s, the heavy drum 1.2 to 5 s, so they drift apart as they speed up, as on the real cabinet |
| Horn / Drum | The balance: -1 the horn alone (the highs, the swirl), +1 the drum alone (the lows, the throb) |
| Doppler | How much the pitch wobbles as the rotors turn |
| Drive | The preamp: warm when pushed, clean for quiet sounds |
| Mic Spread | How far apart the two microphones stand around the cabinet. Wider: a bigger left-right swirl |
| Feed, Mix | As every module (Mix starts at 100%: the whole sound goes through the cabinet) |

Switching speed never clicks: the rotors glide from one speed to the other. Presets: *Rotary Cabinet*, *Haunted Leslie*, *Slow Spin Lift*, *Spinning Spirits*, *Rotary Choir*, *Radio Leslie*.

### Relic in detail

![Relic in slot 1](images/ghost-relic.png)

| Control | What it does |
|---|---|
| Medium | **Vinyl** (crackle and dust, a little rumble), **Tape** (hiss, more wow, dropouts when worn) or **Wax Cylinder** (a narrow, honky band and heavy crackle) |
| Age | Ties the rest together: at 50% every knob means what it says; older makes everything stronger and the band narrower, younger the reverse |
| Crackle | Clicks and a bed of fine dust |
| Hiss | Noise in the highs |
| Wow | A slow pitch wobble, and a slow drift |
| Flutter | A fast pitch wobble |
| Bandwidth | How much of the sound survives: lower closes the highs and the lows in |
| Wear | Saturation; on Tape, dropouts too (brief dips in the level) |
| Noise Follows | On (the default): the crackle, hiss and rumble play while you play and fade out about a second after the sound stops, like a needle lifting. Off: they run all the time |
| Feed, Mix | As every module (Mix starts at 100%) |

The noise is the same every time you play the project back, and in a bounce. Presets: *Dusty 45*, *Cassette Ghost*, *Wax Phantom*, *Attic Find*, *Broken Jukebox*, *Warped Tape*.

### Revenant in detail

| Control | What it does |
|---|---|
| Length | How much comes back: 1 Beat, 2 Beats, 1 Bar, 2 Bars or 4 Bars, at your project tempo |
| Direction | Forward, or Reverse |
| Pitch | -24 to +12 semitones. Lower is slower and deeper, like a tape winding down |
| Tone | Darkens the returning phrase (400 Hz to 20 kHz) |
| Repeats | How many times it comes back (1 to 8) |
| Decay | How much quieter each return is (0 to -24 dB) |
| Feed, Mix | As every module |

- Revenant listens for the same **Silence** as the Haunt panel. Set how quiet and for how long with *Threshold* and *Hold* there (400 ms by default).
- Put Revenant **first** in the chain, so the modules after it (Crypt, Echo, Ectoplasm) haunt the returning phrase too.
- Its memory is 12 seconds, so 4 Bars is shortened below 80 BPM.

## Ritual

Ritual is a 16-step pattern that moves any knob in time with the beat. It is a mod source like the Wanderers, but rhythmic instead of drifting. A second lane, **Ritual 2**, with its own pattern, rate and length. Open the **RITUAL** tab (Pro, next to Haunt):

- **LANE 1 / LANE 2** at the top choose the lane you see and draw (Ritual or Ritual 2). Each lane has its own chip, Rate, Steps, Glide and Swing.
- **Draw the pattern.** Click or drag across the steps. Double-click a step to reset it. **RANDOM** draws a new pattern; **RESET** goes back to the default.
- **Drag the chip** (RITUAL or RITUAL 2) onto any knob (a filter cutoff, a mix, Banshee's vowel, Grave's Mid Freq, the Room position). Both also appear in the Matrix and in every knob's *Modulate with* menu.
- **Rate** sets the step length (1/32 to 1 Bar). **Steps** sets the pattern length (1 to 16). **Swing** delays every second step. **Glide** slides from step to step instead of jumping.
- **Polyrhythms:** give Ritual 2 a different length (it starts at 12 steps) and the two lanes drift against each other, meeting again every few bars.
- **CHANCE** switches the grid to each step's chance. At 100% (the default) a step always plays. Lower, it is sometimes skipped and the last value holds, so a pattern varies without you drawing it again. **LEVEL** switches back. A step that can skip shows a small ring in the Level view.
- **EUCLID** spreads a number of hits as evenly as they go over the lane's steps (3 in 8 is the tresillo, x..x..x.; 5 in 8 is x.xx.xx.), with **Rotate** to move them later. The lane changes as you drag, and the whole Euclid box is one undo step. It writes what the view shows: in **Level** the hits are 100% and the rests 0%; in **Chance** the hits always play and the rests never do; in **Ratchet** the hits roll (2 pulses).
![Ritual with slides (the arrows)](images/ghost-ritual-slides.png)

- **Slides: shift-click a step** to make it slide into the next one (an arrow shows it; shift-click again to stop). A sliding step holds its value, then moves in a straight line to the next step's value over the last part of the step, set by **Slide** (5 to 100% of the step), arriving just as the next step starts: the classic acid slide. It is locked to the beat like the rest. A slide into a step its Chance skips, or on a ratcheted step, does nothing. Preset: *Sliding Ritual*.
- **COPY** and **PASTE** copy a whole lane (steps, chances, ratchets, slides, Rate, Steps, Glide, Swing and Slide) onto the other one, for a variation to start from.
- **RATCHET** switches the grid to each step's ratchets: drag a step up for 2, 3 or 4 pulses within it, for rolls and stutters. A ratcheted step pulses between its value and zero, and shows small ticks in the Level view.
- The playing step lights up (outlined while it is skipped), and a line shows where the source is right now.

Ritual counts its steps from the start of your project's timeline, so a bounce matches playback, and with 16 steps of 1/16 (or any pattern that fills whole bars) every bar starts on step 1. Which steps skip is worked out from the step's place on the timeline and the **Seed**, so the same steps skip on every pass and in every bounce, from any start point. **RESEED** gives new skips. Presets: the **Rituals** category, and *Rigor Mortis*.

## Scenes

Scenes hold up to eight whole sounds in your project and switch between them in time with the music: for drops, verses and choruses, or a live set.

- **SCENES** tab (Pro): eight pads. **Click an empty pad** to store the sound you hear. **Click a stored pad** to switch to it. **Right-click** a pad to store over it or clear it. In **Easy**, the same eight Scenes are numbered buttons beside *Slot Mix*.
- **When:** *Switch now*, *On the next beat* or *On the next bar* (the default). The pad blinks until the switch. Ghost makes the switch itself, exactly on the beat, so it is in time in every DAW.
- **Morph:** *off*, or over 1/4, 1/2, 1 bar or 2 bars: the knobs glide to the new Scene. Modules and switches change **half way through** the morph instead of at the start, and when only modules change (a Shroud becomes a Crypt), the slot crossfades the old module into the new one over 120 ms with no dip at all. Anything else stepped (a mode, a Feed, the routing) still goes through the short fade a preset uses, so it never clicks. With Morph off, the knobs take a 10 ms glide.
- **From your DAW:** the **Scene** parameter (1 to 8) switches Scenes, so you can draw them in an automation lane. 0 does nothing.
- With the transport stopped, a switch happens at once.
- Scenes are saved with your project (not in presets).
- **Copy and swap:** right-click a stored pad for **Copy Scene N to** and **Swap Scene N with**. Swapping with an empty pad moves the Scene there. Both are undo steps.

### Scene Morph

![Scene Morph](images/ghost-scenemorph.png)

Click **XY MORPH** (top right of the Scenes tab) for an XY pad with a Scene in each corner. Choose the four corners' Scenes on the right (Scenes 1 to 4 to start), switch **MORPH ON**, and drag the dot:
- **Knobs blend** between the four corners, each by how close the dot is (half way between two corners is half way along each knob).
- **Modules and switches** come from the nearest corner. When that changes and only modules differ, the slot crossfades from the old module to the new one; when switches differ too, they change through the same short fade as a preset. Either way it never clicks (a little hysteresis stops a dot resting on a midline from flickering).
- **Scene Morph X** and **Y** are host parameters and mod targets: automate them, or drag a Wanderer, Ritual or the **MOD** chip (the mod wheel) onto them in the Matrix. The ring on the pad is where you put the dot; the filled dot is where the sound is, with its modulation.
- **MORPH OFF** writes the morphed sound into the controls (one undo step), so it stays as you hear it. Recalling a Scene switches Morph off.
- While Morph plays, the host's parameters keep their own values (the morph sits on top), as a Scene does until it is taken.
- Different from the **Spirit Board**, which morphs four captured *knob* settings within the current chain: Scene Morph blends whole Scenes, modules included. The host's parameters show a Scene's values a moment after Ghost starts playing it.

## Solo and Delta

![Medium soloed in slot 1, with the Listening banner](images/ghost-medium.png)

Each module panel has **SOLO** and **DELTA** beside **DICE** and **BYPASS**.
- **SOLO** plays only that slot's output, fully wet, so you hear exactly what it makes.
- **DELTA** plays only what the slot adds: its output minus what went into it. A slot at Mix 0 is silent.
- One slot at a time. While you listen, the chain strip shows **LISTENING: SLOT N**; click it, or the lit button, to stop. Switching in and out fades over 10 ms, so it never clicks.
- They are for listening only: never saved with a project or preset, and a bounce is never soloed unless you leave it on while exporting.

## Module presets

Each module panel has a **PRESET** button beside **DICE**:
- **Factory:** ready-made settings for the module, taken from the factory presets that use it (each named after its preset). Pick one to load it into this slot.
- **Save as...** stores just this module's settings under a name (in your user preset folder, *Modules/<module>*). Save your favourite Echo, your go-to vocal Crypt.
- Your saved ones are listed; pick one to load it into this slot. Only this module's controls change, and loading is one undo step.
- **Defaults** puts the module back to its defaults. **Open folder** shows the files, to copy them to another computer.

## Undo and Redo

**UNDO** and **REDO** (in the chain strip) step back and forward through your edits: knob moves, module changes, Ritual and paint drawing, presets, Scenes, Conjure, Mutate and Dice, 64 steps deep. **Ctrl+Z** undoes and **Ctrl+Shift+Z** or **Ctrl+Y** redoes, when your DAW passes the keys to Ghost's window. Host automation, modulation and MIDI-learned controllers are not edits, so they never fill the history. A/B switching is not an undo step (it is its own compare). The history lasts until you close the project.

**History:** right-click **UNDO** for the list of steps, newest first, each named (*Hollow Decay*, *Preset: Bell Tower*, *Scene 3*, *Euclid (lane 1)*, *Conjure*...). Pick one to go back that far in one move. Right-click **REDO** for the steps ahead.

**DICE** gives the module fresh settings, as Conjure would draw them (in the chosen Style), and keeps the sound's level. Nothing else changes. Undo takes it back.

## Conjure

**CONJURE** (top right of the chain strip, in Easy and Pro) makes a new sound in one click:

- A click draws a **new chain**: one or two Spirit modules and one to three Body modules, in a natural order (Revenant first, reverb and width last), with fresh settings and a gentle modulation route or two.
- **Right-click CONJURE** for **Conjure new settings (keep the chain)**: the same modules, new settings.
- **Lock a slot** to keep it exactly as it is: right-click a slot (or click it, in Easy) and choose **Lock for Conjure**. A padlock appears on the slot. The lock moves with the module when you reorder the chain.
- **Style** (the menu to the left of CONJURE) steers the draw: **Any**, **Haunted** (spectral, granular and reverb), **Lo-Fi** (saturation, old radios, tape), **Ambient** (long washes, wetter), **Rhythmic** (gates, pumps and transients, moved by Ritual) or **Vocal** (Banshee, formant-true pitch, plates). A Style leans the odds; any module can still turn up.
- **MUTATE** nudges the sound you have instead of replacing it: every unlocked control moves a little, and so do the modulation depths and the Ritual steps that drive them. The chain, the locked slots and the Spirit Board corners stay. Its level is matched to the sound before. Click again to keep wandering. **Right-click MUTATE** to choose how far: **Subtle**, **Medium** (the default) or **Wild**.
- **Favourites** (Style) starts from one of your starred presets (star them in the preset search box) and gives it a Medium Mutate, matched to the preset's level. Locked slots stay. With nothing starred it draws as Any. **DICE** in this Style takes the module's settings from a starred preset that uses that module.
- **UNDO** steps back, as for any edit (see *Undo and Redo*).

Every conjured sound is level-safe. Ghost test-plays it in the background, sets its Output so it sits within about 2 dB of your input, and checks that it stays under 0 dBFS and falls quiet after you stop. Feedback stays well clear of runaway, Freeze is never switched on, and Quality and Oversampling are left as you set them. The change fades like a preset change, so it never clicks.

A conjured sound is ordinary settings: save it as a preset if you like it. The Style and the Mutate amount are saved with your project. Locks and the undo history last until you close the project.

## Key input (sidechain)

Ghost has an optional second input, **Key (Sidechain)**. It is off until your DAW routes a track into it, and it takes mono or stereo.

- **Detect** (Haunt panel, next to the Wanderer tabs): **Input** or **Key**. With **Key**, the Silence, EVP, Spectral trigger and Hit sources listen to the Key, and so do **Afterlife**, Ectoplasm's **Haunt Silence** and **Revenant**. The Wanderers and the modules' Feed splits stay on Ghost's own input.
- **Breath, Source Key:** a real sidechain pump from the Key (*Duck Speed* is the attack, *Recovery* the release).
- **Casket, Detect Key:** a real sidechain compressor, with Threshold, Ratio, Attack and Release. Preset: *Everyday > Kick Duck*.
- The line under the Haunt knobs says what Ghost is listening to: *Detecting from the input*, *Detecting from the Key* (with its level), or *No Key routed: detecting from the input*. With nothing routed, Key simply follows the input, so nothing breaks.

**Ideas**
- Ghost on the beat, Detect **Key**, Afterlife on, the vocal on the Key: the beat is haunted only in the vocal's gaps. Preset: *Keyed > Haunt the Vocal Gaps*.
- Revenant on a guitar, Detect **Key**, the vocal on the Key: when the singer stops, the guitar answers with its last phrase. Preset: *Keyed > Answer the Vocal*.
- Breath **Key** on a pad with the kick on the Key. Preset: *Keyed > Sidechain Breath*.
- Casket **Key** on a bass or a pad with the kick on the Key: classic sidechain ducking, as hard or as gentle as you set it. Preset: *Everyday > Kick Duck*.

**Routing a track into Ghost's Key input**

| DAW | How |
|---|---|
| FL Studio | Route the source track's mixer insert to Ghost's track with **Sidechain to this track**. In Ghost's wrapper (cog > **Processing**), set the sidechain input to that track. |
| Serato Studio | Serato Studio 2.1.2 and later can feed a deck or pad into a plug-in's sidechain input. Choose the deck or pad as Ghost's sidechain source. |
| Ableton Live | Show Ghost's device I/O (the triangle in its title bar) and set **Sidechain** to the source track. |
| Reaper | Open Ghost's pin connector and send the source track to inputs 3/4. |
| Studio One, Bitwig, Cubase | Use the plug-in's sidechain selector and choose the source track. |

## Playing the interface

**Easy and Pro**

![Ghost, Pro view](images/ghost-main.png)

Switch views with **EASY / PRO** at the top right. A new instance opens in Easy. The choice is saved with your project, is not automatable and is never stored in a preset.

- **Easy:** a larger Room, Manifest and the five special FX, one **Mix** knob per slot, the eight Scenes, the chain and the output. Clicking a chain slot opens its module menu.
- **Pro:** everything. The selected module's full panel, the Spirit Board, Haunt, Ritual, Scenes and the Matrix, around a smaller Room.

**The Room**
- Drag the wisp left and right to pan the processed sound. Drag it up to push it into the distance.
- Fling it and it keeps drifting and bounces off the walls. The motion is written to the Room parameters, so your DAW can record it.
- The wisp is faint while you play and becomes fully visible in the silence.
- Mist density follows the output level, and its colour follows brightness.
- Apparition's grains appear as particles, and detected hits crack the room.
- Click and hold anywhere in the mist to freeze the moment (Grave Grab). Double-click the wisp to recentre it.

**Spirit Board**
- Click a corner (A-D) to bind the current sound to it; right-click a corner to clear it.
- Drag the planchette to morph between the corners.
- **Summon** fills all four corners with variations of the current sound in one click.
- **Spirit Mode** lets Wanderers 1 and 2 move the planchette. Grab the planchette to take it back.

**Haunt**
- Drag any source chip onto any knob to modulate it. The knob shows a coloured ring for each route and a dot where it is right now.
- The Wanderers drift smoothly and never repeat. *Nerve* adds jitter.
- **Sync**, under the scope: *Free (Hz)* (Speed in hertz) or one cycle per 1/16 up to 8 bars. Synced, a Wanderer is locked to your project's beat: it is in the same place every time the loop comes round, at any tempo, and a bounce matches. On a loop jump or seek it glides to its new place in about 15 ms instead of jumping.
- The EVP follower tracks loudness (its inverse is loud in the gaps). The Spectral trigger listens to one frequency band. *Silence* is high when the room is empty, and *Hit* pulses on transients.
- Right-click any knob for *Modulate with*, *Remove* and *Reset*.

**Matrix**
- All eight routes in one place: source, target, depth and bipolar.

**Chain strip**
- In Pro, click a slot to edit it. Click its name again (or right-click) to change the module. In Easy, a click opens the module menu.
- Drag a slot onto another to reorder. The dot bypasses the slot.
- **Seance / Parallel** (top right of the strip) chooses the routing.
- **Style**, **CONJURE**, **MUTATE**, **UNDO** and **REDO** sit next to them, in Easy and Pro. See *Conjure* and *Undo and Redo* above.
- A Casket slot shows its gain reduction as a small bar along its bottom edge, in Easy and Pro.

**Manifest and special FX**
- **Manifest:** feedback climbs, the shadow drops an octave, the stereo field opens to 200% and the spectral tail hangs forever. Drag a Wanderer onto it for build-ups.
- **Manifest Mode** (Pro, under the Manifest knob): **Classic** is the possession above. **Routes Only** turns those fixed targets off, so Manifest does only what you route it to: drag the **MANIFEST** chip (Haunt) onto any knob. Preset: *Performance > Custom Manifest*.
- **Banish:** sucks the tail out with a one-beat reverse swell, then cuts to silence. A drop transition.
- **Possess:** throws Manifest to 100% while held.
- **Grave Grab:** freezes the moment.
- **Spirit Box:** a beat-synced radio scan with static.
- **Rewind:** replays the last beat backwards.

**Afterlife** (top bar)
- The effects come through only when you stop playing.

**A/B compare and morph** (top bar)
- **A** and **B** hold two versions of your sound. Click the other letter to switch. The first visit to B starts as a copy of A, so nothing is lost.
- **A > B** (or **B > A**) copies the sound you hear into the other slot.
- **Morph A-B** blends every control between A and B. Switches and module choices flip at the halfway point. The Spirit Board corners and held pads are left alone.
- Both slots are saved with your project, never in a preset.

**MIDI**
- **MIDI learn:** right-click any knob or switch, choose **MIDI Learn**, then move a knob or fader on your controller. Right-click again to **Forget** it. One controller drives one control, and learned moves are recorded as normal automation.
- **Pads from notes:** notes 36 to 40 (C1 to E1 in most DAWs, any channel) hold Banish, Possess, Grave Grab, Spirit Box and Rewind. The pad lights while its note is held.
- **On the sample:** every note, pad, mod wheel and pitch bend now acts on its exact sample, not at the start of the audio block it arrived in, so played and drawn MIDI is tight at any buffer size.
- **MIDI sources:** the **NOTE**, **VEL**, **MOD** and **BEND** chips (Haunt) follow the last note you played (low to high), its velocity (held until the next note), the mod wheel (CC 1) and pitch bend (centre is half way; route it bipolar). Drag them onto any knob, as any source. Pad notes (36 to 40) do not count as notes. A learned mod wheel still drives its control too. Presets: *Mod Wheel Haunting* (the wheel is Manifest), *Velocity Shroud*.
- The MIDI map is saved with your project. **Settings > Forget all MIDI mappings** clears it.
- In FL Studio, route your controller to Ghost's MIDI input (or play it from a Piano Roll). In Serato Studio and Ableton Live, send MIDI to Ghost's track.

**Settings**

![Ghost, light theme](images/ghost-light.png)

- **Theme:** Follow system (the default), Dark or Light. Your choice applies to every Ghost window. The Room and the Spirit Board stay dark in both themes, like a screen.
- Reduced motion (lower CPU), window size (or drag the window's corner) and, on Windows, optional GPU rendering. A new Ghost window opens at the size you last chose, as long as it fits your screen; a saved project keeps its own size. Software rendering is the default because it behaves the same in every host.

## Presets

Presets are organised into these categories:

- **Everyday**
- **Electronic Voice Phenomena**
- **Ectoplasm**
- **Poltergeist**
- **Demonic Possession**
- **Combos**
- **Performance**
- **Revenants**
- **Keyed**
- **Rituals**

![Preset search with tag chips](images/ghost-tags.png)

**Tags.** Every preset carries tags for what it does: *Dark*, *Bright*, *Wide*, *Rhythmic*, *Ambient*, *Vocal*, *Lo-Fi*, *Metallic*, *Tuned*, *Subtle*, *Extreme*. In the search box, click tag chips to show only presets with all the chosen tags (typing a tag word works too); each result shows its tags. The tags come from the sound itself (its modules and a few settings), so your own presets get them too.

**Favourites.** In the search box, click the star beside a preset to make it a favourite, and **FAVOURITES** to show only those. Favourites are yours: they apply in every project and every Ghost.

**Finding a preset.** Click the preset name to open the search box. Type part of a name or a category (*ritual*, *vocal*, *everyday reverse*): every word must match. One click on a result plays it, so you can audition; **Enter** loads the selected one and closes; the arrow keys move through the results. **Right-click** the preset name for the category menu. The arrows beside the name step through the list. A preset holds the sound only: every parameter and the Spirit Board corners. The view, the MIDI map and the A/B slots stay with your project. **Save** stores your own presets as `.ghostpreset` files in:

`%APPDATA%\LowKei Audio\Ghost\Presets`

FL Studio and other hosts also see the factory presets as the plugin's program list.

## Troubleshooting

| Problem | Fix |
|---|---|
| Ghost does not appear | Rescan your plugins, and check that your DAW scans `C:\Program Files\Common Files\VST3` |
| Windows blocks the installer | Choose **More info > Run anyway** |
| You hear no change | Check that the plugin is not bypassed in your DAW, that the wet or mix amount is above zero, and that no slot is left on **SOLO** or **DELTA** |
| Medium is silent | Medium needs an input to speak through; in MIDI tuning it sings once you play a note. With Voice on Key Input, route a playing track to Ghost's Key input |
| The sidechain does nothing | Check the routing for your DAW, and that the source track is playing |
| MIDI does nothing | Your DAW must send MIDI to the plugin. In FL Studio, match the MIDI input port in the plugin wrapper (cog > **Settings**) to your controller. Serato Studio does not send MIDI to effects |

**Support:** LowKei Audio, lkshot.com

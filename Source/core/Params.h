#pragma once
// Ghost parameter table.
//
// Every parameter is declared exactly once in GHOST_PARAMS below. The macro
// expands into the Pid enum (fast index used by the DSP) and the spec table
// (used to build the host-facing parameters, the GUI and the mod matrix).
//
// RELEASE RULES — saved projects and presets depend on these:
//   * Never change or reuse an existing id string.
//   * Append new parameters at the END of the list only. The mod-matrix
//     destination list is derived from table order, so inserting in the
//     middle would re-point existing modulation routes.

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include <cmath>

namespace ghost
{
enum class Kind { Float, Choice, Bool, Int };

// Flags
constexpr int F0 = 0;      // plain parameter
constexpr int FD = 2;      // can be a mod-matrix destination
constexpr int FM = 1 | 2;  // morphable by the Ouija pad + mod destination

// Module types. Order is the slot menu order and is saved in projects.
enum ModuleType : int
{
    MT_None = 0,
    MT_Ectoplasm, MT_Apparition, MT_Phantasm, MT_Poltergeist, MT_Veil,       // Spirit
    MT_Shroud, MT_Echo, MT_Crypt, MT_Haze, MT_Wither, MT_Pulse, MT_Breath,   // Body
    MT_Tether,
    MT_Revenant,                                                             // Spirit (1.2), appended: saved by index
    MT_Banshee,                                                              // Spirit (1.3)
    MT_Rigor,                                                                // Body (1.3)
    MT_Casket,                                                               // Body (1.4)
    MT_Grave,                                                                // Body (1.4)
    MT_Wraith,                                                               // Spirit (1.5)
    MT_Doppelganger,                                                         // Spirit (1.5)
    MT_Hollow,                                                               // Body (1.6)
    MT_Knocker,                                                              // Spirit (1.7)
    MT_Limbo,                                                                // Spirit (1.7)
    MT_Shade,                                                                // Spirit (1.8)
    MT_Medium,                                                               // Spirit (1.8)
    MT_Ascension,                                                            // Spirit (1.9)
    MT_Specter,                                                              // Spirit (1.9)
    MT_Vortex,                                                               // Body (1.10)
    MT_Relic,                                                                // Body (1.10)
    MT_Count
};

constexpr int G = -1; // global (not owned by a module)

#define GHOST_WSYNC "Free (Hz)|1/16|1/8|1/4|1/2|1 Bar|2 Bars|4 Bars|8 Bars"   /* 1.8: a Wanderer's step on the beat */
#define GHOST_FEED  "Full|Transients|Sustain|Lows|Mids|Highs|M/S Mid|M/S Side"   /* 1.5: the bands; 1.7: mid/side, appended */
#define GHOST_NOTES "Free|1/32|1/16T|1/16|1/16D|1/8T|1/8|1/8D|1/4T|1/4|1/4D|1/2|1/1"
#define GHOST_LFOSYNC "Free|4 Bars|2 Bars|1 Bar|1/2|1/4|1/8|1/16"

// X(enum, id, name, kind, min, max, default, skewCentre(0=linear), unit, module, flags, choices)
#define GHOST_PARAMS(X) \
    /* ---- Global ---- */ \
    X(GL_MIX,        "mix",        "Mix",            Float, 0, 1, 1, 0, "%",  G, FD, "") \
    X(GL_OUTPUT,     "output",     "Output",         Float, -24, 12, 0, 0, "dB", G, FD, "") \
    X(GL_TILT,       "tilt",       "Tilt",           Float, -6, 6, 0, 0, "dB", G, FD, "") \
    X(GL_ROUTING,    "routing",    "Routing",        Choice, 0, 1, 0, 0, "", G, F0, "Seance|Parallel") \
    X(GL_AFTERLIFE,  "afterlife",  "Afterlife",      Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(GL_SEED,       "seed",       "Seed",           Int, 1, 9999, 1313, 0, "", G, F0, "") \
    X(GL_BPM,        "bpm",        "Internal BPM",   Float, 40, 240, 120, 0, "bpm", G, F0, "") \
    X(GL_MANIFEST,   "manifest",   "Manifest",       Float, 0, 1, 0, 0, "%", G, FD, "") \
    X(GL_ROOM_X,     "room_x",     "Room Position",  Float, -1, 1, 0, 0, "pan", G, FM, "") \
    X(GL_ROOM_DEPTH, "room_depth", "Room Distance",  Float, 0, 1, 0, 0, "%", G, FM, "") \
    X(GL_OUIJA_ON,   "ouija_on",   "Spirit Board",          Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(GL_OUIJA_SPIRIT,"ouija_spirit","Spirit Mode",  Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(GL_OUIJA_X,    "ouija_x",    "Planchette X",   Float, 0, 1, 0.5f, 0, "%", G, FD, "") \
    X(GL_OUIJA_Y,    "ouija_y",    "Planchette Y",   Float, 0, 1, 0.5f, 0, "%", G, FD, "") \
    /* ---- Haunt sources ---- */ \
    X(HA_PRES_THRESH, "presence_thresh", "Silence Threshold", Float, -80, -20, -50, 0, "dB", G, F0, "") \
    X(HA_PRES_RELEASE,"presence_release","Silence Hold",      Float, 20, 3000, 400, 300, "ms", G, F0, "") \
    X(HA_EVP_ATTACK,  "evp_attack",  "EVP Attack",   Float, 1, 300, 10, 30, "ms", G, F0, "") \
    X(HA_EVP_RELEASE, "evp_release", "EVP Release",  Float, 10, 3000, 250, 300, "ms", G, F0, "") \
    X(HA_SPEC_LOW,    "spec_low",    "Trigger Low",  Float, 40, 16000, 2000, 1000, "Hz", G, F0, "") \
    X(HA_SPEC_HIGH,   "spec_high",   "Trigger High", Float, 80, 20000, 5000, 2000, "Hz", G, F0, "") \
    X(W1_RATE, "w1_rate", "Wanderer 1 Speed", Float, 0.01f, 10, 0.15f, 0.5f, "Hz", G, FD, "") \
    X(W1_MIN,  "w1_min",  "Wanderer 1 Min",   Float, 0, 1, 0, 0, "%", G, FD, "") \
    X(W1_MAX,  "w1_max",  "Wanderer 1 Max",   Float, 0, 1, 1, 0, "%", G, FD, "") \
    X(W1_NERVE,"w1_nerve","Wanderer 1 Nerve", Float, 0, 1, 0.25f, 0, "%", G, FD, "") \
    X(W2_RATE, "w2_rate", "Wanderer 2 Speed", Float, 0.01f, 10, 0.11f, 0.5f, "Hz", G, FD, "") \
    X(W2_MIN,  "w2_min",  "Wanderer 2 Min",   Float, 0, 1, 0, 0, "%", G, FD, "") \
    X(W2_MAX,  "w2_max",  "Wanderer 2 Max",   Float, 0, 1, 1, 0, "%", G, FD, "") \
    X(W2_NERVE,"w2_nerve","Wanderer 2 Nerve", Float, 0, 1, 0.25f, 0, "%", G, FD, "") \
    X(W3_RATE, "w3_rate", "Wanderer 3 Speed", Float, 0.01f, 10, 0.6f, 0.5f, "Hz", G, FD, "") \
    X(W3_MIN,  "w3_min",  "Wanderer 3 Min",   Float, 0, 1, 0, 0, "%", G, FD, "") \
    X(W3_MAX,  "w3_max",  "Wanderer 3 Max",   Float, 0, 1, 1, 0, "%", G, FD, "") \
    X(W3_NERVE,"w3_nerve","Wanderer 3 Nerve", Float, 0, 1, 0.5f, 0, "%", G, FD, "") \
    X(W4_RATE, "w4_rate", "Wanderer 4 Speed", Float, 0.01f, 10, 2.0f, 0.5f, "Hz", G, FD, "") \
    X(W4_MIN,  "w4_min",  "Wanderer 4 Min",   Float, 0, 1, 0, 0, "%", G, FD, "") \
    X(W4_MAX,  "w4_max",  "Wanderer 4 Max",   Float, 0, 1, 1, 0, "%", G, FD, "") \
    X(W4_NERVE,"w4_nerve","Wanderer 4 Nerve", Float, 0, 1, 0.8f, 0, "%", G, FD, "") \
    /* ---- Mod matrix (8 routes) ---- */ \
    X(M1_SRC, "mod1_src", "Route 1 Source", Choice, 0, 1, 0, 0, "", G, F0, "@SRC") \
    X(M1_DST, "mod1_dst", "Route 1 Target", Choice, 0, 1, 0, 0, "", G, F0, "@DST") \
    X(M1_AMT, "mod1_amt", "Route 1 Depth",  Float, -1, 1, 0, 0, "%", G, F0, "") \
    X(M1_BI,  "mod1_bi",  "Route 1 Bipolar",Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(M2_SRC, "mod2_src", "Route 2 Source", Choice, 0, 1, 0, 0, "", G, F0, "@SRC") \
    X(M2_DST, "mod2_dst", "Route 2 Target", Choice, 0, 1, 0, 0, "", G, F0, "@DST") \
    X(M2_AMT, "mod2_amt", "Route 2 Depth",  Float, -1, 1, 0, 0, "%", G, F0, "") \
    X(M2_BI,  "mod2_bi",  "Route 2 Bipolar",Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(M3_SRC, "mod3_src", "Route 3 Source", Choice, 0, 1, 0, 0, "", G, F0, "@SRC") \
    X(M3_DST, "mod3_dst", "Route 3 Target", Choice, 0, 1, 0, 0, "", G, F0, "@DST") \
    X(M3_AMT, "mod3_amt", "Route 3 Depth",  Float, -1, 1, 0, 0, "%", G, F0, "") \
    X(M3_BI,  "mod3_bi",  "Route 3 Bipolar",Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(M4_SRC, "mod4_src", "Route 4 Source", Choice, 0, 1, 0, 0, "", G, F0, "@SRC") \
    X(M4_DST, "mod4_dst", "Route 4 Target", Choice, 0, 1, 0, 0, "", G, F0, "@DST") \
    X(M4_AMT, "mod4_amt", "Route 4 Depth",  Float, -1, 1, 0, 0, "%", G, F0, "") \
    X(M4_BI,  "mod4_bi",  "Route 4 Bipolar",Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(M5_SRC, "mod5_src", "Route 5 Source", Choice, 0, 1, 0, 0, "", G, F0, "@SRC") \
    X(M5_DST, "mod5_dst", "Route 5 Target", Choice, 0, 1, 0, 0, "", G, F0, "@DST") \
    X(M5_AMT, "mod5_amt", "Route 5 Depth",  Float, -1, 1, 0, 0, "%", G, F0, "") \
    X(M5_BI,  "mod5_bi",  "Route 5 Bipolar",Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(M6_SRC, "mod6_src", "Route 6 Source", Choice, 0, 1, 0, 0, "", G, F0, "@SRC") \
    X(M6_DST, "mod6_dst", "Route 6 Target", Choice, 0, 1, 0, 0, "", G, F0, "@DST") \
    X(M6_AMT, "mod6_amt", "Route 6 Depth",  Float, -1, 1, 0, 0, "%", G, F0, "") \
    X(M6_BI,  "mod6_bi",  "Route 6 Bipolar",Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(M7_SRC, "mod7_src", "Route 7 Source", Choice, 0, 1, 0, 0, "", G, F0, "@SRC") \
    X(M7_DST, "mod7_dst", "Route 7 Target", Choice, 0, 1, 0, 0, "", G, F0, "@DST") \
    X(M7_AMT, "mod7_amt", "Route 7 Depth",  Float, -1, 1, 0, 0, "%", G, F0, "") \
    X(M7_BI,  "mod7_bi",  "Route 7 Bipolar",Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(M8_SRC, "mod8_src", "Route 8 Source", Choice, 0, 1, 0, 0, "", G, F0, "@SRC") \
    X(M8_DST, "mod8_dst", "Route 8 Target", Choice, 0, 1, 0, 0, "", G, F0, "@DST") \
    X(M8_AMT, "mod8_amt", "Route 8 Depth",  Float, -1, 1, 0, 0, "%", G, F0, "") \
    X(M8_BI,  "mod8_bi",  "Route 8 Bipolar",Bool, 0, 1, 0, 0, "", G, F0, "") \
    /* ---- Slots (8) ---- */ \
    X(S1_TYPE, "slot1", "Slot 1", Choice, 0, 1, MT_Apparition, 0, "", G, F0, "@MODULES") \
    X(S1_BYP,  "slot1_bypass", "Slot 1 Bypass", Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(S2_TYPE, "slot2", "Slot 2", Choice, 0, 1, MT_Phantasm, 0, "", G, F0, "@MODULES") \
    X(S2_BYP,  "slot2_bypass", "Slot 2 Bypass", Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(S3_TYPE, "slot3", "Slot 3", Choice, 0, 1, MT_Echo, 0, "", G, F0, "@MODULES") \
    X(S3_BYP,  "slot3_bypass", "Slot 3 Bypass", Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(S4_TYPE, "slot4", "Slot 4", Choice, 0, 1, MT_Crypt, 0, "", G, F0, "@MODULES") \
    X(S4_BYP,  "slot4_bypass", "Slot 4 Bypass", Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(S5_TYPE, "slot5", "Slot 5", Choice, 0, 1, 0, 0, "", G, F0, "@MODULES") \
    X(S5_BYP,  "slot5_bypass", "Slot 5 Bypass", Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(S6_TYPE, "slot6", "Slot 6", Choice, 0, 1, 0, 0, "", G, F0, "@MODULES") \
    X(S6_BYP,  "slot6_bypass", "Slot 6 Bypass", Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(S7_TYPE, "slot7", "Slot 7", Choice, 0, 1, 0, 0, "", G, F0, "@MODULES") \
    X(S7_BYP,  "slot7_bypass", "Slot 7 Bypass", Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(S8_TYPE, "slot8", "Slot 8", Choice, 0, 1, 0, 0, "", G, F0, "@MODULES") \
    X(S8_BYP,  "slot8_bypass", "Slot 8 Bypass", Bool, 0, 1, 0, 0, "", G, F0, "") \
    /* ---- Special FX (momentary) ---- */ \
    X(FX_BANISH,  "fx_banish",  "Banish",        Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(FX_POSSESS, "fx_possess", "Possess Throw", Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(FX_GRAB,    "fx_grab",    "Grave Grab",    Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(FX_SPIRIT,  "fx_spirit",  "Spirit Box",    Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(FX_REWIND,  "fx_rewind",  "Rewind",        Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(FX_REWIND_LEN, "fx_rewind_len", "Rewind Length", Choice, 0, 1, 1, 0, "", G, F0, "1/2 Beat|1 Beat|2 Beats") \
    X(FX_SPIRIT_RATE,"fx_spirit_rate","Spirit Box Rate", Choice, 0, 1, 1, 0, "", G, F0, "1/8|1/16|1/32") \
    /* ---- Ectoplasm (spectral freeze / smear) ---- */ \
    X(EC_FREEZE,  "ecto_freeze",  "Freeze",       Bool, 0, 1, 0, 0, "", MT_Ectoplasm, F0, "") \
    X(EC_SMEAR,   "ecto_smear",   "Smear",        Float, 0, 1, 0.5f, 0, "%", MT_Ectoplasm, FM, "") \
    X(EC_DECAY,   "ecto_decay",   "Decay",        Float, 0, 1, 0.6f, 0, "%", MT_Ectoplasm, FM, "") \
    X(EC_SHAPE,   "ecto_shape",   "Decay Shape",  Float, 0, 1, 0.5f, 0, "%", MT_Ectoplasm, FM, "") \
    X(EC_TILT,    "ecto_tilt",    "Tilt",         Float, -1, 1, 0, 0, "", MT_Ectoplasm, FM, "") \
    X(EC_AUTOCAP, "ecto_autocap", "Haunt Silence",Bool, 0, 1, 1, 0, "", MT_Ectoplasm, F0, "") \
    X(EC_QUALITY, "ecto_quality", "Quality",      Choice, 0, 1, 0, 0, "", MT_Ectoplasm, F0, "Eco|HQ|Low Latency") \
    X(EC_FEED,    "ecto_feed",    "Feed",         Choice, 0, 1, 0, 0, "", MT_Ectoplasm, F0, GHOST_FEED) \
    X(EC_MIX,     "ecto_mix",     "Mix",          Float, 0, 1, 0.5f, 0, "%", MT_Ectoplasm, FM, "") \
    /* ---- Apparition (granular pitch) ---- */ \
    X(AP_PITCH,   "app_pitch",    "Pitch",        Float, -24, 24, -12, 0, "st", MT_Apparition, FM, "") \
    X(AP_SIZE,    "app_size",     "Grain Size",   Float, 10, 500, 120, 100, "ms", MT_Apparition, FM, "") \
    X(AP_DENSITY, "app_density",  "Density",      Float, 1, 60, 12, 12, "/s", MT_Apparition, FM, "") \
    X(AP_SPREAD,  "app_spread",   "Pitch Spread", Float, 0, 1, 0.1f, 0, "%", MT_Apparition, FM, "") \
    X(AP_REVERSE, "app_reverse",  "Reverse",      Float, 0, 1, 0.25f, 0, "%", MT_Apparition, FM, "") \
    X(AP_SCALE,   "app_scale",    "Scale",        Choice, 0, 1, 1, 0, "", MT_Apparition, F0, "Free|Chromatic|Major|Minor|Pentatonic|Octaves|Fifths") \
    X(AP_KEY,     "app_key",      "Key",          Choice, 0, 1, 0, 0, "", MT_Apparition, F0, "C|C#|D|D#|E|F|F#|G|G#|A|A#|B") \
    X(AP_DELAY,   "app_delay",    "Delay",        Float, 0, 2000, 60, 300, "ms", MT_Apparition, FM, "") \
    X(AP_FEEDBACK,"app_feedback", "Feedback",     Float, 0, 0.9f, 0.2f, 0, "%", MT_Apparition, FM, "") \
    X(AP_WIDTH,   "app_width",    "Width",        Float, 0, 1, 0.7f, 0, "%", MT_Apparition, FM, "") \
    X(AP_FORMANT, "app_formant",  "Formant",      Bool, 0, 1, 0, 0, "", MT_Apparition, F0, "") \
    X(AP_QUALITY, "app_quality",  "Quality",      Choice, 0, 1, 0, 0, "", MT_Apparition, F0, "Eco|HQ") \
    X(AP_FEED,    "app_feed",     "Feed",         Choice, 0, 1, 0, 0, "", MT_Apparition, F0, GHOST_FEED) \
    X(AP_MIX,     "app_mix",      "Mix",          Float, 0, 1, 0.35f, 0, "%", MT_Apparition, FM, "") \
    /* ---- Phantasm (through-zero flanger + asymmetric phaser) ---- */ \
    X(PH_MODE,    "ph_mode",      "Mode",         Choice, 0, 1, 2, 0, "", MT_Phantasm, F0, "Flange|Phase|Both") \
    X(PH_SYNC,    "ph_sync",      "Sync",         Choice, 0, 1, 0, 0, "", MT_Phantasm, F0, GHOST_LFOSYNC) \
    X(PH_RATE,    "ph_rate",      "Rate",         Float, 0.01f, 10, 0.25f, 0.5f, "Hz", MT_Phantasm, FM, "") \
    X(PH_DEPTH,   "ph_depth",     "Depth",        Float, 0, 1, 0.6f, 0, "%", MT_Phantasm, FM, "") \
    X(PH_FEEDBACK,"ph_feedback",  "Feedback",     Float, -0.95f, 0.95f, 0.3f, 0, "%", MT_Phantasm, FM, "") \
    X(PH_SKEW,    "ph_skew",      "Asymmetry",    Float, 0, 1, 0.3f, 0, "%", MT_Phantasm, FM, "") \
    X(PH_STEREO,  "ph_stereo",    "Stereo",       Float, 0, 1, 0.5f, 0, "%", MT_Phantasm, FM, "") \
    X(PH_PASS,    "ph_pass",      "Pass-Through", Float, 0, 1, 0, 0, "%", MT_Phantasm, FM, "") \
    X(PH_PASSRATE,"ph_passrate",  "Pass Speed",   Float, 0.02f, 2, 0.1f, 0.2f, "Hz", MT_Phantasm, FM, "") \
    X(PH_FEED,    "ph_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Phantasm, F0, GHOST_FEED) \
    X(PH_MIX,     "ph_mix",       "Mix",          Float, 0, 1, 0.35f, 0, "%", MT_Phantasm, FM, "") \
    /* ---- Poltergeist (transient shatter) ---- */ \
    X(PG_SENS,    "pg_sens",      "Sensitivity",  Float, 0, 1, 0.5f, 0, "%", MT_Poltergeist, FM, "") \
    X(PG_BITS,    "pg_bits",      "Bits",         Float, 2, 16, 6, 0, "bit", MT_Poltergeist, FM, "") \
    X(PG_DOWN,    "pg_down",      "Downsample",   Float, 1, 32, 4, 6, "x", MT_Poltergeist, FM, "") \
    X(PG_LENGTH,  "pg_length",    "Burst Length", Float, 10, 600, 120, 120, "ms", MT_Poltergeist, FM, "") \
    X(PG_REPEATS, "pg_repeats",   "Repeats",      Float, 1, 12, 4, 0, "", MT_Poltergeist, FM, "") \
    X(PG_SPACING, "pg_spacing",   "Spacing",      Float, 10, 300, 45, 60, "ms", MT_Poltergeist, FM, "") \
    X(PG_CHAOS,   "pg_chaos",     "Chaos",        Float, 0, 1, 0.4f, 0, "%", MT_Poltergeist, FM, "") \
    X(PG_DECAY,   "pg_decay",     "Decay",        Float, 0, 1, 0.5f, 0, "%", MT_Poltergeist, FM, "") \
    X(PG_FEED,    "pg_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Poltergeist, F0, GHOST_FEED) \
    X(PG_MIX,     "pg_mix",       "Mix",          Float, 0, 1, 0.5f, 0, "%", MT_Poltergeist, FM, "") \
    /* ---- Veil (distance / occlusion) ---- */ \
    X(VE_MODE,    "veil_mode",    "Mode",         Choice, 0, 1, 0, 0, "", MT_Veil, F0, "Next Room|Behind Wall|Underwater|Old Radio") \
    X(VE_DISTANCE,"veil_distance","Distance",     Float, 0, 1, 0.5f, 0, "%", MT_Veil, FM, "") \
    X(VE_OCCLUDE, "veil_occlusion","Occlusion",   Float, 0, 1, 0.5f, 0, "%", MT_Veil, FM, "") \
    X(VE_WOBBLE,  "veil_wobble",  "Wobble",       Float, 0, 1, 0.2f, 0, "%", MT_Veil, FM, "") \
    X(VE_FEED,    "veil_feed",    "Feed",         Choice, 0, 1, 0, 0, "", MT_Veil, F0, GHOST_FEED) \
    X(VE_MIX,     "veil_mix",     "Mix",          Float, 0, 1, 1, 0, "%", MT_Veil, FM, "") \
    /* ---- Shroud (filter) ---- */ \
    X(SH_TYPE,    "sh_type",      "Type",         Choice, 0, 1, 0, 0, "", MT_Shroud, F0, "Low-Pass|High-Pass|Band-Pass|Notch|DJ") \
    X(SH_SLOPE,   "sh_slope",     "Slope",        Choice, 0, 1, 1, 0, "", MT_Shroud, F0, "12 dB|24 dB") \
    X(SH_CUTOFF,  "sh_cutoff",    "Cutoff",       Float, 20, 20000, 2000, 1000, "Hz", MT_Shroud, FM, "") \
    X(SH_RESO,    "sh_reso",      "Resonance",    Float, 0, 1, 0.2f, 0, "%", MT_Shroud, FM, "") \
    X(SH_DJ,      "sh_dj",        "DJ Filter",    Float, -1, 1, 0, 0, "dj", MT_Shroud, FM, "") \
    X(SH_DRIVE,   "sh_drive",     "Drive",        Float, 0, 1, 0, 0, "%", MT_Shroud, FM, "") \
    X(SH_FEED,    "sh_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Shroud, F0, GHOST_FEED) \
    X(SH_MIX,     "sh_mix",       "Mix",          Float, 0, 1, 1, 0, "%", MT_Shroud, FM, "") \
    /* ---- Echo (delay) ---- */ \
    X(EO_MODE,    "ec_mode",      "Mode",         Choice, 0, 1, 0, 0, "", MT_Echo, F0, "Digital|Tape|Ping-Pong") \
    X(EO_SYNC,    "ec_sync",      "Sync",         Choice, 0, 1, 7, 0, "", MT_Echo, F0, GHOST_NOTES) \
    X(EO_TIME,    "ec_time",      "Time",         Float, 1, 2000, 375, 300, "ms", MT_Echo, FM, "") \
    X(EO_FEEDBACK,"ec_feedback",  "Feedback",     Float, 0, 0.98f, 0.4f, 0, "%", MT_Echo, FM, "") \
    X(EO_HP,      "ec_hp",        "Low Cut",      Float, 20, 2000, 120, 200, "Hz", MT_Echo, FM, "") \
    X(EO_LP,      "ec_lp",        "High Cut",     Float, 500, 20000, 9000, 4000, "Hz", MT_Echo, FM, "") \
    X(EO_WOW,     "ec_wow",       "Wow",          Float, 0, 1, 0.2f, 0, "%", MT_Echo, FM, "") \
    X(EO_DUCK,    "ec_duck",      "Ducking",      Float, 0, 1, 0, 0, "%", MT_Echo, FM, "") \
    X(EO_WIDTH,   "ec_width",     "Width",        Float, 0, 1, 1, 0, "%", MT_Echo, FM, "") \
    X(EO_FEED,    "ec_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Echo, F0, GHOST_FEED) \
    X(EO_MIX,     "ec_mix",       "Mix",          Float, 0, 1, 0.3f, 0, "%", MT_Echo, FM, "") \
    /* ---- Crypt (reverb) ---- */ \
    X(CR_TYPE,    "cr_type",      "Type",         Choice, 0, 1, 1, 0, "", MT_Crypt, F0, "Room|Plate|Hall|Chamber|Spring|Gated") /* 1.9: Spring, Gated appended */ \
    X(CR_SIZE,    "cr_size",      "Size",         Float, 0, 1, 0.5f, 0, "%", MT_Crypt, FM, "") \
    X(CR_DECAY,   "cr_decay",     "Decay",        Float, 0.1f, 20, 2.5f, 2, "s", MT_Crypt, FM, "") \
    X(CR_PREDELAY,"cr_predelay",  "Pre-Delay",    Float, 0, 250, 20, 40, "ms", MT_Crypt, FM, "") \
    X(CR_DAMP,    "cr_damp",      "Damping",      Float, 0, 1, 0.5f, 0, "%", MT_Crypt, FM, "") \
    X(CR_LOWCUT,  "cr_lowcut",    "Low Cut",      Float, 20, 1000, 150, 150, "Hz", MT_Crypt, FM, "") \
    X(CR_MOD,     "cr_mod",       "Movement",     Float, 0, 1, 0.3f, 0, "%", MT_Crypt, FM, "") \
    X(CR_WIDTH,   "cr_width",     "Width",        Float, 0, 1, 1, 0, "%", MT_Crypt, FM, "") \
    X(CR_FEED,    "cr_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Crypt, F0, GHOST_FEED) \
    X(CR_MIX,     "cr_mix",       "Mix",          Float, 0, 1, 0.25f, 0, "%", MT_Crypt, FM, "") \
    /* ---- Haze (chorus / ensemble / vibrato) ---- */ \
    X(HZ_MODE,    "hz_mode",      "Mode",         Choice, 0, 1, 0, 0, "", MT_Haze, F0, "Chorus|Ensemble|Vibrato") \
    X(HZ_RATE,    "hz_rate",      "Rate",         Float, 0.05f, 8, 0.6f, 0.8f, "Hz", MT_Haze, FM, "") \
    X(HZ_DEPTH,   "hz_depth",     "Depth",        Float, 0, 1, 0.5f, 0, "%", MT_Haze, FM, "") \
    X(HZ_DELAY,   "hz_delay",     "Delay",        Float, 2, 30, 8, 8, "ms", MT_Haze, FM, "") \
    X(HZ_FEEDBACK,"hz_feedback",  "Feedback",     Float, 0, 0.9f, 0, 0, "%", MT_Haze, FM, "") \
    X(HZ_WIDTH,   "hz_width",     "Width",        Float, 0, 1, 0.8f, 0, "%", MT_Haze, FM, "") \
    X(HZ_FEED,    "hz_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Haze, F0, GHOST_FEED) \
    X(HZ_MIX,     "hz_mix",       "Mix",          Float, 0, 1, 0.5f, 0, "%", MT_Haze, FM, "") \
    /* ---- Wither (saturation / lo-fi) ---- */ \
    X(WI_MODE,    "wi_mode",      "Mode",         Choice, 0, 1, 0, 0, "", MT_Wither, F0, "Tape|Tube|Fold|Crush") \
    X(WI_DRIVE,   "wi_drive",     "Drive",        Float, 0, 1, 0.3f, 0, "%", MT_Wither, FM, "") \
    X(WI_TONE,    "wi_tone",      "Tone",         Float, -1, 1, 0, 0, "", MT_Wither, FM, "") \
    X(WI_BITS,    "wi_bits",      "Bits",         Float, 2, 16, 10, 0, "bit", MT_Wither, FM, "") \
    X(WI_RATE,    "wi_rate",      "Downsample",   Float, 1, 32, 1, 4, "x", MT_Wither, FM, "") \
    X(WI_OS,      "wi_os",        "Oversampling", Choice, 0, 1, 0, 0, "", MT_Wither, F0, "Off|2x|4x") \
    X(WI_TRIM,    "wi_trim",      "Trim",         Float, -24, 6, 0, 0, "dB", MT_Wither, FM, "") \
    X(WI_FEED,    "wi_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Wither, F0, GHOST_FEED) \
    X(WI_MIX,     "wi_mix",       "Mix",          Float, 0, 1, 1, 0, "%", MT_Wither, FM, "") \
    /* ---- Pulse (tremolo / auto-pan / gate) ---- */ \
    X(PU_MODE,    "pu_mode",      "Mode",         Choice, 0, 1, 0, 0, "", MT_Pulse, F0, "Tremolo|Auto-Pan|Gate") \
    X(PU_SYNC,    "pu_sync",      "Sync",         Choice, 0, 1, 6, 0, "", MT_Pulse, F0, GHOST_NOTES) \
    X(PU_RATE,    "pu_rate",      "Rate",         Float, 0.1f, 20, 4, 4, "Hz", MT_Pulse, FM, "") \
    X(PU_DEPTH,   "pu_depth",     "Depth",        Float, 0, 1, 0.7f, 0, "%", MT_Pulse, FM, "") \
    X(PU_SHAPE,   "pu_shape",     "Shape",        Choice, 0, 1, 0, 0, "", MT_Pulse, F0, "Sine|Triangle|Square|Saw Up|Saw Down") \
    X(PU_PATTERN, "pu_pattern",   "Gate Pattern", Choice, 0, 1, 4, 0, "", MT_Pulse, F0, "Straight|Offbeat|Gallop|Stutter|Trance A|Trance B|Broken|Sparse") \
    X(PU_SMOOTH,  "pu_smooth",    "Smooth",       Float, 0, 1, 0.2f, 0, "%", MT_Pulse, FM, "") \
    X(PU_PHASE,   "pu_phase",     "Stereo Phase", Float, 0, 1, 0, 0, "%", MT_Pulse, FM, "") \
    X(PU_FEED,    "pu_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Pulse, F0, GHOST_FEED) \
    X(PU_MIX,     "pu_mix",       "Mix",          Float, 0, 1, 1, 0, "%", MT_Pulse, FM, "") \
    /* ---- Breath (synced pump) ---- */ \
    X(BR_SYNC,    "br_sync",      "Rate",         Choice, 0, 1, 0, 0, "", MT_Breath, F0, "1/4|1/2|1 Bar|2 Bars") \
    X(BR_DEPTH,   "br_depth",     "Depth",        Float, 0, 1, 0.6f, 0, "%", MT_Breath, FM, "") \
    X(BR_ATTACK,  "br_attack",    "Duck Speed",   Float, 0, 1, 0.3f, 0, "%", MT_Breath, FM, "") \
    X(BR_RELEASE, "br_release",   "Recovery",     Float, 0, 1, 0.5f, 0, "%", MT_Breath, FM, "") \
    X(BR_OFFSET,  "br_offset",    "Offset",       Float, 0, 1, 0, 0, "%", MT_Breath, FM, "") \
    X(BR_FEED,    "br_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Breath, F0, GHOST_FEED) \
    X(BR_MIX,     "br_mix",       "Mix",          Float, 0, 1, 1, 0, "%", MT_Breath, FM, "") \
    /* ---- Tether (stereo utility) ---- */ \
    X(TE_WIDTH,   "te_width",     "Width",        Float, 0, 2, 1, 0, "%", MT_Tether, FM, "") \
    X(TE_MID,     "te_mid",       "Mid",          Float, -12, 12, 0, 0, "dB", MT_Tether, FM, "") \
    X(TE_SIDE,    "te_side",      "Side",         Float, -12, 12, 0, 0, "dB", MT_Tether, FM, "") \
    X(TE_MONO,    "te_mono",      "Mono Below",   Float, 0, 400, 0, 120, "Hz", MT_Tether, FM, "") \
    X(TE_BALANCE, "te_balance",   "Balance",      Float, -1, 1, 0, 0, "pan", MT_Tether, FM, "") \
    X(TE_FEED,    "te_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Tether, F0, GHOST_FEED) \
    X(TE_MIX,     "te_mix",       "Mix",          Float, 0, 1, 1, 0, "%", MT_Tether, FM, "") \
    /* ======== Added in 1.2 (appended: earlier ids, indexes and mod targets keep their place) ======== */ \
    /* ---- Key input and Manifest ---- */ \
    X(GL_DETECT,  "detect",       "Detect From",  Choice, 0, 1, 0, 0, "", G, F0, "Input|Key") \
    X(GL_MANIFEST_MODE, "manifest_mode", "Manifest Mode", Choice, 0, 1, 0, 0, "", G, F0, "Classic|Routes Only") \
    X(BR_SOURCE,  "br_source",    "Source",       Choice, 0, 1, 0, 0, "", MT_Breath, F0, "Beat|Key") \
    /* ---- Revenant (Echo of the Dead: replays the last phrase into the silence) ---- */ \
    X(RV_LENGTH,  "rv_length",    "Length",       Choice, 0, 1, 2, 0, "", MT_Revenant, F0, "1 Beat|2 Beats|1 Bar|2 Bars|4 Bars") \
    X(RV_DIRECTION,"rv_direction","Direction",    Choice, 0, 1, 0, 0, "", MT_Revenant, F0, "Forward|Reverse") \
    X(RV_PITCH,   "rv_pitch",     "Pitch",        Float, -24, 12, 0, 0, "st", MT_Revenant, FM, "") \
    X(RV_TONE,    "rv_tone",      "Tone",         Float, 400, 20000, 3500, 2500, "Hz", MT_Revenant, FM, "") \
    X(RV_REPEATS, "rv_repeats",   "Repeats",      Float, 1, 8, 2, 0, "", MT_Revenant, FM, "") \
    X(RV_DECAY,   "rv_decay",     "Decay",        Float, -24, 0, -6, 0, "dB", MT_Revenant, FM, "") \
    X(RV_FEED,    "rv_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Revenant, F0, GHOST_FEED) \
    X(RV_MIX,     "rv_mix",       "Mix",          Float, 0, 1, 0.7f, 0, "%", MT_Revenant, FM, "") \
    /* ---- 1.3: Banshee (vowel formants) ---- */ \
    X(BN_VOWEL,   "bn_vowel",     "Vowel",        Float, 0, 4, 0, 0, "vowel", MT_Banshee, FM, "") \
    X(BN_VOICE,   "bn_voice",     "Voice",        Float, -12, 12, 0, 0, "st", MT_Banshee, FM, "") \
    X(BN_RESO,    "bn_reso",      "Resonance",    Float, 0, 1, 0.4f, 0, "%", MT_Banshee, FM, "") \
    X(BN_SHRIEK,  "bn_shriek",    "Shriek",       Float, 0, 1, 0, 0, "%", MT_Banshee, FM, "") \
    X(BN_WHISPER, "bn_whisper",   "Whisper",      Float, 0, 1, 0, 0, "%", MT_Banshee, FM, "") \
    X(BN_FEED,    "bn_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Banshee, F0, GHOST_FEED) \
    X(BN_MIX,     "bn_mix",       "Mix",          Float, 0, 1, 0.5f, 0, "%", MT_Banshee, FM, "") \
    /* ---- 1.3: Rigor (transient shaper) ---- */ \
    X(RG_ATTACK,  "rg_attack",    "Attack",       Float, -1, 1, 0.4f, 0, "%", MT_Rigor, FM, "") \
    X(RG_SUSTAIN, "rg_sustain",   "Sustain",      Float, -1, 1, 0, 0, "%", MT_Rigor, FM, "") \
    X(RG_SPEED,   "rg_speed",     "Speed",        Float, 2, 50, 12, 10, "ms", MT_Rigor, FM, "") \
    X(RG_CLIP,    "rg_clip",      "Clip",         Bool, 0, 1, 0, 0, "", MT_Rigor, F0, "") \
    X(RG_FEED,    "rg_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Rigor, F0, GHOST_FEED) \
    X(RG_MIX,     "rg_mix",       "Mix",          Float, 0, 1, 1, 0, "%", MT_Rigor, FM, "") \
    /* ---- 1.3: Ritual (16-step Haunt source) ---- */ \
    X(RT_RATE,    "rt_rate",      "Ritual Rate",  Choice, 0, 1, 2, 0, "", G, F0, "1/32|1/16T|1/16|1/8T|1/8|1/4|1/2|1 Bar") \
    X(RT_STEPS,   "rt_steps",     "Ritual Steps", Int, 1, 16, 16, 0, "", G, F0, "") \
    X(RT_GLIDE,   "rt_glide",     "Ritual Glide", Float, 0, 1, 0, 0, "%", G, F0, "") \
    X(RT_SWING,   "rt_swing",     "Ritual Swing", Float, 0, 1, 0, 0, "%", G, F0, "") \
    X(RT_S1,  "rt_s1",  "Ritual Step 1",  Float, 0, 1, 1.0f,  0, "%", G, F0, "") \
    X(RT_S2,  "rt_s2",  "Ritual Step 2",  Float, 0, 1, 0.2f,  0, "%", G, F0, "") \
    X(RT_S3,  "rt_s3",  "Ritual Step 3",  Float, 0, 1, 0.55f, 0, "%", G, F0, "") \
    X(RT_S4,  "rt_s4",  "Ritual Step 4",  Float, 0, 1, 0.2f,  0, "%", G, F0, "") \
    X(RT_S5,  "rt_s5",  "Ritual Step 5",  Float, 0, 1, 0.8f,  0, "%", G, F0, "") \
    X(RT_S6,  "rt_s6",  "Ritual Step 6",  Float, 0, 1, 0.2f,  0, "%", G, F0, "") \
    X(RT_S7,  "rt_s7",  "Ritual Step 7",  Float, 0, 1, 0.55f, 0, "%", G, F0, "") \
    X(RT_S8,  "rt_s8",  "Ritual Step 8",  Float, 0, 1, 0.0f,  0, "%", G, F0, "") \
    X(RT_S9,  "rt_s9",  "Ritual Step 9",  Float, 0, 1, 1.0f,  0, "%", G, F0, "") \
    X(RT_S10, "rt_s10", "Ritual Step 10", Float, 0, 1, 0.2f,  0, "%", G, F0, "") \
    X(RT_S11, "rt_s11", "Ritual Step 11", Float, 0, 1, 0.55f, 0, "%", G, F0, "") \
    X(RT_S12, "rt_s12", "Ritual Step 12", Float, 0, 1, 0.2f,  0, "%", G, F0, "") \
    X(RT_S13, "rt_s13", "Ritual Step 13", Float, 0, 1, 0.8f,  0, "%", G, F0, "") \
    X(RT_S14, "rt_s14", "Ritual Step 14", Float, 0, 1, 0.4f,  0, "%", G, F0, "") \
    X(RT_S15, "rt_s15", "Ritual Step 15", Float, 0, 1, 0.65f, 0, "%", G, F0, "") \
    X(RT_S16, "rt_s16", "Ritual Step 16", Float, 0, 1, 0.3f,  0, "%", G, F0, "") \
    /* ======== Added in 1.4 (appended) ======== */ \
    /* ---- Casket (compressor, Self or Key detection) ---- */ \
    X(CK_THRESH,  "ck_thresh",    "Threshold",    Float, -48, 0, -18, 0, "dB", MT_Casket, FM, "") \
    X(CK_RATIO,   "ck_ratio",     "Ratio",        Float, 1, 20, 4, 4, "ratio", MT_Casket, FM, "") \
    X(CK_ATTACK,  "ck_attack",    "Attack",       Float, 0.1f, 100, 10, 10, "ms", MT_Casket, FM, "") \
    X(CK_RELEASE, "ck_release",   "Release",      Float, 10, 1000, 120, 150, "ms", MT_Casket, FM, "") \
    X(CK_KNEE,    "ck_knee",      "Knee",         Float, 0, 18, 6, 0, "dB", MT_Casket, FM, "") \
    X(CK_MAKEUP,  "ck_makeup",    "Makeup",       Float, -12, 24, 0, 0, "dB", MT_Casket, FM, "") \
    X(CK_AUTO,    "ck_auto",      "Auto Makeup",  Bool, 0, 1, 1, 0, "", MT_Casket, F0, "") \
    X(CK_KEY,     "ck_key",       "Detect",       Choice, 0, 1, 0, 0, "", MT_Casket, F0, "Self|Key") \
    X(CK_FEED,    "ck_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Casket, F0, GHOST_FEED) \
    X(CK_MIX,     "ck_mix",       "Mix",          Float, 0, 1, 1, 0, "%", MT_Casket, FM, "") \
    /* ---- Grave (3-band EQ) ---- */ \
    X(GV_LOW_FREQ, "gv_low_freq", "Low Freq",     Float, 20, 1000, 120, 150, "Hz", MT_Grave, FM, "") \
    X(GV_LOW_GAIN, "gv_low_gain", "Low",          Float, -15, 15, 0, 0, "dB", MT_Grave, FM, "") \
    X(GV_MID_FREQ, "gv_mid_freq", "Mid Freq",     Float, 100, 10000, 1000, 1000, "Hz", MT_Grave, FM, "") \
    X(GV_MID_GAIN, "gv_mid_gain", "Mid",          Float, -15, 15, 0, 0, "dB", MT_Grave, FM, "") \
    X(GV_MID_Q,    "gv_mid_q",    "Mid Width",    Float, 0.3f, 8, 1, 1.5f, "q", MT_Grave, FM, "") \
    X(GV_HIGH_FREQ,"gv_high_freq","High Freq",    Float, 1000, 20000, 8000, 5000, "Hz", MT_Grave, FM, "") \
    X(GV_HIGH_GAIN,"gv_high_gain","High",         Float, -15, 15, 0, 0, "dB", MT_Grave, FM, "") \
    X(GV_OUT,      "gv_out",      "Output",       Float, -12, 12, 0, 0, "dB", MT_Grave, FM, "") \
    X(GV_FEED,     "gv_feed",     "Feed",         Choice, 0, 1, 0, 0, "", MT_Grave, F0, GHOST_FEED) \
    X(GV_MIX,      "gv_mix",      "Mix",          Float, 0, 1, 1, 0, "%", MT_Grave, FM, "") \
    /* ---- Ritual 2 (a second lane, for polyrhythms) ---- */ \
    X(R2_RATE,    "r2_rate",      "Ritual 2 Rate",  Choice, 0, 1, 2, 0, "", G, F0, "1/32|1/16T|1/16|1/8T|1/8|1/4|1/2|1 Bar") \
    X(R2_STEPS,   "r2_steps",     "Ritual 2 Steps", Int, 1, 16, 12, 0, "", G, F0, "") \
    X(R2_GLIDE,   "r2_glide",     "Ritual 2 Glide", Float, 0, 1, 0, 0, "%", G, F0, "") \
    X(R2_SWING,   "r2_swing",     "Ritual 2 Swing", Float, 0, 1, 0, 0, "%", G, F0, "") \
    X(R2_S1, "r2_s1", "Ritual 2 Step 1", Float, 0, 1, 0.9f, 0, "%", G, F0, "") \
    X(R2_S2, "r2_s2", "Ritual 2 Step 2", Float, 0, 1, 0.1f, 0, "%", G, F0, "") \
    X(R2_S3, "r2_s3", "Ritual 2 Step 3", Float, 0, 1, 0.5f, 0, "%", G, F0, "") \
    X(R2_S4, "r2_s4", "Ritual 2 Step 4", Float, 0, 1, 0.1f, 0, "%", G, F0, "") \
    X(R2_S5, "r2_s5", "Ritual 2 Step 5", Float, 0, 1, 0.7f, 0, "%", G, F0, "") \
    X(R2_S6, "r2_s6", "Ritual 2 Step 6", Float, 0, 1, 0.3f, 0, "%", G, F0, "") \
    X(R2_S7, "r2_s7", "Ritual 2 Step 7", Float, 0, 1, 0.9f, 0, "%", G, F0, "") \
    X(R2_S8, "r2_s8", "Ritual 2 Step 8", Float, 0, 1, 0.1f, 0, "%", G, F0, "") \
    X(R2_S9, "r2_s9", "Ritual 2 Step 9", Float, 0, 1, 0.5f, 0, "%", G, F0, "") \
    X(R2_S10, "r2_s10", "Ritual 2 Step 10", Float, 0, 1, 0.1f, 0, "%", G, F0, "") \
    X(R2_S11, "r2_s11", "Ritual 2 Step 11", Float, 0, 1, 0.7f, 0, "%", G, F0, "") \
    X(R2_S12, "r2_s12", "Ritual 2 Step 12", Float, 0, 1, 0.3f, 0, "%", G, F0, "") \
    X(R2_S13, "r2_s13", "Ritual 2 Step 13", Float, 0, 1, 1.0f, 0, "%", G, F0, "") \
    X(R2_S14, "r2_s14", "Ritual 2 Step 14", Float, 0, 1, 0.0f, 0, "%", G, F0, "") \
    X(R2_S15, "r2_s15", "Ritual 2 Step 15", Float, 0, 1, 0.6f, 0, "%", G, F0, "") \
    X(R2_S16, "r2_s16", "Ritual 2 Step 16", Float, 0, 1, 0.2f, 0, "%", G, F0, "") \
    /* ---- Step Chance (both lanes): 100% always plays, lower skips (holds the last value) ---- */ \
    X(RT_C1, "rt_c1", "Ritual Chance 1", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C2, "rt_c2", "Ritual Chance 2", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C3, "rt_c3", "Ritual Chance 3", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C4, "rt_c4", "Ritual Chance 4", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C5, "rt_c5", "Ritual Chance 5", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C6, "rt_c6", "Ritual Chance 6", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C7, "rt_c7", "Ritual Chance 7", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C8, "rt_c8", "Ritual Chance 8", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C9, "rt_c9", "Ritual Chance 9", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C10, "rt_c10", "Ritual Chance 10", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C11, "rt_c11", "Ritual Chance 11", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C12, "rt_c12", "Ritual Chance 12", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C13, "rt_c13", "Ritual Chance 13", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C14, "rt_c14", "Ritual Chance 14", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C15, "rt_c15", "Ritual Chance 15", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(RT_C16, "rt_c16", "Ritual Chance 16", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C1, "r2_c1", "Ritual 2 Chance 1", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C2, "r2_c2", "Ritual 2 Chance 2", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C3, "r2_c3", "Ritual 2 Chance 3", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C4, "r2_c4", "Ritual 2 Chance 4", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C5, "r2_c5", "Ritual 2 Chance 5", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C6, "r2_c6", "Ritual 2 Chance 6", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C7, "r2_c7", "Ritual 2 Chance 7", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C8, "r2_c8", "Ritual 2 Chance 8", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C9, "r2_c9", "Ritual 2 Chance 9", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C10, "r2_c10", "Ritual 2 Chance 10", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C11, "r2_c11", "Ritual 2 Chance 11", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C12, "r2_c12", "Ritual 2 Chance 12", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C13, "r2_c13", "Ritual 2 Chance 13", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C14, "r2_c14", "Ritual 2 Chance 14", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C15, "r2_c15", "Ritual 2 Chance 15", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(R2_C16, "r2_c16", "Ritual 2 Chance 16", Float, 0, 1, 1, 0, "%", G, F0, "") \
    /* ======== Added in 1.5 (appended) ======== */ \
    /* ---- Wraith (reverse swell) ---- */ \
    X(WR_TRIGGER, "wr_trigger",   "Trigger",      Choice, 0, 1, 0, 0, "", MT_Wraith, F0, "Beat|Hits") \
    X(WR_LENGTH,  "wr_length",    "Length",       Choice, 0, 1, 1, 0, "", MT_Wraith, F0, "1/8|1/4|1/2|1 Bar") \
    X(WR_SIZE,    "wr_size",      "Size",         Float, 0, 1, 0.6f, 0, "%", MT_Wraith, FM, "") \
    X(WR_RISE,    "wr_rise",      "Rise",         Float, 0, 1, 0.5f, 0, "%", MT_Wraith, FM, "") \
    X(WR_TONE,    "wr_tone",      "Tone",         Float, 400, 20000, 6000, 3000, "Hz", MT_Wraith, FM, "") \
    X(WR_SENS,    "wr_sens",      "Sensitivity",  Float, 0, 1, 0.5f, 0, "%", MT_Wraith, FM, "") \
    X(WR_FEED,    "wr_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Wraith, F0, GHOST_FEED) \
    X(WR_MIX,     "wr_mix",       "Mix",          Float, 0, 1, 0.5f, 0, "%", MT_Wraith, FM, "") \
    /* ---- Doppelganger (a drifting double) ---- */ \
    X(DG_DELAY,   "dg_delay",     "Delay",        Float, 20, 400, 90, 100, "ms", MT_Doppelganger, FM, "") \
    X(DG_DETUNE,  "dg_detune",    "Detune",       Float, 0, 50, 12, 0, "ct", MT_Doppelganger, FM, "") \
    X(DG_DRIFT,   "dg_drift",     "Drift",        Float, 0, 1, 0.4f, 0, "%", MT_Doppelganger, FM, "") \
    X(DG_WANDER,  "dg_wander",    "Wander",       Float, 0, 1, 0.6f, 0, "%", MT_Doppelganger, FM, "") \
    X(DG_LATE,    "dg_late",      "Late Answer",  Float, 0, 1, 0.2f, 0, "%", MT_Doppelganger, FM, "") \
    X(DG_TONE,    "dg_tone",      "Tone",         Float, 400, 20000, 9000, 3000, "Hz", MT_Doppelganger, FM, "") \
    X(DG_FEED,    "dg_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Doppelganger, F0, GHOST_FEED) \
    X(DG_MIX,     "dg_mix",       "Mix",          Float, 0, 1, 0.4f, 0, "%", MT_Doppelganger, FM, "") \
    /* ---- Band Feed crossovers (every slot) ---- */ \
    X(GL_XOVER_LOW,  "xover_low",  "Band Split Low",  Float, 40, 1000, 250, 200, "Hz", G, F0, "") \
    X(GL_XOVER_HIGH, "xover_high", "Band Split High", Float, 1000, 12000, 2500, 3000, "Hz", G, F0, "") \
    /* ---- Spectral Paint (Ectoplasm, 32 bands 20 Hz - 20 kHz; 100% = as 1.4) ---- */ \
    X(EP_B1, "ecto_paint1", "Paint Band 1", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B2, "ecto_paint2", "Paint Band 2", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B3, "ecto_paint3", "Paint Band 3", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B4, "ecto_paint4", "Paint Band 4", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B5, "ecto_paint5", "Paint Band 5", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B6, "ecto_paint6", "Paint Band 6", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B7, "ecto_paint7", "Paint Band 7", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B8, "ecto_paint8", "Paint Band 8", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B9, "ecto_paint9", "Paint Band 9", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B10, "ecto_paint10", "Paint Band 10", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B11, "ecto_paint11", "Paint Band 11", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B12, "ecto_paint12", "Paint Band 12", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B13, "ecto_paint13", "Paint Band 13", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B14, "ecto_paint14", "Paint Band 14", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B15, "ecto_paint15", "Paint Band 15", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B16, "ecto_paint16", "Paint Band 16", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B17, "ecto_paint17", "Paint Band 17", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B18, "ecto_paint18", "Paint Band 18", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B19, "ecto_paint19", "Paint Band 19", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B20, "ecto_paint20", "Paint Band 20", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B21, "ecto_paint21", "Paint Band 21", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B22, "ecto_paint22", "Paint Band 22", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B23, "ecto_paint23", "Paint Band 23", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B24, "ecto_paint24", "Paint Band 24", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B25, "ecto_paint25", "Paint Band 25", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B26, "ecto_paint26", "Paint Band 26", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B27, "ecto_paint27", "Paint Band 27", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B28, "ecto_paint28", "Paint Band 28", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B29, "ecto_paint29", "Paint Band 29", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B30, "ecto_paint30", "Paint Band 30", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B31, "ecto_paint31", "Paint Band 31", Float, 0, 1, 1, 0, "%", G, F0, "") \
    X(EP_B32, "ecto_paint32", "Paint Band 32", Float, 0, 1, 1, 0, "%", G, F0, "") \
    /* ---- Ritual ratchets (1 = a plain step; 2-4 pulses within the step) ---- */ \
    X(RT_R1, "rt_r1", "Ritual Ratchet 1", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R2, "rt_r2", "Ritual Ratchet 2", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R3, "rt_r3", "Ritual Ratchet 3", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R4, "rt_r4", "Ritual Ratchet 4", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R5, "rt_r5", "Ritual Ratchet 5", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R6, "rt_r6", "Ritual Ratchet 6", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R7, "rt_r7", "Ritual Ratchet 7", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R8, "rt_r8", "Ritual Ratchet 8", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R9, "rt_r9", "Ritual Ratchet 9", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R10, "rt_r10", "Ritual Ratchet 10", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R11, "rt_r11", "Ritual Ratchet 11", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R12, "rt_r12", "Ritual Ratchet 12", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R13, "rt_r13", "Ritual Ratchet 13", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R14, "rt_r14", "Ritual Ratchet 14", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R15, "rt_r15", "Ritual Ratchet 15", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(RT_R16, "rt_r16", "Ritual Ratchet 16", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R1, "r2_r1", "Ritual 2 Ratchet 1", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R2, "r2_r2", "Ritual 2 Ratchet 2", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R3, "r2_r3", "Ritual 2 Ratchet 3", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R4, "r2_r4", "Ritual 2 Ratchet 4", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R5, "r2_r5", "Ritual 2 Ratchet 5", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R6, "r2_r6", "Ritual 2 Ratchet 6", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R7, "r2_r7", "Ritual 2 Ratchet 7", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R8, "r2_r8", "Ritual 2 Ratchet 8", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R9, "r2_r9", "Ritual 2 Ratchet 9", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R10, "r2_r10", "Ritual 2 Ratchet 10", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R11, "r2_r11", "Ritual 2 Ratchet 11", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R12, "r2_r12", "Ritual 2 Ratchet 12", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R13, "r2_r13", "Ritual 2 Ratchet 13", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R14, "r2_r14", "Ritual 2 Ratchet 14", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R15, "r2_r15", "Ritual 2 Ratchet 15", Int, 1, 4, 1, 0, "", G, F0, "") \
    X(R2_R16, "r2_r16", "Ritual 2 Ratchet 16", Int, 1, 4, 1, 0, "", G, F0, "") \
    /* ======== Added in 1.6 (appended) ======== */ \
    /* ---- Hollow (tuned resonator) ---- */ \
    X(HL_MODE,    "hl_mode",      "Tuning",       Choice, 0, 1, 0, 0, "", MT_Hollow, F0, "Key|MIDI") \
    X(HL_KEY,     "hl_key",       "Key",          Choice, 0, 1, 0, 0, "", MT_Hollow, F0, "C|C#|D|D#|E|F|F#|G|G#|A|A#|B") \
    X(HL_SCALE,   "hl_scale",     "Scale",        Choice, 0, 1, 1, 0, "", MT_Hollow, F0, "Major|Minor|Pentatonic|Minor Pentatonic|Octaves|Fifths") \
    X(HL_REGISTER,"hl_register",  "Register",     Choice, 0, 1, 1, 0, "", MT_Hollow, F0, "Low|Mid|High") \
    X(HL_DECAY,   "hl_decay",     "Decay",        Float, 0.05f, 6, 1.2f, 1, "s", MT_Hollow, FM, "") \
    X(HL_BRIGHT,  "hl_bright",    "Brightness",   Float, 0, 1, 0.5f, 0, "%", MT_Hollow, FM, "") \
    X(HL_SPREAD,  "hl_spread",    "Spread",       Float, 0, 1, 0.6f, 0, "%", MT_Hollow, FM, "") \
    X(HL_FEED,    "hl_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Hollow, F0, GHOST_FEED) \
    X(HL_MIX,     "hl_mix",       "Mix",          Float, 0, 1, 0.4f, 0, "%", MT_Hollow, FM, "") \
    /* ---- Paint Sweep (moves Ectoplasm's painted region; a mod target) ---- */ \
    X(EP_SWEEP,   "ecto_paint_sweep", "Paint Sweep", Float, -4, 4, 0, 0, "oct", G, FD, "") \
    /* ---- Scenes: the host can recall a scene (0 = none); not part of a sound ---- */ \
    X(GL_SCENE,   "scene",        "Scene",        Int, 0, 8, 0, 0, "", G, F0, "") \
    /* ---- 1.7: Knocker (tempo-synced slice glitch) ---- */ \
    X(KN_GRID,    "kn_grid",      "Grid",         Choice, 0, 1, 1, 0, "", MT_Knocker, F0, "1/32|1/16|1/8|1/4") \
    X(KN_DENSITY, "kn_density",   "Density",      Float, 0, 1, 0.35f, 0, "%", MT_Knocker, FM, "") \
    X(KN_CHAOS,   "kn_chaos",     "Chaos",        Float, 0, 1, 0.4f, 0, "%", MT_Knocker, FM, "") \
    X(KN_REPEATS, "kn_repeats",   "Repeats",      Int, 2, 8, 4, 0, "", MT_Knocker, F0, "") \
    X(KN_REVERSE, "kn_reverse",   "Reverse",      Float, 0, 1, 0.25f, 0, "%", MT_Knocker, FM, "") \
    X(KN_PITCH,   "kn_pitch",     "Pitch",        Float, 0, 12, 5, 0, "st", MT_Knocker, FM, "") \
    X(KN_FEED,    "kn_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Knocker, F0, GHOST_FEED) \
    X(KN_MIX,     "kn_mix",       "Mix",          Float, 0, 1, 1, 0, "%", MT_Knocker, FM, "") \
    /* ---- 1.7: Limbo (granular drone) ---- */ \
    X(LB_FREEZE,  "lb_freeze",    "Freeze",       Bool, 0, 1, 0, 0, "", MT_Limbo, FD, "") \
    X(LB_SIZE,    "lb_size",      "Grain Size",   Float, 40, 400, 160, 140, "ms", MT_Limbo, FM, "") \
    X(LB_DENSITY, "lb_density",   "Density",      Float, 4, 40, 16, 14, "/s", MT_Limbo, FM, "") \
    X(LB_DRIFT,   "lb_drift",     "Drift",        Float, 0, 1, 0.35f, 0, "%", MT_Limbo, FM, "") \
    X(LB_VOICE,   "lb_voice",     "Voices",       Choice, 0, 1, 1, 0, "", MT_Limbo, F0, "Unison|Octave Up|Octave Down|Fifth Up|Octaves") \
    X(LB_BLEND,   "lb_blend",     "Voice Blend",  Float, 0, 1, 0.3f, 0, "%", MT_Limbo, FM, "") \
    X(LB_SPREAD,  "lb_spread",    "Spread",       Float, 0, 1, 0.7f, 0, "%", MT_Limbo, FM, "") \
    X(LB_TONE,    "lb_tone",      "Tone",         Float, 400, 20000, 9000, 3000, "Hz", MT_Limbo, FM, "") \
    X(LB_FEED,    "lb_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Limbo, F0, GHOST_FEED) \
    X(LB_MIX,     "lb_mix",       "Mix",          Float, 0, 1, 0.45f, 0, "%", MT_Limbo, FM, "") \
    /* ---- 1.7: Scene Morph (an XY pad across four Scenes; not part of a sound) ---- */ \
    X(SM_ON,      "smorph_on",    "Scene Morph",  Bool, 0, 1, 0, 0, "", G, F0, "") \
    X(SM_X,       "smorph_x",     "Scene Morph X",Float, 0, 1, 0, 0, "%", G, FD, "") \
    X(SM_Y,       "smorph_y",     "Scene Morph Y",Float, 0, 1, 0, 0, "%", G, FD, "") \
    X(SM_A,       "smorph_a",     "Morph Corner A", Int, 1, 8, 1, 0, "", G, F0, "") \
    X(SM_B,       "smorph_b",     "Morph Corner B", Int, 1, 8, 2, 0, "", G, F0, "") \
    X(SM_C,       "smorph_c",     "Morph Corner C", Int, 1, 8, 3, 0, "", G, F0, "") \
    X(SM_D,       "smorph_d",     "Morph Corner D", Int, 1, 8, 4, 0, "", G, F0, "") \
    /* ---- 1.8: Shade (frequency shifter and ring modulator, with a feedback delay) ---- */ \
    X(SD_MODE,    "sd_mode",      "Mode",         Choice, 0, 1, 0, 0, "", MT_Shade, F0, "Shift|Ring") \
    X(SD_DIR,     "sd_dir",       "Direction",    Choice, 0, 1, 0, 0, "", MT_Shade, F0, "Up|Down|Both") \
    X(SD_SHIFT,   "sd_shift",     "Shift",        Float, 0.1f, 2000, 6, 40, "Hz", MT_Shade, FM, "") \
    X(SD_FEEDBACK,"sd_feedback",  "Feedback",     Float, 0, 0.92f, 0.55f, 0, "%", MT_Shade, FM, "") \
    X(SD_DELAY,   "sd_delay",     "Delay",        Float, 5, 800, 180, 120, "ms", MT_Shade, FM, "") \
    X(SD_TONE,    "sd_tone",      "Tone",         Float, 500, 20000, 7000, 3000, "Hz", MT_Shade, FM, "") \
    X(SD_SPREAD,  "sd_spread",    "Spread",       Float, 0, 1, 0.5f, 0, "%", MT_Shade, FM, "") \
    X(SD_FEED,    "sd_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Shade, F0, GHOST_FEED) \
    X(SD_MIX,     "sd_mix",       "Mix",          Float, 0, 1, 0.45f, 0, "%", MT_Shade, FM, "") \
    /* ---- 1.8: Medium (vocoder: the sound speaks through a chord) ---- */ \
    X(MD_MODE,    "md_mode",      "Tuning",       Choice, 0, 1, 0, 0, "", MT_Medium, F0, "Key|MIDI") \
    X(MD_KEY,     "md_key",       "Key",          Choice, 0, 1, 0, 0, "", MT_Medium, F0, "C|C#|D|D#|E|F|F#|G|G#|A|A#|B") \
    X(MD_SCALE,   "md_scale",     "Scale",        Choice, 0, 1, 1, 0, "", MT_Medium, F0, "Major|Minor|Pentatonic|Minor Pentatonic|Octaves|Fifths") \
    X(MD_REGISTER,"md_register",  "Register",     Choice, 0, 1, 1, 0, "", MT_Medium, F0, "Low|Mid|High") \
    X(MD_BANDS,   "md_bands",     "Bands",        Choice, 0, 1, 1, 0, "", MT_Medium, F0, "12|20|32") \
    X(MD_REACT,   "md_react",     "React",        Float, 2, 100, 12, 15, "ms", MT_Medium, FM, "") \
    X(MD_NOISE,   "md_noise",     "Whisper",      Float, 0, 1, 0.15f, 0, "%", MT_Medium, FM, "") \
    X(MD_FORMANT, "md_formant",   "Formant",      Float, -12, 12, 0, 0, "st", MT_Medium, FM, "") \
    X(MD_BRIGHT,  "md_bright",    "Brightness",   Float, 0, 1, 0.5f, 0, "%", MT_Medium, FM, "") \
    X(MD_SPREAD,  "md_spread",    "Spread",       Float, 0, 1, 0.5f, 0, "%", MT_Medium, FM, "") \
    X(MD_FEED,    "md_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Medium, F0, GHOST_FEED) \
    X(MD_MIX,     "md_mix",       "Mix",          Float, 0, 1, 0.6f, 0, "%", MT_Medium, FM, "") \
    /* ---- 1.8: Knocker Hold and Tape Stop ---- */ \
    X(KN_HOLD,    "kn_hold",      "Hold",         Bool, 0, 1, 0, 0, "", MT_Knocker, FD, "") \
    X(KN_STOP,    "kn_stop",      "Tape Stop",    Float, 0, 1, 0, 0, "%", MT_Knocker, FM, "") \
    /* ---- 1.8: Wanderer tempo sync (Off: Speed in Hz) ---- */ \
    X(W1_SYNC,    "w1_sync",      "Wanderer 1 Sync", Choice, 0, 1, 0, 0, "", G, F0, GHOST_WSYNC) \
    X(W2_SYNC,    "w2_sync",      "Wanderer 2 Sync", Choice, 0, 1, 0, 0, "", G, F0, GHOST_WSYNC) \
    X(W3_SYNC,    "w3_sync",      "Wanderer 3 Sync", Choice, 0, 1, 0, 0, "", G, F0, GHOST_WSYNC) \
    X(W4_SYNC,    "w4_sync",      "Wanderer 4 Sync", Choice, 0, 1, 0, 0, "", G, F0, GHOST_WSYNC) \
    /* ---- 1.9: Ascension (shimmer reverb: the tail rises as it rings) ---- */ \
    X(AS_INTERVAL,"as_interval",  "Interval",     Choice, 0, 1, 0, 0, "", MT_Ascension, F0, "Octave|Fifth|Fourth|Two Octaves|Octave + Fifth|Octave Down") \
    X(AS_SHIMMER, "as_shimmer",   "Shimmer",      Float, 0, 1, 0.5f, 0, "%", MT_Ascension, FM, "") \
    X(AS_DECAY,   "as_decay",     "Decay",        Float, 0.5f, 30, 6, 4, "s", MT_Ascension, FM, "") \
    X(AS_SIZE,    "as_size",      "Size",         Float, 0, 1, 0.6f, 0, "%", MT_Ascension, FM, "") \
    X(AS_PREDELAY,"as_predelay",  "Pre-Delay",    Float, 0, 250, 30, 40, "ms", MT_Ascension, FM, "") \
    X(AS_DARK,    "as_dark",      "Darken",       Float, 0, 1, 0.35f, 0, "%", MT_Ascension, FM, "") \
    X(AS_MOD,     "as_mod",       "Movement",     Float, 0, 1, 0.3f, 0, "%", MT_Ascension, FM, "") \
    X(AS_FREEZE,  "as_freeze",    "Freeze",       Bool, 0, 1, 0, 0, "", MT_Ascension, FD, "") \
    X(AS_FEED,    "as_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Ascension, F0, GHOST_FEED) \
    X(AS_MIX,     "as_mix",       "Mix",          Float, 0, 1, 0.35f, 0, "%", MT_Ascension, FM, "") \
    /* ---- 1.9: Specter (spectral delay: each band echoes at its own time) ---- */ \
    X(SP_BANDS,   "sp_bands",     "Bands",        Choice, 0, 1, 1, 0, "", MT_Specter, F0, "8|12|16") \
    X(SP_SYNC,    "sp_sync",      "Sync",         Choice, 0, 1, 9, 0, "", MT_Specter, F0, GHOST_NOTES) \
    X(SP_TIME,    "sp_time",      "Time",         Float, 20, 1500, 350, 250, "ms", MT_Specter, FM, "") \
    X(SP_TILT,    "sp_tilt",      "Tilt",         Float, -1, 1, 0.5f, 0, "", MT_Specter, FM, "") \
    X(SP_SCATTER, "sp_scatter",   "Scatter",      Float, 0, 1, 0, 0, "%", MT_Specter, FM, "") \
    X(SP_FEEDBACK,"sp_feedback",  "Feedback",     Float, 0, 0.9f, 0.4f, 0, "%", MT_Specter, FM, "") \
    X(SP_TONE,    "sp_tone",      "Tone",         Float, 1000, 20000, 12000, 5000, "Hz", MT_Specter, FM, "") \
    X(SP_WIDTH,   "sp_width",     "Width",        Float, 0, 1, 0.6f, 0, "%", MT_Specter, FM, "") \
    X(SP_FEED,    "sp_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Specter, F0, GHOST_FEED) \
    X(SP_MIX,     "sp_mix",       "Mix",          Float, 0, 1, 0.35f, 0, "%", MT_Specter, FM, "") \
    /* ---- 1.9: Medium's voice from the Key input; Shade's echo on the beat; Ritual slides ---- */ \
    X(MD_CARRIER, "md_carrier",   "Voice",        Choice, 0, 1, 0, 0, "", MT_Medium, F0, "Saws|Key Input") \
    X(SD_SYNC,    "sd_sync",      "Delay Sync",   Choice, 0, 1, 0, 0, "", MT_Shade, F0, GHOST_NOTES) \
    X(RT_SLIDES,  "rt_slides",    "Ritual Slides",   Int, 0, 65535, 0, 0, "", G, F0, "") \
    X(RT_SLIDE,   "rt_slide",     "Ritual Slide Time", Float, 0.05f, 1, 0.5f, 0, "%", G, F0, "") \
    X(R2_SLIDES,  "r2_slides",    "Ritual 2 Slides", Int, 0, 65535, 0, 0, "", G, F0, "") \
    X(R2_SLIDE,   "r2_slide",     "Ritual 2 Slide Time", Float, 0.05f, 1, 0.5f, 0, "%", G, F0, "") \
    /* ---- 1.10: Vortex (rotary speaker: a horn and a drum, each spinning up and down) ---- */ \
    X(VX_SPEED,   "vx_speed",     "Speed",        Choice, 0, 1, 0, 0, "", MT_Vortex, F0, "Slow|Fast|Brake") \
    X(VX_INERTIA, "vx_inertia",   "Inertia",      Float, 0, 1, 0.5f, 0, "%", MT_Vortex, FM, "") \
    X(VX_BALANCE, "vx_balance",   "Horn / Drum",  Float, -1, 1, 0, 0, "", MT_Vortex, FM, "") \
    X(VX_DOPPLER, "vx_doppler",   "Doppler",      Float, 0, 1, 0.6f, 0, "%", MT_Vortex, FM, "") \
    X(VX_DRIVE,   "vx_drive",     "Drive",        Float, 0, 1, 0.2f, 0, "%", MT_Vortex, FM, "") \
    X(VX_SPREAD,  "vx_spread",    "Mic Spread",   Float, 0, 1, 0.7f, 0, "%", MT_Vortex, FM, "") \
    X(VX_FEED,    "vx_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Vortex, F0, GHOST_FEED) \
    X(VX_MIX,     "vx_mix",       "Mix",          Float, 0, 1, 1.0f, 0, "%", MT_Vortex, FM, "") \
    /* ---- 1.10: Relic (records and tapes, aged) ---- */ \
    X(RL_MEDIUM,  "rl_medium",    "Medium",       Choice, 0, 1, 0, 0, "", MT_Relic, F0, "Vinyl|Tape|Wax Cylinder") \
    X(RL_AGE,     "rl_age",       "Age",          Float, 0, 1, 0.5f, 0, "%", MT_Relic, FM, "") \
    X(RL_CRACKLE, "rl_crackle",   "Crackle",      Float, 0, 1, 0.5f, 0, "%", MT_Relic, FM, "") \
    X(RL_HISS,    "rl_hiss",      "Hiss",         Float, 0, 1, 0.3f, 0, "%", MT_Relic, FM, "") \
    X(RL_WOW,     "rl_wow",       "Wow",          Float, 0, 1, 0.3f, 0, "%", MT_Relic, FM, "") \
    X(RL_FLUTTER, "rl_flutter",   "Flutter",      Float, 0, 1, 0.2f, 0, "%", MT_Relic, FM, "") \
    X(RL_TONE,    "rl_tone",      "Bandwidth",    Float, 0, 1, 0.6f, 0, "%", MT_Relic, FM, "") \
    X(RL_WEAR,    "rl_wear",      "Wear",         Float, 0, 1, 0.2f, 0, "%", MT_Relic, FM, "") \
    X(RL_FOLLOW,  "rl_follow",    "Noise Follows", Bool, 0, 1, 1, 0, "", MT_Relic, FD, "") \
    X(RL_FEED,    "rl_feed",      "Feed",         Choice, 0, 1, 0, 0, "", MT_Relic, F0, GHOST_FEED) \
    X(RL_MIX,     "rl_mix",       "Mix",          Float, 0, 1, 1.0f, 0, "%", MT_Relic, FM, "")

enum Pid : int
{
#define GHOST_ENUM(e, ...) e,
    GHOST_PARAMS(GHOST_ENUM)
#undef GHOST_ENUM
    NUM_PARAMS
};

struct ParamSpec
{
    const char* id;
    const char* name;
    Kind kind;
    float min, max, def, centre;
    const char* unit;
    int module;
    int flags;
    const char* choices;
};

const ParamSpec& spec (int pid);
bool isMorphable (int pid);
bool isModDestination (int pid);

/** Resolves a parameter's choice list, including the generated lists
    (@SRC mod sources, @DST mod targets, @MODULES slot modules). */
juce::StringArray choicesFor (int pid);

/** Range used both by the host parameter and by the DSP. */
juce::NormalisableRange<float> rangeFor (int pid);

/** Formats a plain value for display using the parameter's unit. */
juce::String formatValue (int pid, float plain, int maxChars = 16);
/** The inverse of formatValue: parses typed text ("6%", "1.2 kHz", "L 30",
    "HP 40%", "Off") back to a plain value, so hosts that let you type a value
    (and CLAP's text round-trip check) get exactly what the display shows. */
float parseValue (int pid, const juce::String& text);

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// ---- Mod matrix ----------------------------------------------------------
enum ModSource : int
{
    MS_None = 0,
    MS_W1, MS_W2, MS_W3, MS_W4,
    MS_EVP, MS_EVPInv, MS_Spectral, MS_Silence, MS_Transient,
    MS_Slot1, MS_Slot2, MS_Slot3, MS_Slot4, MS_Slot5, MS_Slot6, MS_Slot7, MS_Slot8,
    MS_Manifest, MS_OuijaX, MS_OuijaY,
    MS_Ritual,                    // 1.3, appended: routes store the index
    MS_Ritual2,                   // 1.4
    MS_Lows, MS_Mids, MS_Highs,   // 1.6: the input's level in each Band Feed band
    MS_Note, MS_Velocity, MS_ModWheel, MS_PitchBend,   // 1.7: MIDI in
    MS_Count
};
juce::StringArray modSourceNames();
juce::String modSourceShortName (int src);

/** Mod-target choice index (0 = None) -> Pid. */
const std::vector<int>& modDestinations();
/** Pid -> mod-target choice index, or 0 when the parameter is not a target. */
int destIndexForParam (int pid);

// ---- Modules --------------------------------------------------------------
struct ModuleInfo
{
    const char* name;
    bool spirit;            // Spirit family (haunted) vs Body (everyday)
    const char* tagline;    // one line shown in the module panel
};
const ModuleInfo& moduleInfo (int type);
/** Module types in menu order: the Spirit family, then Body. Type numbers are saved,
    so a module added later is appended to the enum but listed with its family here. */
const std::vector<int>& moduleMenuOrder();
juce::StringArray moduleNames();       // includes "Empty" for MT_None
const std::vector<int>& paramsForModule (int type);

constexpr int kNumSlots = 8;
constexpr int kNumRoutes = 8;
constexpr int kNumWanderers = 4;
inline int slotTypePid (int slot)   { return S1_TYPE + slot * 2; }
inline int slotBypassPid (int slot) { return S1_BYP + slot * 2; }
inline int routePid (int route, int field) { return M1_SRC + route * 4 + field; } // field: 0 src,1 dst,2 amt,3 bi
inline int wandererPid (int w, int field)  { return W1_RATE + w * 4 + field; }    // field: 0 rate,1 min,2 max,3 nerve
inline int wandererSyncPid (int w)         { return W1_SYNC + w; }               // 1.8
constexpr int kRitualSteps = 16;
inline int ritualStepPid (int step) { return RT_S1 + step; }
// 1.4: two lanes. Lane 0 is the 1.3 Ritual, lane 1 is Ritual 2.
constexpr int kRitualLanes = 2;
inline int ritualLaneStepPid (int lane, int step)   { return (lane == 0 ? RT_S1 : R2_S1) + step; }
inline int ritualLaneChancePid (int lane, int step) { return (lane == 0 ? RT_C1 : R2_C1) + step; }
inline int ritualLaneRatePid (int lane)  { return lane == 0 ? RT_RATE : R2_RATE; }
inline int ritualLaneStepsPid (int lane) { return lane == 0 ? RT_STEPS : R2_STEPS; }
inline int ritualLaneGlidePid (int lane) { return lane == 0 ? RT_GLIDE : R2_GLIDE; }
inline int ritualLaneSlidesPid (int lane) { return lane == 0 ? RT_SLIDES : R2_SLIDES; }   // 1.9: a bit per step
inline int ritualLaneSlideTimePid (int lane) { return lane == 0 ? RT_SLIDE : R2_SLIDE; }
inline int ritualLaneSwingPid (int lane) { return lane == 0 ? RT_SWING : R2_SWING; }
inline int ritualLaneSource (int lane)   { return lane == 0 ? MS_Ritual : MS_Ritual2; }
inline int ritualLaneRatchetPid (int lane, int step) { return (lane == 0 ? RT_R1 : R2_R1) + step; }   // 1.5
// 1.5: Spectral Paint.
constexpr int kPaintBands = 32;
inline int paintBandPid (int b) { return EP_B1 + b; }
/** Lower edge (Hz) of paint band b (b = kPaintBands gives the top, 20 kHz). */
inline float paintBandEdgeHz (float b) { return 20.0f * std::pow (1000.0f, b / (float) kPaintBands); }
// 1.5: Feed modes.
constexpr int kNumScenes = 8;   // 1.6
enum FeedMode : int { FM_Full = 0, FM_Transients, FM_Sustain, FM_Lows, FM_Mids, FM_Highs, FM_Mid, FM_Side };   // 1.7: Mid, Side
inline int smCornerPid (int c) { return SM_A + c; }   // 1.7: Scene Morph corners A-D (top-left, top-right, bottom-left, bottom-right)
} // namespace ghost

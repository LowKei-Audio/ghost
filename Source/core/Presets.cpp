#include "Presets.h"

namespace ghost
{
namespace
{
using V = std::vector<std::pair<int, float>>;

// Helpers that keep the preset list readable.
std::pair<int, float> slot (int s, int type)  { return { slotTypePid (s), (float) type }; }
V chain (std::initializer_list<int> types)
{
    V v;
    int s = 0;
    for (int t : types) v.push_back (slot (s++, t));
    for (; s < kNumSlots; ++s) v.push_back (slot (s, MT_None));
    return v;
}
V route (int r, int src, int dstPid, float amount, bool bipolar = false)
{
    return { { routePid (r, 0), (float) src }, { routePid (r, 1), (float) destIndexForParam (dstPid) },
             { routePid (r, 2), amount }, { routePid (r, 3), bipolar ? 1.0f : 0.0f } };
}
V operator+ (V a, const V& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
/** A Ritual pattern (1.3): rate (choice index), the step values, glide and swing. */
V ritual (int rate, std::initializer_list<float> steps, float glide = 0.0f, float swing = 0.0f)
{
    V v { { RT_RATE, (float) rate }, { RT_STEPS, (float) steps.size() }, { RT_GLIDE, glide }, { RT_SWING, swing } };
    int k = 0;
    for (float x : steps) v.push_back ({ ritualStepPid (k++), x });
    return v;
}

/** 1.4: a Ritual 2 pattern: rate, the step values, glide and swing. */
V ritual2 (int rate, std::initializer_list<float> steps, float glide = 0.0f, float swing = 0.0f)
{
    V v { { R2_RATE, (float) rate }, { R2_STEPS, (float) steps.size() }, { R2_GLIDE, glide }, { R2_SWING, swing } };
    int k = 0;
    for (float x : steps) v.push_back ({ ritualLaneStepPid (1, k++), x });
    return v;
}
/** 1.4: the step Chances of a lane (from step 1; the rest stay at 100%). */
V chances (int lane, std::initializer_list<float> c)
{
    V v;
    int k = 0;
    for (float x : c) v.push_back ({ ritualLaneChancePid (lane, k++), x });
    return v;
}

/** 1.5: Spectral Paint: bands centred between lo and hi Hz at `in`, the rest at `out`. */
V paintBands (float lo, float hi, float in = 1.0f, float out = 0.0f)
{
    V v;
    for (int b = 0; b < kPaintBands; ++b)
    {
        const float centre = paintBandEdgeHz ((float) b + 0.5f);
        v.push_back ({ paintBandPid (b), centre >= lo && centre <= hi ? in : out });
    }
    return v;
}
/** 1.5: ratchets for a lane, from step 1. */
V ratchets (int lane, std::initializer_list<int> r)
{
    V v;
    int k = 0;
    for (int x : r) v.push_back ({ ritualLaneRatchetPid (lane, k++), (float) x });
    return v;
}

std::vector<FactoryPreset> build()
{
    std::vector<FactoryPreset> p;
    auto add = [&p] (const char* cat, const char* name, V v) { p.push_back ({ name, cat, std::move (v) }); };

    const char* everyday = "Everyday";
    add (everyday, "First Haunting", {});
    add (everyday, "Vocal Plate", chain ({ MT_Shroud, MT_Crypt }) + V {
        { SH_TYPE, 1 }, { SH_CUTOFF, 110 }, { SH_SLOPE, 0 },
        { CR_TYPE, 1 }, { CR_DECAY, 1.8f }, { CR_PREDELAY, 25 }, { CR_LOWCUT, 250 }, { CR_DAMP, 0.4f }, { CR_MIX, 0.22f } });
    add (everyday, "Slap Back", chain ({ MT_Echo }) + V {
        { EO_MODE, 1 }, { EO_SYNC, 0 }, { EO_TIME, 110 }, { EO_FEEDBACK, 0.15f }, { EO_WOW, 0.1f }, { EO_MIX, 0.3f } });
    add (everyday, "Dotted Eighth Throw", chain ({ MT_Echo }) + V {
        { EO_MODE, 2 }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.45f }, { EO_HP, 250 }, { EO_LP, 6000 }, { EO_DUCK, 0.6f }, { EO_MIX, 0.28f } });
    add (everyday, "DJ Filter", chain ({ MT_Shroud }) + V { { SH_TYPE, 4 }, { SH_DJ, 0 }, { SH_RESO, 0.35f }, { SH_SLOPE, 1 } });
    add (everyday, "Lo-Fi Drums", chain ({ MT_Wither, MT_Shroud, MT_Tether }) + V {
        { WI_MODE, 3 }, { WI_BITS, 8 }, { WI_RATE, 3 }, { WI_MIX, 0.7f },
        { SH_TYPE, 0 }, { SH_CUTOFF, 6000 }, { SH_SLOPE, 0 }, { TE_WIDTH, 0.8f } });
    add (everyday, "Wide Pad Chorus", chain ({ MT_Haze, MT_Tether }) + V {
        { HZ_MODE, 1 }, { HZ_RATE, 0.4f }, { HZ_DEPTH, 0.5f }, { HZ_WIDTH, 1 }, { HZ_MIX, 0.5f }, { TE_WIDTH, 1.4f } });
    add (everyday, "Tape Warmth", chain ({ MT_Wither }) + V { { WI_MODE, 0 }, { WI_DRIVE, 0.35f }, { WI_TONE, -0.2f }, { WI_OS, 1 } });
    add (everyday, "Hall Bloom", chain ({ MT_Crypt }) + V {
        { CR_TYPE, 2 }, { CR_DECAY, 4.5f }, { CR_SIZE, 0.7f }, { CR_PREDELAY, 40 }, { CR_MIX, 0.3f } });
    add (everyday, "Pump It", chain ({ MT_Breath }) + V { { BR_SYNC, 0 }, { BR_DEPTH, 0.7f }, { BR_RELEASE, 0.55f } });
    add (everyday, "Trance Gate", chain ({ MT_Pulse }) + V {
        { PU_MODE, 2 }, { PU_SYNC, 3 }, { PU_PATTERN, 4 }, { PU_DEPTH, 0.9f }, { PU_SMOOTH, 0.15f } });
    add (everyday, "Mono Bass Fix", chain ({ MT_Tether }) + V { { TE_MONO, 140 }, { TE_WIDTH, 1.2f } });
    add (everyday, "Auto-Pan Groove", chain ({ MT_Pulse }) + V { { PU_MODE, 1 }, { PU_SYNC, 9 }, { PU_DEPTH, 0.8f } });

    const char* evp = "Electronic Voice Phenomena";
    add (evp, "Spirit Box Scanner", chain ({ MT_Phantasm, MT_Shroud }) + V {
        { PH_MODE, 1 }, { PH_RATE, 3.0f }, { PH_DEPTH, 0.9f }, { PH_FEEDBACK, 0.6f }, { PH_MIX, 0.8f },
        { SH_TYPE, 2 }, { SH_CUTOFF, 1400 }, { SH_RESO, 0.45f }, { SH_MIX, 0.7f },
        { W4_RATE, 4.0f }, { W4_NERVE, 0.9f } } + route (0, MS_W4, PH_RATE, 0.4f, true) + route (1, MS_W4, SH_CUTOFF, 0.25f, true));
    add (evp, "Whisper in the Walls", chain ({ MT_Apparition, MT_Ectoplasm }) + V {
        { AP_PITCH, 0 }, { AP_REVERSE, 0.6f }, { AP_SPREAD, 0.3f }, { AP_SIZE, 60 }, { AP_DENSITY, 30 }, { AP_MIX, 0 },
        { EC_SMEAR, 0.8f }, { EC_DECAY, 0.7f }, { EC_MIX, 0.4f }, { EC_TILT, 0.6f },
        { HA_SPEC_LOW, 5000 }, { HA_SPEC_HIGH, 12000 } } + route (0, MS_Spectral, AP_MIX, 0.8f));
    add (evp, "Demon Familiar", chain ({ MT_Apparition, MT_Ectoplasm }) + V {
        { AP_PITCH, -12 }, { AP_FORMANT, 1 }, { AP_SCALE, 5 }, { AP_MIX, 0.45f }, { AP_SPREAD, 0 },
        { EC_SMEAR, 0.5f }, { EC_DECAY, 0.6f }, { EC_MIX, 0.35f } });
    add (evp, "Lost Transmission", chain ({ MT_Wither, MT_Veil }) + V {
        { WI_MODE, 3 }, { WI_FEED, 1 }, { WI_BITS, 5 }, { WI_RATE, 8 },
        { VE_MODE, 3 }, { VE_DISTANCE, 0.5f }, { VE_WOBBLE, 0.5f },
        { W3_RATE, 0.8f }, { W3_NERVE, 0.7f } } + route (0, MS_W3, GL_OUTPUT, -0.25f));

    const char* ecto = "Ectoplasm";
    add (ecto, "Seance Circle", chain ({ MT_Ectoplasm, MT_Apparition, MT_Crypt }) + V {
        { EC_MIX, 1 }, { EC_DECAY, 0.95f }, { EC_SMEAR, 0.7f }, { EC_QUALITY, 1 },
        { AP_PITCH, 0 }, { AP_SPREAD, 0.05f }, { AP_MIX, 0.3f }, { AP_SIZE, 250 }, { AP_DENSITY, 8 },
        { CR_TYPE, 2 }, { CR_MIX, 0.3f }, { CR_DECAY, 6 } } + route (0, MS_W1, AP_PITCH, 0.05f, true));
    add (ecto, "Cold Spot", chain ({ MT_Apparition, MT_Ectoplasm }) + V {
        { GL_AFTERLIFE, 1 }, { AP_REVERSE, 1 }, { AP_PITCH, 0 }, { AP_MIX, 0.6f }, { AP_SIZE, 300 },
        { EC_MIX, 0.8f }, { EC_DECAY, 0.8f }, { EC_TILT, -0.4f } });
    add (ecto, "Fading Memory", chain ({ MT_Wither, MT_Phantasm, MT_Shroud, MT_Veil }) + V {
        { WI_MODE, 0 }, { WI_DRIVE, 0.2f }, { PH_MODE, 0 }, { PH_DEPTH, 0.3f }, { PH_RATE, 0.1f }, { PH_MIX, 0.35f },
        { SH_TYPE, 0 }, { SH_CUTOFF, 3500 }, { SH_SLOPE, 0 }, { VE_MODE, 0 }, { VE_DISTANCE, 0.6f } });
    add (ecto, "White Lady Hollow", chain ({ MT_Phantasm, MT_Crypt, MT_Tether }) + V {
        { PH_MODE, 1 }, { PH_STEREO, 1 }, { PH_SKEW, 0.8f }, { PH_MIX, 0.7f },
        { CR_TYPE, 2 }, { CR_DECAY, 5 }, { CR_MIX, 0.45f }, { TE_MID, -12 }, { TE_WIDTH, 2 } });

    const char* pg = "Poltergeist";
    add (pg, "Kitchen Cabinet Poltergeist", chain ({ MT_Poltergeist }) + V {
        { PG_SENS, 0.7f }, { PG_REPEATS, 6 }, { PG_CHAOS, 0.8f }, { PG_BITS, 5 }, { PG_DOWN, 6 }, { PG_MIX, 0.8f } });
    add (pg, "Planchette Dance", chain ({ MT_Apparition, MT_Pulse }) + V {
        { AP_PITCH, 0 }, { AP_DENSITY, 8 }, { AP_SIZE, 120 }, { AP_REVERSE, 0.5f }, { AP_MIX, 0.55f },
        { PU_MODE, 2 }, { PU_SYNC, 3 }, { PU_PATTERN, 6 }, { PU_DEPTH, 0.6f } } + route (0, MS_W1, AP_REVERSE, 0.5f, true));
    add (pg, "Footsteps in the Hallway", chain ({ MT_Echo, MT_Wither, MT_Veil }) + V {
        { EO_MODE, 1 }, { EO_FEEDBACK, 0.55f }, { EO_SYNC, 9 }, { EO_MIX, 0.45f },
        { WI_MODE, 3 }, { WI_RATE, 6 }, { WI_BITS, 9 }, { WI_MIX, 0.6f }, { VE_MODE, 1 }, { VE_DISTANCE, 0.4f } });

    const char* dp = "Demonic Possession";
    add (dp, "Complete Exorcism", chain ({ MT_Apparition, MT_Phantasm, MT_Ectoplasm, MT_Echo, MT_Tether }) + V {
        { GL_MANIFEST, 0.5f }, { AP_PITCH, -12 }, { AP_MIX, 0.5f }, { PH_MIX, 0.5f }, { EC_MIX, 0.6f },
        { EO_FEEDBACK, 0.6f }, { EO_MIX, 0.4f } });
    add (dp, "Sleep Paralysis", chain ({ MT_Ectoplasm, MT_Veil }) + V {
        { EC_DECAY, 0.9f }, { EC_SMEAR, 0.9f }, { EC_MIX, 0.7f }, { VE_MODE, 2 }, { VE_DISTANCE, 0.2f } }
        + route (0, MS_EVP, VE_DISTANCE, 0.8f));
    add (dp, "Banshee Shriek", chain ({ MT_Apparition, MT_Haze, MT_Crypt }) + V {
        { AP_PITCH, 19 }, { AP_SPREAD, 0.1f }, { AP_FEEDBACK, 0.75f }, { AP_SCALE, 6 }, { AP_MIX, 0.5f },
        { HZ_MODE, 2 }, { HZ_DEPTH, 0.3f }, { HZ_MIX, 0.4f }, { CR_TYPE, 2 }, { CR_MIX, 0.35f } });
    add (dp, "Manifestation", chain ({ MT_Ectoplasm, MT_Apparition, MT_Crypt, MT_Tether }) + V {
        { GL_MANIFEST, 0.7f }, { EC_MIX, 0.5f }, { AP_MIX, 0.4f }, { CR_MIX, 0.3f } });

    const char* combos = "Combos";
    add (combos, "Afterlife Bloom", chain ({ MT_Ectoplasm, MT_Crypt }) + V {
        { GL_AFTERLIFE, 1 }, { EC_MIX, 1 }, { EC_DECAY, 0.85f }, { CR_TYPE, 2 }, { CR_MIX, 0.5f } });
    add (combos, "Transient Split", chain ({ MT_Poltergeist, MT_Ectoplasm, MT_Echo }) + V {
        { PG_FEED, 1 }, { PG_MIX, 0.6f }, { EC_FEED, 2 }, { EC_MIX, 0.5f }, { EO_FEED, 1 }, { EO_MIX, 0.35f } });
    add (combos, "Cross-Haunt", chain ({ MT_Crypt, MT_Apparition }) + V {
        { GL_ROUTING, 1 }, { CR_TYPE, 2 }, { CR_MIX, 0.6f }, { AP_SIZE, 300 }, { AP_MIX, 0.6f }, { AP_DENSITY, 20 } }
        + route (0, MS_Slot1, AP_SIZE, -0.6f) + route (1, MS_Slot1, AP_SPREAD, 0.5f));
    add (combos, "Wandering Wisp", chain ({ MT_Haze, MT_Crypt }) + V { { HZ_MIX, 0.3f }, { CR_MIX, 0.35f } }
        + route (0, MS_W1, GL_ROOM_X, 0.8f, true) + route (1, MS_W2, GL_ROOM_DEPTH, 0.5f));
    add (combos, "Underwater Chorus", chain ({ MT_Haze, MT_Veil }) + V {
        { HZ_MODE, 1 }, { HZ_MIX, 0.6f }, { VE_MODE, 2 }, { VE_DISTANCE, 0.45f }, { VE_WOBBLE, 0.6f } });
    add (combos, "Broken Radio", chain ({ MT_Veil, MT_Wither, MT_Pulse }) + V {
        { VE_MODE, 3 }, { WI_MODE, 3 }, { WI_BITS, 7 }, { PU_MODE, 2 }, { PU_PATTERN, 7 }, { PU_SYNC, 3 }, { PU_DEPTH, 0.5f } });
    add (combos, "Reverse Shadows", chain ({ MT_Apparition, MT_Crypt }) + V {
        { AP_REVERSE, 1 }, { AP_SIZE, 300 }, { AP_DENSITY, 6 }, { AP_PITCH, 0 }, { AP_MIX, 0.5f }, { CR_MIX, 0.3f } });
    add (combos, "Through the Wall", chain ({ MT_Veil, MT_Breath }) + V { { VE_MODE, 1 }, { VE_DISTANCE, 0.5f }, { BR_DEPTH, 0.5f } });
    add (combos, "Grain Storm", chain ({ MT_Apparition, MT_Tether }) + V {
        { AP_DENSITY, 50 }, { AP_SIZE, 40 }, { AP_SPREAD, 0.6f }, { AP_PITCH, 12 }, { AP_MIX, 0.5f }, { AP_QUALITY, 1 }, { TE_WIDTH, 1.6f } });
    add (combos, "Phantom Flange", chain ({ MT_Phantasm }) + V {
        { PH_MODE, 0 }, { PH_SYNC, 3 }, { PH_DEPTH, 0.9f }, { PH_FEEDBACK, 0.6f }, { PH_PASS, 0.5f }, { PH_MIX, 0.6f } });
    add (combos, "Shimmer Crypt", chain ({ MT_Apparition, MT_Crypt }) + V {
        { AP_PITCH, 12 }, { AP_FEEDBACK, 0.5f }, { AP_MIX, 0.4f }, { AP_SCALE, 5 }, { CR_TYPE, 2 }, { CR_DECAY, 6 }, { CR_MIX, 0.45f } });

    const char* perf = "Performance";
    add (perf, "Drop Builder", chain ({ MT_Shroud, MT_Echo, MT_Crypt }) + V {
        { SH_TYPE, 4 }, { SH_RESO, 0.4f }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.5f }, { EO_MIX, 0.25f }, { CR_MIX, 0.25f } });
    add (perf, "Live Ghost (Low Latency)", chain ({ MT_Ectoplasm, MT_Echo }) + V {
        { EC_QUALITY, 2 }, { EC_MIX, 0.5f }, { EO_MIX, 0.25f } });
    add (perf, "Riser Possession", chain ({ MT_Apparition, MT_Phantasm, MT_Echo, MT_Tether }) + V {
        { AP_PITCH, 12 }, { AP_MIX, 0.3f }, { PH_SYNC, 4 }, { EO_FEEDBACK, 0.5f } }
        + route (0, MS_W1, GL_MANIFEST, 0.4f));
    add (perf, "Empty Room", chain ({}));

    // ---- Added in 1.2 (appended: every 1.1 preset keeps its program number) ----
    const char* revenants = "Revenants";
    add (revenants, "Echo of the Dead", chain ({ MT_Revenant, MT_Crypt }) + V {
        { CR_TYPE, 2 }, { CR_DECAY, 4.0f }, { CR_MIX, 0.4f } });
    add (revenants, "Backwards Seance", chain ({ MT_Revenant, MT_Echo, MT_Crypt }) + V {
        { RV_DIRECTION, 1 }, { RV_PITCH, -5 }, { RV_REPEATS, 3 }, { EO_MODE, 1 }, { EO_FEEDBACK, 0.45f }, { EO_MIX, 0.3f },
        { CR_TYPE, 2 }, { CR_MIX, 0.35f } });
    add (revenants, "Last Words", chain ({ MT_Revenant, MT_Haze, MT_Crypt }) + V {
        { RV_LENGTH, 1 }, { RV_PITCH, -2 }, { RV_TONE, 2500 }, { RV_REPEATS, 4 }, { RV_DECAY, -4 },
        { HZ_MODE, 1 }, { HZ_MIX, 0.4f }, { CR_TYPE, 1 }, { CR_MIX, 0.3f } });
    add (revenants, "Sunken Phrase", chain ({ MT_Revenant, MT_Veil, MT_Crypt }) + V {
        { RV_LENGTH, 3 }, { RV_PITCH, -12 }, { RV_TONE, 1500 }, { RV_REPEATS, 1 }, { RV_MIX, 0.9f },
        { VE_MODE, 2 }, { VE_DISTANCE, 0.4f }, { CR_TYPE, 2 }, { CR_DECAY, 6.0f }, { CR_MIX, 0.4f } });

    // Keyed: route another track (a vocal, a kick) into Ghost's Key input.
    const char* keyed = "Keyed";
    add (keyed, "Haunt the Vocal Gaps", chain ({ MT_Ectoplasm, MT_Crypt }) + V {
        { GL_DETECT, 1 }, { GL_AFTERLIFE, 1 }, { EC_MIX, 0.8f }, { EC_DECAY, 0.8f }, { CR_TYPE, 2 }, { CR_MIX, 0.45f } });
    add (keyed, "Sidechain Breath", chain ({ MT_Breath }) + V {
        { BR_SOURCE, 1 }, { BR_DEPTH, 0.75f }, { BR_ATTACK, 0.7f }, { BR_RELEASE, 0.35f } });
    add (keyed, "Answer the Vocal", chain ({ MT_Revenant, MT_Echo, MT_Crypt }) + V {
        { GL_DETECT, 1 }, { RV_LENGTH, 1 }, { RV_PITCH, -7 }, { RV_REPEATS, 2 }, { EO_SYNC, 7 }, { EO_MIX, 0.3f }, { CR_MIX, 0.3f } });

    add (perf, "Custom Manifest", chain ({ MT_Shroud, MT_Echo, MT_Crypt }) + V {
        { GL_MANIFEST_MODE, 1 }, { SH_TYPE, 0 }, { SH_CUTOFF, 16000 }, { EO_SYNC, 9 }, { EO_FEEDBACK, 0.3f }, { EO_MIX, 0.2f },
        { CR_TYPE, 2 }, { CR_MIX, 0.2f } }
        + route (0, MS_Manifest, SH_CUTOFF, -0.55f) + route (1, MS_Manifest, EO_FEEDBACK, 0.6f) + route (2, MS_Manifest, CR_MIX, 0.5f));

    // ---- Added in 1.3 (appended: every 1.2 preset keeps its program number) ----
    // Rituals: the 16-step source moving the sound in time with the beat.
    const char* rituals = "Rituals";
    add (rituals, "Ritual Filter Gate", chain ({ MT_Shroud, MT_Echo }) + V {
        { SH_TYPE, 0 }, { SH_CUTOFF, 700 }, { SH_RESO, 0.35f }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.3f }, { EO_MIX, 0.18f } }
        + ritual (2, { 1, 0.1f, 0.5f, 0.1f, 0.85f, 0.1f, 0.4f, 0.0f, 1, 0.2f, 0.6f, 0.1f, 0.9f, 0.3f, 0.7f, 0.15f }, 0.12f)
        + route (0, MS_Ritual, SH_CUTOFF, 0.65f));
    add (rituals, "Ritual Vowels", chain ({ MT_Banshee, MT_Crypt }) + V {
        { BN_MIX, 0.75f }, { BN_RESO, 0.5f }, { CR_TYPE, 1 }, { CR_DECAY, 1.6f }, { CR_MIX, 0.25f } }
        + ritual (4, { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 0.5f, 0.75f, 0.25f }, 0.25f)
        + route (0, MS_Ritual, BN_VOWEL, 1.0f));
    add (rituals, "Possessed Panning", chain ({ MT_Haze, MT_Crypt }) + V {
        { HZ_MODE, 1 }, { HZ_MIX, 0.35f }, { CR_TYPE, 2 }, { CR_MIX, 0.25f } }
        + ritual (2, { 0.0f, 1.0f, 0.3f, 0.8f, 0.5f, 0.1f, 0.9f, 0.6f }, 0.15f, 0.4f)
        + route (0, MS_Ritual, GL_ROOM_X, 0.9f, true));
    add (rituals, "Gliding Seance", chain ({ MT_Phantasm, MT_Echo, MT_Crypt }) + V {
        { PH_MODE, 1 }, { PH_DEPTH, 0.5f }, { PH_FEEDBACK, 0.4f }, { PH_MIX, 0.5f }, { EO_MODE, 1 }, { EO_SYNC, 9 },
        { EO_FEEDBACK, 0.35f }, { EO_MIX, 0.2f }, { CR_MIX, 0.2f } }
        + ritual (4, { 0.0f, 1.0f, 0.4f, 0.8f }, 0.7f)
        + route (0, MS_Ritual, PH_DEPTH, 0.5f));

    // Banshee (1.3): the sound talks, whispers and screams.
    add (evp, "Banshee Choir", chain ({ MT_Banshee, MT_Haze, MT_Crypt }) + V {
        { BN_RESO, 0.6f }, { BN_MIX, 0.6f }, { HZ_MODE, 1 }, { HZ_MIX, 0.4f }, { CR_TYPE, 2 }, { CR_DECAY, 4.0f }, { CR_MIX, 0.35f } }
        + route (0, MS_W1, BN_VOWEL, 0.6f));
    add (evp, "Whispering Walls", chain ({ MT_Banshee, MT_Veil, MT_Crypt }) + V {
        { BN_VOWEL, 2.5f }, { BN_WHISPER, 0.7f }, { BN_MIX, 0.55f }, { VE_MODE, 1 }, { VE_DISTANCE, 0.4f }, { CR_TYPE, 0 }, { CR_MIX, 0.3f } }
        + route (0, MS_W2, BN_VOWEL, 0.4f));
    add (dp, "Banshee Wail", chain ({ MT_Banshee, MT_Wither, MT_Crypt }) + V {
        { BN_VOICE, 5 }, { BN_SHRIEK, 0.5f }, { BN_RESO, 0.6f }, { BN_MIX, 0.6f }, { WI_MODE, 1 }, { WI_DRIVE, 0.35f },
        { CR_TYPE, 2 }, { CR_DECAY, 5.0f }, { CR_MIX, 0.35f } }
        + route (0, MS_W3, BN_VOWEL, 0.5f));
    add (dp, "Demon Throat", chain ({ MT_Banshee, MT_Apparition, MT_Crypt }) + V {
        { BN_VOICE, -9 }, { BN_VOWEL, 3 }, { BN_RESO, 0.7f }, { BN_MIX, 0.7f }, { AP_PITCH, -12 }, { AP_MIX, 0.3f },
        { CR_TYPE, 3 }, { CR_MIX, 0.25f } });

    // Rigor (1.3): shaping the hits and the tails.
    add (everyday, "Punch Drums", chain ({ MT_Rigor }) + V {
        { RG_ATTACK, 0.6f }, { RG_SUSTAIN, -0.2f }, { RG_SPEED, 10 }, { RG_CLIP, 1 } });
    add (everyday, "Tight Room", chain ({ MT_Rigor, MT_Crypt }) + V {
        { RG_ATTACK, 0.2f }, { RG_SUSTAIN, -0.6f }, { CR_TYPE, 0 }, { CR_SIZE, 0.3f }, { CR_DECAY, 0.8f }, { CR_MIX, 0.25f } });
    add (everyday, "Long Tails", chain ({ MT_Rigor, MT_Echo, MT_Crypt }) + V {
        { RG_ATTACK, -0.2f }, { RG_SUSTAIN, 0.6f }, { EO_MODE, 1 }, { EO_SYNC, 9 }, { EO_FEEDBACK, 0.3f }, { EO_MIX, 0.18f },
        { CR_TYPE, 1 }, { CR_MIX, 0.22f } });
    add (combos, "Rigor Mortis", chain ({ MT_Rigor, MT_Poltergeist, MT_Crypt }) + V {
        { RG_ATTACK, 0.8f }, { RG_CLIP, 1 }, { PG_FEED, 1 }, { PG_MIX, 0.5f }, { CR_TYPE, 3 }, { CR_MIX, 0.25f } }
        + ritual (2, { 1, 0.2f, 0.6f, 0.2f, 1, 0.4f, 0.8f, 0.0f })
        + route (0, MS_Ritual, PG_MIX, 0.4f));

    // ---- Added in 1.4 (appended) ----
    // Casket (compressor): glue, crush and a Key-driven duck.
    add (everyday, "Glue Bus", chain ({ MT_Casket }) + V {
        { CK_THRESH, -22 }, { CK_RATIO, 2 }, { CK_ATTACK, 30 }, { CK_RELEASE, 160 }, { CK_KNEE, 8 } });
    add (everyday, "Kick Duck", chain ({ MT_Casket, MT_Crypt }) + V {
        { CK_KEY, 1 }, { CK_THRESH, -30 }, { CK_RATIO, 8 }, { CK_ATTACK, 1 }, { CK_RELEASE, 140 }, { CK_KNEE, 4 },
        { CR_TYPE, 2 }, { CR_MIX, 0.2f } });
    add (combos, "Coffin Crush", chain ({ MT_Crypt, MT_Casket, MT_Wither }) + V {
        { CR_TYPE, 0 }, { CR_SIZE, 0.35f }, { CR_DECAY, 1.2f }, { CR_MIX, 0.45f },
        { CK_THRESH, -34 }, { CK_RATIO, 10 }, { CK_ATTACK, 2 }, { CK_RELEASE, 70 }, { CK_MIX, 0.7f },
        { WI_MODE, 1 }, { WI_DRIVE, 0.25f } });
    // Grave (3-band EQ): tone, from polish to a phone line to a ritual wah.
    add (everyday, "Vocal Polish", chain ({ MT_Grave, MT_Casket, MT_Crypt }) + V {
        { GV_LOW_FREQ, 110 }, { GV_LOW_GAIN, -4 }, { GV_MID_FREQ, 350 }, { GV_MID_GAIN, -3 }, { GV_MID_Q, 1.2f },
        { GV_HIGH_FREQ, 9000 }, { GV_HIGH_GAIN, 5 },
        { CK_THRESH, -24 }, { CK_RATIO, 3 }, { CK_ATTACK, 8 }, { CK_RELEASE, 120 },
        { CR_TYPE, 1 }, { CR_DECAY, 1.4f }, { CR_MIX, 0.15f } });
    add (evp, "Telephone From Beyond", chain ({ MT_Grave, MT_Wither, MT_Crypt }) + V {
        { GV_LOW_FREQ, 400 }, { GV_LOW_GAIN, -15 }, { GV_MID_FREQ, 1600 }, { GV_MID_GAIN, 9 }, { GV_MID_Q, 1.2f },
        { GV_HIGH_FREQ, 3500 }, { GV_HIGH_GAIN, -15 }, { WI_MODE, 1 }, { WI_DRIVE, 0.3f },
        { CR_TYPE, 0 }, { CR_SIZE, 0.2f }, { CR_MIX, 0.15f } }
        + route (0, MS_W2, GV_MID_FREQ, 0.2f));
    add (rituals, "Ritual Wah", chain ({ MT_Grave, MT_Wither, MT_Echo }) + V {
        { GV_MID_FREQ, 700 }, { GV_MID_GAIN, 12 }, { GV_MID_Q, 4 }, { GV_LOW_GAIN, -3 }, { WI_MODE, 0 }, { WI_DRIVE, 0.25f },
        { EO_SYNC, 7 }, { EO_FEEDBACK, 0.25f }, { EO_MIX, 0.15f } }
        + ritual2 (2, { 0.1f, 0.6f, 0.3f, 0.9f, 0.2f, 0.7f, 0.4f, 1.0f, 0.0f, 0.5f, 0.8f, 0.3f }, 0.35f)
        + route (0, MS_Ritual2, GV_MID_FREQ, 0.85f));
    // Ritual 2 and Chance: polyrhythms and patterns that never quite repeat the same way.
    add (rituals, "Polyrhythm Seance", chain ({ MT_Shroud, MT_Echo, MT_Crypt }) + V {
        { SH_TYPE, 0 }, { SH_CUTOFF, 900 }, { SH_RESO, 0.3f }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.3f }, { EO_MIX, 0.15f }, { CR_MIX, 0.18f } }
        + ritual (2, { 1, 0.2f, 0.6f, 0.1f, 0.9f, 0.2f, 0.5f, 0.0f, 1, 0.3f, 0.7f, 0.1f, 0.8f, 0.2f, 0.6f, 0.1f }, 0.1f)
        + ritual2 (2, { 0.0f, 1.0f, 0.4f, 0.8f, 0.2f, 0.6f, 1.0f, 0.1f, 0.5f, 0.9f, 0.3f, 0.7f }, 0.2f)
        + route (0, MS_Ritual, SH_CUTOFF, 0.6f) + route (1, MS_Ritual2, GL_ROOM_X, 0.8f, true));
    add (rituals, "Broken Ritual", chain ({ MT_Shroud, MT_Poltergeist, MT_Crypt }) + V {
        { SH_TYPE, 2 }, { SH_CUTOFF, 1200 }, { SH_RESO, 0.4f }, { SH_MIX, 0.8f }, { PG_MIX, 0.4f }, { CR_TYPE, 0 }, { CR_MIX, 0.2f } }
        + ritual (2, { 1, 0.3f, 0.8f, 0.1f, 0.6f, 0.9f, 0.2f, 0.7f, 1, 0.4f, 0.5f, 0.0f, 0.9f, 0.2f, 0.8f, 0.3f }, 0.05f)
        + chances (0, { 1, 0.6f, 0.8f, 0.5f, 1, 0.7f, 0.5f, 0.8f, 1, 0.6f, 0.8f, 0.4f, 1, 0.7f, 0.6f, 0.8f })
        + route (0, MS_Ritual, SH_CUTOFF, 0.7f) + route (1, MS_Ritual, PG_MIX, 0.3f));
    add (rituals, "Random Throws", chain ({ MT_Echo, MT_Crypt }) + V {
        { EO_MODE, 2 }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.4f }, { EO_HP, 300 }, { EO_LP, 7000 }, { EO_MIX, 0.0f }, { CR_TYPE, 2 }, { CR_MIX, 0.2f } }
        + ritual2 (5, { 1, 0, 0, 1, 0, 1, 0, 0 })
        + chances (1, { 0.3f, 1, 1, 0.3f, 1, 0.3f, 1, 1 })
        + route (0, MS_Ritual2, EO_MIX, 0.55f));
    // New modules in combination.
    add (evp, "Choir in a Box", chain ({ MT_Banshee, MT_Casket, MT_Haze, MT_Crypt }) + V {
        { BN_RESO, 0.55f }, { BN_MIX, 0.6f }, { CK_THRESH, -26 }, { CK_RATIO, 4 }, { CK_ATTACK, 5 }, { CK_RELEASE, 100 },
        { HZ_MODE, 1 }, { HZ_MIX, 0.35f }, { CR_TYPE, 2 }, { CR_DECAY, 3.5f }, { CR_MIX, 0.3f } }
        + route (0, MS_W1, BN_VOWEL, 0.5f));
    add (everyday, "Dusty Breaks", chain ({ MT_Grave, MT_Casket, MT_Wither, MT_Tether }) + V {
        { GV_LOW_FREQ, 90 }, { GV_LOW_GAIN, 3 }, { GV_HIGH_FREQ, 6000 }, { GV_HIGH_GAIN, -8 },
        { CK_THRESH, -28 }, { CK_RATIO, 6 }, { CK_ATTACK, 4 }, { CK_RELEASE, 90 },
        { WI_MODE, 3 }, { WI_BITS, 10 }, { WI_RATE, 2 }, { WI_MIX, 0.5f }, { TE_WIDTH, 0.85f } });
    add (combos, "Grave Robber", chain ({ MT_Revenant, MT_Grave, MT_Casket, MT_Crypt }) + V {
        { RV_MIX, 0.6f }, { RV_PITCH, -5 }, { GV_LOW_GAIN, 5 }, { GV_LOW_FREQ, 100 }, { GV_HIGH_GAIN, -9 }, { GV_HIGH_FREQ, 3000 },
        { CK_THRESH, -30 }, { CK_RATIO, 5 }, { CK_ATTACK, 3 }, { CK_RELEASE, 150 }, { CR_TYPE, 3 }, { CR_MIX, 0.3f } });

    // ---- Added in 1.5 (appended) ----
    // Wraith: the reverse swell.
    add (everyday, "Reverse Swell", chain ({ MT_Wraith }) + V {
        { WR_LENGTH, 1 }, { WR_SIZE, 0.6f }, { WR_RISE, 0.55f }, { WR_MIX, 0.45f } });
    add (dp, "Rising Dead", chain ({ MT_Apparition, MT_Wraith, MT_Crypt }) + V {
        { AP_PITCH, -12 }, { AP_MIX, 0.3f }, { WR_LENGTH, 3 }, { WR_SIZE, 0.9f }, { WR_RISE, 0.8f }, { WR_TONE, 4000 }, { WR_MIX, 0.55f },
        { CR_TYPE, 2 }, { CR_MIX, 0.2f } });
    add (combos, "Breath of the Dead", chain ({ MT_Rigor, MT_Wraith, MT_Casket }) + V {
        { RG_ATTACK, 0.5f }, { WR_TRIGGER, 1 }, { WR_LENGTH, 0 }, { WR_SENS, 0.6f }, { WR_SIZE, 0.5f }, { WR_MIX, 0.5f },
        { CK_THRESH, -24 }, { CK_RATIO, 3 }, { CK_ATTACK, 5 }, { CK_RELEASE, 120 } });
    // Doppelganger: your double.
    add (evp, "Doppelganger Vocal", chain ({ MT_Doppelganger, MT_Crypt }) + V {
        { DG_DELAY, 60 }, { DG_DETUNE, 15 }, { DG_WANDER, 0.5f }, { DG_DRIFT, 0.5f }, { DG_MIX, 0.4f },
        { CR_TYPE, 1 }, { CR_DECAY, 1.6f }, { CR_MIX, 0.2f } });
    add (revenants, "Someone Behind You", chain ({ MT_Doppelganger, MT_Veil, MT_Crypt }) + V {
        { DG_DELAY, 140 }, { DG_DETUNE, 25 }, { DG_LATE, 0.8f }, { DG_WANDER, 0.9f }, { DG_TONE, 3500 }, { DG_MIX, 0.5f },
        { VE_MODE, 0 }, { VE_DISTANCE, 0.5f }, { VE_MIX, 0.6f }, { CR_TYPE, 0 }, { CR_MIX, 0.25f } });
    add (everyday, "Double Tracker", chain ({ MT_Doppelganger, MT_Tether }) + V {
        { DG_DELAY, 25 }, { DG_DETUNE, 8 }, { DG_DRIFT, 0.3f }, { DG_WANDER, 0.8f }, { DG_LATE, 0.0f }, { DG_MIX, 0.5f }, { TE_WIDTH, 1.2f } });
    // Band Feed: haunt one band, keep the rest.
    add (ecto, "Haunted Highs", chain ({ MT_Ectoplasm, MT_Crypt }) + V {
        { EC_FEED, FM_Highs }, { EC_DECAY, 0.62f }, { EC_MIX, 0.55f }, { CR_FEED, FM_Highs }, { CR_TYPE, 2 }, { CR_MIX, 0.35f },
        { GL_XOVER_HIGH, 3000 } });
    add (everyday, "Grit in the Middle", chain ({ MT_Wither, MT_Echo }) + V {
        { WI_FEED, FM_Mids }, { WI_MODE, 1 }, { WI_DRIVE, 0.55f }, { EO_FEED, FM_Highs }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.35f }, { EO_MIX, 0.25f } });
    // Spectral Paint: Ectoplasm only where it is painted.
    add (ecto, "Painted Mist", chain ({ MT_Ectoplasm }) + V {
        { EC_DECAY, 0.66f }, { EC_SMEAR, 0.7f }, { EC_MIX, 0.6f } }
        + paintBands (400, 3000, 1.0f, 0.1f));
    add (ecto, "Spectral Air", chain ({ MT_Ectoplasm, MT_Tether }) + V {
        { EC_DECAY, 0.62f }, { EC_SMEAR, 0.5f }, { EC_TILT, 0.3f }, { EC_MIX, 0.45f }, { TE_WIDTH, 1.3f } }
        + paintBands (5000, 20000, 1.0f, 0.0f));
    // Ratchets: rolls and stutters.
    add (rituals, "Ratchet Gate", chain ({ MT_Shroud, MT_Crypt }) + V {
        { SH_TYPE, 0 }, { SH_CUTOFF, 600 }, { SH_RESO, 0.3f }, { CR_TYPE, 0 }, { CR_MIX, 0.18f } }
        + ritual (2, { 1, 0.3f, 0.7f, 1, 0.9f, 0.2f, 0.6f, 1, 1, 0.3f, 0.8f, 1, 0.9f, 0.4f, 0.6f, 1 })
        + ratchets (0, { 1, 1, 1, 3, 1, 1, 1, 2, 1, 1, 1, 3, 1, 1, 2, 4 })
        + route (0, MS_Ritual, SH_CUTOFF, 0.7f));
    add (rituals, "Stutter Swell", chain ({ MT_Wraith, MT_Echo }) + V {
        { WR_LENGTH, 0 }, { WR_SIZE, 0.5f }, { WR_MIX, 0.3f }, { EO_SYNC, 6 }, { EO_FEEDBACK, 0.25f }, { EO_MIX, 0.15f } }
        + ritual2 (4, { 1, 0.4f, 0.8f, 0.2f, 1, 0.6f, 0.9f, 0.3f })
        + ratchets (1, { 1, 2, 1, 3, 1, 2, 1, 4 })
        + route (0, MS_Ritual2, WR_MIX, 0.5f));

    // ---- Added in 1.6 (appended) ----
    // Hollow: the sound rings in tune.
    add (everyday, "Hollow Body", chain ({ MT_Hollow, MT_Crypt }) + V {
        { HL_SCALE, 0 }, { HL_DECAY, 1.2f }, { HL_BRIGHT, 0.4f }, { HL_MIX, 0.3f }, { CR_TYPE, 0 }, { CR_MIX, 0.15f } });
    add (everyday, "Tuned Drums", chain ({ MT_Hollow, MT_Casket }) + V {
        { HL_SCALE, 2 }, { HL_REGISTER, 0 }, { HL_DECAY, 0.6f }, { HL_BRIGHT, 0.5f }, { HL_MIX, 0.35f },
        { CK_THRESH, -24 }, { CK_RATIO, 3 }, { CK_ATTACK, 10 }, { CK_RELEASE, 100 } });
    add (evp, "Haunted Strings", chain ({ MT_Hollow, MT_Haze, MT_Crypt }) + V {
        { HL_SCALE, 1 }, { HL_DECAY, 2.5f }, { HL_BRIGHT, 0.55f }, { HL_SPREAD, 0.9f }, { HL_MIX, 0.45f }, { HZ_MODE, 1 }, { HZ_MIX, 0.3f },
        { CR_TYPE, 2 }, { CR_MIX, 0.25f } });
    add (perf, "Played Resonance", chain ({ MT_Hollow, MT_Crypt }) + V {
        { HL_MODE, 1 }, { HL_DECAY, 3.0f }, { HL_BRIGHT, 0.6f }, { HL_MIX, 0.5f }, { CR_TYPE, 1 }, { CR_MIX, 0.2f } });
    add (dp, "Grave Resonance", chain ({ MT_Hollow, MT_Wither, MT_Crypt }) + V {
        { HL_SCALE, 5 }, { HL_REGISTER, 0 }, { HL_DECAY, 2.0f }, { HL_BRIGHT, 0.35f }, { HL_MIX, 0.5f }, { WI_MODE, 1 }, { WI_DRIVE, 0.4f },
        { CR_TYPE, 3 }, { CR_MIX, 0.25f } });
    add (evp, "Phantom Sitar", chain ({ MT_Hollow, MT_Doppelganger, MT_Crypt }) + V {
        { HL_SCALE, 5 }, { HL_REGISTER, 1 }, { HL_DECAY, 1.8f }, { HL_BRIGHT, 0.8f }, { HL_MIX, 0.45f },
        { DG_DELAY, 35 }, { DG_DETUNE, 18 }, { DG_MIX, 0.35f }, { CR_TYPE, 1 }, { CR_MIX, 0.18f } });
    // Paint Sweep: the painted region moves.
    add (ecto, "Sweeping Mist", chain ({ MT_Ectoplasm }) + V {
        { EC_DECAY, 0.6f }, { EC_SMEAR, 0.6f }, { EC_MIX, 0.6f } }
        + paintBands (500, 1000, 1.0f, 0.05f)
        + route (0, MS_W1, EP_SWEEP, 0.6f, true));
    add (rituals, "Ritual Spectrum", chain ({ MT_Ectoplasm, MT_Echo }) + V {
        { EC_DECAY, 0.55f }, { EC_MIX, 0.55f }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.3f }, { EO_MIX, 0.15f } }
        + paintBands (400, 900, 1.0f, 0.05f)
        + ritual (2, { 0.5f, 1.0f, 0.2f, 0.8f, 0.4f, 0.9f, 0.1f, 0.7f }, 0.2f)
        + route (0, MS_Ritual, EP_SWEEP, 0.7f, true));
    // Band sources: the kick moves one thing, the hats another.
    add (everyday, "Kick Ducks the Verb", chain ({ MT_Crypt }) + V {
        { CR_TYPE, 2 }, { CR_DECAY, 2.5f }, { CR_MIX, 0.35f } }
        + route (0, MS_Lows, CR_MIX, -0.6f));
    add (everyday, "Hats Open the Filter", chain ({ MT_Shroud }) + V {
        { SH_TYPE, 0 }, { SH_CUTOFF, 1200 }, { SH_RESO, 0.3f } }
        + route (0, MS_Highs, SH_CUTOFF, 0.6f));
    add (combos, "Band Possession", chain ({ MT_Wither, MT_Echo, MT_Crypt }) + V {
        { WI_MODE, 1 }, { WI_DRIVE, 0.2f }, { WI_MIX, 0.8f }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.35f }, { EO_MIX, 0.1f }, { CR_MIX, 0.2f } }
        + route (0, MS_Lows, WI_DRIVE, 0.5f) + route (1, MS_Highs, EO_MIX, 0.4f) + route (2, MS_Mids, CR_MIX, -0.3f));
    add (combos, "Bell Tower", chain ({ MT_Hollow, MT_Echo, MT_Crypt }) + V {
        { HL_SCALE, 4 }, { HL_REGISTER, 2 }, { HL_DECAY, 2.5f }, { HL_BRIGHT, 0.7f }, { HL_MIX, 0.4f },
        { EO_SYNC, 9 }, { EO_FEEDBACK, 0.3f }, { EO_MIX, 0.15f }, { CR_TYPE, 2 }, { CR_MIX, 0.25f } });

    // ---- Added in 1.7 (appended) ----
    // Knocker: knocks on the beat.
    add (rituals, "Knock Knock", chain ({ MT_Knocker, MT_Crypt }) + V {
        { KN_GRID, 1 }, { KN_DENSITY, 0.35f }, { KN_CHAOS, 0.3f }, { KN_REVERSE, 0.2f }, { KN_PITCH, 5 }, { CR_TYPE, 0 }, { CR_MIX, 0.12f } });
    add (perf, "Stutter Edit", chain ({ MT_Knocker, MT_Echo }) + V {
        { KN_GRID, 0 }, { KN_DENSITY, 0.5f }, { KN_CHAOS, 0.6f }, { KN_REPEATS, 8 }, { KN_REVERSE, 0.1f }, { KN_PITCH, 0 },
        { EO_SYNC, 6 }, { EO_FEEDBACK, 0.2f }, { EO_MIX, 0.12f } });
    add (evp, "Backwards Spirits", chain ({ MT_Knocker, MT_Wraith }) + V {
        { KN_GRID, 2 }, { KN_DENSITY, 0.45f }, { KN_REVERSE, 0.8f }, { KN_CHAOS, 0.2f }, { WR_LENGTH, 1 }, { WR_MIX, 0.3f } });
    add (dp, "Tape Ghost Knocks", chain ({ MT_Knocker, MT_Wither }) + V {
        { KN_GRID, 1 }, { KN_DENSITY, 0.4f }, { KN_CHAOS, 0.9f }, { KN_PITCH, 12 }, { KN_REVERSE, 0.15f }, { WI_MODE, 0 }, { WI_DRIVE, 0.3f } });
    // Limbo: a drifting cloud; Freeze holds it.
    add (ecto, "Limbo Drone", chain ({ MT_Limbo, MT_Crypt }) + V {
        { LB_SIZE, 220 }, { LB_DENSITY, 14 }, { LB_DRIFT, 0.5f }, { LB_VOICE, 4 }, { LB_BLEND, 0.35f }, { LB_TONE, 6000 }, { LB_MIX, 0.5f },
        { CR_TYPE, 2 }, { CR_MIX, 0.25f } });
    add (rituals, "Ritual Freeze", chain ({ MT_Limbo, MT_Echo }) + V {
        { LB_SIZE, 140 }, { LB_DENSITY, 20 }, { LB_DRIFT, 0.3f }, { LB_VOICE, 0 }, { LB_MIX, 0.55f }, { EO_SYNC, 9 }, { EO_FEEDBACK, 0.25f }, { EO_MIX, 0.12f } }
        + ritual (6, { 0, 0, 1, 1, 0, 0, 1, 0 })
        + route (0, MS_Ritual, LB_FREEZE, 1.0f));
    add (evp, "Purgatory Choir", chain ({ MT_Limbo, MT_Banshee, MT_Crypt }) + V {
        { LB_SIZE, 260 }, { LB_DENSITY, 18 }, { LB_DRIFT, 0.45f }, { LB_VOICE, 3 }, { LB_BLEND, 0.5f }, { LB_MIX, 0.5f },
        { BN_VOWEL, 1.0f }, { BN_MIX, 0.3f }, { CR_TYPE, 2 }, { CR_MIX, 0.22f } });
    add (ecto, "Octave Fog", chain ({ MT_Limbo, MT_Veil }) + V {
        { LB_SIZE, 300 }, { LB_DENSITY, 10 }, { LB_DRIFT, 0.6f }, { LB_VOICE, 2 }, { LB_BLEND, 0.45f }, { LB_TONE, 3000 }, { LB_MIX, 0.5f },
        { VE_MODE, 0 }, { VE_MIX, 0.6f } });
    // Mid/Side Feed: the sides haunted, the centre left alone (or the other way round).
    add (everyday, "Wide Ghosts", chain ({ MT_Crypt, MT_Doppelganger }) + V {
        { CR_TYPE, 2 }, { CR_FEED, FM_Side }, { CR_MIX, 0.5f }, { DG_FEED, FM_Side }, { DG_DETUNE, 15 }, { DG_MIX, 0.5f } });
    add (combos, "Centre Crush", chain ({ MT_Wither, MT_Tether }) + V {
        { WI_MODE, 1 }, { WI_DRIVE, 0.45f }, { WI_FEED, FM_Mid }, { WI_MIX, 0.8f }, { TE_WIDTH, 1.3f } });
    // MIDI in: play the haunting.
    add (perf, "Mod Wheel Haunting", chain ({ MT_Apparition, MT_Ectoplasm }) + V {
        { AP_MIX, 0.25f }, { EC_MIX, 0.35f }, { GL_MANIFEST_MODE, 0 } }
        + route (0, MS_ModWheel, GL_MANIFEST, 0.9f));
    add (perf, "Velocity Shroud", chain ({ MT_Shroud, MT_Hollow }) + V {
        { SH_TYPE, 0 }, { SH_CUTOFF, 900 }, { SH_RESO, 0.35f }, { HL_MODE, 1 }, { HL_DECAY, 1.0f }, { HL_MIX, 0.3f } }
        + route (0, MS_Velocity, SH_CUTOFF, 0.55f) + route (1, MS_PitchBend, HL_BRIGHT, 0.5f, true));

    // ---- Added in 1.8 (appended) ----
    // Shade: the frequency shifter, the barber-pole climb, the ring modulator.
    add (ecto, "Endless Stairway", chain ({ MT_Shade, MT_Crypt }) + V {
        { SD_MODE, 0 }, { SD_DIR, 0 }, { SD_SHIFT, 8 }, { SD_FEEDBACK, 0.7f }, { SD_DELAY, 260 }, { SD_TONE, 6000 }, { SD_MIX, 0.4f },
        { CR_TYPE, 2 }, { CR_MIX, 0.2f } });
    add (evp, "Sinking Voices", chain ({ MT_Shade, MT_Echo }) + V {
        { SD_DIR, 1 }, { SD_SHIFT, 12 }, { SD_FEEDBACK, 0.6f }, { SD_DELAY, 180 }, { SD_TONE, 4000 }, { SD_MIX, 0.45f },
        { EO_SYNC, 9 }, { EO_FEEDBACK, 0.2f }, { EO_MIX, 0.1f } });
    add (pg, "Ring of Bells", chain ({ MT_Shade, MT_Grave }) + V {
        { SD_MODE, 1 }, { SD_SHIFT, 440 }, { SD_FEEDBACK, 0.0f }, { SD_SPREAD, 0.3f }, { SD_MIX, 0.35f }, { GV_LOW_GAIN, -3 } });
    add (everyday, "Haunted Detune", chain ({ MT_Shade }) + V {
        { SD_DIR, 2 }, { SD_SHIFT, 1.5f }, { SD_FEEDBACK, 0.0f }, { SD_MIX, 0.3f } });
    // Medium: the vocoder.
    add (evp, "Medium Seance", chain ({ MT_Medium, MT_Crypt }) + V {
        { MD_KEY, 9 }, { MD_SCALE, 1 }, { MD_REGISTER, 1 }, { MD_NOISE, 0.15f }, { MD_MIX, 0.55f }, { CR_TYPE, 2 }, { CR_MIX, 0.25f } });
    add (perf, "Played Medium", chain ({ MT_Medium, MT_Echo }) + V {
        { MD_MODE, 1 }, { MD_BANDS, 2 }, { MD_REACT, 6 }, { MD_NOISE, 0.1f }, { MD_MIX, 0.7f },
        { EO_SYNC, 7 }, { EO_FEEDBACK, 0.25f }, { EO_MIX, 0.12f } });
    add (dp, "Whispering Medium", chain ({ MT_Medium, MT_Shroud }) + V {
        { MD_KEY, 2 }, { MD_SCALE, 5 }, { MD_REGISTER, 0 }, { MD_NOISE, 0.65f }, { MD_FORMANT, -4 }, { MD_MIX, 0.6f },
        { SH_TYPE, 0 }, { SH_CUTOFF, 3500 }, { SH_MIX, 0.6f } });
    add (combos, "Robot Spirit", chain ({ MT_Medium, MT_Shade }) + V {
        { MD_SCALE, 4 }, { MD_REGISTER, 2 }, { MD_BANDS, 0 }, { MD_BRIGHT, 0.75f }, { MD_MIX, 0.6f },
        { SD_MODE, 1 }, { SD_SHIFT, 60 }, { SD_FEEDBACK, 0.0f }, { SD_MIX, 0.2f } });
    // Knocker Tape Stop and Hold.
    add (perf, "Tape Stop Knocks", chain ({ MT_Knocker, MT_Wither }) + V {
        { KN_GRID, 3 }, { KN_DENSITY, 0.3f }, { KN_STOP, 0.6f }, { KN_CHAOS, 0.3f }, { WI_MODE, 0 }, { WI_DRIVE, 0.2f } });
    add (rituals, "Held Breath", chain ({ MT_Knocker, MT_Limbo }) + V {
        { KN_GRID, 1 }, { KN_DENSITY, 0.15f }, { KN_STOP, 0.25f }, { LB_SIZE, 180 }, { LB_DENSITY, 12 }, { LB_MIX, 0.3f } }
        + ritual (6, { 1, 0, 0, 0, 1, 0, 0, 0 })
        + route (0, MS_Ritual, KN_HOLD, 1.0f));
    // Wanderer Sync: the wandering on the beat.
    add (rituals, "Bar-Locked Drift", chain ({ MT_Shroud, MT_Shade }) + V {
        { SH_TYPE, 0 }, { SH_CUTOFF, 1800 }, { SH_RESO, 0.3f }, { SD_DIR, 2 }, { SD_SHIFT, 3 }, { SD_FEEDBACK, 0.3f }, { SD_MIX, 0.3f },
        { W1_SYNC, 5 }, { W2_SYNC, 6 } }
        + route (0, MS_W1, SH_CUTOFF, 0.5f) + route (1, MS_W2, SD_SHIFT, 0.3f));
    add (everyday, "Side Medium", chain ({ MT_Medium, MT_Tether }) + V {
        { MD_FEED, FM_Side }, { MD_SCALE, 2 }, { MD_MIX, 0.5f }, { TE_WIDTH, 1.2f }, { W3_SYNC, 4 } }
        + route (0, MS_W3, MD_FORMANT, 0.3f));

    // ---- Added in 1.9 (appended) ----
    // Ascension: the shimmer reverb.
    add (ecto, "Ascension", chain ({ MT_Ascension }) + V {
        { AS_INTERVAL, 0 }, { AS_SHIMMER, 0.55f }, { AS_DECAY, 4.5f }, { AS_SIZE, 0.7f }, { AS_DARK, 0.3f }, { AS_MIX, 0.35f } });
    add (evp, "Choir Above", chain ({ MT_Banshee, MT_Ascension }) + V {
        { BN_MIX, 0.25f }, { AS_INTERVAL, 1 }, { AS_SHIMMER, 0.45f }, { AS_DECAY, 4.0f }, { AS_DARK, 0.4f }, { AS_MIX, 0.4f } });
    add (dp, "Descent", chain ({ MT_Ascension, MT_Shroud }) + V {
        { AS_INTERVAL, 5 }, { AS_SHIMMER, 0.5f }, { AS_DECAY, 4.0f }, { AS_DARK, 0.55f }, { AS_MIX, 0.4f },
        { SH_TYPE, 0 }, { SH_CUTOFF, 6000 }, { SH_MIX, 1.0f } });
    // Specter: the spectral delay.
    add (ecto, "Prism Echo", chain ({ MT_Specter }) + V {
        { SP_SYNC, 9 }, { SP_TILT, 0.8f }, { SP_FEEDBACK, 0.35f }, { SP_WIDTH, 0.7f }, { SP_MIX, 0.3f } });
    add (pg, "Shattered Glass", chain ({ MT_Specter, MT_Crypt }) + V {
        { SP_SYNC, 0 }, { SP_TIME, 220 }, { SP_TILT, -0.6f }, { SP_SCATTER, 0.8f }, { SP_FEEDBACK, 0.45f }, { SP_BANDS, 2 }, { SP_MIX, 0.35f },
        { CR_TYPE, 1 }, { CR_MIX, 0.15f } });
    add (rituals, "Falling Bands", chain ({ MT_Specter }) + V {
        { SP_SYNC, 6 }, { SP_TILT, -0.9f }, { SP_FEEDBACK, 0.3f }, { SP_MIX, 0.3f } }
        + route (0, MS_Ritual, SP_TILT, 0.8f) + ritual (5, { 0, 1, 0.3f, 0.8f }));
    // Crypt's Spring and Gated.
    add (everyday, "Surf Spring", chain ({ MT_Crypt }) + V {
        { CR_TYPE, 4 }, { CR_DECAY, 2.5f }, { CR_SIZE, 0.5f }, { CR_MOD, 0.4f }, { CR_MIX, 0.3f } });
    add (everyday, "Gated Snare Room", chain ({ MT_Rigor, MT_Crypt }) + V {
        { CR_TYPE, 5 }, { CR_DECAY, 3.0f }, { CR_MIX, 0.3f } });
    add (combos, "Haunted Tank", chain ({ MT_Wither, MT_Crypt, MT_Echo }) + V {
        { WI_MODE, 0 }, { WI_DRIVE, 0.25f }, { CR_TYPE, 4 }, { CR_DECAY, 3.5f }, { CR_MIX, 0.35f },
        { EO_MODE, 1 }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.3f }, { EO_MIX, 0.15f } });
    // Medium's Key voice, Shade on the beat, Ritual slides.
    add (keyed, "Sidechain Medium", chain ({ MT_Medium, MT_Crypt }) + V {
        { MD_CARRIER, 1 }, { MD_BANDS, 2 }, { MD_NOISE, 0.12f }, { MD_MIX, 0.6f }, { CR_TYPE, 1 }, { CR_MIX, 0.2f } });
    add (rituals, "Stairway on the Beat", chain ({ MT_Shade }) + V {
        { SD_SYNC, 6 }, { SD_SHIFT, 30 }, { SD_FEEDBACK, 0.6f }, { SD_TONE, 6000 }, { SD_MIX, 0.4f } });
    add (rituals, "Sliding Ritual", chain ({ MT_Shroud, MT_Echo }) + V {
        { SH_TYPE, 0 }, { SH_CUTOFF, 1500 }, { SH_RESO, 0.4f }, { SH_MIX, 1.0f }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.25f }, { EO_MIX, 0.15f },
        { RT_SLIDES, (float) 0x2222 }, { RT_SLIDE, 0.6f } }
        + ritual (4, { 0.1f, 0.9f, 0.3f, 0.6f, 0.0f, 1.0f, 0.4f, 0.7f, 0.2f, 0.8f, 0.1f, 0.5f, 0.3f, 1.0f, 0.2f, 0.6f })
        + route (0, MS_Ritual, SH_CUTOFF, 0.6f));

    // ---- Added in 1.10 (appended) ----
    // Vortex: the rotary speaker.
    add (everyday, "Rotary Cabinet", chain ({ MT_Vortex }) + V {
        { VX_SPEED, 0 }, { VX_DRIVE, 0.25f }, { VX_SPREAD, 0.7f } });
    add (combos, "Haunted Leslie", chain ({ MT_Wither, MT_Vortex, MT_Crypt }) + V {
        { WI_MODE, 1 }, { WI_DRIVE, 0.3f }, { VX_SPEED, 1 }, { VX_DRIVE, 0.4f }, { VX_INERTIA, 0.7f }, { CR_TYPE, 3 }, { CR_MIX, 0.2f } });
    add (perf, "Slow Spin Lift", chain ({ MT_Vortex, MT_Echo }) + V {
        { VX_SPEED, 1 }, { VX_INERTIA, 1.0f }, { VX_BALANCE, -0.4f }, { VX_DOPPLER, 0.8f }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.25f }, { EO_MIX, 0.12f } });
    add (ecto, "Spinning Spirits", chain ({ MT_Vortex, MT_Ascension }) + V {
        { VX_SPEED, 0 }, { VX_SPREAD, 1.0f }, { AS_INTERVAL, 1 }, { AS_SHIMMER, 0.45f }, { AS_DECAY, 4.0f }, { AS_MIX, 0.35f } });
    add (evp, "Rotary Choir", chain ({ MT_Medium, MT_Vortex }) + V {
        { MD_SCALE, 1 }, { MD_NOISE, 0.15f }, { MD_MIX, 0.55f }, { VX_SPEED, 1 }, { VX_MIX, 0.8f } });
    add (everyday, "Radio Leslie", chain ({ MT_Veil, MT_Vortex }) + V {
        { VE_MODE, 3 }, { VE_MIX, 0.6f }, { VX_SPEED, 0 }, { VX_BALANCE, 0.3f }, { VX_MIX, 0.9f } });
    // Relic: records and tapes, aged.
    add (everyday, "Dusty 45", chain ({ MT_Relic }) + V {
        { RL_MEDIUM, 0 }, { RL_AGE, 0.5f }, { RL_CRACKLE, 0.5f }, { RL_HISS, 0.2f }, { RL_WOW, 0.25f }, { RL_TONE, 0.6f } });
    add (combos, "Cassette Ghost", chain ({ MT_Relic, MT_Echo }) + V {
        { RL_MEDIUM, 1 }, { RL_AGE, 0.6f }, { RL_HISS, 0.4f }, { RL_WOW, 0.5f }, { RL_FLUTTER, 0.4f }, { RL_WEAR, 0.5f }, { RL_TONE, 0.5f },
        { EO_MODE, 1 }, { EO_SYNC, 7 }, { EO_FEEDBACK, 0.3f }, { EO_MIX, 0.18f } });
    add (evp, "Wax Phantom", chain ({ MT_Relic, MT_Crypt }) + V {
        { RL_MEDIUM, 2 }, { RL_AGE, 0.7f }, { RL_CRACKLE, 0.6f }, { RL_WOW, 0.4f }, { RL_TONE, 0.5f }, { CR_TYPE, 0 }, { CR_MIX, 0.2f } });
    add (dp, "Attic Find", chain ({ MT_Relic, MT_Shroud, MT_Crypt }) + V {
        { RL_MEDIUM, 0 }, { RL_AGE, 0.9f }, { RL_CRACKLE, 0.7f }, { RL_WOW, 0.4f }, { RL_TONE, 0.4f }, { RL_WEAR, 0.4f },
        { SH_TYPE, 0 }, { SH_CUTOFF, 5000 }, { SH_MIX, 1.0f }, { CR_TYPE, 2 }, { CR_MIX, 0.2f } });
    add (pg, "Broken Jukebox", chain ({ MT_Relic, MT_Knocker }) + V {
        { RL_MEDIUM, 0 }, { RL_AGE, 0.7f }, { RL_CRACKLE, 0.8f }, { RL_WOW, 0.6f }, { KN_GRID, 2 }, { KN_DENSITY, 0.25f }, { KN_STOP, 0.4f } });
    add (rituals, "Warped Tape", chain ({ MT_Relic }) + V {
        { RL_MEDIUM, 1 }, { RL_AGE, 0.6f }, { RL_WOW, 0.2f }, { RL_FLUTTER, 0.3f }, { RL_HISS, 0.3f }, { RL_TONE, 0.55f } }
        + route (0, MS_Ritual, RL_WOW, 0.8f) + ritual (6, { 0.0f, 0.0f, 1.0f, 0.3f }));

    // Output trims so presets land within a couple of dB of the input
    // (measured with the test runner's reference material).
    const std::pair<const char*, float> trims[] = {
        { "Spirit Box Scanner", 4.5f }, { "Lost Transmission", 11.0f }, { "Fading Memory", 4.5f },
        { "Planchette Dance", 3.5f }, { "Footsteps in the Hallway", 5.5f }, { "Sleep Paralysis", 5.5f },
        { "Underwater Chorus", 4.5f }, { "Broken Radio", 10.5f }, { "Through the Wall", 8.0f },
        { "Riser Possession", -1.5f }, { "Phantom Flange", -2.0f }, { "White Lady Hollow", -5.0f },
        { "Manifestation", -2.5f },
        // 1.3
        { "Gliding Seance", -2.0f }, { "Banshee Choir", 2.0f }, { "Whispering Walls", 8.0f }, { "Banshee Wail", 1.0f },
        { "Demon Throat", 1.5f }, { "Punch Drums", -2.5f }, { "Tight Room", 1.0f }, { "Long Tails", -1.5f },
        { "Rigor Mortis", -5.0f },
        // 1.4
        { "Coffin Crush", 1.0f }, { "Vocal Polish", 1.0f }, { "Telephone From Beyond", 5.0f }, { "Broken Ritual", 10.5f },
        { "Choir in a Box", 2.5f }, { "Dusty Breaks", 0.5f }, { "Grave Robber", 0.5f },
        // 1.5
        { "Rising Dead", 1.5f }, { "Reverse Swell", 0.5f }, { "Someone Behind You", 2.5f }, { "Grit in the Middle", -1.5f },
        { "Painted Mist", 2.5f }, { "Stutter Swell", 2.0f },
        // 1.6
        { "Tuned Drums", -2.5f }, { "Sweeping Mist", 4.0f }, { "Ritual Spectrum", 3.0f }, { "Hollow Body", -1.0f },
        { "Played Resonance", -1.0f }, { "Grave Resonance", -1.0f }, { "Band Possession", -1.0f },
        // 1.7
        { "Octave Fog", 3.5f }, { "Purgatory Choir", 1.5f }, { "Velocity Shroud", -1.0f },
        // 1.8
        { "Whispering Medium", 4.0f }, { "Robot Spirit", -1.0f },
        // 1.9
        { "Gated Snare Room", -2.0f },
        // 1.10
        { "Radio Leslie", 5.0f }, { "Attic Find", 1.0f }, { "Slow Spin Lift", 1.0f },
    };
    for (auto& [name, db] : trims)
        for (auto& preset : p)
            if (preset.name == name) preset.values.push_back ({ GL_OUTPUT, db });
    return p;
}
} // namespace

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> list = build();
    return list;
}

juce::StringArray presetCategories()
{
    juce::StringArray cats;
    for (auto& p : factoryPresets()) cats.addIfNotAlreadyThere (p.category);
    return cats;
}

void setParam (juce::AudioProcessorValueTreeState& state, int pid, float plainValue)
{
    if (auto* p = state.getParameter (spec (pid).id))
    {
        const float norm = p->convertTo0to1 (plainValue);
        p->beginChangeGesture();
        p->setValueNotifyingHost (norm);
        p->endChangeGesture();
    }
}

void applyPreset (juce::AudioProcessorValueTreeState& state, const FactoryPreset& preset)
{
    for (int i = 0; i < NUM_PARAMS; ++i)
    {
        if (i == GL_BPM) continue; // the standalone tempo is a setting, not part of the sound
        if (auto* p = state.getParameter (spec (i).id))
            if (std::abs (p->getValue() - p->getDefaultValue()) > 1.0e-6f)
                p->setValueNotifyingHost (p->getDefaultValue());
    }
    for (auto& [pid, value] : preset.values)
        setParam (state, pid, value);
}

juce::File userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("LowKei Audio").getChildFile ("Ghost").getChildFile ("Presets");
}
// ---- 1.8: preset tags --------------------------------------------------------------------
juce::StringArray allPresetTags()
{
    return { "Dark", "Bright", "Wide", "Rhythmic", "Ambient", "Vocal", "Lo-Fi", "Metallic", "Tuned", "Subtle", "Extreme" };
}

juce::StringArray presetTagsFor (const std::vector<float>& v)
{
    // From what the sound does: its modules and a few of their settings. Rules, not a
    // hand list, so a user preset gets tags the same way.
    if ((int) v.size() < NUM_PARAMS) return {};
    const auto at = [&v] (int pid) { return v[(size_t) pid]; };
    std::array<bool, MT_Count> has {};
    int modules = 0;
    for (int s = 0; s < kNumSlots; ++s)
    {
        const int t = (int) std::lround (at (slotTypePid (s)));
        if (t > MT_None && t < MT_Count && at (slotBypassPid (s)) < 0.5f && ! has[(size_t) t]) { has[(size_t) t] = true; ++modules; }
    }
    const auto mixOf = [&] (int type)
    {
        for (int pid : paramsForModule (type))
            if (juce::String (spec (pid).id).endsWith ("_mix")) return at (pid);
        return 1.0f;
    };
    bool sideFeed = false, ritualRoute = false;
    for (int s = 0; s < kNumSlots; ++s)
    {
        const int t = (int) std::lround (at (slotTypePid (s)));
        if (t > MT_None && t < MT_Count)
            for (int pid : paramsForModule (t))
                if (juce::String (spec (pid).id).endsWith ("_feed") && (int) std::lround (at (pid)) == FM_Side) sideFeed = true;
    }
    for (int r = 0; r < kNumRoutes; ++r)
    {
        const int src = (int) std::lround (at (routePid (r, 0)));
        const bool beatSource = src == MS_Ritual || src == MS_Ritual2
                             || (src >= MS_W1 && src <= MS_W4 && (int) std::lround (at (wandererSyncPid (src - MS_W1))) > 0);   // a Wanderer on the beat
        ritualRoute |= beatSource && std::abs (at (routePid (r, 2))) > 0.05f && (int) std::lround (at (routePid (r, 1))) > 0;
    }
    const float tilt = at (GL_TILT);
    juce::StringArray tags;
    const bool dark = (has[MT_Shroud] && (int) at (SH_TYPE) == 0 && at (SH_CUTOFF) < 2500.0f && mixOf (MT_Shroud) >= 0.5f)
                   || (has[MT_Veil] && (int) at (VE_MODE) != 3) || tilt < -1.5f
                   || (has[MT_Limbo] && (at (LB_TONE) < 4000.0f || (int) at (LB_VOICE) == 2))
                   || (has[MT_Grave] && at (GV_HIGH_GAIN) < -4.0f);
    const bool bright = tilt > 1.5f || (has[MT_Shroud] && (int) at (SH_TYPE) == 1) || (has[MT_Grave] && at (GV_HIGH_GAIN) > 3.0f)
                     || (has[MT_Ascension] && (int) at (AS_INTERVAL) != 5 && at (AS_DARK) < 0.3f && at (AS_SHIMMER) >= 0.4f)
                     || (has[MT_Limbo] && (int) at (LB_VOICE) == 1 && at (LB_BLEND) >= 0.4f);
    if (dark && ! bright) tags.add ("Dark");
    if (bright && ! dark) tags.add ("Bright");
    if (has[MT_Haze] || has[MT_Doppelganger] || has[MT_Phantasm] || sideFeed || (has[MT_Tether] && at (TE_WIDTH) >= 1.2f)
        || (has[MT_Limbo] && at (LB_SPREAD) >= 0.7f && mixOf (MT_Limbo) >= 0.4f) || (has[MT_Shade] && (int) at (SD_DIR) == 2)
        || (has[MT_Specter] && at (SP_WIDTH) >= 0.6f && mixOf (MT_Specter) >= 0.25f)
        || (has[MT_Vortex] && at (VX_SPREAD) >= 0.6f && mixOf (MT_Vortex) >= 0.4f))
        tags.add ("Wide");
    if (has[MT_Knocker] || has[MT_Pulse] || (has[MT_Breath] && (int) at (BR_SOURCE) == 0) || (has[MT_Wraith] && (int) at (WR_TRIGGER) == 0) || ritualRoute
        || (has[MT_Crypt] && (int) at (CR_TYPE) == 5 && mixOf (MT_Crypt) >= 0.2f) || (has[MT_Shade] && (int) at (SD_SYNC) > 0))
        tags.add ("Rhythmic");
    if (has[MT_Ectoplasm] || has[MT_Limbo] || has[MT_Wraith] || has[MT_Revenant]
        || (has[MT_Crypt] && ((int) at (CR_TYPE) == 2 || (int) at (CR_TYPE) == 3) && mixOf (MT_Crypt) >= 0.2f) || (has[MT_Shade] && at (SD_FEEDBACK) >= 0.6f)
        || has[MT_Ascension] || (has[MT_Specter] && at (SP_FEEDBACK) >= 0.55f))
        tags.add ("Ambient");
    if (has[MT_Banshee] || has[MT_Medium] || has[MT_Doppelganger] || (has[MT_Apparition] && at (AP_FORMANT) >= 0.5f)) tags.add ("Vocal");
    if (has[MT_Poltergeist] || (has[MT_Wither] && ((int) at (WI_MODE) == 3 || ((int) at (WI_MODE) == 0 && at (WI_DRIVE) >= 0.3f)))
        || (has[MT_Veil] && (int) at (VE_MODE) == 3) || (has[MT_Crypt] && (int) at (CR_TYPE) == 4 && mixOf (MT_Crypt) >= 0.2f) || (has[MT_Relic] && mixOf (MT_Relic) >= 0.3f))
        tags.add ("Lo-Fi");
    if (has[MT_Shade] || (has[MT_Wither] && (int) at (WI_MODE) == 2) || (has[MT_Hollow] && at (HL_BRIGHT) >= 0.7f)) tags.add ("Metallic");
    if (has[MT_Hollow] || has[MT_Medium] || has[MT_Apparition] || (has[MT_Ascension] && at (AS_SHIMMER) >= 0.3f)) tags.add ("Tuned");
    const bool extreme = (has[MT_Knocker] && at (KN_DENSITY) >= 0.6f) || (has[MT_Wither] && at (WI_DRIVE) >= 0.6f)
                      || (has[MT_Poltergeist] && mixOf (MT_Poltergeist) >= 0.6f) || (has[MT_Shade] && at (SD_FEEDBACK) >= 0.75f) || (has[MT_Ascension] && at (AS_SHIMMER) >= 0.8f) || modules >= 4;
    if (extreme) tags.add ("Extreme");
    bool gentle = modules > 0 && modules <= 2 && ! extreme;
    for (int t = 1; t < MT_Count && gentle; ++t) if (has[(size_t) t] && mixOf (t) > 0.3f) gentle = false;
    if (gentle) tags.add ("Subtle");
    if (tags.isEmpty()) tags.add (modules <= 2 ? "Subtle" : "Extreme");   // every preset has one
    return tags;
}

juce::StringArray presetTags (const FactoryPreset& preset)
{
    std::vector<float> v ((size_t) NUM_PARAMS);
    for (int i = 0; i < NUM_PARAMS; ++i) v[(size_t) i] = spec (i).def;
    for (auto& [pid, value] : preset.values) v[(size_t) pid] = value;
    return presetTagsFor (v);
}
} // namespace ghost

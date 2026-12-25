#include "ParamBank.h"
#include "../dsp/DspUtils.h"

namespace ghost
{
void ParamBank::attach (juce::AudioProcessorValueTreeState& state)
{
    for (int i = 0; i < NUM_PARAMS; ++i)
    {
        raw[(size_t) i] = state.getRawParameterValue (spec (i).id);
        jassert (raw[(size_t) i] != nullptr);
        ranges[(size_t) i] = rangeFor (i);
    }
    setupManifestTargets();
    snapToBase();
}

void ParamBank::attach (std::atomic<float>* values)
{
    for (int i = 0; i < NUM_PARAMS; ++i)
    {
        raw[(size_t) i] = &values[i];
        ranges[(size_t) i] = rangeFor (i);
    }
    setupManifestTargets();
    snapToBase();
}

void ParamBank::setupManifestTargets()
{
    manifestTarget.fill (-1.0f);
    manifestRelative.fill (false);

    // Absolute targets: where each parameter goes at Manifest = 100%.
    auto abs = [this] (int pid, float plainTarget)
    { manifestTarget[(size_t) pid] = ranges[(size_t) pid].convertTo0to1 (plainTarget); };
    // Relative targets: offset from the current value (e.g. "an octave lower").
    auto rel = [this] (int pid, float plainOffset)
    { manifestTarget[(size_t) pid] = 0.0f; manifestRelative[(size_t) pid] = true; manifestRelAmount[(size_t) pid] = plainOffset; };

    abs (EO_FEEDBACK, 0.92f);   // feedback climbs toward runaway
    abs (AP_FEEDBACK, 0.8f);
    rel (AP_PITCH, -12.0f);     // shadow drops another octave
    abs (AP_DENSITY, 40.0f);
    abs (AP_SPREAD, 0.5f);
    abs (TE_WIDTH, 2.0f);       // stereo field to 200%
    abs (EC_DECAY, 1.0f);       // spectral blur to infinite decay
    abs (EC_SMEAR, 0.9f);
    abs (PH_DEPTH, 1.0f);
    abs (PH_FEEDBACK, 0.85f);
    abs (CR_DECAY, 12.0f);
    abs (HZ_DEPTH, 0.9f);
    abs (PG_CHAOS, 1.0f);
    abs (VE_WOBBLE, 0.8f);
    abs (KN_DENSITY, 0.9f);     // 1.7: Knocker knocks on nearly every slice, wildly
    abs (KN_CHAOS, 1.0f);
    abs (LB_DRIFT, 0.9f);       // 1.7: Limbo's cloud drifts and splits into voices
    abs (LB_BLEND, 0.7f);
    abs (SD_FEEDBACK, 0.85f);   // 1.8: Shade's echoes climb further
    abs (MD_NOISE, 0.55f);      // 1.8: Medium whispers
    abs (KN_STOP, 0.4f);        // 1.8: Knocker stops the tape more often
    abs (AS_SHIMMER, 0.85f);    // 1.9: Ascension climbs higher
    abs (SP_FEEDBACK, 0.75f);   // 1.9: Specter repeats longer
}

void ParamBank::snapToBase() noexcept
{
    for (int i = 0; i < NUM_PARAMS; ++i)
    {
        plain[(size_t) i] = base (i);
        norm[(size_t) i] = ranges[(size_t) i].convertTo0to1 (plain[(size_t) i]);
    }
    manifestSmoothed = norm[GL_MANIFEST];
}

void ParamBank::evaluate (float* sources, const OuijaCorners& corners, bool possessHeld, float chunkSeconds) noexcept
{
    // Self-referencing sources use the previous chunk's values (no feedback cycle).
    sources[MS_Manifest] = manifestSmoothed;
    sources[MS_OuijaX] = ouijaEffX;
    sources[MS_OuijaY] = ouijaEffY;

    // 1. Mod-matrix offsets (normalised units).
    offsets.fill (0.0f);
    const auto& dests = modDestinations();
    for (int r = 0; r < kNumRoutes; ++r)
    {
        const int src = (int) std::lround (base (routePid (r, 0)));
        const int dstIdx = (int) std::lround (base (routePid (r, 1)));
        const float amt = base (routePid (r, 2));
        if (src <= MS_None || src >= MS_Count || dstIdx <= 0 || dstIdx >= (int) dests.size() || std::abs (amt) < 1.0e-6f)
            continue;
        const float s = sources[src];
        const bool bipolar = base (routePid (r, 3)) >= 0.5f;
        offsets[(size_t) dests[(size_t) dstIdx]] += amt * (bipolar ? (s * 2.0f - 1.0f) : s);
    }

    // 2. Planchette position (Spirit Mode lets Wanderers 1 and 2 move it).
    const bool ouijaOn = base (GL_OUIJA_ON) >= 0.5f;
    if (base (GL_OUIJA_SPIRIT) >= 0.5f)
    {
        ouijaEffX = dsp::clamp01 (sources[MS_W1] + offsets[GL_OUIJA_X]);
        ouijaEffY = dsp::clamp01 (sources[MS_W2] + offsets[GL_OUIJA_Y]);
    }
    else
    {
        ouijaEffX = dsp::clamp01 (baseNorm (GL_OUIJA_X) + offsets[GL_OUIJA_X]);
        ouijaEffY = dsp::clamp01 (baseNorm (GL_OUIJA_Y) + offsets[GL_OUIJA_Y]);
    }
    // Bilinear corner weights: A top-left, B top-right, C bottom-left, D bottom-right.
    const float wx = ouijaEffX, wy = ouijaEffY;
    const float w[4] = { (1 - wx) * (1 - wy), wx * (1 - wy), (1 - wx) * wy, wx * wy };
    bool anyCorner = false;
    for (auto& v : corners.valid) anyCorner |= v.load (std::memory_order_relaxed);
    const bool morph = ouijaOn && anyCorner;

    // 3. Manifest, with Possess Throw forcing it to 100%. Smoothed so the throw
    //    swells in (~30 ms) and snaps back cleanly (~80 ms).
    const float manifestTargetVal = possessHeld ? 1.0f : dsp::clamp01 (baseNorm (GL_MANIFEST) + offsets[GL_MANIFEST]);
    const float tc = manifestTargetVal > manifestSmoothed ? 0.03f : 0.08f;
    manifestSmoothed += (manifestTargetVal - manifestSmoothed) * (1.0f - std::exp (-chunkSeconds / tc));
    const float m = manifestSmoothed;
    // Manifest Mode (1.2): Classic drives the fixed targets below; Routes Only leaves
    // Manifest to whatever the mod matrix routes it to (the Manifest source still moves).
    const bool classicManifest = (int) std::lround (base (GL_MANIFEST_MODE)) == 0;

    // 4. Resolve every parameter.
    for (int i = 0; i < NUM_PARAMS; ++i)
    {
        const auto idx = (size_t) i;
        if (! isModDestination (i))
        {
            plain[idx] = base (i);
            norm[idx] = ranges[idx].convertTo0to1 (plain[idx]);
            continue;
        }
        float n = baseNorm (i);
        if (morph && isMorphable (i))
        {
            float v = 0;
            for (int c = 0; c < 4; ++c)
                v += w[c] * (corners.valid[(size_t) c].load (std::memory_order_relaxed)
                                 ? corners.values[(size_t) c][idx].load (std::memory_order_relaxed) : n);
            n = v;
        }
        if (m > 0.0001f && manifestTarget[idx] >= 0.0f && classicManifest)
        {
            float target = manifestTarget[idx];
            if (manifestRelative[idx])
            {
                const auto& rg = ranges[idx];
                target = rg.convertTo0to1 (juce::jlimit (rg.start, rg.end, rg.convertFrom0to1 (n) + manifestRelAmount[idx]));
            }
            n += (target - n) * m;
        }
        if (i == GL_MANIFEST)       n = m;
        else if (i == GL_OUIJA_X)   n = ouijaEffX;
        else if (i == GL_OUIJA_Y)   n = ouijaEffY;
        else                        n += offsets[idx];

        n = dsp::clamp01 (n);
        norm[idx] = n;
        plain[idx] = ranges[idx].convertFrom0to1 (n);
    }
}
} // namespace ghost

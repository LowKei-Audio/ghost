#include "Engine.h"
#include "../dsp/modules/Apparition.h"
#include "../dsp/modules/Phantasm.h"
#include "../dsp/modules/Poltergeist.h"
#include "../dsp/modules/Veil.h"
#include "../dsp/modules/Shroud.h"
#include "../dsp/modules/Echo.h"
#include "../dsp/modules/Crypt.h"
#include "../dsp/modules/Haze.h"
#include "../dsp/modules/Wither.h"
#include "../dsp/modules/Pulse.h"
#include "../dsp/modules/Breath.h"
#include "../dsp/modules/Tether.h"

namespace ghost
{
Engine::Engine()
{
    // One instance per module type: a module can sit in at most one slot.
    modules[MT_Ectoplasm]   = std::make_unique<Ectoplasm>();
    modules[MT_Apparition]  = std::make_unique<Apparition>();
    modules[MT_Phantasm]    = std::make_unique<Phantasm>();
    modules[MT_Poltergeist] = std::make_unique<Poltergeist>();
    modules[MT_Veil]        = std::make_unique<Veil>();
    modules[MT_Shroud]      = std::make_unique<Shroud>();
    modules[MT_Echo]        = std::make_unique<Echo>();
    modules[MT_Crypt]       = std::make_unique<Crypt>();
    modules[MT_Haze]        = std::make_unique<Haze>();
    modules[MT_Wither]      = std::make_unique<Wither>();
    modules[MT_Pulse]       = std::make_unique<Pulse>();
    modules[MT_Breath]      = std::make_unique<Breath>();
    modules[MT_Tether]      = std::make_unique<Tether>();

    // Each module's Feed parameter (Full / Transients / Sustain).
    for (int t = 1; t < MT_Count; ++t)
        for (int pid : paramsForModule (t))
            if (juce::String (spec (pid).id).endsWith ("_feed"))
                feedPid[(size_t) t] = pid;
}

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    for (int t = 1; t < MT_Count; ++t)
        modules[(size_t) t]->prepare (sr, kChunk);
    grabEcto.prepare (sr, kChunk);
    modSystem.prepare (sr);
    specialFx.prepare (sr);
    for (int c = 0; c < 2; ++c)
    {
        dryDelay[c].allocate (2100);
        parInDelay[c].allocate (2100);
        parAccDelay[c].allocate (2100);
        for (auto& s : splitDelay) s[(size_t) c].allocate (2100);
    }
    anFft = std::make_unique<juce::dsp::FFT> (9);
    reset();
}

void Engine::reset()
{
    for (int t = 1; t < MT_Count; ++t)
        modules[(size_t) t]->reset();
    grabEcto.reset();
    modSystem.reset();
    specialFx.reset();
    for (int c = 0; c < 2; ++c)
    {
        dryDelay[c].clear(); parInDelay[c].clear(); parAccDelay[c].clear();
        for (auto& s : splitDelay) s[(size_t) c].clear();
        roomLp[c].reset(); tiltLow[c].reset(); tiltHigh[c].reset();
    }
    roomGainL.primed = roomGainR.primed = roomWidth.primed = wetAmount.primed = outGain.primed = false;
    slotEnv.fill (0);
    limEnv = 0;
    lastTilt = 1000.0f;
    first = true;
    hostWasPlaying = false;
    timeline = lastHostPos = 0;
    anchoredBpm = -1.0;
    pendingDiscontinuity = true;
    fifoFill = 0;
    bank.snapToBase();
    chainLatency = computeLatency();
}

int Engine::computeLatency() const noexcept
{
    for (int s = 0; s < kNumSlots; ++s)
        if ((int) std::lround (bank.base (slotTypePid (s))) == MT_Ectoplasm)
            return Ectoplasm::frameSizeFor ((int) std::lround (bank.base (EC_QUALITY)));
    return 0;
}

void Engine::process (float* L, float* R, int n, const TransportInfo& tr) noexcept
{
    bpm = juce::jlimit (20.0, 400.0, tr.hasBpm && tr.bpm > 0 ? tr.bpm : (double) bank.base (GL_BPM));

    // Timeline: Ghost's own continuous clock, re-synced to the host only on a real
    // event. Small or odd position reports (jitter, a frozen or slow-updating
    // position, a sample-rate mismatch, a flickering play flag) are absorbed.
    const bool hostPlaying = tr.playing && tr.hasSamplePos;
    bool discontinuity = first;
    if (hostPlaying)
    {
        const int64_t hostPos = tr.samplePos;
        if (! hostWasPlaying)
        {
            // Playback started: anchor to the host (so a bounce from here repeats
            // exactly), unless it simply continues where our clock already is.
            if (first || std::abs (hostPos - timeline) > (int64_t) n)
            {
                timeline = hostPos;
                discontinuity = true;
            }
        }
        else
        {
            // While playing, only a step that cannot be normal progress is a jump:
            // backwards by more than a block (a loop or seek back), or forwards by
            // more than one block plus 50 ms (a seek forward).
            const int64_t step = hostPos - lastHostPos;
            const int64_t block = std::max<int64_t> (n, lastBlock);
            const int64_t forwardSlack = block + std::max<int64_t> (block, (int64_t) (sr * 0.05));
            if (step < -block || step > forwardSlack)
            {
                timeline = hostPos;
                discontinuity = true;
            }
        }
        lastHostPos = hostPos;
    }
    hostWasPlaying = hostPlaying;
    const int64_t pos = timeline;

    // Beat time as a pure function of the timeline sample (anchored to the host's
    // musical position only on a seek or tempo change), so it is identical
    // however the host slices its blocks.
    const double beatsPerSample = bpm / 60.0 / sr;
    if (discontinuity || std::abs (bpm - anchoredBpm) > 1.0e-9)
    {
        beatOffset = (tr.playing && tr.hasPpq ? tr.ppq : (double) pos * beatsPerSample) - (double) pos * beatsPerSample;
        anchoredBpm = bpm;
    }
    first = false;

    if (discontinuity)
    {
        // Re-align the FIFO to the grid of the new position (real jumps only).
        fifoFill = (int) (((pos % kChunk) + kChunk) % kChunk);
        std::fill (std::begin (fifoInL), std::end (fifoInL), 0.0f);
        std::fill (std::begin (fifoInR), std::end (fifoInR), 0.0f);
        std::fill (std::begin (fifoOutL), std::end (fifoOutL), 0.0f);
        std::fill (std::begin (fifoOutR), std::end (fifoOutR), 0.0f);
        pendingDiscontinuity = true;
    }

    chainLatency = computeLatency();
    peakIn = peakOut = peakWet = 0;
    grMin = 1.0f;

    for (int i = 0; i < n; ++i)
    {
        fifoInL[fifoFill] = L[i]; fifoInR[fifoFill] = R[i];
        L[i] = fifoOutL[fifoFill]; R[i] = fifoOutR[fifoFill];
        if (++fifoFill == kChunk)
        {
            fifoFill = 0;
            const int64_t chunkStart = pos + i - (kChunk - 1);
            std::copy (std::begin (fifoInL), std::end (fifoInL), fifoOutL);
            std::copy (std::begin (fifoInR), std::end (fifoInR), fifoOutR);
            processChunk (fifoOutL, fifoOutR, kChunk, chunkStart,
                          beatOffset + (double) chunkStart * beatsPerSample, pendingDiscontinuity);
            pendingDiscontinuity = false;
        }
    }
    timeline += n;
    lastBlock = n;

    // Publish telemetry.
    GuiFeed::put (feed.inLevel, peakIn);
    GuiFeed::put (feed.outLevel, peakOut);
    GuiFeed::put (feed.wetLevel, peakWet);
    GuiFeed::put (feed.gainReduction, 1.0f - grMin);
    GuiFeed::put (feed.silence, modSystem.silence());
    GuiFeed::put (feed.evp, sources[MS_EVP]);
    GuiFeed::put (feed.spectral, sources[MS_Spectral]);
    GuiFeed::put (feed.transientPulse, sources[MS_Transient]);
    GuiFeed::put (feed.manifest, bank.manifestAmount());
    GuiFeed::put (feed.ouijaX, bank.ouijaX());
    GuiFeed::put (feed.ouijaY, bank.ouijaY());
    feed.hits.store (modSystem.hitCount(), std::memory_order_relaxed);
    feed.latency.store (latency(), std::memory_order_relaxed);
    feed.ectoFrozen.store (bank.getBool (EC_FREEZE), std::memory_order_relaxed);
    feed.grabActive.store (grabEcto.grabActive(), std::memory_order_relaxed);
    for (int s = 0; s < kNumSlots; ++s) GuiFeed::put (feed.slotLevel[(size_t) s], dsp::levelTo01 (slotEnv[(size_t) s]));
    for (int w = 0; w < kNumWanderers; ++w) GuiFeed::put (feed.wander[(size_t) w], sources[(size_t) (MS_W1 + w)]);
    for (int i = 0; i < NUM_PARAMS; ++i) GuiFeed::put (feed.effNorm[(size_t) i], bank.getNorm (i));
}

void Engine::runSlot (int slot, int type, float* l, float* r, int n, const ProcessContext& ctx, const float* transient) noexcept
{
    auto& m = *modules[(size_t) type];
    if (bank.getBool (slotBypassPid (slot)))
    {
        m.processBypassed (l, r, n, ctx);
        return;
    }
    const int feedMode = bank.getInt (feedPid[(size_t) type]);
    if (feedMode == 0)
    {
        m.process (l, r, n, ctx);
        return;
    }
    // Feed split: the module only receives the transient (or sustain) part of
    // the signal; the rest passes around it (delayed to match its latency).
    float restL[kChunk], restR[kChunk];
    for (int i = 0; i < n; ++i)
    {
        const float g = feedMode == 1 ? transient[i] : 1.0f - transient[i];
        restL[i] = l[i] * (1.0f - g); restR[i] = r[i] * (1.0f - g);
        l[i] *= g; r[i] *= g;
    }
    m.process (l, r, n, ctx);
    const int lat = m.latencySamples();
    auto& sd = splitDelay[(size_t) slot];
    for (int i = 0; i < n; ++i)
    {
        sd[0].push (restL[i]); sd[1].push (restR[i]);
        l[i] += lat > 0 ? sd[0].at (lat + 1) : restL[i];
        r[i] += lat > 0 ? sd[1].at (lat + 1) : restR[i];
    }
}

void Engine::processChunk (float* L, float* R, int n, int64_t pos, double beat, bool discontinuity) noexcept
{
    const auto seed = (uint32_t) std::lround (bank.base (GL_SEED));
    float dryL[kChunk], dryR[kChunk], transient[kChunk];
    std::copy (L, L + n, dryL);
    std::copy (R, R + n, dryR);
    for (int i = 0; i < n; ++i) peakIn = std::max (peakIn, std::max (std::abs (L[i]), std::abs (R[i])));

    // 1. Modulation sources from the dry input, then effective parameters.
    modSystem.analyse (dryL, dryR, n, bank, pos, discontinuity, seed, sources.data(), transient);
    for (int s = 0; s < kNumSlots; ++s)
        sources[(size_t) (MS_Slot1 + s)] = dsp::levelTo01 (slotEnv[(size_t) s]);
    const auto held = [this] (int pid, int pad) { return bank.base (pid) >= 0.5f || midiPads[(size_t) pad].load (std::memory_order_relaxed); };
    bank.evaluate (sources.data(), corners, held (FX_POSSESS, PadPossess), (float) n / (float) sr);

    ProcessContext ctx;
    ctx.p = &bank;
    ctx.sampleRate = sr;
    ctx.bpm = bpm;
    ctx.beatPos = beat;
    ctx.samplePos = pos;
    ctx.discontinuity = discontinuity;
    ctx.seed = seed;
    ctx.silence = modSystem.silence();
    ctx.transient = transient;
    ctx.grains = &feed.grains;

    // 2. Slot chain.
    int types[kNumSlots];
    bool seen[MT_Count] {};
    for (int s = 0; s < kNumSlots; ++s)
    {
        int t = bank.getInt (slotTypePid (s));
        if (t <= MT_None || t >= MT_Count || seen[t]) t = MT_None; // a module runs once
        else seen[t] = true;
        types[s] = t;
    }
    const int lat = chainLatency;

    if (bank.getInt (GL_ROUTING) == 0) // Seance: serial
    {
        for (int s = 0; s < kNumSlots; ++s)
        {
            if (types[s] == MT_None) continue;
            float before[kChunk * 2];
            std::copy (L, L + n, before);
            std::copy (R, R + n, before + kChunk);
            runSlot (s, types[s], L, R, n, ctx, transient);
            float pk = 0;
            for (int i = 0; i < n; ++i)
                pk = std::max (pk, std::max (std::abs (L[i] - before[i]), std::abs (R[i] - before[kChunk + i])));
            slotEnv[(size_t) s] = std::max (pk, slotEnv[(size_t) s] * 0.97f);
        }
    }
    else // Parallel: every slot hears the same input; their differences are summed
    {
        float inL[kChunk], inR[kChunk], accL[kChunk] {}, accR[kChunk] {}, latL[kChunk] {}, latR[kChunk] {};
        float inDL[kChunk], inDR[kChunk];
        std::copy (L, L + n, inL);
        std::copy (R, R + n, inR);
        for (int i = 0; i < n; ++i)
        {
            parInDelay[0].push (inL[i]); parInDelay[1].push (inR[i]);
            inDL[i] = lat > 0 ? parInDelay[0].at (lat + 1) : inL[i];
            inDR[i] = lat > 0 ? parInDelay[1].at (lat + 1) : inR[i];
        }
        for (int s = 0; s < kNumSlots; ++s)
        {
            if (types[s] == MT_None) continue;
            float tl[kChunk], trr[kChunk];
            std::copy (inL, inL + n, tl);
            std::copy (inR, inR + n, trr);
            runSlot (s, types[s], tl, trr, n, ctx, transient);
            const bool latent = modules[(size_t) types[s]]->latencySamples() > 0;
            float pk = 0;
            for (int i = 0; i < n; ++i)
            {
                const float dl = tl[i] - (latent ? inDL[i] : inL[i]);
                const float dr = trr[i] - (latent ? inDR[i] : inR[i]);
                if (latent) { latL[i] += dl; latR[i] += dr; } else { accL[i] += dl; accR[i] += dr; }
                pk = std::max (pk, std::max (std::abs (dl), std::abs (dr)));
            }
            slotEnv[(size_t) s] = std::max (pk, slotEnv[(size_t) s] * 0.97f);
        }
        for (int i = 0; i < n; ++i)
        {
            parAccDelay[0].push (accL[i]); parAccDelay[1].push (accR[i]);
            const float al = lat > 0 ? parAccDelay[0].at (lat + 1) : accL[i];
            const float ar = lat > 0 ? parAccDelay[1].at (lat + 1) : accR[i];
            L[i] = inDL[i] + al + latL[i];
            R[i] = inDR[i] + ar + latR[i];
        }
    }

    // 3. Room: the wisp's position pans and distances the processed sound.
    {
        const float x = bank.get (GL_ROOM_X), depth = bank.get (GL_ROOM_DEPTH);
        float gl, gr;
        dsp::panGains (x, gl, gr);
        const float dist = 1.0f - 0.45f * depth;
        roomGainL.setTarget (gl * dist, n);
        roomGainR.setTarget (gr * dist, n);
        roomWidth.setTarget (1.0f - 0.6f * depth, n);
        const bool filter = depth > 0.01f;
        if (filter) for (auto& f : roomLp) f.set (20000.0f * std::pow (0.12f, depth), 0.707f, sr);
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            if (filter) { l = roomLp[0].lp (l); r = roomLp[1].lp (r); }
            const float mid = (l + r) * 0.5f, side = (l - r) * 0.5f * roomWidth.next();
            L[i] = (mid + side) * roomGainL.next();
            R[i] = (mid - side) * roomGainR.next();
        }
    }

    // 4. Global mix. Afterlife lets the processed sound in only when the room is empty.
    {
        const float target = bank.get (GL_MIX) * (bank.base (GL_AFTERLIFE) >= 0.5f ? modSystem.silence() : 1.0f);
        wetAmount.setTarget (target, n);
        for (int i = 0; i < n; ++i)
        {
            dryDelay[0].push (dryL[i]); dryDelay[1].push (dryR[i]);
            const float dl = lat > 0 ? dryDelay[0].at (lat + 1) : dryL[i];
            const float dr = lat > 0 ? dryDelay[1].at (lat + 1) : dryR[i];
            peakWet = std::max (peakWet, std::max (std::abs (L[i] - dl), std::abs (R[i] - dr)));
            const float w = wetAmount.next();
            L[i] = dl + (L[i] - dl) * w;
            R[i] = dr + (R[i] - dr) * w;
        }
    }

    // 5. Tilt EQ.
    const float tilt = bank.get (GL_TILT);
    if (std::abs (tilt - lastTilt) > 1.0e-6f)
    {
        for (int c = 0; c < 2; ++c) { tiltLow[c].lowShelf (700.0f, -tilt * 0.5f, sr); tiltHigh[c].highShelf (700.0f, tilt * 0.5f, sr); }
        lastTilt = tilt;
    }
    if (std::abs (tilt) > 0.01f)
        for (int i = 0; i < n; ++i)
        {
            L[i] = tiltHigh[0].tick (tiltLow[0].tick (L[i]));
            R[i] = tiltHigh[1].tick (tiltLow[1].tick (R[i]));
        }

    // 6. Grave Grab overlay, then the performance effects.
    // A pad is held by its parameter (GUI or automation) or by its MIDI note.
    grabEcto.processOverlay (L, R, n, held (FX_GRAB, PadGrab), seed);
    SpecialFx::Controls fx;
    fx.rewind = held (FX_REWIND, PadRewind);
    fx.spirit = held (FX_SPIRIT, PadSpirit);
    fx.banish = held (FX_BANISH, PadBanish);
    fx.rewindLen = bank.getInt (FX_REWIND_LEN);
    fx.spiritRate = bank.getInt (FX_SPIRIT_RATE);
    fx.bpm = bpm; fx.beatPos = beat; fx.samplePos = pos; fx.seed = seed;
    specialFx.process (L, R, n, fx);

    // 7. Output gain and safety limiter (instant attack, 80 ms release, -0.3 dBFS ceiling).
    outGain.setTarget (dsp::dbToGain (bank.get (GL_OUTPUT)), n);
    const float ceiling = 0.966f;
    const float rel = dsp::timeCoef (0.08f, sr);
    for (int i = 0; i < n; ++i)
    {
        const float g = outGain.next();
        float l = dsp::sanitize (L[i] * g), r = dsp::sanitize (R[i] * g);
        const float pk = std::max (std::abs (l), std::abs (r));
        limEnv = pk > limEnv ? pk : pk + (limEnv - pk) * rel;
        const float gr = limEnv > ceiling ? ceiling / limEnv : 1.0f;
        grMin = std::min (grMin, gr);
        l = std::clamp (l * gr, -1.0f, 1.0f);
        r = std::clamp (r * gr, -1.0f, 1.0f);
        L[i] = l; R[i] = r;
        peakOut = std::max (peakOut, std::max (std::abs (l), std::abs (r)));
    }
    analyseOutput (L, R, n);
}

void Engine::analyseOutput (const float* L, const float* R, int n) noexcept
{
    // A 512-point spectrum every 1024 samples drives the mist density and colour.
    for (int i = 0; i < n; ++i)
    {
        anRing[(size_t) anPos] = (L[i] + R[i]) * 0.5f;
        anPos = (anPos + 1) & 511;
        if (++anCount < 1024) continue;
        anCount = 0;
        for (int k = 0; k < 512; ++k)
        {
            const float w = 0.5f - 0.5f * std::cos (dsp::kTwoPi * (float) k / 512.0f);
            anWork[(size_t) k] = anRing[(size_t) ((anPos + k) & 511)] * w;
        }
        std::fill (anWork.begin() + 512, anWork.end(), 0.0f);
        anFft->performFrequencyOnlyForwardTransform (anWork.data(), true);
        float weighted = 0, total = 0;
        for (int b = 0; b < GuiFeed::kBands; ++b)
        {
            // Log-spaced bands from ~90 Hz to ~20 kHz.
            const int lo = std::max (1, (int) std::round (std::pow (2.0, 1.0 + b * 7.0 / GuiFeed::kBands)));
            const int hi = std::max (lo + 1, (int) std::round (std::pow (2.0, 1.0 + (b + 1) * 7.0 / GuiFeed::kBands)));
            float e = 0;
            for (int k = lo; k < std::min (hi, 256); ++k) e = std::max (e, anWork[(size_t) k]);
            const float v = dsp::clamp01 ((dsp::gainToDb (e / 64.0f) + 70.0f) / 60.0f);
            GuiFeed::put (feed.bands[(size_t) b], v);
            weighted += v * (float) b; total += v;
        }
        GuiFeed::put (feed.centroid, total > 0.01f ? weighted / total / (float) (GuiFeed::kBands - 1) : 0.3f);
    }
}
} // namespace ghost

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
#include "../dsp/modules/Revenant.h"
#include "../dsp/modules/Banshee.h"
#include "../dsp/modules/Rigor.h"
#include "../dsp/modules/Casket.h"
#include "../dsp/modules/Grave.h"
#include "../dsp/modules/Wraith.h"
#include "../dsp/modules/Doppelganger.h"
#include "../dsp/modules/Hollow.h"
#include "../dsp/modules/Knocker.h"
#include "../dsp/modules/Limbo.h"
#include "../dsp/modules/Shade.h"
#include "../dsp/modules/Medium.h"
#include "../dsp/modules/Ascension.h"
#include "../dsp/modules/Specter.h"
#include "../dsp/modules/Vortex.h"
#include "../dsp/modules/Relic.h"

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
    modules[MT_Revenant]    = std::make_unique<Revenant>();
    modules[MT_Banshee]     = std::make_unique<Banshee>();
    modules[MT_Rigor]       = std::make_unique<Rigor>();
    modules[MT_Casket]      = std::make_unique<Casket>();
    modules[MT_Grave]       = std::make_unique<Grave>();
    modules[MT_Wraith]      = std::make_unique<Wraith>();
    modules[MT_Doppelganger] = std::make_unique<Doppelganger>();
    modules[MT_Hollow]      = std::make_unique<Hollow>();
    modules[MT_Knocker]     = std::make_unique<Knocker>();
    modules[MT_Limbo]       = std::make_unique<Limbo>();
    modules[MT_Shade]       = std::make_unique<Shade>();
    modules[MT_Medium]      = std::make_unique<Medium>();
    modules[MT_Ascension]   = std::make_unique<Ascension>();   // 1.9
    modules[MT_Specter]     = std::make_unique<Specter>();     // 1.9
    modules[MT_Vortex]      = std::make_unique<Vortex>();      // 1.10
    modules[MT_Relic]       = std::make_unique<Relic>();       // 1.10

    // Each module's Feed parameter (Full / Transients / Sustain).
    for (int t = 1; t < MT_Count; ++t)
        for (int pid : paramsForModule (t))
            if (juce::String (spec (pid).id).endsWith ("_feed"))
                feedPid[(size_t) t] = pid;
}

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    slotFadeLen = std::max (32, (int) std::lround (0.12 * sr));   // 1.9: a slot crossfade, 120 ms (40 ms clicked on a reverb coming in: 3.2 x)
    for (int t = 1; t < MT_Count; ++t)
        modules[(size_t) t]->prepare (sr, kChunk);
    grabEcto.prepare (sr, kChunk);
    modSystem.prepare (sr);
    keySystem.prepare (sr);
    ritual.prepare (sr);
    ritual2.prepare (sr);
    bandAtt = dsp::timeCoef (0.005f, sr);
    bandRel = dsp::timeCoef (0.12f, sr);
    specialFx.prepare (sr);
    for (int c = 0; c < 2; ++c)
    {
        dryDelay[c].allocate (2100);
        parInDelay[c].allocate (2100);
        parAccDelay[c].allocate (2100);
        for (auto& s : splitDelay) s[(size_t) c].allocate (2100);
    }
    anFft = std::make_unique<juce::dsp::FFT> (9);
    transitionOut = (float) (1.0 / (0.010 * sr));   // fade to dry in 10 ms
    transitionIn  = (float) (1.0 / (0.030 * sr));   // back in over 30 ms
    swapHoldSamples = (int) std::lround (0.010 * sr);
    reset();
}

void Engine::reset()
{
    midiQueued = 0;   // 1.8
    for (int t = 1; t < MT_Count; ++t)
        modules[(size_t) t]->reset();
    for (auto& b : bandSplit) b.reset();
    grabEcto.reset();
    modSystem.reset();
    keySystem.reset();
    ritual.reset();
    ritual2.reset();
    sourceSplit.reset();
    for (auto& e : bandEnv) e = 0.0f;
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
    // Whatever was loaded before this point is simply current now.
    seenSoundChange = soundGate.current();
    holdingSound = flushOnSwap = false;
    for (auto& f : slotFade) f = {};   // 1.9
    fadeArmed = sceneMidSwapOurs = false; sceneMidDone = true;
    transition = transitionTarget = 0;
    swapHold = 0;
    resetRequested.store (false);
    lastBlockPeak = 0;
    pendingJump = false;
    dryTapLat = -1;
    dryTapLeft = 0;
}

void Engine::flushTails() noexcept
{
    // A host reset over sound: clear every tail while the output is fully dry. The
    // timeline, the chunk grid and the dry alignment delays are kept: clearing those
    // would be heard in the dry signal itself.
    for (int t = 1; t < MT_Count; ++t)
        modules[(size_t) t]->reset();
    grabEcto.reset();
    specialFx.reset();
    for (auto& b : bandSplit) b.reset();
    for (int c = 0; c < 2; ++c)
    {
        parAccDelay[c].clear();
        for (auto& s : splitDelay) s[(size_t) c].clear();
        roomLp[c].reset(); tiltLow[c].reset(); tiltHigh[c].reset();
    }
    slotEnv.fill (0);
}

// Start of every block: has a sound change (or a host reset) been made since the
// last swap? Over silence it is taken at once; otherwise the output starts its fade
// to dry and the swap waits for it (see processChunk).
void Engine::beginBlockSoundChange() noexcept
{
    const bool resetNow = resetRequested.exchange (false, std::memory_order_acq_rel);
    const bool changed = soundGate.current() != seenSoundChange || soundGate.busy();
    if (holdingSound) { flushOnSwap = flushOnSwap || resetNow; return; }
    if (! changed && ! resetNow) return;

    if ((first || lastBlockPeak <= 3.0e-5f) && ! soundGate.busy())
    {
        // Nothing sounding: nothing to click. Take it now.
        seenSoundChange = soundGate.current();
        if (resetNow) reset();
        return;
    }
    holdingSound = true;
    flushOnSwap = resetNow;
    transitionTarget = 1.0f;
}

int Engine::computeLatency() const noexcept
{
    for (int s = 0; s < kNumSlots; ++s)
        if ((int) std::lround (bank.base (slotTypePid (s))) == MT_Ectoplasm)
            return Ectoplasm::frameSizeFor ((int) std::lround (bank.base (EC_QUALITY)));
    return 0;
}

void Engine::process (float* L, float* R, int n, const TransportInfo& tr, const float* keyL, const float* keyR) noexcept
{
    if (keyL != nullptr && keyR == nullptr) keyR = keyL;   // mono Key
    keyRouted = keyL != nullptr;
    keyPeakBlock = 0;
    bpm = juce::jlimit (20.0, 400.0, tr.hasBpm && tr.bpm > 0 ? tr.bpm : (double) bank.base (GL_BPM));
    beginBlockSoundChange();
    const bool soundFlowing = ! first && lastBlockPeak > 3.0e-5f;   // above -90 dBFS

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
    hostPlayingNow = hostPlaying;
    const int64_t pos = timeline;
    // 1.8: this block's MIDI gets its place on the timeline.
    for (int q = 0; q < midiQueued; ++q)
        if (! midiQueue[(size_t) q].placed) { midiQueue[(size_t) q].at = pos + midiQueue[(size_t) q].offset; midiQueue[(size_t) q].placed = true; }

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

    if (discontinuity && soundFlowing)
    {
        // A jump under sound (a loop wrapping round, a seek while playing, a restart
        // while the music still sounds): the beat follows the host at once, but the
        // audio is never cut. Emptying the chunk FIFO here was a hard gap on every
        // loop wrap; synced modulation now eases onto the new position instead.
        pendingJump = true;
    }
    else if (discontinuity)
    {
        // From silence (a start, a bounce): re-align the FIFO to the grid of the new
        // position, so a render from here matches playback from here exactly.
        fifoFill = (int) (((pos % kChunk) + kChunk) % kChunk);
        std::fill (std::begin (fifoInL), std::end (fifoInL), 0.0f);
        std::fill (std::begin (fifoInR), std::end (fifoInR), 0.0f);
        std::fill (std::begin (fifoOutL), std::end (fifoOutL), 0.0f);
        std::fill (std::begin (fifoOutR), std::end (fifoOutR), 0.0f);
        std::fill (std::begin (fifoKeyL), std::end (fifoKeyL), 0.0f);
        std::fill (std::begin (fifoKeyR), std::end (fifoKeyR), 0.0f);
        pendingDiscontinuity = true;
        pendingJump = false;
    }

    if (! holdingSound) chainLatency = computeLatency();   // a held sound keeps its routing
    peakIn = peakOut = peakWet = 0;
    grMin = 1.0f;

    for (int i = 0; i < n; ++i)
    {
        fifoInL[fifoFill] = L[i]; fifoInR[fifoFill] = R[i];
        if (keyRouted)
        {
            // The Key rides the same 32-sample grid, so it lines up with the input.
            // Non-finite samples become silence (tiny values are kept: the Key must read
            // exactly like the input would, so Detect Key fed the input matches Detect Input).
            const float kl = std::isfinite (keyL[i]) ? keyL[i] : 0.0f, kr = std::isfinite (keyR[i]) ? keyR[i] : 0.0f;
            fifoKeyL[fifoFill] = kl; fifoKeyR[fifoFill] = kr;
            keyPeakBlock = std::max (keyPeakBlock, std::max (std::abs (kl), std::abs (kr)));
        }
        else fifoKeyL[fifoFill] = fifoKeyR[fifoFill] = 0.0f;
        L[i] = fifoOutL[fifoFill]; R[i] = fifoOutR[fifoFill];
        if (++fifoFill == kChunk)
        {
            fifoFill = 0;
            const int64_t chunkStart = pos + i - (kChunk - 1);
            std::copy (std::begin (fifoInL), std::end (fifoInL), fifoOutL);
            std::copy (std::begin (fifoInR), std::end (fifoInR), fifoOutR);
            std::copy (std::begin (fifoKeyL), std::end (fifoKeyL), chunkKeyL);
            std::copy (std::begin (fifoKeyR), std::end (fifoKeyR), chunkKeyR);
            processChunkWithMidi (fifoOutL, fifoOutR, chunkStart, beatsPerSample, pendingDiscontinuity, pendingJump);
            pendingDiscontinuity = pendingJump = false;
        }
    }
    timeline += n;
    lastBlock = n;
    lastBlockPeak = std::max (peakIn, peakOut);

    // Publish telemetry.
    GuiFeed::put (feed.inLevel, peakIn);
    GuiFeed::put (feed.outLevel, peakOut);
    GuiFeed::put (feed.wetLevel, peakWet);
    GuiFeed::put (feed.gainReduction, 1.0f - grMin);
    const bool fromKey = bank.getInt (GL_DETECT) == 1;
    GuiFeed::put (feed.silence, fromKey && keyRouted ? keySystem.silence() : modSystem.silence());
    feed.keyState.store (! fromKey ? 0 : (keyRouted ? 1 : 2), std::memory_order_relaxed);
    GuiFeed::put (feed.keyLevel, keyPeakBlock);
    feed.revenantSpeaking.store (static_cast<Revenant*> (modules[MT_Revenant].get())->isSpeaking(), std::memory_order_relaxed);
    GuiFeed::put (feed.ritual, sources[MS_Ritual]);
    feed.ritualStep.store (ritual.currentStep(), std::memory_order_relaxed);
    GuiFeed::put (feed.ritual2, sources[MS_Ritual2]);
    feed.ritual2Step.store (ritual2.currentStep(), std::memory_order_relaxed);
    feed.ritualPlays[0].store (ritual.currentPlays(), std::memory_order_relaxed);
    feed.ritualPlays[1].store (ritual2.currentPlays(), std::memory_order_relaxed);
    {
        const auto* ck = static_cast<const Casket*> (modules[MT_Casket].get());
        GuiFeed::put (feed.casketGr, ck->gainReductionDb());
        feed.casketKey.store (bank.getInt (CK_KEY) == 0 ? 0 : (keyRouted ? 1 : 2), std::memory_order_relaxed);
        const auto* ec = static_cast<const Ectoplasm*> (modules[MT_Ectoplasm].get());
        for (int b = 0; b < kPaintBands; ++b) GuiFeed::put (feed.ectoBands[(size_t) b], ec->bandLevel (b));
        for (int k = 0; k < 3; ++k) GuiFeed::put (feed.bandSources[(size_t) k], sources[(size_t) (MS_Lows + k)]);
        for (int k = 0; k < 4; ++k) GuiFeed::put (feed.midiSources[(size_t) k], sources[(size_t) (MS_Note + k)]);
    }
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
    if (feedMode == FM_Full)
    {
        splitFeed[(size_t) slot] = FM_Full;
        m.process (l, r, n, ctx);
        return;
    }
    // Feed split: the module only receives the transient (or sustain) part of the
    // signal, or (1.5) one band; the rest passes around it (delayed to match its latency).
    float restL[kChunk], restR[kChunk];
    if (splitType[(size_t) slot] != type || splitFeed[(size_t) slot] != feedMode)
    {
        for (auto& d : splitDelay[(size_t) slot]) d.clear();
        bandSplit[(size_t) slot].reset();
        splitType[(size_t) slot] = type;
        splitFeed[(size_t) slot] = feedMode;
    }
    if (feedMode == FM_Mid || feedMode == FM_Side)
    {
        // 1.7: Mid/Side. Mid: the module hears the centre (L+R)/2 and its output (stereo
        // if it likes) is added to the untouched sides. Side: it hears the sides (L-R)/2
        // and only the side part of its output is kept, so the centre is never touched.
        float mid[kChunk], side[kChunk];
        for (int i = 0; i < n; ++i) { mid[i] = 0.5f * (l[i] + r[i]); side[i] = 0.5f * (l[i] - r[i]); }
        if (feedMode == FM_Mid)
            for (int i = 0; i < n; ++i) { l[i] = r[i] = mid[i]; restL[i] = side[i]; restR[i] = -side[i]; }
        else
            for (int i = 0; i < n; ++i) { l[i] = side[i]; r[i] = -side[i]; restL[i] = restR[i] = mid[i]; }
        m.process (l, r, n, ctx);
        if (feedMode == FM_Side)
            for (int i = 0; i < n; ++i) { const float s = 0.5f * (l[i] - r[i]); l[i] = s; r[i] = -s; }
    }
    else if (feedMode >= FM_Lows)
    {
        auto& bs = bandSplit[(size_t) slot];
        const float f1 = bank.get (GL_XOVER_LOW), f2 = std::max (bank.get (GL_XOVER_HIGH), f1 * 1.5f);
        if (std::abs (f1 - bs.f1) > 1.0e-3f || std::abs (f2 - bs.f2) > 1.0e-3f) { bs.set (f1, f2, sr); bs.f1 = f1; bs.f2 = f2; }
        const int band = feedMode - FM_Lows;
        for (int i = 0; i < n; ++i)
        {
            float b[3];
            bs.split (l[i], 0, b[0], b[1], b[2]);
            l[i] = b[band]; restL[i] = b[0] + b[1] + b[2] - b[band];
            bs.split (r[i], 1, b[0], b[1], b[2]);
            r[i] = b[band]; restR[i] = b[0] + b[1] + b[2] - b[band];
        }
    }
    else
        for (int i = 0; i < n; ++i)
        {
            const float g = feedMode == FM_Transients ? transient[i] : 1.0f - transient[i];
            restL[i] = l[i] * (1.0f - g); restR[i] = r[i] * (1.0f - g);
            l[i] *= g; r[i] *= g;
        }
    if (feedMode < FM_Mid) m.process (l, r, n, ctx);
    const int lat = m.latencySamples();
    auto& sd = splitDelay[(size_t) slot];
    for (int i = 0; i < n; ++i)
    {
        sd[0].push (restL[i]); sd[1].push (restR[i]);
        l[i] += lat > 0 ? sd[0].at (lat + 1) : restL[i];
        r[i] += lat > 0 ? sd[1].at (lat + 1) : restR[i];
    }
}

// ---- 1.6: Scenes ------------------------------------------------------------------------------
namespace
{
    /** What a Scene carries: every sound parameter but the pads, the Scene number and the tempo. */
    bool sceneParam (int pid) noexcept { return (pid < FX_BANISH || pid > FX_REWIND) && pid != GL_SCENE && pid != GL_BPM && (pid < SM_ON || pid > SM_D); }
}

int Engine::requestScene (const std::vector<float>& plainValues, int quantise, double morphBeats) noexcept
{
    for (int i = 0; i < NUM_PARAMS && i < (int) plainValues.size(); ++i) sceneStaged[(size_t) i].store (plainValues[(size_t) i], std::memory_order_relaxed);
    sceneQuant.store (juce::jlimit (0, 2, quantise), std::memory_order_relaxed);
    sceneMorphBeats.store (std::max (0.0, morphBeats), std::memory_order_relaxed);
    scenePendingFlag.store (true, std::memory_order_relaxed);
    return sceneRequestId.fetch_add (1, std::memory_order_release) + 1;
}

void Engine::resolveTypes (const std::function<float (int)>& value, int* types) const noexcept
{
    bool seen[MT_Count] {};
    for (int s = 0; s < kNumSlots; ++s)
    {
        int t = (int) std::lround (value (slotTypePid (s)));
        if (t <= MT_None || t >= MT_Count || seen[t]) t = MT_None;
        else seen[t] = true;
        types[s] = t;
    }
}

bool Engine::crossfadeCan (const std::function<float (int)>& to) const noexcept
{
    // Every stepped difference must be a slot's module...
    for (int i = 0; i < NUM_PARAMS; ++i)
    {
        if (! sceneParam (i) || spec (i).kind == Kind::Float) continue;
        if (std::lround (bank.base (i)) == std::lround (to (i))) continue;
        bool isType = false;
        for (int s = 0; s < kNumSlots; ++s) isType |= i == slotTypePid (s);
        if (! isType) return false;
    }
    int now[kNumSlots], next[kNumSlots];
    resolveTypes ([this] (int pid) { return bank.base (pid); }, now);
    resolveTypes (to, next);
    for (int s = 0; s < kNumSlots; ++s)
    {
        if (now[s] == next[s]) continue;
        for (int t : { now[s], next[s] })
        {
            if (t == MT_None) continue;
            if (modules[(size_t) t]->latencySamples() > 0) return false;                       // ...with no latency,
            if ((int) std::lround (t == next[s] ? to (feedPid[(size_t) t]) : bank.base (feedPid[(size_t) t])) != FM_Full) return false;   // on Full feed,
            for (int o = 0; o < kNumSlots; ++o)                                                 // and staying in its slot
                if (o != s && (now[o] == t || next[o] == t)) return false;
        }
        if (slotFade[(size_t) s].left > 0) return false;   // that slot is still fading
    }
    return true;
}

void Engine::takeSceneSwap() noexcept
{
    // At the gated swap (the output is dry, the slots hear silence): the switches and modules
    // take their new values; the knobs too, unless they morph from here.
    const bool morph = sceneMorphLen > 0.0;
    for (int i = 0; i < NUM_PARAMS; ++i)
        if (sceneParam (i)) bank.setOverlay (i, morph && spec (i).kind == Kind::Float ? sceneFrom[(size_t) i] : sceneTo[(size_t) i]);
    bank.enableOverlay (true);
    sceneMorphPos = 0.0;
    sceneMidDone = true;   // 1.9: the switches went in here
    sceneState = morph ? SceneState::Morphing : SceneState::Holding;
    if (! morph) sceneTakenId.store (sceneId, std::memory_order_release);
    sceneSwapOurs = false;
}

void Engine::runScene (double beat, int n) noexcept
{
    // A new request (accepted unless a gated swap is under way).
    const int req = sceneRequestId.load (std::memory_order_acquire);
    if (req != sceneSeen && sceneState != SceneState::Gating)
    {
        sceneSeen = sceneId = req;
        sceneStepped = false;
        sceneMidDone = true;          // 1.9
        sceneMidSwapOurs = false;
        for (int i = 0; i < NUM_PARAMS; ++i)
        {
            sceneFrom[(size_t) i] = bank.base (i);
            sceneTo[(size_t) i] = sceneStaged[(size_t) i].load (std::memory_order_relaxed);
            if (sceneParam (i) && spec (i).kind != Kind::Float)
                sceneStepped |= std::lround (sceneFrom[(size_t) i]) != std::lround (sceneTo[(size_t) i]);
        }
        const double q = sceneQuant.load() == 1 ? 1.0 : (sceneQuant.load() == 2 ? 4.0 : 0.0);
        sceneLeadBeats = sceneStepped ? 0.022 * bpm / 60.0 : 0.0;   // the gate fades out (10 ms) and holds (10 ms) before the swap
        if (q <= 0.0 || ! hostPlayingNow) sceneSwitchBeat = beat + sceneLeadBeats;
        else
        {
            sceneSwitchBeat = std::ceil (beat / q - 1.0e-9) * q;
            if (sceneSwitchBeat - sceneLeadBeats < beat) sceneSwitchBeat += q;   // too close to fade in time: the next one
        }
        const double morphBeats = sceneMorphBeats.load();
        sceneMorphLen = morphBeats > 0.0 ? morphBeats * 60.0 / bpm * sr : (sceneStepped ? 0.0 : 0.010 * sr);
        sceneState = SceneState::Waiting;
    }

    switch (sceneState)
    {
        case SceneState::Idle: break;
        case SceneState::Waiting:
        {
            const bool flowing = ! first && lastBlockPeak > 3.0e-5f;
            // 1.9: a morphing Scene takes its switches at the midpoint, not at the start; a
            // Scene that only changes modules crossfades them instead of gating.
            const bool smooth = sceneStepped && flowing && (sceneMorphLen > 0.0
                                || crossfadeCan ([this] (int pid) { return sceneParam (pid) ? sceneTo[(size_t) pid] : bank.base (pid); }));
            if (smooth && beat + (double) n * bpm / 60.0 / sr > sceneSwitchBeat)
            {
                scenePendingFlag.store (false, std::memory_order_relaxed);
                if (sceneMorphLen > 0.0)
                {
                    for (int i = 0; i < NUM_PARAMS; ++i) if (sceneParam (i)) bank.setOverlay (i, sceneFrom[(size_t) i]);
                    bank.enableOverlay (true);
                    sceneMorphPos = 0.0;
                    sceneMidDone = false;
                    sceneState = SceneState::Morphing;
                }
                else
                {
                    fadeArmed = true;
                    takeSceneSwap();
                }
            }
            else if (smooth) {}
            else if (sceneStepped && flowing)
            {
                if (beat + (double) n * bpm / 60.0 / sr > sceneSwitchBeat - sceneLeadBeats)
                {
                    // Start the fade now; the engine's swap (exactly when the output is dry)
                    // calls takeSceneSwap, on the beat.
                    scenePendingFlag.store (false, std::memory_order_relaxed);
                    holdingSound = true;
                    transitionTarget = 1.0f;
                    sceneSwapOurs = true;
                    sceneState = SceneState::Gating;
                }
            }
            else if (beat + (double) n * bpm / 60.0 / sr > sceneSwitchBeat)
            {
                scenePendingFlag.store (false, std::memory_order_relaxed);
                if (sceneStepped) takeSceneSwap();   // nothing sounding: no fade needed
                else
                {
                    for (int i = 0; i < NUM_PARAMS; ++i) if (sceneParam (i)) bank.setOverlay (i, sceneFrom[(size_t) i]);
                    bank.enableOverlay (true);
                    sceneMorphPos = 0.0;
                    sceneState = SceneState::Morphing;
                }
            }
            break;
        }
        case SceneState::Gating: break;   // waiting for the swap
        case SceneState::Morphing:
        {
            sceneMorphPos += n;
            const double t = sceneMorphLen > 0.0 ? std::min (1.0, sceneMorphPos / sceneMorphLen) : 1.0;
            const float w = (float) (t * t * (3.0 - 2.0 * t));
            for (int i = 0; i < NUM_PARAMS; ++i)
            {
                if (! sceneParam (i)) continue;
                if (spec (i).kind == Kind::Float)
                {
                    const auto& r = bank.rangeOf (i);
                    const float a = r.convertTo0to1 (sceneFrom[(size_t) i]), b = r.convertTo0to1 (sceneTo[(size_t) i]);
                    bank.setOverlay (i, t >= 1.0 ? sceneTo[(size_t) i] : r.convertFrom0to1 (a + (b - a) * w));
                }
                else if (sceneMidDone) bank.setOverlay (i, sceneTo[(size_t) i]);
            }
            if (! sceneMidDone && t >= 0.5)
            {
                // 1.9: the midpoint. Modules alone: crossfade them now; anything else stepped
                // (a mode, a Feed, the routing) goes through the gate, the knobs still moving.
                if (crossfadeCan ([this] (int pid) { return sceneParam (pid) ? sceneTo[(size_t) pid] : bank.base (pid); }))
                {
                    fadeArmed = true;
                    for (int i = 0; i < NUM_PARAMS; ++i) if (sceneParam (i) && spec (i).kind != Kind::Float) bank.setOverlay (i, sceneTo[(size_t) i]);
                    sceneMidDone = true;
                }
                else if (! holdingSound)
                {
                    holdingSound = true;
                    transitionTarget = 1.0f;
                    sceneMidSwapOurs = true;
                }
            }
            if (t >= 1.0 && sceneMidDone) { sceneState = SceneState::Holding; sceneTakenId.store (sceneId, std::memory_order_release); }
            break;
        }
        case SceneState::Holding:
            if (sceneReleaseId.load (std::memory_order_acquire) == sceneId)
            {
                bank.enableOverlay (false);
                sceneState = SceneState::Idle;
            }
            break;
    }
}

// ---- 1.7: Scene Morph -----------------------------------------------------------------------
void Engine::setMorphCorner (int corner, const std::vector<float>* plainValues) noexcept
{
    if (! juce::isPositiveAndBelow (corner, 4)) return;
    if (plainValues != nullptr)
        for (int i = 0; i < NUM_PARAMS && i < (int) plainValues->size(); ++i)
            morphCorner[(size_t) corner][(size_t) i].store ((*plainValues)[(size_t) i], std::memory_order_relaxed);
    morphCornerValid[(size_t) corner].store (plainValues != nullptr, std::memory_order_release);
}

void Engine::takeMorphSwap() noexcept
{
    // At the gated swap: the modules and switches of the new nearest corner.
    const int c = morphPending;
    for (int i = 0; i < NUM_PARAMS; ++i)
        if (sceneParam (i) && spec (i).kind != Kind::Float)
            bank.setOverlay (i, c >= 0 && morphCornerValid[(size_t) c].load (std::memory_order_acquire)
                                    ? morphCorner[(size_t) c][(size_t) i].load (std::memory_order_relaxed) : bank.hostValue (i));
    morphApplied = c;
    morphSwapOurs = false;
    if (morphState == MorphState::Gating) morphState = MorphState::Active;
}

void Engine::runMorph (int n) noexcept
{
    juce::ignoreUnused (n);
    const bool on = bank.hostValue (SM_ON) >= 0.5f;
    if (sceneState != SceneState::Idle)
    {
        // A Scene is being recalled: it takes over the overlay from where the morph left it.
        if (morphState != MorphState::Off && morphState != MorphState::Releasing) { morphState = MorphState::Off; morphSwapOurs = false; }
        morphNearestShown.store (-1, std::memory_order_relaxed);
        return;
    }
    if (morphState == MorphState::Releasing)
    {
        if (morphReleaseReq.exchange (false, std::memory_order_acq_rel))
        {
            bank.enableOverlay (false);
            morphReleasingFlag.store (false, std::memory_order_release);
            morphState = MorphState::Off;
        }
        return;
    }
    bool anyValid = false;
    for (auto& v : morphCornerValid) anyValid |= v.load (std::memory_order_acquire);
    if (morphState == MorphState::Off)
    {
        if (! on || ! anyValid) { morphNearestShown.store (-1, std::memory_order_relaxed); return; }
        morphState = MorphState::Active;
        morphApplied = -1;   // the first corner's switches go in through the gate (below)
        morphReleaseReq.store (false, std::memory_order_relaxed);
    }
    if (! on || ! anyValid)
    {
        // Switched off: keep the morphed sound until the host parameters have it.
        morphSwapOurs = false;
        morphState = MorphState::Releasing;
        morphReleasingFlag.store (true, std::memory_order_release);
        morphNearestShown.store (-1, std::memory_order_relaxed);
        return;
    }

    // Where the pad is (with its modulation: the last chunk's effective value).
    const float x = dsp::clamp01 (bank.get (SM_X)), y = dsp::clamp01 (bank.get (SM_Y));
    const float w[4] = { (1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y };   // A top-left, B top-right, C bottom-left, D bottom-right
    bool valid[4];
    for (int c = 0; c < 4; ++c) valid[c] = morphCornerValid[(size_t) c].load (std::memory_order_acquire);
    // The nearest corner, with a little hysteresis so a pad resting on a midline does not flicker.
    int nearest = 0;
    for (int c = 1; c < 4; ++c) if (w[c] > w[nearest]) nearest = c;
    const int held = morphState == MorphState::Gating ? morphPending : morphApplied;
    if (held >= 0 && nearest != held && w[nearest] < w[held] + 0.08f) nearest = held;
    morphNearestShown.store (nearest, std::memory_order_relaxed);

    const auto cornerValue = [&] (int c, int i) { return valid[c] ? morphCorner[(size_t) c][(size_t) i].load (std::memory_order_relaxed) : bank.hostValue (i); };
    // Knobs: a bilinear blend of the four corners (in each control's normalised range).
    for (int i = 0; i < NUM_PARAMS; ++i)
    {
        if (! sceneParam (i) || spec (i).kind != Kind::Float) continue;
        const auto& r = bank.rangeOf (i);
        float v = 0.0f;
        for (int c = 0; c < 4; ++c) v += w[c] * r.convertTo0to1 (cornerValue (c, i));
        bank.setOverlay (i, r.convertFrom0to1 (dsp::clamp01 (v)));
    }
    // Modules and switches: the nearest corner's. A change goes through the gate (a module
    // swapped under sound clicks), exactly like a preset.
    if (morphState == MorphState::Active && nearest != morphApplied)
    {
        bool stepped = false;
        for (int i = 0; i < NUM_PARAMS && ! stepped; ++i)
            if (sceneParam (i) && spec (i).kind != Kind::Float)
                stepped = std::lround (bank.base (i)) != std::lround (cornerValue (nearest, i));
        morphPending = nearest;
        const bool flowing = ! first && lastBlockPeak > 3.0e-5f;
        if (stepped && flowing && ! holdingSound && morphApplied >= 0
            && crossfadeCan ([&] (int pid) { return sceneParam (pid) ? cornerValue (nearest, pid) : bank.base (pid); }))
        {
            fadeArmed = true;   // 1.9: modules alone: crossfade them, no gate
            takeMorphSwap();
        }
        else if (stepped && flowing && ! holdingSound)
        {
            holdingSound = true;
            transitionTarget = 1.0f;
            morphSwapOurs = true;
            morphState = MorphState::Gating;
        }
        else takeMorphSwap();
    }
    bank.enableOverlay (true);
    for (int i = 0; i < NUM_PARAMS; ++i) morphOut[(size_t) i].store (bank.base (i), std::memory_order_relaxed);
}

// ---- 1.8: sample-accurate MIDI ----------------------------------------------------------------
void Engine::queueMidi (int offset, MidiKind kind, int number, float value) noexcept
{
    if (midiQueued == (int) midiQueue.size())
    {
        // Full (a flood of events in one block): the oldest takes effect now.
        applyMidi (midiQueue[0].kind, midiQueue[0].number, midiQueue[0].value);
        std::move (midiQueue.begin() + 1, midiQueue.end(), midiQueue.begin());
        --midiQueued;
    }
    auto& e = midiQueue[(size_t) midiQueued++];
    e.offset = std::max (0, offset);
    e.placed = false;
    e.kind = kind;
    e.number = number;
    e.value = value;
}

void Engine::applyMidi (MidiKind kind, int number, float value) noexcept
{
    switch (kind)
    {
        case MidiKind::Pad:
            if (juce::isPositiveAndBelow (number, (int) kNumMidiPads)) midiPads[(size_t) number].store (value > 0.5f, std::memory_order_relaxed);
            break;
        case MidiKind::Note:
            hollowNote (number, value > 0.0f);   // 1.6: every other note tunes Hollow (and 1.8: Medium)
            if (value > 0.0f)                    // 1.7: the Note and Velocity sources (held after release)
            {
                midiNote01.store ((float) number / 127.0f, std::memory_order_relaxed);
                midiVelocity01.store (value, std::memory_order_relaxed);
            }
            break;
        case MidiKind::ModWheel: midiModWheel01.store (value, std::memory_order_relaxed); break;
        case MidiKind::Bend:     midiBend01.store (value, std::memory_order_relaxed); break;
        case MidiKind::AllOff:   for (auto& p : midiPads) p.store (false, std::memory_order_relaxed); break;
    }
}

void Engine::processChunkWithMidi (float* L, float* R, int64_t chunkStart, double beatsPerSample, bool discontinuity, bool jumped) noexcept
{
    // The events inside this chunk split it: the part before each event plays with what
    // was there, the event takes effect, the rest plays with it. No events: one call, as
    // before 1.8 (so a session without MIDI renders exactly as it did).
    int cursor = 0, taken = 0;
    bool firstPart = true;
    const auto run = [&] (int to)
    {
        if (to <= cursor) return;
        chunkKeyLp = chunkKeyL + cursor;
        chunkKeyRp = chunkKeyR + cursor;
        processChunk (L + cursor, R + cursor, to - cursor, chunkStart + cursor,
                      beatOffset + (double) (chunkStart + cursor) * beatsPerSample, firstPart && discontinuity, firstPart && jumped);
        firstPart = false;
        cursor = to;
    };
    while (taken < midiQueued && midiQueue[(size_t) taken].placed && midiQueue[(size_t) taken].at < chunkStart + kChunk)
    {
        const auto& e = midiQueue[(size_t) taken];
        run ((int) juce::jlimit<int64_t> (0, kChunk, e.at - chunkStart));
        applyMidi (e.kind, e.number, e.value);
        ++taken;
    }
    run (kChunk);
    chunkKeyLp = chunkKeyL;
    chunkKeyRp = chunkKeyR;
    if (taken > 0)
    {
        std::move (midiQueue.begin() + taken, midiQueue.begin() + midiQueued, midiQueue.begin());
        midiQueued -= taken;
    }
}

void Engine::hollowNote (int note, bool on) noexcept
{
    if (on)
    {
        // A new chord starts when nothing is held; otherwise the note joins it (the latest six).
        if (heldCount == 0) chordCount = 0;
        if (heldCount < (int) heldNotes.size()) heldNotes[(size_t) heldCount++] = note;
        if (chordCount == (int) chord.size()) { std::rotate (chord.begin(), chord.begin() + 1, chord.end()); --chordCount; }
        chord[(size_t) chordCount++] = note;
        chordChanged = true;
    }
    else
        for (int i = 0; i < heldCount; ++i)
            if (heldNotes[(size_t) i] == note) { heldNotes[(size_t) i] = heldNotes[(size_t) --heldCount]; break; }
}

void Engine::processChunk (float* L, float* R, int n, int64_t pos, double beat, bool discontinuity, bool jumped) noexcept
{
    // Sound change: once the output is fully dry, the slots have been fed silence for
    // 10 ms and no change is still being written, take the whole new sound at once.
    // Until then the old settings stay exactly as they are.
    runScene (beat, n);   // 1.6
    runMorph (n);         // 1.7
    if (holdingSound && ! soundGate.busy() && transition >= 1.0f && swapHold >= swapHoldSamples)
    {
        seenSoundChange = soundGate.current();
        holdingSound = false;
        transitionTarget = 0.0f;
        if (flushOnSwap) { flushTails(); flushOnSwap = false; }
        if (sceneSwapOurs) takeSceneSwap();   // 1.6: a Scene's gated switch
        if (sceneMidSwapOurs)                 // 1.9: a morphing Scene's switches, at its midpoint
        {
            for (int i = 0; i < NUM_PARAMS; ++i) if (sceneParam (i) && spec (i).kind != Kind::Float) bank.setOverlay (i, sceneTo[(size_t) i]);
            sceneMidDone = true;
            sceneMidSwapOurs = false;
        }
        if (morphSwapOurs) takeMorphSwap();   // 1.7: Scene Morph's nearest corner changed
        for (int t = 1; t < MT_Count; ++t) modules[(size_t) t]->soundChanged();   // 1.3
        chainLatency = computeLatency();
    }
    if (! holdingSound) chunkSeed = (uint32_t) std::lround (bank.base (GL_SEED));
    const auto seed = chunkSeed;
    float dryL[kChunk], dryR[kChunk], transient[kChunk];

    // The fade (smootherstep: a linear fade's corners are a tick of their own).
    float fade[kChunk], slotFeed[kChunk], alignedDryL[kChunk], alignedDryR[kChunk];
    const bool fading = transition > 0.0f || transitionTarget > 0.0f;
    if (fading)
        for (int i = 0; i < n; ++i)
        {
            transition = transitionTarget > transition ? std::min (transitionTarget, transition + transitionOut)
                                                       : std::max (transitionTarget, transition - transitionIn);
            swapHold = transition >= 1.0f ? std::min (swapHold + 1, swapHoldSamples) : 0;
            const float x = transition;
            fade[i] = x * x * x * (x * (6.0f * x - 15.0f) + 10.0f);
            slotFeed[i] = 1.0f - fade[i];
        }
    // What each slot hears fades with the output, so the swap happens on silence: no
    // delay line, grain buffer or reverb records the instant a setting jumps.
    const auto gate = [&] (float* l, float* r)
    {
        if (fading)
            for (int i = 0; i < n; ++i) { l[i] *= slotFeed[i]; r[i] *= slotFeed[i]; }
    };
    std::copy (L, L + n, dryL);
    std::copy (R, R + n, dryR);
    for (int i = 0; i < n; ++i) peakIn = std::max (peakIn, std::max (std::abs (L[i]), std::abs (R[i])));

    // 1. Modulation sources from the dry input, then effective parameters.
    modSystem.setTempo (bpm);
    modSystem.analyse (dryL, dryR, n, bank, pos, discontinuity, seed, sources.data(), transient, beat);
    // Detect From: Key (1.2). Silence, EVP, the spectral trigger and Hit (and with them
    // Afterlife, Haunt Silence and Revenant) follow the Key. The Feed splits and the
    // Wanderers stay on the input. With no Key routed, Input is used.
    // The Key's detectors run whenever a Key is routed, so they are already settled
    // when Detect is switched to Key (and Key fed the input reads exactly like Input).
    const bool fromKey = keyRouted && bank.getInt (GL_DETECT) == 1;
    if (keyRouted)
    {
        std::array<float, MS_Count> keySources {};
        float keyTransient[kChunk];
        keySystem.analyse (chunkKeyLp, chunkKeyRp, n, bank, pos, discontinuity, seed, keySources.data(), keyTransient, beat);
        if (fromKey)
            for (int s : { MS_EVP, MS_EVPInv, MS_Spectral, MS_Silence, MS_Transient })
                sources[(size_t) s] = keySources[(size_t) s];
    }
    const float silenceNow = fromKey ? keySystem.silence() : modSystem.silence();
    for (int i = 0; i < n; ++i) chunkKeyPeak[i] = std::max (std::abs (chunkKeyLp[i]), std::abs (chunkKeyRp[i]));
    for (int s = 0; s < kNumSlots; ++s)
        sources[(size_t) (MS_Slot1 + s)] = dsp::levelTo01 (slotEnv[(size_t) s]);
    // Ritual (1.3) and Ritual 2 (1.4): read from the beat, so they are locked to the timeline.
    sources[MS_Ritual]  = ritual.next (bank, beat, bpm, n, discontinuity, seed);
    sources[MS_Ritual2] = ritual2.next (bank, beat, bpm, n, discontinuity, seed);
    // Band sources (1.6): the input's level in each Band Feed band (5 ms attack, 120 ms release).
    {
        auto& bs = sourceSplit;
        const float f1 = bank.get (GL_XOVER_LOW), f2 = std::max (bank.get (GL_XOVER_HIGH), f1 * 1.5f);
        if (std::abs (f1 - bs.f1) > 1.0e-3f || std::abs (f2 - bs.f2) > 1.0e-3f) { bs.set (f1, f2, sr); bs.f1 = f1; bs.f2 = f2; }
        for (int i = 0; i < n; ++i)
        {
            float b[3];
            bs.split (0.5f * (dryL[i] + dryR[i]), 0, b[0], b[1], b[2]);
            for (int k = 0; k < 3; ++k)
            {
                const float x = std::abs (b[k]);
                bandEnv[k] = dsp::sanitize (x > bandEnv[k] ? x + (bandEnv[k] - x) * bandAtt : x + (bandEnv[k] - x) * bandRel);
            }
        }
        for (int k = 0; k < 3; ++k) sources[(size_t) (MS_Lows + k)] = dsp::levelTo01 (bandEnv[k]);
    }
    // MIDI sources (1.7): the last note and velocity (held until the next note), the mod
    // wheel and pitch bend, smoothed over about 5 ms so a jump never steps a control.
    {
        const float k = 1.0f - std::exp (-(float) n / (0.005f * (float) sr));
        const float targets[4] = { midiNote01.load (std::memory_order_relaxed), midiVelocity01.load (std::memory_order_relaxed),
                                   midiModWheel01.load (std::memory_order_relaxed), midiBend01.load (std::memory_order_relaxed) };
        for (int q = 0; q < 4; ++q)
        {
            auto& v = sources[(size_t) (MS_Note + q)];
            v = first ? targets[q] : v + (targets[q] - v) * k;
        }
    }
    if (chordChanged)
    {
        static_cast<Hollow*> (modules[MT_Hollow].get())->setNotes (chord.data(), chordCount);
        static_cast<Medium*> (modules[MT_Medium].get())->setNotes (chord.data(), chordCount);   // 1.8: the same chord
        chordChanged = false;
    }
    const auto held = [this] (int pid, int pad) { return bank.base (pid) >= 0.5f || midiPads[(size_t) pad].load (std::memory_order_relaxed); };
    if (! holdingSound)
        bank.evaluate (sources.data(), corners, held (FX_POSSESS, PadPossess), (float) n / (float) sr);

    ProcessContext ctx;
    ctx.p = &bank;
    ctx.sampleRate = sr;
    ctx.bpm = bpm;
    ctx.beatPos = beat;
    ctx.samplePos = pos;
    ctx.discontinuity = discontinuity;
    ctx.jumped = jumped;
    ctx.seed = seed;
    ctx.silence = silenceNow;
    ctx.transient = transient;
    ctx.keyPeak = keyRouted ? chunkKeyPeak : nullptr;
    ctx.keyL = keyRouted ? chunkKeyLp : nullptr;
    ctx.keyR = keyRouted ? chunkKeyRp : nullptr;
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
    // A module placed in a slot (by a preset, A/B or the slot menu) starts clean. It
    // was not processed while out of the chain, so it still held whatever tail it had
    // when it left, minutes ago perhaps: that burst back in as a click.
    for (int t = MT_None + 1; t < MT_Count; ++t)
    {
        if (seen[t] && ! slottedLastChunk[(size_t) t]) modules[(size_t) t]->reset();
        slottedLastChunk[(size_t) t] = seen[t];
    }
    // 1.9: a smooth swap starts a crossfade in each slot whose module changed; the old
    // module keeps running (it is not reset) until its slot has faded over.
    for (int s = 0; s < kNumSlots; ++s)
    {
        if (fadeArmed && types[s] != lastTypes[(size_t) s]) slotFade[(size_t) s] = { lastTypes[(size_t) s], slotFadeLen };
        if (slotFade[(size_t) s].left > 0 && slotFade[(size_t) s].from != MT_None) slottedLastChunk[(size_t) slotFade[(size_t) s].from] = true;
        lastTypes[(size_t) s] = types[s];
    }
    fadeArmed = false;
    // The old module's output under the new one: smoothstep over the fade.
    const auto fadeSlot = [&] (int s, float* outL, float* outR, const float* inL, const float* inR)
    {
        auto& f = slotFade[(size_t) s];
        if (f.left <= 0) return;
        float oL[kChunk], oR[kChunk];
        std::copy (inL, inL + n, oL);
        std::copy (inR, inR + n, oR);
        if (f.from != MT_None) runSlot (s, f.from, oL, oR, n, ctx, transient);
        for (int i = 0; i < n; ++i)
        {
            const float t = 1.0f - (float) std::max (0, f.left - i) / (float) slotFadeLen;
            const float w = t * t * (3.0f - 2.0f * t);
            outL[i] = oL[i] + (outL[i] - oL[i]) * w;
            outR[i] = oR[i] + (outR[i] - oR[i]) * w;
        }
        f.left = std::max (0, f.left - n);
    };
    const int lat = chainLatency;

    // 1.8: Solo and Delta. The slot being listened to is captured as the chain runs (the
    // chain itself carries on as usual, so nothing restarts when you stop listening);
    // at the end the output crossfades to it over 10 ms. Switching slots fades out first.
    const int wantListen = listenSlot.load (std::memory_order_relaxed);
    const int wantMode = listenMode.load (std::memory_order_relaxed);
    if (wantListen != activeListen || wantMode != activeListenMode)
    {
        if (listenAmount <= 0.0f) { activeListen = wantListen; activeListenMode = wantMode; }
    }
    const bool listenSame = wantListen == activeListen && wantMode == activeListenMode;
    const float listenTarget = activeListen >= 0 && listenSame ? 1.0f : 0.0f;
    const float listenStep = 1.0f / (0.01f * (float) sr);   // 10 ms either way
    float monL[kChunk], monR[kChunk];
    bool captured = false;
    const auto capture = [&] (int s, const float* outL, const float* outR, const float* inL, const float* inR)
    {
        if (s != activeListen) return;
        for (int i = 0; i < n; ++i)
        {
            monL[i] = activeListenMode == 1 ? outL[i] - inL[i] : outL[i];
            monR[i] = activeListenMode == 1 ? outR[i] - inR[i] : outR[i];
        }
        captured = true;
    };

    if (bank.getInt (GL_ROUTING) == 0) // Seance: serial
    {
        for (int s = 0; s < kNumSlots; ++s)
        {
            if (types[s] == MT_None && slotFade[(size_t) s].left <= 0) continue;
            gate (L, R);
            float before[kChunk * 2];
            std::copy (L, L + n, before);
            std::copy (R, R + n, before + kChunk);
            if (types[s] != MT_None) runSlot (s, types[s], L, R, n, ctx, transient);
            fadeSlot (s, L, R, before, before + kChunk);   // 1.9
            capture (s, L, R, before, before + kChunk);   // 1.8: Solo hears the chain up to here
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
        gate (L, R);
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
            if (types[s] == MT_None && slotFade[(size_t) s].left <= 0) continue;
            float tl[kChunk], trr[kChunk];
            std::copy (inL, inL + n, tl);
            std::copy (inR, inR + n, trr);
            if (types[s] != MT_None) runSlot (s, types[s], tl, trr, n, ctx, transient);
            fadeSlot (s, tl, trr, inL, inR);   // 1.9
            const bool latent = types[s] != MT_None && modules[(size_t) types[s]]->latencySamples() > 0;
            capture (s, tl, trr, latent ? inDL : inL, latent ? inDR : inR);   // 1.8: Solo hears this branch alone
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

    // 1.8: the monitored slot replaces the chain's output (an empty slot is silence).
    if (activeListen >= 0 || listenAmount > 0.0f)
    {
        if (! captured) { std::fill (monL, monL + n, 0.0f); std::fill (monR, monR + n, 0.0f); }
        for (int i = 0; i < n; ++i)
        {
            listenAmount = juce::jlimit (0.0f, 1.0f, listenAmount + juce::jlimit (-listenStep, listenStep, listenTarget - listenAmount));
            const float a = listenAmount * listenAmount * (3.0f - 2.0f * listenAmount);
            L[i] += (monL[i] - L[i]) * a;
            R[i] += (monR[i] - R[i]) * a;
            listenMixBuf[i] = a;
        }
    }
    else std::fill (listenMixBuf, listenMixBuf + n, 0.0f);
    feed.listening.store (activeListen >= 0 && listenSame ? activeListen * 2 + activeListenMode : -1, std::memory_order_relaxed);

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
        const float target = bank.get (GL_MIX) * (bank.get (GL_AFTERLIFE) >= 0.5f ? silenceNow : 1.0f);
        wetAmount.setTarget (target, n);
        if (dryTapLat < 0) dryTapLat = lat;
        if (lat != dryTapLat) { dryTapOld = dryTapLat; dryTapLat = lat; dryTapLeft = kDryTapFade; }
        for (int i = 0; i < n; ++i)
        {
            dryDelay[0].push (dryL[i]); dryDelay[1].push (dryR[i]);
            float dl = lat > 0 ? dryDelay[0].at (lat + 1) : dryL[i];
            float dr = lat > 0 ? dryDelay[1].at (lat + 1) : dryR[i];
            if (dryTapLeft > 0)
            {
                // The latency just changed: glide from the old dry tap to the new one.
                const float u = 1.0f - (float) --dryTapLeft / (float) kDryTapFade;
                const float g = u * u * (3.0f - 2.0f * u);
                const float ol = dryTapOld > 0 ? dryDelay[0].at (dryTapOld + 1) : dryL[i];
                const float orr = dryTapOld > 0 ? dryDelay[1].at (dryTapOld + 1) : dryR[i];
                dl = ol + (dl - ol) * g;
                dr = orr + (dr - orr) * g;
            }
            alignedDryL[i] = dl; alignedDryR[i] = dr;
            peakWet = std::max (peakWet, std::max (std::abs (L[i] - dl), std::abs (R[i] - dr)));
            float w = wetAmount.next();
            w += (1.0f - w) * listenMixBuf[i];   // 1.8: listening to a slot is all wet (Mix and Afterlife aside)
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
        if (fading)
        {
            l += fade[i] * (alignedDryL[i] - l);
            r += fade[i] * (alignedDryR[i] - r);
        }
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

#include "Conjure.h"
#include "Engine.h"
#include "../dsp/Rng.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace ghost
{
namespace
{
constexpr double kSr = 48000.0;
constexpr int kBlock = 512;
constexpr double kMusicSeconds = 3.5, kSilenceSeconds = 6.0;   // 6 s: Revenant may return a 1-bar phrase twice

/** Hits and a voice (no gaps): what the level is matched on. Deterministic. */
float programme (int64_t i, int c)
{
    const double t = (double) i / kSr;
    const double beat = std::fmod (t, 0.5);
    const float nz = rng::unit (rng::hash64 (0xC0u + (uint32_t) c, i)) * 2.0f - 1.0f;
    const float hit = beat < 0.08 ? (float) std::exp (-beat * 60.0) * nz * 0.5f : 0.0f;
    const double f0 = 196.0 * std::pow (2.0, std::floor (std::fmod (t * 2.0, 5.0)) / 12.0);
    double voice = 0;
    for (int k = 1; k <= 5; ++k) voice += std::sin (2.0 * 3.141592653589793 * f0 * k * t) / k;
    return hit + (float) voice * 0.12f;
}

float rmsDb (const std::vector<float>& l, const std::vector<float>& r, size_t from, size_t to)
{
    double e = 0;
    to = std::min (to, l.size());
    for (size_t i = from; i < to; ++i) e += (double) l[i] * l[i] + (double) r[i] * r[i];
    const double ms = e / (double) std::max<size_t> (1, (to - from) * 2);
    return (float) (10.0 * std::log10 (ms + 1.0e-20));
}

bool idEnds (int pid, const char* tail) { return juce::String (spec (pid).id).endsWith (tail); }
bool idIs (int pid, const char* id)     { return juce::String (spec (pid).id) == id; }

/** A module's natural place in a chain (lower comes first). */
int chainRank (int type)
{
    switch (type)
    {
        case MT_Revenant:    return 0;    // first: everything after it haunts the returning phrase
        case MT_Rigor:       return 1;
        case MT_Shroud:      return 2;
        case MT_Wither:      return 3;
        case MT_Banshee:     return 4;
        case MT_Apparition:  return 5;
        case MT_Poltergeist: return 6;
        case MT_Phantasm:    return 7;
        case MT_Haze:        return 8;
        case MT_Pulse:       return 9;
        case MT_Breath:      return 10;
        case MT_Echo:        return 11;
        case MT_Veil:        return 12;
        case MT_Ectoplasm:   return 13;
        case MT_Crypt:       return 14;
        case MT_Tether:      return 15;   // last: width of everything
        default:             return 16;
    }
}

/** Draws one parameter of an unlocked module, around its default, within tamed limits. */
float drawParam (int pid, float current, rng::Rand& r)
{
    const auto& s = spec (pid);
    const auto range = rangeFor (pid);
    // Left exactly as they are: quality and oversampling (CPU and latency are the user's
    // call), Freeze (an infinite hold is never a surprise), the Breath source (the Key
    // may not be routed).
    if (idEnds (pid, "_quality") || idIs (pid, "wi_os") || idIs (pid, "ecto_freeze") || idIs (pid, "br_source")
        || idIs (pid, "wi_trim") || idIs (pid, "sh_dj"))
        return idIs (pid, "ecto_freeze") || idIs (pid, "sh_dj") ? s.def : current;

    if (s.kind == Kind::Choice)
    {
        const int count = choicesFor (pid).size();
        if (idEnds (pid, "_feed"))   // mostly the whole signal
        {
            const float x = r.next01();
            return x < 0.75f ? 0.0f : (x < 0.875f ? 1.0f : 2.0f);
        }
        if (idIs (pid, "rv_length"))  return (float) (int) (r.next01() * 3.0f);   // 1 Beat .. 1 Bar
        return r.next01() < 0.5f ? s.def : (float) std::min (count - 1, (int) (r.next01() * (float) count));
    }
    if (s.kind != Kind::Float) return s.def;   // switches and counts stay at their defaults
    if (idIs (pid, "rv_repeats")) return 1.0f + (float) (int) (r.next01() * 2.0f);   // 1 or 2 returns

    const float def = range.convertTo0to1 (s.def);
    float v;
    if (idEnds (pid, "_mix"))
        v = s.def >= 0.9f ? 0.6f + 0.4f * r.next01()      // processors (Shroud, Tether, Rigor): mostly wet
                          : 0.2f + 0.4f * r.next01();      // effects: a blend
    else
        v = def + r.nextBi() * 0.35f;
    v = std::clamp (v, 0.02f, 0.98f);
    // Tamed: feedback far from runaway, decays and drive moderate, resonance and screams kept polite.
    if (juce::String (s.id).contains ("feedback")) v = std::min (v, 0.55f);
    if (idIs (pid, "ecto_decay") || idIs (pid, "cr_decay")) v = std::min (v, 0.7f);
    if (idIs (pid, "wi_drive") || idIs (pid, "sh_reso") || idIs (pid, "sh_drive") || idIs (pid, "bn_shriek")
        || idIs (pid, "bn_whisper") || idIs (pid, "pg_chaos")) v = std::min (v, 0.6f);
    return range.convertFrom0to1 (v);
}

/** Sets Output so the sound sits at the input's level (measured on the programme). */
std::unique_ptr<Engine> makeEngine (std::array<std::atomic<float>, NUM_PARAMS>& values, const std::vector<float>& plain)
{
    for (int i = 0; i < NUM_PARAMS; ++i) values[(size_t) i].store (plain[(size_t) i]);
    auto e = std::make_unique<Engine>();
    e->attach (values.data());
    e->prepare (kSr, kBlock);
    return e;
}
} // namespace

ConjureMeasure measureSound (const std::vector<float>& plain, bool withSilence)
{
    std::array<std::atomic<float>, NUM_PARAMS> values;
    auto engine = makeEngine (values, plain);
    const auto music = (int64_t) (kMusicSeconds * kSr);
    const auto total = music + (withSilence ? (int64_t) (kSilenceSeconds * kSr) : 0);
    std::vector<float> outL, outR, inL, inR;
    outL.reserve ((size_t) total); outR.reserve ((size_t) total);
    float l[kBlock], r[kBlock];
    ConjureMeasure m;
    for (int64_t pos = 0; pos < total; pos += kBlock)
    {
        const int n = (int) std::min<int64_t> (kBlock, total - pos);
        for (int i = 0; i < n; ++i)
        {
            const bool on = pos + i < music;
            l[i] = on ? programme (pos + i, 0) : 0.0f;
            r[i] = on ? programme (pos + i, 1) : 0.0f;
            if (on) { inL.push_back (l[i]); inR.push_back (r[i]); }
        }
        TransportInfo t;
        t.playing = true;
        t.hasBpm = true; t.bpm = 120.0;
        t.hasPpq = true; t.ppq = (double) pos / kSr * 2.0;
        t.hasSamplePos = true; t.samplePos = pos;
        engine->process (l, r, n, t);
        for (int i = 0; i < n; ++i)
        {
            m.finite &= std::isfinite (l[i]) && std::isfinite (r[i]);
            m.peak = std::max (m.peak, std::max (std::abs (l[i]), std::abs (r[i])));
            outL.push_back (l[i]); outR.push_back (r[i]);
        }
    }
    // Level over the music after the first half second (latency, attack of the effects).
    const auto from = (size_t) (0.5 * kSr);
    m.levelDb = rmsDb (outL, outR, from, (size_t) music) - rmsDb (inL, inR, from, (size_t) music);
    if (withSilence) m.tailDb = rmsDb (outL, outR, (size_t) (total - (int64_t) kSr), (size_t) total);
    return m;
}

ConjureResult conjure (const ConjureRequest& req)
{
    ConjureResult result;
    result.plain = req.current;
    if ((int) req.current.size() != NUM_PARAMS) return result;

    for (int attempt = 0; attempt < 8; ++attempt)
    {
        rng::Rand r (rng::hash (req.seed, 0xC0A7u + (uint32_t) attempt));
        auto v = req.current;
        // Each attempt redraws; later attempts lean on simpler chains.
        const float calm = (float) attempt / 8.0f;

        // ---- 1. The chain ------------------------------------------------------
        std::array<int, kNumSlots> types {};
        for (int s = 0; s < kNumSlots; ++s) types[(size_t) s] = (int) std::lround (v[(size_t) slotTypePid (s)]);
        if (req.newChain)
        {
            std::vector<int> keep, spirit, body;
            for (int s = 0; s < kNumSlots; ++s)
                if (req.locked[(size_t) s] && types[(size_t) s] > MT_None) keep.push_back (types[(size_t) s]);
            for (int t = 1; t < MT_Count; ++t)
                if (std::find (keep.begin(), keep.end(), t) == keep.end())
                    (moduleInfo (t).spirit ? spirit : body).push_back (t);
            auto pick = [&r] (std::vector<int>& from, int count, std::vector<int>& into)
            {
                for (int k = 0; k < count && ! from.empty(); ++k)
                {
                    const auto at = (size_t) std::min ((int) from.size() - 1, (int) (r.next01() * (float) from.size()));
                    into.push_back (from[at]);
                    from.erase (from.begin() + (long) at);
                }
            };
            std::vector<int> drawn;
            pick (spirit, 1 + (r.next01() < 0.45f - calm ? 1 : 0), drawn);
            pick (body, 1 + (int) (r.next01() * (2.99f - 2.0f * calm)), drawn);
            std::sort (drawn.begin(), drawn.end(), [] (int a, int b) { return chainRank (a) < chainRank (b); });
            // Locked slots stay put; the drawn modules fill the other slots in order.
            size_t next = 0;
            for (int s = 0; s < kNumSlots; ++s)
            {
                if (req.locked[(size_t) s]) continue;
                types[(size_t) s] = next < drawn.size() ? drawn[next++] : MT_None;
                v[(size_t) slotTypePid (s)] = (float) types[(size_t) s];
                v[(size_t) slotBypassPid (s)] = 0.0f;
            }
        }

        // ---- 2. Settings of every unlocked module ------------------------------
        std::vector<int> fresh;   // module types Conjure may change
        for (int s = 0; s < kNumSlots; ++s)
            if (! req.locked[(size_t) s] && types[(size_t) s] > MT_None) fresh.push_back (types[(size_t) s]);
        for (int t : fresh)
            for (int pid : paramsForModule (t))
                v[(size_t) pid] = drawParam (pid, req.current[(size_t) pid], r);

        // ---- 3. Globals and (for a new chain) gentle mod routes -----------------
        v[GL_MIX] = 1.0f;
        v[GL_OUTPUT] = 0.0f;
        v[GL_OUIJA_ON] = 0.0f;      // the corners belong to the old sound
        v[GL_OUIJA_SPIRIT] = 0.0f;
        if (req.newChain)
        {
            v[GL_TILT] = r.nextBi() * 1.5f;
            v[GL_ROOM_X] = r.nextBi() * 0.3f;
            v[GL_ROOM_DEPTH] = r.next01() * 0.35f;
            v[GL_MANIFEST] = 0.0f;
            v[GL_AFTERLIFE] = 0.0f;
            // Routes into modules Conjure replaced are cleared; routes into locked modules stay.
            for (int k = 0; k < kNumRoutes; ++k)
            {
                const int dstIdx = (int) std::lround (v[(size_t) routePid (k, 1)]);
                const auto& dsts = modDestinations();
                const int dst = dstIdx > 0 && dstIdx < (int) dsts.size() ? dsts[(size_t) dstIdx] : -1;
                const int owner = dst >= 0 ? spec (dst).module : 0;
                bool keepRoute = false;
                for (int s = 0; s < kNumSlots; ++s)
                    keepRoute |= req.locked[(size_t) s] && owner > 0 && types[(size_t) s] == owner;
                if (! keepRoute)
                    for (int f = 0; f < 4; ++f) v[(size_t) routePid (k, f)] = f == 1 ? 0.0f : spec (routePid (k, f)).def;
            }
            // One or two routes from a slow source onto a morphable control of a fresh module.
            const int wanted = r.next01() < 0.5f - calm ? 2 : 1;
            int added = 0;
            for (int k = 0; k < kNumRoutes && added < wanted && ! fresh.empty(); ++k)
            {
                if (std::lround (v[(size_t) routePid (k, 1)]) != 0) continue;   // in use (locked)
                const int t = fresh[(size_t) std::min ((int) fresh.size() - 1, (int) (r.next01() * (float) fresh.size()))];
                std::vector<int> targets;
                for (int pid : paramsForModule (t))
                    if (isModDestination (pid) && ! idEnds (pid, "_mix") && spec (pid).kind == Kind::Float) targets.push_back (pid);
                if (targets.empty()) continue;
                const int dst = targets[(size_t) std::min ((int) targets.size() - 1, (int) (r.next01() * (float) targets.size()))];
                static const int sources[] = { MS_W1, MS_W2, MS_W3, MS_Ritual, MS_EVP };
                const int src = sources[std::min (4, (int) (r.next01() * 5.0f))];
                v[(size_t) routePid (k, 0)] = (float) src;
                v[(size_t) routePid (k, 1)] = (float) destIndexForParam (dst);
                v[(size_t) routePid (k, 2)] = (r.next01() < 0.5f ? -1.0f : 1.0f) * (0.15f + 0.2f * r.next01());
                v[(size_t) routePid (k, 3)] = 0.0f;
                if (src == MS_Ritual)
                {
                    // A fresh pattern: 1/16 or 1/8, 8 or 16 steps.
                    v[RT_RATE] = r.next01() < 0.5f ? 2.0f : 4.0f;
                    v[RT_STEPS] = r.next01() < 0.5f ? 8.0f : 16.0f;
                    v[RT_GLIDE] = r.next01() * 0.4f;
                    for (int st = 0; st < kRitualSteps; ++st) v[(size_t) ritualStepPid (st)] = r.next01();
                }
                ++added;
            }
        }

        // ---- 4. Level: render, match, verify -----------------------------------
        ++result.attempts;
        const auto first = measureSound (v, true);
        // Rejected: anything not finite, or sound still going 5-6 s into the silence
        // (a runaway, or a tail that will not stop), or nearly silent.
        if (! first.finite || first.tailDb > -45.0f || first.levelDb < -30.0f) continue;
        v[GL_OUTPUT] = std::clamp (-first.levelDb, -18.0f, 9.0f);
        auto check = measureSound (v, false);
        // The limiter (and saturation) can make the change not quite linear: one correction.
        if (std::abs (check.levelDb) > 1.0f)
        {
            v[GL_OUTPUT] = std::clamp (v[GL_OUTPUT] - check.levelDb, -18.0f, 9.0f);
            check = measureSound (v, false);
        }
        if (! check.finite || std::abs (check.levelDb) > 2.0f || check.peak > 1.0f) continue;
        result.plain = v;
        result.levelDb = check.levelDb;
        result.ok = true;
        return result;
    }
    return result;
}
} // namespace ghost

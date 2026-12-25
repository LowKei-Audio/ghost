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
        case MT_Grave:       return 2;    // tone before the dynamics and the colour
        case MT_Casket:      return 3;
        case MT_Shroud:      return 4;
        case MT_Wither:      return 5;
        case MT_Banshee:     return 6;
        case MT_Hollow:      return 6;    // 1.6: rings in tune, before the movement and the space
        case MT_Apparition:  return 7;
        case MT_Poltergeist: return 8;
        case MT_Knocker:     return 8;    // 1.7: knocks on the coloured sound
        case MT_Medium:      return 7;    // 1.8: speaks first, then everything colours it
        case MT_Shade:       return 13;   // 1.8: shifts the coloured sound, before the spaces
        case MT_Specter:     return 14;   // 1.9: an echo, beside Echo
        case MT_Ascension:   return 18;   // 1.9: a space, beside Crypt
        case MT_Relic:       return 3;    // 1.10: the source, aged, before the colour
        case MT_Vortex:      return 12;   // 1.10: a cabinet, after the colour, before the spaces
        case MT_Phantasm:    return 9;
        case MT_Haze:        return 10;
        case MT_Doppelganger:return 11;   // 1.5: the double of the coloured sound
        case MT_Pulse:       return 12;
        case MT_Breath:      return 13;
        case MT_Echo:        return 14;
        case MT_Veil:        return 15;
        case MT_Wraith:      return 16;   // 1.5: the swell before the space
        case MT_Limbo:       return 16;   // 1.7: the cloud before the space
        case MT_Ectoplasm:   return 17;
        case MT_Crypt:       return 18;
        case MT_Tether:      return 19;   // last: width of everything
        default:             return 20;
    }
}

/** The highest normalised value Conjure and Mutate draw for a control (1 = no cap). */
float tameCap (int pid, int style)
{
    // Tamed: feedback far from runaway, decays and drive moderate, resonance and screams kept polite.
    // Ambient lets the tails and the feedback run longer (the tail check still applies).
    if (juce::String (spec (pid).id).contains ("feedback")) return style == CS_Ambient ? 0.65f : 0.55f;
    if (idIs (pid, "ecto_decay") || idIs (pid, "cr_decay")) return style == CS_Ambient ? 0.85f : 0.7f;
    if (idIs (pid, "wi_drive") || idIs (pid, "sh_reso") || idIs (pid, "sh_drive") || idIs (pid, "bn_shriek")
        || idIs (pid, "bn_whisper") || idIs (pid, "pg_chaos")) return style == CS_LoFi && idIs (pid, "wi_drive") ? 0.75f : 0.6f;
    if (idIs (pid, "ck_ratio")) return 0.8f;    // up to about 12:1
    return 1.0f;
}

/** 1.4: how strongly a Style favours a module (1 = as Any; higher is likelier). */
float styleWeight (int style, int type)
{
    struct W { int type; float w; };
    static const std::vector<W> haunted { { MT_Ectoplasm, 4 }, { MT_Apparition, 3 }, { MT_Revenant, 3 }, { MT_Veil, 3 }, { MT_Banshee, 2 },
                                          { MT_Phantasm, 2 }, { MT_Crypt, 4 }, { MT_Echo, 2 }, { MT_Pulse, 0.3f }, { MT_Breath, 0.3f },
                                          { MT_Rigor, 0.3f }, { MT_Casket, 0.3f }, { MT_Grave, 0.5f }, { MT_Tether, 0.5f }, { MT_Wither, 0.6f },
                                          { MT_Wraith, 3 }, { MT_Doppelganger, 2 }, { MT_Hollow, 2 }, { MT_Limbo, 3 }, { MT_Shade, 2 }, { MT_Medium, 1 },
                                          { MT_Ascension, 3 }, { MT_Specter, 2 }, { MT_Relic, 1.5f }, { MT_Vortex, 1 } };
    static const std::vector<W> lofi { { MT_Wither, 8 }, { MT_Veil, 4 }, { MT_Poltergeist, 3 }, { MT_Shroud, 3 }, { MT_Haze, 3 }, { MT_Echo, 2 },
                                       { MT_Grave, 2 }, { MT_Casket, 2 }, { MT_Ectoplasm, 0.3f }, { MT_Crypt, 0.8f }, { MT_Banshee, 0.5f }, { MT_Knocker, 2 },
                                       { MT_Relic, 6 }, { MT_Vortex, 2 } };
    static const std::vector<W> ambient { { MT_Ectoplasm, 4 }, { MT_Apparition, 3 }, { MT_Crypt, 6 }, { MT_Echo, 4 }, { MT_Haze, 3 }, { MT_Phantasm, 2 },
                                          { MT_Poltergeist, 0.2f }, { MT_Pulse, 0.3f }, { MT_Rigor, 0.2f }, { MT_Casket, 0.3f }, { MT_Wither, 0.4f },
                                          { MT_Breath, 0.3f }, { MT_Wraith, 2 }, { MT_Hollow, 3 }, { MT_Limbo, 4 }, { MT_Knocker, 0.2f }, { MT_Shade, 2 },
                                          { MT_Ascension, 5 }, { MT_Specter, 3 }, { MT_Relic, 0.5f } };
    static const std::vector<W> rhythmic { { MT_Pulse, 6 }, { MT_Breath, 4 }, { MT_Poltergeist, 4 }, { MT_Rigor, 5 }, { MT_Echo, 3 }, { MT_Revenant, 2 },
                                           { MT_Casket, 2 }, { MT_Shroud, 2 }, { MT_Ectoplasm, 0.3f }, { MT_Crypt, 0.6f }, { MT_Wraith, 2 }, { MT_Knocker, 5 }, { MT_Specter, 2 },
                                           { MT_Vortex, 0.3f }, { MT_Relic, 0.4f } };
    static const std::vector<W> vocal { { MT_Banshee, 14 }, { MT_Apparition, 3 }, { MT_Haze, 3 }, { MT_Echo, 3 }, { MT_Crypt, 3 }, { MT_Casket, 3 },
                                        { MT_Grave, 3 }, { MT_Veil, 1.5f }, { MT_Poltergeist, 0.3f }, { MT_Pulse, 0.3f }, { MT_Breath, 0.3f },
                                        { MT_Doppelganger, 3 }, { MT_Vortex, 1 } };
    const std::vector<W>* t = nullptr;
    switch (style)
    {
        case CS_Haunted:  t = &haunted; break;
        case CS_LoFi:     t = &lofi; break;
        case CS_Ambient:  t = &ambient; break;
        case CS_Rhythmic: t = &rhythmic; break;
        case CS_Vocal:    t = &vocal; break;
        default:          return 1.0f;
    }
    for (const auto& w : *t) if (w.type == type) return w.w;
    return 1.0f;
}

/** 1.4: a Style's say on one choice (-1: no say, draw as usual). */
float styleChoice (int style, int pid, rng::Rand& r)
{
    const float x = r.next01();
    switch (style)
    {
        case CS_LoFi:
            if (pid == WI_MODE) return x < 0.5f ? 0.0f : 3.0f;              // Tape or Crush
            if (pid == EO_MODE) return 1.0f;                                // Tape echo
            if (pid == VE_MODE) return x < 0.6f ? 3.0f : 0.0f;              // Old Radio, or the next room
            break;
        case CS_Ambient:
            if (pid == CR_TYPE) return x < 0.6f ? 2.0f : 1.0f;              // Hall or Plate
            if (pid == HZ_MODE) return x < 0.5f ? 1.0f : 0.0f;              // Ensemble or Chorus
            break;
        case CS_Rhythmic:
            if (pid == PU_MODE) return x < 0.6f ? 2.0f : (x < 0.8f ? 0.0f : 1.0f);   // mostly the gate
            if (pid == EO_SYNC) return x < 0.5f ? 7.0f : 6.0f;              // 1/8D or 1/8
            break;
        case CS_Vocal:
            if (pid == AP_FORMANT) return 1.0f;                             // pitch without chipmunks
            if (pid == CR_TYPE) return x < 0.6f ? 1.0f : 0.0f;              // Plate or Room
            break;
        default: break;
    }
    return -1.0f;
}

/** Draws one parameter of an unlocked module, around its default, within tamed limits. */
float drawParam (int pid, float current, rng::Rand& r, int style = CS_Any)
{
    const auto& s = spec (pid);
    const auto range = rangeFor (pid);
    // Left exactly as they are: quality and oversampling (CPU and latency are the user's
    // call), Freeze (an infinite hold is never a surprise), the Breath source (the Key
    // may not be routed).
    // 1.4: Casket's Detect stays as it is (the Key may not be routed), its gain at 0 dB
    // (Auto Makeup gives back the level), Grave's Output at 0 dB (the Output matches).
    if (idEnds (pid, "_quality") || idIs (pid, "wi_os") || idIs (pid, "ecto_freeze") || idIs (pid, "lb_freeze") || idIs (pid, "kn_hold") || idIs (pid, "md_mode") || idIs (pid, "as_freeze") || idIs (pid, "md_carrier") || idIs (pid, "rl_follow") || idIs (pid, "br_source")
        || idIs (pid, "wi_trim") || idIs (pid, "sh_dj") || idIs (pid, "ck_key") || idIs (pid, "ck_makeup") || idIs (pid, "gv_out")
        || idIs (pid, "hl_mode"))
        return idIs (pid, "ecto_freeze") || idIs (pid, "lb_freeze") || idIs (pid, "kn_hold") || idIs (pid, "md_mode") || idIs (pid, "as_freeze") || idIs (pid, "md_carrier") || idIs (pid, "rl_follow") || idIs (pid, "sh_dj") || idIs (pid, "ck_makeup") || idIs (pid, "gv_out") ? s.def : current;
    if (const float c = styleChoice (style, pid, r); c >= 0.0f) return c;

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
        v = s.def >= 0.9f ? 0.6f + 0.4f * r.next01()                  // processors (Shroud, Tether, Rigor, Casket, Grave): mostly wet
                          : (style == CS_Ambient ? 0.35f + 0.35f * r.next01()   // Ambient: wetter
                                                 : 0.2f + 0.4f * r.next01());   // effects: a blend
    else if (idEnds (pid, "_gain"))
        v = def + r.nextBi() * 0.2f;                                   // Grave: +-6 dB at most
    else
        v = def + r.nextBi() * 0.35f;
    v = std::clamp (v, 0.02f, 0.98f);
    return range.convertFrom0to1 (std::min (v, tameCap (pid, style)));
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

juce::StringArray conjureStyleNames() { return { "Any", "Haunted", "Lo-Fi", "Ambient", "Rhythmic", "Vocal", "Favourites" }; }
juce::StringArray mutateAmountNames() { return { "Subtle", "Medium", "Wild" }; }

namespace
{
/** A fresh pattern for a Ritual lane: 1/16 or 1/8, 8, 12 or 16 steps; Rhythmic adds Chance. */
void drawRitualLane (std::vector<float>& v, int lane, int style, rng::Rand& r)
{
    v[(size_t) ritualLaneRatePid (lane)] = r.next01() < 0.5f ? 2.0f : 4.0f;
    const float x = r.next01();
    v[(size_t) ritualLaneStepsPid (lane)] = lane == 1 && x < 0.5f ? 12.0f : (x < 0.75f ? 16.0f : 8.0f);
    v[(size_t) ritualLaneGlidePid (lane)] = r.next01() * (style == CS_Rhythmic ? 0.15f : 0.4f);
    for (int st = 0; st < kRitualSteps; ++st)
    {
        v[(size_t) ritualLaneStepPid (lane, st)] = r.next01();
        v[(size_t) ritualLaneChancePid (lane, st)] = style == CS_Rhythmic && r.next01() < 0.4f ? 0.5f + 0.4f * r.next01() : 1.0f;
    }
}

/** Mutate: every unlocked module's controls nudged by `amount` (normalised), within the
    same tamed limits (never pushed past them, though a control already past one stays). */
void mutateValues (std::vector<float>& v, const ConjureRequest& req, float amount, rng::Rand& r)
{
    for (int s = 0; s < kNumSlots; ++s)
    {
        const int t = (int) std::lround (req.current[(size_t) slotTypePid (s)]);
        if (req.locked[(size_t) s] || t <= MT_None || t >= MT_Count) continue;
        for (int pid : paramsForModule (t))
        {
            const auto& sp = spec (pid);
            const float cur = req.current[(size_t) pid];
            if (idEnds (pid, "_quality") || idEnds (pid, "_feed") || idIs (pid, "wi_os") || idIs (pid, "ecto_freeze")
                || idIs (pid, "br_source") || idIs (pid, "ck_key") || idIs (pid, "sh_dj") || idIs (pid, "hl_mode"))
                continue;
            if (sp.kind == Kind::Choice)
            {
                if (r.next01() < amount * 0.6f)
                    v[(size_t) pid] = (float) std::min (choicesFor (pid).size() - 1, (int) (r.next01() * (float) choicesFor (pid).size()));
                continue;
            }
            if (sp.kind != Kind::Float) continue;
            const auto range = rangeFor (pid);
            const float c01 = range.convertTo0to1 (cur);
            float n01 = std::clamp (c01 + r.nextBi() * amount * (idEnds (pid, "_gain") ? 0.6f : 1.0f), 0.0f, 1.0f);
            n01 = std::min (n01, std::max (c01, tameCap (pid, req.style)));
            v[(size_t) pid] = range.convertFrom0to1 (n01);
        }
    }
    // The routes' depths breathe too, and a Ritual lane that drives a route.
    bool laneUsed[kRitualLanes] {};
    for (int k = 0; k < kNumRoutes; ++k)
    {
        if (std::lround (v[(size_t) routePid (k, 1)]) == 0) continue;
        auto& amt = v[(size_t) routePid (k, 2)];
        amt = std::clamp (amt + r.nextBi() * amount * 0.5f, -1.0f, 1.0f);
        const int src = (int) std::lround (v[(size_t) routePid (k, 0)]);
        for (int lane = 0; lane < kRitualLanes; ++lane) laneUsed[lane] |= src == ritualLaneSource (lane);
    }
    for (int lane = 0; lane < kRitualLanes; ++lane)
        if (laneUsed[lane])
            for (int st = 0; st < kRitualSteps; ++st)
            {
                auto& x = v[(size_t) ritualLaneStepPid (lane, st)];
                x = std::clamp (x + r.nextBi() * amount, 0.0f, 1.0f);
            }
}

ConjureResult mutateSound (const ConjureRequest& req)
{
    ConjureResult result;
    result.plain = req.current;
    static const float kAmount[] = { 0.08f, 0.18f, 0.35f };
    const float base = kAmount[std::clamp (req.mutateAmount, 0, 2)];
    // The sound before, as it plays (its own Output and Mix): the level to keep.
    const auto before = measureSound (req.current, true);
    if (! before.finite) return result;
    const float tailLimit = std::max (-45.0f, before.tailDb + 6.0f);   // a long sound may stay long, not get longer
    for (int attempt = 0; attempt < 8; ++attempt)
    {
        rng::Rand r (rng::hash (req.seed, 0x3A7Eu + (uint32_t) attempt));
        auto v = req.current;
        mutateValues (v, req, base * std::pow (0.8f, (float) attempt), r);   // each retry a little gentler
        ++result.attempts;
        const auto first = measureSound (v, true);
        if (! first.finite || first.tailDb > tailLimit || first.levelDb < -40.0f) continue;
        const auto outRange = rangeFor (GL_OUTPUT);
        v[GL_OUTPUT] = std::clamp (v[GL_OUTPUT] + before.levelDb - first.levelDb, outRange.start, outRange.end);
        auto check = measureSound (v, false);
        if (std::abs (check.levelDb - before.levelDb) > 1.0f)
        {
            v[GL_OUTPUT] = std::clamp (v[GL_OUTPUT] + before.levelDb - check.levelDb, outRange.start, outRange.end);
            check = measureSound (v, false);
        }
        if (! check.finite || std::abs (check.levelDb - before.levelDb) > 2.0f || check.peak > 1.0f) continue;
        result.plain = v;
        result.levelDb = check.levelDb - before.levelDb;
        result.ok = true;
        return result;
    }
    return result;
}
/** Dice (1.6): one slot's module gets freshly drawn settings (as Conjure draws them, in the
    Style); everything else stays, and the sound keeps the level it had. */
ConjureResult diceSound (const ConjureRequest& req)
{
    ConjureResult result;
    result.plain = req.current;
    const int slot = req.diceSlot;
    const int type = (int) std::lround (req.current[(size_t) slotTypePid (slot)]);
    if (type <= MT_None || type >= MT_Count) return result;
    const auto before = measureSound (req.current, true);
    if (! before.finite) return result;
    const float tailLimit = std::max (-45.0f, before.tailDb + 6.0f);
    for (int attempt = 0; attempt < 8; ++attempt)
    {
        rng::Rand r (rng::hash (req.seed, 0xD1CEu + (uint32_t) attempt));
        auto v = req.current;
        // 1.7: Favourites: the module's settings from a starred preset that uses it.
        std::vector<int> withType;
        if (req.style == CS_Favourites)
            for (int f = 0; f < (int) req.favourites.size(); ++f)
                for (int s = 0; s < kNumSlots; ++s)
                    if ((int) req.favourites[(size_t) f].size() == NUM_PARAMS
                        && (int) std::lround (req.favourites[(size_t) f][(size_t) slotTypePid (s)]) == type) { withType.push_back (f); break; }
        if (! withType.empty())
        {
            const auto& fav = req.favourites[(size_t) withType[(size_t) std::min ((int) withType.size() - 1, (int) (r.next01() * (float) withType.size()))]];
            for (int pid : paramsForModule (type)) v[(size_t) pid] = fav[(size_t) pid];
        }
        else
            for (int pid : paramsForModule (type)) v[(size_t) pid] = drawParam (pid, req.current[(size_t) pid], r, req.style == CS_Favourites ? CS_Any : req.style);
        ++result.attempts;
        const auto first = measureSound (v, true);
        if (! first.finite || first.tailDb > tailLimit || first.levelDb < -40.0f) continue;
        const auto outRange = rangeFor (GL_OUTPUT);
        v[GL_OUTPUT] = std::clamp (v[GL_OUTPUT] + before.levelDb - first.levelDb, outRange.start, outRange.end);
        auto check = measureSound (v, false);
        if (std::abs (check.levelDb - before.levelDb) > 1.0f)
        {
            v[GL_OUTPUT] = std::clamp (v[GL_OUTPUT] + before.levelDb - check.levelDb, outRange.start, outRange.end);
            check = measureSound (v, false);
        }
        if (! check.finite || std::abs (check.levelDb - before.levelDb) > 2.0f || check.peak > 1.0f) continue;
        result.plain = v;
        result.levelDb = check.levelDb - before.levelDb;
        result.ok = true;
        return result;
    }
    return result;
}
/** 1.7: Favourites. One starred preset (picked by the seed), its locked slots kept from the
    sound now, then a Medium Mutate around it, matched to the preset's own level. */
ConjureResult fromFavourite (const ConjureRequest& req, const std::vector<const std::vector<float>*>& favs)
{
    rng::Rand pick (rng::hash (req.seed, 0xFA70u));
    auto base = *favs[(size_t) std::min ((int) favs.size() - 1, (int) (pick.next01() * (float) favs.size()))];
    // Locked slots keep their module, its settings and its bypass; a favourite's other slot
    // with the same module is emptied (a module runs once).
    for (int s = 0; s < kNumSlots; ++s)
    {
        if (! req.locked[(size_t) s]) continue;
        const int type = (int) std::lround (req.current[(size_t) slotTypePid (s)]);
        for (int o = 0; o < kNumSlots; ++o)
            if (o != s && ! req.locked[(size_t) o] && (int) std::lround (base[(size_t) slotTypePid (o)]) == type) base[(size_t) slotTypePid (o)] = (float) MT_None;
        base[(size_t) slotTypePid (s)] = req.current[(size_t) slotTypePid (s)];
        base[(size_t) slotBypassPid (s)] = req.current[(size_t) slotBypassPid (s)];
        if (type > MT_None && type < MT_Count)
            for (int pid : paramsForModule (type)) base[(size_t) pid] = req.current[(size_t) pid];
    }
    auto m = req;
    m.current = std::move (base);
    m.current[GL_BPM] = req.current[GL_BPM];
    m.mutate = true;
    m.mutateAmount = 1;
    m.style = CS_Any;
    auto result = mutateSound (m);
    if (! result.ok) { result.plain = m.current; result.ok = true; result.levelDb = 0.0f; }   // the favourite as it is
    return result;
}
} // namespace

ConjureResult conjure (const ConjureRequest& req)
{
    ConjureResult result;
    result.plain = req.current;
    if ((int) req.current.size() != NUM_PARAMS) return result;
    if (req.mutate) return mutateSound (req);
    if (req.diceSlot >= 0 && req.diceSlot < kNumSlots) return diceSound (req);
    int style = std::clamp (req.style, 0, (int) CS_Count - 1);
    if (style == CS_Favourites)
    {
        std::vector<const std::vector<float>*> favs;
        for (const auto& f : req.favourites) if ((int) f.size() == NUM_PARAMS) favs.push_back (&f);
        if (favs.empty()) style = CS_Any;   // nothing starred: draw as Any
        else return fromFavourite (req, favs);
    }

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
            // A weighted draw without replacement: the Style's favourites come up more often.
            auto pick = [&r, style] (std::vector<int>& from, int count, std::vector<int>& into)
            {
                for (int k = 0; k < count && ! from.empty(); ++k)
                {
                    float total = 0;
                    for (int t : from) total += styleWeight (style, t);
                    float x = r.next01() * total;
                    size_t at = from.size() - 1;
                    for (size_t j = 0; j < from.size(); ++j)
                    {
                        x -= styleWeight (style, from[j]);
                        if (x < 0.0f) { at = j; break; }
                    }
                    into.push_back (from[at]);
                    from.erase (from.begin() + (long) at);
                }
            };
            const float twoSpirits = style == CS_Haunted || style == CS_Vocal ? 0.75f : (style == CS_LoFi || style == CS_Rhythmic ? 0.25f : 0.45f);
            const int minBody = style == CS_LoFi || style == CS_Rhythmic ? 2 : 1;
            std::vector<int> drawn;
            pick (spirit, 1 + (r.next01() < twoSpirits - calm ? 1 : 0), drawn);
            pick (body, std::max (minBody - (attempt >= 6 ? 1 : 0), 1 + (int) (r.next01() * (2.99f - 2.0f * calm))), drawn);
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
                v[(size_t) pid] = drawParam (pid, req.current[(size_t) pid], r, style);

        // ---- 3. Globals and (for a new chain) gentle mod routes -----------------
        v[GL_MIX] = 1.0f;
        v[GL_OUTPUT] = 0.0f;
        v[GL_OUIJA_ON] = 0.0f;      // the corners belong to the old sound
        v[GL_OUIJA_SPIRIT] = 0.0f;
        if (req.newChain)
        {
            v[GL_TILT] = r.nextBi() * 1.5f;
            v[GL_ROOM_X] = r.nextBi() * 0.3f;
            v[GL_ROOM_DEPTH] = r.next01() * (style == CS_Ambient || style == CS_Haunted ? 0.5f : 0.35f);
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
            // Rhythmic always moves with a Ritual lane; Ambient prefers the slow Wanderers.
            const int wanted = style == CS_Rhythmic ? 2 : (r.next01() < 0.5f - calm ? 2 : 1);
            int added = 0;
            bool laneDrawn[kRitualLanes] {};
            for (int k = 0; k < kNumRoutes && added < wanted && ! fresh.empty(); ++k)
            {
                if (std::lround (v[(size_t) routePid (k, 1)]) != 0) continue;   // in use (locked)
                const int t = fresh[(size_t) std::min ((int) fresh.size() - 1, (int) (r.next01() * (float) fresh.size()))];
                std::vector<int> targets;
                for (int pid : paramsForModule (t))
                    if (isModDestination (pid) && ! idEnds (pid, "_mix") && ! idIs (pid, "ck_makeup") && ! idIs (pid, "gv_out")
                        && spec (pid).kind == Kind::Float) targets.push_back (pid);
                if (targets.empty()) continue;
                const int dst = targets[(size_t) std::min ((int) targets.size() - 1, (int) (r.next01() * (float) targets.size()))];
                static const int anySources[] = { MS_W1, MS_W2, MS_W3, MS_Ritual, MS_Ritual2, MS_EVP };
                static const int rhythmicSources[] = { MS_Ritual, MS_Ritual2 };
                static const int ambientSources[] = { MS_W1, MS_W2, MS_W1, MS_W2, MS_Ritual, MS_EVP };
                const int src = style == CS_Rhythmic ? rhythmicSources[std::min (1, (int) (r.next01() * 2.0f))]
                              : style == CS_Ambient ? ambientSources[std::min (5, (int) (r.next01() * 6.0f))]
                                                    : anySources[std::min (5, (int) (r.next01() * 6.0f))];
                v[(size_t) routePid (k, 0)] = (float) src;
                v[(size_t) routePid (k, 1)] = (float) destIndexForParam (dst);
                v[(size_t) routePid (k, 2)] = (r.next01() < 0.5f ? -1.0f : 1.0f) * (0.15f + 0.2f * r.next01());
                v[(size_t) routePid (k, 3)] = 0.0f;
                for (int lane = 0; lane < kRitualLanes; ++lane)
                    if (src == ritualLaneSource (lane) && ! laneDrawn[lane]) { drawRitualLane (v, lane, style, r); laneDrawn[lane] = true; }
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

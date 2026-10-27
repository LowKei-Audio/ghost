#include "RoomView.h"

namespace ghost
{
namespace
{
// Soft fog sprites, generated once from fractal value noise.
float noise2 (int seed, float x, float y)
{
    const int xi = (int) std::floor (x), yi = (int) std::floor (y);
    const float fx = x - (float) xi, fy = y - (float) yi;
    auto h = [seed] (int a, int b) { return rng::unit (rng::hash (rng::hash ((uint32_t) seed, (uint32_t) a), (uint32_t) b)); };
    const float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    const float a = h (xi, yi), b = h (xi + 1, yi), c = h (xi, yi + 1), d = h (xi + 1, yi + 1);
    return a + (b - a) * sx + (c - a) * sy + (a - b - c + d) * sx * sy;
}

const std::array<juce::Image, 3>& fogSprites()
{
    static const std::array<juce::Image, 3> sprites = []
    {
        std::array<juce::Image, 3> out;
        for (int s = 0; s < 3; ++s)
        {
            constexpr int size = 160;
            juce::Image img (juce::Image::ARGB, size, size, true);
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x)
                {
                    const float nx = (float) x / size, ny = (float) y / size;
                    const float dx = nx - 0.5f, dy = ny - 0.5f;
                    const float radial = juce::jlimit (0.0f, 1.0f, 1.0f - std::sqrt (dx * dx + dy * dy) * 2.0f);
                    float n = 0, amp = 0.55f, freq = 3.0f;
                    for (int o = 0; o < 4; ++o) { n += noise2 (s * 31 + o, nx * freq, ny * freq) * amp; amp *= 0.5f; freq *= 2.1f; }
                    const float a = juce::jlimit (0.0f, 1.0f, radial * radial * (n * 1.4f - 0.15f));
                    bd.setPixelColour (x, y, juce::Colours::white.withAlpha (a));
                }
            out[(size_t) s] = img;
        }
        return out;
    }();
    return sprites;
}
} // namespace

RoomView::RoomView (GhostProcessor& p) : proc (p)
{
    setOpaque (true);
    rng::Rand r (0xF06u);
    for (int i = 0; i < 12; ++i)
        puffs.push_back ({ r.next01(), 0.25f + r.next01() * 0.75f, 0.05f + r.next01() * 0.12f, r.next01() * 6.28f,
                           0.45f + r.next01() * 0.55f, i % GuiFeed::kBands, i % 3 });
}

void RoomView::resized()
{
    buildBackground();
    frame = juce::Image (juce::Image::RGB, std::max (1, getWidth()), std::max (1, getHeight()), false);
}

void RoomView::buildBackground()
{
    const int w = std::max (1, getWidth()), h = std::max (1, getHeight());
    background = juce::Image (juce::Image::RGB, w, h, true);
    juce::Graphics g (background);
    juce::ColourGradient vignette (juce::Colour (0xff121822), (float) w * 0.5f, (float) h * 0.55f,
                                   juce::Colour (0xff040507), 0.0f, 0.0f, true);
    g.setGradientFill (vignette);
    g.fillAll();
    // A faint floor in perspective gives the room depth.
    const float horizon = (float) h * 0.32f;
    g.setColour (juce::Colour (0xff1c2430).withAlpha (0.55f));
    for (int i = -8; i <= 8; ++i)
        g.drawLine ((float) w * 0.5f + (float) i * (float) w * 0.012f, horizon, (float) w * 0.5f + (float) i * (float) w * 0.16f, (float) h, 1.0f);
    for (int j = 1; j <= 7; ++j)
    {
        const float t = (float) j / 7.0f;
        const float y = horizon + ((float) h - horizon) * t * t;
        g.setColour (juce::Colour (0xff1c2430).withAlpha (0.25f + 0.3f * t));
        g.drawHorizontalLine ((int) y, 0.0f, (float) w);
    }
}

juce::Point<float> RoomView::wispPos (float x, float depth) const
{
    const float w = (float) getWidth(), h = (float) getHeight();
    const float near = h * 0.82f, far = h * 0.36f;
    const float y = near + (far - near) * depth;
    // Perspective: the far wall is narrower.
    const float halfWidth = w * (0.42f - 0.2f * depth);
    return { w * 0.5f + x * halfWidth, y };
}

float RoomView::wispRadius (float depth) const { return 24.0f - 13.0f * depth; }

void RoomView::writeRoom (float x, float depth)
{
    x = juce::jlimit (-1.0f, 1.0f, x);
    depth = juce::jlimit (0.0f, 1.0f, depth);
    if (auto* px = proc.state.getParameter (spec (GL_ROOM_X).id)) px->setValueNotifyingHost (px->convertTo0to1 (x));
    if (auto* pd = proc.state.getParameter (spec (GL_ROOM_DEPTH).id)) pd->setValueNotifyingHost (pd->convertTo0to1 (depth));
}

void RoomView::setGrab (bool on)
{
    if (auto* p = proc.state.getParameter (spec (FX_GRAB).id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (on ? 1.0f : 0.0f);
        p->endChangeGesture();
    }
}

void RoomView::tick (float dt, bool reducedMotion)
{
    reduced = reducedMotion;
    auto& f = proc.engine.feed;
    const bool grabbing = proc.paramValue (FX_GRAB) >= 0.5f || f.grabActive.load();
    const float k = 1.0f - std::exp (-dt / 0.12f);
    wet += (dsp::levelTo01 (f.wetLevel.load()) - wet) * k;
    glow += (f.silence.load() - glow) * (1.0f - std::exp (-dt / 0.35f));
    manifest += (f.manifest.load() - manifest) * k;
    centroid += (f.centroid.load() - centroid) * k;
    grabGlow += ((grabbing ? 1.0f : 0.0f) - grabGlow) * k;
    for (int b = 0; b < GuiFeed::kBands; ++b) bands[(size_t) b] += (f.bands[(size_t) b].load() - bands[(size_t) b]) * k;
    if (! grabbing && ! reduced) time += dt; // the mist stops moving while the moment is held
    ++frameCounter;

    // Hits crack the room.
    const uint32_t hits = f.hits.load();
    if (hits != lastHits)
    {
        const int fresh = (int) std::min<uint32_t> (3, hits - lastHits);
        lastHits = hits;
        rng::Rand r (rng::hash (hits, 0xC4ACu));
        for (int i = 0; i < fresh && cracks.size() < 6; ++i)
        {
            Crack c;
            const float w = (float) getWidth(), h = (float) getHeight();
            juce::Point<float> p (r.next01() < 0.5f ? 0.0f : w, r.next01() * h);
            if (r.next01() < 0.4f) p = { r.next01() * w, 0.0f };
            c.path.startNewSubPath (p);
            juce::Point<float> dir ((w * 0.5f - p.x) / w, (h * 0.5f - p.y) / h);
            for (int s = 0; s < 6; ++s)
            {
                p += juce::Point<float> (dir.x * 60.0f + r.nextBi() * 28.0f, dir.y * 60.0f + r.nextBi() * 28.0f);
                c.path.lineTo (p);
            }
            c.life = 1.0f;
            cracks.push_back (std::move (c));
        }
        if (! reduced) shake = std::min (5.0f, shake + 3.0f);
    }
    for (auto& c : cracks) c.life -= dt / 0.45f;
    cracks.erase (std::remove_if (cracks.begin(), cracks.end(), [] (const Crack& c) { return c.life <= 0; }), cracks.end());
    shake *= std::exp (-dt / 0.08f);

    // Grains become particles near the wisp.
    const float roomX = f.effNorm[GL_ROOM_X].load() * 2.0f - 1.0f;
    const float roomD = f.effNorm[GL_ROOM_DEPTH].load();
    const auto wp = wispPos (roomX, roomD);
    GrainEvent e;
    int spawned = 0;
    while (f.grains.pop (e))
    {
        if (reduced || particles.size() >= 140 || ++spawned > 12) continue;
        rng::Rand r (rng::hash (frameCounter, (uint32_t) particles.size() + (uint32_t) spawned * 977u));
        Particle q;
        q.x = wp.x + e.pan * 60.0f + r.nextBi() * 10.0f;
        q.y = wp.y - e.pitchSemis * 4.0f + r.nextBi() * 6.0f;
        q.vx = (e.reverse ? -1.0f : 1.0f) * (14.0f + r.next01() * 18.0f);
        q.vy = -6.0f - r.next01() * 10.0f;
        q.size = 2.0f + e.size01 * 5.0f;
        q.maxLife = q.life = 0.5f + e.size01 * 0.9f;
        q.reverse = e.reverse;
        particles.push_back (q);
    }
    for (auto& q : particles) { q.x += q.vx * dt; q.y += q.vy * dt; q.life -= dt; }
    particles.erase (std::remove_if (particles.begin(), particles.end(), [] (const Particle& q) { return q.life <= 0; }), particles.end());

    // Fling physics: keep drifting, bounce off the walls, write the motion to the host.
    if (flinging)
    {
        const float friction = std::exp (-dt * 1.6f);
        velocity *= friction;
        flingX += velocity.x * dt;
        flingDepth += velocity.y * dt;
        if (flingX < -1.0f || flingX > 1.0f) { velocity.x = -velocity.x * 0.8f; flingX = juce::jlimit (-1.0f, 1.0f, flingX); }
        if (flingDepth < 0.0f || flingDepth > 1.0f) { velocity.y = -velocity.y * 0.8f; flingDepth = juce::jlimit (0.0f, 1.0f, flingDepth); }
        writeRoom (flingX, flingDepth);
        if (velocity.getDistanceFromOrigin() < 0.03f)
        {
            flinging = false;
            if (auto* px = proc.state.getParameter (spec (GL_ROOM_X).id)) px->endChangeGesture();
            if (auto* pd = proc.state.getParameter (spec (GL_ROOM_DEPTH).id)) pd->endChangeGesture();
        }
    }

    trail.push_front (wp);
    while (trail.size() > (reduced ? 1u : 14u)) trail.pop_back();
    repaint();
}

void RoomView::paint (juce::Graphics& g)
{
    if (manifest > 0.3f && ! reduced && frame.isValid())
    {
        {
            juce::Graphics fg (frame);
            renderScene (fg);
        }
        // Manifest glitch: the room tears into displaced horizontal slices.
        const float amt = (manifest - 0.3f) / 0.7f;
        rng::Rand r (rng::hash (frameCounter / 2, 0x6117u));
        g.drawImageAt (frame, 0, 0); // undisturbed frame underneath, so shifted slices leave no holes
        int y = 0;
        while (y < getHeight())
        {
            const int sliceH = 4 + (int) (r.next01() * 22.0f);
            const int dx = r.next01() < amt * 0.7f ? (int) (r.nextBi() * amt * 34.0f) : 0;
            if (dx != 0) g.drawImage (frame, dx, y, getWidth(), sliceH, 0, y, getWidth(), sliceH);
            y += sliceH;
        }
        // Ghosted double image for an unstable, possessed feel.
        g.setOpacity (0.12f * amt);
        g.drawImageAt (frame, (int) (amt * 5.0f), 0);
        g.setOpacity (1.0f);
    }
    else
        renderScene (g);
}

void RoomView::renderScene (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    rng::Rand jolt (rng::hash (frameCounter, 0x5A1Eu));
    const juce::Point<float> off (jolt.nextBi() * shake, jolt.nextBi() * shake);
    g.drawImageAt (background, 0, 0);

    // Mist: density from the wet level, colour from brightness.
    const auto cold = juce::Colour (0xff6f9fe8), pale = juce::Colour (0xffa9ffe0);
    const auto tint = cold.interpolatedWith (pale, juce::jlimit (0.0f, 1.0f, centroid * 1.6f));
    const auto& sprites = fogSprites();
    for (size_t i = 0; i < puffs.size(); ++i)
    {
        const auto& p = puffs[i];
        if (reduced && i % 2) continue;
        const float energy = bands[(size_t) p.band];
        const float x = (p.x + 0.1f * std::sin (time * p.speed * 6.28f + p.phase)) * w + off.x;
        const float y = (p.y + 0.04f * std::cos (time * p.speed * 4.1f + p.phase)) * h + off.y;
        const float size = p.scale * h * (0.85f + 0.6f * energy);
        const float alpha = juce::jlimit (0.0f, 0.6f, 0.06f + 0.32f * wet + 0.18f * energy + 0.2f * grabGlow);
        g.setColour (tint.interpolatedWith (theme::display::mist, grabGlow).withAlpha (alpha));
        g.drawImage (sprites[(size_t) p.image], juce::Rectangle<float> (size * 1.6f, size).withCentre ({ x, y }),
                     juce::RectanglePlacement::stretchToFit, true);
    }

    // Grain particles.
    for (const auto& q : particles)
    {
        const float a = juce::jlimit (0.0f, 1.0f, q.life / q.maxLife);
        g.setColour ((q.reverse ? theme::display::manifest : theme::display::spirit).withAlpha (0.7f * a));
        g.fillEllipse (juce::Rectangle<float> (q.size, q.size).withCentre ({ q.x + off.x, q.y + off.y }));
    }

    // The wisp: faint while the room is occupied, fully visible in the silence.
    auto& f = proc.engine.feed;
    const float roomX = f.effNorm[GL_ROOM_X].load() * 2.0f - 1.0f;
    const float roomD = f.effNorm[GL_ROOM_DEPTH].load();
    const auto wp = wispPos (roomX, roomD) + off;
    const float rad = wispRadius (roomD);
    const float vis = 0.28f + 0.72f * glow;

    g.setColour (juce::Colours::black.withAlpha (0.35f * vis));
    g.fillEllipse (juce::Rectangle<float> (rad * 3.0f, rad * 0.7f).withCentre ({ wp.x, wp.y + rad * 1.9f }));
    for (size_t i = trail.size(); i-- > 1;)
    {
        const float a = (1.0f - (float) i / (float) trail.size()) * 0.25f * vis;
        g.setColour (theme::display::ecto.withAlpha (a));
        g.fillEllipse (juce::Rectangle<float> (rad * 1.2f, rad * 1.2f).withCentre (trail[i] + off));
    }
    juce::ColourGradient halo (theme::display::ecto.withAlpha (0.45f * vis), wp.x, wp.y, theme::display::ecto.withAlpha (0.0f), wp.x + rad * 3.2f, wp.y, true);
    g.setGradientFill (halo);
    g.fillEllipse (juce::Rectangle<float> (rad * 6.4f, rad * 6.4f).withCentre (wp));
    juce::ColourGradient core (juce::Colours::white.withAlpha (0.95f * vis), wp.x, wp.y - rad * 0.2f,
                               theme::display::ecto.withAlpha (0.15f * vis), wp.x, wp.y + rad, true);
    g.setGradientFill (core);
    g.fillEllipse (juce::Rectangle<float> (rad * 1.6f, rad * 2.0f).withCentre (wp));
    // Always-visible outline so the wisp can be found and grabbed while you play.
    g.setColour (theme::display::ecto.withAlpha (hoverWisp || draggingWisp ? 0.9f : 0.35f));
    g.drawEllipse (juce::Rectangle<float> (rad * 2.4f, rad * 2.4f).withCentre (wp), hoverWisp ? 1.5f : 1.0f);

    // Where the knobs put it, when modulation has moved it elsewhere.
    const float baseX = proc.paramValue (GL_ROOM_X), baseD = proc.paramValue (GL_ROOM_DEPTH);
    if (std::abs (baseX - roomX) > 0.02f || std::abs (baseD - roomD) > 0.02f)
    {
        const auto bp = wispPos (baseX, baseD);
        g.setColour (theme::display::textDim.withAlpha (0.5f));
        g.drawEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (bp), 1.0f);
        g.drawLine ({ bp, wp }, 0.7f);
    }

    // Cracks from detected hits.
    for (const auto& c : cracks)
    {
        g.setColour (juce::Colours::white.withAlpha (0.55f * c.life));
        g.strokePath (c.path, juce::PathStrokeType (1.2f), juce::AffineTransform::translation (off));
    }

    // At full Manifest a face forms in the mist.
    const float face = juce::jlimit (0.0f, 1.0f, (manifest - 0.82f) / 0.18f);
    if (face > 0.0f)
    {
        const float cx = w * 0.5f + off.x, cy = h * 0.4f + off.y, s = h * 0.16f;
        g.setColour (juce::Colours::black.withAlpha (0.75f * face));
        g.fillEllipse (cx - s * 1.05f, cy - s * 0.35f, s * 0.62f, s * 0.8f);
        g.fillEllipse (cx + s * 0.43f, cy - s * 0.35f, s * 0.62f, s * 0.8f);
        g.fillEllipse (cx - s * 0.32f, cy + s * 0.75f, s * 0.64f, s * 0.9f);
        g.setColour (theme::display::manifest.withAlpha (0.5f * face));
        g.drawEllipse (cx - s * 1.05f, cy - s * 0.35f, s * 0.62f, s * 0.8f, 1.5f);
        g.drawEllipse (cx + s * 0.43f, cy - s * 0.35f, s * 0.62f, s * 0.8f, 1.5f);
    }

    // Held moment: frost at the edges.
    if (grabGlow > 0.01f)
    {
        juce::ColourGradient frost (theme::display::mist.withAlpha (0.0f), w * 0.5f, h * 0.5f, theme::display::mist.withAlpha (0.22f * grabGlow), 0, 0, true);
        g.setGradientFill (frost);
        g.fillRect (getLocalBounds());
        theme::drawLabel (g, "Held", getLocalBounds().reduced (14).removeFromTop (16), juce::Justification::centredRight, theme::display::mist);
    }

    // Labels.
    auto r = getLocalBounds().reduced (12, 10);
    theme::drawLabel (g, "The Room", r.removeFromTop (16), juce::Justification::centredLeft, theme::display::text);
    if (proc.paramValue (GL_AFTERLIFE) >= 0.5f && grabGlow < 0.01f)
        theme::drawLabel (g, "Afterlife", getLocalBounds().reduced (12, 10).removeFromTop (16), juce::Justification::centredRight,
                          theme::display::ecto.withAlpha (0.4f + 0.6f * glow));
    auto bottom = getLocalBounds().reduced (12, 8).removeFromBottom (16);
    g.setColour (theme::display::textDim);
    g.setFont (theme::font (11.5f));
    g.drawText ("Drag or fling the wisp  |  Hold the mist to freeze  |  Double-click the wisp to recentre", bottom, juce::Justification::centredLeft);
    g.drawText (formatValue (GL_ROOM_X, roomX) + "  |  " + juce::String ((int) std::lround (roomD * 100)) + "% away", bottom, juce::Justification::centredRight);
}

void RoomView::mouseMove (const juce::MouseEvent& e)
{
    auto& f = proc.engine.feed;
    const float rx = f.effNorm[GL_ROOM_X].load() * 2.0f - 1.0f, rd = f.effNorm[GL_ROOM_DEPTH].load();
    const bool over = e.position.getDistanceFrom (wispPos (rx, rd)) < wispRadius (rd) * 1.8f;
    if (over != hoverWisp)
    {
        hoverWisp = over;
        setMouseCursor (over ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }
}

void RoomView::mouseDown (const juce::MouseEvent& e)
{
    const float rx = proc.paramValue (GL_ROOM_X), rd = proc.paramValue (GL_ROOM_DEPTH);
    auto& f = proc.engine.feed;
    const float ex = f.effNorm[GL_ROOM_X].load() * 2.0f - 1.0f, ed = f.effNorm[GL_ROOM_DEPTH].load();
    const bool onWisp = e.position.getDistanceFrom (wispPos (ex, ed)) < wispRadius (ed) * 1.8f
                     || e.position.getDistanceFrom (wispPos (rx, rd)) < wispRadius (rd) * 1.8f;
    if (onWisp)
    {
        if (! flinging)
        {
            if (auto* px = proc.state.getParameter (spec (GL_ROOM_X).id)) px->beginChangeGesture();
            if (auto* pd = proc.state.getParameter (spec (GL_ROOM_DEPTH).id)) pd->beginChangeGesture();
        }
        flinging = false;
        draggingWisp = true;
        velocity = {};
        lastDragPos = e.position;
        lastDragTime = juce::Time::getMillisecondCounterHiRes();
    }
    else
    {
        holdingMist = true;
        setGrab (true);
    }
}

void RoomView::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggingWisp) return;
    const float w = (float) getWidth(), h = (float) getHeight();
    const float near = h * 0.82f, far = h * 0.36f;
    const float depth = juce::jlimit (0.0f, 1.0f, (e.position.y - near) / (far - near));
    const float halfWidth = w * (0.42f - 0.2f * depth);
    const float x = juce::jlimit (-1.0f, 1.0f, (e.position.x - w * 0.5f) / halfWidth);
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float) std::max (1.0, now - lastDragTime) * 0.001f;
    const float px = proc.paramValue (GL_ROOM_X), pd = proc.paramValue (GL_ROOM_DEPTH);
    const juce::Point<float> v ((x - px) / dt, (depth - pd) / dt);
    velocity = velocity * 0.6f + v * 0.4f;
    lastDragTime = now;
    writeRoom (x, depth);
}

void RoomView::mouseUp (const juce::MouseEvent&)
{
    if (holdingMist) { holdingMist = false; setGrab (false); }
    if (! draggingWisp) return;
    draggingWisp = false;
    const double since = juce::Time::getMillisecondCounterHiRes() - lastDragTime;
    if (velocity.getDistanceFromOrigin() > 0.6f && since < 80.0)
    {
        flinging = true; // keep the gesture open while it drifts
        flingX = proc.paramValue (GL_ROOM_X);
        flingDepth = proc.paramValue (GL_ROOM_DEPTH);
        velocity = { juce::jlimit (-4.0f, 4.0f, velocity.x), juce::jlimit (-3.0f, 3.0f, velocity.y) };
    }
    else
    {
        if (auto* px = proc.state.getParameter (spec (GL_ROOM_X).id)) px->endChangeGesture();
        if (auto* pd = proc.state.getParameter (spec (GL_ROOM_DEPTH).id)) pd->endChangeGesture();
    }
}

void RoomView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! hoverWisp) return;
    juce::ignoreUnused (e);
    flinging = false;
    if (auto* px = proc.state.getParameter (spec (GL_ROOM_X).id)) { px->beginChangeGesture(); px->setValueNotifyingHost (px->getDefaultValue()); px->endChangeGesture(); }
    if (auto* pd = proc.state.getParameter (spec (GL_ROOM_DEPTH).id)) { pd->beginChangeGesture(); pd->setValueNotifyingHost (pd->getDefaultValue()); pd->endChangeGesture(); }
}
} // namespace ghost

#include "ui/Widgets.h"
#include "MapData.h"
#include "BinaryData.h"
#include <cmath>

namespace fmradio
{
juce::Typeface::Ptr typefaceSans()
{
    static auto t = juce::Typeface::createSystemTypefaceFor (
        BinaryData::LiberationSansRegular_ttf, BinaryData::LiberationSansRegular_ttfSize);
    return t;
}
juce::Typeface::Ptr typefaceSansBold()
{
    static auto t = juce::Typeface::createSystemTypefaceFor (
        BinaryData::LiberationSansBold_ttf, BinaryData::LiberationSansBold_ttfSize);
    return t;
}
juce::Typeface::Ptr typefaceMono()
{
    static auto t = juce::Typeface::createSystemTypefaceFor (
        BinaryData::CascadiaCode_ttf, BinaryData::CascadiaCode_ttfSize);
    return t;
}
juce::Font fontSans (float size)
{
    return juce::Font (juce::FontOptions (typefaceSans()).withPointHeight (size));
}
juce::Font fontMono (float size)
{
    auto f = juce::Font (juce::FontOptions (typefaceMono()).withPointHeight (size));
    return f;
}

void drawStar (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, bool filled)
{
    juce::Path p;
    const float cx = r.getCentreX(), cy = r.getCentreY();
    const float ro = r.getWidth() * 0.48f, ri = ro * 0.42f;
    for (int i = 0; i < 5; ++i)
    {
        float a = juce::degreesToRadians (-90.0f + i * 72.0f);
        float b = juce::degreesToRadians (-90.0f + i * 72.0f + 36.0f);
        auto o = juce::Point<float> (cx + ro * std::cos (a), cy + ro * std::sin (a));
        auto n = juce::Point<float> (cx + ri * std::cos (b), cy + ri * std::sin (b));
        if (i == 0) p.startNewSubPath (o); else p.lineTo (o);
        p.lineTo (n);
    }
    p.closeSubPath();
    if (filled) { g.setColour (c); g.fillPath (p); }
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (0.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void drawSun (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    auto c0 = r.getCentre();
    float s = r.getWidth() / 16.0f;
    g.setColour (c);
    g.drawEllipse (c0.x - 3*s, c0.y - 3*s, 6*s, 6*s, 1.25f * s);
    for (int i = 0; i < 8; ++i)
    {
        float a = i * juce::MathConstants<float>::twoPi / 8.0f;
        g.drawLine (c0.x + std::cos (a)*5*s, c0.y + std::sin (a)*5*s,
                    c0.x + std::cos (a)*7.3f*s, c0.y + std::sin (a)*7.3f*s, 1.25f * s);
    }
}

// Canvas/Compose degrees (0° = 3 o'clock, clockwise) → JUCE (0 = 12 o'clock, clockwise).
static float canvasDegToJuce (float deg)
{
    return juce::degreesToRadians (deg + 90.0f);
}

void drawMoon (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    // Android MoonIcon: two circles c1 (9.1889, 8) r=5.4 and c2 (11.3889, 8) r=4.55
    // in a 16-unit box, stroke 1.25, round caps, centred on (8, 8).
    juce::Path moon;
    moon.startNewSubPath (12.2111f, 12.4751f);
    moon.addCentredArc (9.1889f, 8.0f, 5.4f, 5.4f, 0.0f,
                        canvasDegToJuce (55.9678f), canvasDegToJuce (55.9678f + 248.0644f), false);
    moon.addCentredArc (11.3889f, 8.0f, 4.55f, 4.55f, 0.0f,
                        canvasDegToJuce (-79.5898f), canvasDegToJuce (-79.5898f - 200.8204f), false);
    moon.closeSubPath();
    auto t = juce::AffineTransform::scale (r.getWidth() / 16.0f).translated (r.getX(), r.getY());
    g.setColour (c);
    g.strokePath (moon, juce::PathStrokeType (1.25f * (r.getWidth() / 16.0f),
                   juce::PathStrokeType::curved, juce::PathStrokeType::rounded), t);
}

void drawBroadcastMark (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    drawBroadcastMark (g, r, c, c);
}

void drawBroadcastMark (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, juce::Colour accent)
{
    // Variant 33 Dial, 108-unit canvas, same 40-unit slot as before.
    const float s = r.getWidth() / 108.0f;
    const float cx = r.getX() + 54.0f * s;
    const float cy = r.getY() + 54.0f * s;
    const float rad = 32.0f * s;
    const float thick = 7.0f * s;
    auto strokeArc = [&] (juce::Colour col, float startDeg, float sweepDeg)
    {
        juce::Path p;
        p.addCentredArc (cx, cy, rad, rad, 0.0f,
                         canvasDegToJuce (startDeg),
                         canvasDegToJuce (startDeg + sweepDeg), true);
        g.setColour (col);
        g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::mitered,
                                               juce::PathStrokeType::butt));
    };
    // Open ring: 56° gap at 12 o'clock. Fuchsia (accent) station index in the gap.
    strokeArc (c, 298.0f, 304.0f);
    strokeArc (accent, 258.0f, 24.0f);

    auto chevron = [&] (float yTop, float yBot, float halfW, float thickC)
    {
        const float h = yBot - yTop;
        const float iw = halfW - thickC * halfW / h;
        const float x0 = r.getX(), y0 = r.getY();
        juce::Path p;
        p.startNewSubPath (x0 + (54.0f - halfW) * s, y0 + yBot * s);
        p.lineTo (x0 + 54.0f * s, y0 + yTop * s);
        p.lineTo (x0 + (54.0f + halfW) * s, y0 + yBot * s);
        p.lineTo (x0 + (54.0f + iw) * s, y0 + yBot * s);
        p.lineTo (x0 + 54.0f * s, y0 + (yTop + thickC) * s);
        p.lineTo (x0 + (54.0f - iw) * s, y0 + yBot * s);
        p.closeSubPath();
        g.setColour (c);
        g.fillPath (p);
    };
    chevron (34.0f, 50.0f, 14.0f, 8.0f);
    chevron (54.0f, 74.0f, 22.0f, 9.0f);
}

void drawDice (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    const float s = r.getWidth() / 16.0f;
    auto b = r.reduced (r.getWidth() * 0.08f);
    g.setColour (c);
    g.drawRoundedRectangle (b, b.getWidth() * 0.18f, 1.25f * s);
    const float d = r.getWidth() * 0.14f;
    auto dot = [&] (float nx, float ny)
    {
        g.fillEllipse (b.getX() + nx * b.getWidth() - d * 0.5f,
                       b.getY() + ny * b.getHeight() - d * 0.5f, d, d);
    };
    dot (0.28f, 0.28f);
    dot (0.72f, 0.28f);
    dot (0.50f, 0.50f);
    dot (0.28f, 0.72f);
    dot (0.72f, 0.72f);
}

void drawCloseX (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    g.setColour (c);
    float s = r.getWidth() / 16.0f;
    auto o = r.getTopLeft();
    g.drawLine (o.x + 4*s, o.y + 4*s, o.x + 12*s, o.y + 12*s, 1.25f * s);
    g.drawLine (o.x + 12*s, o.y + 4*s, o.x + 4*s, o.y + 12*s, 1.25f * s);
}

void drawSearchIcon (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    g.setColour (c);
    float s = r.getWidth() / 12.0f;
    auto o = r.getTopLeft();
    g.drawEllipse (o.x + 2.0f*s, o.y + 2.0f*s, 6.4f*s, 6.4f*s, 1.1f * s);
    g.drawLine (o.x + 7.6f*s, o.y + 7.6f*s, o.x + 10.3f*s, o.y + 10.3f*s, 1.1f * s);
}

static juce::Point<float> mapToRect (float x, float y, juce::Rectangle<float> r)
{
    return { r.getX() + x / kMapW * r.getWidth(), r.getY() + y / kMapH * r.getHeight() };
}

bool mapCountryPosition (const juce::String& iso, juce::Rectangle<float> r, juce::Point<float>& out)
{
    for (int i = 0; i < kNumMapCountries; ++i)
    {
        if (iso == kMapCountries[i].iso)
        {
            out = mapToRect (kMapCountries[i].x, kMapCountries[i].y, r);
            return true;
        }
    }
    return false;
}

juce::String hitTestMapCountry (juce::Rectangle<float> r, juce::Point<float> pos, float radiusPx)
{
    juce::String best;
    float bestD = radiusPx * radiusPx;
    for (int i = 0; i < kNumMapCountries; ++i)
    {
        auto p = mapToRect (kMapCountries[i].x, kMapCountries[i].y, r);
        float d = pos.getDistanceSquaredFrom (p);
        if (d < bestD) { bestD = d; best = kMapCountries[i].iso; }
    }
    return best;
}

void drawWorldMap (juce::Graphics& g, juce::Rectangle<float> r, const Palette& pal,
                   const juce::String& hotIso, const juce::String& /*hitIso*/)
{
    g.setColour (pal.soft.withAlpha (0.42f));
    const float dotR = juce::jmax (0.6f, r.getWidth() / kMapW * 0.85f);
    for (int i = 0; i < kNumLandDots; ++i)
    {
        auto p = mapToRect (kLandDots[i].x, kLandDots[i].y, r);
        g.fillEllipse (p.x - dotR, p.y - dotR, dotR * 2, dotR * 2);
    }

    for (int i = 0; i < kNumMapCountries; ++i)
    {
        const auto& c = kMapCountries[i];
        auto p = mapToRect (c.x, c.y, r);
        const bool hot = hotIso == c.iso;
        float rad = hot ? 3.1f : (c.side[0] ? 1.7f : 1.35f);
        rad *= r.getWidth() / kMapW;
        if (hot)
        {
            g.setColour (pal.accent);
            g.drawEllipse (p.x - rad * 2, p.y - rad * 2, rad * 4, rad * 4, 1.15f);
            g.fillEllipse (p.x - rad, p.y - rad, rad * 2, rad * 2);
        }
        else
        {
            g.setColour (pal.ink);
            g.fillEllipse (p.x - rad, p.y - rad, rad * 2, rad * 2);
        }
    }

    auto mono = fontMono (8.0f * (r.getWidth() / kMapW) * (kMapW / 540.0f) + 7.0f);
    // Keep labels close to mockup size
    auto labFont = fontMono (8.0f);
    auto hotFont = fontMono (9.0f);
    for (int i = 0; i < kNumMapCountries; ++i)
    {
        const auto& c = kMapCountries[i];
        if (c.side[0] == 0 && hotIso != c.iso) continue;
        auto p = mapToRect (c.x, c.y, r);
        float sx = r.getWidth() / kMapW, sy = r.getHeight() / kMapH;
        float lx = p.x + c.ldx * sx;
        float ly = p.y + c.ldy * sy;
        const bool hot = hotIso == c.iso;
        g.setFont (hot ? hotFont : labFont);
        g.setColour (hot ? pal.accent : pal.soft);
        juce::Justification just = (juce::String (c.side) == "left")
            ? juce::Justification::centredRight
            : juce::Justification::centredLeft;
        // For left labels, the x is the right edge of the text
        if (juce::String (c.side) == "left")
            g.drawText (c.name, juce::Rectangle<float> (lx - 140.0f, ly - 8.0f, 140.0f, 16.0f), just, false);
        else
            g.drawText (c.name, juce::Rectangle<float> (lx, ly - 8.0f, 140.0f, 16.0f), just, false);
    }
}

void drawTunerDial (juce::Graphics& g, juce::Rectangle<float> r, const Palette& pal, float needle)
{
    // Geometry from the mockup viewBox 400x150, centre (200,132), radius 108
    const float sx = r.getWidth() / 400.0f, sy = r.getHeight() / 150.0f;
    const float cx = r.getX() + 200.0f * sx;
    const float cy = r.getY() + 132.0f * sy;
    const float rad = 108.0f * (sx + sy) * 0.5f;
    auto pt = [cx, cy, rad] (float deg, float rr) {
        float a = juce::degreesToRadians (deg);
        return juce::Point<float> (cx + rr * std::cos (a), cy - rr * std::sin (a));
    };

    juce::Path main, inner;
    main.addCentredArc (cx, cy, rad, rad, 0, juce::degreesToRadians (180.0f - 158.0f), juce::degreesToRadians (180.0f - 22.0f), true);
    // Wait: addCentredArc uses JUCE angles from positive X, clockwise if... 
    // JUCE Path::addCentredArc: start/end radians, from 3 o'clock, clockwise if from < to?
    // Safer to build with line segments from the known degrees (math: 0=east, CCW, y-up).
    auto buildArc = [&] (juce::Path& path, float r0, float d0, float d1, int n)
    {
        for (int i = 0; i <= n; ++i)
        {
            float d = d0 + (d1 - d0) * (float) i / (float) n;
            auto p = pt (d, r0);
            if (i == 0) path.startNewSubPath (p);
            else path.lineTo (p);
        }
    };
    juce::Path a, b;
    buildArc (a, rad, 158.0f, 22.0f, 48);
    buildArc (b, rad - 16.0f * (sx+sy)*0.5f, 158.0f, 22.0f, 48);
    g.setColour (pal.ink);
    g.strokePath (a, juce::PathStrokeType (1.15f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (pal.rule);
    g.strokePath (b, juce::PathStrokeType (0.8f));

    const float start = 158.0f, end = 22.0f, span = start - end;
    const int nMinor = 34;
    for (int i = 0; i <= nMinor; ++i)
    {
        float d = start - span * (float) i / (float) nMinor;
        bool major = (i % 2 == 0);
        auto p0 = pt (d, rad);
        auto p1 = pt (d, rad - (major ? 9.0f : 5.0f) * (sx+sy)*0.5f);
        g.setColour (major ? pal.ink : pal.soft.withAlpha (0.7f));
        g.drawLine (p0.x, p0.y, p1.x, p1.y, major ? 1.0f : 0.65f);
    }

    const float fracs[] = { 0.08f,0.16f,0.27f,0.38f,0.47f,0.58f,0.66f,0.74f,0.84f,0.93f };
    const float sel = juce::jlimit (0.0f, 1.0f, needle);
    for (float f : fracs)
    {
        float d = start - span * f;
        auto p = pt (d, rad + 7.0f * (sx+sy)*0.5f);
        bool hot = std::abs (f - sel) < 1e-4f;
        g.setColour (hot ? pal.accent : pal.soft);
        float rr = (hot ? 2.2f : 1.4f) * (sx+sy)*0.5f;
        g.fillEllipse (p.x - rr, p.y - rr, rr * 2, rr * 2);
    }

    auto npos = pt (start - span * sel, rad - 2.0f * (sx+sy)*0.5f);
    g.setColour (pal.accent);
    g.drawLine (cx, cy, npos.x, npos.y, 1.15f);
    g.setColour (pal.paper);
    g.fillEllipse (cx - 3.2f, cy - 3.2f, 6.4f, 6.4f);
    g.setColour (pal.accent);
    g.drawEllipse (cx - 3.2f, cy - 3.2f, 6.4f, 6.4f, 1.15f);
    g.fillEllipse (cx - 1.4f, cy - 1.4f, 2.8f, 2.8f);
}

void drawVolumeKnob (juce::Graphics& g, juce::Rectangle<float> r, const Palette& pal, float normalised)
{
    auto c = r.getCentre();
    float rad = r.getWidth() * 0.5f;
    const float start = juce::degreesToRadians (-140.0f - 90.0f); // JUCE 0 = east, we want -140 from 12 o'clock
    // 12 o'clock is -90° in JUCE (east=0, CW positive in some APIs). Path addCentredArc is clockwise from 3 o'clock.
    // Paint arc with segments: angle from -140 to -140+280*u, where 0 is 12 o'clock, positive CW for the knob? 
    // Design: 280° sector, start at 220° CSS (from 12, clockwise) = -140° from 12 counterclockwise... 
    // Position at 12 o'clock + (-140 + u*280) degrees, clockwise? From 7-ish o'clock going CW to 5-ish.
    // Math angle (0=east, CCW, y-up): start = 180+50 = 230? Let's use the same as CSS conic from 220deg.
    // CSS 0deg is 12 o'clock, CW. 220deg CW from 12 = 220-180=40 past 6 o'clock, i.e. lower-left.
    // In math (0=east, CCW, y-up): 12 o'clock is 90°, CW 220° means 90 - 220 = -130° = 230° CCW from east.
    auto pt = [c, rad] (float cssFrom12CW, float rr) {
        float math = juce::degreesToRadians (90.0f - cssFrom12CW);
        return juce::Point<float> (c.x + rr * std::cos (math), c.y - rr * std::sin (math));
    };

    juce::Path back, acc;
    const int N = 48;
    auto build = [&] (juce::Path& path, float a0, float a1, float rr) {
        for (int i = 0; i <= N; ++i)
        {
            float a = a0 + (a1 - a0) * (float) i / (float) N;
            auto p = pt (a, rr);
            if (i == 0) path.startNewSubPath (p); else path.lineTo (p);
        }
    };
    float u = juce::jlimit (0.0f, 1.0f, normalised);
    build (back, 220.0f, 220.0f + 280.0f, rad - 0.5f);
    build (acc, 220.0f, 220.0f + 280.0f * u, rad - 0.5f);
    const float sw = juce::jmax (1.0f, 1.15f * (r.getWidth() / 48.0f));
    g.setColour (pal.rule);
    g.strokePath (back, juce::PathStrokeType (sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (pal.accent);
    g.strokePath (acc, juce::PathStrokeType (sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // pointer, insets scale with the circle so a 48 px knob matches the old 57 px proportions
    float ang = 220.0f + 280.0f * u;
    const float k = rad / 28.5f;
    auto outer = pt (ang, rad - 10.0f * k);
    auto inner = pt (ang, rad - 19.0f * k);
    g.setColour (pal.ink);
    g.drawLine (inner.x, inner.y, outer.x, outer.y, juce::jmax (1.0f, k));
}

VolumeKnob::VolumeKnob (juce::AudioProcessorValueTreeState& s) : apvts (s)
{
    setSize (57, 90);
}

void VolumeKnob::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    // Top of the component is the circle (same diameter as the play button).
    // Labels sit under it and do not affect the circle size.
    const float labelH = juce::jmax (28.0f, bounds.getHeight() * (34.0f / 82.0f));
    float circleD = (circlePx > 0) ? (float) circlePx
                                   : juce::jmin (bounds.getWidth(), bounds.getHeight() - labelH);
    circleD = juce::jmin (circleD, bounds.getWidth(), bounds.getHeight());
    auto knob = juce::Rectangle<float> (0, 0, circleD, circleD)
                    .withCentre ({ bounds.getCentreX(), circleD * 0.5f });
    auto* p = apvts.getParameter ("volume");
    float u = p ? p->getValue() : 0.7f; // already 0..1
    drawVolumeKnob (g, knob, pal, u);
    float db = -6.0f;
    if (auto* rp = dynamic_cast<juce::AudioParameterFloat*> (p))
        db = rp->get();
    const float scale = circleD / 48.0f;
    g.setColour (pal.soft);
    g.setFont (fontMono (9.0f * scale));
    const float ty = knob.getBottom() + 4.0f * scale;
    g.drawText ("VOLUME", juce::Rectangle<float> (0, ty, bounds.getWidth(), 12.0f * scale).toNearestInt(), juce::Justification::centred, false);
    g.setFont (fontMono (11.0f * scale));
    auto text = juce::String (db, 1) + " dB";
    if (db < 0) text = "-" + juce::String (std::abs (db), 1) + " dB";
    g.drawText (text, juce::Rectangle<float> (0, ty + 14.0f * scale, bounds.getWidth(), 14.0f * scale).toNearestInt(), juce::Justification::centred, false);
}

void VolumeKnob::mouseDown (const juce::MouseEvent& e)
{
    dragStartY = (float) e.getPosition().y;
    if (auto* p = apvts.getParameter ("volume"))
    {
        p->beginChangeGesture();
        dragStartVal = p->getValue();
    }
}
void VolumeKnob::mouseDrag (const juce::MouseEvent& e)
{
    if (auto* p = apvts.getParameter ("volume"))
    {
        float dy = dragStartY - (float) e.getPosition().y;
        float nv = juce::jlimit (0.0f, 1.0f, dragStartVal + dy / 140.0f);
        p->setValueNotifyingHost (nv);
        repaint();
    }
}
void VolumeKnob::mouseUp (const juce::MouseEvent&)
{
    if (auto* p = apvts.getParameter ("volume"))
        p->endChangeGesture();
}
void VolumeKnob::mouseDoubleClick (const juce::MouseEvent&)
{
    if (auto* p = apvts.getParameter ("volume"))
        p->setValueNotifyingHost (p->convertTo0to1 (-6.0f));
    repaint();
}

void PlayButton::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    const float d = juce::jmin (bounds.getWidth(), bounds.getHeight());
    auto r = juce::Rectangle<float> (0, 0, d, d).withCentre (bounds.getCentre()).reduced (0.5f);
    const float s = d / 48.0f;
    g.setColour (pal.ink);
    g.drawEllipse (r, juce::jmax (1.0f, 1.15f * s));
    if (playing)
    {
        auto sq = r.withSizeKeepingCentre (12.0f * s, 12.0f * s);
        g.fillRect (sq);
    }
    else
    {
        juce::Path tri;
        auto c = r.getCentre();
        tri.addTriangle (c.x - 5.0f * s, c.y - 7.0f * s,
                         c.x - 5.0f * s, c.y + 7.0f * s,
                         c.x + 8.0f * s, c.y);
        g.fillPath (tri);
    }
}
void PlayButton::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && onClick) onClick();
}
} // namespace fmradio

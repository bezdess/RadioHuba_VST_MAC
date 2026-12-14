#pragma once
#include "Palette.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace fmradio
{
juce::Typeface::Ptr typefaceSans();
juce::Typeface::Ptr typefaceSansBold();
juce::Typeface::Ptr typefaceMono();
juce::Font fontSans (float size);
juce::Font fontMono (float size);

void drawStar (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, bool filled);
void drawSun (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c);
void drawMoon (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c);
void drawBroadcastMark (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c);
void drawBroadcastMark (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, juce::Colour accent);
void drawDice (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c);
void drawCloseX (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c);
void drawSearchIcon (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c);
void drawTunerDial (juce::Graphics& g, juce::Rectangle<float> r, const Palette& pal, float needle = 0.0f);
void drawVolumeKnob (juce::Graphics& g, juce::Rectangle<float> r, const Palette& pal, float normalised);
void drawWorldMap (juce::Graphics& g, juce::Rectangle<float> r, const Palette& pal,
                   const juce::String& hotIso, const juce::String& hitIso);

// Map a point in the map viewBox into `r`. Returns false if iso unknown.
bool mapCountryPosition (const juce::String& iso, juce::Rectangle<float> r, juce::Point<float>& out);
juce::String hitTestMapCountry (juce::Rectangle<float> r, juce::Point<float> pos, float radiusPx = 10.0f);

class VolumeKnob : public juce::Component
{
public:
    explicit VolumeKnob (juce::AudioProcessorValueTreeState& s);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void setPalette (const Palette& p) { pal = p; repaint(); }
    // Pixel diameter of the knob circle; must match the play button.
    void setCircleSize (int px) { circlePx = px; }
private:
    juce::AudioProcessorValueTreeState& apvts;
    Palette pal;
    int circlePx = 0;
    float dragStartY = 0, dragStartVal = 0;
};

class PlayButton : public juce::Component
{
public:
    std::function<void()> onClick;
    bool playing = false;
    Palette pal;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
};
} // namespace fmradio

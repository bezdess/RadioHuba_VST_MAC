#pragma once
#include "PluginProcessor.h"
#include "ui/Widgets.h"

namespace fmradio
{
class Editor : public juce::AudioProcessorEditor,
               public juce::Timer,
               public juce::TextEditor::Listener
{
public:
    explicit Editor (Processor&);
    ~Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void textEditorTextChanged (juce::TextEditor&) override;
    void textEditorReturnKeyPressed (juce::TextEditor&) override;

private:
    Palette pal() const;
    void refreshFromProcessor();
    void paintHeader (juce::Graphics&);
    void paintFooter (juce::Graphics&);
    void paintChips (juce::Graphics&);
    void paintFilters (juce::Graphics&);
    void paintList (juce::Graphics&);
    void paintTuner (juce::Graphics&);
    void paintCountryMenu (juce::Graphics&);

    // True responsive layout: one uniform scale u (grows mildly with the
    // smaller window dimension), and the design-space canvas dW x dH takes
    // the rest. Extra width / height become real space for list rows, chips
    // and the player column instead of stretching the artwork.
    float u() const;
    int dW() const { return (int) std::lround ((float) getWidth()  / u()); }
    int dH() const { return (int) std::lround ((float) getHeight() / u()); }
    int tunerColW() const;
    int tunerDialExtra() const;
    juce::Rectangle<int> tunerBlock() const;
    juce::Rectangle<int> dialBounds() const;
    int listCount() const;
    int listVisibleRows() const;
    void clampListScroll();
    juce::Rectangle<int> S (juce::Rectangle<int> r) const;
    juce::Point<float> toDesign (juce::Point<float> p) const;
    juce::Point<int> toDesign (juce::Point<int> p) const;

    juce::Rectangle<int> headerBounds() const { return { 0, 0, dW(), kHeaderH }; }
    juce::Rectangle<int> footerBounds() const { return { 0, dH() - kFooterH, dW(), kFooterH }; }
    juce::Rectangle<int> chipBounds (int index) const;
    juce::Rectangle<int> chipBoundsInContent (int index) const;
    juce::Rectangle<int> chipViewport() const;
    juce::Rectangle<int> chipArrowLeft() const;
    juce::Rectangle<int> chipArrowRight() const;
    juce::Rectangle<int> chipStripBounds() const;
    int chipWidth (int index) const;
    int chipContentX (int index) const;
    int chipContentWidth() const;
    int chipMaxScroll() const;
    int chipBandBottom() const;
    int filtersY() const;
    void scrollChipsBy (float dx);
    void ensureChipVisible (int index, bool instant);
    bool chipArrowEnabled (bool left) const;
    juce::Rectangle<int> themeBtnBounds() const;
    juce::Rectangle<int> autoResumeBounds() const;
    juce::Rectangle<int> versionBounds() const;
    juce::Rectangle<int> randomBounds() const;
    juce::Rectangle<int> countryDropBounds() const;
    juce::Rectangle<int> sortDropBounds() const;
    juce::Rectangle<int> listArea() const;
    juce::Rectangle<int> tunerArea() const;
    juce::Rectangle<int> playBounds() const;
    juce::Rectangle<int> volumeBounds() const;
    juce::Rectangle<int> overlayBounds() const;
    juce::Rectangle<int> mapArea() const;
    juce::Rectangle<int> countryListArea() const;
    juce::Rectangle<int> closeBounds() const;
    juce::Rectangle<int> allCountriesBtn() const;
    int stationAt (juce::Point<int>) const;
    int countryRowAt (juce::Point<int>) const;

    Processor& proc;
    juce::TextEditor search;
    VolumeKnob volume;
    PlayButton play;
    juce::String hoverIso;
    int hoverRow = -1;
    int listScroll = 0;
    int countryScroll = 0;
    float chipScrollX = 0.0f;
    float chipScrollTarget = 0.0f;
    int lastEnsuredGenre = -1;
    juce::Array<float> waveL, waveR;
    juce::String screenshotPath;
    juce::uint32 screenshotStart = 0;
    int screenshotHold = 0;
    bool screenshotDone = false;
    int tunerAxisX() const;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
} // namespace fmradio

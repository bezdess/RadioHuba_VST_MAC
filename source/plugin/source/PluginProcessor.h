#pragma once
#include <cstdint>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Palette.h"
#include "RadioBrowser.h"
#include "StreamEngine.h"

namespace fmradio
{
class Processor : public juce::AudioProcessor
{
public:
    Processor();
    ~Processor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Radio Huba (Glinki Audio)"; }
    bool acceptsMidi() const override { return wrapperType == wrapperType_VST3; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    RadioBrowser browser;
    StreamEngine stream;

    // UI/session state (not audio-thread)
    std::atomic<bool> darkTheme { true };
    std::atomic<int> genreId { (int) Genre::Jazz };
    juce::String countryCode; // empty = all
    juce::String sortOrder { "votes" };
    juce::String searchText;
    juce::String selectedUuid;
    Station current;
    juce::Array<Station> stations;
    juce::Array<CountryCount> countries;
    juce::StringArray favorites; // uuids
    juce::String statusText;          // loading... / N stations / no stations / offline / no favorites yet
    std::atomic<uint32_t> listReq { 0 }; // token for in-flight station-list requests
    juce::String lastError;
    bool countryMenuOpen = false;
    std::atomic<bool> autoResume { true };
    int editorW = kDefaultW;
    int editorH = kDefaultH;

    juce::CriticalSection uiLock;
    std::function<void()> onUiRefresh;

    void setGenre (Genre g);
    void setCountry (const juce::String& iso);
    void setSort (const juce::String& s);
    void setSearch (const juce::String& q);
    void toggleFavorite (const juce::String& uuid);
    bool isFavorite (const juce::String& uuid) const;
    void playStation (const Station& s);
    void playRandom();
    void stopPlayback();
    void refreshStations();
    float getVolumeDb() const;
    void getMeters (float& l, float& r) const { stream.getMeters (l, r); }

    juce::ListenerList<juce::ChangeListener> dummy; // unused

    double hostRate = 44100.0;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void notifyUi();

    juce::LagrangeInterpolator interp[2];
    std::vector<float> popBuf, leftIn, rightIn, leftOut, rightOut;
    std::vector<float> srcFifo; // interleaved leftover source frames
    int srcFifoFrames = 0;
    uint32_t fifoEpoch = 0;
    bool wasPrimed = false;
    int fadeInRemain = 0;
    int fadeInTotal = 0;
    double srcPos = 0.0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
} // namespace fmradio

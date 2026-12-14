#pragma once
#include "RingBuffer.h"
#include "DecoderSelect.h"
#include <juce_core/juce_core.h>
#include <atomic>
#include <cstdint>

namespace fmradio
{
struct MeterLevels
{
    float peakL = 0, peakR = 0, rmsL = 0, rmsR = 0, needle = 0;
};

class StreamEngine : public juce::Thread
{
public:
    StreamEngine();
    ~StreamEngine() override;

    void play (const juce::String& url, const juce::String& codec = {}, bool hls = false);
    void stop();

    bool isPlaying() const { return playing.load(); }
    bool isPrimed() const { return primed.load (std::memory_order_acquire); }
    int sourceSampleRate() const { return srcRate.load(); }
    int bufferedFrames() const { return (int) (ring.readable() / 2); }
    uint32_t bufferEpoch() const { return epoch.load (std::memory_order_acquire); }
    int underrunCount() const { return underruns.load(); }
    void resetUnderrunCount() { underruns.store (0); }

    // Called from the audio thread when a processBlock could not fill the host buffer.
    // Drops primed so the jitter buffer can refill; remaining samples are kept.
    void notifyUnderrun();

    // Interleaved stereo at the stream sample rate. Returns frames (not samples) written.
    int popStereo (float* interleaved, int maxFrames);

    // Host-rate output meters / waveform / VU needle. Called from the audio thread.
    void noteOutput (const float* left, const float* right, int frames, double sampleRate);

    void getScope (float* dest, int n); // recent mono mix, for UI waveform
    void getMeters (float& l, float& r) const; // peak L/R, 0..1
    MeterLevels getMeterLevels() const;
    float getNeedle() const { return needleNorm.load (std::memory_order_relaxed); }

    juce::String getNowPlaying() const;
    void setNowPlaying (const juce::String& title);

private:
    void run() override;
    bool runFFmpeg (const juce::String& url);
    bool runMiniMp3 (const juce::String& url);
    bool runMediaFoundation (const juce::String& url, bool preferByteStream);
    void pushStereo (const float* interleaved, int frames, int channels, int rate);
    void resetRingForNewStream();

    juce::CriticalSection lock;
    juce::String pendingUrl, pendingCodec, activeUrl;
    bool pendingHls = false;
    RingBuffer ring;
    std::atomic<bool> playing { false };
    std::atomic<bool> stopReq { false };
    std::atomic<bool> primed { false };
    std::atomic<int> srcRate { 44100 };
    std::atomic<int> underruns { 0 };
    std::atomic<uint32_t> epoch { 0 };

    std::atomic<float> peakL { 0 }, peakR { 0 }, rmsL { 0 }, rmsR { 0 }, needleNorm { 0 };
    float envPeakL = 0, envPeakR = 0, envRmsL = 0, envRmsR = 0, envNeedle = 0;
    float scopeScratch[512] {};
    size_t scopeFill = 0;
    int scopeHopAcc = 0;
    float scopeHopPeak = 0;
    float scopeSnap[2][512] {};
    std::atomic<int> scopePublished { 0 };

    mutable juce::CriticalSection metaLock;
    juce::String nowPlaying;
};
} // namespace fmradio

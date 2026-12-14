// Real-time continuity test: low-bitrate MP3 must play 18 s at a simulated
// 48 kHz / 512-frame host callback rate with zero underruns after preroll.
#include "RadioBrowser.h"
#include "StreamEngine.h"
#include "DecoderSelect.h"
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

using fmradio::looksLikeMp3;

static bool pumpWait (juce::WaitableEvent& ev, unsigned ms)
{
    const auto deadline = juce::Time::getMillisecondCounter() + ms;
    while (! ev.wait (1))
    {
        if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
            mm->runDispatchLoopUntil (50);
        if (juce::Time::getMillisecondCounter() > deadline)
            return false;
    }
    return true;
}

static int resampleDrainCheck()
{
    // Offline: 10 s of 440 Hz sine at 44.1 kHz, consumed at 48 kHz.
    // The leftover FIFO must not systematically drain (old bug: ignore used,
    // throw away unused popped frames).
    constexpr int srcRate = 44100;
    constexpr int hostRate = 48000;
    constexpr int block = 512;
    constexpr int srcTotal = srcRate * 10;
    std::vector<float> src ((size_t) srcTotal);
    for (int i = 0; i < srcTotal; ++i)
        src[(size_t) i] = std::sin (2.0 * 3.14159265358979323846 * 440.0 * (double) i / (double) srcRate);

    juce::LagrangeInterpolator interp;
    interp.reset();
    std::vector<float> fifo (16384, 0.0f);
    std::vector<float> out ((size_t) block);
    int fifoN = 0, srcPos = 0, produced = 0;
    const double ratio = (double) srcRate / (double) hostRate;
    const int hostBlocks = (hostRate * 10) / block;

    for (int b = 0; b < hostBlocks; ++b)
    {
        const int need = (int) std::ceil ((double) block * ratio) + 8;
        const int pull = juce::jmin ((int) fifo.size() - fifoN, juce::jmax (0, need - fifoN + 16));
        const int take = juce::jmin (pull, srcTotal - srcPos);
        if (take > 0)
        {
            std::memcpy (fifo.data() + fifoN, src.data() + srcPos, (size_t) take * sizeof (float));
            fifoN += take;
            srcPos += take;
        }
        if (fifoN < need)
        {
            std::cerr << "RESAMPLE FAIL: underrun at block " << b
                      << " fifo=" << fifoN << " need=" << need
                      << " srcPos=" << srcPos << "\n";
            return 1;
        }
        const int used = interp.process (ratio, fifo.data(), out.data(), block);
        if (used < 0 || used > fifoN)
        {
            std::cerr << "RESAMPLE FAIL: used=" << used << " fifo=" << fifoN << "\n";
            return 1;
        }
        const int remain = fifoN - used;
        if (remain > 0)
            std::memmove (fifo.data(), fifo.data() + used, (size_t) remain * sizeof (float));
        fifoN = remain;
        produced += block;
    }

    const int leftoverSrc = srcTotal - srcPos + fifoN;
    std::cout << "resample fifo: produced=" << produced
              << " consumedSrc=" << srcPos - fifoN
              << " leftoverSrc=" << leftoverSrc << "\n";
    // 10 s at both rates should leave only interpolator state (~a few samples)
    if (leftoverSrc < -64 || leftoverSrc > 256)
    {
        std::cerr << "RESAMPLE FAIL: leftover " << leftoverSrc
                  << " suggests systematic drain or pile-up\n";
        return 1;
    }
    std::cout << "resample fifo: OK\n";
    return 0;
}

static juce::Array<fmradio::Station> searchList (fmradio::RadioBrowser& browser,
                                                 const juce::String& codec, int limit)
{
    juce::Array<fmradio::Station> results;
    juce::WaitableEvent got;
    juce::String err;
    browser.onStations = [&] (juce::Array<fmradio::Station> list, uint32_t)
    {
        results = std::move (list);
        got.signal();
    };
    browser.onError = [&] (juce::String e) { err = e; got.signal(); };
    browser.search ({}, {}, {}, "votes", limit, codec, 0);
    if (! pumpWait (got, 20000))
    {
        std::cerr << "timeout Radio Browser err=" << err << "\n";
        return {};
    }
    return results;
}

static juce::String resolveUrl (fmradio::RadioBrowser& browser, const fmradio::Station& s)
{
    juce::String playUrl = s.url;
    juce::WaitableEvent resolved;
    browser.onResolved = [&] (juce::String url, juce::String)
    {
        if (url.isNotEmpty()) playUrl = url;
        resolved.signal();
    };
    browser.resolveAndPlayUrl (s.uuid);
    pumpWait (resolved, 8000);
    return playUrl;
}

static bool isLowMp3 (const fmradio::Station& s)
{
    return s.hls == 0 && s.url.isNotEmpty()
        && looksLikeMp3 (s.codec, s.url);
}

static int runContinuity (fmradio::RadioBrowser& browser, fmradio::StreamEngine& engine,
                          const fmradio::Station& chosen)
{
    const juce::String playUrl = resolveUrl (browser, chosen);
    std::cout << "Continuity: " << chosen.name << " [" << chosen.countryCode << "] "
              << chosen.codec << " " << chosen.bitrate << "kbps\n"
              << "url: " << playUrl << "\n";

    engine.resetUnderrunCount();
    engine.play (playUrl, chosen.codec, chosen.hls != 0);

    const auto primeDeadline = juce::Time::getMillisecondCounter() + 15000;
    while (! engine.isPrimed())
    {
        if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
            mm->runDispatchLoopUntil (20);
        else
            juce::Thread::sleep (20);
        if (juce::Time::getMillisecondCounter() > primeDeadline)
        {
            std::cerr << "FAIL: never primed (buf=" << engine.bufferedFrames() << ")\n";
            engine.stop();
            return 1;
        }
    }
    std::cout << "primed after wait, buf=" << engine.bufferedFrames()
              << " srcRate=" << engine.sourceSampleRate() << "\n";

    // Simulate a 48 kHz host pulling blocks in real time, with leftover FIFO
    // so unused source frames are not discarded.
    constexpr int hostRate = 48000;
    constexpr int hostBlock = 512;
    constexpr int playMs = 18000;
    const double srcRate = (double) juce::jmax (8000, engine.sourceSampleRate());
    const double ratio = srcRate / (double) hostRate;
    const bool sameRate = std::abs (srcRate - (double) hostRate) < 0.5;

    std::vector<float> fifo (16384 * 2, 0.0f);
    std::vector<float> pop (16384 * 2, 0.0f);
    std::vector<float> leftIn (16384), rightIn (16384), leftOut (hostBlock + 16), rightOut (hostBlock + 16);
    juce::LagrangeInterpolator interp[2];
    interp[0].reset();
    interp[1].reset();
    int fifoFrames = 0;
    int hostUnderruns = 0;
    int blocks = 0;
    int silentBlocks = 0;
    double acc = 0, peak = 0;
    int outFrames = 0;
    int minBuf = engine.bufferedFrames();
    int maxBuf = minBuf;

    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const int numBlocks = (hostRate * playMs / 1000) / hostBlock;

    for (int b = 0; b < numBlocks; ++b)
    {
        const double due = t0 + (1000.0 * (double) b * (double) hostBlock) / (double) hostRate;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (due > now)
            juce::Thread::sleep (juce::jmax (1, (int) (due - now)));
        else if (now - due > 40.0)
        {
            // We're late (box load). Don't skip the block, but note it;
            // a late consumer can falsely underrun, so keep going.
        }

        if (! engine.isPrimed())
        {
            ++hostUnderruns;
            fifoFrames = 0;
            interp[0].reset();
            interp[1].reset();
            ++blocks;
            continue;
        }

        const int needSrc = sameRate ? hostBlock : (int) std::ceil ((double) hostBlock * ratio) + 8;
        const int room = juce::jmax (0, (int) fifo.size() / 2 - fifoFrames);
        const int pull = juce::jmin (room, juce::jmax (0, needSrc - fifoFrames + 16));
        if (pull > 0)
        {
            const int got = engine.popStereo (pop.data(), pull);
            if (got > 0)
            {
                std::memcpy (fifo.data() + (size_t) fifoFrames * 2,
                             pop.data(),
                             (size_t) got * 2 * sizeof (float));
                fifoFrames += got;
            }
        }

        if (fifoFrames < needSrc)
        {
            engine.notifyUnderrun();
            ++hostUnderruns;
            fifoFrames = 0;
            interp[0].reset();
            interp[1].reset();
            ++blocks;
            continue;
        }

        int used = hostBlock;
        if (sameRate)
        {
            used = hostBlock;
        }
        else
        {
            for (int i = 0; i < fifoFrames; ++i)
            {
                leftIn[(size_t) i] = fifo[(size_t) i * 2];
                rightIn[(size_t) i] = fifo[(size_t) i * 2 + 1];
            }
            const int usedL = interp[0].process (ratio, leftIn.data(), leftOut.data(), hostBlock);
            const int usedR = interp[1].process (ratio, rightIn.data(), rightOut.data(), hostBlock);
            used = juce::jlimit (0, fifoFrames, juce::jmax (usedL, usedR));
        }

        double blockAcc = 0, blockPeak = 0;
        const float* play = sameRate ? fifo.data() : nullptr;
        for (int i = 0; i < hostBlock; ++i)
        {
            const float l = sameRate ? play[(size_t) i * 2] : leftOut[(size_t) i];
            const float r = sameRate ? play[(size_t) i * 2 + 1] : rightOut[(size_t) i];
            blockAcc += (double) l * l + (double) r * r;
            blockPeak = std::max (blockPeak, (double) std::max (std::abs (l), std::abs (r)));
        }
        acc += blockAcc;
        peak = std::max (peak, blockPeak);
        outFrames += hostBlock;
        if (blockPeak < 1.0e-6) ++silentBlocks;

        const int remain = fifoFrames - used;
        if (remain > 0)
            std::memmove (fifo.data(), fifo.data() + (size_t) used * 2,
                          (size_t) remain * 2 * sizeof (float));
        fifoFrames = juce::jmax (0, remain);

        const int buf = engine.bufferedFrames();
        minBuf = juce::jmin (minBuf, buf);
        maxBuf = juce::jmax (maxBuf, buf);
        ++blocks;

        if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
            mm->runDispatchLoopUntil (1);
    }

    engine.stop();
    juce::Thread::sleep (150);

    const double rms = outFrames > 0 ? std::sqrt (acc / (double) (outFrames * 2)) : 0.0;
    const int engineUnderruns = engine.underrunCount();
    const double elapsed = juce::Time::getMillisecondCounterHiRes() - t0;
    std::cout << "continuity: blocks=" << blocks
              << " outFrames=" << outFrames
              << " rms=" << rms
              << " peak=" << peak
              << " silentBlocks=" << silentBlocks
              << " hostUnderruns=" << hostUnderruns
              << " engineUnderruns=" << engineUnderruns
              << " bufMin=" << minBuf
              << " bufMax=" << maxBuf
              << " elapsedMs=" << (int) elapsed << "\n";

    if (hostUnderruns != 0 || engineUnderruns != 0)
    {
        std::cerr << "FAIL: underruns during paced playback\n";
        return 2;
    }
    if (outFrames < hostRate * 15 || rms < 1.0e-5)
    {
        std::cerr << "FAIL: not enough audible audio\n";
        return 3;
    }
    std::cout << "continuity: OK\n";
    return 0;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;

    if (resampleDrainCheck() != 0)
        return 5;

    fmradio::RadioBrowser browser;
    fmradio::StreamEngine engine;

    auto results = searchList (browser, "mp3", 300);
    std::cout << "api: " << browser.currentBase() << " stations=" << results.size() << "\n";

    juce::Array<fmradio::Station> cand;
    auto addIf = [&] (int minBr, int maxBr, bool httpsOnly)
    {
        for (auto& s : results)
            if (isLowMp3 (s) && s.bitrate >= minBr && s.bitrate <= maxBr
                && s.url.startsWithIgnoreCase ("https://") == httpsOnly)
                cand.add (s);
    };
    // Prefer documented low bitrate. 0 means "unknown" and is tried last.
    // HTTPS first (this box often needs it).
    addIf (1, 64, true);
    addIf (1, 64, false);
    addIf (65, 96, true);
    addIf (65, 96, false);
    addIf (97, 128, true);
    addIf (97, 128, false);
    addIf (129, 10000, true);
    addIf (129, 10000, false);
    addIf (0, 0, true);
    addIf (0, 0, false);

    // unique by uuid
    juce::Array<fmradio::Station> unique;
    juce::StringArray seen;
    for (auto& s : cand)
    {
        if (seen.contains (s.uuid)) continue;
        seen.add (s.uuid);
        unique.add (s);
    }

    std::cout << "mp3 candidates=" << unique.size() << "\n";
    for (int i = 0; i < juce::jmin (8, unique.size()); ++i)
    {
        auto& s = unique.getReference (i);
        std::cout << "  try[" << i << "] " << s.name << " " << s.bitrate << "kbps "
                  << s.codec << "\n";
        const int rc = runContinuity (browser, engine, s);
        if (rc == 0)
        {
            std::cout << "OK: continuous low-bitrate MP3 playback verified\n";
            return 0;
        }
        // station dead / TLS fail: try the next one
        if (rc == 1)
            continue;
        // real underruns or silence on a station that primed: fail the test
        return rc;
    }

    std::cerr << "FAIL: no low-bitrate MP3 station could be primed\n";
    return 4;
}

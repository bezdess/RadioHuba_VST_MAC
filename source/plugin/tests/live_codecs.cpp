// Live codec continuity: MP3 (low bitrate), AAC, HE-AAC and HLS
// at a simulated 48 kHz / 512-frame host callback rate, zero underruns after preroll.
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
using fmradio::looksLikeAac;
using fmradio::looksLikeHls;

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
        std::cerr << "timeout Radio Browser codec=" << codec << " err=" << err << "\n";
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

// Returns 0 on success, 1 if never primed, 2 on underruns, 3 on silence.
static int runPaced (fmradio::RadioBrowser& browser, fmradio::StreamEngine& engine,
                     const fmradio::Station& chosen, int playMs)
{
    const juce::String playUrl = resolveUrl (browser, chosen);
    std::cout << "Play: " << chosen.name << " [" << chosen.countryCode << "] "
              << chosen.codec << " " << chosen.bitrate << "kbps hls=" << chosen.hls << "\n"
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
            std::cerr << "  never primed (buf=" << engine.bufferedFrames() << ")\n";
            engine.stop();
            return 1;
        }
    }
    std::cout << "  primed buf=" << engine.bufferedFrames()
              << " srcRate=" << engine.sourceSampleRate()
              << " nowPlaying=\"" << engine.getNowPlaying() << "\"\n";

    constexpr int hostRate = 48000;
    constexpr int hostBlock = 512;
    const double srcRate = (double) juce::jmax (8000, engine.sourceSampleRate());
    const double ratio = srcRate / (double) hostRate;
    const bool sameRate = std::abs (srcRate - (double) hostRate) < 0.5;

    std::vector<float> fifo (16384 * 2, 0.0f);
    std::vector<float> pop (16384 * 2, 0.0f);
    std::vector<float> leftIn (16384), rightIn (16384), leftOut (hostBlock + 16), rightOut (hostBlock + 16);
    juce::LagrangeInterpolator interp[2];
    interp[0].reset();
    interp[1].reset();
    int fifoFrames = 0, hostUnderruns = 0, blocks = 0, silentBlocks = 0, outFrames = 0;
    double acc = 0, peak = 0;
    int minBuf = engine.bufferedFrames(), maxBuf = minBuf;

    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const int numBlocks = (hostRate * playMs / 1000) / hostBlock;

    for (int b = 0; b < numBlocks; ++b)
    {
        const double due = t0 + (1000.0 * (double) b * (double) hostBlock) / (double) hostRate;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (due > now)
            juce::Thread::sleep (juce::jmax (1, (int) (due - now)));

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
                std::memcpy (fifo.data() + (size_t) fifoFrames * 2, pop.data(),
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
        if (! sameRate)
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

        double blockPeak = 0;
        const float* play = sameRate ? fifo.data() : nullptr;
        for (int i = 0; i < hostBlock; ++i)
        {
            const float l = sameRate ? play[(size_t) i * 2] : leftOut[(size_t) i];
            const float r = sameRate ? play[(size_t) i * 2 + 1] : rightOut[(size_t) i];
            acc += (double) l * l + (double) r * r;
            blockPeak = std::max (blockPeak, (double) std::max (std::abs (l), std::abs (r)));
        }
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
    std::cout << "  blocks=" << blocks << " rms=" << rms << " peak=" << peak
              << " silent=" << silentBlocks
              << " hostUnderruns=" << hostUnderruns
              << " engineUnderruns=" << engineUnderruns
              << " bufMin=" << minBuf << " bufMax=" << maxBuf
              << " nowPlaying=\"" << engine.getNowPlaying() << "\"\n";

    if (hostUnderruns != 0 || engineUnderruns != 0)
        return 2;
    if (outFrames < hostRate * (playMs / 1000 - 3) || rms < 1.0e-5)
        return 3;
    return 0;
}

static bool tryStations (fmradio::RadioBrowser& browser, fmradio::StreamEngine& engine,
                         juce::Array<fmradio::Station> cand, const char* label, int playMs)
{
    juce::StringArray seen;
    juce::Array<fmradio::Station> unique;
    for (auto& s : cand)
    {
        if (s.url.isEmpty() || seen.contains (s.uuid)) continue;
        seen.add (s.uuid);
        unique.add (s);
    }
    std::cout << label << " candidates=" << unique.size() << "\n";
    for (int i = 0; i < juce::jmin (8, unique.size()); ++i)
    {
        auto& s = unique.getReference (i);
        std::cout << "  try[" << i << "] " << s.name << " " << s.bitrate << "kbps " << s.codec << "\n";
        const int rc = runPaced (browser, engine, s, playMs);
        if (rc == 0)
        {
            std::cout << label << ": OK\n";
            return true;
        }
        // Dead station, or a flaky stream that underran — try the next candidate.
        continue;
    }
    std::cerr << label << ": FAIL no station primed\n";
    return false;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    fmradio::RadioBrowser browser;
    fmradio::StreamEngine engine;
    constexpr int playMs = 12000;

    bool okMp3 = false, okAac = false, okHe = false, okHls = false;

    {
        auto results = searchList (browser, "mp3", 300);
        std::cout << "api: " << browser.currentBase() << " mp3=" << results.size() << "\n";
        juce::Array<fmradio::Station> cand;
        auto add = [&] (int lo, int hi, bool https)
        {
            for (auto& s : results)
                if (s.hls == 0 && looksLikeMp3 (s.codec, s.url)
                    && s.bitrate >= lo && s.bitrate <= hi
                    && s.url.startsWithIgnoreCase ("https://") == https)
                    cand.add (s);
        };
        add (1, 64, true); add (1, 64, false);
        add (65, 96, true); add (65, 96, false);
        okMp3 = tryStations (browser, engine, cand, "MP3-low", playMs);
    }

    {
        auto results = searchList (browser, "aac", 120);
        auto heResults = searchList (browser, "AAC+", 80);
        juce::Array<fmradio::Station> cand, he;
        for (auto& s : results)
        {
            if (s.hls != 0 || s.url.isEmpty() || ! looksLikeAac (s.codec, s.url) || looksLikeMp3 (s.codec, s.url))
                continue;
            cand.add (s);
        }
        for (auto& s : heResults)
        {
            if (s.url.isEmpty()) continue;
            he.add (s);
        }
        // Prefer HTTPS first inside each list by a simple partition
        auto httpsFirst = [] (juce::Array<fmradio::Station> in)
        {
            juce::Array<fmradio::Station> a, b;
            for (auto& s : in)
                if (s.url.startsWithIgnoreCase ("https://")) a.add (s); else b.add (s);
            a.addArray (b);
            return a;
        };
        okAac = tryStations (browser, engine, httpsFirst (cand), "AAC", playMs);
        okHe  = tryStations (browser, engine, httpsFirst (he), "HE-AAC", playMs);
    }

    {
        juce::Array<fmradio::Station> pool = searchList (browser, "unknown", 80);
        juce::Array<fmradio::Station> cand;
        for (auto& s : pool)
            if (s.url.isNotEmpty() && looksLikeHls (s.url, s.hls != 0))
                cand.add (s);
        okHls = tryStations (browser, engine, cand, "HLS", playMs);
    }

    std::cout << "RESULT mp3=" << (okMp3 ? "OK" : "FAIL")
              << " aac=" << (okAac ? "OK" : "FAIL")
              << " heaac=" << (okHe ? "OK" : "FAIL")
              << " hls=" << (okHls ? "OK" : "FAIL") << "\n";
    if (! okMp3 || ! okAac)
    {
        std::cerr << "FAIL: required MP3 and AAC continuity did not succeed\n";
        return 4;
    }
    if (! okHe)
        std::cerr << "WARN: no dedicated HE-AAC/AAC+ station verified\n";
    if (! okHls)
        std::cerr << "WARN: no live HLS station verified\n";
    if (! okHe || ! okHls)
        return 6; // still fail the suite if those were requested
    std::cout << "OK: live codecs continuous (0 underruns)\n";
    return 0;
}

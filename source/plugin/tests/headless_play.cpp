// Headless Radio Browser + stream decode test (MP3 / AAC / HLS) and decoder dispatch checks.
#include "RadioBrowser.h"
#include "StreamEngine.h"
#include "DecoderSelect.h"
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <iostream>
#include <cmath>
#include <vector>

using fmradio::looksLikeHls;
using fmradio::looksLikeAac;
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

static int runDispatchChecks()
{
    int fails = 0;
    auto expect = [&] (bool cond, const char* msg)
    {
        if (! cond) { std::cerr << "DISPATCH FAIL: " << msg << "\n"; ++fails; }
    };

    expect (looksLikeHls ("https://ex.com/live.m3u8", false), "m3u8 url is HLS");
    expect (looksLikeHls ("https://ex.com/x", true), "hls flag");
    expect (! looksLikeHls ("https://ex.com/stream.mp3", false), "mp3 is not HLS");
    expect (looksLikeAac ("AAC+", "http://x"), "AAC+ codec");
    expect (looksLikeAac ("AAC", "http://x"), "AAC codec");
    expect (looksLikeAac ("HE-AAC", "http://x"), "HE-AAC codec");
    expect (looksLikeAac ("", "http://host/s.aac"), "aac extension");
    expect (! looksLikeAac ("MP3", "http://host/s.mp3"), "mp3 is not AAC");
    expect (looksLikeMp3 ("MP3", "http://x"), "MP3 codec");
    expect (looksLikeMp3 ("", "http://x/foo.mp3"), "mp3 extension");

    auto winAac = fmradio::decoderChain ("http://s", "AAC+", false, fmradio::DecoderHost::Windows);
    expect (winAac.size() >= 1 && winAac[0] == fmradio::DecoderKind::FFmpeg, "Win AAC prefers FFmpeg");
    auto winHls = fmradio::decoderChain ("http://s.m3u8", "", true, fmradio::DecoderHost::Windows);
    expect (winHls.size() >= 1 && winHls[0] == fmradio::DecoderKind::FFmpeg, "Win HLS prefers FFmpeg");
    auto winMp3 = fmradio::decoderChain ("http://s.mp3", "MP3", false, fmradio::DecoderHost::Windows);
    expect (winMp3.size() >= 1 && winMp3[0] == fmradio::DecoderKind::FFmpeg, "Win MP3 prefers FFmpeg");
    expect (winMp3.size() >= 3 && winMp3[1] == fmradio::DecoderKind::MiniMp3 && winMp3[2] == fmradio::DecoderKind::MediaFoundation, "Win MP3 falls back to minimp3 then MF");
    auto lin = fmradio::decoderChain ("http://s.m3u8", "AAC", true, fmradio::DecoderHost::Other);
    expect (lin.size() >= 1 && lin[0] == fmradio::DecoderKind::FFmpeg, "Linux prefers FFmpeg");
    if (fails == 0) std::cout << "dispatch checks: OK\n";
    return fails;
}

static bool tryPlay (fmradio::RadioBrowser& browser, fmradio::StreamEngine& engine,
                     const fmradio::Station& chosen)
{
    juce::String playUrl = chosen.url;
    juce::WaitableEvent resolved;
    browser.onResolved = [&] (juce::String url, juce::String)
    {
        if (url.isNotEmpty()) playUrl = url;
        resolved.signal();
    };
    browser.resolveAndPlayUrl (chosen.uuid);
    pumpWait (resolved, 8000);

    std::cout << "Trying: " << chosen.name << " [" << chosen.countryCode << "] "
              << chosen.codec << " " << chosen.bitrate << "kbps hls=" << chosen.hls << "\n"
              << "url: " << playUrl << "\n";

    engine.play (playUrl, chosen.codec, chosen.hls != 0);
    std::vector<float> buf (4096);
    int frames = 0;
    double acc = 0, peak = 0;
    for (int i = 0; i < 50; ++i)
    {
        juce::Thread::sleep (100);
        int n = engine.popStereo (buf.data(), 2048);
        frames += n;
        for (int s = 0; s < n * 2; ++s)
        {
            acc += (double) buf[(size_t) s] * buf[(size_t) s];
            peak = std::max (peak, (double) std::abs (buf[(size_t) s]));
        }
        if (frames > 4096 && acc > 0) break;
    }
    engine.stop();
    juce::Thread::sleep (150);
    double rms = frames > 0 ? std::sqrt (acc / (double) (frames * 2)) : 0.0;
    std::cout << "  frames=" << frames << " rms=" << rms << " peak=" << peak
              << " srcRate=" << engine.sourceSampleRate() << "\n";
    return frames >= 1024 && rms >= 1.0e-5;
}

static juce::Array<fmradio::Station> searchList (fmradio::RadioBrowser& browser,
                                                 const juce::String& tag,
                                                 const juce::String& codec = {},
                                                 int hls = -1)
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
    browser.search (tag, {}, {}, "votes", 40, codec, hls);
    if (! pumpWait (got, 20000))
    {
        std::cerr << "timeout Radio Browser tag=" << tag << " err=" << err << "\n";
        return {};
    }
    return results;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    if (runDispatchChecks() != 0)
        return 5;

    fmradio::RadioBrowser browser;
    fmradio::StreamEngine engine;

    bool okMp3 = false, okAac = false, okHls = false;

    // MP3: popular HTTPS first
    {
        auto results = searchList (browser, {});
        std::cout << "api: " << browser.currentBase() << " stations=" << results.size() << "\n";
        juce::Array<fmradio::Station> cand;
        for (auto& s : results)
            if (s.hls == 0 && s.url.isNotEmpty() && looksLikeMp3 (s.codec, s.url)
                && s.url.startsWithIgnoreCase ("https://"))
                cand.add (s);
        for (auto& s : results)
            if (s.hls == 0 && s.url.isNotEmpty() && looksLikeMp3 (s.codec, s.url)
                && ! s.url.startsWithIgnoreCase ("https://"))
                cand.add (s);
        for (int i = 0; i < juce::jmin (6, cand.size()); ++i)
            if (tryPlay (browser, engine, cand.getReference (i))) { okMp3 = true; break; }
    }

    // AAC / AAC+
    {
        auto results = searchList (browser, {}, "aac");
        if (results.isEmpty())
            results = searchList (browser, {});
        juce::Array<fmradio::Station> cand;
        for (auto& s : results)
            if (s.hls == 0 && s.url.isNotEmpty() && looksLikeAac (s.codec, s.url)
                && ! looksLikeMp3 (s.codec, s.url) && s.url.startsWithIgnoreCase ("https://"))
                cand.add (s);
        for (auto& s : results)
            if (s.hls == 0 && s.url.isNotEmpty() && looksLikeAac (s.codec, s.url)
                && ! looksLikeMp3 (s.codec, s.url) && ! s.url.startsWithIgnoreCase ("https://"))
                cand.add (s);
        // If the untagged popular list is light on AAC, do a dedicated search
        if (cand.size() < 3)
        {
            // Radio Browser tag isn't "aac"; we rely on codec field. Fetch more without tag already done.
        }
        for (int i = 0; i < juce::jmin (8, cand.size()); ++i)
            if (tryPlay (browser, engine, cand.getReference (i))) { okAac = true; break; }
    }

    // HLS: look for hls=1 in a broader list (search doesn't filter hls, so scan popular + a news tag)
    {
        // Radio Browser's hls=1 filter is unreliable; codec=unknown is how many
        // HLS/m3u8 stations are listed.
        juce::Array<fmradio::Station> pool = searchList (browser, {}, "unknown");
        if (pool.isEmpty())
            pool = searchList (browser, {}, {}, 1);
        juce::Array<fmradio::Station> cand;
        for (auto& s : pool)
            if (s.url.isNotEmpty() && looksLikeHls (s.url, s.hls != 0))
                cand.add (s);
        for (int i = 0; i < juce::jmin (8, cand.size()); ++i)
            if (tryPlay (browser, engine, cand.getReference (i))) { okHls = true; break; }
    }

    std::cout << "RESULT mp3=" << (okMp3 ? "OK" : "FAIL")
              << " aac=" << (okAac ? "OK" : "FAIL")
              << " hls=" << (okHls ? "OK" : "FAIL") << "\n";
    if (! okMp3 || ! okAac)
    {
        std::cerr << "FAIL: required MP3 and AAC live decode did not succeed\n";
        return 4;
    }
    if (! okHls)
        std::cerr << "WARN: no live HLS station decoded (optional on this network)\n";
    std::cout << "OK: live decode pipeline verified\n";
    return 0;
}

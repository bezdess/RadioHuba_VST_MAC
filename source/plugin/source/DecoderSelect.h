#pragma once
#include <juce_core/juce_core.h>

namespace fmradio
{
enum class DecoderKind
{
    MiniMp3,
    MediaFoundation,
    FFmpeg
};

inline bool looksLikeHls (const juce::String& url, bool hlsFlag)
{
    if (hlsFlag) return true;
    auto u = url.toLowerCase();
    return u.contains (".m3u8") || u.contains ("m3u8?") || u.contains ("/hls/")
        || u.contains ("format=m3u8") || u.contains ("playlist.m3u");
}

inline bool looksLikeAac (const juce::String& codec, const juce::String& url)
{
    auto c = codec.toLowerCase();
    if (c.contains ("aac") || c.contains ("heaac") || c == "mp4" || c == "m4a")
        return true;
    auto u = url.toLowerCase();
    return u.contains (".aac") || u.contains (".m4a") || u.contains (".mp4");
}

inline bool looksLikeMp3 (const juce::String& codec, const juce::String& url)
{
    auto c = codec.toLowerCase();
    if (c.contains ("mp3") || c.contains ("mpeg"))
        return true;
    auto u = url.toLowerCase();
    return u.contains (".mp3");
}

enum class DecoderHost { Current, Windows, Other };

/** Ordered list of decoders to try on this platform for a given station. */
inline juce::Array<DecoderKind> decoderChain (const juce::String& url,
                                              const juce::String& codec,
                                              bool hls,
                                              DecoderHost host = DecoderHost::Current)
{
    juce::Array<DecoderKind> out;
    auto add = [&out] (DecoderKind k)
    {
        if (! out.contains (k))
            out.add (k);
    };

    bool windows = (host == DecoderHost::Windows);
    if (host == DecoderHost::Current)
#if JUCE_WINDOWS
        windows = true;
#else
        windows = false;
#endif

    // Same order on every platform: FFmpeg (MP3, AAC, HE-AAC, HLS) first,
    // then minimp3, then Windows Media Foundation as a last-resort fallback.
    juce::ignoreUnused (url, codec, hls, windows);
    add (DecoderKind::FFmpeg);
    add (DecoderKind::MiniMp3);
    if (windows)
        add (DecoderKind::MediaFoundation);
    return out;
}
} // namespace fmradio

#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <memory>

namespace fmradio
{
// Strips Shoutcast/Icecast ICY metadata from an HTTP body and reports StreamTitle.
class IcyInputStream : public juce::InputStream
{
public:
    IcyInputStream (std::unique_ptr<juce::InputStream> source, int metaInt,
                    std::function<void (const juce::String&)> onTitle)
        : src (std::move (source)), icyMetaInt (metaInt),
          bytesUntilMeta (metaInt), onTitle (std::move (onTitle))
    {
    }

    juce::int64 getTotalLength() override { return -1; }
    bool isExhausted() override { return src == nullptr || (src->isExhausted() && pending <= 0); }
    juce::int64 getPosition() override { return audioBytesRead; }
    bool setPosition (juce::int64) override { return false; }

    int read (void* destBuffer, int maxBytes) override
    {
        if (src == nullptr || maxBytes <= 0)
            return 0;
        auto* out = static_cast<char*> (destBuffer);
        int written = 0;
        while (written < maxBytes)
        {
            if (icyMetaInt > 0 && bytesUntilMeta <= 0)
            {
                if (! readMetadata())
                    break;
                bytesUntilMeta = icyMetaInt;
                continue;
            }
            int want = maxBytes - written;
            if (icyMetaInt > 0)
                want = juce::jmin (want, bytesUntilMeta);
            const int n = src->read (out + written, want);
            if (n <= 0)
                break;
            written += n;
            bytesUntilMeta -= n;
            audioBytesRead += n;
        }
        juce::ignoreUnused (pending);
        return written;
    }

private:
    bool readMetadata()
    {
        unsigned char lenByte = 0;
        if (src->read (&lenByte, 1) <= 0)
            return false;
        const int n = (int) lenByte * 16;
        if (n <= 0)
            return true;
        juce::MemoryBlock mb ((size_t) n, true);
        int got = 0;
        while (got < n)
        {
            const int k = src->read (static_cast<char*> (mb.getData()) + got, n - got);
            if (k <= 0)
                break;
            got += k;
        }
        const juce::String meta = juce::String::fromUTF8 (static_cast<const char*> (mb.getData()), got);
        auto parse = [&] (const juce::String& key) -> juce::String
        {
            int p = meta.indexOfIgnoreCase (key + "='");
            juce::juce_wchar quote = '\'';
            if (p < 0)
            {
                p = meta.indexOfIgnoreCase (key + "=\"");
                quote = '"';
            }
            if (p < 0)
                return {};
            const int start = p + key.length() + 2;
            const int end = meta.indexOfChar (start, quote);
            if (end < 0)
                return meta.substring (start).trim();
            return meta.substring (start, end).trim();
        };
        const auto title = parse ("StreamTitle");
        if (title.isNotEmpty() && onTitle)
            onTitle (title);
        return true;
    }

    std::unique_ptr<juce::InputStream> src;
    int icyMetaInt = 0;
    int bytesUntilMeta = 0;
    int pending = 0;
    juce::int64 audioBytesRead = 0;
    std::function<void (const juce::String&)> onTitle;
};

inline int icyMetaIntFromHeaders (const juce::StringPairArray& headers)
{
    for (int i = 0; i < headers.size(); ++i)
        if (headers.getAllKeys()[i].equalsIgnoreCase ("icy-metaint"))
            return headers.getAllValues()[i].getIntValue();
    return 0;
}

inline std::unique_ptr<juce::InputStream> openIcyStream (const juce::String& url,
                                                         const juce::String& userAgent,
                                                         std::function<void (const juce::String&)> onTitle)
{
    juce::URL u (url);
    auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs (15000)
                    .withNumRedirectsToFollow (8)
                    .withExtraHeaders (juce::String ("User-Agent: ") + userAgent + "\r\n"
                                       "Icy-MetaData: 1\r\n");
    std::unique_ptr<juce::InputStream> in (u.createInputStream (opts));
    if (in == nullptr)
        return {};

    int metaInt = 0;
    if (auto* web = dynamic_cast<juce::WebInputStream*> (in.get()))
    {
        metaInt = icyMetaIntFromHeaders (web->getResponseHeaders());
    }
    if (metaInt <= 0)
        return in;
    return std::make_unique<IcyInputStream> (std::move (in), metaInt, std::move (onTitle));
}
} // namespace fmradio

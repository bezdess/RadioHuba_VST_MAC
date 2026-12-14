#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstring>
#include <cmath>

namespace fmradio
{
juce::AudioProcessorValueTreeState::ParameterLayout Processor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "volume", 1 }, "Volume",
        juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f), -6.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));
    return { p.begin(), p.end() };
}

Processor::Processor()
    : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "FMRADIO", createLayout())
{
    browser.onStations = [this] (juce::Array<Station> list, uint32_t token)
    {
        if (token != 0 && token != listReq.load())
            return;
        {
            const juce::ScopedLock sl (uiLock);
            stations = std::move (list);
            if (stations.size() > 0)
                statusText = juce::String (stations.size()) + " stations";
            else if (statusText != "offline")
                statusText = "no stations";
        }
        notifyUi();
    };
    browser.onRandomStation = [this] (Station s)
    {
        if (s.uuid.isNotEmpty())
            playStation (s);
    };
    browser.onCountries = [this] (juce::Array<CountryCount> list)
    {
        {
            const juce::ScopedLock sl (uiLock);
            countries = std::move (list);
        }
        notifyUi();
    };
    browser.onResolved = [this] (juce::String url, juce::String uuid)
    {
        juce::String playUrl = url;
        Station st;
        {
            const juce::ScopedLock sl (uiLock);
            if (current.uuid == uuid && playUrl.isEmpty())
                playUrl = current.url;
            st = current;
        }
        if (playUrl.isNotEmpty())
            stream.play (playUrl, st.codec, st.hls != 0);
        notifyUi();
    };
    browser.onError = [this] (juce::String err)
    {
        if (err == "No random station")
        {
            notifyUi();
            return;
        }
        {
            const juce::ScopedLock sl (uiLock);
            lastError = err;
            // Only the in-flight list request shows OFFLINE (match the web). A
            // failed sidecar fetch (one genre tag, countries, resolve) must not
            // wipe a visible list or a finished load.
            if (stations.isEmpty() && statusText == "loading...")
                statusText = "offline";
        }
        notifyUi();
    };

    browser.requestCountries();
    refreshStations();
}

Processor::~Processor()
{
    stream.stop();
    browser.stopThread (3000);
}

void Processor::notifyUi()
{
    if (onUiRefresh)
        juce::MessageManager::callAsync ([this] { if (onUiRefresh) onUiRefresh(); });
}

void Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostRate = sampleRate;
    const int fifoFrames = juce::jmax (samplesPerBlock * 16, 16384);
    srcFifo.resize ((size_t) fifoFrames * 2);
    srcFifoFrames = 0;
    fifoEpoch = 0;
    wasPrimed = false;
    fadeInRemain = 0;
    fadeInTotal = 0;
    popBuf.resize ((size_t) fifoFrames * 2);
    leftIn.resize ((size_t) fifoFrames);
    rightIn.resize ((size_t) fifoFrames);
    leftOut.resize ((size_t) samplesPerBlock + 16);
    rightOut.resize ((size_t) samplesPerBlock + 16);
    interp[0].reset();
    interp[1].reset();
}

void Processor::releaseResources() {}

bool Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    buffer.clear();

    const int n = buffer.getNumSamples();
    const int nCh = buffer.getNumChannels();
    if (n <= 0 || nCh <= 0) return;

    struct CommitMeters
    {
        StreamEngine& engine;
        juce::AudioBuffer<float>& buffer;
        int n, nCh;
        double rate;
        ~CommitMeters()
        {
            const float* l = buffer.getReadPointer (0);
            const float* r = nCh > 1 ? buffer.getReadPointer (1) : nullptr;
            engine.noteOutput (l, r, n, rate);
        }
    } commit { stream, buffer, n, nCh, hostRate };

    const float db = apvts.getRawParameterValue ("volume")->load();
    const float gain = juce::Decibels::decibelsToGain (db, -60.0f);

    const uint32_t epoch = stream.bufferEpoch();
    if (! stream.isPrimed())
    {
        if (epoch != fifoEpoch)
        {
            srcFifoFrames = 0;
            fifoEpoch = epoch;
            interp[0].reset();
            interp[1].reset();
        }
        wasPrimed = false;
        fadeInRemain = 0;
        return;
    }

    if (! wasPrimed)
    {
        wasPrimed = true;
        fadeInTotal = juce::jlimit (1, n, (int) std::lround (hostRate * 0.010));
        fadeInRemain = fadeInTotal;
        if (epoch != fifoEpoch)
        {
            srcFifoFrames = 0;
            fifoEpoch = epoch;
            interp[0].reset();
            interp[1].reset();
        }
    }

    const double srcRate = (double) juce::jmax (8000, stream.sourceSampleRate());
    const double ratio = srcRate / juce::jmax (8000.0, hostRate);
    const bool sameRate = std::abs (srcRate - hostRate) < 0.5;
    const int needSrc = sameRate ? n : (int) std::ceil ((double) n * ratio) + 8;

    const int fifoCap = (int) srcFifo.size() / 2;
    const int room = juce::jmax (0, fifoCap - srcFifoFrames);
    const int pull = juce::jmin (room, juce::jmax (0, needSrc - srcFifoFrames + 16));
    if (pull > 0)
    {
        const int got = stream.popStereo (popBuf.data(), pull);
        if (got > 0)
        {
            std::memcpy (srcFifo.data() + (size_t) srcFifoFrames * 2,
                         popBuf.data(),
                         (size_t) got * 2 * sizeof (float));
            srcFifoFrames += got;
        }
    }

    if (srcFifoFrames < needSrc)
    {
        stream.notifyUnderrun();
        srcFifoFrames = 0;
        interp[0].reset();
        interp[1].reset();
        wasPrimed = false;
        fadeInRemain = 0;
        return;
    }

    int used = n;
    if (sameRate)
    {
        for (int i = 0; i < n; ++i)
        {
            const float l = srcFifo[(size_t) i * 2] * gain;
            const float r = srcFifo[(size_t) i * 2 + 1] * gain;
            buffer.setSample (0, i, l);
            if (nCh > 1) buffer.setSample (1, i, r);
        }
        used = n;
    }
    else
    {
        for (int i = 0; i < srcFifoFrames; ++i)
        {
            leftIn[(size_t) i] = srcFifo[(size_t) i * 2];
            rightIn[(size_t) i] = srcFifo[(size_t) i * 2 + 1];
        }
        // 4-arg process() requires at least ratio * n input frames and returns
        // how many were consumed. Leftovers stay in srcFifo for the next block.
        const int usedL = interp[0].process (ratio, leftIn.data(), leftOut.data(), n);
        const int usedR = interp[1].process (ratio, rightIn.data(), rightOut.data(), n);
        used = juce::jlimit (0, srcFifoFrames, juce::jmax (usedL, usedR));
        for (int i = 0; i < n; ++i)
        {
            buffer.setSample (0, i, leftOut[(size_t) i] * gain);
            if (nCh > 1) buffer.setSample (1, i, rightOut[(size_t) i] * gain);
        }
    }

    const int remain = srcFifoFrames - used;
    if (remain > 0)
        std::memmove (srcFifo.data(),
                      srcFifo.data() + (size_t) used * 2,
                      (size_t) remain * 2 * sizeof (float));
    srcFifoFrames = juce::jmax (0, remain);

    if (fadeInRemain > 0)
    {
        const int total = juce::jmax (1, fadeInTotal);
        const int start = total - fadeInRemain;
        for (int i = 0; i < n && fadeInRemain > 0; ++i)
        {
            const float g = (float) (start + i + 1) / (float) total;
            buffer.setSample (0, i, buffer.getSample (0, i) * g);
            if (nCh > 1) buffer.setSample (1, i, buffer.getSample (1, i) * g);
            --fadeInRemain;
        }
    }
}

void Processor::setGenre (Genre g)
{
    genreId.store ((int) g);
    refreshStations();
}

void Processor::setCountry (const juce::String& iso)
{
    const juce::ScopedLock sl (uiLock);
    countryCode = iso;
    refreshStations();
}

void Processor::setSort (const juce::String& s)
{
    const juce::ScopedLock sl (uiLock);
    sortOrder = s;
    refreshStations();
}

void Processor::setSearch (const juce::String& q)
{
    const juce::ScopedLock sl (uiLock);
    searchText = q;
    refreshStations();
}

void Processor::refreshStations()
{
    Genre g = (Genre) genreId.load();
    const uint32_t token = ++listReq;
    juce::String cc, q, ord;
    {
        const juce::ScopedLock sl (uiLock);
        cc = countryCode;
        q = searchText;
        ord = sortOrder;
        if (g == Genre::Fav)
        {
            // Favorites are local (same as the web): no loading placeholder,
            // keep any stations we already have so known favs stay visible.
            statusText = "no favorites yet";
        }
        else
        {
            stations.clear();
            statusText = "loading...";
        }
    }
    notifyUi();
    if (g == Genre::Fav)
    {
        // Background refresh so a favorite that is not in the last list can appear.
        browser.search ({}, cc, q, ord.isNotEmpty() ? ord : "votes", 200, {}, -1, token);
        return;
    }
    browser.searchGenre (g, cc, q, ord.isNotEmpty() ? ord : "votes", 250, token);
}

void Processor::playRandom()
{
    {
        const juce::ScopedLock sl (uiLock);
        statusText = "random...";
    }
    notifyUi();
    browser.searchRandom();
}

void Processor::toggleFavorite (const juce::String& uuid)
{
    const juce::ScopedLock sl (uiLock);
    auto idx = favorites.indexOf (uuid);
    if (idx >= 0) favorites.remove (idx);
    else favorites.add (uuid);
}

bool Processor::isFavorite (const juce::String& uuid) const
{
    const juce::ScopedLock sl (uiLock);
    return favorites.contains (uuid);
}

void Processor::playStation (const Station& s)
{
    {
        const juce::ScopedLock sl (uiLock);
        current = s;
        selectedUuid = s.uuid;
    }
    browser.resolveAndPlayUrl (s.uuid);
    // If resolve is slow, also try the cached url immediately
    if (s.url.isNotEmpty())
        stream.play (s.url, s.codec, s.hls != 0);
    notifyUi();
}

void Processor::stopPlayback()
{
    stream.stop();
    notifyUi();
}

float Processor::getVolumeDb() const
{
    return apvts.getRawParameterValue ("volume")->load();
}

void Processor::getStateInformation (juce::MemoryBlock& dest)
{
    auto s = apvts.copyState();
    s.setProperty ("themeDark", darkTheme.load(), nullptr);
    s.setProperty ("genre", juce::String (fmradio::genreId ((Genre) genreId.load())), nullptr);
    {
        const juce::ScopedLock sl (uiLock);
        s.setProperty ("country", countryCode, nullptr);
        s.setProperty ("sort", sortOrder, nullptr);
        s.setProperty ("search", searchText, nullptr);
        s.setProperty ("stationUuid", current.uuid, nullptr);
        s.setProperty ("stationName", current.name, nullptr);
        s.setProperty ("stationUrl", current.url, nullptr);
        s.setProperty ("stationCc", current.countryCode, nullptr);
        s.setProperty ("stationCodec", current.codec, nullptr);
        s.setProperty ("stationBr", current.bitrate, nullptr);
        s.setProperty ("stationCountry", current.country, nullptr);
        s.setProperty ("stationTags", current.tags, nullptr);
        s.setProperty ("playing", stream.isPlaying(), nullptr);
        s.setProperty ("autoResume", autoResume.load(), nullptr);
        s.setProperty ("favorites", favorites.joinIntoString (","), nullptr);
        s.setProperty ("editorW", editorW, nullptr);
        s.setProperty ("editorH", editorH, nullptr);
    }
    if (auto xml = s.createXml())
        copyXmlToBinary (*xml, dest);
}

void Processor::setStateInformation (const void* data, int size)
{
    bool shouldResume = false;
    Station resumeStation;
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (tree.isValid())
        {
            apvts.replaceState (tree);
            darkTheme.store ((bool) tree.getProperty ("themeDark", true));
            genreId.store ((int) genreFromId (tree.getProperty ("genre").toString()));
            const juce::ScopedLock sl (uiLock);
            countryCode = tree.getProperty ("country").toString();
            sortOrder = tree.getProperty ("sort", "votes").toString();
            searchText = tree.getProperty ("search").toString();
            current.uuid = tree.getProperty ("stationUuid").toString();
            current.name = tree.getProperty ("stationName").toString();
            current.url = tree.getProperty ("stationUrl").toString();
            current.countryCode = tree.getProperty ("stationCc").toString();
            current.codec = tree.getProperty ("stationCodec").toString();
            current.bitrate = (int) tree.getProperty ("stationBr", 0);
            current.country = tree.getProperty ("stationCountry").toString();
            current.tags = tree.getProperty ("stationTags").toString();
            selectedUuid = current.uuid;
            favorites = juce::StringArray::fromTokens (tree.getProperty ("favorites").toString(), ",", {});
            favorites.trim();
            favorites.removeEmptyStrings();
            autoResume.store ((bool) tree.getProperty ("autoResume", true));
            editorW = juce::jlimit (kMinW, kMaxW, (int) tree.getProperty ("editorW", kDefaultW));
            editorH = juce::jlimit (kMinH, kMaxH, (int) tree.getProperty ("editorH", kDefaultH));
            shouldResume = autoResume.load() && (bool) tree.getProperty ("playing", false)
                           && (current.url.isNotEmpty() || current.uuid.isNotEmpty());
            resumeStation = current;
        }
    }
    if (shouldResume)
        playStation (resumeStation);
    refreshStations();
}

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new Editor (*this);
}
} // namespace fmradio

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new fmradio::Processor();
}

#pragma once
#include <memory>
#include <juce_core/juce_core.h>
#include "GenreTypes.h"
#include <functional>
#include <cstdint>
#include <map>
#include <vector>

namespace fmradio
{
inline constexpr const char* kUserAgent = "glinki-audio-FM-Radio/1.0";

struct Station
{
    juce::String uuid, name, country, countryCode, tags, codec, favicon, url, homepage;
    int bitrate = 0;
    int hls = 0;
    int votes = 0;
};

struct CountryCount
{
    juce::String code, name;
    int count = 0;
};

class RadioBrowser : public juce::Thread
{
public:
    enum class Job { None, Search, GenreSearch, Random, Countries, Resolve };

    RadioBrowser();
    ~RadioBrowser() override;
    void shutdown();

    // The message queue can outlive a plugin instance.
    void post (std::function<void()> task);

    void search (const juce::String& tag, const juce::String& countryCode,
                 const juce::String& nameQuery, const juce::String& order,
                 int limit = 80, const juce::String& codec = {}, int hls = -1,
                 uint32_t token = 0);
    void searchGenre (Genre genre, const juce::String& countryCode,
                      const juce::String& nameQuery, const juce::String& order,
                      int limit = 250, uint32_t token = 0);
    void searchRandom();
    void requestCountries();
    void resolveAndPlayUrl (const juce::String& stationUuid);

    std::function<void (juce::Array<Station>, uint32_t token)> onStations;
    std::function<void (Station)> onRandomStation;
    std::function<void (juce::Array<CountryCount>)> onCountries;
    std::function<void (juce::String resolvedUrl, juce::String uuid)> onResolved;
    std::function<void (juce::String error)> onError;

    juce::String currentBase() const;

private:
    struct Gate { juce::CriticalSection lock; bool active = true; };
    std::shared_ptr<Gate> gate = std::make_shared<Gate>();
    juce::CriticalSection requestLock;
    std::vector<std::weak_ptr<juce::WebInputStream>> requests;
    void run() override;
    bool discoverServers();
    juce::String getJson (const juce::String& pathAndQuery, int timeoutMs = 15000);
    juce::Array<Station> parseStations (const juce::String& json);
    juce::Array<CountryCount> parseCountries (const juce::String& json);
    juce::Array<Station> searchRaw (const juce::String& tag, const juce::String& countryCode,
                                    const juce::String& nameQuery, const juce::String& order,
                                    int limit, bool tagExact, bool reverse);
    juce::Array<Station> runGenreSearch (Genre genre, const juce::String& countryCode,
                                         const juce::String& nameQuery, const juce::String& order,
                                         int limit);
    juce::Array<Station> runRandomSearch();

    juce::CriticalSection lock;
    juce::StringArray bases;
    juce::String base;
    bool wantSearch = false, wantGenre = false, wantRandom = false;
    bool wantCountries = false, wantResolve = false;
    juce::String tag, country, query, order, resolveUuid, codecFilter;
    Genre genre = Genre::All;
    int limit = 80, hlsFilter = -1;
    uint32_t pendingToken = 0;

    juce::CriticalSection cacheLock;
    struct CacheEntry { juce::int64 at = 0; juce::Array<Station> list; };
    std::map<juce::String, CacheEntry> searchCache;
};
} // namespace fmradio

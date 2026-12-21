#include "RadioBrowser.h"
#include "GenreCatalog.h"
#include <juce_events/juce_events.h>
#include <iostream>
#include <thread>
#include <mutex>
#include <atomic>
#include <vector>
#include <algorithm>

#if JUCE_WINDOWS
 #include <winsock2.h>
 #include <ws2tcpip.h>
#else
 #include <netdb.h>
 #include <sys/socket.h>
 #include <sys/types.h>
 #include <arpa/inet.h>
#endif

namespace fmradio
{
static const char* kFallback[] = {
    "https://de1.api.radio-browser.info",
    "https://nl1.api.radio-browser.info",
    "https://at1.api.radio-browser.info",
    "https://de2.api.radio-browser.info",
    "https://fi1.api.radio-browser.info"
};

RadioBrowser::RadioBrowser() : juce::Thread ("FMRadio-API") {}

RadioBrowser::~RadioBrowser()
{
    shutdown();
}

void RadioBrowser::post (std::function<void()> task)
{
    juce::MessageManager::callAsync ([state = gate, task = std::move (task)]
    {
        const juce::ScopedLock guard (state->lock);
        if (state->active)
            task();
    });
}

void RadioBrowser::shutdown()
{
    {
        const juce::ScopedLock guard (gate->lock);
        gate->active = false;
    }
    signalThreadShouldExit();
    notify();
    std::vector<std::weak_ptr<juce::WebInputStream>> pending;
    {
        const juce::ScopedLock guard (requestLock);
        pending.swap (requests);
    }
    for (auto& item : pending)
        if (auto request = item.lock())
            request->cancel();
    // The worker joins the station search pool before returning.
    waitForThreadToExit (-1);
}

juce::String RadioBrowser::currentBase() const
{
    const juce::ScopedLock sl (lock);
    return base;
}

void RadioBrowser::search (const juce::String& t, const juce::String& cc,
                           const juce::String& q, const juce::String& ord, int lim,
                           const juce::String& codec, int hls, uint32_t token)
{
    const juce::ScopedLock sl (lock);
    tag = t; country = cc; query = q; order = ord; limit = lim;
    codecFilter = codec; hlsFilter = hls;
    pendingToken = token;
    wantSearch = true;
    wantGenre = false;
    wantRandom = false;
    if (! isThreadRunning()) startThread();
    notify();
}

void RadioBrowser::requestCountries()
{
    const juce::ScopedLock sl (lock);
    wantCountries = true;
    if (! isThreadRunning()) startThread();
    notify();
}

void RadioBrowser::resolveAndPlayUrl (const juce::String& stationUuid)
{
    const juce::ScopedLock sl (lock);
    resolveUuid = stationUuid;
    wantResolve = true;
    if (! isThreadRunning()) startThread();
    notify();
}

void RadioBrowser::searchGenre (Genre g, const juce::String& cc,
                                const juce::String& q, const juce::String& ord, int lim,
                                uint32_t token)
{
    const juce::ScopedLock sl (lock);
    genre = g; country = cc; query = q; order = ord; limit = lim;
    pendingToken = token;
    wantGenre = true;
    wantSearch = false;
    wantRandom = false;
    if (! isThreadRunning()) startThread();
    notify();
}

void RadioBrowser::searchRandom()
{
    const juce::ScopedLock sl (lock);
    wantRandom = true;
    if (! isThreadRunning()) startThread();
    notify();
}

juce::Array<Station> RadioBrowser::searchRaw (const juce::String& t, const juce::String& cc,
                                              const juce::String& q, const juce::String& ord,
                                              int lim, bool tagExact, bool reverse)
{
    juce::String path = "/json/stations/search?hidebroken=true&limit=" + juce::String (lim);
    auto orderUsed = ord.isEmpty() ? juce::String ("votes") : ord;
    path += "&order=" + juce::URL::addEscapeChars (orderUsed, true);
    if (orderUsed != "random" && reverse)
        path += "&reverse=true";
    if (t.isNotEmpty())
    {
        path += "&tag=" + juce::URL::addEscapeChars (t, true);
        if (tagExact) path += "&tagExact=true";
    }
    if (cc.isNotEmpty()) path += "&countrycode=" + juce::URL::addEscapeChars (cc, true);
    if (q.isNotEmpty()) path += "&name=" + juce::URL::addEscapeChars (q, true);
    auto body = getJson (path);
    if (body.isEmpty()) return {};
    return parseStations (body);
}

juce::Array<Station> RadioBrowser::runGenreSearch (Genre g, const juce::String& cc,
                                                   const juce::String& q, const juce::String& ord,
                                                   int lim)
{
    if (g == Genre::All || g == Genre::Fav)
        return searchRaw ({}, cc, q, ord, lim, false, true);

    const auto key = juce::String (genreId (g)) + "|" + cc + "|" + q.trim().toLowerCase() + "|" + ord;
    const auto now = juce::Time::currentTimeMillis();
    {
        const juce::ScopedLock sl (cacheLock);
        auto it = searchCache.find (key);
        if (it != searchCache.end() && now - it->second.at < 15 * 60 * 1000)
        {
            auto hit = it->second.list;
            if (hit.size() > lim) hit.removeRange (lim, hit.size() - lim);
            return hit;
        }
    }

    auto tags = GenreCatalog::tagsOf (g);
    auto extras = GenreCatalog::extraNameQueries (g);
    std::vector<juce::String> jobs;
    for (auto& tag : tags) jobs.push_back ("T:" + tag);
    for (auto& name : extras) jobs.push_back ("N:" + name);

    std::vector<juce::Array<Station>> batches (jobs.size());
    std::atomic<int> next { 0 };
    const int workers = juce::jmin (6, juce::jmax (1, (int) jobs.size()));
    std::vector<std::thread> pool;
    pool.reserve ((size_t) workers);
    for (int w = 0; w < workers; ++w)
    {
        pool.emplace_back ([&] {
            for (;;)
            {
                if (threadShouldExit()) return;
                const int i = next.fetch_add (1);
                if (i >= (int) jobs.size()) return;
                const auto& job = jobs[(size_t) i];
                juce::Array<Station> part;
                if (job.startsWith ("T:"))
                    part = searchRaw (job.substring (2), cc, {}, ord, 120, true, true);
                else
                    part = searchRaw ({}, cc, job.substring (2), ord, 80, false, true);
                batches[(size_t) i] = std::move (part);
            }
        });
    }
    for (auto& th : pool) th.join();

    juce::Array<juce::Array<Station>> batchArr;
    for (auto& b : batches) batchArr.add (std::move (b));
    auto merged = StationMerge::mergeByUuid (batchArr, ord);
    juce::Array<Station> filtered;
    for (auto& s : merged)
        if (GenreCatalog::matches (s, g))
            filtered.add (s);
    const auto needle = q.trim().toLowerCase();
    if (needle.isNotEmpty())
    {
        juce::Array<Station> named;
        for (auto& s : filtered)
            if (s.name.toLowerCase().contains (needle) || s.tags.toLowerCase().contains (needle))
                named.add (s);
        filtered = std::move (named);
    }
    {
        const juce::ScopedLock sl (cacheLock);
        searchCache[key] = CacheEntry { now, filtered };
        if ((int) searchCache.size() > 24)
            searchCache.erase (searchCache.begin());
    }
    if (filtered.size() > lim) filtered.removeRange (lim, filtered.size() - lim);
    return filtered;
}

juce::Array<Station> RadioBrowser::runRandomSearch()
{
    auto list = parseStations (getJson (RandomQuery::PATH));
    juce::Array<Station> ok;
    for (auto& s : list)
        if (s.url.isNotEmpty()) ok.add (s);
    if (ok.isEmpty())
    {
        auto fallback = searchRaw ({}, {}, {}, "random", 20, false, false);
        for (auto& s : fallback)
            if (s.url.isNotEmpty()) ok.add (s);
    }
    return ok;
}


bool RadioBrowser::discoverServers()
{
    juce::StringArray found;
    addrinfo hints {}, *res = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo ("all.api.radio-browser.info", "443", &hints, &res) == 0)
    {
        juce::StringArray hostSeen;
        for (auto* p = res; p != nullptr && ! threadShouldExit(); p = p->ai_next)
        {
            char host[NI_MAXHOST] {};
            if (getnameinfo (p->ai_addr, (socklen_t) p->ai_addrlen, host, sizeof (host),
                             nullptr, 0, NI_NAMEREQD) == 0)
            {
                juce::String h (host);
                if (! h.containsIgnoreCase ("radio-browser.info")) continue;
                if (hostSeen.contains (h)) continue;
                hostSeen.add (h);
                found.add ("https://" + h);
            }
        }
        freeaddrinfo (res);
    }

    if (found.isEmpty())
        for (auto* f : kFallback) found.add (f);

    juce::Random::getSystemRandom().nextInt(); // warm
    found.removeEmptyStrings();
    // shuffle
    for (int i = found.size() - 1; i > 0; --i)
        {
            const int j = juce::Random::getSystemRandom().nextInt (i + 1);
            found.strings.swap (i, j);
        }

    const juce::ScopedLock sl (lock);
    bases = found;
    if (bases.size() > 0) base = bases[0];
    return bases.size() > 0;
}

juce::String RadioBrowser::getJson (const juce::String& pathAndQuery, int timeoutMs)
{
    juce::StringArray tryBases;
    {
        const juce::ScopedLock sl (lock);
        if (bases.isEmpty()) return {};
        tryBases = bases;
        if (base.isNotEmpty())
        {
            tryBases.removeString (base);
            tryBases.insert (0, base);
        }
    }

    juce::String lastErr;
    for (auto& b : tryBases)
    {
        if (threadShouldExit()) return {};
        juce::URL url (b + pathAndQuery);
        auto in = std::make_shared<juce::WebInputStream> (url, false);
        in->withConnectionTimeout (timeoutMs)
                        .withNumRedirectsToFollow (5)
                        .withExtraHeaders ("User-Agent: " + juce::String (kUserAgent) + "\r\n"
                                           "Accept: application/json\r\n");
        {
            const juce::ScopedLock guard (requestLock);
            if (threadShouldExit()) return {};
            requests.erase (std::remove_if (requests.begin(), requests.end(),
                [] (const auto& w) { return w.expired(); }), requests.end());
            requests.push_back (in);
        }
        if (! in->connect (nullptr))
        {
            lastErr = "no stream from " + b;
            std::cerr << "RadioBrowser: " << lastErr << "\n";
            continue;
        }
        auto body = in->readEntireStreamAsString();
        if (body.isEmpty())
        {
            lastErr = "empty from " + b;
            std::cerr << "RadioBrowser: " << lastErr << "\n";
            continue;
        }
        {
            const juce::ScopedLock sl (lock);
            base = b;
        }
        return body;
    }
    if (onError) post ([this, lastErr] { if (onError) onError (lastErr); });
    return {};
}

static juce::String field (const juce::var& o, const char* k)
{
    if (auto* obj = o.getDynamicObject())
        return obj->getProperty (k).toString();
    return {};
}

juce::Array<Station> RadioBrowser::parseStations (const juce::String& json)
{
    juce::Array<Station> out;
    auto parsed = juce::JSON::parse (json);
    if (auto* arr = parsed.getArray())
    {
        for (auto& v : *arr)
        {
            Station s;
            s.uuid = field (v, "stationuuid");
            s.name = field (v, "name").trim();
            s.country = field (v, "country");
            s.countryCode = field (v, "countrycode").toUpperCase();
            s.tags = field (v, "tags");
            s.codec = field (v, "codec");
            s.favicon = field (v, "favicon");
            s.url = field (v, "url_resolved");
            if (s.url.isEmpty()) s.url = field (v, "url");
            s.homepage = field (v, "homepage");
            s.bitrate = field (v, "bitrate").getIntValue();
            s.hls = field (v, "hls").getIntValue();
            s.votes = field (v, "votes").getIntValue();
            if (s.uuid.isNotEmpty() && s.name.isNotEmpty())
                out.add (s);
        }
    }
    return out;
}

juce::Array<CountryCount> RadioBrowser::parseCountries (const juce::String& json)
{
    juce::Array<CountryCount> out;
    auto parsed = juce::JSON::parse (json);
    if (auto* arr = parsed.getArray())
    {
        for (auto& v : *arr)
        {
            CountryCount c;
            c.code = field (v, "name").toUpperCase();
            c.count = field (v, "stationcount").getIntValue();
            if (c.code.length() == 2)
                out.add (c);
        }
    }
    return out;
}

void RadioBrowser::run()
{
    if (! discoverServers())
    {
        if (onError) post ([this] { if (onError) onError ("No Radio Browser server"); });
        return;
    }

    while (! threadShouldExit())
    {
        Job job = Job::None;
        juce::String t, cc, q, ord, uuid, codec;
        Genre g = Genre::All;
        int lim = 80, hls = -1;
        uint32_t token = 0;
        {
            const juce::ScopedLock sl (lock);
            if (wantResolve)       { job = Job::Resolve;     wantResolve = false; }
            else if (wantRandom)   { job = Job::Random;      wantRandom = false; }
            else if (wantCountries){ job = Job::Countries;   wantCountries = false; }
            else if (wantGenre)    { job = Job::GenreSearch; wantGenre = false; }
            else if (wantSearch)   { job = Job::Search;      wantSearch = false; }
            t = tag; cc = country; q = query; ord = order; lim = limit; uuid = resolveUuid;
            codec = codecFilter; hls = hlsFilter; g = genre;
            token = pendingToken;
        }

        if (job == Job::None)
        {
            wait (200);
            continue;
        }

        if (job == Job::Search)
        {
            juce::String path = "/json/stations/search?hidebroken=true&limit=" + juce::String (lim);
            if (ord.isEmpty()) ord = "votes";
            path += "&order=" + juce::URL::addEscapeChars (ord, true);
            if (ord != "random") path += "&reverse=true";
            if (t.isNotEmpty()) path += "&tag=" + juce::URL::addEscapeChars (t, true);
            if (cc.isNotEmpty()) path += "&countrycode=" + juce::URL::addEscapeChars (cc, true);
            if (q.isNotEmpty()) path += "&name=" + juce::URL::addEscapeChars (q, true);
            if (codec.isNotEmpty())
                path += "&codec=" + juce::URL::addEscapeChars (codec, true).replace ("+", "%2B");
            if (hls >= 0) path += "&hls=" + juce::String (hls);
            auto body = getJson (path);
            auto list = parseStations (body);
            if (onStations)
                post ([this, list, token] { if (onStations) onStations (list, token); });
        }
        else if (job == Job::GenreSearch)
        {
            auto list = runGenreSearch (g, cc, q, ord.isNotEmpty() ? ord : juce::String ("votes"), lim);
            if (onStations)
                post ([this, list, token] { if (onStations) onStations (list, token); });
        }
        else if (job == Job::Random)
        {
            auto list = runRandomSearch();
            Station pick;
            if (list.size() > 0)
                pick = list[juce::Random::getSystemRandom().nextInt (list.size())];
            if (onRandomStation && pick.uuid.isNotEmpty())
                post ([this, pick] { if (onRandomStation) onRandomStation (pick); });
            else if (pick.uuid.isEmpty() && onError)
                post ([this] { if (onError) onError ("No random station"); });
        }
        else if (job == Job::Countries)
        {
            auto body = getJson ("/json/countrycodes?order=stationcount&reverse=true&hidebroken=true&limit=250");
            auto list = parseCountries (body);
            if (onCountries)
                post ([this, list] { if (onCountries) onCountries (list); });
        }
        else if (job == Job::Resolve)
        {
            auto body = getJson ("/json/url/" + juce::URL::addEscapeChars (uuid, false), 12000);
            juce::String resolved;
            auto parsed = juce::JSON::parse (body);
            if (auto* obj = parsed.getDynamicObject())
                resolved = obj->getProperty ("url").toString();
            if (resolved.isEmpty())
            {
                // fallback: empty, caller may use cached url
            }
            if (onResolved)
                post ([this, resolved, uuid] { if (onResolved) onResolved (resolved, uuid); });
        }
    }
}
} // namespace fmradio

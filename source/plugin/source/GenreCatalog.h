#pragma once
#include "GenreTypes.h"
#include "RadioBrowser.h"
#include <map>
#include <algorithm>

namespace fmradio
{
namespace GenreCatalog
{

inline const juce::Array<Genre>& displayPriority()
{
    static const juce::Array<Genre> p {
        Genre::Ambient, Genre::Metal, Genre::Classical, Genre::Jazz, Genre::Hiphop,
        Genre::Reggae, Genre::Latin, Genre::Blues, Genre::Soul, Genre::Country,
        Genre::Folk, Genre::World, Genre::Electronic, Genre::Rock, Genre::Pop,
        Genre::News, Genre::Talk
    };
    return p;
}

inline juce::StringArray tagsOf (Genre genre)
{
    switch (genre)
    {
        case Genre::Jazz:
            return { "jazz", "smooth jazz", "swing", "bebop", "big band", "acid jazz",
                     "vocal jazz", "contemporary jazz", "latin jazz", "nu jazz", "jazz fusion",
                     "fusion", "smooth" };
        case Genre::Pop:
            return { "pop", "pop music", "hits", "top 40", "top40", "adult contemporary",
                     "hot adult contemporary", "indie pop", "dance pop", "latin pop",
                     "k-pop", "kpop", "j-pop", "jpop", "synthpop", "electropop",
                     "charts", "contemporary hits", "música pop", "top hits", "pop rock" };
        case Genre::Rock:
            return { "rock", "classic rock", "alternative", "alternative rock", "indie rock",
                     "hard rock", "pop rock", "punk", "punk rock", "soft rock",
                     "progressive rock", "grunge", "indie", "blues rock", "album rock",
                     "yacht rock", "alternative / indie" };
        case Genre::Electronic:
            return { "electronic", "electronica", "ambient", "idm", "techno", "house",
                     "trance", "dnb", "drum and bass", "dubstep", "downtempo", "chillout",
                     "chill", "lounge", "edm", "electro", "synthwave", "darkwave",
                     "breakbeat", "garage", "minimal", "deep house", "psytrance", "goa",
                     "glitch", "industrial", "electronic dance music", "eurodance",
                     "tech house", "hardstyle", "vaporwave", "jungle", "trip hop",
                     "trip-hop", "synthpop", "new wave", "uk synthpop", "electropop",
                     "progressive house", "acid house", "hardcore", "experimental electronic",
                     "chillout+lounge", "lounge music", "ambient and relaxation music",
                     "club", "space", "drone" };
        case Genre::Ambient:
            return { "ambient", "ambient and relaxation music", "drone", "downtempo",
                     "chillout", "chill", "lounge", "space", "atmospheric", "sleep",
                     "lounge music", "chillout+lounge" };
        case Genre::Classical:
            return { "classical", "classical music", "opera", "symphony", "baroque",
                     "chamber", "orchestral", "piano", "contemporary classical",
                     "chamber music", "orchestra" };
        case Genre::Hiphop:
            return { "hiphop", "hip-hop", "hip hop", "rap", "trap", "boom bap" };
        case Genre::Metal:
            return { "metal", "heavy metal", "death metal", "black metal", "doom metal",
                     "power metal", "thrash", "thrash metal", "metalcore",
                     "progressive metal", "sludge", "stoner rock" };
        case Genre::Folk:
            return { "folk", "folk music", "indie folk", "alt-folk", "singer-songwriter",
                     "celtic", "traditional folk" };
        case Genre::World:
            return { "world", "world music", "world beats", "african music", "afrobeats",
                     "arabic", "international", "ethnic", "bollywood", "afro",
                     "desi-influenced asian" };
        case Genre::Reggae:
            return { "reggae", "ska", "dancehall", "rocksteady", "roots reggae", "dub",
                     "reggaeton" };
        case Genre::Latin:
            return { "latin", "latino", "salsa", "cumbia", "bachata", "latin music",
                     "musica latina", "latin pop", "tropical", "merengue", "tango",
                     "bossa nova", "samba", "vallenato", "reggaeton", "banda",
                     "regional mexican", "norteño", "grupera" };
        case Genre::Blues:
            return { "blues", "blues rock", "delta blues", "chicago blues" };
        case Genre::Soul:
            return { "soul", "funk", "rnb", "r&b", "motown", "disco",
                     "rhythm and blues", "neo soul", "groove" };
        case Genre::Country:
            return { "country", "country music", "classic country", "americana",
                     "bluegrass", "alt-country" };
        case Genre::News:
            return { "news", "local news", "news talk", "npr", "information", "noticias",
                     "sports news", "public radio", "noticias en español" };
        case Genre::Talk:
            return { "talk", "talk radio", "talk & speech", "news talk", "public radio",
                     "npr", "sports", "sport", "local talk", "radio hablada",
                     "old time radio" };
        default:
            return {};
    }
}

inline juce::StringArray extraNameQueries (Genre genre)
{
    switch (genre)
    {
        case Genre::Electronic: case Genre::Ambient: case Genre::Jazz: case Genre::Rock:
        case Genre::Metal: case Genre::Pop: case Genre::Folk: case Genre::Country:
        case Genre::Reggae: case Genre::Soul: case Genre::Hiphop: case Genre::World:
            return { "somafm", "soma fm" };
        default:
            return {};
    }
}

inline bool isSomaFm (const Station& station)
{
    const auto home = station.homepage.toLowerCase();
    const auto name = station.name.toLowerCase().trim();
    if (home.contains ("somafm.com")) return true;
    if (name.startsWith ("somafm") || name.startsWith ("soma fm")) return true;
    return false;
}

inline juce::StringArray tagSet (const Station& station)
{
    juce::StringArray tags;
    tags.addTokens (station.tags, ",", "");
    for (int i = tags.size(); --i >= 0;)
    {
        tags.set (i, tags[i].trim().toLowerCase());
        if (tags[i].isEmpty()) tags.remove (i);
    }
    return tags;
}

inline Genre somaNameHint (const Station& station)
{
    if (! isSomaFm (station)) return Genre::Count;
    const auto n = station.name.toLowerCase();
    if (n.contains ("reggae")) return Genre::Reggae;
    if (n.contains ("metal")) return Genre::Metal;
    if (n.contains ("folk")) return Genre::Folk;
    if (n.contains ("soul") && ! n.contains ("groove salad")) return Genre::Soul;
    if (n.contains ("boot liquor")) return Genre::Country;
    if (n.contains ("indie pop")) return Genre::Pop;
    if (n.contains ("left coast")) return Genre::Rock;
    if (n.contains ("suburbs of goa") || n.contains ("goa")) return Genre::World;
    if (n.contains ("secret agent") || n.contains ("sonic universe")) return Genre::Jazz;
    if (n.contains ("fluid")) return Genre::Hiphop;
    if (n.contains ("drone") || n.contains ("groove salad")
        || n.contains ("deep space") || n.contains ("mission control"))
        return Genre::Ambient;
    if (n.contains ("dub step") || n.contains ("dubstep")
        || n.contains ("cliqhop") || n.contains ("cliq hop"))
        return Genre::Electronic;
    return Genre::Count;
}

inline bool somaFallback (const Station& station, Genre genre, const juce::StringArray& tags)
{
    if (! isSomaFm (station)) return false;
    if (genre != Genre::Electronic) return false;
    const auto hint = somaNameHint (station);
    if (hint != Genre::Count && hint != Genre::Electronic && hint != Genre::Ambient)
        return false;
    for (auto g : displayPriority())
    {
        if (g == Genre::Electronic || g == Genre::Ambient || g == Genre::All || g == Genre::Fav)
            continue;
        auto wanted = tagsOf (g);
        for (auto& t : wanted)
            t = t.toLowerCase();
        for (auto& t : tags)
            if (wanted.contains (t))
                return false;
    }
    return true;
}

inline bool matches (const Station& station, Genre genre)
{
    if (genre == Genre::All) return true;
    if (genre == Genre::Fav) return false;
    auto tags = tagSet (station);
    auto wanted = tagsOf (genre);
    for (auto& t : wanted) t = t.toLowerCase();
    for (auto& t : tags)
        if (wanted.contains (t))
            return true;
    const auto hint = somaNameHint (station);
    if (hint == genre) return true;
    return somaFallback (station, genre, tags);
}

inline Genre primary (const Station& station)
{
    for (auto g : displayPriority())
        if (matches (station, g))
            return g;
    const auto hint = somaNameHint (station);
    if (hint != Genre::Count) return hint;
    if (isSomaFm (station)) return Genre::Electronic;
    return Genre::All;
}

} // namespace GenreCatalog

struct StationMerge
{
    static juce::Array<Station> mergeByUuid (const juce::Array<juce::Array<Station>>& batches,
                                             const juce::String& order)
    {
        std::map<juce::String, Station> map;
        juce::StringArray orderKeys;
        for (auto& batch : batches)
        {
            for (auto& station : batch)
            {
                if (station.uuid.isEmpty()) continue;
                auto it = map.find (station.uuid);
                if (it == map.end())
                {
                    map.emplace (station.uuid, station);
                    orderKeys.add (station.uuid);
                }
                else if (station.votes > it->second.votes)
                {
                    it->second = station;
                }
            }
        }
        juce::Array<Station> all;
        for (auto& k : orderKeys)
            all.add (map[k]);
        auto byName = [] (const Station& a, const Station& b)
        { return a.name.toLowerCase() < b.name.toLowerCase(); };
        auto byBitrate = [] (const Station& a, const Station& b)
        { return a.bitrate > b.bitrate; };
        auto byVotes = [] (const Station& a, const Station& b)
        { return a.votes > b.votes; };
        if (order == "name")
            std::sort (all.begin(), all.end(), byName);
        else if (order == "bitrate")
            std::sort (all.begin(), all.end(), byBitrate);
        else
            std::sort (all.begin(), all.end(), byVotes);
        return all;
    }
};

struct RandomQuery
{
    static constexpr const char* PATH =
        "/json/stations/search?hidebroken=true&lastcheckok=1&order=random&limit=20";
};

} // namespace fmradio

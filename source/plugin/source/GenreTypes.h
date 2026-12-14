#pragma once
#include <juce_core/juce_core.h>

namespace fmradio
{
enum class Genre : int
{
    All, Jazz, Pop, Rock, Electronic, Ambient, Classical, Hiphop, Metal,
    Folk, World, Reggae, Latin, Blues, Soul, Country, News, Talk, Fav, Count
};
inline const char* genreLabel (Genre g)
{
    switch (g)
    {
        case Genre::All: return "ALL";
        case Genre::Jazz: return "JAZZ";
        case Genre::Pop: return "POP";
        case Genre::Rock: return "ROCK";
        case Genre::Electronic: return "ELECTRONIC";
        case Genre::Ambient: return "AMBIENT";
        case Genre::Classical: return "CLASSICAL";
        case Genre::Hiphop: return "HIP-HOP";
        case Genre::Metal: return "METAL";
        case Genre::Folk: return "FOLK";
        case Genre::World: return "WORLD";
        case Genre::Reggae: return "REGGAE";
        case Genre::Latin: return "LATIN";
        case Genre::Blues: return "BLUES";
        case Genre::Soul: return "SOUL";
        case Genre::Country: return "COUNTRY";
        case Genre::News: return "NEWS";
        case Genre::Talk: return "TALK";
        case Genre::Fav: return "FAV";
        default: return "";
    }
}

inline const char* genreTag (Genre g)
{
    // Kept for compatibility; union search uses GenreCatalog::tagsOf.
    switch (g)
    {
        case Genre::Jazz: return "jazz";
        case Genre::Pop: return "pop";
        case Genre::Rock: return "rock";
        case Genre::Electronic: return "electronic";
        case Genre::Ambient: return "ambient";
        case Genre::Classical: return "classical";
        case Genre::Hiphop: return "hip-hop";
        case Genre::Metal: return "metal";
        case Genre::Folk: return "folk";
        case Genre::World: return "world";
        case Genre::Reggae: return "reggae";
        case Genre::Latin: return "latin";
        case Genre::Blues: return "blues";
        case Genre::Soul: return "soul";
        case Genre::Country: return "country";
        case Genre::News: return "news";
        case Genre::Talk: return "talk";
        default: return "";
    }
}

inline Genre genreFromId (const juce::String& id)
{
    if (id == "all") return Genre::All;
    if (id == "pop") return Genre::Pop;
    if (id == "rock") return Genre::Rock;
    if (id == "electronic") return Genre::Electronic;
    if (id == "ambient") return Genre::Ambient;
    if (id == "classical") return Genre::Classical;
    if (id == "hiphop" || id == "hip-hop") return Genre::Hiphop;
    if (id == "metal") return Genre::Metal;
    if (id == "folk") return Genre::Folk;
    if (id == "world") return Genre::World;
    if (id == "reggae") return Genre::Reggae;
    if (id == "latin") return Genre::Latin;
    if (id == "blues") return Genre::Blues;
    if (id == "soul") return Genre::Soul;
    if (id == "country") return Genre::Country;
    if (id == "news") return Genre::News;
    if (id == "talk") return Genre::Talk;
    if (id == "fav") return Genre::Fav;
    return Genre::Jazz;
}

inline const char* genreId (Genre g)
{
    switch (g)
    {
        case Genre::All: return "all";
        case Genre::Pop: return "pop";
        case Genre::Rock: return "rock";
        case Genre::Electronic: return "electronic";
        case Genre::Ambient: return "ambient";
        case Genre::Classical: return "classical";
        case Genre::Hiphop: return "hiphop";
        case Genre::Metal: return "metal";
        case Genre::Folk: return "folk";
        case Genre::World: return "world";
        case Genre::Reggae: return "reggae";
        case Genre::Latin: return "latin";
        case Genre::Blues: return "blues";
        case Genre::Soul: return "soul";
        case Genre::Country: return "country";
        case Genre::News: return "news";
        case Genre::Talk: return "talk";
        case Genre::Fav: return "fav";
        default: return "jazz";
    }
}


// Chip-row display order. Enum numeric values stay as declared above so any
// legacy integer state still maps; current projects store the string id.
inline constexpr int kGenreCount = (int) Genre::Count;

inline Genre genreAt (int displayIndex)
{
    static constexpr Genre kOrder[] = {
        Genre::Fav, Genre::All, Genre::Jazz, Genre::Pop, Genre::Rock,
        Genre::Electronic, Genre::Ambient, Genre::Classical, Genre::Hiphop, Genre::Metal,
        Genre::Folk, Genre::World, Genre::Reggae, Genre::Latin, Genre::Blues,
        Genre::Soul, Genre::Country, Genre::News, Genre::Talk
    };
    static_assert (sizeof (kOrder) / sizeof (kOrder[0]) == kGenreCount, "display order covers every genre");
    if (displayIndex < 0 || displayIndex >= kGenreCount) return Genre::Jazz;
    return kOrder[displayIndex];
}

inline int genreDisplayIndex (Genre g)
{
    for (int i = 0; i < kGenreCount; ++i)
        if (genreAt (i) == g) return i;
    return 0;
}

} // namespace fmradio

#pragma once
#include "GenreTypes.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace fmradio
{
inline constexpr int kDesignW = 800;
inline constexpr int kDesignH = 600;
inline constexpr int kDefaultW = 1040;
inline constexpr int kDefaultH = 780;
inline constexpr int kMinW = 800;
inline constexpr int kMinH = 600;
inline constexpr int kMaxW = 3840;
inline constexpr int kMaxH = 2160;
inline constexpr int kTunerMinH = 379; // player stack height at the 800x600 design
inline constexpr int kWidth = kDesignW;
inline constexpr int kHeight = kDesignH;
inline constexpr int kHeaderH = 71;
inline constexpr int kFooterH = 60;
inline constexpr int kPadX = 28;
inline constexpr int kCtrlD = 48;      // play / volume circle diameter (design px)
inline constexpr int kVolW = 70;       // volume component width (labels)
inline constexpr int kVolLabelH = 34;  // VOLUME + dB under the circle
inline constexpr int kCtrlGap = 28;    // gap between the two circles
inline constexpr const char* kVersion = "1.1.4";

struct Palette
{
    bool dark = true;
    juce::Colour page, paper, ink, soft, rule, accent, chromeMark, selBg;
    juce::Colour chrome0, chrome1, chrome2;
    juce::Colour title, maker, footerInk;
    float chromeMid = 0.52f;

    static Palette make (bool darkTheme, Genre genre)
    {
        Palette p;
        p.dark = darkTheme;
        if (darkTheme)
        {
            p.page = juce::Colour (0xff090D14);
            p.paper = juce::Colour (0xff10151E);
            p.ink = juce::Colour (0xffE8EEF4);
            p.soft = juce::Colour (0xff8B97A6);
            p.rule = juce::Colour (0xff263040);
        }
        else
        {
            p.page = juce::Colour (0xffE4E8EE);
            p.paper = juce::Colour (0xffF3F5F8);
            p.ink = juce::Colour (0xff1C2430);
            p.soft = juce::Colour (0xff6A7380);
            p.rule = juce::Colour (0xffD5DAE2);
        }
        p.title = juce::Colour (0xffF4F7FB);
        p.maker = juce::Colour (0xffC5D0DC);
        p.footerInk = juce::Colour (0xffC5D0DC);

        switch (genre)
        {
            case Genre::All:
                p.chrome0 = juce::Colour (0xFF101828); p.chrome1 = juce::Colour (0xFF1A1540);
                p.chrome2 = juce::Colour (0xFF121A32); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFF5EF0EA);
                p.accent = darkTheme ? juce::Colour (0xFFFF4EB8) : juce::Colour (0xFFC2186E);
                break;
            case Genre::Jazz:
                p.chrome0 = juce::Colour (0xFF101828); p.chrome1 = juce::Colour (0xFF1A1540);
                p.chrome2 = juce::Colour (0xFF121A32); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFF5EF0EA);
                p.accent = darkTheme ? juce::Colour (0xFFFF4EB8) : juce::Colour (0xFFC2186E);
                break;
            case Genre::Electronic:
                p.chrome0 = juce::Colour (0xFF0C1E2C); p.chrome1 = juce::Colour (0xFF123044);
                p.chrome2 = juce::Colour (0xFF0E2434); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFFFF4EB8);
                p.accent = darkTheme ? juce::Colour (0xFF3EEFFF) : juce::Colour (0xFF0A7A86);
                break;
            case Genre::Ambient:
                p.chrome0 = juce::Colour (0xFF101828); p.chrome1 = juce::Colour (0xFF152838);
                p.chrome2 = juce::Colour (0xFF121E30); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFFE89AD0);
                p.accent = darkTheme ? juce::Colour (0xFF7EC8F0) : juce::Colour (0xFF1A6A88);
                break;
            case Genre::Rock:
                p.chrome0 = juce::Colour (0xFF1A1028); p.chrome1 = juce::Colour (0xFF301038);
                p.chrome2 = juce::Colour (0xFF1C122C); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFF7EF0EA);
                p.accent = darkTheme ? juce::Colour (0xFFFF3A9A) : juce::Colour (0xFFB01462);
                break;
            case Genre::Pop:
                p.chrome0 = juce::Colour (0xFF181028); p.chrome1 = juce::Colour (0xFF3A1450);
                p.chrome2 = juce::Colour (0xFF1C1434); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFF7AF4F0);
                p.accent = darkTheme ? juce::Colour (0xFFFF62C8) : juce::Colour (0xFFC02080);
                break;
            case Genre::Classical:
                p.chrome0 = juce::Colour (0xFF121A2C); p.chrome1 = juce::Colour (0xFF1A2840);
                p.chrome2 = juce::Colour (0xFF152030); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFFE89AD0);
                p.accent = darkTheme ? juce::Colour (0xFF7EC8F0) : juce::Colour (0xFF1A6A88);
                break;
            case Genre::Hiphop:
                p.chrome0 = juce::Colour (0xFF1A1024); p.chrome1 = juce::Colour (0xFF38143C);
                p.chrome2 = juce::Colour (0xFF1C1230); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFF5EF0EA);
                p.accent = darkTheme ? juce::Colour (0xFFFF5AB0) : juce::Colour (0xFFB01470);
                break;
            case Genre::Metal:
                p.chrome0 = juce::Colour (0xFF140C1C); p.chrome1 = juce::Colour (0xFF280C28);
                p.chrome2 = juce::Colour (0xFF160E20); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFF7EF0EA);
                p.accent = darkTheme ? juce::Colour (0xFFFF2E86) : juce::Colour (0xFF9A1058);
                break;
            case Genre::Folk:
                p.chrome0 = juce::Colour (0xFF161428); p.chrome1 = juce::Colour (0xFF2A2040);
                p.chrome2 = juce::Colour (0xFF1A1830); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFFB3D9E0);
                p.accent = darkTheme ? juce::Colour (0xFFF06AA8) : juce::Colour (0xFFA83070);
                break;
            case Genre::World:
                p.chrome0 = juce::Colour (0xFF0E1C2C); p.chrome1 = juce::Colour (0xFF164050);
                p.chrome2 = juce::Colour (0xFF122830); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFFFF4EB8);
                p.accent = darkTheme ? juce::Colour (0xFF4AD4E0) : juce::Colour (0xFF0A7A86);
                break;
            case Genre::Reggae:
                p.chrome0 = juce::Colour (0xFF0E2420); p.chrome1 = juce::Colour (0xFF163830);
                p.chrome2 = juce::Colour (0xFF102828); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFFFF62C8);
                p.accent = darkTheme ? juce::Colour (0xFF3EE0C8) : juce::Colour (0xFF0A7A72);
                break;
            case Genre::Latin:
                p.chrome0 = juce::Colour (0xFF1C1028); p.chrome1 = juce::Colour (0xFF3A1040);
                p.chrome2 = juce::Colour (0xFF221430); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFF5EF0EA);
                p.accent = darkTheme ? juce::Colour (0xFFFF5A9E) : juce::Colour (0xFFB01462);
                break;
            case Genre::Blues:
                p.chrome0 = juce::Colour (0xFF121428); p.chrome1 = juce::Colour (0xFF1C2040);
                p.chrome2 = juce::Colour (0xFF141830); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFFC989B4);
                p.accent = darkTheme ? juce::Colour (0xFF88A8E0) : juce::Colour (0xFF2A4A88);
                break;
            case Genre::Soul:
                p.chrome0 = juce::Colour (0xFF1A1024); p.chrome1 = juce::Colour (0xFF341034);
                p.chrome2 = juce::Colour (0xFF1C1230); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFF7AE0E6);
                p.accent = darkTheme ? juce::Colour (0xFFFF6AB0) : juce::Colour (0xFFB01868);
                break;
            case Genre::Country:
                p.chrome0 = juce::Colour (0xFF181424); p.chrome1 = juce::Colour (0xFF2C2038);
                p.chrome2 = juce::Colour (0xFF1C1830); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFFB3D9E0);
                p.accent = darkTheme ? juce::Colour (0xFFE070A8) : juce::Colour (0xFFA03870);
                break;
            case Genre::News:
                p.chrome0 = juce::Colour (0xFF101828); p.chrome1 = juce::Colour (0xFF1A2838);
                p.chrome2 = juce::Colour (0xFF142030); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFF5EF0EA);
                p.accent = darkTheme ? juce::Colour (0xFF7EC8F0) : juce::Colour (0xFF1A6A88);
                break;
            case Genre::Talk:
                p.chrome0 = juce::Colour (0xFF141624); p.chrome1 = juce::Colour (0xFF222838);
                p.chrome2 = juce::Colour (0xFF181C2C); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFFE89AD0);
                p.accent = darkTheme ? juce::Colour (0xFFC989B4) : juce::Colour (0xFF8A4070);
                break;
            case Genre::Fav:
                p.chrome0 = juce::Colour (0xFF181028); p.chrome1 = juce::Colour (0xFF3A1450);
                p.chrome2 = juce::Colour (0xFF1C1434); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xFF7AF4F0);
                p.accent = darkTheme ? juce::Colour (0xFFFF62C8) : juce::Colour (0xFFC02080);
                break;
            default:
                p.chrome0 = juce::Colour (0xff101828); p.chrome1 = juce::Colour (0xff1A1540);
                p.chrome2 = juce::Colour (0xff121A32); p.chromeMid = 0.52f;
                p.chromeMark = juce::Colour (0xff5EF0EA);
                p.accent = darkTheme ? juce::Colour (0xffFF4EB8) : juce::Colour (0xffC2186E);
                break;
        }
        p.selBg = p.accent.withAlpha (0.08f);
        return p;
    }
};

// CSS 115° linear gradient (from upward, clockwise) in JUCE y-down space.
inline void fillChromeGradient (juce::Graphics& g, juce::Rectangle<float> r,
                                juce::Colour c0, juce::Colour c1, float mid, juce::Colour c2, bool reverse)
{
    const float theta = juce::degreesToRadians (115.0f);
    juce::Point<float> d { std::sin (theta), -std::cos (theta) };
    const auto centre = r.getCentre();
    const float L = std::abs (r.getWidth() * d.x) + std::abs (r.getHeight() * d.y);
    auto start = centre - d * (L * 0.5f);
    auto end = centre + d * (L * 0.5f);
    if (reverse)
        std::swap (start, end);
    juce::ColourGradient grad (reverse ? c2 : c0, start, reverse ? c0 : c2, end, false);
    if (reverse)
        grad.addColour (1.0 - (double) mid, c1);
    else
        grad.addColour ((double) mid, c1);
    g.setGradientFill (grad);
    g.fillRect (r);
}
} // namespace fmradio

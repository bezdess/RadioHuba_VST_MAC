#include "PluginEditor.h"
#include "MapData.h"

namespace fmradio
{
static juce::String prettyCountry (const juce::String& iso, const juce::Array<CountryCount>&, const char* fallback = nullptr)
{
    for (int i = 0; i < kNumMapCountries; ++i)
        if (iso == kMapCountries[i].iso)
            return kMapCountries[i].name;
    juce::ignoreUnused (fallback);
    return iso;
}

Editor::Editor (Processor& p)
    : juce::AudioProcessorEditor (p), proc (p), volume (p.apvts)
{
    setResizable (true, true);
    // Free resize on both axes: no fixed aspect ratio, only sane min / max.
    setResizeLimits (kMinW, kMinH, kMaxW, kMaxH);
    if (auto* cons = getConstrainer())
        cons->setFixedAspectRatio (0.0);
    int w = proc.editorW, h = proc.editorH;
    if (auto* sz = std::getenv ("FMRADIO_SCREENSHOT_SIZE"))
    {
        juce::String s (sz);
        w = s.upToFirstOccurrenceOf ("x", false, false).getIntValue();
        h = s.fromFirstOccurrenceOf ("x", false, false).getIntValue();
        if (w < 400 || h < 300) { w = kDefaultW; h = kDefaultH; }
        w = juce::jmin (w, 4096); h = juce::jmin (h, 2400);
    }
    else
    {
        if (w < kMinW || h < kMinH) { w = kDefaultW; h = kDefaultH; }
        w = juce::jlimit (kMinW, kMaxW, w);
        h = juce::jlimit (kMinH, kMaxH, h);
    }
    setSize (w, h);
    setWantsKeyboardFocus (true);

    search.setFont (fontSans (13.0f * u()));
    search.setTextToShowWhenEmpty ("Search stations", pal().soft);
    search.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    search.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    search.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    search.setColour (juce::TextEditor::textColourId, pal().ink);
    search.setColour (juce::TextEditor::highlightedTextColourId, pal().paper);
    search.setColour (juce::CaretComponent::caretColourId, pal().accent);
    search.setBorder (juce::BorderSize<int> (0));
    search.addListener (this);
    search.setText (p.searchText, false);
    addAndMakeVisible (search);

    addAndMakeVisible (volume);
    addAndMakeVisible (play);
    play.onClick = [this]
    {
        if (proc.stream.isPlaying())
            proc.stopPlayback();
        else if (proc.current.uuid.isNotEmpty())
            proc.playStation (proc.current);
        else if (proc.stations.size() > 0)
            proc.playStation (proc.stations[0]);
    };

    proc.onUiRefresh = [this] { refreshFromProcessor(); };
    startTimerHz (60);

    if (std::getenv ("FMRADIO_SCREENSHOT_MOCK") != nullptr)
    {
        // Preview-only: deterministic station list so layouts can be checked offline.
        static const char* names[] = { "Classic Vinyl HD", "101 SMOOTH JAZZ", "Classic Vinyl HD Opus", "Anon.FM",
            "SomaFM Secret Agent (128k MP3)", "Antena 1 Sao Paulo, SP (ZYD823 94,7 MHz FM) [aac]", "France Musique",
            ".977 Smooth Jazz", "Jazz Lounge", "Smooth Chill", "KCSM Jazz 91", "Radio Swiss Jazz", "TSF Jazz",
            "Jazz24", "WWOZ 90.7 New Orleans", "Blue Note Radio", "Fip Jazz", "JAZZ FM 91", "Bossa Nova Brasil",
            "Coffee Shop Jazz", "Piano Jazz Night", "Late Night Swing", "Cool Jazz Cafe", "Sunset Lounge Radio",
            "Hot Jazz Classics", "Bebop Blvd", "Latin Jazz Club", "Big Band Memories", "Nu Jazz Radio", "Soul & Jazz 24" };
        static const char* codecs[] = { "MP3", "AAC", "MP3", "OGG", "AAC+" };
        static const char* cc[] = { "US", "RU", "BR", "FR", "GB", "MY", "CH", "DE" };
        juce::Array<Station> mock;
        for (int i = 0; i < 30; ++i)
        {
            Station s;
            s.uuid = "mock-" + juce::String (i);
            s.name = names[i];
            s.countryCode = cc[i % 8];
            s.tags = (i % 4 == 0) ? "jazz" : (i % 4 == 1 ? "easy listening" : (i % 4 == 2 ? "smooth jazz" : "lounge"));
            s.codec = codecs[i % 5];
            s.bitrate = 64 * (1 + i % 5);
            s.votes = 1000 - i * 7;
            mock.add (s);
        }
        const juce::ScopedLock sl (proc.uiLock);
        proc.stations = mock;
    }
    else if (proc.stations.isEmpty())
        proc.refreshStations();

    if (auto* ls = std::getenv ("FMRADIO_SCREENSHOT_LIST"))
    {
        // Frozen list states for design previews (do not start a live request).
        juce::String v (ls);
        const juce::ScopedLock sl (proc.uiLock);
        proc.stations.clear();
        if (v == "loading")      proc.statusText = "loading...";
        else if (v == "empty")   proc.statusText = "no stations";
        else if (v == "offline" || v == "error") proc.statusText = "offline";
        else if (v == "fav")     proc.statusText = "no favorites yet";
        else                     proc.statusText = "loading...";
    }

    if (std::getenv ("FMRADIO_SCREENSHOT_COUNTRY"))
        proc.countryMenuOpen = true;
    if (std::getenv ("FMRADIO_SCREENSHOT_LIGHT"))
        proc.darkTheme.store (false);

    if (auto* e = std::getenv ("FMRADIO_SCREENSHOT"))
    {
        screenshotPath = e;
        screenshotStart = juce::Time::getMillisecondCounter();
        screenshotHold = 0;
        screenshotDone = false;
    }

    ensureChipVisible (proc.genreId.load(), true);
    if (auto* sc = std::getenv ("FMRADIO_SCREENSHOT_CHIP_SCROLL"))
    {
        juce::String v (sc);
        if (v == "mid")
            chipScrollX = chipScrollTarget = 0.5f * (float) chipMaxScroll();
        else
            chipScrollX = chipScrollTarget = juce::jlimit (0.0f, (float) chipMaxScroll(), v.getFloatValue());
    }
}

Editor::~Editor()
{
    proc.onUiRefresh = nullptr;
    search.removeListener (this);
}

Palette Editor::pal() const
{
    return Palette::make (proc.darkTheme.load(), (Genre) proc.genreId.load());
}

juce::Rectangle<int> Editor::S (juce::Rectangle<int> r) const
{
    const float k = u();
    return { (int) std::lround ((float) r.getX() * k),
             (int) std::lround ((float) r.getY() * k),
             juce::jmax (1, (int) std::lround ((float) r.getWidth()  * k)),
             juce::jmax (1, (int) std::lround ((float) r.getHeight() * k)) };
}

juce::Point<float> Editor::toDesign (juce::Point<float> p) const
{
    const float k = juce::jmax (0.001f, u());
    return { p.x / k, p.y / k };
}

juce::Point<int> Editor::toDesign (juce::Point<int> p) const
{
    return toDesign (p.toFloat()).roundToInt();
}

float Editor::u() const
{
    const float w = (float) juce::jmax (1, getWidth());
    const float h = (float) juce::jmax (1, getHeight());
    return juce::jlimit (0.5f, 1.75f, juce::jmin (w / (float) kDesignW, h / (float) kDesignH));
}

int Editor::listCount() const
{
    const juce::ScopedLock sl (proc.uiLock);
    if ((Genre) proc.genreId.load() != Genre::Fav)
        return proc.stations.size();
    int n = 0;
    for (auto& s : proc.stations)
        if (proc.favorites.contains (s.uuid)) ++n;
    return n;
}

int Editor::listVisibleRows() const
{
    return juce::jmax (1, listArea().withTrimmedTop (18).getHeight() / 36);
}

void Editor::clampListScroll()
{
    listScroll = juce::jlimit (0, juce::jmax (0, listCount() - listVisibleRows()), listScroll);
}

void Editor::refreshFromProcessor()
{
    auto p = pal();
    search.setColour (juce::TextEditor::textColourId, p.ink);
    volume.setPalette (p);
    play.pal = p;
    play.playing = proc.stream.isPlaying();
    const bool overlay = proc.countryMenuOpen;
    search.setVisible (! overlay);
    volume.setVisible (! overlay);
    play.setVisible (! overlay);
    const int g = proc.genreId.load();
    if (g != lastEnsuredGenre)
        ensureChipVisible (g, false);
    {
        const juce::ScopedLock sl (proc.uiLock);
        if (proc.statusText == "loading..." && proc.stations.isEmpty())
            listScroll = 0;
    }
    clampListScroll();
    repaint();
}

void Editor::resized()
{
    proc.editorW = getWidth();
    proc.editorH = getHeight();
    search.setBounds (S ({ kPadX + 20, filtersY(), juce::jmin (280, listArea().getWidth() - 20 - 8), 22 }));
    chipScrollTarget = juce::jlimit (0.0f, (float) chipMaxScroll(), chipScrollTarget);
    chipScrollX      = juce::jlimit (0.0f, (float) chipMaxScroll(), chipScrollX);
    clampListScroll();
    search.setFont (fontSans (13.0f * u()));
    search.applyFontToAllText (fontSans (13.0f * u()));

    // Circles stay circular when the window aspect is not 4:3. Their
    // midpoint sits on the same vertical axis as the VU pivot / titles.
    const float s = u();
    const int axisX = (int) std::lround ((float) tunerAxisX() * s);
    int di = juce::jmax (1, (int) std::lround ((float) kCtrlD * s));
    if ((di & 1) != 0) ++di; // even, so the centre is on a pixel
    int gap = juce::jmax (1, (int) std::lround ((float) kCtrlGap * s));
    int dist = di + gap; // distance between circle centres
    if ((dist & 1) != 0) { ++gap; ++dist; }
    const int playCX = axisX - dist / 2;
    const int volCX  = axisX + dist / 2; // (playCX + volCX) / 2 == axisX
    int volW = juce::jmax (di, (int) std::lround ((float) kVolW * s));
    if ((volW & 1) != 0) ++volW;
    const int labelH = juce::jmax (1, (int) std::lround ((float) kVolLabelH * s));
    const int cy = (int) std::lround ((float) playBounds().getCentreY() * s);

    play.setBounds (playCX - di / 2, cy - di / 2, di, di);
    volume.setBounds (volCX - volW / 2, cy - di / 2, volW, di + labelH);
    volume.setCircleSize (play.getWidth());
}

int Editor::chipWidth (int index) const
{
    const Genre g = genreAt (index);
    auto font = fontMono (11);
    juce::String lab = genreLabel (g);
    int w = (int) std::ceil (font.getStringWidthFloat (lab));
    if (g == Genre::Fav) w += 14; // star
    return juce::jmax (w, 24);
}

int Editor::chipContentX (int index) const
{
    int x = 0;
    for (int i = 0; i < index; ++i)
        x += chipWidth (i) + 16;
    return x;
}

int Editor::chipContentWidth() const
{
    const int n = kGenreCount;
    if (n <= 0) return 0;
    return chipContentX (n - 1) + chipWidth (n - 1);
}

juce::Rectangle<int> Editor::chipArrowLeft() const
{
    // Paired 20×20 controls, vertically centred on the chip row, symmetric about dW()/2.
    return { kPadX, kHeaderH + 18, 20, 20 };
}

juce::Rectangle<int> Editor::chipArrowRight() const
{
    return { dW() - kPadX - 20, kHeaderH + 18, 20, 20 };
}

juce::Rectangle<int> Editor::chipViewport() const
{
    const int y = kHeaderH + 18;
    const int left = chipArrowLeft().getRight() + 8;
    const int right = chipArrowRight().getX() - 8;
    return { left, y, right - left, 20 };
}

juce::Rectangle<int> Editor::chipStripBounds() const
{
    return { kPadX, kHeaderH + 18 - 4, dW() - 2 * kPadX, 28 };
}

int Editor::chipMaxScroll() const
{
    return juce::jmax (0, chipContentWidth() - chipViewport().getWidth());
}

juce::Rectangle<int> Editor::chipBoundsInContent (int index) const
{
    return { chipContentX (index), kHeaderH + 18, chipWidth (index), 20 };
}

juce::Rectangle<int> Editor::chipBounds (int index) const
{
    auto vp = chipViewport();
    const int x = vp.getX() + chipContentX (index) - (int) std::lround (chipScrollX);
    return { x, vp.getY(), chipWidth (index), vp.getHeight() };
}

bool Editor::chipArrowEnabled (bool left) const
{
    if (left)  return chipScrollTarget > 0.5f || chipScrollX > 0.5f;
    return chipScrollTarget < (float) chipMaxScroll() - 0.5f
        || chipScrollX      < (float) chipMaxScroll() - 0.5f;
}

void Editor::scrollChipsBy (float dx)
{
    chipScrollTarget = juce::jlimit (0.0f, (float) chipMaxScroll(), chipScrollTarget + dx);
}

void Editor::ensureChipVisible (int genreEnum, bool instant)
{
    if (genreEnum < 0 || genreEnum >= kGenreCount) return;
    lastEnsuredGenre = genreEnum;
    const int index = genreDisplayIndex ((Genre) genreEnum);
    auto vp = chipViewport();
    const int x = chipContentX (index);
    const int w = chipWidth (index);
    const int pad = 8;
    float s = chipScrollTarget;
    if ((float) (x - pad) < s)
        s = (float) juce::jmax (0, x - pad);
    else if ((float) (x + w + pad) > s + (float) vp.getWidth())
        s = (float) (x + w + pad - vp.getWidth());
    s = juce::jlimit (0.0f, (float) chipMaxScroll(), s);
    chipScrollTarget = s;
    if (instant)
        chipScrollX = s;
}

int Editor::chipBandBottom() const
{
    return kHeaderH + 18 + 20;
}

int Editor::filtersY() const
{
    return chipBandBottom() + 10;
}

juce::Rectangle<int> Editor::themeBtnBounds() const
{
    return { dW() - kPadX - 36, (kHeaderH - 36) / 2, 36, 36 };
}

juce::Rectangle<int> Editor::versionBounds() const
{
    return { dW() - kPadX - 168, footerBounds().getY(), 168, kFooterH };
}

juce::Rectangle<int> Editor::autoResumeBounds() const
{
    return { versionBounds().getX() - 8 - 58, footerBounds().getY(), 58, kFooterH };
}

juce::Rectangle<int> Editor::randomBounds() const
{
    auto t = tunerBlock();
    return { t.getX(), t.getY() + 2, t.getWidth(), 22 };
}

juce::Rectangle<int> Editor::countryDropBounds() const
{
    return { dW() - kPadX - 250, filtersY(), 150, 22 };
}

juce::Rectangle<int> Editor::sortDropBounds() const
{
    return { dW() - kPadX - 90, filtersY(), 90, 22 };
}

juce::Rectangle<int> Editor::listArea() const
{
    const int stageTop = filtersY() + 14 + 14;
    return { kPadX, stageTop, dW() - kPadX - 28 - tunerColW(), dH() - kFooterH - 14 - stageTop };
}

juce::Rectangle<int> Editor::tunerArea() const
{
    auto l = listArea();
    return { l.getRight() + 22, l.getY(), tunerColW() - 22, l.getHeight() };
}

int Editor::tunerColW() const
{
    // Extra window width is shared: the list takes most, the player column a quarter (capped).
    return 312 + juce::jlimit (0, 100, (int) std::lround ((double) (dW() - kDesignW) * 0.25));
}

int Editor::tunerDialExtra() const
{
    auto t = tunerArea();
    const int extraH = juce::jmax (0, t.getHeight() - kTunerMinH);
    const int fromW = (int) std::lround (100.0 * (juce::jmin (1.35, (double) t.getWidth() / 290.0) - 1.0));
    const int fromH = juce::jmin (extraH / 4, 36);
    // never taller than the column is wide allows (the dial keeps its 3.1 : 1 shape)
    const int maxByW = juce::jmax (0, (int) std::lround ((double) (t.getWidth() + 20) / 3.1) - 100);
    return juce::jmin (juce::jmax (fromW, fromH), extraH / 2, maxByW);
}

// The player stack (RANDOM, ON AIR, dial, name, waveform, play/volume, meters).
// Same x / width as the column, centred vertically in it; extra height first
// lengthens the dial a little and the waveform, the remainder is split evenly
// above and below so the whole stack stays on one vertical axis.
juce::Rectangle<int> Editor::tunerBlock() const
{
    auto t = tunerArea();
    const int extraH = juce::jmax (0, t.getHeight() - kTunerMinH);
    const int dial = tunerDialExtra();
    const int wave = juce::jlimit (0, 200, extraH - dial);
    const int h = juce::jmin (t.getHeight(), kTunerMinH + dial + wave);
    return { t.getX(), t.getY() + (t.getHeight() - h) / 2, t.getWidth(), h };
}

juce::Rectangle<int> Editor::dialBounds() const
{
    auto b = tunerBlock();
    const int h = 100 + tunerDialExtra();
    const int w = juce::jmin (b.getWidth() + 20, (int) std::lround (3.1 * (double) h));
    return { b.getCentreX() - w / 2, b.getY() + 28 + 16, w, h };
}

int Editor::tunerAxisX() const
{
    return tunerArea().getCentreX();
}

juce::Rectangle<int> Editor::playBounds() const
{
    auto t = tunerArea();
    const int yTop = tunerBlock().getBottom() - 28 - 8 - kVolLabelH - kCtrlD;
    // Midpoint between the two circle centres sits on the VU / title axis.
    const int dist = kCtrlD + kCtrlGap;
    const int playCX = tunerAxisX() - dist / 2;
    return { playCX - kCtrlD / 2, yTop, kCtrlD, kCtrlD };
}

juce::Rectangle<int> Editor::volumeBounds() const
{
    const int dist = kCtrlD + kCtrlGap;
    const int volCX = tunerAxisX() + dist / 2;
    const int yTop = playBounds().getY();
    return { volCX - kVolW / 2, yTop, kVolW, kCtrlD + kVolLabelH };
}

juce::Rectangle<int> Editor::overlayBounds() const
{
    return { 16, 80, dW() - 32, dH() - 80 - 70 };
}

juce::Rectangle<int> Editor::mapArea() const
{
    auto o = overlayBounds();
    juce::Rectangle<int> avail (o.getX() + 8, o.getY() + 48, o.getWidth() - 214 - 16, o.getHeight() - 56);
    // keep the map's own proportions, centred in the available area
    const double ar = (double) kMapW / (double) kMapH;
    int w = avail.getWidth(), h = (int) std::lround ((double) w / ar);
    if (h > avail.getHeight()) { h = avail.getHeight(); w = (int) std::lround ((double) h * ar); }
    return juce::Rectangle<int> (w, h).withCentre (avail.getCentre());
}

juce::Rectangle<int> Editor::countryListArea() const
{
    auto o = overlayBounds();
    return { o.getRight() - 214, o.getY() + 40, 214, o.getHeight() - 40 };
}

juce::Rectangle<int> Editor::closeBounds() const
{
    auto o = overlayBounds();
    return { o.getRight() - 14 - 28, o.getY() + 6, 28, 28 };
}

juce::Rectangle<int> Editor::allCountriesBtn() const
{
    auto o = overlayBounds();
    return { o.getRight() - 14 - 28 - 130, o.getY() + 8, 120, 22 };
}

int Editor::stationAt (juce::Point<int> p) const
{
    auto area = listArea();
    auto rows = area.withTrimmedTop (18);
    if (! rows.contains (p)) return -1;
    int rowH = 36;
    int idx = listScroll + (p.y - rows.getY()) / rowH;
    const juce::ScopedLock sl (proc.uiLock);
    if (idx >= 0 && idx < proc.stations.size()) return idx;
    return -1;
}

int Editor::countryRowAt (juce::Point<int> p) const
{
    auto area = countryListArea().reduced (4, 8).withTrimmedRight (14);
    if (! area.contains (p)) return -1;
    int rowH = 22;
    return countryScroll + (p.y - area.getY()) / rowH; // 0 = All countries
}

void Editor::timerCallback()
{
    const bool overlay = proc.countryMenuOpen;
    search.setVisible (! overlay);
    volume.setVisible (! overlay);
    play.setVisible (! overlay);
    play.playing = proc.stream.isPlaying();
    float tmp[512];
    proc.stream.getScope (tmp, 512);
    waveL.clearQuick(); waveR.clearQuick();
    const int n = 256;
    for (int i = 0; i < n; ++i)
    {
        waveL.add (tmp[i * 2]);
        waveR.add (tmp[i * 2 + 1] * 0.85f);
    }
    volume.repaint();
    play.repaint();
    repaint (S (tunerArea().expanded (24, 0)));
    if (std::abs (chipScrollX - chipScrollTarget) > 0.35f)
    {
        chipScrollX += (chipScrollTarget - chipScrollX) * 0.28f;
        if (std::abs (chipScrollX - chipScrollTarget) <= 0.35f)
            chipScrollX = chipScrollTarget;
        repaint (S (chipStripBounds()));
    }
    else if (chipScrollX != chipScrollTarget)
    {
        chipScrollX = chipScrollTarget;
        repaint (S (chipStripBounds()));
    }

    {
        const juce::ScopedLock sl (proc.uiLock);
        if (proc.statusText == "loading..." && proc.stations.isEmpty())
            repaint (S (listArea()));
    }

    if (screenshotPath.isNotEmpty() && ! screenshotDone)
    {
        bool ready = false;
        if (std::getenv ("FMRADIO_SCREENSHOT_LIST") != nullptr)
            ready = true;
        else
        {
            const juce::ScopedLock sl (proc.uiLock);
            ready = proc.stations.size() > 0;
        }
        const auto elapsed = juce::Time::getMillisecondCounter() - screenshotStart;
        if (ready)
            ++screenshotHold;
        // ~15 frames at 60 Hz after the list arrives, or 12 s timeout
        if ((ready && screenshotHold >= 15) || elapsed > 12000u)
        {
            screenshotDone = true;
            const auto path = screenshotPath;
            juce::Timer::callAfterDelay (250, [this, path]
            {
                auto img = createComponentSnapshot (getLocalBounds(), true, 2.0f);
                juce::File f (path);
                f.deleteFile();
                if (auto out = f.createOutputStream())
                {
                    juce::PNGImageFormat fmt;
                    fmt.writeImageToStream (img, *out);
                }
                juce::JUCEApplicationBase::quit();
            });
        }
    }
}

void Editor::textEditorTextChanged (juce::TextEditor&) {}
void Editor::textEditorReturnKeyPressed (juce::TextEditor& e)
{
    proc.setSearch (e.getText().trim());
}

void Editor::mouseMove (const juce::MouseEvent& e)
{
    if (proc.countryMenuOpen)
    {
        const auto dpos = toDesign (e.position);
        auto iso = hitTestMapCountry (mapArea().toFloat(), dpos, 12.0f);
        int row = countryRowAt (dpos.roundToInt());
        juce::String fromList;
        if (row > 0)
        {
            const juce::ScopedLock sl (proc.uiLock);
            if (row - 1 < proc.countries.size())
                fromList = proc.countries[row - 1].code;
        }
        auto next = fromList.isNotEmpty() ? fromList : iso;
        if (next != hoverIso)
        {
            hoverIso = next;
            repaint (overlayBounds());
        }
    }
}

void Editor::mouseDown (const juce::MouseEvent& e)
{
    auto pos = toDesign (e.getPosition());

    if (themeBtnBounds().contains (pos))
    {
        proc.darkTheme.store (! proc.darkTheme.load());
        refreshFromProcessor();
        return;
    }

    if (autoResumeBounds().contains (pos) && ! proc.countryMenuOpen)
    {
        proc.autoResume.store (! proc.autoResume.load());
        repaint (autoResumeBounds());
        return;
    }

    if (proc.countryMenuOpen)
    {
        if (closeBounds().contains (pos) || ! overlayBounds().contains (pos))
        {
            proc.countryMenuOpen = false;
            hoverIso.clear();
            repaint();
            return;
        }
        if (allCountriesBtn().contains (pos))
        {
            proc.setCountry ({});
            proc.countryMenuOpen = false;
            hoverIso.clear();
            repaint();
            return;
        }
        auto iso = hitTestMapCountry (mapArea().toFloat(), toDesign (e.position), 12.0f);
        int row = countryRowAt (pos);
        if (row == 0)
        {
            proc.setCountry ({});
            proc.countryMenuOpen = false;
            hoverIso.clear();
            repaint();
            return;
        }
        if (row > 0)
        {
            const juce::ScopedLock sl (proc.uiLock);
            if (row - 1 < proc.countries.size())
                iso = proc.countries[row - 1].code;
        }
        if (iso.isNotEmpty())
        {
            proc.setCountry (iso);
            proc.countryMenuOpen = false;
            hoverIso.clear();
            repaint();
        }
        return;
    }

    if (randomBounds().contains (pos) && ! proc.countryMenuOpen)
    {
        proc.playRandom();
        return;
    }

    if (chipArrowLeft().expanded (2, 4).contains (pos))
    {
        if (chipArrowEnabled (true))
            scrollChipsBy (-(float) chipViewport().getWidth() * 0.8f);
        return;
    }
    if (chipArrowRight().expanded (2, 4).contains (pos))
    {
        if (chipArrowEnabled (false))
            scrollChipsBy ((float) chipViewport().getWidth() * 0.8f);
        return;
    }

    // genre chips (only the visible part of the strip)
    auto vp = chipViewport();
    if (vp.expanded (0, 6).contains (pos))
    {
        for (int i = 0; i < kGenreCount; ++i)
        {
            auto r = chipBounds (i).expanded (4, 6).getIntersection (vp.expanded (0, 6));
            if (! r.isEmpty() && r.contains (pos))
            {
                const Genre g = genreAt (i);
                proc.setGenre (g);
                ensureChipVisible ((int) g, false);
                repaint();
                return;
            }
        }
    }

    if (countryDropBounds().contains (pos))
    {
        proc.countryMenuOpen = true;
        hoverIso.clear();
        if (proc.countries.isEmpty())
            proc.browser.requestCountries();
        repaint();
        return;
    }

    if (sortDropBounds().contains (pos))
    {
        // cycle votes / name / bitrate
        juce::String next = "name";
        if (proc.sortOrder == "name") next = "bitrate";
        else if (proc.sortOrder == "bitrate") next = "votes";
        proc.setSort (next);
        return;
    }

    auto area = listArea();
    auto rows = area.withTrimmedTop (18);
    if (rows.contains (pos))
    {
        int relX = pos.x - rows.getX();
        int idx = stationAt (pos);
        if (idx >= 0)
        {
            Station s;
            {
                const juce::ScopedLock sl (proc.uiLock);
                s = proc.stations[idx];
            }
            if (relX < 24)
            {
                proc.toggleFavorite (s.uuid);
                repaint();
                return;
            }
            proc.playStation (s);
            return;
        }
    }
}

void Editor::mouseUp (const juce::MouseEvent&) {}

void Editor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int dir = (w.deltaY > 0 ? -1 : 1) * juce::jmax (1, (int) std::abs (w.deltaY * 4));
    const auto pos = toDesign (e.getPosition());
    if (! proc.countryMenuOpen && chipStripBounds().contains (pos))
    {
        float amount = 0.0f;
        if (std::abs (w.deltaX) > std::abs (w.deltaY))
            amount = -w.deltaX * 56.0f;
        else
            amount = (w.deltaY > 0 ? -1.0f : 1.0f)
                     * juce::jmax (28.0f, std::abs (w.deltaY) * 56.0f);
        scrollChipsBy (amount);
        return;
    }
    if (proc.countryMenuOpen && countryListArea().contains (pos))
    {
        countryScroll = juce::jmax (0, countryScroll + dir);
        repaint (S (countryListArea()));
        return;
    }
    if (listArea().contains (pos))
    {
        listScroll += dir;
        clampListScroll();
        repaint (S (listArea()));
    }
}

void Editor::paint (juce::Graphics& g)
{
    auto p = pal();
    volume.setPalette (p);
    play.pal = p;
    play.playing = proc.stream.isPlaying();

    g.setColour (p.paper);
    const float cr = 10.0f * u();
    g.fillRoundedRectangle (getLocalBounds().toFloat(), cr);

    juce::Graphics::ScopedSaveState save (g);
    g.addTransform (juce::AffineTransform::scale (u(), u()));

    paintHeader (g);
    paintFooter (g);

    paintChips (g);
    paintFilters (g);
    paintList (g);
    paintTuner (g);

    if (proc.countryMenuOpen)
        paintCountryMenu (g);
}

void Editor::paintHeader (juce::Graphics& g)
{
    auto p = pal();
    auto r = headerBounds().toFloat();
    juce::Path clip;
    clip.addRoundedRectangle (0, 0, (float) dW(), (float) dH(), 10.0f);
    g.saveState();
    g.reduceClipRegion (clip);
    fillChromeGradient (g, r, p.chrome0, p.chrome1, p.chromeMid, p.chrome2, false);
    g.restoreState();

    auto mark = juce::Rectangle<float> ((float) kPadX, (kHeaderH - 40) * 0.5f, 40, 40);
    drawBroadcastMark (g, mark, p.chromeMark, p.accent);

    g.setColour (p.title);
    g.setFont (fontSans (26));
    g.drawText ("Radio Huba", juce::Rectangle<int> (kPadX + 51, 16, 220, 28), juce::Justification::centredLeft, false);
    g.setColour (p.maker);
    g.setFont (fontMono (9));
    g.drawText ("SOMEONE STILL </3 U", juce::Rectangle<int> (kPadX + 51, 16 + 26, 240, 14), juce::Justification::centredLeft, false);

    g.setColour (p.chromeMark);
    g.setFont (fontMono (13));
    g.drawText ("WORLD POOL", juce::Rectangle<int> (kPadX + 51 + 200, 18, 200, 16), juce::Justification::centredLeft, false);
    g.setColour (p.maker);
    g.setFont (fontMono (9));
    g.drawText (juce::CharPointer_UTF8 ("live stations \xc2\xb7 radio browser"),
                juce::Rectangle<int> (kPadX + 51 + 200, 18 + 18, 260, 14), juce::Justification::centredLeft, false);

    auto tb = themeBtnBounds().toFloat().withSizeKeepingCentre (16, 16);
    if (p.dark) drawSun (g, tb, p.title);
    else drawMoon (g, tb, p.title);
}

void Editor::paintFooter (juce::Graphics& g)
{
    auto p = pal();
    auto r = footerBounds().toFloat();
    juce::Path clip;
    clip.addRoundedRectangle (0, 0, (float) dW(), (float) dH(), 10.0f);
    g.saveState();
    g.reduceClipRegion (clip);
    fillChromeGradient (g, r, p.chrome0, p.chrome1, p.chromeMid, p.chrome2, true);
    g.restoreState();

    const int fy = footerBounds().getY();
    const int colW = (dW() - 2 * kPadX) / 3;
    const int c0 = kPadX;
    const int c1 = kPadX + colW;
    const int c2 = kPadX + 2 * colW;

    g.setFont (fontMono (11));
    g.setColour (p.chromeMark);
    auto dot = juce::Rectangle<float> ((float) c0, (float) fy + 27, 6, 6);
    g.fillEllipse (dot);
    g.drawText ("RADIO BROWSER", juce::Rectangle<int> (c0 + 16, fy, colW - 16, kFooterH),
                juce::Justification::centredLeft, false);
    g.setColour (p.footerInk);
    g.drawText ("INTERNET RADIO", juce::Rectangle<int> (c1, fy, colW, kFooterH),
                juce::Justification::centred, false);
    g.setColour (proc.autoResume.load() ? p.chromeMark : p.footerInk.withAlpha (0.55f));
    g.drawText (proc.autoResume.load() ? "AUTO" : "MANUAL",
                autoResumeBounds(), juce::Justification::centredRight, false);
    g.setColour (p.footerInk);
    g.drawText (juce::String ("v") + kVersion + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 glinki audio")),
                versionBounds(), juce::Justification::centredRight, false);
}

void Editor::paintChips (juce::Graphics& g)
{
    auto p = pal();
    auto gnr = (Genre) proc.genreId.load();
    auto vp = chipViewport();

    auto drawChevron = [&] (juce::Rectangle<int> r, int dir, bool enabled)
    {
        const float cx = (float) r.getCentreX();
        const float cy = (float) r.getCentreY();
        const float w = 5.0f, h = 8.0f;
        juce::Path path;
        if (dir < 0)
        {
            path.startNewSubPath (cx + w * 0.5f, cy - h * 0.5f);
            path.lineTo (cx - w * 0.5f, cy);
            path.lineTo (cx + w * 0.5f, cy + h * 0.5f);
        }
        else
        {
            path.startNewSubPath (cx - w * 0.5f, cy - h * 0.5f);
            path.lineTo (cx + w * 0.5f, cy);
            path.lineTo (cx - w * 0.5f, cy + h * 0.5f);
        }
        g.setColour (enabled ? p.chromeMark : p.soft.withAlpha (0.32f));
        g.strokePath (path, juce::PathStrokeType (1.5f, juce::PathStrokeType::mitered,
                                                   juce::PathStrokeType::butt));
    };
    drawChevron (chipArrowLeft(),  -1, chipArrowEnabled (true));
    drawChevron (chipArrowRight(),  1, chipArrowEnabled (false));

    g.saveState();
    g.reduceClipRegion (vp);
    for (int i = 0; i < kGenreCount; ++i)
    {
        auto r = chipBounds (i);
        if (r.getRight() < vp.getX() || r.getX() > vp.getRight())
            continue;
        const Genre kind = genreAt (i);
        bool on = kind == gnr;
        g.setFont (fontMono (11));
        g.setColour (on ? p.accent : p.soft);
        if (kind == Genre::Fav)
        {
            // 9px star, vertically centered on the same axis as centredLeft "FAV" type.
            auto star = juce::Rectangle<float> ((float) r.getX(), r.getCentreY() - 4.5f, 9.0f, 9.0f);
            drawStar (g, star, on ? p.accent : p.soft, on);
            g.drawText ("FAV", r.withTrimmedLeft (13), juce::Justification::centredLeft, false);
        }
        else
        {
            g.drawText (genreLabel (kind), r, juce::Justification::centredLeft, false);
        }
        if (on)
        {
            g.setColour (p.accent);
            g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1);
        }
    }
    g.restoreState();

    // Soft fade at a clipped edge so labels don't hard-cut against the arrows.
    const int fadeW = 18;
    if (chipArrowEnabled (true))
    {
        juce::ColourGradient fade (p.paper, (float) vp.getX(), 0.0f,
                                   p.paper.withAlpha (0.0f), (float) vp.getX() + (float) fadeW, 0.0f, false);
        g.setGradientFill (fade);
        g.fillRect (vp.getX(), vp.getY() - 1, fadeW, vp.getHeight() + 2);
    }
    if (chipArrowEnabled (false))
    {
        juce::ColourGradient fade (p.paper.withAlpha (0.0f), (float) vp.getRight() - (float) fadeW, 0.0f,
                                   p.paper, (float) vp.getRight(), 0.0f, false);
        g.setGradientFill (fade);
        g.fillRect (vp.getRight() - fadeW, vp.getY() - 1, fadeW, vp.getHeight() + 2);
    }
}

void Editor::paintFilters (juce::Graphics& g)
{
    auto p = pal();
    int y = filtersY();
    g.setColour (p.soft);
    drawSearchIcon (g, juce::Rectangle<float> ((float) kPadX, (float) y + 4, 12, 12), p.soft);
    g.setColour (p.rule);
    g.fillRect (kPadX, y + 28, dW() - 2 * kPadX, 1);

    auto cd = countryDropBounds();
    g.setFont (fontMono (10));
    g.setColour (proc.countryMenuOpen ? p.accent : p.soft);
    g.drawText ("COUNTRY", cd.withWidth (58), juce::Justification::centredLeft, false);
    g.setColour (proc.countryMenuOpen ? p.accent : p.ink);
    juce::String clab = "ALL COUNTRIES";
    if (proc.countryCode.isNotEmpty())
        clab = prettyCountry (proc.countryCode, proc.countries).toUpperCase();
    g.drawText (clab + (proc.countryMenuOpen ? "  ▴" : "  ▾"),
                cd.withTrimmedLeft (58), juce::Justification::centredLeft, false);

    auto sd = sortDropBounds();
    g.setColour (p.soft);
    g.drawText ("SORT", sd.withWidth (36), juce::Justification::centredLeft, false);
    g.setColour (p.ink);
    g.drawText (proc.sortOrder.toUpperCase() + "  ▾", sd.withTrimmedLeft (36), juce::Justification::centredLeft, false);
}

void Editor::paintList (juce::Graphics& g)
{
    auto p = pal();
    auto area = listArea();
    g.setColour (p.rule);
    g.fillRect (area.getRight() - 1, area.getY(), 1, area.getHeight());

    g.setFont (fontMono (9));
    g.setColour (p.soft);
    g.drawText ("STATIONS", area.removeFromTop (16).withTrimmedRight (8), juce::Justification::centredLeft, false);
    // area was mutated — redo
    area = listArea();
    g.drawText ("LIVE", juce::Rectangle<int> (area.getX(), area.getY(), area.getWidth() - 8, 16), juce::Justification::centredRight, false);

    auto rows = area.withTrimmedTop (18);
    juce::Array<Station> list;
    juce::String sel;
    juce::StringArray favs;
    {
        const juce::ScopedLock sl (proc.uiLock);
        list = proc.stations;
        sel = proc.selectedUuid;
        favs = proc.favorites;
        if ((Genre) proc.genreId.load() == Genre::Fav)
        {
            juce::Array<Station> f;
            for (auto& s : list)
                if (favs.contains (s.uuid)) f.add (s);
            list = f;
        }
    }

    const int rowH = 36;
    int visible = rows.getHeight() / rowH + 1;
    int start = juce::jlimit (0, juce::jmax (0, list.size() - rows.getHeight() / rowH), listScroll);
    g.saveState();
    g.reduceClipRegion (rows);

    for (int i = 0; i < visible; ++i)
    {
        int idx = start + i;
        if (idx >= list.size()) break;
        auto& s = list.getReference (idx);
        auto rr = juce::Rectangle<int> (rows.getX(), rows.getY() + i * rowH, rows.getWidth() - 8, rowH);
        bool on = (s.uuid == sel);
        if (on)
        {
            g.setColour (p.selBg);
            g.fillRect (rr);
            g.setColour (p.accent);
            g.fillRect ((float) rr.getX(), (float) rr.getY() + 8, 1.5f, (float) rr.getHeight() - 16);
        }
        bool fav = favs.contains (s.uuid);
        drawStar (g, juce::Rectangle<float> ((float) rr.getX() + 8, (float) rr.getY() + 6, 11, 11),
                  fav ? p.accent : p.soft, fav);
        g.setFont (fontSans (13));
        g.setColour (on ? p.accent : p.ink);
        g.drawText (s.name, rr.withTrimmedLeft (24).withTrimmedRight (28).withHeight (18).translated (0, 3),
                    juce::Justification::centredLeft, true);
        g.setFont (fontMono (10));
        g.setColour (p.soft);
        g.drawText (s.countryCode, rr.withTrimmedLeft (rr.getWidth() - 28).withHeight (16).translated (0, 4),
                    juce::Justification::centredRight, false);
        juce::String meta = s.tags.upToFirstOccurrenceOf (",", false, false);
        if (meta.length() > 18) meta = meta.substring (0, 18);
        if (s.bitrate > 0) meta += juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + juce::String (s.bitrate) + " kbps";
        if (s.codec.isNotEmpty()) meta += juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + s.codec;
        if (s.hls) meta += "  ·  HLS";
        g.setFont (fontMono (9));
        g.drawText (meta, rr.withTrimmedLeft (24).withTrimmedTop (18), juce::Justification::centredLeft, true);
        g.setColour (p.rule);
        g.fillRect (rr.getX() + 8, rr.getBottom() - 1, rr.getWidth() - 8, 1);
    }

    if (list.isEmpty())
    {
        juce::String status;
        {
            const juce::ScopedLock sl (proc.uiLock);
            status = proc.statusText;
        }
        g.setColour (p.soft);
        g.setFont (fontMono (11));
        juce::String msg;
        const bool fav = ((Genre) proc.genreId.load() == Genre::Fav);
        if (fav)
            msg = "NO FAVORITES YET";
        else if (status == "loading...")
        {
            // Match the web's "LOADING..." (uppercase). Dots cycle 1–3 so the
            // wait is visible; width stays constant in the mono font.
            const int dots = 1 + (int) ((juce::Time::getMillisecondCounter() / 400) % 3);
            msg = "LOADING";
            for (int i = 0; i < 3; ++i)
                msg += (i < dots ? "." : " ");
        }
        else if (status.isNotEmpty())
            msg = status.toUpperCase();
        else
            msg = "NO STATIONS";
        g.drawText (msg, rows, juce::Justification::centred, false);
    }
    g.restoreState();
}

void Editor::paintTuner (juce::Graphics& g)
{
    auto p = pal();
    auto t = tunerBlock();
    Station cur;
    {
        const juce::ScopedLock sl (proc.uiLock);
        cur = proc.current;
    }
    bool on = proc.stream.isPlaying();

    {
        auto rb = randomBounds();
        const float dice = 12.0f;
        auto font = fontMono (10);
        const float textW = font.getStringWidthFloat ("RANDOM");
        const float gap = 7.0f;
        const float cluster = dice + gap + textW;
        const float x0 = (float) t.getCentreX() - cluster * 0.5f;
        const float midY = (float) rb.getCentreY();
        drawDice (g, juce::Rectangle<float> (x0, midY - dice * 0.5f, dice, dice), p.accent);
        g.setFont (font);
        g.setColour (p.accent);
        g.drawText ("RANDOM",
                    juce::Rectangle<int> ((int) std::lround (x0 + dice + gap), rb.getY(),
                                          (int) std::ceil (textW) + 2, rb.getHeight()),
                    juce::Justification::centredLeft, false);
    }

    const int y0 = t.getY() + 28;

    g.setFont (fontMono (10));
    g.setColour (p.accent);
    auto onair = juce::Rectangle<int> (t.getX(), y0, t.getWidth(), 16);
    if (on)
    {
        g.setFont (fontMono (10));
        const float textW = fontMono (10).getStringWidthFloat ("ON AIR");
        const float dot = 5.0f, gap = 8.0f;
        const float cluster = dot + gap + textW;
        const float x0dot = (float) t.getCentreX() - cluster * 0.5f;
        g.fillEllipse (x0dot, (float) y0 + 5, dot, dot);
        g.drawText ("ON AIR",
                    juce::Rectangle<int> ((int) std::lround (x0dot + dot + gap), y0,
                                          (int) std::ceil (textW) + 2, 16),
                    juce::Justification::centredLeft, false);
    }
    else
    {
        g.setColour (p.soft);
        g.drawText ("STANDBY", onair, juce::Justification::centred, false);
    }

    const float needle = proc.stream.getNeedle();
    drawTunerDial (g, dialBounds().toFloat(), p, needle);

    const int yName = y0 + 18 + 100 + tunerDialExtra();
    juce::String name = cur.name.isNotEmpty() ? cur.name : "Select a station";
    g.setColour (p.ink);
    g.setFont (fontSans (18));
    g.drawText (name, juce::Rectangle<int> (t.getX(), yName, t.getWidth(), 24), juce::Justification::centred, true);
    g.setFont (fontMono (9));
    g.setColour (p.soft);
    juce::String sub;
    if (cur.tags.isNotEmpty()) sub = cur.tags.upToFirstOccurrenceOf (",", false, false).toUpperCase();
    else sub = genreLabel ((Genre) proc.genreId.load());
    if (cur.country.isNotEmpty()) sub += juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + cur.country.toUpperCase();
    else if (cur.countryCode.isNotEmpty()) sub += juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + cur.countryCode;
    g.drawText (sub, juce::Rectangle<int> (t.getX(), yName + 24, t.getWidth(), 14), juce::Justification::centred, true);
    juce::String tech;
    if (cur.bitrate > 0) tech += juce::String (cur.bitrate) + " KBPS";
    if (cur.codec.isNotEmpty())
    {
        if (tech.isNotEmpty()) tech += juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
        tech += cur.codec.toUpperCase();
    }
    g.drawText (tech, juce::Rectangle<int> (t.getX(), yName + 38, t.getWidth(), 14), juce::Justification::centred, true);

    // Now-playing / ICY title under the station description
    juce::String track = proc.stream.getNowPlaying().trim();
    if (track.isEmpty())
        track = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6"));
    g.setFont (fontSans (12));
    g.setColour (proc.stream.getNowPlaying().trim().isNotEmpty() ? pal().accent : pal().soft);
    g.drawText (track, juce::Rectangle<int> (t.getX(), yName + 54, t.getWidth(), 16), juce::Justification::centred, true);

    // Waveform sits above play/volume, with room after the track line
    const int waveTop = yName + 74;
    const int waveBot = volumeBounds().getY() - 8;
    auto wr = juce::Rectangle<float> ((float) t.getX(), (float) waveTop, (float) t.getWidth(),
                                      (float) juce::jmax (28, waveBot - waveTop));
    if (waveL.size() >= 2 && proc.stream.isPrimed())
    {
        juce::Path a, b;
        for (int i = 0; i < waveL.size(); ++i)
        {
            float x = wr.getX() + wr.getWidth() * (float) i / (float) (waveL.size() - 1);
            float y1 = wr.getCentreY() - 2 - waveL[i] * wr.getHeight() * 0.45f;
            float y2 = wr.getCentreY() + 8 - waveR[i] * wr.getHeight() * 0.35f;
            if (i == 0) { a.startNewSubPath (x, y1); b.startNewSubPath (x, y2); }
            else { a.lineTo (x, y1); b.lineTo (x, y2); }
        }
        g.setColour (p.accent);
        g.strokePath (a, juce::PathStrokeType (1.05f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (p.ink.withAlpha (0.45f));
        g.strokePath (b, juce::PathStrokeType (0.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Real-time peak + RMS meters under play/volume
    auto levels = proc.stream.getMeterLevels();
    // Bars are centred on the VU axis; L/R labels sit in the left margin.
    const int labelW = 14;
    const int side = 18;
    const int barW = t.getWidth() - 2 * side;
    const int barX = t.getCentreX() - barW / 2;
    auto drawMeter = [&] (int y, const char* lab, float peak, float rms)
    {
        g.setFont (fontMono (9));
        g.setColour (p.soft);
        g.drawText (lab, barX - labelW, y, labelW - 2, 10, juce::Justification::centredLeft, false);
        auto tr = juce::Rectangle<float> ((float) barX, (float) y + 3, (float) barW, 4);
        g.setColour (p.rule);
        g.fillRect (tr);
        g.setColour (p.accent.withAlpha (0.45f));
        g.fillRect (tr.withWidth (tr.getWidth() * juce::jlimit (0.0f, 1.0f, rms)));
        g.setColour (p.accent);
        g.fillRect (tr.withWidth (tr.getWidth() * juce::jlimit (0.0f, 1.0f, peak)).withHeight (2.0f).translated (0, 1.0f));
        g.setColour (p.ink);
        float peakX = tr.getX() + tr.getWidth() * juce::jlimit (0.0f, 1.0f, peak);
        g.fillRect (peakX, tr.getY() - 1.0f, 1.2f, 6.0f);
    };
    const int meterY = t.getBottom() - 28;
    drawMeter (meterY, "L", levels.peakL, levels.rmsL);
    drawMeter (meterY + 12, "R", levels.peakR, levels.rmsR);
}

void Editor::paintCountryMenu (juce::Graphics& g)
{
    auto p = pal();
    // dim
    g.setColour (p.dark ? juce::Colour (0x57080908) : juce::Colour (0x2e282a1e));
    g.fillRect (0, kHeaderH, dW(), dH() - kHeaderH - kFooterH);

    auto o = overlayBounds().toFloat();
    g.setColour (p.paper);
    g.fillRoundedRectangle (o, 8.0f);
    g.setColour (p.rule);
    g.drawRoundedRectangle (o.reduced (0.5f), 8.0f, 1.0f);

    g.setFont (fontMono (11));
    g.setColour (p.ink);
    g.drawText ("COUNTRY", overlayBounds().withHeight (40).withTrimmedLeft (16), juce::Justification::centredLeft, false);
    g.setFont (fontMono (9));
    g.setColour (p.soft);
    g.drawText (juce::CharPointer_UTF8 ("STATION COUNTS \xc2\xb7 RADIO BROWSER"),
                overlayBounds().withHeight (40).withTrimmedLeft (100), juce::Justification::centredLeft, false);
    g.setFont (fontMono (10));
    g.drawText ("ALL COUNTRIES", allCountriesBtn(), juce::Justification::centredRight, false);
    drawCloseX (g, closeBounds().toFloat().withSizeKeepingCentre (16, 16), p.ink);

    g.fillRect ((float) overlayBounds().getX(), (float) overlayBounds().getY() + 40, (float) overlayBounds().getWidth(), 1.0f);

    drawWorldMap (g, mapArea().toFloat(), p, hoverIso, hoverIso);

    auto list = countryListArea();
    g.setColour (p.rule);
    g.fillRect ((float) list.getX(), (float) list.getY(), 1.0f, (float) list.getHeight());

    juce::Array<CountryCount> cc;
    juce::String selected = proc.countryCode;
    {
        const juce::ScopedLock sl (proc.uiLock);
        cc = proc.countries;
    }
    if (cc.isEmpty())
    {
        for (int i = 0; i < kNumMapCountries; ++i)
        {
            CountryCount c;
            c.code = kMapCountries[i].iso;
            c.name = kMapCountries[i].name;
            cc.add (c);
        }
    }

    const int rowH = 22;
    auto body = list.reduced (4, 8).withTrimmedRight (14);
    int maxRows = body.getHeight() / rowH;
    int total = cc.size() + 1;
    int maxScroll = juce::jmax (0, total - maxRows);
    countryScroll = juce::jlimit (0, maxScroll, countryScroll);

    g.saveState();
    g.reduceClipRegion (body);
    for (int i = 0; i < maxRows + 1; ++i)
    {
        int idx = countryScroll + i; // 0 = All
        if (idx >= total) break;
        auto rr = juce::Rectangle<int> (body.getX(), body.getY() + i * rowH, body.getWidth(), rowH);
        juce::String name = (idx == 0) ? "All countries" : prettyCountry (cc[idx - 1].code, cc);
        juce::String count = (idx == 0) ? juce::CharPointer_UTF8 ("\xe2\x80\x94")
                                        : juce::String (cc[idx - 1].count);
        juce::String iso = (idx == 0) ? juce::String() : cc[idx - 1].code;
        bool hot = (iso.isNotEmpty() && iso == hoverIso);
        bool sel = (idx == 0 && selected.isEmpty()) || (iso == selected && selected.isNotEmpty());
        if (hot)
        {
            g.setColour (p.selBg);
            g.fillRoundedRectangle (rr.toFloat(), 2.0f);
        }
        if (sel && idx == 0)
        {
            g.setColour (p.ink.withAlpha (0.55f));
            g.fillRect ((float) rr.getX(), (float) rr.getY() + 6, 1.5f, (float) rr.getHeight() - 12);
        }
        g.setFont (fontMono (10));
        g.setColour (hot ? p.accent : p.ink);
        g.drawText (name, rr.withTrimmedLeft (10).withTrimmedRight (52), juce::Justification::centredLeft, true);
        g.setColour (hot ? p.accent : p.soft);
        if (idx != 0)
        {
            auto cstr = juce::String (cc[idx - 1].count);
            // thousands separator
            if (cc[idx - 1].count >= 1000)
                cstr = juce::String (cc[idx - 1].count / 1000) + "," + juce::String (cc[idx - 1].count % 1000).paddedLeft ('0', 3);
            g.drawText (cstr, rr.withTrimmedRight (2), juce::Justification::centredRight, false);
        }
        else
            g.drawText (juce::CharPointer_UTF8 ("\xe2\x80\x94"), rr.withTrimmedRight (2), juce::Justification::centredRight, false);
    }
    g.restoreState();

    // custom scrollbar
    if (total > maxRows)
    {
        auto track = juce::Rectangle<float> ((float) list.getRight() - 7, (float) list.getY() + 10,
                                             2.0f, (float) list.getHeight() - 20);
        g.setColour (p.rule);
        g.fillRoundedRectangle (track, 1.0f);
        float thumbH = track.getHeight() * (float) maxRows / (float) total;
        float thumbY = track.getY() + (track.getHeight() - thumbH) * (float) countryScroll / (float) juce::jmax (1, maxScroll);
        g.setColour (p.soft.withAlpha (0.85f));
        g.fillRoundedRectangle (track.getX(), thumbY, 2.0f, thumbH, 1.0f);
    }
}
} // namespace fmradio

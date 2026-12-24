#include "PluginEditor.h"

using namespace FdStyle;
using Kind = FdSegments::Kind;

namespace
{
    juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

    const juce::Font& capsFont()  { static const juce::Font f = font (11.0f, false, 2.0f); return f; }
    const juce::Font& smallCaps() { static const juce::Font f = font (9.5f, true, 1.4f); return f; }

    // ---- layout (panel units, from the approved draft 1)
    constexpr float kLineY = 150.0f;                                  // the signal's line through FOLD · LIVE
    constexpr float kLevelX = 357.0f, kBiasX = 393.0f, kSumY = 214.0f;   // the three round nodes
    constexpr float kInLampX = 140.0f;
    constexpr float kRow2Top = 284.5f;
    constexpr float kStrikeLineY = 266.0f, kDriveLineY = 271.5f, kBiasLineY = 277.0f;   // the lines between the rows
    constexpr float kStrikeX = 818.0f, kStrikeUpX = 374.0f, kBiasFromX = 565.0f, kDriveFromX = 98.0f;
    constexpr float kFaderX = 192.0f, kFaderTop = 312.0f, kFaderBottom = 414.0f;
    constexpr float kCurveRange = 11.0f;                              // folds either way on the curve picture

    const juce::Rectangle<float> kInPic (190.0f, 108.0f, 82.0f, 84.0f), kCurvePic (420.0f, 84.0f, 170.0f, 150.0f);
    // Drive sits before the fader or after the fold; the OUT picture makes room for it there.
    bool driveAfter (const fd::Params& s) { return s.drivePlace == fd::DriveOutput; }
    juce::Rectangle<float> outPic (const fd::Params& s)
    {
        return driveAfter (s) ? juce::Rectangle<float> (654.0f, 108.0f, 78.0f, 84.0f) : juce::Rectangle<float> (610.0f, 108.0f, 122.0f, 84.0f);
    }
    float driveBoxX (const fd::Params& s) { return driveAfter (s) ? 602.0f : 292.0f; }       // 38 wide

    void stroke (juce::Graphics& g, const juce::Path& p, float w = 0.9f)
    {
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    }
    void line (juce::Graphics& g, float x0, float y0, float x1, float y1)
    {
        juce::Path p;
        p.startNewSubPath (x0, y0);
        p.lineTo (x1, y1);
        stroke (g, p);
    }
    // A horizontal line from the path's end to x1 that hops over the vertical lines at 'hops' (each hop a small arch).
    void hLineTo (juce::Path& p, float y, float x0, float x1, std::initializer_list<float> hops)
    {
        std::vector<float> h (hops);
        const float dir = x1 > x0 ? 1.0f : -1.0f;
        std::sort (h.begin(), h.end(), [dir] (float a, float b) { return dir > 0 ? a < b : a > b; });
        for (float x : h)
        {
            p.lineTo (x - 5.0f * dir, y);
            p.quadraticTo (x, y - 9.0f, x + 5.0f * dir, y);
        }
        p.lineTo (x1, y);
    }
    void arrowUp (juce::Graphics& g, float x, float y)
    {
        juce::Path a;
        a.addTriangle (x, y, x - 3.2f, y + 6.0f, x + 3.2f, y + 6.0f);
        g.setColour (gold());
        g.fillPath (a);
    }
    void arrowRight (juce::Graphics& g, float x, float y)
    {
        juce::Path a;
        a.addTriangle (x, y, x - 6.0f, y - 3.2f, x - 6.0f, y + 3.2f);
        g.setColour (gold());
        g.fillPath (a);
    }
    void arrowLeft (juce::Graphics& g, float x, float y)
    {
        juce::Path a;
        a.addTriangle (x, y, x + 6.0f, y - 3.2f, x + 6.0f, y + 3.2f);
        g.setColour (gold());
        g.fillPath (a);
    }
    // the signal's line, with an arrow at its end
    void flow (juce::Graphics& g, float x0, float x1) { line (g, x0, kLineY, x1, kLineY); arrowRight (g, x1, kLineY); }
    // A lamp whose brightness follows a level: a thin ring when silent.
    void levelLamp (juce::Graphics& g, float x, float y, float level, float r = 2.6f)
    {
        const float d = 20.0f * std::log10 (std::max (1.0e-6f, level));
        if (d < -54.0f) { drawLamp (g, x, y, false, r); return; }
        const float a = juce::jlimit (0.2f, 1.0f, (d + 54.0f) / 54.0f);
        g.setColour (lamp().withAlpha (0.22f * a));
        g.fillEllipse (x - r * 2.2f, y - r * 2.2f, r * 4.4f, r * 4.4f);
        g.setColour (lamp().withAlpha (0.35f + 0.65f * a));
        g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
    }
    void node (juce::Graphics& g, float x, float y, const juce::String& sign, float r = 8.0f)
    {
        g.setColour (panel());
        g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
        g.setColour (gold());
        g.drawEllipse (x - r, y - r, r * 2.0f, r * 2.0f, 0.8f);
        textAt (g, sign, x, y + 3.8f, goldText(), 11.0f, juce::Justification::centred, false, 0.0f);
    }
    // a frame with its title set into the top line
    void frame (juce::Graphics& g, float x, float y, float w, float h, const juce::String& title)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 10.0f, 0.9f);
        const float tw = widthOf (title, capsFont()), tx = x + 18.0f;
        g.setColour (panel());
        g.fillRect (tx - 6.0f, y - 5.0f, tw + 12.0f, 10.0f);
        textIn (g, title, capsFont(), tx, y + 4.0f, goldText(), juce::Justification::centredLeft);
    }
    void note (juce::Graphics& g, const juce::String& s, float x, float y, juce::Justification j = juce::Justification::centredLeft,
               juce::Colour c = muted())
    {
        textAt (g, s, x, y, c, 8.5f, j, false, 0.8f);
    }
    // draws 'what' dimmed or not
    template <class F> void dimmedIf (juce::Graphics& g, bool dimmed, F&& what)
    {
        if (dimmed) g.beginTransparencyLayer (dimAlpha);
        what();
        if (dimmed) g.endTransparencyLayer();
    }
    void modLamp (juce::Graphics& g, float x, float y, float amount, bool used, float r = 2.8f)
    {
        if (! used || amount < 0.02f)
        {
            g.setColour (muted().withMultipliedAlpha (used ? 1.0f : dimAlpha));
            g.drawEllipse (x - r + 0.3f, y - r + 0.3f, 2.0f * r - 0.6f, 2.0f * r - 0.6f, 0.9f);
            return;
        }
        const float a = juce::jlimit (0.0f, 1.0f, amount);
        g.setColour (lamp().withAlpha (0.22f * a));
        g.fillEllipse (x - r * 2.2f, y - r * 2.2f, r * 4.4f, r * 4.4f);
        g.setColour (lamp().withAlpha (0.3f + 0.7f * a));
        g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
    }

    // The Bias knob does nothing while it sets the level of an outside sound that is Off.
    bool biasIdle (const fd::Params& s) { return s.biasSets == fd::BiasOutside && s.outside == fd::OutsideOff; }
    bool lfoUsed (const fd::Params& s) { return s.foldMod == fd::FoldModLfo || s.strikeBy == fd::StrikeLfo || (s.biasMod == fd::BiasModLfo && ! biasIdle (s)); }
    bool followUsed (const fd::Params& s) { return s.foldMod == fd::FoldModFollower || (s.biasMod == fd::BiasModFollower && ! biasIdle (s)); }

    // A control that does nothing at the moment is dimmed (and its arc and label with it).
    bool isDimmed (const juce::String& id, const fd::Params& s)
    {
        using namespace FdParams;
        if (id == drivePlace) return ! s.drive;
        if (id == foldModAmount) return s.foldMod == fd::FoldModOff;
        if (id == bias || id == biasMod) return biasIdle (s);
        if (id == biasModAmount) return biasIdle (s) || s.biasMod == fd::BiasModOff;
        if (id == spacing) return s.burst == 0;
        if (id == threshold) return ! (s.strikeBy == fd::StrikeTrackHits || s.strikeBy == fd::StrikeSideHits || s.strikeBy == fd::StrikeNotesOrHits);
        if (id == velocity) return ! (s.strikeBy == fd::StrikeNotes || s.strikeBy == fd::StrikeNotesOrHits);
        if (id == lfoRate || id == lfoShape || id == lfoSync) return ! lfoUsed (s);
        if (id == followListen || id == followSense || id == followAttack || id == followRelease) return ! followUsed (s);
        return false;
    }
}

// ================================================================================================ the controls

const std::vector<FoldathrooPanel::KnobInfo>& FoldathrooPanel::knobInfo()
{
    using namespace FdParams;
    static const std::vector<KnobInfo> k = {
        { gain,           72.0f, 160.0f, 24.0f, "GAIN",    true,  60.0f, false },
        { level,         806.0f, 112.0f, 17.0f, "LEVEL",   false, 60.0f, false },
        { mix,           896.0f, 112.0f, 17.0f, "MIX",     false, 56.0f, false },
        { foldModAmount, 396.0f, 392.0f, 17.0f, "AMOUNT",  true,  52.0f, false },
        { bias,          506.0f, 346.0f, 27.0f, "BIAS",    true,  60.0f, false },
        { biasModAmount, 590.0f, 446.0f, 12.0f, "",        true,  44.0f, true },
        { strikeDecay,   729.0f, 386.0f, 17.0f, "DECAY",   false, 52.0f, false },
        { strikeOpens,   787.0f, 386.0f, 17.0f, "OPENS",   false, 50.0f, false },
        { threshold,     849.0f, 386.0f, 17.0f, "THRESH",  false, 50.0f, false },
        { spacing,       910.0f, 386.0f, 17.0f, "SPACING", false, 54.0f, false },
        { lfoRate,        80.0f, 560.0f, 22.0f, "RATE",    false, 70.0f, false },
        { followSense,   506.0f, 556.0f, 18.0f, "SENSE",   true,  54.0f, false },
        { followAttack,  572.0f, 556.0f, 18.0f, "ATTACK",  false, 54.0f, false },
        { followRelease, 638.0f, 556.0f, 18.0f, "RELEASE", false, 54.0f, false },
    };
    return k;
}

FoldathrooPanel::FoldathrooPanel (FoldathrooAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    using namespace FdParams;

    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // Header: Zoom
    {
        juce::StringArray zooms;
        for (float z : FoldathrooAudioProcessor::kZooms) zooms.add (juce::String (juce::roundToInt (z * 100.0f)) + "%");
        menus.push_back (std::make_unique<FdMenu> ("", zooms));
        zoomMenu = menus.back().get();
        for (int i = 0; i < zooms.size(); ++i) zoomMenu->addItem ("Zoom " + zooms[i], i + 1);
        zoomMenu->setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
        zoomMenu->setBounds (872, 17, 68, 18);
        zoomMenu->setComponentID ("zoom");
        zoomMenu->onChange = [this]
        {
            const int z = zoomMenu->getSelectedId() - 1;
            if (z >= 0 && onZoomChosen) onZoomChosen (z);
        };
        addAndMakeVisible (*zoomMenu);
    }

    for (const auto& k : knobInfo()) knob (k);
    auto option = [this] (const char* id, const char* label, int x, int y)
    {
        segs (id, { label }, { x, y, (int) FdSegments::naturalWidth (label) + 2, 18 }, Kind::Option);
    };

    // Input, Drive, Output
    menuFor (inSource, inSources(), { 30, 92, 112, 18 });
    option (drive, "DRIVE", 26, 309);
    menuFor (drivePlace, places(), { 28, 358, 84, 18 });
    option (limit, "LIMIT", 776, 175);
    menuFor (quality, qualities(), { 780, 223, 64, 18 }).changeItemText (3, "8x (heavy)");

    // Wavefold
    foldFader = std::make_unique<FdFader> (proc.getValueTreeState(), fold);
    // (JUCE keeps the cap's 6 units away from the ends twice over: 12 at each end makes its middle travel the slot exactly)
    foldFader->setBounds ((int) kFaderX - 12, (int) kFaderTop - 12, 24, (int) (kFaderBottom - kFaderTop) + 24);
    addAndMakeVisible (*foldFader);
    menuFor (shape, shapes(), { 246, 322, 96, 18 });
    menuFor (foldMod, foldMods(), { 246, 390, 96, 18 });

    // Bias
    segs (biasSets, { "OFFSET", "OUTSIDE" }, { 564, 322, 92, 38 }, Kind::Stack);
    menuFor (outside, outsides(), { 566, 384, 98, 18 });
    menuFor (biasMod, biasMods(), { 470, 439, 86, 18 });

    // Strike
    menuFor (strikeBy, { "Notes", "Track hits", "Side hits", "Notes or hits", "LFO" }, { 706, 316, 104, 18 });
    menuFor (burst, bursts(), { 820, 316, 50, 18 });
    {
        auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (strike));
        strikeButton = std::make_unique<FdButton> (*prm);
        strikeButton->setBounds (891, 303, 38, 38);
        strikeButton->setComponentID (strike);
        addAndMakeVisible (*strikeButton);
    }
    option (velocity, "VELOCITY", 706, 441);

    // Modulation
    menuFor (lfoShape, lfoShapes(), { 140, 548, 116, 18 });
    option (lfoSync, "SYNC", 140, 581);
    menuFor (followListen, listens(), { 338, 548, 112, 18 });

    // Presets (Logic's preset menu has the same list)
    {
        juce::StringArray names;
        for (const auto& info : fd::presets::kInfo) names.add (info.name);
        menus.push_back (std::make_unique<FdMenu> ("", names));
        presetMenu = menus.back().get();
        for (int i = 0; i < fd::presets::kNumPresets; ++i) presetMenu->addItem (names[i], i + 1);
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
        presetMenu->setBounds (706, 512, 224, 18);
        presetMenu->setComponentID ("preset");
        presetMenu->onChange = [this]
        {
            const int i = presetMenu->getSelectedId() - 1;
            if (i >= 0) proc.setCurrentProgram (i);
        };
        addAndMakeVisible (*presetMenu);
    }

    timerCallback();
    startTimerHz (30);
}

FoldathrooPanel::~FoldathrooPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void FoldathrooPanel::dim (juce::Component* c, bool dimmed)
{
    if (c == nullptr || c->isEnabled() == ! dimmed) return;
    c->setEnabled (! dimmed);                 // drawn dimmed by the control itself (see Controls.h)
}

FdKnob& FoldathrooPanel::knob (const KnobInfo& k)
{
    knobs.push_back (std::make_unique<FdKnob> (proc.getValueTreeState(), k.id));
    auto& s = *knobs.back();
    const int d = juce::roundToInt (k.r * 2.0f);
    s.setBounds (juce::roundToInt (k.x - k.r), juce::roundToInt (k.y - k.r), d, d);
    s.setComponentID (k.id);
    addAndMakeVisible (s);
    return s;
}

FdSegments& FoldathrooPanel::segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, Kind kind)
{
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (prm != nullptr);
    segments.push_back (std::make_unique<FdSegments> (*prm, std::move (labels), kind));
    auto& s = *segments.back();
    s.setBounds (r);
    s.setComponentID (id);
    addAndMakeVisible (s);
    return s;
}

FdMenu& FoldathrooPanel::menuFor (const char* id, juce::StringArray shortNames, juce::Rectangle<int> r)
{
    menus.push_back (std::make_unique<FdMenu> ("", std::move (shortNames)));
    auto& m = *menus.back();
    m.bind (proc.getValueTreeState(), id);
    m.setBounds (r);
    addAndMakeVisible (m);
    return m;
}

std::vector<FdMenu*> FoldathrooPanel::getMenus()
{
    std::vector<FdMenu*> v;
    for (auto& m : menus) v.push_back (m.get());
    return v;
}

juce::Array<juce::Rectangle<int>> FoldathrooPanel::liveAreas()
{
    juce::Array<juce::Rectangle<int>> a;
    a.add ({ 190, 108, 82, 84 });                // the wave going in
    a.add ({ 420, 84, 170, 150 });               // the fold curve
    a.add ({ 610, 108, 122, 84 });               // the wave coming out
    a.add ({ 632, 206, 104, 38 });               // the Strike lamp and the envelope's read-out
    a.add ({ (int) kInLampX - 8, (int) kLineY - 8, 16, 16 });   // the input lamp
    a.add ({ 900, 176, 32, 16 });                // the output lights
    a.add ({ 58, 504, 16, 16 });                 // the LFO's lamp
    a.add ({ 336, 590, 116, 9 });                // the Follower's meter
    return a;
}

// Where a knob's value is drawn (redrawn only when it changes, or its knob is dimmed).
juce::Rectangle<int> FoldathrooPanel::valueArea (const KnobInfo& k)
{
    if (k.valueRight)
        return juce::Rectangle<float> (k.x + k.r + 5.0f, k.y - 8.0f, k.room + 6.0f, 15.0f).getSmallestIntegerContainer();
    const float y = k.r > 20.0f ? k.y + k.r + 33.0f : k.y + k.r + 27.0f;
    return juce::Rectangle<float> (k.x - k.room * 0.5f - 3.0f, y - 11.0f, k.room + 6.0f, 15.0f).getSmallestIntegerContainer();
}

juce::Rectangle<int> FoldathrooPanel::faderValueArea() { return { (int) kFaderX - 30, (int) kFaderBottom + 25, 60, 16 }; }

juce::Rectangle<int> FoldathrooPanel::presetArea() { return { 702, 538, 234, 60 }; }

juce::String FoldathrooPanel::valueText (const char* idc) const
{
    using namespace FdParams;
    const juce::String id (idc);
    const auto& s = shown;
    if (id == lfoRate) return lfoRateText (s.lfoRate, s.lfoSync);
    if (auto* prm = proc.getValueTreeState().getParameter (id)) return prm->getCurrentValueAsText();
    return {};
}

// What the fixed artwork depends on: which knobs are dimmed, and what is true.
juce::int64 FoldathrooPanel::backdropKey() const
{
    juce::int64 key = 0;
    int bit = 0;
    auto add = [&] (bool b) { key |= (juce::int64) (b ? 1 : 0) << bit++; };
    for (const auto& k : knobInfo()) add (isDimmed (k.id, shown));
    add (shown.drive);
    add (driveAfter (shown));
    add (lfoUsed (shown));
    add (followUsed (shown));
    add (biasIdle (shown));
    return key;
}

void FoldathrooPanel::timerCallback()
{
    shown = proc.readParams();
    const auto& eng = proc.getEngine();
    meterIn = std::max (eng.inPeak(), meterIn * 0.85f);
    for (int s = 0; s < 2; ++s) meterOut[s] = std::max (eng.outPeak (s), meterOut[s] * 0.85f);
    const int sc = eng.strikeCount();
    if (sc != lastStrikes) { lastStrikes = sc; strikeFrames = 4; }
    else if (strikeFrames > 0) --strikeFrames;
    measure();

    const auto key = backdropKey();
    if (key != shownKey)
    {
        shownKey = key;
        backdrop.repaint();
    }

    // Controls that do nothing at the moment are dimmed.
    for (auto* c : getChildren())
    {
        if (c == &backdrop) continue;
        const auto id = c->getComponentID();
        if (id == "zoom" || id == "preset") continue;
        dim (c, isDimmed (id, shown));
    }
    if (strikeButton != nullptr) strikeButton->setLit (strikeFrames > 0);

    // the preset chosen (also from Logic's own preset menu)
    if (presetMenu != nullptr && presetMenu->getSelectedId() != proc.getCurrentProgram() + 1)
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    // Knob values and the preset's lines change only when a control does: redrawn then, not 30 times a second.
    const auto& info = knobInfo();
    if (shownValues.size() != (int) info.size()) { shownValues.clearQuick(); for (size_t i = 0; i < info.size(); ++i) shownValues.add ({}); }
    for (size_t i = 0; i < info.size(); ++i)
    {
        auto* c = findChildById (info[i].id);
        const juce::String t = valueText (info[i].id) + ((c != nullptr && ! c->isEnabled()) ? "|dim" : "");
        if (t != shownValues[(int) i]) { shownValues.set ((int) i, t); repaint (valueArea (info[i])); }
    }
    const auto ft = FdParams::foldText (shown.fold);
    if (ft != shownFader) { shownFader = ft; repaint (faderValueArea()); }
    if (proc.getCurrentProgram() != shownPreset) { shownPreset = proc.getCurrentProgram(); repaint (presetArea()); }

    for (const auto& r : liveAreas()) repaint (r);
}

juce::Component* FoldathrooPanel::findChildById (const char* id) const
{
    for (auto* ch : getChildren()) if (ch->getComponentID() == id) return ch;
    return nullptr;
}

// Reads the last 20 ms (from a rising zero crossing of the input, so the picture stands still) of the sound going in, of
// what the folder is given, and of the sound coming out.
void FoldathrooPanel::measure()
{
    const auto& eng = proc.getEngine();
    const int n = juce::jlimit (256, fd::Engine::kScopeMax / 2, (int) (0.020 * eng.sampleRate())), total = 2 * n;
    for (auto* b : { &bufIn, &bufX, &bufOut }) b->resize ((size_t) total);
    eng.readScope (bufIn.data(), bufX.data(), bufOut.data(), total);
    int start = n;
    for (int i = n; i > 1; --i)
        if (bufIn[(size_t) i] > 0.0f && bufIn[(size_t) i - 1] <= 0.0f) { start = i; break; }
    waveIn.assign (bufIn.begin() + start, bufIn.begin() + start + n);
    waveOut.assign (bufOut.begin() + start, bufOut.begin() + start + n);
    live = Live();
    live.xMin = live.xMax = live.xNow = bufX.back();
    for (int i = n; i < total; ++i) { live.xMin = std::min (live.xMin, bufX[(size_t) i]); live.xMax = std::max (live.xMax, bufX[(size_t) i]); }
    for (float v : waveIn) live.inPeak = std::max (live.inPeak, std::fabs (v));
    for (float v : waveOut) live.outPeak = std::max (live.outPeak, std::fabs (v));
    // the pictures' scales follow the sound slowly; quiet sounds stay small
    scaleIn = std::max ({ 0.1f, live.inPeak, scaleIn * 0.97f });
    scaleOut = std::max ({ (float) fd::kRef, live.outPeak, scaleOut * 0.97f });
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void FoldathrooPanel::paintBackdrop (juce::Graphics& g)
{
    using namespace FdParams;
    const bool after = driveAfter (shown);
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    // Header
    textIn (g, titleText, titleFont(), 480.0f, titleBaseline, goldText(), juce::Justification::centred);
    g.setColour (gold());
    g.fillRect (240.0f, 24.6f, ornamentLeftEnd - 240.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 720.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (238.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (718.2f, 23.2f, 3.6f, 3.6f);
    textAt (g, "PARTICLEDOTS", 22.0f, 29.0f, muted(), 11.0f, juce::Justification::centredLeft, false, 2.5f);
    note (g, "ZOOM", 864.0f, 30.0f, juce::Justification::centredRight);

    // Section frames, each with its title set into the top line
    frame (g, 14.5f, 60.5f, 144, 202, "INPUT");
    frame (g, 172.5f, 60.5f, 574, 202, u8 ("FOLD \xc2\xb7 LIVE"));
    frame (g, 760.5f, 60.5f, 186, 202, "OUTPUT");
    frame (g, 14.5f, kRow2Top, 110, 184, "DRIVE");
    frame (g, 138.5f, kRow2Top, 302, 184, "WAVEFOLD");
    frame (g, 454.5f, kRow2Top, 222, 184, "BIAS");
    frame (g, 690.5f, kRow2Top, 256, 184, "STRIKE");
    frame (g, 14.5f, 490.5f, 662, 168, "MODULATION");
    frame (g, 690.5f, 490.5f, 256, 168, "PRESETS");

    // Knob arcs (7:30 round to 4:30) with a dot at each end (and the centre for the bipolar ones), and their labels;
    // dimmed with their knob
    for (const auto& k : knobInfo())
        dimmedIf (g, isDimmed (k.id, shown), [&]
        {
            juce::Path arc;
            arc.addCentredArc (k.x, k.y, k.r, k.r, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
            g.setColour (gold());
            g.strokePath (arc, juce::PathStrokeType (0.9f));
            const float d = k.r * 0.70710678f;
            g.fillEllipse (k.x - d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
            g.fillEllipse (k.x + d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
            if (k.bipolar) g.fillEllipse (k.x - 1.5f, k.y - k.r - 1.5f, 3.0f, 3.0f);
            if (k.label[0] != 0)
            {
                if (k.r > 20.0f) textAt (g, k.label, k.x, k.y + k.r + 19.0f, text(), 11.0f, juce::Justification::centred, false, 1.4f);
                else             textIn (g, k.label, smallCaps(), k.x, k.y + k.r + 14.0f, text(), juce::Justification::centred);
            }
        });

    // ---- Input
    note (g, "SOURCE", 30.0f, 86.0f);

    // ---- Fold · Live: the signal's way through, left to right
    const auto out = outPic (shown);
    const float box = driveBoxX (shown);
    line (g, kInLampX + 4.0f, kLineY, kInPic.getX(), kLineY);
    arrowRight (g, kInPic.getX(), kLineY);
    if (after) flow (g, kInPic.getRight(), kLevelX - 8.0f);
    else { flow (g, kInPic.getRight(), box); flow (g, box + 38.0f, kLevelX - 8.0f); }
    flow (g, kLevelX + 8.0f, kBiasX - 8.0f);
    flow (g, kBiasX + 8.0f, kCurvePic.getX());
    if (after) { flow (g, kCurvePic.getRight(), box); flow (g, box + 38.0f, out.getX()); }
    else flow (g, kCurvePic.getRight(), out.getX());
    flow (g, out.getRight(), 760.5f);
    g.setColour (gold().withAlpha (0.75f));
    for (const auto& r : { kInPic, kCurvePic, out }) g.drawRoundedRectangle (r, 4.0f, 0.6f);
    note (g, "IN", kInPic.getCentreX(), 102.0f, juce::Justification::centred);
    note (g, "FOLD CURVE", kCurvePic.getCentreX(), 78.0f, juce::Justification::centred);
    note (g, "OUT", out.getCentreX(), 102.0f, juce::Justification::centred);
    {
        const juce::Rectangle<float> r (box, kLineY - 10.0f, 38.0f, 20.0f);
        g.setColour (gold());
        g.drawRoundedRectangle (r, 6.0f, 0.8f);
        textAt (g, "DRIVE", r.getCentreX(), kLineY + 3.2f, shown.drive ? goldText() : muted(), 8.5f, juce::Justification::centred, false, 0.7f);
    }
    node (g, kLevelX, kLineY, u8 ("\xc3\x97"));
    node (g, kBiasX, kLineY, "+");
    node (g, kLevelX, kSumY, "+");

    // the lines up from the second row: Drive to its box; the fader and Strike added together, to the level; Bias
    {
        juce::Path p;
        const float dx = box + 19.0f;
        p.startNewSubPath (kDriveFromX, kRow2Top);
        p.lineTo (kDriveFromX, kDriveLineY);
        if (after)
        {
            hLineTo (p, kDriveLineY, kDriveFromX, dx, { kLevelX, kBiasX });
            p.lineTo (dx, kStrikeLineY + 5.0f);                   // hops over the Strike line
            p.quadraticTo (dx + 9.0f, kStrikeLineY, dx, kStrikeLineY - 5.0f);
        }
        else p.lineTo (dx, kDriveLineY);
        p.lineTo (dx, kLineY + 16.0f);
        p.startNewSubPath (kLevelX, kRow2Top);
        p.lineTo (kLevelX, kSumY + 14.0f);
        p.startNewSubPath (kLevelX, kSumY - 8.0f);
        p.lineTo (kLevelX, kLineY + 14.0f);
        p.startNewSubPath (kStrikeX, kRow2Top);
        p.lineTo (kStrikeX, kStrikeLineY);
        hLineTo (p, kStrikeLineY, kStrikeX, kStrikeUpX, { kBiasX });
        p.lineTo (kStrikeUpX, kSumY);
        p.lineTo (kLevelX + 14.0f, kSumY);
        p.startNewSubPath (kBiasFromX, kRow2Top);
        p.lineTo (kBiasFromX, kBiasLineY);
        p.lineTo (kBiasX, kBiasLineY);
        p.lineTo (kBiasX, kLineY + 14.0f);
        stroke (g, p);
        arrowUp (g, dx, kLineY + 10.0f);
        arrowUp (g, kLevelX, kSumY + 8.0f);
        arrowUp (g, kLevelX, kLineY + 8.0f);
        arrowUp (g, kBiasX, kLineY + 8.0f);
        arrowLeft (g, kLevelX + 8.0f, kSumY);
        if (after) note (g, "DRIVE", dx + 10.0f, 256.0f);
        else       note (g, "DRIVE", dx + 8.0f, 248.0f);
        note (g, "LEVEL", kLevelX - 7.0f, 190.0f, juce::Justification::centredRight);
        note (g, "BIAS", kBiasX + 7.0f, 250.0f);
        note (g, "STRIKE", 470.0f, 256.0f);
    }

    // ---- Output
    note (g, "OUT", 876.0f, 187.5f);
    note (g, "QUALITY", 780.0f, 217.0f);

    // ---- Drive
    dimmedIf (g, ! shown.drive, [&]
    {
        note (g, "PLACE", 28.0f, 352.0f);
        note (g, "SOFT OVERDRIVE", 28.0f, 402.0f);
        note (g, after ? "AFTER THE FOLD" : "BEFORE THE FOLD", 28.0f, 415.0f);
    });

    // ---- Wavefold: the fader's slot and scale
    g.setColour (skirt());
    g.fillRoundedRectangle (kFaderX - 3.0f, kFaderTop, 6.0f, kFaderBottom - kFaderTop, 3.0f);
    g.setColour (gold());
    g.drawRoundedRectangle (kFaderX - 3.0f, kFaderTop, 6.0f, kFaderBottom - kFaderTop, 3.0f, 0.8f);
    for (int i = 0; i < 5; ++i) g.fillRect (kFaderX - 14.0f, kFaderTop + (kFaderBottom - kFaderTop) * (float) i / 4.0f - 0.35f, 6.0f, 0.7f);
    note (g, "100", kFaderX - 18.0f, kFaderTop + 3.0f, juce::Justification::centredRight);
    note (g, "50", kFaderX - 18.0f, (kFaderTop + kFaderBottom) * 0.5f + 3.0f, juce::Justification::centredRight);
    note (g, "OFF", kFaderX - 18.0f, kFaderBottom + 3.0f, juce::Justification::centredRight);
    textAt (g, "FOLD", kFaderX, kFaderBottom + 23.0f, text(), 11.0f, juce::Justification::centred, false, 1.4f);
    note (g, "SHAPE", 246.0f, 316.0f);
    note (g, "FOLD MOD", 246.0f, 384.0f);

    // ---- Bias
    dimmedIf (g, biasIdle (shown), [&]
    {
        textAt (g, u8 ("\xe2\x88\x92"), 480.0f, 381.0f, muted(), 10.0f, juce::Justification::centred, false, 0.0f);
        textAt (g, "+", 532.0f, 381.0f, muted(), 10.0f, juce::Justification::centred, false, 0.0f);
        note (g, "BIAS MOD", 470.0f, 433.0f);
    });
    note (g, "KNOB SETS", 566.0f, 316.0f);
    note (g, "OUTSIDE SOUND", 566.0f, 378.0f);

    // ---- Strike
    note (g, "STRIKE BY", 706.0f, 310.0f);
    note (g, "BURST", 820.0f, 310.0f);
    note (g, "STRIKE", 910.0f, 349.0f, juce::Justification::centred);

    // ---- Modulation and Presets
    dimmedIf (g, ! lfoUsed (shown), [&]
    {
        textIn (g, "LFO", smallCaps(), 30.0f, 516.0f, goldText(), juce::Justification::centredLeft);
        note (g, "SHAPE", 140.0f, 542.0f);
    });
    dimmedIf (g, ! followUsed (shown), [&]
    {
        textIn (g, "FOLLOWER", smallCaps(), 338.0f, 516.0f, goldText(), juce::Justification::centredLeft);
        note (g, "LISTENS TO", 338.0f, 542.0f);
        note (g, "LEVEL NOW", 338.0f, 612.0f);
        g.setColour (gold());
        g.drawRoundedRectangle (338.0f, 592.0f, 112.0f, 5.0f, 2.5f, 0.7f);
    });
    g.setColour (faint());
    g.fillRect (317.7f, 510.0f, 0.6f, 130.0f);
    note (g, "STANDS IN FOR THE WAVEFOLD CV AND BIAS JACKS", 30.0f, 644.0f);
    note (g, u8 ("LEVEL MATCHED \xc2\xb7 NEVER CHANGE QUALITY"), 706.0f, 644.0f);
}

// ------------------------------------------------------------------------------------------------ live drawing

// A wave: one column at a time, its lowest and highest point in the order they come, so nothing is missed.
void FoldathrooPanel::paintWave (juce::Graphics& g, const std::vector<float>& w, juce::Rectangle<float> r, float scale)
{
    if (w.empty()) return;
    r = r.reduced (5.0f, 8.0f);
    const int n = (int) w.size(), cols = std::min (n, (int) (r.getWidth() * 1.5f));
    juce::Path p;
    auto at = [&] (int i) { return juce::Point<float> (r.getX() + r.getWidth() * (float) i / (float) (n - 1),
                                                      r.getCentreY() - 0.5f * r.getHeight() * juce::jlimit (-1.0f, 1.0f, w[(size_t) i] / scale)); };
    p.startNewSubPath (at (0));
    for (int c = 0; c < cols; ++c)
    {
        const int a = (int) ((juce::int64) c * n / cols), b = std::max (a + 1, (int) ((juce::int64) (c + 1) * n / cols));
        int lo = a, hi = a;
        for (int i = a; i < b; ++i) { if (w[(size_t) i] < w[(size_t) lo]) lo = i; if (w[(size_t) i] > w[(size_t) hi]) hi = i; }
        p.lineTo (at (std::min (lo, hi)));
        if (lo != hi) p.lineTo (at (std::max (lo, hi)));
    }
    p.lineTo (at (n - 1));
    g.setColour (text());
    g.strokePath (p, juce::PathStrokeType (1.1f, juce::PathStrokeType::curved));
}

// The fold curve: across, what goes into the folder; up, what comes out. Bright where the sound is now, a lamp at the
// newest sample.
void FoldathrooPanel::paintCurve (juce::Graphics& g)
{
    const auto r = kCurvePic;
    auto sx = [&] (float x) { return r.getCentreX() + juce::jlimit (-kCurveRange, kCurveRange, x) * (r.getWidth() * 0.5f - 7.0f) / kCurveRange; };
    auto sy = [&] (float y) { return r.getCentreY() - y * (r.getHeight() * 0.5f - 20.0f); };
    g.setColour (faint());
    g.fillRect (r.getX() + 6.0f, sy (0.0f) - 0.3f, r.getWidth() - 12.0f, 0.6f);
    g.fillRect (sx (0.0f) - 0.3f, r.getY() + 20.0f, 0.6f, r.getHeight() - 28.0f);
    fd::nl::Fold f;
    f.shape = juce::jlimit (0, fd::nl::kNumShapes - 1, shown.shape);
    auto curve = [&] (float a, float b)
    {
        const int n = juce::jlimit (2, 420, (int) ((b - a) * 20.0f));
        juce::Path p;
        for (int i = 0; i <= n; ++i)
        {
            const float x = a + (b - a) * (float) i / (float) n;
            const juce::Point<float> q (sx (x), sy ((float) f.f ((double) x)));
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        return p;
    };
    g.setColour (text().withAlpha (0.30f));
    g.strokePath (curve (-kCurveRange, kCurveRange), juce::PathStrokeType (0.9f));
    const float a = juce::jlimit (-kCurveRange, kCurveRange, live.xMin), b = juce::jlimit (-kCurveRange, kCurveRange, live.xMax);
    if (b - a > 0.01f)
    {
        g.setColour (text());
        g.strokePath (curve (a, b), juce::PathStrokeType (1.4f));
    }
    const float now = juce::jlimit (-kCurveRange, kCurveRange, live.xNow);
    drawLamp (g, sx (now), sy ((float) f.f ((double) now)), true, 2.8f);
    textAt (g, FdParams::shapes()[f.shape], r.getX() + 8.0f, r.getY() + 13.0f, text(), 10.0f, juce::Justification::centredLeft, false, 0.5f);
    textAt (g, juce::String (juce::roundToInt (100.0f * proc.getEngine().foldNow())) + "%", r.getRight() - 8.0f, r.getY() + 13.0f, muted(), 10.0f,
            juce::Justification::centredRight, false, 0.5f);
}

void FoldathrooPanel::paintOverChildren (juce::Graphics& g)
{
    const auto& eng = proc.getEngine();
    paintWave (g, waveIn, kInPic, scaleIn);
    paintCurve (g);
    paintWave (g, waveOut, outPic (shown), scaleOut);
    drawLamp (g, 640.0f, 216.0f, strikeFrames > 0, 2.8f);
    note (g, "STRIKE", 649.0f, 219.0f);
    note (g, "ENVELOPE " + juce::String (juce::roundToInt (100.0f * eng.strikeNow())) + "%", 640.0f, 238.0f);

    // Values under (or beside) the knobs, dimmed with their knob
    for (const auto& k : knobInfo())
    {
        const auto* c = findChildById (k.id);
        const bool dimmed = c != nullptr && ! c->isEnabled();
        const juce::String t = valueText (k.id);
        if (t.isEmpty() || k.room <= 0.0f) continue;
        const auto col = muted().withMultipliedAlpha (dimmed ? dimAlpha : 1.0f);
        if (k.valueRight)       textAt (g, t, k.x + k.r + 8.0f, k.y + 4.0f, col, 9.5f, juce::Justification::centredLeft, false, 0.4f);
        else if (k.r > 20.0f)   textAt (g, t, k.x, k.y + k.r + 33.0f, col, 10.0f, juce::Justification::centred, false, 0.6f);
        else                    textAt (g, t, k.x, k.y + k.r + 27.0f, col, 9.5f, juce::Justification::centred, false, 0.4f);
    }
    textAt (g, FdParams::foldText (shown.fold), kFaderX, kFaderBottom + 37.0f, muted(), 10.0f, juce::Justification::centred, false, 0.6f);

    // the input's lamp (after Gain), the output lights
    levelLamp (g, kInLampX, kLineY, meterIn);
    levelLamp (g, 908.0f, 184.0f, meterOut[0], 2.8f);
    levelLamp (g, 924.0f, 184.0f, meterOut[1], 2.8f);

    // Modulation: the LFO's lamp (its brightness follows it), the Follower's meter; dimmed while nothing uses them
    modLamp (g, 66.0f, 512.6f, 0.5f + 0.5f * eng.lfoNow(), lfoUsed (shown));
    if (followUsed (shown))
    {
        g.setColour (text().withAlpha (0.85f));
        g.fillRoundedRectangle (339.5f, 593.4f, 109.0f * juce::jlimit (0.0f, 1.0f, eng.followNow()), 2.2f, 1.1f);
    }

    // Presets: lines about the one chosen
    {
        const auto& info = fd::presets::kInfo[juce::jlimit (0, fd::presets::kNumPresets - 1, proc.getCurrentProgram())];
        const char* lines[3] = { info.line1, info.line2, info.line3 };
        for (int i = 0; i < 3; ++i)
            textAt (g, u8 (lines[i]), 706.0f, 552.0f + 15.0f * (float) i, muted(), 10.0f, juce::Justification::centredLeft, false, 0.4f);
    }
}

// ================================================================================================ editor

FoldathrooAudioProcessorEditor::FoldathrooAudioProcessorEditor (FoldathrooAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void FoldathrooAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = FoldathrooAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void FoldathrooAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (window());
}

void FoldathrooAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) panelW;
    panel.setTransform (juce::AffineTransform::scale (s));
}

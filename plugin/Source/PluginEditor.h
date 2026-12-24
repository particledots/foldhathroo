// The foldathroo panel. Laid out at 960 x 672 units like the approved draft 1 (2026-12-24, the gold "sections" look of
// Anamnesis 0.3.1) and scaled to the window by the Zoom menu (75% to 200%, proportions locked, saved with the project).
//
// Drawing is split in two so the panel stays light to draw (as in Resona 0-47):
//   - the fixed artwork (frames, titles, labels, knob arcs, the fader's slot, the flow lines) is a child component drawn
//     once into a stored picture; it is drawn again only when the window opens, the zoom changes, or a switch changes
//     what is true (where Drive sits) or what is dimmed;
//   - 30 times a second only the live areas are redrawn: the wave going in, the fold curve with the signal on it, the wave
//     coming out, the Strike lamp, the input lamp, the output lights, the LFO's lamp and the Follower's meter;
//   - a knob's value text only when it changes. Nothing is drawn while the window is closed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

class FoldathrooPanel : public juce::Component, private juce::Timer
{
public:
    explicit FoldathrooPanel (FoldathrooAudioProcessor&);
    ~FoldathrooPanel() override;

    void paintOverChildren (juce::Graphics&) override;

    std::function<void (int)> onZoomChosen;
    FdMenu& getZoomMenu() { return *zoomMenu; }
    FdButton& getStrikeButton() { return *strikeButton; }
    // For the check program: the fixed artwork layer, the areas redrawn 30 times a second (panel units), the menus,
    // the knobs and their value texts' room.
    juce::Component& getBackdrop() { return backdrop; }
    static juce::Array<juce::Rectangle<int>> liveAreas();
    std::vector<FdMenu*> getMenus();
    // A knob: where it sits, its arc's radius, its label, whether it is bipolar (a dot at the top), the room for its value
    // and where the value goes (below it, or to its right).
    struct KnobInfo { const char* id; float x, y, r; const char* label; bool bipolar; float room; bool valueRight; };
    static const std::vector<KnobInfo>& knobInfo();
    static juce::Rectangle<int> valueArea (const KnobInfo&);   // where its value is drawn
    static juce::Rectangle<int> faderValueArea();
    static juce::Rectangle<int> presetArea();
    // The live pictures, as last measured (for the check): how far the signal swings over the fold curve (in folds), and
    // the peaks of the waves drawn.
    struct Live { float xMin = 0.0f, xMax = 0.0f, xNow = 0.0f, inPeak = 0.0f, outPeak = 0.0f; };
    const Live& getLive() const { return live; }
    void refresh() { timerCallback(); }

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (FoldathrooPanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        FoldathrooPanel& owner;
    };

    void timerCallback() override;
    FdKnob& knob (const KnobInfo&);
    FdSegments& segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, FdSegments::Kind kind);
    FdMenu& menuFor (const char* id, juce::StringArray shortNames, juce::Rectangle<int> r);
    void paintBackdrop (juce::Graphics&);
    void measure();                                             // reads the engine's last sound for the live pictures
    void paintWave (juce::Graphics&, const std::vector<float>&, juce::Rectangle<float>, float scale);
    void paintCurve (juce::Graphics&);
    void dim (juce::Component*, bool dimmed);
    juce::Component* findChildById (const char* id) const;
    juce::String valueText (const char* id) const;
    juce::int64 backdropKey() const;

    FoldathrooAudioProcessor& proc;
    FdLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<FdKnob>> knobs;
    std::vector<std::unique_ptr<FdSegments>> segments;
    std::vector<std::unique_ptr<FdMenu>> menus;
    std::unique_ptr<FdFader> foldFader;
    std::unique_ptr<FdButton> strikeButton;
    FdMenu* zoomMenu = nullptr;
    FdMenu* presetMenu = nullptr;

    // the live state shown (updated 30 times a second)
    fd::Params shown;
    juce::int64 shownKey = -1;
    float meterIn = 0.0f, meterOut[2] = {};
    int lastStrikes = 0, strikeFrames = 0;
    std::vector<float> bufIn, bufX, bufOut, waveIn, waveOut;
    Live live;
    float scaleIn = 0.1f, scaleOut = 0.4f;
    juce::StringArray shownValues;          // each knob's value text as last drawn (+ whether dimmed)
    juce::String shownFader;
    int shownPreset = -1;
};

class FoldathrooAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit FoldathrooAudioProcessorEditor (FoldathrooAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    FoldathrooPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);

private:
    FoldathrooAudioProcessor& proc;
    FoldathrooPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FoldathrooAudioProcessorEditor)
};

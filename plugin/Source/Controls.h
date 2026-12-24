// The panel's own controls: knobs, the fader, switches (pill rows, lamp rows, stacked lamps, option lamps), menus, and the
// look of menus and pop-ups. From Resona 0-47 0.2.0, renamed for foldathroo; added: the Stack switch (one lamp per choice,
// one under the other: what the Bias knob sets).

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include "Style.h"

class FdLookAndFeel : public juce::LookAndFeel_V4
{
public:
    FdLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return FdStyle::font (11.0f, false, 1.0f); }
    juce::Font getPopupMenuFont() override { return FdStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return FdStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return FdStyle::font (11.0f, false, 1.0f); }
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 6; }
};

// A knob bound to one parameter: a black skirt with a cream cap and a dark pointer line. Its gold range arc is part of
// the panel's fixed artwork. The bounds are the arc's square (2 x its radius), so the whole ring can be grabbed.
// A control that does nothing at the moment is disabled and drawn dimmed (inside its own bounds, which keeps the panel
// light to draw; a component-wide alpha would make JUCE paint it through a full-size layer).
class FdKnob : public juce::Slider
{
public:
    FdKnob (juce::AudioProcessorValueTreeState&, const char* paramId);
    void paint (juce::Graphics& g) override
    {
        if (isEnabled()) { juce::Slider::paint (g); return; }
        g.beginTransparencyLayer (FdStyle::dimAlpha);
        juce::Slider::paint (g);
        g.endTransparencyLayer();
    }
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// The Fold fader: a vertical slider bound to one parameter, drawn as the module's fader cap (cream, a dark line across).
// Its slot and scale are part of the panel's fixed artwork. The travel runs 12 units inside the bounds at each end.
class FdFader : public juce::Slider
{
public:
    FdFader (juce::AudioProcessorValueTreeState&, const char* paramId);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// The round Strike button: pressing it sets its (automatable) parameter on, letting go sets it off; the engine strikes on
// the rising edge. Its lamp lights while held, and while the Strike envelope is up (setLit, from the panel's timer).
class FdButton : public juce::Component
{
public:
    explicit FdButton (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void setLit (bool l) { if (l != lit) { lit = l; repaint(); } }
    bool isLit() const { return lit || held; }
    void press();                                     // what a click does (down, then up)

private:
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment attachment;
    bool lit = false, held = false;
};

// A switch bound to one parameter, drawn in one of four ways:
//   Pill:   a row of choices in a gold pill ; the chosen one is lit by a blue lamp.
//   Option: one on/off lamp with its label (Drive, Velocity, Sync, Limit).
//   Stack:  one lamp with its label per choice, one under the other (the Bias knob sets Offset / Outside).
//   Lamps:  a row of lamps without labels, one per choice; the chosen one is lit.
class FdSegments : public juce::Component
{
public:
    enum class Kind { Pill, Option, Stack, Lamps };
    FdSegments (juce::RangedAudioParameter&, juce::StringArray labels, Kind kind);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int selectedIndex() const { return selected; }
    const juce::StringArray& getLabels() const { return labels; }
    bool isToggle() const { return kind == Kind::Option; }
    void press();                                     // what a click on an Option does

    // The width this switch needs for its label (Option), in panel units.
    static float naturalWidth (const juce::String& label);

private:
    void paintSwitch (juce::Graphics&);
    juce::RangedAudioParameter& param;
    juce::StringArray labels;
    Kind kind;
    int selected = 0;
    juce::ParameterAttachment attachment;
};

// A small menu in a gold pill: an optional prefix ("SNAP") and the chosen entry's short name, with a chevron. Its pop-up
// lists the full names. Bound to a parameter, or free (Zoom; the Preset menu).
class FdMenu : public juce::ComboBox
{
public:
    FdMenu (juce::String prefix, juce::StringArray shortNames, bool compact = false);
    void paint (juce::Graphics& g) override
    {
        if (isEnabled()) { juce::ComboBox::paint (g); return; }
        g.beginTransparencyLayer (FdStyle::dimAlpha);
        juce::ComboBox::paint (g);
        g.endTransparencyLayer();
    }
    void bind (juce::AudioProcessorValueTreeState&, const char* paramId);
    // Entries that arrive in a later milestone: listed in the pop-up, greyed (they can still come from automation or a
    // saved project, and then do nothing until that milestone).
    void markLater (std::initializer_list<int> indices);
    bool isLater (int index) const { return later.contains (index); }
    juce::String shownText() const;                   // what the pill shows now
    juce::String shownTextFor (int index) const;      // .. for an entry (the check measures them all)
    int numEntries() const { return shortNames.size(); }
    float textRoom() const { return (float) getWidth() - (compact ? 19.0f : 25.0f); }   // the room for the text inside
    juce::Font menuFont() const { return compact ? FdStyle::font (8.5f, false, 0.4f) : FdStyle::font (10.0f, false, 0.5f); }
    bool isCompact() const { return compact; }

private:
    juce::String prefix;
    bool compact = false;
    juce::StringArray shortNames;
    juce::Array<int> later;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

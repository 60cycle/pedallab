// What every lab's editor is: the top bar (TopBar.h: A/B, presets, the settings gear, whose callout
// (Settings.h) opens the lab's Guts window and About), and under it a rendered top-down photo of its pedal (Art.h), at
// any size. The background holds everything static; each moving part (a knob, toggle, footswitch
// or rocker) is a patch showing the frame for its control's state, with the control over it
// drawing nothing (Controls.h). Over the photo, drawn with vectors in layout units (Screen.h): the
// display, which the lab paints (the model, for a moment the control being turned, the meters).
// In blind mode a veil hides the pedal (BlindTest.h). Once a lab is used regularly, a card asks
// for a coffee as its window opens (SupportAsk.h). In a lab with an expression pedal, a new
// instance's window first asks whether there is one, from the gear (PedalQuestion.h). DRIVE is
// matched to the player's guitar from the gear or from the display's IN (DriveMatchPanel.h), and
// follows SOURCE when the player switches it (DriveMatch.h). Where the art is not installed, or
// another version's, a notice takes the pedal's place (ArtNotice.h).
//
// The MODEL knob, the display's model menu, the bar, the settings, About and the Guts window are
// here. A lab's editor adds its controls in its constructor, then calls start().
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <span>
#include <vector>

#include "About.h"
#include "Art.h"
#include "ArtNotice.h"
#include "BlindTest.h"
#include "CircuitLab.h"
#include "Controls.h"
#include "DriveMatchPanel.h"
#include "Look.h"
#include "PedalQuestion.h"
#include "Settings.h"
#include "SupportAsk.h"
#include "Toast.h"
#include "Tooltips.h"
#include "TopBar.h"
#include "UpdateCheck.h"

namespace ui {

// A rendered knob on a parameter, as a lab lists them (PedalEditor::addKnobs).
struct KnobArt {
    const char* layer;
    const char* param;
    const char* label;  // as printed on the pedal
    const char* tooltip;
    int drag = 180;  // pixels of drag for its whole range
};

class PedalEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    ~PedalEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    // The gear's callout and the About panel, as the gear opens them, and the lab's Guts panel,
    // put in a window from the settings (public for editorshot).
    std::unique_ptr<SettingsCallout> createSettings();
    std::unique_ptr<AboutPanel> createAbout();
    // The first-open pedal question, as the gear opens it (public for editorshot).
    std::unique_ptr<PedalQuestion> createPedalQuestion();
    // Matching DRIVE to the guitar, as the gear's row and IN open it (public for editorshot).
    std::unique_ptr<DriveMatchPanel> createDriveMatch();
    virtual std::unique_ptr<juce::Component> createGuts() = 0;
    // The support card over the pedal, as `sessions` in (SupportAsk.h); closeSupport() takes it
    // away unanswered (public for editorshot).
    void askForSupport(int sessions);
    void closeSupport();
    // The model menu, as the model knob and the display open it; in `parent` if given, as
    // editorshot does to take a picture of it (public for editorshot).
    void showModelMenu(juce::Component* parent = nullptr);

protected:
    // The lab's models, in menu order, are the MODEL knob's positions.
    explicit PedalEditor(CircuitLab& p);
    // Once the lab's controls are added: sizes the editor and starts updating it.
    void start();

    // ---- what the lab provides

    // The display, over glass() in layout units: its glass, what it shows, its reflection
    // (FuzzLab's, PhaseLab's and CompLab's: paintDisplayFrame).
    virtual void paintDisplay(juce::Graphics& g) = 0;
    // The lab's own setup, on top of the gear's callout at its own height (WahLab's expression
    // pedal); none by default.
    virtual std::unique_ptr<juce::Component> createSettingsTop() { return nullptr; }
    // A control the user moved: the display shows something for it for a moment (showValue).
    // By default its label and the parameter's value with its unit; for SOURCE, its short name.
    virtual void controlMoved(const juce::String& label, juce::RangedAudioParameter& param);
    // Print over the art, in layout units, that changes with the model (PhaseLab's Mode names).
    virtual void paintOverArt(juce::Graphics&) {}
    virtual bool controlAvailable(const juce::String&) const { return true; }
    // A knob may have several complete sweeps in its layer, one per look ("variants" in the manifest).
    virtual int knobVariant(const juce::String&) const { return 0; }
    virtual void modelChanged() {}  // the model changed, here or because the host restored a project
    virtual void update() {}        // each frame: repaint what changed
    virtual void layOut() {}        // the lab's own controls' bounds

    // ---- building blocks

    // A moving part of the art: the frame frameNow(frames) picks. A control over it, if any,
    // covers `hit` (art pixels).
    struct Patch {
        Layer layer;
        std::function<int(int frames)> frameNow;
        juce::Component* control = nullptr;
        juce::Rectangle<int> hit;
        juce::String paramId;
        juce::Image tape;
        Fitted tapeShown;  // on screen
        int bare = -1;   // the frame without the control, to tape over; -1: its own frame
        int shown = -1;  // on screen now
        void cover(juce::Component& c, juce::Rectangle<int> area) {
            control = &c;
            hit = area;
        }
    };
    Patch& addPatch(const char* layerId, std::function<int(int frames)> frameNow);

    void addKnobs(std::span<const KnobArt> knobs);
    // The rocker or treadle on a parameter, over the part `hit` gives of its patch (art pixels):
    // drag up for the toe, or scroll. Its art stands where `position` says, 0 heel .. 1 toe: the
    // parameter, or what moves it (WahLab's auto-wah).
    HiddenSlider& addTreadle(const char* layerId, const char* paramId, const juce::String& tooltip,
                             std::function<float()> position,
                             std::function<juce::Rectangle<int>(juce::Rectangle<int> patch)> hit);
    // A slider on a parameter over a row of the display (setUpDisplaySlider), hidden until the lab
    // shows it and lays it out; a double-click returns it to the parameter's default. The display
    // repaints as it moves.
    HiddenSlider& addDisplaySlider(const char* paramId, const juce::String& tooltip);
    void addToggle(const char* layerId, const char* paramId, const juce::String& label,
                   const juce::String& tooltip);
    // A footswitch on a bool parameter: latching, or `momentary`, on while it is held down (the
    // display then shows `label` alone as it goes down).
    void addSwitch(const char* layerId, const char* paramId, const juce::String& label,
                   const juce::String& tooltip, bool momentary = false);

    // A lamp of the art (Lamp), as bright as `level` says (0..1) at each frame.
    void addLamp(const char* layerId, std::function<float()> level);

    void openGuts();
    void setSettingsTip(const juce::String& tip) { bar.settingsTip = tip; }  // the gear's
    void setGutsTip(const juce::String& tip) { gutsTip = tip; }  // what the Guts panel is for
    void setAboutLine(const juce::String& line) { aboutLine = line; }  // what the lab is, in About
    // The first-open pedal question's words (PedalQuestion.h): what the pedal would move.
    void setPedalQuestion(const juce::String& body) { pedalBody = body; }
    // Shows a control's name and value on the display for a moment.
    void showValue(const juce::String& label, const juce::String& value);
    // Show an available knob by the name the model gives it.
    void showKnob(const char* name, juce::RangedAudioParameter& param);
    static juce::String withUnit(juce::RangedAudioParameter& param);  // its value as the display shows it
    // What the display shows has to repaint it when it changes, nothing else does: all of it, or only
    // the row that moves by itself (a meter, the sweep; in layout units), with its text's glow.
    void repaintDisplay();
    void repaintRow(juce::Rectangle<float> row);
    // The display's top row, in layout units: the control being turned and its value (showValue),
    // or else the model's name, BYPASS while the pedal is off (`on` false), and ▾, the display
    // being the model menu, lit while `hover`.
    void paintTitle(juce::Graphics& g, juce::Rectangle<float> row, float nameHeight, bool on, bool hover,
                    juce::Colour amber, juce::Colour dim) const;

    // The display as every lab but WahLab shows it, in layout units: the title row, a row of the
    // lab's own if it has one (`middle`), the input and output meters.
    struct DisplayRows {
        juce::Rectangle<float> top, middle, in, out;
    };
    DisplayRows displayRows(bool withMiddle) const;
    // Its sizes: the model's name, the meters' segments and their names.
    struct DisplayStyle {
        float nameHeight;
        int meterSegments;
        float meterText;
    };
    // Paints the lab's own row, in the display's colours (lit and dim).
    using MiddleRow = std::function<void(juce::Rectangle<float> row, juce::Colour amber, juce::Colour dim)>;
    // That display over glass(): the glass (lit while the mouse is over it), the rows, `middle`
    // painting its own if given, the reflection.
    void paintDisplayFrame(juce::Graphics& g, const DisplayStyle& style, const MiddleRow& middle);
    // The IN and the OUT meter in `row` (layout units), as paintMeter; every lab's display paints
    // both, and as they move only their rows are repainted. A click on IN opens the DRIVE match: its
    // name is lit while the mouse is over it or the match is open.
    void paintInMeter(juce::Graphics& g, juce::Rectangle<float> row, juce::Colour amber, juce::Colour dim,
                      int segments = 12, float textHeight = 20.0f);
    void paintOutMeter(juce::Graphics& g, juce::Rectangle<float> row, juce::Colour amber, juce::Colour dim,
                       int segments = 12, float textHeight = 20.0f);
    // The glass lit: the mouse over the display, or the DRIVE match open from it.
    bool displayLit() const;
    // The title's ▾ lit (paintTitle's `hover`): the mouse over the display, not over IN.
    bool menuLit() const { return display.isMouseOver(true) && !inLit; }

    int barHeight() const { return TopBar::kHeight; }  // over the art
    juce::AffineTransform artTransform() const;        // art pixels -> editor: fitted under the bar
    juce::Rectangle<int> toScreen(juce::Rectangle<int> art) const;     // art pixels -> editor
    juce::Rectangle<int> toScreen(juce::Rectangle<float> layout) const;  // layout units -> editor
    juce::Rectangle<float> glass() const;  // the display, in layout units
    float glassCorner() const { return corner; }  // its corner radius, in layout units
    float artScale() const { return scale; }      // art pixels per layout unit
    juce::Image& background() { return backgroundImage; }

    // What the display shows: the footswitch (BYPASS while off), a control being turned
    // (showValue), and the levels (dBFS, falling slowly).
    bool pedalOn() const { return shownOn; }
    bool showingValue() const { return valueUntil != 0; }
    const juce::String& valueLabel() const { return shownLabel; }
    const juce::String& valueText() const { return shownText; }
    float meterInDb() const { return meterIn; }
    float meterOutDb() const { return meterOut; }

    CircuitLab& lab;
    HiddenSlider modelKnob;
    ClickArea display;  // opens the model menu

private:
    Look look;  // the design system's, for all JUCE draws in the editor
    // The window's shape when its corner is dragged: the art's aspect under the bar's fixed height.
    struct Shape : juce::ComponentBoundsConstrainer {
        double artAspect = 1.0;
        int heightFor(int width) const { return juce::roundToInt(width / artAspect) + TopBar::kHeight; }
        void checkBounds(juce::Rectangle<int>& bounds, const juce::Rectangle<int>& previous,
                         const juce::Rectangle<int>& limits, bool top, bool left, bool bottom, bool right) override;
    } shape;
    void timerCallback() override;
    void parentHierarchyChanged() override;  // on screen: a session, maybe the support card
    void paintArt(juce::Graphics& g);
    Layer layerOf(const char* id) const;
    void addKnob(const KnobArt& k);
    void showSettings();
    void showAbout();
    void showBelowGear(std::unique_ptr<juce::Component> content);  // a callout from the gear, under it
    void showMatch(bool fromDisplay);  // the DRIVE match, from the gear or under the display's IN
    bool overIn() const;               // the mouse over the display's IN meter
    void displayHover();               // the mouse moved over the display: IN lit or not
    void askAboutPedal();  // the first-open pedal question, unless the project has an answer
    void blindChanged();  // the veil shows while the test is on
    int modelIndex() const { return lab.modelIndex(); }  // in modelNames

    juce::var layers;  // the art's manifest: where every patch is
    juce::File artFolder;  // the art's files
    std::unique_ptr<ArtNotice> artNotice;  // over the pedal's place if there are none that fit
    juce::Image backgroundImage;
    Fitted backgroundShown;  // on screen
    // Where the art's pixels are on the screen, in its own from the editor's top left: what every
    // picture shown is fitted to. pixelScale: the screen's pixels per pixel of the editor.
    juce::AffineTransform shownAt;
    float pixelScale = 1.0f;
    juce::Point<int> artSize;
    double heightMm = 0.0;  // the art's real height, from the manifest; 0 in older art
    float scale = 1.0f;
    juce::Rectangle<int> displayArt;
    float corner = 0.0f;
    juce::StringArray modelNames;
    std::vector<std::unique_ptr<Patch>> patches;  // in drawing order
    struct LitLamp {
        Lamp lamp;
        std::function<float()> level;
        float shown = 0.0f;  // on screen now
    };
    std::vector<LitLamp> lamps;  // over the patches
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;
    std::unique_ptr<juce::DocumentWindow> gutsWindow;
    juce::Component::SafePointer<juce::CallOutBox> gearCallout;  // Settings or About, while open
    juce::uint32 gearClosedAt = 0;  // when it closed: a click on the gear closing it opens nothing
    juce::Component::SafePointer<juce::CallOutBox> inCallout;  // the DRIVE match, open from IN
    juce::uint32 inClosedAt = 0;  // as gearClosedAt, for the display
    juce::Rectangle<float> inRow, outRow;  // the meters as last painted, in layout units
    bool inLit = false;            // its name lit: the mouse over it
    int shownSource = 0;           // SOURCE, before the player switches it
    juce::String gutsTip, aboutLine, pedalBody;
    juce::SharedResourcePointer<UpdateCheck> updates;  // its thread lives while the editor does
    BlindTest blindTest;
    TopBar bar{lab, blindTest};
    BlindVeil veil{blindTest, lab};
    Toast toast;
    std::unique_ptr<SupportCard> supportCard;
    bool counted = false;  // this window's session, once it is on screen
    Tooltips tooltips{this};

    int shownModel = -1;
    bool shownOn = true;
    float meterIn = -100.0f, meterOut = -100.0f;
    juce::String shownLabel, shownText;
    juce::uint32 valueUntil = 0;
};

}  // namespace ui

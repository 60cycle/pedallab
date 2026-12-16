#include "PluginEditor.h"

#include <BinaryData.h>

#include <cmath>

#include "WahGutsPanel.h"
#include "ExpressionSettings.h"

namespace {
struct KnobArt {
    const char* layer;
    const char* param;
    const char* label;
    int drag;  // pixels of drag for the whole range
    const char* tooltip;
};

// Every rendered knob on a parameter.
const KnobArt kKnobs[] = {
    {"knob_input", params::id::drive, "DRIVE", 180,
     "Drive: how hard the signal hits the wah's transistor. 0 dB is clean (full scale = 1 V, a hot single coil); "
     "turning up adds the circuit's own grit. Loudness is compensated, but heavy drive compresses."},
    {"knob_response", params::id::response, "RESPONSE", 120,
     "Pedal response: how the sweep follows the pedal. ORIG: the circuit's own pot taper, like the real pedal. "
     "EVEN: the peak moves evenly in pitch over the whole travel. LIN: the pot turns evenly. HEEL / TOE: more of the "
     "sweep near that end."},
    {"knob_q", params::id::q, "Q", 180,
     "Resonance: how sharp and vocal the peak is. Centre is the circuit as built; left is smoother, right is "
     "sharper and more nasal."},
    {"knob_range", params::id::range, "RANGE", 180,
     "Moves the whole sweep down or up, in semitones (a different inductor). Centre is the circuit as built."},
    {"knob_output", params::id::output, "LEVEL", 180, "Output level."},
    {"knob_boost", params::id::boostDb, "BOOST", 180, "How much the BOOST footswitch adds: a clean gain after the wah."},
    {"knob_sens", params::id::sens, "SENS", 180,
     "Envelope sensitivity: how little playing it takes to open the wah. Higher reacts to quieter playing."},
    {"knob_depth", params::id::depth, "DEPTH", 180,
     "How far the auto-wah moves the pedal. Right (UP): from the heel toward the toe as you play harder, or as "
     "the LFO rises. Left (DN): from the toe toward the heel. Centre: no movement."},
    {"knob_attack", params::id::attack, "ATTACK", 180, "How fast the envelope opens the wah when you pick."},
    {"knob_release", params::id::release, "RELEASE", 180, "How fast the envelope lets the wah fall back."},
    {"knob_rate", params::id::rate, "RATE", 180, "LFO speed."},
};

juce::StringArray wahNames() {
    juce::StringArray names;
    for (const auto* m : wah::models::all()) names.add(juce::String::fromUTF8(m->name));
    return names;
}

// Prints the wordmark into the background once, at art resolution, between the two switch patches.
void printWordmark(juce::Image& background, float artScale) {
    auto logo = juce::Drawable::createFromImageData(BinaryData::wahlab_svg, BinaryData::wahlab_svgSize);
    if (logo == nullptr) return;
    const int pad = juce::roundToInt(3.0f * artScale);
    const auto mark = (juce::Rectangle<float>{786, 1327, 355, 52} * artScale).toNearestInt();
    const auto bounds = mark.expanded(pad);
    juce::Image ink(juce::Image::ARGB, bounds.getWidth(), bounds.getHeight(), true);
    {
        juce::Graphics g(ink);
        logo->drawWithin(g, ink.getBounds().reduced(pad).toFloat(), juce::RectanglePlacement::centred, 0.91f);
    }
    juce::ImageConvolutionKernel blur(2 * pad + 1);
    blur.createGaussianBlur(0.9f * artScale);
    blur.applyToImage(ink, ink.createCopy(), ink.getBounds());
    juce::Graphics(background).drawImageAt(ink, bounds.getX(), bounds.getY());
}
}  // namespace

WahLabEditor::WahLabEditor(WahLabProcessor& p) : PedalEditor(p, wahNames()), processor(p) {
    printWordmark(background(), artScale());
    modelKnob.setTooltip("Which wah circuit to simulate. Turn it, or click it or the display for the list.");
    display.setTooltip("Click to choose the wah circuit.");
    setSettingsTip("Settings: the expression pedal, quality, the Guts and About");
    setGutsTip("For dialing a model in by ear: its pedal travel and part values, in a window of its own.");
    setAboutLine("Six classic wahs, each rebuilt from its real circuit.");

    auto& rocker = addPatch("pedal", [this](int frames) { return ui::frameFor(processor.getEffectivePedal(), frames); });
    rocker.cover(pedal, rocker.layer.rect.reduced(rocker.layer.rect.getWidth() / 10, 0));
    pedal.setSliderStyle(juce::Slider::LinearVertical);
    pedal.setMouseDragSensitivity(260);
    pedal.setTooltip("Drag up for toe, down for heel, or scroll. Any MIDI expression pedal works too (gear, top "
                     "right). With AUTO on, the auto-wah moves it.");
    pedalAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, params::id::pedal, pedal);
    ui::setUpArtSlider(pedal);
    addAndMakeVisible(pedal);

    for (const auto& k : kKnobs) addKnob(k.layer, k.param, k.label, k.tooltip, k.drag);
    addToggle("toggle_source", params::id::source, "SOURCE",
              "Source: BUF = buffered or line level, SC = vintage single coil, HB = vintage humbucker. The wah's input "
              "reacts to the guitar's pickups. Drag or click.");
    addToggle("toggle_auto", params::id::autoMode, "AUTO",
              "Auto-wah: OFF = the pedal; ENV = your playing dynamics move the wah (SENS, ATTACK, RELEASE); LFO = it "
              "moves by itself (RATE). DEPTH sets how far, and which way. Drag or click.");
    addSwitch("footswitch_wah", params::id::wahOn, "WAH", "Wah on / off. Off is a clean bypass.");
    addSwitch("footswitch_boost", params::id::boost, "BOOST", "Boost on / off: adds the BOOST knob's gain after the wah.");

    // a model's extra knob: a row on the display, there only for that model
    ui::setUpDisplaySlider(extraKnob);
    extraKnob.setTooltip("Contour: the peak of the Contour mode, clockwise higher (about 470 Hz to "
                         "3.3 kHz). Drag, or scroll. Double-click to reset.");
    extraKnobAtt =
        std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, params::id::contour, extraKnob);
    extraKnob.setDoubleClickReturnValue(true, 0.5);
    extraKnob.onValueChange = [this] { repaintDisplay(); };
    addChildComponent(extraKnob);  // above the display
    start();
}

int WahLabEditor::modelIndex() const { return wah::models::indexOf(processor.model()); }

void WahLabEditor::chooseModel(int index) {
    const auto all = wah::models::all();
    if (index >= 0 && index < (int)all.size()) processor.setModel(*all[(size_t)index]);
}

std::unique_ptr<juce::Component> WahLabEditor::createSettingsTop() {
    return std::make_unique<ui::ExpressionSettings>(*processor.pedal(), processor.apvts, "Expression pedal");
}

std::unique_ptr<juce::Component> WahLabEditor::createGuts() { return std::make_unique<ui::WahGutsPanel>(processor); }

void WahLabEditor::modelChanged() { extraKnob.setVisible(processor.model().knobName != nullptr); }

void WahLabEditor::update() {
    const double peak = processor.displayPeakHz();
    if (std::abs(peak - shownPeak) > 0.5) {
        shownPeak = peak;
        repaintDisplay();
    }
    if (const bool on = processor.isWahOn(); on != shownWahOn) {
        shownWahOn = on;
        repaintDisplay();
    }
}

void WahLabEditor::layOut() {
    extraKnob.setBounds(toScreen(ui::displayRows(glass(), true).extra.expanded(0.0f, 4.0f)));
}

ui::DisplayState WahLabEditor::displayState() {
    ui::DisplayState s;
    s.model = &processor.tunedModel();
    s.hover = display.isMouseOver(true);
    s.showingValue = showingValue();
    s.valueLabel = valueLabel();
    s.valueText = valueText();
    s.peakHz = shownPeak;
    s.wahOn = shownWahOn;
    s.rangeShift = processor.rangeShift();
    s.meterInDb = meterInDb();
    s.meterOutDb = meterOutDb();
    s.extraKnob = (float)extraKnob.valueToProportionOfLength(extraKnob.getValue());
    s.extraKnobActive = extraKnob.isMouseOverOrDragging();
    return s;
}

void WahLabEditor::paintDisplay(juce::Graphics& g) { ui::paintDisplay(g, glass(), glassCorner(), displayState()); }

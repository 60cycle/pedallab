#include "PluginEditor.h"

#include <BinaryData.h>

#include <cmath>

#include "ExpressionSettings.h"
#include "Theme.h"
#include "WahGutsPanel.h"

namespace {
// Every rendered knob on a parameter.
const ui::KnobArt kKnobs[] = {
    {"knob_input", params::id::drive, "DRIVE",
     "Drive: how hard the signal hits the wah's transistor. 0 dB is clean (full scale = 1 V, a hot single coil); "
     "turning up adds the circuit's own grit. Loudness is compensated, but heavy drive compresses."},
    {"knob_response", params::id::response, "RESPONSE",
     "Pedal response: how the sweep follows the pedal. ORIG: the circuit's own pot taper, like the real pedal. "
     "EVEN: the peak moves evenly in pitch over the whole travel. LIN: the pot turns evenly. HEEL / TOE: more of the "
     "sweep near that end.",
     120},
    {"knob_q", params::id::q, "Q",
     "Resonance: how sharp and vocal the peak is. Centre is the circuit as built; left is smoother, right is "
     "sharper and more nasal."},
    {"knob_range", params::id::range, "RANGE",
     "Moves the whole sweep down or up, in semitones (a different inductor). Centre is the circuit as built."},
    {"knob_output", params::id::output, "LEVEL", "Output level."},
    {"knob_boost", params::id::boostDb, "BOOST", "How much the BOOST footswitch adds: a clean gain after the wah."},
    {"knob_sens", params::id::sens, "SENS",
     "Envelope sensitivity: how little playing it takes to open the wah. Higher reacts to quieter playing."},
    {"knob_depth", params::id::depth, "DEPTH",
     "How far the auto-wah moves the pedal. Right (UP): from the heel toward the toe as you play harder, or as "
     "the LFO rises. Left (DN): from the toe toward the heel. Centre: no movement."},
    {"knob_attack", params::id::attack, "ATTACK", "How fast the envelope opens the wah when you pick."},
    {"knob_release", params::id::release, "RELEASE", "How fast the envelope lets the wah fall back."},
    {"knob_rate", params::id::rate, "RATE", "LFO speed."},
};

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

WahLabEditor::WahLabEditor(WahLabProcessor& p)
    : PedalEditor(p), processor(p), autoMode(p.apvts.getRawParameterValue(params::id::autoMode)) {
    printWordmark(background(), artScale());
    modelKnob.setTooltip("Which wah circuit to simulate. Turn it, or click it or the display for the list.");
    display.setTooltip("Click to choose the wah circuit.");
    setSettingsTip("Settings: the expression pedal, quality, the Guts and About");
    setPedalQuestion("Move your expression pedal: it rocks the wah, heel to toe, as on the real one.");
    setGutsTip("For dialing a model in by ear: its pedal travel and part values, in a window of its own.");
    setAboutLine("Six classic wahs, each rebuilt from its real circuit.");

    addTreadle("pedal", params::id::pedal,
               "Drag up for toe, down for heel, or scroll. Any MIDI expression pedal works too (gear, top right). "
               "With AUTO on, the auto-wah moves it.",
               [this] { return processor.getEffectivePedal(); },  // the auto-wah moves the art too
               [](juce::Rectangle<int> r) { return r.reduced(r.getWidth() / 10, 0); });
    addKnobs(kKnobs);
    addToggle("toggle_source", params::id::source, "SOURCE",
              "Source: BUF = buffered or line level, SC = vintage single coil, HB = vintage humbucker. The wah's input "
              "reacts to the guitar's pickups. Drag or click.");
    addToggle("toggle_auto", params::id::autoMode, "AUTO",
              "Auto-wah: OFF = the pedal; ENV = your playing dynamics move the wah (SENS, ATTACK, RELEASE); LFO = it "
              "moves by itself (RATE). DEPTH sets how far, and which way. Drag or click.");
    addSwitch("footswitch_wah", params::id::wahOn, "WAH", "Wah on / off. Off is a clean bypass.");
    addSwitch("footswitch_boost", params::id::boost, "BOOST", "Boost on / off: adds the BOOST knob's gain after the wah.");

    // a model's extra knob: a row on the display, there only for that model
    extraKnob = &addDisplaySlider(params::id::contour, "Contour: the peak of the Contour mode, clockwise higher "
                                                       "(about 470 Hz to 3.3 kHz).");
    start();
}

std::unique_ptr<juce::Component> WahLabEditor::createSettingsTop() {
    return std::make_unique<ui::ExpressionSettings>(*processor.pedal(), processor.apvts, "Expression pedal");
}

std::unique_ptr<juce::Component> WahLabEditor::createGuts() { return std::make_unique<ui::WahGutsPanel>(processor); }

// The AUTO knobs its mode leaves idle are taped over, as the other labs tape a model's missing
// knobs: OFF uses none of them, ENV all but RATE, LFO only DEPTH and RATE.
bool WahLabEditor::controlAvailable(const juce::String& id) const {
    namespace p = params::id;
    const int mode = (int)autoMode->load();
    if (id == p::sens || id == p::attack || id == p::release) return mode == 1;
    if (id == p::rate) return mode == 2;
    if (id == p::depth) return mode != 0;
    return true;
}

void WahLabEditor::modelChanged() { extraKnob->setVisible(processor.model().knobName != nullptr); }

void WahLabEditor::update() {
    const auto& m = processor.tunedModel();  // with the Guts panel's travel
    const double range = processor.rangeShift();  // moves the whole sweep
    const ui::PeakRow now{m.peakHzAt(m.pedalToPot(0.0)) * range, m.peakHzAt(m.pedalToPot(1.0)) * range,
                          processor.displayPeakHz()};
    const auto moved = [](double a, double b) { return std::abs(a - b) > 0.5; };
    if (moved(now.heel, shownPeak.heel) || moved(now.toe, shownPeak.toe) || moved(now.peak, shownPeak.peak)) {
        shownPeak = now;
        repaintRow(ui::wahDisplayRows(glass(), m.knobName != nullptr).mid);
    }
}

void WahLabEditor::layOut() {
    extraKnob->setBounds(toScreen(ui::wahDisplayRows(glass(), true).extra.expanded(0.0f, 4.0f)));
}

// The screen above the rocker (Overlays.h).
void WahLabEditor::paintDisplay(juce::Graphics& g) {
    const auto glassArea = glass();
    const auto amber = ui::kAmber.brighter(0.15f);
    const auto dim = amber.withAlpha(0.8f);
    ui::paintGlass(g, glassArea, glassCorner(), amber, displayLit());

    const auto& m = processor.model();
    const bool withExtra = m.knobName != nullptr;
    const auto rows = ui::wahDisplayRows(glassArea, withExtra);
    paintTitle(g, rows.top, 26.0f, true, menuLit(), amber, dim);  // BYPASS shows in the peak's row
    ui::paintPeakRow(g, rows.mid, shownPeak, pedalOn(), amber, dim);
    auto meters = rows.meters;
    paintInMeter(g, meters.removeFromLeft(meters.getWidth() * 0.5f).withTrimmedRight(8.0f), amber, dim);
    paintOutMeter(g, meters.withTrimmedLeft(8.0f), amber, dim);
    if (withExtra)
        ui::paintSlider(g, rows.extra, 124.0f, juce::String::fromUTF8(m.knobName),
                        (float)extraKnob->valueToProportionOfLength(extraKnob->getValue()),
                        extraKnob->isMouseOverOrDragging(), amber, dim);
    ui::paintReflection(g, glassArea, glassCorner());
}

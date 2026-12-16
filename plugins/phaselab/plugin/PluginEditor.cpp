#include "PluginEditor.h"

#include "ExpressionSettings.h"
#include "PartsPanel.h"
#include "Screen.h"
#include "Theme.h"

namespace {
struct KnobArt {
    const char* layer;
    const char* param;
    const char* label;  // as printed on the pedal
    const char* tooltip;
};

// Every rendered knob on a parameter. The pedal's own knobs are printed by role (params::knobIds);
// the display names them as the model does.
const KnobArt kKnobs[] = {
    {"knob_input", params::id::drive, "DRIVE",
     "Drive: the level into the pedal. 0 dB takes full scale as 1 V, a hot single coil; turn it up for hotter "
     "pickups or a boost in front."},
    {"knob_speed", params::id::speed, "SPEED", "The pedal's speed: how fast it sweeps."},
    {"knob_depth", params::id::depth, "DEPTH", "The pedal's depth: how far it sweeps, on models that have it."},
    {"knob_output", params::id::output, "LEVEL", "Output level, after the pedal."},
};

// Where the Mode switch's names are printed: right of its LEDs, in layout units (the 3840-wide
// release art's pixels / 1.62), on the LEDs' centres, as high as the SOURCE names.
constexpr float kModeNameX = 1388.0f, kModeNameW = 120.0f;
constexpr float kModeNameY[] = {441.5f, 525.0f};
constexpr float kPrintHeight = 28.0f;
const juce::Colour kPrint{0xffd5d3d1};  // the pedal's printing

juce::String rateText(float hz) {
    if (hz <= 0.0f) return juce::String::fromUTF8("–");
    return juce::String(hz, hz < 10.0f ? 2 : 1) + " Hz";
}
}  // namespace

PhaseLabEditor::PhaseLabEditor(PhaseLabProcessor& p)
    : PedalEditor(p, p.modelNames()), proc(p), phaseOn(p.apvts.getRawParameterValue(params::id::phaseOn)),
      speed(p.apvts.getRawParameterValue(params::id::speed)) {
    modelKnob.setTooltip("Which phaser circuit to simulate. Turn it, or click it or the display for the list.");
    display.setTooltip("Click to choose the phaser circuit.");
    setSettingsTip("Settings: the speed pedal, quality, the Guts (the circuit's parts) and About");
    setGutsTip("For dialing a model in by ear: its part values and the bias they give, in a window of its own.");
    setAboutLine("Classic phasers, a Uni-Vibe and a tremolo, each rebuilt from its real circuit.");

    // The treadle, not the lead or the floor round it: its patch holds those too.
    auto& treadle = addPatch("pedal", [this](int frames) { return ui::frameFor(speed->load(), frames); });
    const auto r = treadle.layer.rect;
    treadle.cover(pedal, r.withTrimmedLeft(r.getWidth() / 4).withTrimmedRight(r.getWidth() / 4)
                             .withTrimmedTop(r.getHeight() / 7).withTrimmedBottom(r.getHeight() / 11));
    pedal.setSliderStyle(juce::Slider::LinearVertical);
    pedal.setMouseDragSensitivity(260);
    pedal.setTooltip("The speed pedal: it is the SPEED knob, slow at the heel, full at the toe. Drag up for toe, "
                     "down for heel, or scroll. Any MIDI expression pedal works too (gear, top right).");
    pedalAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, params::id::speed, pedal);
    ui::setUpArtSlider(pedal);
    addAndMakeVisible(pedal);

    for (const auto& k : kKnobs) addKnob(k.layer, k.param, k.label, k.tooltip);
    addToggle("toggle_source", params::id::source, "SOURCE",
              "Source: what feeds the pedal. BUF = a buffered or line-level signal, SC = a vintage single coil, "
              "HB = a vintage humbucker. Drag or click.");
    addToggle("toggle_mode", params::id::mode, "MODE",
              "Mode: the model's switch, named beside it (the Phase 90's Script and Block). Drag or click.");
    addSwitch("footswitch_phase", params::id::phaseOn, "PHASE", "Phase on / off. Off is a clean bypass.");
    start();
}

std::unique_ptr<juce::Component> PhaseLabEditor::createGuts() { return createGutsPanel(proc); }

std::unique_ptr<juce::Component> PhaseLabEditor::createSettingsTop() {
    return std::make_unique<ui::ExpressionSettings>(*proc.pedal(), proc.apvts, "Speed pedal");
}

// The Guts panel: the current model's part values, and the DC bias they give.
std::unique_ptr<juce::Component> PhaseLabEditor::createGutsPanel(PhaseLabProcessor& p) {
    return std::make_unique<ui::PartsPanel>(
        p.tweaks(), "PhaseLab Guts",
        "Part values rebuild the circuit when the slider stops (a short click). The trimmer sets where the "
        "sweep sits: the JFETs' gate bias against their pinch-off, or the lamp's idle current; on the Small "
        "Stone, R18 sets where the sweep turns over; on the Tremulator, the trimmer sets how bright its LED "
        "gets. Bias: the DC voltages at the operating point (a JFET's "
        "gate at the middle of its swing). Copy, and paste the values back to have them put in the model.",
        "Bias", [&p] { return p.biasText(); });
}

juce::String PhaseLabEditor::modeName(int position) const {
    const auto& m = proc.model();
    if (m.hasModes()) return juce::String::fromUTF8(m.modes[(size_t)position]).toUpperCase();
    return position == 0 ? "UP" : "DOWN";
}

// The pedal's own knobs and switch by the model's names; the source by short names.
void PhaseLabEditor::controlMoved(const juce::String& label, juce::RangedAudioParameter& param) {
    const int position = juce::roundToInt(param.convertFrom0to1(param.getValue()));
    if (param.paramID == params::id::source) showValue(label, params::sourceName(position));
    else if (param.paramID == params::id::mode) {
        if (proc.model().hasModes()) showValue(label, modeName(juce::jlimit(0, 1, position)));
    } else if (const auto* knob = proc.knobFor(param.paramID)) showKnob(knob->name, param);
    else showValue(label, withUnit(param));
}

bool PhaseLabEditor::controlAvailable(const juce::String& id) const {
    if (id == params::id::mode) return proc.model().hasModes();
    return proc.knobAvailable(id);
}

void PhaseLabEditor::modelChanged() { repaint(); }  // the Mode names too

void PhaseLabEditor::update() {
    const auto& sweep = proc.sweep();
    const float at = sweep.position();
    const auto rate = rateText(sweep.hz());
    if (std::abs(at - shownSweep) > 0.004f || rate != shownRate) {
        shownSweep = at;
        shownRate = rate;
        repaintDisplay();
    }
    if (const bool on = params::isOn(phaseOn); on != shownOn) {
        shownOn = on;
        repaintDisplay();
    }
}

// The Mode switch's names, printed beside its LEDs like the SOURCE names.
void PhaseLabEditor::paintOverArt(juce::Graphics& g) {
    if (!proc.model().hasModes()) return;
    g.setColour(kPrint);
    g.setFont(juce::FontOptions(kPrintHeight, juce::Font::bold).withKerningFactor(0.04f));
    for (int i = 0; i < 2; ++i)
        g.drawText(modeName(i), juce::Rectangle<float>(kModeNameX, kModeNameY[i] - kPrintHeight / 2.0f, kModeNameW,
                                                       kPrintHeight),
                   juce::Justification::centredLeft);
}

PhaseLabEditor::DisplayRows PhaseLabEditor::displayRows() const {
    DisplayRows rows;
    auto r = glass().reduced(24.0f);
    const float h = r.getHeight();
    rows.top = r.removeFromTop(h * 0.3f);
    r.removeFromTop(h * 0.05f);
    const float gap = h * 0.03f;
    const float row = (r.getHeight() - gap * 2.0f) / 3.0f;
    rows.sweep = r.removeFromTop(row);
    r.removeFromTop(gap);
    rows.in = r.removeFromTop(row);
    r.removeFromTop(gap);
    rows.out = r;
    return rows;
}

// The display: the model (click for the list), or for a moment the control being turned and its
// value; the sweep, where it is and its rate; the input and output level meters.
void PhaseLabEditor::paintDisplay(juce::Graphics& g) {
    const auto glassArea = glass();
    const auto amber = ui::kAmber.brighter(0.15f);
    const auto dim = amber.withAlpha(0.8f);
    const bool hover = display.isMouseOver(true);
    ui::paintGlass(g, glassArea, glassCorner(), amber, hover);

    const auto rows = displayRows();
    paintTitle(g, rows.top, 38.0f, shownOn, hover, amber, dim);
    const auto& sweep = proc.sweep();
    ui::paintSweep(g, rows.sweep, 84.0f, "SWEEP", sweep.position(), rateText(sweep.hz()), amber, dim);
    ui::paintMeter(g, rows.in, "IN", meterInDb(), amber, dim, 12, 25.0f);
    ui::paintMeter(g, rows.out, "OUT", meterOutDb(), amber, dim, 12, 25.0f);
    ui::paintReflection(g, glassArea, glassCorner());
}

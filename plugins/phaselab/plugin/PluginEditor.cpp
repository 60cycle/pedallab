#include "PluginEditor.h"

#include <algorithm>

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

const char* const kSourceNames[] = {"BUFFERED", "SINGLE COIL", "HUMBUCKER"};  // the Source choices, short

// Where the Mode switch's names are printed: right of its LEDs, in layout units (the 3840-wide
// release art's pixels / 1.62), on the LEDs' centres, as high as the SOURCE names.
constexpr float kModeNameX = 1388.0f, kModeNameW = 120.0f;
constexpr float kModeNameY[] = {441.5f, 525.0f};
constexpr float kPrintHeight = 28.0f;
const juce::Colour kPrint{0xffd5d3d1};  // the pedal's printing

juce::StringArray phaserNames() {
    juce::StringArray names;
    for (const auto* m : phase::models::all()) names.add(juce::String::fromUTF8(m->name));
    return names;
}

// A parameter's value as the display shows it, with its unit.
juce::String displayText(juce::RangedAudioParameter& prm) {
    const auto unit = prm.getLabel();
    return prm.getCurrentValueAsText() + (unit.isEmpty() ? "" : " " + unit);
}

juce::String rateText(float hz) {
    if (hz <= 0.0f) return juce::String::fromUTF8("–");
    return juce::String(hz, hz < 10.0f ? 2 : 1) + " Hz";
}
}  // namespace

PhaseLabEditor::PhaseLabEditor(PhaseLabProcessor& p)
    : PedalEditor(p, phaserNames()), proc(p), phaseOn(p.apvts.getRawParameterValue(params::id::phaseOn)) {
    modelKnob.setTooltip("Which phaser circuit to simulate. Turn it, or click it or the display for the list.");
    display.setTooltip("Click to choose the phaser circuit.");
    gear.setTooltip("Quality, and the Guts: the circuit's parts");

    for (const auto& k : kKnobs) addKnob(k.layer, k.param, k.label, k.tooltip);
    addToggle("toggle_source", params::id::source, "SOURCE",
              "Source: what feeds the pedal. BUF = a buffered or line-level signal, SC = a vintage single coil, "
              "HB = a vintage humbucker. Drag or click.");
    addToggle("toggle_mode", params::id::mode, "MODE",
              "Mode: the model's switch, named beside it (the Phase 90's Script and Block). Drag or click.");
    addSwitch("footswitch_phase", params::id::phaseOn, "PHASE", "Phase on / off. Off is a clean bypass.");
    start();
}

int PhaseLabEditor::modelIndex() const { return phase::models::indexOf(proc.model()); }

void PhaseLabEditor::chooseModel(int index) {
    const auto all = phase::models::all();
    if (index >= 0 && index < (int)all.size()) proc.setModel(*all[(size_t)index]);
}

std::unique_ptr<juce::Component> PhaseLabEditor::createSettings() {
    auto panel = createSettingsCallout(proc);
    panel->settings.onGuts = [this] { openGuts(); };
    return panel;
}

std::unique_ptr<ui::SettingsCallout> PhaseLabEditor::createSettingsCallout(PhaseLabProcessor& p) {
    return std::make_unique<ui::SettingsCallout>(
        p.apvts, params::id::quality, p.cpuMeter(),
        "For dialing a model in by ear: its part values and the bias they give, in a window of its own.");
}

std::unique_ptr<juce::Component> PhaseLabEditor::createGuts() { return createGutsPanel(proc); }

// The Guts panel: the current model's part values, and the DC bias they give.
std::unique_ptr<juce::Component> PhaseLabEditor::createGutsPanel(PhaseLabProcessor& p) {
    return std::make_unique<ui::PartsPanel>(
        p.tweaks(), "PhaseLab Guts",
        "Part values rebuild the circuit when the slider stops (a short click). The trimmer sets where the "
        "sweep sits: the JFETs' gate bias against their pinch-off, or the lamp's idle current; on the Small "
        "Stone, R18 sets where the sweep turns over; on the Tremulator, the trimmer sets how bright its LED "
        "gets. Bias: the DC voltages at the operating point (a JFET's "
        "gate at the middle of its swing). Copy, and paste the values back to have them put in the model.",
        [&p] { return p.biasText(); }, [&p] { return "  " + p.biasText() + "\n"; });
}

juce::String PhaseLabEditor::modeName(int position) const {
    const auto& m = proc.model();
    if (m.hasModes()) return juce::String::fromUTF8(m.modes[(size_t)position]).toUpperCase();
    return position == 0 ? "UP" : "DOWN";
}

// The pedal's own knobs and switch by the model's names; the source by short names.
void PhaseLabEditor::controlMoved(const juce::String& label, juce::RangedAudioParameter& param) {
    const auto position = [&param] { return juce::roundToInt(param.convertFrom0to1(param.getValue())); };
    if (param.paramID == params::id::source) {
        showValue(label, kSourceNames[juce::jlimit(0, 2, position())]);
        return;
    }
    if (param.paramID == params::id::mode) {
        showValue(label, proc.model().hasModes() ? modeName(juce::jlimit(0, 1, position())) : "NO EFFECT");
        return;
    }
    const auto& ids = params::knobIds;
    const int role = (int)(std::find(ids.begin(), ids.end(), param.paramID.toStdString()) - ids.begin());
    const auto& m = proc.model();
    if (role == (int)ids.size()) showValue(label, displayText(param));  // not the pedal's
    else if (!m.hasKnob(role)) showValue(label, "NO EFFECT");          // a knob this model doesn't have
    else showValue(juce::String(m.knobs[(size_t)role].name).toUpperCase(), displayText(param));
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
    auto top = rows.top;
    if (showingValue()) {
        ui::glowText(g, valueLabel(), top.removeFromLeft(top.getWidth() * 0.42f), 24.0f, false,
                     juce::Justification::centredLeft, dim);
        ui::glowText(g, valueText(), top, 32.0f, true, juce::Justification::centredRight, amber);
    } else {
        juce::Path arrow;  // ▾: the display is a menu
        const auto ab = top.removeFromRight(20.0f).withSizeKeepingCentre(14.0f, 9.0f);
        arrow.addTriangle(ab.getX(), ab.getY(), ab.getRight(), ab.getY(), ab.getCentreX(), ab.getBottom());
        g.setColour(hover ? amber : dim);
        g.fillPath(arrow);
        top.removeFromRight(8.0f);
        if (!shownOn)
            ui::glowText(g, "BYPASS", top.removeFromRight(92.0f), 22.0f, true, juce::Justification::centredRight, dim);
        ui::glowText(g, juce::String::fromUTF8(proc.model().name).toUpperCase(), top, 38.0f, false,
                     juce::Justification::centredLeft, shownOn ? amber : dim);
    }
    const auto& sweep = proc.sweep();
    ui::paintSweep(g, rows.sweep, 84.0f, "SWEEP", sweep.position(), rateText(sweep.hz()), amber, dim);
    ui::paintMeter(g, rows.in, "IN", meterInDb(), amber, dim, 12, 25.0f);
    ui::paintMeter(g, rows.out, "OUT", meterOutDb(), amber, dim, 12, 25.0f);
    ui::paintReflection(g, glassArea, glassCorner());
}

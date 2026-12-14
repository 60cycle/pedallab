#include "PluginEditor.h"

#include <algorithm>

#include "PartsPanel.h"
#include "QualitySettings.h"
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
// the display names them as the model does. A model's third knob, Tone, is on the display.
const KnobArt kKnobs[] = {
    {"knob_input", params::id::drive, "DRIVE",
     "Drive: the level into the pedal. 0 dB takes full scale as 1 V, a hot single coil; turn it up for hotter "
     "pickups or a boost in front."},
    {"knob_guitarvol", params::id::guitarVolume, "GUITAR",
     "Your guitar's volume knob, in front of the pedal: turn it down to clean the fuzz up. With SOURCE on BUF there "
     "is no guitar in front, so it does nothing."},
    {"knob_volume", params::id::volume, "VOLUME", "The pedal's volume."},
    {"knob_fuzz", params::id::fuzz, "FUZZ", "The pedal's fuzz: how much gain."},
    {"knob_output", params::id::output, "LEVEL", "Output level, after the pedal."},
};

const char* const kSourceNames[] = {"BUFFERED", "SINGLE COIL", "HUMBUCKER"};  // the Source choices, short

juce::StringArray fuzzNames() {
    juce::StringArray names;
    for (const auto* m : fuzz::models::all()) names.add(juce::String::fromUTF8(m->name));
    return names;
}

// A parameter's value as the display shows it, with its unit.
juce::String displayText(juce::RangedAudioParameter& prm) {
    const auto unit = prm.getLabel();
    return prm.getCurrentValueAsText() + (unit.isEmpty() ? "" : " " + unit);
}
}  // namespace

FuzzLabEditor::FuzzLabEditor(FuzzLabProcessor& p)
    : PedalEditor(p, fuzzNames()), proc(p), fuzzOn(p.apvts.getRawParameterValue(params::id::fuzzOn)) {
    modelKnob.setTooltip("Which fuzz circuit to simulate. Turn it, or click it or the display for the list.");
    display.setTooltip("Click to choose the fuzz circuit.");
    gear.setTooltip("Quality, and the Guts: the circuit's parts");

    for (const auto& k : kKnobs) addKnob(k.layer, k.param, k.label, k.tooltip);
    addToggle("toggle_source", params::id::source, "SOURCE",
              "Source: what feeds the pedal. BUF = a buffered or line-level signal, SC = a vintage single coil, "
              "HB = a vintage humbucker. A fuzz reacts strongly to the pickups and the guitar's volume knob. Drag "
              "or click.");
    addSwitch("footswitch_fuzz", params::id::fuzzOn, "FUZZ", "Fuzz on / off. Off is a clean bypass.");

    ui::setUpDisplaySlider(tone);
    tone.setTooltip("The pedal's tone. Drag, or scroll. Double-click to reset.");
    toneAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, params::id::tone,
                                                                                            tone);
    auto* toneParam = p.apvts.getParameter(params::id::tone);
    tone.setDoubleClickReturnValue(true, toneParam->convertFrom0to1(toneParam->getDefaultValue()));
    tone.onDragStart = tone.onDragEnd = [this] { repaintDisplay(); };
    addChildComponent(tone);  // over the display; shown for models with a Tone
    start();
}

int FuzzLabEditor::modelIndex() const { return fuzz::models::indexOf(proc.model()); }

void FuzzLabEditor::chooseModel(int index) {
    const auto all = fuzz::models::all();
    if (index >= 0 && index < (int)all.size()) proc.setModel(*all[(size_t)index]);
}

std::unique_ptr<juce::Component> FuzzLabEditor::createSettings() {
    auto panel = createSettingsCallout(proc);
    panel->settings.onGuts = [this] { openGuts(); };
    return panel;
}

std::unique_ptr<ui::SettingsCallout> FuzzLabEditor::createSettingsCallout(FuzzLabProcessor& p) {
    return std::make_unique<ui::SettingsCallout>(
        p.apvts, params::id::quality, p.cpuMeter(),
        "For dialing a model in by ear: its part values and the bias they give, in a window of its own.");
}

std::unique_ptr<juce::Component> FuzzLabEditor::createGuts() { return createGutsPanel(proc); }

// The Guts panel: the current model's part values, and the DC bias they give, what a builder
// measures to set a pedal up.
std::unique_ptr<juce::Component> FuzzLabEditor::createGutsPanel(FuzzLabProcessor& p) {
    auto& dev = p.dev();
    return std::make_unique<ui::PartsPanel>(
        dev.tweaks, "FuzzLab Guts",
        "Part values rebuild the circuit when the slider stops (a short click). Leakage is Icbo, the "
        "collector-base leakage with the emitter open; a base-open tester reads about (gain + 1) times "
        "that. Bias: the DC voltages at the operating point. Copy, and paste the values back to have "
        "them put in the model.",
        [&dev] { return dev.biasText(); },
        [&dev] {
            juce::String s;
            if (!dev.biasValid()) return s;
            s << "  bias:";
            for (const auto& b : dev.bias())
                if (b.name != nullptr) s << "  " << b.name << " " << juce::String(b.volts, 2) << " V";
            return s + "\n";
        });
}

// The pedal's own knobs by the model's names; the source by short names.
void FuzzLabEditor::controlMoved(const juce::String& label, juce::RangedAudioParameter& param) {
    if (param.paramID == params::id::source) {
        showValue(label, kSourceNames[juce::jlimit(0, 2, juce::roundToInt(param.convertFrom0to1(param.getValue())))]);
        return;
    }
    const auto& ids = params::knobIds;
    const int role = (int)(std::find(ids.begin(), ids.end(), param.paramID.toStdString()) - ids.begin());
    const auto& m = proc.model();
    if (role == (int)ids.size()) showValue(label, displayText(param));  // not the pedal's
    else if (role >= m.numKnobs()) showValue(label, "NO EFFECT");      // a knob this model doesn't have
    else showValue(juce::String(m.knobs[(size_t)role].name).toUpperCase(), displayText(param));
}

void FuzzLabEditor::modelChanged() { tone.setVisible(hasTone()); }

void FuzzLabEditor::update() {
    if (hasTone() && !juce::exactlyEqual(tone.getValue(), shownTone)) {  // turned here, or by automation
        shownTone = tone.getValue();
        repaintDisplay();
    }
    if (const bool on = params::isOn(fuzzOn); on != shownOn) {
        shownOn = on;
        repaintDisplay();
    }
}

void FuzzLabEditor::layOut() { tone.setBounds(toScreen(displayRows().tone)); }

FuzzLabEditor::DisplayRows FuzzLabEditor::displayRows() const {
    DisplayRows rows;
    auto r = glass().reduced(24.0f);
    const float h = r.getHeight();
    rows.top = r.removeFromTop(h * (hasTone() ? 0.3f : 0.32f));
    r.removeFromTop(h * 0.05f);
    const float gap = h * 0.03f;
    const int n = hasTone() ? 3 : 2;
    const float row = (r.getHeight() - gap * (float)(n - 1)) / (float)n;
    if (hasTone()) {
        rows.tone = r.removeFromTop(row);
        r.removeFromTop(gap);
    }
    rows.in = r.removeFromTop(row);
    r.removeFromTop(gap);
    rows.out = r;
    return rows;
}

// The display: the model (click for the list), or for a moment the control being turned and its
// value; the model's Tone, if it has one; the input and output level meters.
void FuzzLabEditor::paintDisplay(juce::Graphics& g) {
    const auto glassArea = glass();
    const auto amber = ui::kAmber.brighter(0.15f);
    const auto dim = amber.withAlpha(0.8f);
    const bool hover = display.isMouseOver(true) && !tone.isMouseOverOrDragging();
    ui::paintGlass(g, glassArea, glassCorner(), amber, display.isMouseOver(true));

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
        ui::glowText(g, juce::String::fromUTF8(proc.model().name).toUpperCase(), top, 44.0f, false,
                     juce::Justification::centredLeft, shownOn ? amber : dim);
    }
    if (hasTone()) {
        ui::paintSlider(g, rows.tone, 70.0f, juce::String(proc.model().knobs[2].name).toUpperCase(),
                        (float)tone.valueToProportionOfLength(tone.getValue()), tone.isMouseOverOrDragging(), amber, dim);
    }
    ui::paintMeter(g, rows.in, "IN", meterInDb(), amber, dim, 24, 28.0f);
    ui::paintMeter(g, rows.out, "OUT", meterOutDb(), amber, dim, 24, 28.0f);
    ui::paintReflection(g, glassArea, glassCorner());
}

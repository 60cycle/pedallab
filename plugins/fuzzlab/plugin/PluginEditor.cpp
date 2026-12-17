#include "PluginEditor.h"

#include "ExpressionSettings.h"
#include "PartsPanel.h"
#include "Screen.h"
#include "Theme.h"

namespace {
// Every rendered knob on a parameter. The pedal's own knobs are printed by role (params::knobIds);
// the display names them as the model does. A model's third knob, Tone, is on the display.
const ui::KnobArt kKnobs[] = {
    {"knob_input", params::id::drive, "DRIVE",
     "Drive: the level into the pedal. 0 dB takes full scale as 1 V, a hot single coil; turn it up for hotter "
     "pickups or a boost in front."},
    {"knob_guitarvol", params::id::guitarVolume, "GUITAR",
     "Your guitar's volume knob, in front of the pedal: turn it down to clean the fuzz up. A MIDI volume "
     "pedal turns it too (gear, top right)."},
    {"knob_volume", params::id::volume, "VOLUME", "The pedal's volume."},
    {"knob_fuzz", params::id::fuzz, "FUZZ", "The pedal's fuzz: how much gain."},
    {"knob_output", params::id::output, "LEVEL", "Output level, after the pedal."},
};

}  // namespace

FuzzLabEditor::FuzzLabEditor(FuzzLabProcessor& p)
    : PedalEditor(p), proc(p), source(p.apvts.getRawParameterValue(params::id::source)) {
    modelKnob.setTooltip("Which fuzz circuit to simulate. Turn it, or click it or the display for the list.");
    display.setTooltip("Click to choose the fuzz circuit.");
    setSettingsTip("Settings: the volume pedal, quality, the Guts (the circuit's parts) and About");
    setPedalQuestion("Move your volume pedal: it becomes the GUITAR knob, off at the heel, full at the toe.");
    setGutsTip("For dialing a model in by ear: its part values and the bias they give, in a window of its own.");
    setAboutLine("Six classic fuzzes, each rebuilt from its real circuit.");

    addKnobs(kKnobs);
    addToggle("toggle_source", params::id::source, "SOURCE",
              "Source: what feeds the pedal. BUF = a buffered or line-level signal, SC = a vintage single coil, "
              "HB = a vintage humbucker. A fuzz reacts strongly to the pickups and the guitar's volume knob. Drag "
              "or click.");
    addSwitch("footswitch_fuzz", params::id::fuzzOn, "FUZZ", "Fuzz on / off. Off is a clean bypass.");

    tone = &addDisplaySlider(params::id::tone, "The pedal's tone.");  // shown for models with a Tone
    start();
}

std::unique_ptr<juce::Component> FuzzLabEditor::createSettingsTop() {
    return std::make_unique<ui::ExpressionSettings>(*proc.pedal(), proc.apvts, "Volume pedal");
}

// The Guts panel: the current model's part values, and the DC bias they give, what a builder
// measures to set a pedal up.
std::unique_ptr<juce::Component> FuzzLabEditor::createGuts() {
    return std::make_unique<ui::PartsPanel>(
        proc.tweaks(), "FuzzLab Guts",
        "Part values rebuild the circuit when the slider stops (a short click). Leakage is Icbo, the "
        "collector-base leakage with the emitter open; a base-open tester reads about (gain + 1) times "
        "that. Bias: the DC voltages at the operating point. Copy, and paste the values back to have "
        "them put in the model.",
        "Bias", [this] { return proc.biasText(); });
}

// The pedal's own knobs by the model's names; the source by short names.
void FuzzLabEditor::controlMoved(const juce::String& label, juce::RangedAudioParameter& param) {
    if (const auto* knob = proc.knobFor(param.paramID)) showKnob(knob->name, param);
    else PedalEditor::controlMoved(label, param);
}

bool FuzzLabEditor::controlAvailable(const juce::String& id) const {
    if (id == params::id::guitarVolume) return params::isOn(source);  // SC or HB
    return proc.knobAvailable(id);
}

// The guitar's volume knob: a single coil's (and taped for BUF), or a humbucker's.
int FuzzLabEditor::knobVariant(const juce::String& id) const {
    return id == params::id::guitarVolume && params::toSource((int)source->load()) == pedal::Source::Humbucker ? 1 : 0;
}

void FuzzLabEditor::modelChanged() { tone->setVisible(hasTone()); }

void FuzzLabEditor::layOut() { tone->setBounds(toScreen(displayRows(true).middle)); }

// The display: the model (click for the list), or for a moment the control being turned and its
// value; the model's Tone, if it has one; the input and output level meters.
void FuzzLabEditor::paintDisplay(juce::Graphics& g) {
    MiddleRow toneRow;
    if (hasTone())
        toneRow = [&](juce::Rectangle<float> row, juce::Colour amber, juce::Colour dim) {
            ui::paintSlider(g, row, 70.0f, juce::String(proc.model().knobs[2].name).toUpperCase(),
                            (float)tone->valueToProportionOfLength(tone->getValue()), tone->isMouseOverOrDragging(),
                            amber, dim);
        };
    paintDisplayFrame(g, {44.0f, 24, 28.0f}, toneRow);
}

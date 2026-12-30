#include "PluginEditor.h"

#include <cmath>

#include "PartsPanel.h"
#include "Screen.h"

namespace {
// Every rendered knob on a parameter. The pedal's own knobs are printed by role (params::knobIds);
// the display names them as the model does.
const ui::KnobArt kKnobs[] = {
    {"knob_input", params::id::drive, "DRIVE",
     "Drive: the level into the pedal. 0 dB takes full scale as 1 V, a hot single coil; turn it up for hotter "
     "pickups or a boost in front."},
    {"knob_gain", params::id::gain, "GAIN",
     "Gain: on models that have it, the input's own gain, dry sound included; on a tape the recording's alone. "
     "Up, it drives them."},
    {"knob_time", params::id::time, "TIME", "Time: the delay, longest at 10. Turned while a repeat is out, it bends its pitch.", 260},
    {"knob_repeats", params::id::repeats, "REPEATS",
     "Repeats: how much of each repeat goes round again. Far up, the pedal takes off and feeds itself."},
    {"knob_mix", params::id::mix, "MIX", "Mix: the repeats against the dry sound."},
    {"knob_depth", params::id::depth, "DEPTH", "Depth: how far the delay sways, on models that have it; on a tape, how unevenly it runs."},
    {"knob_output", params::id::output, "LEVEL", "Output level, after the pedal."},
};
const char* const kLamps[EchoMeter::kRepeats] = {"lamp_echo_0", "lamp_echo_1", "lamp_echo_2", "lamp_echo_3",
                                                 "lamp_echo_4", "lamp_echo_5", "lamp_echo_6", "lamp_echo_7"};
}  // namespace

EchoLabEditor::EchoLabEditor(EchoLabProcessor& p) : PedalEditor(p), proc(p) {
    modelKnob.setTooltip("Which echo circuit to simulate. Turn it, or click it or the display for the list.");
    display.setTooltip("Click to choose the echo circuit. TIME: the delay, as it moves.");
    setSettingsTip("Settings: quality, the Guts (the circuit's parts) and About");
    setGutsTip("For dialing a model in by ear: its part values and the bias they give, in a window of its own.");
    setAboutLine("Classic analog echoes, each rebuilt from its real circuit, round its delay chip or its tape.");

    addKnobs(kKnobs);
    addToggle("toggle_source", params::id::source, "SOURCE",
              "Source: what feeds the pedal. BUF = a buffered or line-level signal, SC = a vintage single coil, "
              "HB = a vintage humbucker. Drag or click.");
    addToggle("toggle_mode", params::id::mode, "MODE",
              "Mode: how fast DEPTH sways the delay, slow for a chorus or fast for a vibrato. Drag or click.");
    addSwitch("footswitch_echo", params::id::echoOn, "ECHO", "Echo on / off. Off is a clean bypass.");
    for (int k = 0; k < EchoMeter::kRepeats; ++k)
        addLamp(kLamps[k], [this, k] { return proc.isOn() ? proc.echoes().repeat(k) : 0.0f; });
    start();
}

// The Guts panel: the current model's part values, and the DC bias they give.
std::unique_ptr<juce::Component> EchoLabEditor::createGuts() {
    return std::make_unique<ui::PartsPanel>(
        proc.tweaks(), "EchoLab Guts",
        "Part values rebuild the circuit when the slider stops (a short click). The BIAS trimmers set where the "
        "signal sits in the bucket-brigade chip's range: off the middle, loud notes break up sooner and on one "
        "side. The chip's gain, or the GAIN trimmers, set how loud the repeats are and how soon REPEATS runs away; "
        "the clock's parts how long the delay is; the compander's capacitors how fast it breathes. On a tape, its "
        "headroom sets how soon the recording softens, and its distance to the head how dark it is. Bias: the DC "
        "voltages at the operating point. Copy, and paste the values back to have them put in the model.",
        "Bias", [this] { return proc.biasText(); });
}

// The pedal's own knobs and switch by the model's names; the source by short names.
void EchoLabEditor::controlMoved(const juce::String& label, juce::RangedAudioParameter& param) {
    if (param.paramID == params::id::mode) {
        const int position = juce::jlimit(0, 1, juce::roundToInt(param.convertFrom0to1(param.getValue())));
        if (proc.model().hasModes()) showValue(label, proc.model().modes[(size_t)position]);
    } else if (const auto* knob = proc.knobFor(param.paramID)) showKnob(knob->name, param);
    else PedalEditor::controlMoved(label, param);
}

bool EchoLabEditor::controlAvailable(const juce::String& id) const {
    if (id == params::id::mode) return proc.model().hasModes();
    return proc.knobAvailable(id);
}

void EchoLabEditor::update() {
    const auto& echoes = proc.echoes();
    const float at = echoes.position();
    const auto delay = juce::String(juce::roundToInt(1e3f * echoes.centreSeconds())) + " ms";
    if (std::abs(at - shownPosition) > 0.004f || delay != shownDelay) {
        shownPosition = at;
        shownDelay = delay;
        repaintRow(displayRows(true).middle);
    }
}

// The display: the model (click for the list), or for a moment the control being turned and its
// value; the delay, where it is between none and the model's longest, and in milliseconds as TIME
// sets it; the input and output level meters.
void EchoLabEditor::paintDisplay(juce::Graphics& g) {
    paintDisplayFrame(g, {38.0f, 12, 25.0f}, [&](juce::Rectangle<float> row, juce::Colour amber, juce::Colour dim) {
        ui::paintSweep(g, row, 84.0f, "TIME", juce::jmax(0.0f, shownPosition), shownDelay, amber, dim);
    });
}

#include "PluginEditor.h"

#include <cmath>

#include "PartsPanel.h"
#include "Screen.h"
#include "Theme.h"

namespace {
// Every rendered knob on a parameter. The unit's own knobs are printed by role (params::knobIds);
// the display names them as the model does.
const ui::KnobArt kKnobs[] = {
    {"knob_input", params::id::drive, "DRIVE",
     "Drive: the level into the unit. 0 dB takes full scale as 1 V, a hot single coil; more of it drives the "
     "tubes and the springs harder."},
    {"knob_tank", params::id::tank, "TANK",
     "The pan: two or three springs, in a short pan or a long one. The long two-spring pan is the classic.", 140},
    {"knob_dwell", params::id::dwell, "DWELL",
     "Dwell: how hard the springs are driven. PAN on the display shows it; past 0 the pan saturates."},
    {"knob_tone", params::id::tone, "TONE", "The springs' tone."},
    {"knob_mix", params::id::mix, "MIX", "From the dry guitar, on the left, to the springs alone."},
    {"knob_output", params::id::output, "LEVEL", "Output level, after the unit."},
};

constexpr int kSegments = 12;
constexpr float kLowestDrive = -27.0f, kDrivePerSegment = 3.0f;  // dB: the bar ends 9 dB over the pan's rating

// How hard the pan is driven: like a level meter (ui::paintMeter), in dB over its rating.
void paintPanDrive(juce::Graphics& g, juce::Rectangle<float> row, float db, float textHeight, juce::Colour amber,
                   juce::Colour dim) {
    ui::glowText(g, "PAN", row.removeFromLeft(2.2f * textHeight), textHeight, true, juce::Justification::centredLeft,
                 dim);
    const bool driven = db > kLowestDrive;
    const juce::String value = !driven ? juce::String() : (db > 0.5f ? "+" : "") + juce::String(juce::roundToInt(db));
    ui::glowText(g, value, row.removeFromRight(2.1f * textHeight), textHeight + 1.0f, false,
                 juce::Justification::centredRight, amber);
    const auto bar = row.reduced(4.0f, 0.0f).withSizeKeepingCentre(row.getWidth() - 8.0f, 9.0f);
    const float w = bar.getWidth() / (float)kSegments;
    const float lit = (db - kLowestDrive) / kDrivePerSegment;
    for (int i = 0; i < kSegments; ++i) {
        g.setColour(amber.withAlpha((float)i + 0.5f < lit ? 1.0f : 0.10f));
        g.fillRoundedRectangle(bar.getX() + w * (float)i, bar.getY(), w - 2.0f, bar.getHeight(), 1.5f);
    }
}
}  // namespace

SpringLabEditor::SpringLabEditor(SpringLabProcessor& p) : PedalEditor(p), proc(p) {
    modelKnob.setTooltip("Which reverb circuit to simulate. Turn it, or click it or the display for the list.");
    display.setTooltip("Click to choose the reverb circuit. PAN: how hard the springs are driven, in dB over "
                       "what the pan is rated for.");
    setSettingsTip("Settings: quality, the Guts (the circuit's parts) and About");
    setGutsTip("For dialing a model in by ear: its part values and the bias they give, in a window of its own.");
    setAboutLine("Classic spring reverbs, each rebuilt from its real circuit, on a model of the pan's springs.");

    addKnobs(kKnobs);
    addToggle("toggle_source", params::id::source, "SOURCE",
              "Source: what feeds the unit. BUF = a buffered or line-level signal, SC = a vintage single coil, "
              "HB = a vintage humbucker. Drag or click.");
    addSwitch("footswitch_reverb", params::id::reverbOn, "REVERB", "Reverb on / off. Off is a clean bypass.");
    addSwitch("footswitch_crash", params::id::crash, "CRASH", "Kicks the pan: the springs crash.", true);
    start();
}

// The Guts panel: the current model's part values, and the DC bias they give.
std::unique_ptr<juce::Component> SpringLabEditor::createGuts() {
    return std::make_unique<ui::PartsPanel>(
        proc.tweaks(), "SpringLab Guts",
        "Part values rebuild the circuit when the slider stops (a short click). The transformer's leakage sets "
        "how the driver tube sees the pan's coil at the top of its range; the cap before the driver how much bass "
        "reaches the springs, the cap after the recovery tube how thin they come back. Bias: the DC voltages at "
        "the operating point, which Fender's schematics print too. Copy, and paste the values back to have them "
        "put in the model.",
        "Bias", [this] { return proc.biasText(); });
}

// The unit's own knobs by the model's names; the source by short names.
void SpringLabEditor::controlMoved(const juce::String& label, juce::RangedAudioParameter& param) {
    if (const auto* knob = proc.knobFor(param.paramID)) showKnob(knob->name, param);
    else PedalEditor::controlMoved(label, param);
}

bool SpringLabEditor::controlAvailable(const juce::String& id) const { return proc.knobAvailable(id); }

void SpringLabEditor::update() {
    const float now = proc.isOn() ? juce::jmax(kLowestDrive, proc.panDriveDb()) : kLowestDrive;  // bypassed: at rest
    if (std::abs(now - shownDrive) > 0.2f) {
        shownDrive = now;
        repaintRow(displayRows(true).middle);
    }
}

// The display: the model (click for the list), or for a moment the control being turned and its
// value; the drive into the pan; the input and output level meters.
void SpringLabEditor::paintDisplay(juce::Graphics& g) {
    const DisplayStyle style{38.0f, kSegments, 25.0f};
    paintDisplayFrame(g, style, [&](juce::Rectangle<float> row, juce::Colour amber, juce::Colour dim) {
        paintPanDrive(g, row, shownDrive, style.meterText, amber, dim);
    });
}

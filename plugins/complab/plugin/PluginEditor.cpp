#include "PluginEditor.h"

#include <cmath>

#include "PartsPanel.h"
#include "Screen.h"
#include "Theme.h"

namespace {
// Every rendered knob on a parameter. The pedal's own knobs are printed by role (params::knobIds);
// the display names them as the model does.
const ui::KnobArt kKnobs[] = {
    {"knob_input", params::id::drive, "DRIVE",
     "Drive: the level into the pedal. 0 dB takes full scale as 1 V, a hot single coil; more of it is more "
     "compression."},
    {"knob_sustain", params::id::sustain, "SUSTAIN",
     "The pedal's sustain: how much it compresses. The Squeezer has none: DRIVE sets how hard it works."},
    {"knob_eq", params::id::eq, "EQ",
     "The Diamond's tone: it tilts the sound about 900 Hz, to bass on the left, to treble on the right, flat in "
     "the middle. The others have none."},
    {"knob_volume", params::id::volume, "VOLUME", "The pedal's volume."},
    {"knob_output", params::id::output, "LEVEL", "Output level, after the pedal."},
};

constexpr int kSegments = 12;
constexpr float kFullReduction = 36.0f;  // dB, the whole bar: 3 a segment

// The gain reduction: like a level meter (ui::paintMeter), but the bar grows from the right, as
// the gain comes down.
void paintReduction(juce::Graphics& g, juce::Rectangle<float> row, float db, float textHeight, juce::Colour amber,
                    juce::Colour dim) {
    ui::glowText(g, "GR", row.removeFromLeft(2.2f * textHeight), textHeight, true, juce::Justification::centredLeft,
                 dim);
    ui::glowText(g, juce::String(-juce::roundToInt(db)), row.removeFromRight(2.1f * textHeight), textHeight + 1.0f,
                 false, juce::Justification::centredRight, amber);
    const auto bar = row.reduced(4.0f, 0.0f).withSizeKeepingCentre(row.getWidth() - 8.0f, 9.0f);
    const float w = bar.getWidth() / (float)kSegments;
    const float lit = db / kFullReduction * (float)kSegments;
    for (int i = 0; i < kSegments; ++i) {
        g.setColour(amber.withAlpha((float)i + 0.5f < lit ? 1.0f : 0.10f));
        g.fillRoundedRectangle(bar.getRight() - w * (float)(i + 1), bar.getY(), w - 2.0f, bar.getHeight(), 1.5f);
    }
}
}  // namespace

CompLabEditor::CompLabEditor(CompLabProcessor& p) : PedalEditor(p), proc(p) {
    modelKnob.setTooltip("Which compressor circuit to simulate. Turn it, or click it or the display for the list.");
    display.setTooltip("Click to choose the compressor circuit. GR: how far it holds the gain down, in dB.");
    setSettingsTip("Settings: quality, the Guts (the circuit's parts) and About");
    setGutsTip("For dialing a model in by ear: its part values and the bias they give, in a window of its own.");
    setAboutLine("Four classic compressors, each rebuilt from its real circuit.");

    addKnobs(kKnobs);
    addToggle("toggle_source", params::id::source, "SOURCE",
              "Source: what feeds the pedal. BUF = a buffered or line-level signal, SC = a vintage single coil, "
              "HB = a vintage humbucker. Drag or click.");
    addSwitch("footswitch_comp", params::id::compOn, "COMP", "Compressor on / off. Off is a clean bypass.");
    start();
}

// The Guts panel: the current model's part values, and the DC bias they give.
std::unique_ptr<juce::Component> CompLabEditor::createGuts() {
    return std::make_unique<ui::PartsPanel>(
        proc.tweaks(), "CompLab Guts",
        "Part values rebuild the circuit when the slider stops (a short click). On the Dyna and the Ross, C9 "
        "and R18 set the release, and the trimmer balances the OTA: off balance, the attack thumps. On the "
        "Squeezer, the trimmer and the JFETs' pinch-off set the threshold, C7 and R12 the release. On the Diamond, the vactrol sets the release and how "
        "hard it holds, C20 slows both. Bias: the "
        "DC voltages at the operating point. Copy, and paste the values back to have them put in the model.",
        "Bias", [this] { return proc.biasText(); });
}

// The pedal's own knobs by the model's names; the source by short names.
void CompLabEditor::controlMoved(const juce::String& label, juce::RangedAudioParameter& param) {
    if (const auto* knob = proc.knobFor(param.paramID)) showKnob(knob->name, param);
    else PedalEditor::controlMoved(label, param);
}

bool CompLabEditor::controlAvailable(const juce::String& id) const { return proc.knobAvailable(id); }

void CompLabEditor::update() {
    const float now = proc.isOn() ? proc.reductionDb() : 0.0f;  // bypassed, the circuit stands still
    if (std::abs(now - shownReduction) > 0.2f || (now < 0.2f && shownReduction > now)) {
        shownReduction = now;
        repaintRow(displayRows(true).middle);
    }
}

// The display: the model (click for the list), or for a moment the control being turned and its
// value; the gain reduction; the input and output level meters.
void CompLabEditor::paintDisplay(juce::Graphics& g) {
    const DisplayStyle style{38.0f, kSegments, 25.0f};
    paintDisplayFrame(g, style, [&](juce::Rectangle<float> row, juce::Colour amber, juce::Colour dim) {
        paintReduction(g, row, shownReduction, style.meterText, amber, dim);
    });
}

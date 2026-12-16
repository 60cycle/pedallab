// Checks the expression pedal's setup (PedalSetup.h) as the settings panel drives it: Learn, from
// MIDI and from the Expression parameter, Invert and Reset, the setup a new instance starts from,
// and how the pedal reads once learned. No host reaches these: they start from the panel, so
// plugintest cannot. A stand-in lab has the pedal's parameters, as a lab's layout does
// (LabParameters.h); MIDI goes in a block at a time, as the lab's processBlock feeds it;
// ExpressionPedal.settings is in the run's own folder (Sandbox.h).
//
//   pedaltest
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <vector>

#include "Checks.h"
#include "LabParameters.h"
#include "PedalSetup.h"
#include "Sandbox.h"

using tools::check;

namespace {

constexpr const char* kKnob = "speed";  // the knob a pedal turns, as PhaseLab's Speed
constexpr float kMargin = 0.02f;        // Learn pulls the ends in by this much of the range

// A lab with the expression pedal: its own Pedal parameter (WahLab's), or a knob the pedal turns
// (PhaseLab's). Nothing else: it plays no sound.
class Lab final : public juce::AudioProcessor {
public:
    explicit Lab(bool knob) : apvts(*this, nullptr, "Lab", layout(knob)), pedal(apvts, knob ? kKnob : nullptr) {}

    float value(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    int midi(const char* id) const { return (int)value(id); }  // MIDI channel or CC
    // A block with these controller messages (channel 1..16, CC, value) in it; the pedal's position.
    double play(std::initializer_list<std::array<int, 3>> controllers = {}) {
        juce::MidiBuffer midi;
        int at = 0;
        for (const auto& c : controllers) midi.addEvent(juce::MidiMessage::controllerEvent(c[0], c[1], c[2]), at++);
        return pedal.readBlock(midi);
    }
    // The setup, as the settings panel's parameters hold it.
    juce::String setup() const {
        const bool autoRange = params::isOn(apvts.getRawParameterValue(params::id::autoRange));
        const bool inverted = params::isOn(apvts.getRawParameterValue(params::id::invert));
        return "channel " + juce::String(midi(params::id::midiChannel)) + ", CC " +
               juce::String(midi(params::id::midiCc)) + (autoRange ? ", auto range " : ", range ") +
               juce::String(value(params::id::rangeLow), 3) + "-" + juce::String(value(params::id::rangeHigh), 3) +
               (inverted ? ", inverted" : "");
    }

    juce::AudioProcessorValueTreeState apvts;
    PedalSetup pedal;

    const juce::String getName() const override { return "Lab"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    using AudioProcessor::processBlock;
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout(bool knob) {
        juce::AudioProcessorValueTreeState::ParameterLayout l;
        if (knob) l.add(params::knobParameter(kKnob, "Speed", 0.5f));
        else l.add(params::pedalParameter(0.5f));
        l.add(params::expressionParameter());
        params::addPedalSetup(l);
        return l;
    }
};

const juce::String kAutomatic = "channel 0, CC -1, auto range 0.000-1.000";

bool near(double a, double b) { return std::abs(a - b) < 1e-3; }

// Heel to toe and back, lo..hi, in steps of 5.
std::vector<int> rock(int lo, int hi) {
    std::vector<int> v;
    for (int x = lo; x < hi; x += 5) v.push_back(x);
    for (int x = hi; x > lo; x -= 5) v.push_back(x);
    v.push_back(lo);
    return v;
}

// Learn's range for a pedal seen from lo to hi: pulled in at both ends.
std::array<float, 2> learned(float lo, float hi) {
    const float m = kMargin * (hi - lo);
    return {lo + m, hi - m};
}

bool hasRange(const Lab& lab, std::array<float, 2> range) {
    return !params::isOn(lab.apvts.getRawParameterValue(params::id::autoRange)) &&
           near(lab.value(params::id::rangeLow), range[0]) && near(lab.value(params::id::rangeHigh), range[1]);
}

}  // namespace

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // ExpressionPedal.settings: none yet

    std::printf("Learn from MIDI, Invert and Reset (WahLab's pedal):\n");
    Lab lab(false);
    check(lab.setup() == kAutomatic, "with no remembered setup, a new instance is automatic (" + lab.setup() + ")");

    // The pedal on channel 3, CC 20, from 15 to 110; a sustain pedal (never a pedal) toggling as
    // often; CC 21 moving twice.
    lab.pedal.startLearn();
    check(lab.pedal.isLearning() && lab.pedal.status().range == "Rock heel to toe, then click Done",
          "Learn waits for the pedal: " + lab.pedal.status().range + "; " + lab.pedal.status().midi);
    bool down = false;
    for (const int v : rock(15, 110))
        lab.play({{3, 20, v}, {3, 64, (down = !down) ? 127 : 0}, {3, 21, v > 60 ? 90 : 10}});
    const auto seen = lab.pedal.status();
    check(seen.range == "Rock heel to toe...  seen 15-110 of 127" && seen.midi == "Found MIDI CC 20, channel 3",
          "while learning: " + seen.range + "; " + seen.midi);
    const auto range = learned(15.0f / 127.0f, 110.0f / 127.0f);
    const bool done = lab.pedal.finishLearn();
    check(done && !lab.pedal.isLearning() && lab.midi(params::id::midiChannel) == 3 &&
              lab.midi(params::id::midiCc) == 20 && hasRange(lab, range),
          "Done takes the busiest controller and its range, 2 % in at each end: " + lab.pedal.rangeText() + ", " +
              lab.pedal.midiText());

    const double heel = lab.play({{3, 20, 15}}), toe = lab.play({{3, 20, 110}}), mid = lab.play({{3, 20, 62}});
    const double others = lab.play({{1, 20, 30}, {3, 11, 0}, {3, 4, 0}});
    const double midWant = (62.0 / 127.0 - range[0]) / (range[1] - range[0]);
    check(near(heel, 0.0) && near(toe, 1.0) && near(mid, midWant) && near(others, mid),
          "the learned pedal reads heel " + juce::String(heel, 3) + ", toe " + juce::String(toe, 3) + ", 62 " +
              juce::String(mid, 3) + " (want " + juce::String(midWant, 3) +
              "); other channels and controllers move nothing");
    {
        Lab fresh(false);
        check(fresh.setup() == lab.setup(), "a new instance starts from it (" + fresh.setup() + ")");
    }

    const auto before = lab.setup();
    lab.pedal.startLearn();
    for (const int v : {60, 61, 62, 61, 60}) lab.play({{3, 20, v}});
    const bool tookSmall = lab.pedal.finishLearn();
    check(!tookSmall && lab.setup() == before, "a Learn that barely moved changes nothing");

    // Fewer moves than the first Learn's pedal made: it counts only this Learn's.
    lab.pedal.startLearn();
    for (const int v : {10, 40, 70, 100, 70, 40, 10}) lab.play({{5, 7, v}});
    const bool foundAnother = lab.pedal.finishLearn();
    check(foundAnother && lab.midi(params::id::midiChannel) == 5 && lab.midi(params::id::midiCc) == 7 &&
              hasRange(lab, learned(10.0f / 127.0f, 100.0f / 127.0f)),
          "Learn again finds another pedal: " + lab.pedal.rangeText() + ", " + lab.pedal.midiText());

    // The host's MIDI learn drives the Expression parameter: no MIDI reaches the plugin.
    lab.pedal.startLearn();
    for (const float e : {0.3f, 0.45f, 0.6f, 0.7f, 0.5f, 0.3f}) {
        params::set(lab.apvts, params::id::expression, e);
        lab.play();
    }
    const auto seenExpression = lab.pedal.status();
    check(seenExpression.range == "Rock heel to toe...  seen 30-70%" &&
              seenExpression.midi == "Found: Expression parameter",
          "Learn from the Expression parameter: " + seenExpression.range + "; " + seenExpression.midi);
    const auto exprRange = learned(0.3f, 0.7f);
    const bool tookExpression = lab.pedal.finishLearn();
    check(tookExpression && hasRange(lab, exprRange), "Done takes its range: " + lab.pedal.rangeText());
    params::set(lab.apvts, params::id::expression, 0.62f);
    const double expr = lab.play(), exprWant = (0.62 - exprRange[0]) / (exprRange[1] - exprRange[0]);
    check(near(expr, exprWant), "Expression reads through it: 0.62 is " + juce::String(expr, 3) + " (want " +
                                    juce::String(exprWant, 3) + ")");

    // Invert: the panel sets the parameter and remembers the setup.
    params::set(lab.apvts, params::id::invert, 1.0f);
    lab.pedal.remember();
    params::set(lab.apvts, params::id::expression, 0.6f);
    const double inverted = lab.play(), invertedWant = 1.0 - (0.6 - exprRange[0]) / (exprRange[1] - exprRange[0]);
    check(near(inverted, invertedWant) && lab.pedal.rangeText().endsWith(", inverted"),
          "Invert flips heel and toe: 0.6 is " + juce::String(inverted, 3) + " (want " + juce::String(invertedWant, 3) +
              "); " + lab.pedal.rangeText());
    {
        Lab fresh(false);
        check(fresh.setup() == lab.setup(), "a new instance starts inverted (" + fresh.setup() + ")");
    }

    lab.pedal.startLearn();
    lab.pedal.reset();
    lab.play();
    check(!lab.pedal.isLearning() && lab.setup() == kAutomatic &&
              lab.pedal.rangeText() == "Range auto: rock the pedal once" &&
              lab.pedal.midiText() == "Waiting: MIDI CC, or map the Expression parameter",
          "Reset ends Learn and goes back to automatic: " + lab.pedal.rangeText() + ", " + lab.pedal.midiText());
    {
        Lab fresh(false);
        check(fresh.setup() == kAutomatic, "a new instance starts automatic again (" + fresh.setup() + ")");
    }

    std::printf("Learn with a pedal that turns a knob (PhaseLab's Speed):\n");
    Lab knobLab(true);
    knobLab.pedal.startLearn();
    for (const int v : rock(20, 100)) knobLab.play({{1, 4, v}});
    const auto knobRange = learned(20.0f / 127.0f, 100.0f / 127.0f);
    const bool tookKnob = knobLab.pedal.finishLearn();
    check(tookKnob && knobLab.midi(params::id::midiCc) == 4 && hasRange(knobLab, knobRange),
          "Done takes it: " + knobLab.pedal.rangeText() + ", " + knobLab.pedal.midiText());
    knobLab.play({{1, 4, 75}});
    const double knobWant = (75.0 / 127.0 - knobRange[0]) / (knobRange[1] - knobRange[0]);
    check(near(knobLab.value(kKnob), knobWant), "the pedal turns the knob through the learned range: 75 is " +
                                                    juce::String(knobLab.value(kKnob), 3) + " (want " +
                                                    juce::String(knobWant, 3) + ")");

    return tools::finish();
}

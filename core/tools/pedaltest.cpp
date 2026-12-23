// Checks the expression pedal's setup (PedalSetup.h) as the settings panel and the first-open
// question drive it: Learn, from MIDI and from the Expression parameter, Invert, Reset, Connected,
// the question's answers and what its glass shows, that a new instance starts automatic whatever
// another was set to (the setup is the project's only), and how the pedal reads once learned. No
// host reaches these: they start from the panel, so plugintest cannot. A stand-in lab has the
// pedal's parameters, as a lab's layout does (LabParameters.h); MIDI goes in a block at a time, as
// the lab's processBlock feeds it.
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
               (inverted ? ", inverted" : "") +
               (params::isOn(apvts.getRawParameterValue(params::id::pedalConnected)) ? "" : ", disconnected");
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

// What the glass shows (PedalGlass.h): "CC 20 · CH 3 | SEEN 15–110 OF 127".
juce::String glass(const PedalSetup& pedal) {
    const auto shown = pedal.shown();
    return shown.what + " | " + shown.range;
}
juce::String utf8(const char* text) { return juce::String::fromUTF8(text); }

bool hasRange(const Lab& lab, std::array<float, 2> range) {
    return !params::isOn(lab.apvts.getRawParameterValue(params::id::autoRange)) &&
           near(lab.value(params::id::rangeLow), range[0]) && near(lab.value(params::id::rangeHigh), range[1]);
}

}  // namespace

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // nothing of yours: a new instance must not depend on a file

    std::printf("Learn from MIDI, Invert and Reset (WahLab's pedal):\n");
    Lab lab(false);
    check(lab.setup() == kAutomatic, "a new instance is automatic (" + lab.setup() + ")");

    // The pedal on channel 3, CC 20, from 15 to 110; a sustain pedal (never a pedal) toggling as
    // often; CC 21 moving twice.
    lab.pedal.startLearn();
    check(lab.pedal.isLearning() && !lab.pedal.shown().lit && glass(lab.pedal) == "WAITING FOR YOUR PEDAL | ",
          "Learn waits for the pedal: " + glass(lab.pedal));
    bool down = false;
    for (const int v : rock(15, 110))
        lab.play({{3, 20, v}, {3, 64, (down = !down) ? 127 : 0}, {3, 21, v > 60 ? 90 : 10}});
    const auto seen = glass(lab.pedal);
    check(lab.pedal.shown().lit && seen == utf8("CC 20 \xc2\xb7 CH 3 | SEEN 15\xe2\x80\x93" "110 OF 127"),
          "while learning, the glass: " + seen);
    const auto range = learned(15.0f / 127.0f, 110.0f / 127.0f);
    const bool done = lab.pedal.finishLearn();
    check(done && !lab.pedal.isLearning() && lab.midi(params::id::midiChannel) == 3 &&
              lab.midi(params::id::midiCc) == 20 && hasRange(lab, range),
          "Done takes the busiest controller and its range, 2 % in at each end: " + glass(lab.pedal));

    const double heel = lab.play({{3, 20, 15}}), toe = lab.play({{3, 20, 110}}), mid = lab.play({{3, 20, 62}});
    const double others = lab.play({{1, 20, 30}, {3, 11, 0}, {3, 4, 0}});
    const double midWant = (62.0 / 127.0 - range[0]) / (range[1] - range[0]);
    check(near(heel, 0.0) && near(toe, 1.0) && near(mid, midWant) && near(others, mid),
          "the learned pedal reads heel " + juce::String(heel, 3) + ", toe " + juce::String(toe, 3) + ", 62 " +
              juce::String(mid, 3) + " (want " + juce::String(midWant, 3) +
              "); other channels and controllers move nothing");
    const auto set = lab.pedal.shown();
    check(set.lit && glass(lab.pedal) == utf8("CC 20 \xc2\xb7 CH 3 | LEARNED 13\xe2\x80\x93" "85 %") &&
              near(set.position, midWant),
          "the glass shows it set up, where it is: " + glass(lab.pedal) + ", at " + juce::String(set.position, 3));
    {
        Lab fresh(false);
        check(fresh.setup() == kAutomatic, "a new instance does not start from it: automatic (" + fresh.setup() +
                                               ")");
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
          "Learn again finds another pedal: " + glass(lab.pedal));

    // The host's MIDI learn drives the Expression parameter: no MIDI reaches the plugin.
    lab.pedal.startLearn();
    for (const float e : {0.3f, 0.45f, 0.6f, 0.7f, 0.5f, 0.3f}) {
        params::set(lab.apvts, params::id::expression, e);
        lab.play();
    }
    const auto seenExpression = glass(lab.pedal);
    check(seenExpression == utf8("EXPRESSION | SEEN 30\xe2\x80\x93" "70 %"),
          "Learn from the Expression parameter: " + seenExpression);
    const auto exprRange = learned(0.3f, 0.7f);
    const bool tookExpression = lab.pedal.finishLearn();
    check(tookExpression && hasRange(lab, exprRange), "Done takes its range: " + glass(lab.pedal));
    params::set(lab.apvts, params::id::expression, 0.62f);
    const double expr = lab.play(), exprWant = (0.62 - exprRange[0]) / (exprRange[1] - exprRange[0]);
    check(near(expr, exprWant), "Expression reads through it: 0.62 is " + juce::String(expr, 3) + " (want " +
                                    juce::String(exprWant, 3) + ")");

    // Invert: the panel sets the parameter.
    params::set(lab.apvts, params::id::invert, 1.0f);
    params::set(lab.apvts, params::id::expression, 0.6f);
    const double inverted = lab.play(), invertedWant = 1.0 - (0.6 - exprRange[0]) / (exprRange[1] - exprRange[0]);
    check(near(inverted, invertedWant) && near(lab.pedal.shown().position, invertedWant),
          "Invert flips heel and toe, on the glass too: 0.6 is " + juce::String(inverted, 3) + " (want " +
              juce::String(invertedWant, 3) + ")");

    lab.pedal.startLearn();
    lab.pedal.reset();
    lab.play();
    check(!lab.pedal.isLearning() && lab.setup() == kAutomatic && glass(lab.pedal) == "WAITING FOR YOUR PEDAL | ",
          "Reset ends Learn and goes back to automatic: " + glass(lab.pedal));
    for (const int v : rock(15, 110)) lab.play({{1, 11, v}});
    check(lab.pedal.shown().lit && glass(lab.pedal).startsWith(utf8("CC 11 \xc2\xb7 CH 1 | AUTO ")),
          "automatic, the glass shows the pedal it found: " + glass(lab.pedal));
    lab.pedal.reset();
    lab.play();

    std::printf("Connected (WahLab's pedal):\n");
    lab.pedal.startLearn();
    for (const int v : rock(15, 110)) lab.play({{3, 20, v}});
    lab.pedal.finishLearn();
    lab.play({{3, 20, 15}});
    params::set(lab.apvts, params::id::pedalConnected, 0.0f);
    const double offMidi = lab.play({{3, 20, 110}, {1, 11, 127}});
    params::set(lab.apvts, params::id::expression, 0.9f);
    const double offExpression = lab.play();
    params::set(lab.apvts, params::id::pedal, 0.7f);
    const double offScreen = lab.play();
    check(near(offMidi, 0.0) && near(offExpression, 0.0) && near(offScreen, 0.7) &&
              glass(lab.pedal) == "DISCONNECTED | ",
          "disconnected, MIDI and Expression move nothing, the screen's pedal still does: " +
              juce::String(offMidi, 3) + ", " + juce::String(offExpression, 3) + ", " + juce::String(offScreen, 3) +
              "; " + glass(lab.pedal));
    {
        Lab fresh(false);
        check(fresh.setup() == kAutomatic, "a new instance starts connected (" + fresh.setup() + ")");
    }
    params::set(lab.apvts, params::id::pedalConnected, 1.0f);
    const double backNoMove = lab.play();
    const double backMidi = lab.play({{3, 20, 110}});
    check(near(backNoMove, 0.7) && near(backMidi, 1.0),
          "connected again: Expression set while disconnected counts only once it moves (" +
              juce::String(backNoMove, 3) + "), MIDI reads (" + juce::String(backMidi, 3) + ")");
    lab.pedal.reset();

    std::printf("The first-open question (PedalQuestion.h):\n");
    {
        Lab fresh(false);
        check(!fresh.pedal.answered(), "a new instance has no answer: its window asks");
        fresh.pedal.startLearn();
        fresh.play();
        const auto none = fresh.pedal.shown();
        check(!fresh.pedal.learnFound() && none.position < 0.0f, "listening: nothing found before it moves");
        for (const int v : rock(15, 110)) fresh.play({{3, 20, v}});
        fresh.play({{3, 20, 62}});
        const auto shown = fresh.pedal.shown();
        const float want = (62.0f - 15.0f) / (110.0f - 15.0f);
        check(fresh.pedal.learnFound() && shown.what == utf8("CC 20 \xc2\xb7 CH 3") &&
                  shown.range == utf8("SEEN 15\xe2\x80\x93" "110 OF 127") &&
                  near(shown.position, want),
              "the glass shows the pedal as it moves: " + glass(fresh.pedal) + ", at " +
                  juce::String(shown.position, 3) + " (want " + juce::String(want, 3) + ")");
        params::set(fresh.apvts, params::id::invert, 1.0f);
        const auto flipped = fresh.pedal.shown();
        check(near(flipped.position, 1.0f - want), "Invert flips it on the glass: " + juce::String(flipped.position, 3));
        const bool kept = fresh.pedal.finishLearn();
        check(kept && fresh.pedal.answered() && fresh.apvts.copyState().getProperty("pedalanswered"),
              "Done keeps the pedal and answers, in the state saved with the project");
    }
    {
        Lab fresh(false);
        fresh.pedal.startLearn();
        fresh.pedal.chooseNoPedal();
        const double moved = fresh.play({{1, 11, 127}});
        check(fresh.pedal.answered() && !fresh.pedal.isLearning() && !fresh.pedal.isConnected() && near(moved, 0.5),
              "No pedal answers, stops Learn and disconnects: CC 11 moves nothing (" + juce::String(moved, 3) + ")");
    }
    {
        Lab fresh(false);
        fresh.pedal.startLearn();
        fresh.pedal.stopLearn();
        check(!fresh.pedal.answered() && !fresh.pedal.isLearning() && fresh.setup() == kAutomatic,
              "closed unanswered: nothing changes, and it asks again");
        fresh.pedal.reset();
        check(fresh.pedal.answered(), "setting the pedal up in the settings (Reset) answers it too");
    }

    std::printf("Learn with a pedal that turns a knob (PhaseLab's Speed):\n");
    Lab knobLab(true);
    knobLab.pedal.startLearn();
    for (const int v : rock(20, 100)) knobLab.play({{1, 4, v}});
    const auto knobRange = learned(20.0f / 127.0f, 100.0f / 127.0f);
    const bool tookKnob = knobLab.pedal.finishLearn();
    check(tookKnob && knobLab.midi(params::id::midiCc) == 4 && hasRange(knobLab, knobRange),
          "Done takes it: " + glass(knobLab.pedal));
    knobLab.play({{1, 4, 75}});
    const double knobWant = (75.0 / 127.0 - knobRange[0]) / (knobRange[1] - knobRange[0]);
    check(near(knobLab.value(kKnob), knobWant), "the pedal turns the knob through the learned range: 75 is " +
                                                    juce::String(knobLab.value(kKnob), 3) + " (want " +
                                                    juce::String(knobWant, 3) + ")");

    return tools::finish();
}

// Checks matching DRIVE to the guitar (DriveMatch.h), which no host reaches: it starts from the gear
// or the display. The listener fed frames as the panel feeds it (playing, pauses, a clip, enough),
// the pickups' levels, what this computer remembers (in the run's own folder, Sandbox.h), a new
// instance starting matched for its SOURCE, within DRIVE's range, and DRIVE following SOURCE. A
// stand-in lab has SOURCE and DRIVE (LabParameters.h), DRIVE's range FuzzLab's.
//
//   matchtest
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdio>

#include "Checks.h"
#include "DriveMatch.h"
#include "LabParameters.h"
#include "Sandbox.h"

using tools::check;

namespace {

using State = MatchListener::State;

constexpr double kFrame = 1.0 / 30.0;  // the panel's frames

class Lab final : public juce::AudioProcessor {
public:
    Lab() { driveMatch::startMatched(apvts); }  // as CircuitLab's constructor

    float drive() { return driveMatch::drive(apvts); }
    void setSource(pedal::Source s) {
        const float choice = s == pedal::Source::Line ? 0.0f : s == pedal::Source::Humbucker ? 2.0f : 1.0f;
        params::set(apvts, params::id::source, choice);
    }

    juce::AudioProcessorValueTreeState apvts{*this, nullptr, "Lab", layout()};

    const juce::String getName() const override { return "Lab"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    using AudioProcessor::processBlock;
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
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
    static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
        juce::AudioProcessorValueTreeState::ParameterLayout l;
        l.add(params::sourceParameter());
        l.add(params::driveParameter(-12.0f, 24.0f));
        return l;
    }
};

// `seconds` of frames peaking at `db` (dBFS), or silence.
void play(MatchListener& l, double seconds, float db) {
    for (double t = 0.0; t < seconds - 1e-9; t += kFrame) l.feed(juce::Decibels::decibelsToGain(db), kFrame);
}
void rest(MatchListener& l, double seconds) {
    for (double t = 0.0; t < seconds - 1e-9; t += kFrame) l.feed(0.0f, kFrame);
}

bool near(double a, double b, double tol = 0.05) { return std::abs(a - b) < tol; }

void checkListener() {
    std::printf("The listener\n");
    MatchListener l;
    check(l.state() == State::waiting && l.progress() < 1e-9 && !l.loudestDb(), "waits, nothing heard");
    rest(l, 5.0);
    check(l.state() == State::waiting && l.waited() > 4.0, "silence: still waiting, the wait counted");
    play(l, 2.0, -20.0f);
    const auto loudest = l.loudestDb();
    check(l.state() == State::listening && near(l.progress(), 0.4, 0.02) && loudest && near(*loudest, -20.0),
          "playing at -20 dBFS: listening, 2 of 5 s, the loudest -20");
    rest(l, 3.0);
    check(l.state() == State::paused && near(l.progress(), 0.4, 0.02), "a pause: paused, the progress kept");
    l.feed(0.001f, kFrame);  // -60 dBFS: a string ringing out is no playing
    check(l.state() == State::paused, "under -50 dBFS is no playing");
    l.feed(juce::Decibels::decibelsToGain(-0.2f), kFrame);
    check(l.state() == State::clipping && l.progress() < 1e-9 && !l.loudestDb(), "a clip: starts over");
    play(l, 2.0, -20.0f);
    check(l.state() == State::clipping, "the clip still shown 2 s on");
    play(l, 1.0, -20.0f);
    check(l.state() == State::listening && near(l.progress(), 0.6, 0.02), "3 s after it: listening, counted since");
    l.feed(juce::Decibels::decibelsToGain(-14.0f), kFrame);
    play(l, 2.0, -20.0f);
    check(l.state() == State::done && near(*l.loudestDb(), -14.0), "5 s of playing: done, the loudest peak kept");
    l.feed(juce::Decibels::decibelsToGain(-3.0f), kFrame);
    check(near(*l.loudestDb(), -14.0), "done: nothing more heard");
    l.restart();
    check(l.state() == State::waiting && l.progress() < 1e-9 && !l.loudestDb(), "again: from the start");
}

void checkLevels() {
    std::printf("The pickups' levels\n");
    using S = pedal::Source;
    check(near(driveMatch::targetDb(S::SingleCoil), -7.0) && near(driveMatch::targetDb(S::Line), -4.0) &&
              near(driveMatch::targetDb(S::Humbucker), -1.4),
          "single coil -7 dB (0.45 V), buffered -4 dB (0.63 V), humbucker -1.4 dB (0.85 V)");
    check(near(driveMatch::driveFor(-20.0f, S::SingleCoil), 13.0) &&
              near(driveMatch::driveFor(-20.0f, S::Humbucker), 18.6),
          "a guitar peaking at -20 dBFS: DRIVE +13 dB as a single coil, +18.6 dB as a humbucker");
}

void checkComputer() {
    std::printf("This computer\n");
    using S = pedal::Source;
    check(!driveMatch::remembered(), "never matched: nothing remembered");
    {
        Lab lab;
        check(near(lab.drive(), 0.0), "a new instance, never matched: DRIVE 0 dB");
        lab.setSource(S::Humbucker);
        driveMatch::followSource(lab.apvts, S::SingleCoil, S::Humbucker);
        check(near(lab.drive(), 0.0), "never matched: SOURCE moves no DRIVE");
    }
    driveMatch::remember(-20.04f);
    check(driveMatch::remembered() && near(*driveMatch::remembered(), -20.0), "remembered: -20 dBFS");
    {
        Lab lab;
        check(near(lab.drive(), 13.0), "a new instance (single coil): DRIVE +13 dB");
        lab.setSource(S::Humbucker);
        driveMatch::followSource(lab.apvts, S::SingleCoil, S::Humbucker);
        check(near(lab.drive(), 18.6), "switched to humbucker: +18.6 dB");
        lab.setSource(S::Line);
        driveMatch::followSource(lab.apvts, S::Humbucker, S::Line);
        check(near(lab.drive(), 16.0), "to buffered: +16 dB");
        driveMatch::setDrive(lab.apvts, 12.0f);
        lab.setSource(S::SingleCoil);
        driveMatch::followSource(lab.apvts, S::Line, S::SingleCoil);
        check(near(lab.drive(), 9.0), "turned by ear to +12 dB, then to single coil: +9 dB, the player's turn kept");
    }
    driveMatch::remember(-40.0f);
    {
        Lab lab;
        check(near(lab.drive(), 24.0), "a very quiet guitar (-40 dBFS, +33 dB needed): DRIVE at its +24 dB end");
        lab.setSource(S::Humbucker);
        driveMatch::followSource(lab.apvts, S::SingleCoil, S::Humbucker);
        check(near(lab.drive(), 24.0), "and to humbucker: stays at the end");
    }
    driveMatch::remember(std::nullopt);
    check(!driveMatch::remembered(), "forgotten (Undo of the first match)");
    {
        Lab lab;
        check(near(lab.drive(), 0.0), "a new instance after: DRIVE 0 dB");
    }
}

}  // namespace

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    const tools::Sandbox sandbox;  // not your 60 Cycle folder
    checkListener();
    checkLevels();
    checkComputer();
    return tools::finish();
}

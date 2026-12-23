#include "DriveMatch.h"

#include <cmath>

#include "LabParameters.h"
#include "MakerFolder.h"

// ---- the listener

void MatchListener::feed(float peak, double seconds) {
    if (state() == State::done) return;
    now += seconds;
    const float db = peak > 1e-5f ? juce::Decibels::gainToDecibels(peak) : -100.0f;
    if (db >= kClipDb) {  // a clipped peak: how loud is unknown, so it starts over
        heard = 0.0;
        loudest = -100.0f;
        clipUntil = now + kClipShown;
        playing = false;
        played = true;
        return;
    }
    playing = db > kPlayingDb;
    if (playing) {
        heard += seconds;
        loudest = juce::jmax(loudest, db);
        played = true;
    } else if (!played) {
        quiet += seconds;
    }
}

MatchListener::State MatchListener::state() const {
    if (heard >= kNeeded && loudest > -100.0f) return State::done;
    if (now < clipUntil) return State::clipping;
    if (playing) return State::listening;
    return played ? State::paused : State::waiting;
}

std::optional<float> MatchListener::loudestDb() const {
    if (loudest <= -100.0f) return std::nullopt;
    return loudest;
}

// ---- the match

namespace driveMatch {

namespace {
const juce::String kLevel = "loudestPlayingDbfs";

// Every lab's instances read and write it.
std::unique_ptr<juce::PropertiesFile> settings() { return makerSettings("DriveMatch"); }

juce::RangedAudioParameter* driveParam(juce::AudioProcessorValueTreeState& apvts) {
    return apvts.getParameter(params::id::drive);
}
}  // namespace

pedal::Source sourceOf(juce::AudioProcessorValueTreeState& apvts) {
    const auto* p = apvts.getParameter(params::id::source);
    return params::toSource(p == nullptr ? 1 : juce::roundToInt(p->convertFrom0to1(p->getValue())));
}

float targetDb(pedal::Source s) {
    switch (s) {
        case pedal::Source::Line: return -4.0f;
        case pedal::Source::SingleCoil: return -7.0f;
        case pedal::Source::Humbucker: return -1.4f;
    }
    return -7.0f;
}

juce::String targetName(pedal::Source s) {
    switch (s) {
        case pedal::Source::Line: return "a buffered guitar";
        case pedal::Source::SingleCoil: return "a vintage single coil";
        case pedal::Source::Humbucker: return "a vintage humbucker";
    }
    return {};
}

std::optional<float> remembered() {
    const auto value = settings()->getValue(kLevel);
    if (value.isEmpty()) return std::nullopt;
    return value.getFloatValue();
}

void remember(std::optional<float> levelDb) {
    auto s = settings();
    if (levelDb) s->setValue(kLevel, juce::String(*levelDb, 1));
    else s->removeValue(kLevel);
    s->saveIfNeeded();
}

juce::Range<float> driveRange(juce::AudioProcessorValueTreeState& apvts) {
    const auto* p = driveParam(apvts);
    if (p == nullptr) return {};
    const auto& range = p->getNormalisableRange();
    return {range.start, range.end};
}

namespace {
// `db` in DRIVE's range and its 0.1 dB steps.
float within(juce::AudioProcessorValueTreeState& apvts, float db) {
    return driveRange(apvts).clipValue(std::round(db * 10.0f) / 10.0f);
}
}  // namespace

float drive(juce::AudioProcessorValueTreeState& apvts) {
    const auto* p = driveParam(apvts);
    return p == nullptr ? 0.0f : p->convertFrom0to1(p->getValue());
}

float setDrive(juce::AudioProcessorValueTreeState& apvts, float db) {
    if (driveParam(apvts) == nullptr) return 0.0f;
    const float value = within(apvts, db);
    params::set(apvts, params::id::drive, value);
    return value;
}

bool startMatched(juce::AudioProcessorValueTreeState& apvts) {
    auto* p = driveParam(apvts);
    const auto level = remembered();
    if (p == nullptr || !level) return false;
    // no gesture: no host is there yet, nor a player
    p->setValueNotifyingHost(p->convertTo0to1(within(apvts, driveFor(*level, sourceOf(apvts)))));
    return true;
}

void followSource(juce::AudioProcessorValueTreeState& apvts, pedal::Source from, pedal::Source to) {
    if (from == to || driveParam(apvts) == nullptr || !remembered()) return;
    setDrive(apvts, drive(apvts) + targetDb(to) - targetDb(from));
}

}  // namespace driveMatch

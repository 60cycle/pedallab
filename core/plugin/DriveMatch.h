// Matching DRIVE to the player's guitar (DriveMatchPanel.h, from the gear or a click on the
// display's IN): a few seconds of playing are heard, and DRIVE is set so the loudest of it hits the
// circuit at the level of the pickup SOURCE names. How loud the guitar comes in is the interface's
// gain, which belongs to the computer, so it is kept per computer, for every lab: a new instance
// starts matched for its SOURCE, and switching SOURCE moves DRIVE by the difference between the
// pickups' levels.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>

#include "Source.h"

// Hears the playing, fed the input's peak frame by frame: counts the time something is played
// (not the pauses), keeps the loudest peak, and starts over when the input clips, as a clipped peak
// says nothing of how loud the guitar is.
class MatchListener {
public:
    static constexpr double kNeeded = 5.0;       // seconds of playing it takes
    static constexpr float kPlayingDb = -50.0f;  // a frame louder than this is playing
    static constexpr float kClipDb = -0.5f;      // a frame this loud: the interface clips
    static constexpr double kClipShown = 2.5;    // seconds a clip is reported

    enum class State {
        waiting,    // nothing played yet
        listening,  // playing now
        paused,     // played, not now
        clipping,   // clipped a moment ago: starts over
        done,       // heard enough
    };

    // A frame's peak (1 = full scale), `seconds` long. Ignored once done.
    void feed(float peak, double seconds);
    State state() const;
    double progress() const { return juce::jmin(1.0, heard / kNeeded); }  // 0..1
    std::optional<float> loudestDb() const;  // dBFS; none before anything is played
    double waited() const { return quiet; }  // seconds with nothing played, before anything is
    void restart() { *this = MatchListener(); }

private:
    double now = 0.0, heard = 0.0, quiet = 0.0, clipUntil = -1.0;
    float loudest = -100.0f;
    bool playing = false, played = false;
};

namespace driveMatch {

// How hard the loudest playing hits a pedal at its input, by SOURCE, in dB re 1 V (full scale at
// DRIVE 0 dB): a vintage single coil about 0.45 V, a buffered guitar about 0.63 V, a vintage
// humbucker about 0.85 V, as published (Elliott Sound Products, 2021: chords peaking at 0.45 V on
// single coils, 0.85 V on a humbucker). What the match hears is the player's loud playing, not
// their hardest: digging in later goes above it, as with a real guitar.
float targetDb(pedal::Source s);
// The pickup it names, for the words: "a vintage single coil".
juce::String targetName(pedal::Source s);

// What this computer remembers: the loudest playing heard, in dBFS as it came in. None if it was
// never matched (or in the tools' own folder, Sandbox.h).
std::optional<float> remembered();
void remember(std::optional<float> levelDb);  // none: forget

// The DRIVE that brings `levelDb` to `source`'s level, in dB, outside DRIVE's range too.
inline float driveFor(float levelDb, pedal::Source source) { return targetDb(source) - levelDb; }
// SOURCE now.
pedal::Source sourceOf(juce::AudioProcessorValueTreeState& apvts);
// DRIVE's range, in dB.
juce::Range<float> driveRange(juce::AudioProcessorValueTreeState& apvts);
float drive(juce::AudioProcessorValueTreeState& apvts);  // now, in dB
// Sets DRIVE within its range, as one gesture (message thread); returns what it set.
float setDrive(juce::AudioProcessorValueTreeState& apvts, float db);

// A new instance: DRIVE matched for its SOURCE, if this computer remembers a level (true then).
bool startMatched(juce::AudioProcessorValueTreeState& apvts);
// The player switched SOURCE: with a level remembered, DRIVE moves by the difference between the
// two pickups' levels.
void followSource(juce::AudioProcessorValueTreeState& apvts, pedal::Source from, pedal::Source to);

}  // namespace driveMatch

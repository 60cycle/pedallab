// The Guts panel's engine side, for dialing a model in by ear (see DevPanel): the current
// model with its pedal travel and part values changed. Keeps the changes in the plugin state
// (per model; a saved project and a preset hold every value), measures what they give in
// the background, and hands the audio thread the tuned model to build its pedal curve from. No
// extra CPU while playing.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <mutex>

#include "Measure.h"
#include "PartTweaks.h"
#include "WahModel.h"

// What the Guts panel changed, per value: NaN where the model's own value holds.
struct DevTweaks {
    static constexpr double kModel = NAN;  // not changed: the model's own value
    double taper = kModel, heel = kModel, toe = kModel;
    std::array<double, wah::kMaxParts> parts{kModel, kModel, kModel, kModel};
    bool any() const;
};

// The resonance the tuned model gives (stock Q and Range, Original response).
struct DevReadout {
    wah::PeakInfo heel, mid, toe;
    bool valid = false, measuring = false;
    bool noOperatingPoint = false;  // the part values give the circuit no DC operating point
};

class DevTuning : private juce::Timer, private juce::AsyncUpdater {
public:
    // `state`: the plugin state the tweaks live in (a "dev" child, one node per model id).
    explicit DevTuning(juce::ValueTree& state);
    ~DevTuning() override;
    // Stops measuring and the settle timer. The processor calls it first when it goes away.
    void shutdown();

    // Set by the processor (message thread).
    std::function<void()> onPartsSettled;  // part values stopped changing: rebuild the circuit if needed
    std::function<void()> onStateChanged;  // the tweaks in the plugin state changed

    // ---- message thread ----
    void setModel(const wah::WahModel& model) { model_ = &model; }  // the model the tweaks are for
    DevTweaks tweaks() const;
    // Travel changes apply at once, part values once they stop changing for a moment (the
    // circuit is rebuilt then, which clicks).
    void setTweaks(const DevTweaks& t);
    wah::PartValues parts() const;  // in effect (the model's where not changed)
    // The model with the tweaks applied: travel, taper, and the peak table (measured, when part
    // values changed). Name, knob and the rest are the model's.
    const wah::WahModel& tuned() const { return uiModel; }
    // Rebuilds tuned() from the model, the tweaks and the measured table, and hands it to the
    // audio thread.
    void refresh();
    void measure();  // the readout (and the peak table, for changed parts); one running stops
    DevReadout readout() const;
    juce::String summary() const;  // the values in effect, as text to paste back

    // The values in effect for `model` with `changed` (its node; invalid: none changed): parts
    // (by their keys), taper, heel and toe.
    static juce::NamedValueSet valuesIn(const wah::WahModel& model, const juce::ValueTree& changed);

    // ---- audio thread ----
    // The tuned model, if it changed since the last call; false if not (or busy: next time).
    bool takeTuned(wah::WahModel& out);

private:
    static DevTweaks tweaksIn(const wah::WahModel& model, const juce::ValueTree& node);
    static wah::PartValues partsFor(const wah::WahModel& model, const DevTweaks& t);
    // `base` with the travel `t` and parts `p` give: taper, heel and toe.
    static wah::WahModel withTravel(const wah::WahModel& base, const DevTweaks& t, const wah::PartValues& p);

    void timerCallback() override;
    void handleAsyncUpdate() override;  // a measurement finished

    juce::ValueTree& state;
    const wah::WahModel* model_;
    wah::WahModel uiModel;  // message thread

    wah::WahModel pendingTune;  // message -> audio, under tuneLock
    std::mutex tuneLock;
    std::atomic<bool> tunePending{false};

    std::atomic<int> generation{0};  // a measurement stops when it changes
    mutable std::mutex resultLock;   // the measurement's results:
    DevReadout readout_;
    std::array<double, 16> measuredPeaks{};
    const wah::WahModel* measuredModel = nullptr;
    wah::PartValues measuredParts{};

    juce::ThreadPool pool{1};  // last: its thread stops before the rest goes
};

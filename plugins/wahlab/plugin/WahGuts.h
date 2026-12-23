// The Guts panel's engine side, for dialing a model in by ear (see WahGutsPanel): the current
// model with its pedal travel and part values changed. Keeps the travel in the plugin state, in
// the node the part values have there (PartTweaks: per model; a saved project and a preset hold
// every value), measures what they give in the background, and hands the audio thread the tuned
// model to build its pedal curve from. No extra CPU while playing.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

#include "Measure.h"
#include "PartTweaks.h"
#include "WahModel.h"

// The resonance the tuned model gives (stock Q and Range, Original response).
struct GutsReadout {
    wah::PeakInfo heel, mid, toe;
    bool valid = false, measuring = false;
    bool noOperatingPoint = false;  // the part values give the circuit no DC operating point
};

class WahGuts : private juce::Timer, private juce::AsyncUpdater {
public:
    // `state`: the plugin state the travel lives in (a "guts" child, one node per model id), beside
    // the part values of `partValues`, which the processor keeps on the same model as this.
    WahGuts(juce::ValueTree& state, const PartTweaks& partValues);
    ~WahGuts() override;
    // Stops measuring and the settle timer. The processor calls it first when it goes away.
    void shutdown();

    std::function<void()> onStateChanged;  // set by the processor: the travel in the plugin state changed

    // ---- message thread ----
    void setModel(const wah::WahModel& model) { model_ = &model; }  // the model the travel is for
    // The pedal travel (WahModel): the taper's base, and the pot's rotation at heel and at toe.
    enum class Travel { taper, heel, toe };
    bool changed(Travel t) const;  // differs from the model's
    // Applies at once (NaN: back to the model's); the readout follows once it stops changing for a
    // moment. Part values go through PartTweaks: the circuit is rebuilt with them once they stop
    // changing, which clicks.
    void setTravel(Travel t, double value);
    void resetTravel();
    bool anyChanged() const;  // the travel or a part value
    wah::PartValues parts() const;  // in effect (the model's where not changed)
    // The model with the travel and part values applied: travel, taper, and the peak table
    // (measured, when part values changed). Name, knob and the rest are the model's.
    const wah::WahModel& tuned() const { return uiModel; }
    // Rebuilds tuned() from the model, the travel, the part values and the measured table, and
    // hands it to the audio thread.
    void refresh();
    void measure();  // the readout (and the peak table, for changed parts); one running stops
    GutsReadout readout() const;
    juce::String summary() const;  // the values in effect, as text to paste back

    // The values in effect for `model` with `changed` (its node; invalid: none changed): parts
    // (by their keys), taper, heel and toe.
    static juce::NamedValueSet valuesIn(const wah::WahModel& model, const juce::ValueTree& changed);

    // ---- audio thread ----
    // The tuned model, if it changed since the last call; false if not (or busy: next time).
    bool takeTuned(wah::WahModel& out);

private:
    static double travelIn(const juce::ValueTree& node, Travel t);  // NaN if not changed
    // `base` with the travel in `node` and parts `p`: taper, heel and toe.
    static wah::WahModel withTravel(const wah::WahModel& base, const juce::ValueTree& node, const wah::PartValues& p);
    juce::ValueTree modelNode() const;  // the travel and part values changed for the model

    void timerCallback() override;      // the travel settled: the readout
    void handleAsyncUpdate() override;  // a measurement finished

    juce::ValueTree& state;
    const PartTweaks& partValues;
    const wah::WahModel* model_;
    wah::WahModel uiModel;  // message thread

    wah::WahModel pendingTune;  // message -> audio, under tuneLock
    std::mutex tuneLock;
    std::atomic<bool> tunePending{false};

    std::atomic<int> generation{0};  // a measurement stops when it changes
    mutable std::mutex resultLock;   // the measurement's results:
    GutsReadout readout_;
    std::array<double, 16> measuredPeaks{};
    const wah::WahModel* measuredModel = nullptr;
    wah::PartValues measuredParts{};

    std::unique_ptr<juce::ThreadPool> pool;  // made by the first measure(); last: its thread stops before the rest goes
};

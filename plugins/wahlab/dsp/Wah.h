// Runs any wah model: guitar (or line) source -> the model's circuit -> amp input.
//
// Units: process() takes and returns volts. Copyable (the plugin copies one channel's
// state into the other). Not thread-safe: one instance per audio channel.
#pragma once

#include <optional>

#include "DKCircuit.h"
#include "Source.h"
#include "WahModel.h"

namespace wah {

struct WahConfig {
    Source source = Source::SingleCoil;
    // With a pickup source, undo the pickup response already in a DI recording
    // (see DiCompensation). Off: the input is taken as the pickup's own voltage.
    bool diCompensation = true;
    // Part values (WahModel::parts); the model's own if not set.
    std::optional<PartValues> parts;
};

class Wah {
public:
    void prepare(const WahModel& model, double sampleRate, const WahConfig& config = {});

    // Pedal position: 0 = heel down, 1 = toe down. Applies the model's taper and travel.
    void setPedal(double pedal) { setPot(model_->pedalToPot(pedal)); }
    // Pot position t, 0..1 (see pedal::Pot).
    void setPot(double t);

    // Voicing, on top of the circuit as built (0, 0 = the stock pedal):
    //   q      -1..1: the resistor across the tank scaled by 4^q (lower Q left, higher right)
    //   range  semitones: the tank inductor scaled by 2^(-range / 6), so the sweep moves by
    //          about that interval (f ~ 1 / sqrt(L))
    void setVoicing(double q, double range);
    // The model's extra knob (WahModel::knobName), 0..1; ignored by models without one. Kept
    // across prepare(), like the voicing; the model's knobDefault until set.
    void setKnob(double k);
    // Pot, voicing and extra knob together, with one matrix update (the audio thread's call).
    // The three-argument form leaves the knob where it is. Both need prepare() first.
    void setControls(double t, double q, double range, double knob);
    void setControls(double t, double q, double range) { setControls(t, q, range, knob_); }

    double process(double vin);

    const WahModel& model() const { return *model_; }
    const DKCircuit& circuit() const { return dk; }

private:
    const WahModel* model_ = nullptr;
    DKCircuit dk;
    Pot pot;
    double potT = -1.0;
    void applyPot(double t);
    void applyVoicing(double q, double range);
    void applyKnob(double k);
    Pot knob;
    double knob_ = -1.0;  // < 0: not set, use the model's knobDefault
    int qResistor = -1, tank = -1;
    double qOhms = 33e3, tankHenries = 0.0, potOhms = 0.0;
    double q_ = 0.0, range_ = 0.0;
    bool prepared = false;
    bool useComp = false;
    DiCompensation comp;
};

}  // namespace wah

// What a wah model is: its circuit, its pot and how the pedal turns that pot.
//
// A model is plain data plus a function that adds its circuit to a DKCircuit.
// It does not deal with the guitar, the amp or the sample rate: wah::Wah does that
// the same way for every model. Adding a model: see "Adding a wah model" in docs/development.md.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "DKCircuit.h"
#include "Pot.h"

namespace wah {

// The circuit simulator and its parts (core/dsp), used throughout the wah code.
using namespace pedal;

// A part value that can be changed without editing the model (the plugin's dev panel, for
// dialing a model in by ear): its name, the model's value, and the range it may take.
struct PartSpec {
    const char* name = nullptr;  // nullptr: unused slot
    double value = 0.0, min = 0.0, max = 0.0;
    const char* unit = "";
};
inline constexpr int kMaxParts = 4;
using PartValues = std::array<double, kMaxParts>;  // in WahModel::parts order

// What a model's build function returns.
struct CoreCircuit {
    int out = -1;  // output node (before the amp's input load, which the engine adds)
    Pot pot;
    int tank = -1;         // the tank inductor, added variable (the Range control scales it); -1: none
    int qA = -1, qB = -1;  // the nodes across the tank, where the Q resistor is (or would be)
    Pot knob;              // the rheostat of the model's extra knob (WahModel::knobName), if any
    double potOhms = 0.0;  // the pot's resistance, if the part values change it; 0: WahModel::potOhms
};

struct WahModel {
    // Stable key, saved in projects and used on the command line. Never change or reuse one.
    const char* id;
    // Shown to the user.
    const char* name;

    double vcc = 9.0;        // supply voltage
    double potOhms = 100e3;  // total pot (or rheostat) resistance
    // The resistor across the tank inductor that sets the resonance (33k in a Cry Baby), which
    // the Q control scales; 0 = the circuit has none.
    double qOhms = 0.0;
    // Gain after the circuit, so every model plays about as loud as the first (gcb95): the
    // circuits differ by up to ~10 dB. Applied by the plugin, not by Wah (which stays the
    // circuit that SPICE validates). From `wahtool loudness`: a plucked riff, K-weighted,
    // averaged over the pedal's travel; the same within 0.2 dB from 0.05 to 1 V peak.
    double levelTrimDb = 0.0;

    // Pedal (0 = heel, 1 = toe) to pot position t:
    //   rotation r = heelRotation + (toeRotation - heelRotation) * pedal
    //   t = (taperBase^r - 1) / (taperBase - 1), or t = r for taperBase <= 1 (linear)
    // guitarix's "a=k" taper attribute is taperBase = e^k.
    double taperBase = 1.0;
    double heelRotation = 1.0, toeRotation = 0.0;

    // Resonant peak (Hz) at 16 pot positions t = 10^(-3 + k/5), k = 0..15 (1e-3 .. 1),
    // copied from the SPICE sweep: reference/out/<id>/metrics.csv, "line" rows.
    // Only for display. All zero = unknown.
    std::array<double, 16> peakHz{};

    // Adds the circuit. `in`: the input jack (after the guitar), `vcc`: the supply node,
    // `parts`: the values of `parts` below (the model's own, or changed).
    CoreCircuit (*build)(DKCircuit& dk, int in, int vcc, const PartValues& parts);

    // Part values that may be changed (PartSpec), read by build() from `parts`.
    std::array<PartSpec, kMaxParts> parts{};
    // The taper that goes with changed part values (the Bad Horsie's LDR range sets its law);
    // nullptr: taperBase.
    double (*taperFor)(const PartValues& parts) = nullptr;
    // The model whose resonance peakHz follows, when it is not this one's overall peak (the
    // Bad Horsie 2 Contour: the normal mode's); same circuit parts. nullptr: this one.
    const WahModel* resonanceModel = nullptr;

    // Where the Q and Range controls stop, for circuits that oscillate past it (a bigger tank
    // inductor raises their loop gain): the lowest Range in semitones, and the highest Q at a
    // given Range (nullptr: 1, the end of the control). Found with wahtool stability.
    double rangeMin = -12.0;
    double (*qMax)(double range) = nullptr;

    // An extra knob some models have (the Bad Horsie 2 Contour's CONTOUR), shown when knobName
    // is set: a rheostat in the circuit (CoreCircuit::knob, added with addRheostat) of
    // knobOhms * (1 - k) + 1 ohm at knob position k, 0..1 (clockwise = less resistance).
    const char* knobName = nullptr;
    double knobOhms = 0.0;
    double knobDefault = 0.5;

    PartValues defaultParts() const {
        PartValues v{};
        for (int i = 0; i < kMaxParts; ++i) v[(size_t)i] = parts[(size_t)i].value;
        return v;
    }
    int numParts() const {
        int n = 0;
        while (n < kMaxParts && parts[(size_t)n].name != nullptr) ++n;
        return n;
    }

    double pedalToPot(double pedal) const {
        const double r = heelRotation + (toeRotation - heelRotation) * std::clamp(pedal, 0.0, 1.0);
        return taperBase <= 1.0 ? r : (std::pow(taperBase, r) - 1.0) / (taperBase - 1.0);
    }

    // Interpolated peakHz at pot position t; 0 if unknown.
    double peakHzAt(double t) const {
        if (peakHz[0] <= 0.0) return 0.0;
        const double pos = std::clamp((std::log10(std::max(t, 1e-3)) + 3.0) * 5.0, 0.0, 15.0);
        const int k = std::min(14, (int)pos);
        const double f = pos - k;
        return std::exp(std::log(peakHz[(size_t)k]) * (1.0 - f) + std::log(peakHz[(size_t)k + 1]) * f);
    }
};

}  // namespace wah

#include "Fuzz.h"

#include <algorithm>

namespace fuzz {

namespace {
constexpr double kAmpLoad = 1e6;  // amp input impedance at the output jack
}

void Fuzz::prepare(const FuzzModel& model, double fs, const FuzzConfig& cfg) {
    // the model's starting rotations, unless positions were set for this model (or before any)
    if (!positionsSet || (model_ != nullptr && model_ != &model)) {
        std::array<double, kMaxKnobs> start{};
        for (int k = 0; k < kMaxKnobs; ++k) start[(size_t)k] = model.knobs[(size_t)k].rotation;
        pos = positionsFor(model, start, 1.0);
        positionsSet = true;
    }
    model_ = &model;
    dk = DKCircuit();
    prepared = false;
    const int gnd = DKCircuit::ground;
    const int src = dk.addNode(), vcc = dk.addNode();
    dk.addVoltageSource(src, gnd);  // u[0]: signal
    dk.addVoltageSource(vcc, gnd);  // u[1]: supply

    const Guitar guitar = addGuitar(dk, src, cfg.source, true);
    const FuzzCircuit core = model.build(dk, guitar.jack, vcc, cfg.parts.value_or(model.defaultParts()));
    dk.addResistor(core.out, gnd, kAmpLoad);
    dk.addOutput(core.out, gnd);

    pots = {};
    potOhms = {};
    for (int k = 0; k < model.numKnobs(); ++k) {
        pots[(size_t)k] = core.knobs[(size_t)k];
        potOhms[(size_t)k] = model.knobs[(size_t)k].ohms;
    }
    pots[kGuitarVolume] = guitar.volume;
    potOhms[kGuitarVolume] = pickup(cfg.source).volumeOhms;
    for (size_t k = 0; k < pots.size(); ++k) setPot(dk, pots[k], potOhms[k], pos[k]);

    dk.prepare(fs, {0.0, model.vcc});
    prepared = true;
    bias_ = {};
    for (size_t k = 0; k < bias_.size(); ++k)
        if (const Probe& p = core.probes[k]; p.name != nullptr) bias_[k] = {p.name, dk.dcNodeVoltages()[(size_t)p.node]};

    useComp = cfg.source != Source::Line && cfg.diCompensation;
    if (useComp) comp.design(fs, pickup(cfg.source));
}

Positions positionsFor(const FuzzModel& model, const std::array<double, kMaxKnobs>& rotations, double guitarVolume) {
    Positions t{};
    for (int k = 0; k < model.numKnobs(); ++k) t[(size_t)k] = model.knobToPot(k, rotations[(size_t)k]);
    t[kGuitarVolume] = taper(guitarVolume, kAudio);
    return t;
}

void Fuzz::setControls(const std::array<double, kMaxKnobs>& rotations, double guitarVolume) {
    setPositions(positionsFor(*model_, rotations, guitarVolume));
}

void Fuzz::setPositions(const Positions& t) {
    bool moved = false;
    for (size_t k = 0; k < pos.size(); ++k) {
        const double v = std::clamp(t[k], 0.0, 1.0);
        if (v == pos[k]) continue;
        pos[k] = v;
        setPot(dk, pots[k], potOhms[k], v);
        moved = true;
    }
    positionsSet = true;
    if (moved && prepared) dk.updateMatrices();
}

double Fuzz::process(double vin) {
    if (useComp) vin = comp.process(vin);
    const double u[2] = {vin, model_->vcc};
    double y;
    dk.process(u, &y);
    return y;
}

}  // namespace fuzz

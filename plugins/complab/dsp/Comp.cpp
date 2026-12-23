#include "Comp.h"

#include <algorithm>
#include <cmath>

namespace comp {

namespace {
constexpr double kAmpLoad = 1e6;  // amp input impedance at the output jack
}

void Comp::prepare(const CompModel& model, double fs, const CompConfig& cfg) {
    // the model's starting rotations, unless positions were set for this model (or before any)
    if (!positionsSet || (model_ != nullptr && model_ != &model)) {
        pos = positionsFor(model, startRotations(model.knobs));
        positionsSet = true;
    }
    model_ = &model;
    parts = cfg.parts.value_or(model.defaultParts());
    dk = DKCircuit();
    prepared = false;
    const int gnd = DKCircuit::ground;
    const int src = dk.addNode(), vcc = dk.addNode();
    dk.addVoltageSource(src, gnd);  // u[0]: signal
    dk.addVoltageSource(vcc, gnd);  // u[1]: supply

    const Guitar guitar = addGuitar(dk, src, cfg.source);
    const CompCircuit core = model.build(dk, guitar.jack, vcc, parts);
    dk.addResistor(core.out, gnd, kAmpLoad);
    dk.addOutput(core.out, gnd);
    dk.addOutput(core.control, core.controlRef);

    pots = core.knobs;
    for (size_t k = 0; k < pots.size(); ++k) setPot(dk, pots[k], model.knobs[k].ohms, pos[k]);

    // the cell starts dark: at rest its LED carries nanoamps
    optical = core.optical;
    if (optical.cell >= 0) {
        cell.prepare(optical.params, fs);
        dk.setConductance(optical.cell, cell.conductance());
    }
    dk.prepare(fs, {0.0, model.vcc});
    prepared = true;
    const auto& dc = dk.dcNodeVoltages();
    const auto volts = [&dc, gnd](int node) { return node == gnd ? 0.0 : dc[(size_t)node]; };
    control = optical.cell >= 0 ? cell.conductance() : volts(core.control) - volts(core.controlRef);
    restGain = model.gain(control, parts);
    bias_ = {};
    for (size_t k = 0; k < bias_.size(); ++k)
        if (const Probe& p = core.probes[k]; p.name != nullptr) bias_[k] = {p.name, volts(p.node)};

    input.prepare(fs, cfg.source, cfg.diCompensation);
}

Positions positionsFor(const CompModel& model, const std::array<double, kMaxKnobs>& rotations) {
    Positions t{};
    for (size_t k = 0; k < t.size(); ++k)
        if (model.knobs[k].name != nullptr) t[k] = model.knobs[k].toPot(rotations[k]);
    return t;
}

void Comp::setControls(const std::array<double, kMaxKnobs>& rotations) { setPositions(positionsFor(*model_, rotations)); }

void Comp::setPositions(const Positions& t) {
    bool moved = false;
    for (size_t k = 0; k < pos.size(); ++k) {
        const double v = std::clamp(t[k], 0.0, 1.0);
        if (v == pos[k]) continue;
        pos[k] = v;
        if (prepared) setPot(dk, pots[k], model_->knobs[k].ohms, v);
        moved = true;
    }
    positionsSet = true;
    if (moved && prepared) dk.updateMatrices();
}

double Comp::process(double vin) {
    vin = input.process(vin);
    const double u[2] = {vin, model_->vcc};
    double y[2];
    dk.process(u, y);
    control = y[1];
    if (optical.cell >= 0) {
        cell.step(control / optical.ohms);
        control = cell.conductance();
        dk.setConductance(optical.cell, control);
    }
    return y[0];
}

double Comp::reductionDb() const {
    const double ratio = restGain / std::max(model_->gain(control, parts), 1e-4 * restGain);
    return std::max(0.0, 20.0 * std::log10(ratio));
}

}  // namespace comp

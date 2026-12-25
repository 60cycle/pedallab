#include "Reverb.h"

#include <algorithm>

namespace reverb {

namespace {
constexpr double kAmpLoad = 1e6;  // amp input impedance at the output jack
// The pan's output lead: a short screened cable's capacitance at the recovery stage's input.
constexpr double kReturnCable = 100e-12;
}  // namespace

void Reverb::prepare(const ReverbModel& model, double fs, const ReverbConfig& cfg) {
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
    const int src = dk.addNode(), vcc = dk.addNode(), emf = dk.addNode();
    dk.addVoltageSource(src, gnd);  // u[0]: signal
    dk.addVoltageSource(vcc, gnd);  // u[1]: supply
    dk.addVoltageSource(emf, gnd);  // u[2]: what the springs induce in the output coil

    const Guitar guitar = addGuitar(dk, src, cfg.source);
    const ReverbCircuit core = model.build(dk, guitar.jack, vcc, parts);
    dk.addResistor(core.out, gnd, kAmpLoad);
    dk.addOutput(core.out, gnd);

    // The pan's input coil: its resistance, where the current is read, then its inductance.
    const int coilIn = dk.addNode();
    sendOhms = model.input.ohms;
    dk.addResistor(core.send, coilIn, sendOhms);
    dk.addInductor(coilIn, core.sendRef, model.input.henries);
    dk.addOutput(core.send, coilIn);
    // Its output coil, in series with the voltage induced in it. A floating return (retRef not
    // ground) would need the source between two nodes: none of the models has one.
    const int coilOut = dk.addNode();
    dk.addResistor(emf, coilOut, model.output.ohms);
    dk.addInductor(coilOut, core.ret, model.output.henries);
    dk.addCapacitor(core.ret, core.retRef, kReturnCable);
    dk.addOutput(core.ret, core.retRef);

    pots = core.knobs;
    for (size_t k = 0; k < pots.size(); ++k) setPot(dk, pots[k], model.knobs[k].ohms, pos[k]);

    dk.prepare(fs, {0.0, model.vcc, 0.0});
    prepared = true;
    const auto& dc = dk.dcNodeVoltages();
    bias_ = {};
    for (size_t k = 0; k < bias_.size(); ++k)
        if (const Probe& p = core.probes[k]; p.name != nullptr) bias_[k] = {p.name, dc[(size_t)p.node]};

    tank.prepare(fs, pan, model.input, model.output);
    amps = volts = returned = 0.0;
    input.prepare(fs, cfg.source, cfg.diCompensation);
}

Positions positionsFor(const ReverbModel& model, const std::array<double, kMaxKnobs>& rotations) {
    Positions t{};
    for (size_t k = 0; k < t.size(); ++k)
        if (model.knobs[k].name != nullptr) t[k] = model.knobs[k].toPot(rotations[k]);
    return t;
}

void Reverb::setControls(const std::array<double, kMaxKnobs>& rotations) { setPositions(positionsFor(*model_, rotations)); }

void Reverb::setPositions(const Positions& t) {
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

void Reverb::setPan(int index) {
    pan = std::clamp(index, 0, (int)pans().size() - 1);
    if (prepared) tank.setPan(pan);
}

double Reverb::processCircuit(double vin, double emf) {
    vin = input.process(vin);
    const double u[3] = {vin, model_->vcc, emf};
    double y[3];
    dk.process(u, y);
    amps = y[1] / sendOhms;
    returned = y[2];
    return y[0];
}

double Reverb::process(double vin) {
    const double out = processCircuit(vin, volts);
    volts = tank.process(amps);  // the next sample's: the springs answer no sooner
    return out;
}

}  // namespace reverb

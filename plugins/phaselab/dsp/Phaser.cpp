#include "Phaser.h"

#include <algorithm>
#include <stdexcept>
#include <vector>

namespace phase {

namespace {
constexpr double kAmpLoad = 1e6;   // amp input impedance at the output jack
constexpr double kKickVolts = 1.0;  // LfoCircuit::kick, for the first sample

bool inCircuit(const Pot& p) { return p.wiperToA >= 0 || p.wiperToB >= 0; }
}  // namespace

Positions positionsFor(const PhaseModel& model, const std::array<double, kMaxKnobs>& rotations) {
    Positions t{};
    for (int k = 0; k < kMaxKnobs; ++k)
        t[(size_t)k] = model.hasKnob(k) ? model.knobToPot(k, rotations[(size_t)k]) : 0.5;
    return t;
}

void Phaser::prepare(const PhaseModel& model, double fs, const PhaserConfig& cfg) {
    // the model's starting rotations, unless positions were set for this model (or before any)
    if (!positionsSet || (model_ != nullptr && model_ != &model)) {
        std::array<double, kMaxKnobs> start{};
        for (int k = 0; k < kMaxKnobs; ++k) start[(size_t)k] = model.knobs[(size_t)k].rotation;
        pos = positionsFor(model, start);
        positionsSet = true;
    }
    model_ = &model;
    prepared = false;
    const PartValues parts = cfg.parts.value_or(model.defaultParts());
    const int gnd = DKCircuit::ground;

    // The LFO: its supply, then the kick if the model has one (LfoCircuit::kick).
    lfo = DKCircuit();
    const int lvcc = lfo.addNode();
    lfo.addVoltageSource(lvcc, gnd);
    sweep = model.buildLfo(lfo, lvcc, parts);
    if (lfo.numInputs() > (int)lfoU.size()) throw std::logic_error("an LFO has a supply and a kick, no more inputs");
    numControls = 0;
    while (numControls < kMaxControls && sweep.outputs[(size_t)numControls] > 0) ++numControls;
    for (int k = 0; k < numControls; ++k) lfo.addOutput(sweep.outputs[(size_t)k], gnd);

    // The audio circuit: signal, supply, then a source on each control node.
    audio = DKCircuit();
    const int src = audio.addNode(), vcc = audio.addNode();
    audio.addVoltageSource(src, gnd);
    audio.addVoltageSource(vcc, gnd);
    const Guitar guitar = addGuitar(audio, src, cfg.source);
    core = model.build(audio, guitar.jack, vcc, parts);
    for (int k = 0; k < numControls; ++k) audio.addVoltageSource(core.controls[(size_t)k], gnd);
    audio.addResistor(core.out, gnd, kAmpLoad);
    audio.addOutput(core.out, gnd);
    applyPots();

    lfoU = {model.vcc, 0.0};
    lfo.prepare(fs, std::vector<double>(lfoU.begin(), lfoU.begin() + lfo.numInputs()));
    for (int k = 0; k < numControls; ++k) lfoY[(size_t)k] = lfo.dcNodeVoltages()[(size_t)sweep.outputs[(size_t)k]];
    u = {0.0, model.vcc};
    for (int k = 0; k < numControls; ++k) u[(size_t)(2 + k)] = held ? (*held)[(size_t)k] : lfoY[(size_t)k];
    audio.prepare(fs, std::vector<double>(u.begin(), u.begin() + audio.numInputs()));
    if (sweep.kick >= 0) lfoU[(size_t)sweep.kick] = kKickVolts;
    prepared = true;

    bias_ = {};
    for (size_t k = 0; k < kMaxProbes; ++k) {
        if (const Probe& p = core.probes[k]; p.name != nullptr)
            bias_[k] = {p.name, audio.dcNodeVoltages()[(size_t)p.node]};
        if (const Probe& p = sweep.probes[k]; p.name != nullptr)
            bias_[kMaxProbes + k] = {p.name, lfo.dcNodeVoltages()[(size_t)p.node]};
    }

    useComp = cfg.source != Source::Line && cfg.diCompensation;
    if (useComp) comp.design(fs, pickup(cfg.source));
}

// The pots and the switch, into the circuits' variable resistors (no matrix update).
void Phaser::applyPots() {
    for (int k = 0; k < kMaxKnobs; ++k) {
        if (!model_->hasKnob(k)) continue;
        const double ohms = model_->knobs[(size_t)k].ohms;
        setPot(audio, core.knobs[(size_t)k], ohms, pos[(size_t)k]);
        setPot(lfo, sweep.knobs[(size_t)k], ohms, pos[(size_t)k]);
    }
    if (core.mode >= 0) audio.setResistor(core.mode, core.modeOhms[(size_t)mode_]);
}

void Phaser::setControls(const std::array<double, kMaxKnobs>& rotations) {
    setPositions(positionsFor(*model_, rotations));
}

void Phaser::setPositions(const Positions& t) {
    bool audioMoved = false, lfoMoved = false;
    for (size_t k = 0; k < pos.size(); ++k) {
        const double v = std::clamp(t[k], 0.0, 1.0);
        if (v == pos[k]) continue;
        pos[k] = v;
        if (model_ == nullptr || !model_->hasKnob((int)k)) continue;
        const double ohms = model_->knobs[k].ohms;
        setPot(audio, core.knobs[k], ohms, v);
        setPot(lfo, sweep.knobs[k], ohms, v);
        audioMoved |= inCircuit(core.knobs[k]);
        lfoMoved |= inCircuit(sweep.knobs[k]);
    }
    positionsSet = true;
    if (!prepared) return;
    if (audioMoved) audio.updateMatrices();
    if (lfoMoved) lfo.updateMatrices();
}

void Phaser::setMode(int position) {
    position = std::clamp(position, 0, 1);
    if (position == mode_) return;
    mode_ = position;
    if (!prepared || core.mode < 0) return;
    audio.setResistor(core.mode, core.modeOhms[(size_t)mode_]);
    audio.updateMatrices();
}

double Phaser::process(double vin) {
    if (useComp) vin = comp.process(vin);
    if (numControls > 0) {
        lfo.process(lfoU.data(), lfoY.data());
        if (sweep.kick >= 0) lfoU[(size_t)sweep.kick] = 0.0;
    }
    u[0] = vin;
    for (int k = 0; k < numControls; ++k) u[(size_t)(2 + k)] = held ? (*held)[(size_t)k] : lfoY[(size_t)k];
    double y;
    audio.process(u.data(), &y);
    return y;
}

}  // namespace phase

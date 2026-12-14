#include "Wah.h"

#include <algorithm>
#include <cmath>

namespace wah {

namespace {
constexpr double kAmpLoad = 1e6;  // amp input impedance at the output jack
constexpr double kOpen = 1e30;     // ohms: a variable resistor that is not there
constexpr double kQSpan = 4.0;     // the Q resistor's scale at the ends of the Q control
constexpr double kQReference = 33e3;  // Q resistor to scale for circuits that have none
constexpr double kQNegativeScale = 0.25;  // ... and how much of its negative half they get
}

void Wah::prepare(const WahModel& model, double fs, const WahConfig& cfg) {
    model_ = &model;
    dk = DKCircuit();
    prepared = false;
    const int gnd = DKCircuit::ground;
    const int src = dk.addNode(), vcc = dk.addNode();
    dk.addVoltageSource(src, gnd);  // u[0]: signal
    dk.addVoltageSource(vcc, gnd);  // u[1]: supply

    int in = src;
    const PickupModel pu = pickup(cfg.source);
    const bool hasPickup = cfg.source != Source::Line;
    if (hasPickup) {
        const int p1 = dk.addNode();
        in = dk.addNode();
        dk.addResistor(src, p1, pu.r);
        dk.addInductor(p1, in, pu.l);
        dk.addCapacitor(in, gnd, pu.c);
    }

    const CoreCircuit core = model.build(dk, in, vcc, cfg.parts ? *cfg.parts : model.defaultParts());
    pot = core.pot;
    potOhms = core.potOhms > 0.0 ? core.potOhms : model.potOhms;
    knob = core.knob;
    applyKnob(knob_ < 0.0 ? model.knobDefault : knob_);
    // Q: an extra resistor across the tank (open at stock), in parallel with the model's own
    // Q resistor if it has one. Range: the tank inductor itself.
    tank = core.tank;
    tankHenries = tank >= 0 ? dk.inductance(tank) : 0.0;
    qOhms = model.qOhms > 0.0 ? model.qOhms : kQReference;
    qResistor = core.qA >= 0 ? dk.addResistor(core.qA, core.qB, kOpen, true) : -1;
    dk.addResistor(core.out, gnd, kAmpLoad);
    dk.addOutput(core.out, gnd);

    potT = -1.0;
    setPot(0.5);
    dk.prepare(fs, {0.0, model.vcc});
    prepared = true;
    const double q = q_, range = range_;
    q_ = range_ = 0.0;
    setVoicing(q, range);  // after prepare: the inductor's change needs the sample rate

    useComp = hasPickup && cfg.diCompensation;
    if (useComp) comp.design(fs, pu);
}

void Wah::setPot(double t) {
    t = std::clamp(t, 0.0, 1.0);
    if (t == potT) return;
    applyPot(t);
    if (prepared) dk.updateMatrices();
}

void Wah::setVoicing(double q, double range) {
    q = std::clamp(q, -1.0, 1.0);
    if (q == q_ && range == range_) return;
    applyVoicing(q, range);
    if (prepared) dk.updateMatrices();
}

void Wah::setKnob(double k) {
    k = std::clamp(k, 0.0, 1.0);
    if (k == knob_) return;
    applyKnob(k);
    if (prepared && knob.wiperToB >= 0) dk.updateMatrices();
}

void Wah::setControls(double t, double q, double range, double k) {
    t = std::clamp(t, 0.0, 1.0);
    q = std::clamp(q, -1.0, 1.0);
    k = std::clamp(k, 0.0, 1.0);
    const bool potMoved = t != potT, voicingMoved = q != q_ || range != range_;
    const bool knobMoved = k != knob_ && knob.wiperToB >= 0;
    if (!potMoved && !voicingMoved && !knobMoved) return;
    if (potMoved) applyPot(t);
    if (voicingMoved) applyVoicing(q, range);
    if (knobMoved) applyKnob(k);
    if (prepared) dk.updateMatrices();
}

void Wah::applyKnob(double k) {
    knob_ = k;
    if (knob.wiperToB >= 0) dk.setResistor(knob.wiperToB, model_->knobOhms * (1.0 - k) + 1.0);
}

void Wah::applyVoicing(double q, double range) {
    q_ = q;
    range_ = range;
    // the model's stable region (see WahModel::rangeMin, qMax)
    range = std::max(range, model_->rangeMin);
    if (model_->qMax) q = std::min(q, model_->qMax(range));
    if (qResistor >= 0) {
        // added conductance so the total across the tank is (1 / qOhms) * 4^-q. A circuit without
        // a Q resistor of its own gets a negative resistance for q > 0, kept weak: some of them
        // (the Boomerang) are close to oscillating already
        double g = (std::pow(kQSpan, -q) - 1.0) / qOhms;
        if (g < 0.0 && model_->qOhms <= 0.0) g *= kQNegativeScale;
        dk.setResistor(qResistor, std::abs(g) < 1e-15 ? kOpen : 1.0 / g);
    }
    if (tank >= 0 && prepared) dk.setInductor(tank, tankHenries * std::pow(2.0, -range / 6.0));
}

void Wah::applyPot(double t) {
    potT = t;
    // +1 ohm keeps both halves non-zero at the end stops (as in the SPICE references).
    const double ohms = potOhms, toB = ohms * t;
    if (pot.wiperToA >= 0) dk.setResistor(pot.wiperToA, ohms - toB + 1.0);
    dk.setResistor(pot.wiperToB, toB + 1.0);
}

double Wah::process(double vin) {
    if (useComp) vin = comp.process(vin);
    const double u[2] = {vin, model_->vcc};
    double y;
    dk.process(u, &y);
    return y;
}

}  // namespace wah

#include "Echo.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace echo {

namespace {
constexpr double kAmpLoad = 1e6;  // amp input impedance at the output jack
// The LFO's step rate: a triangle of a few hertz, whose op-amps flip in a few of these.
constexpr double kLfoRate = 6000.0;
constexpr double kMeanSeconds = 2.0;  // the LFO's swing averaged out, for what the display shows
constexpr double kKickVolts = 1.0;  // LfoCircuit::kick, for its first step
}  // namespace

Positions positionsFor(const EchoModel& model, const std::array<double, kMaxKnobs>& rotations) {
    Positions t{};
    for (int k = 0; k < kMaxKnobs; ++k)
        if (model.hasKnob(k)) t[(size_t)k] = model.knobs[(size_t)k].toPot(rotations[(size_t)k]);
    return t;
}

// The circuits a model builds: Echo's, from the first.
class Echo::Builder final : public EchoPath {
public:
    Builder(Echo& echo, Source s) : e(echo), source(s) { next(); }

    DKCircuit& dk() override { return here().dk; }
    int guitar() override {
        if (e.guitarCircuit >= 0) throw std::logic_error("one guitar");
        e.guitarCircuit = current();
        return addGuitar(dk(), feed({.kind = Feed::kSignal}), source).jack;
    }
    int supply(double volts) override { return feed({.kind = Feed::kFixed, .volts = volts}); }
    void next() override {
        if (e.numCircuits_ >= kMaxCircuits) throw std::logic_error("too many circuits");
        here(e.numCircuits_++) = Circuit{};
    }
    int carry(int from, int node) override {
        if (from < 0 || from >= current()) throw std::logic_error("carry: from an earlier circuit");
        return feed({.kind = Feed::kLink, .from = from, .output = output(from, node), .node = node});
    }
    int fromChip(int k, const BbdParams& p) override {
        chip(k).params = p;
        chip(k).placed = true;
        const int n = dk().addNode();
        dk().addResistor(feed({.kind = Feed::kChip, .from = k}), n, p.outputOhms);
        return n;
    }
    void toChip(int k, int node) override {
        Chip& c = chip(k);
        c.circuit = current();
        c.output = output(current(), node);
        c.node = node;
    }
    int fromTape(int k, const TapeParams& p) override {
        chip(k).tapeParams = p;
        chip(k).placed = true;
        return feed({.kind = Feed::kChip, .from = k});
    }
    void toTape(int k, int node, double ohms) override {
        toChip(k, node);
        chip(k).headOhms = ohms;
    }
    void addCompander(const CompanderPins& pins, double farads) override {
        if (here().rectifier >= 0) throw std::logic_error("one compander half to a circuit");
        here().compander.add(dk(), pins, farads);
        here().rectifier = checked(dk().addOutput(pins.rectifier, pins.ref));
    }
    void setKnob(int role, const Pot& pot) override {
        if (!e.model_->hasKnob(role)) throw std::logic_error("a pot for a knob the model doesn't have");
        e.pots[(size_t)role] = {current(), pot};
    }
    void setOutput(int node) override {
        e.outCircuit = current();
        e.outNode = node;
        dk().addResistor(node, gnd, kAmpLoad);
        e.outIndex = output(current(), node);
    }
    void setDry(int node) override {
        if (current() != e.guitarCircuit) throw std::logic_error("setDry: in the guitar's circuit");
        e.dryNode = node;
        e.dryIndex = output(current(), node);
    }
    void addProbe(const char* name, int node) override {
        if (e.numProbes >= kMaxProbes) throw std::logic_error("too many probes");
        e.probes[(size_t)e.numProbes++] = {name, node, current()};
    }

    int feed(const Feed& f) {
        const int node = dk().addNode(), k = dk().addVoltageSource(node, gnd);
        if (k >= kMaxInputs) throw std::logic_error("too many sources in one circuit");
        here().feeds[(size_t)k] = f;
        here().numInputs = k + 1;
        return node;
    }
    int output(int circuit, int node) { return checked(e.circuits[(size_t)circuit].dk.addOutput(node, gnd)); }

private:
    static int checked(int output) {
        if (output >= kMaxOutputs) throw std::logic_error("too many outputs from one circuit");
        return output;
    }
    Chip& chip(int k) {
        if (k < 0 || k >= kMaxChips) throw std::logic_error("no such chip");
        e.numChips_ = std::max(e.numChips_, k + 1);
        return e.chips[(size_t)k];
    }
    int current() const { return e.numCircuits_ - 1; }
    Circuit& here(int c) { return e.circuits[(size_t)c]; }
    Circuit& here() { return here(current()); }

    Echo& e;
    Source source;
};

void Echo::prepare(const EchoModel& model, double sampleRate, const EchoConfig& cfg) {
    // the model's starting rotations, unless positions were set for this model (or before any)
    if (!positionsSet || (model_ != nullptr && model_ != &model)) {
        pos = positionsFor(model, startRotations(model.knobs));
        positionsSet = true;
    }
    model_ = &model;
    prepared = false;
    fs = sampleRate;
    parts = cfg.parts.value_or(model.defaultParts());
    build(parts, cfg.source);
    for (int k = 0; k < kMaxKnobs; ++k) setPotOf(k);
    settle(fs);

    lfo = DKCircuit();
    lfoCircuit_ = {};
    sweepNow = 0.0;
    lfoEvery = std::max(1, (int)std::lround(fs / kLfoRate));
    lfoCount = 0;
    if (model.buildLfo != nullptr) {
        const int vcc = lfo.addNode();
        lfo.addVoltageSource(vcc, gnd);
        lfoCircuit_ = model.buildLfo(lfo, vcc, parts);
        if (lfoCircuit_.kick != 1 || lfo.numInputs() != 2) throw std::logic_error("an LFO has a supply and a kick");
        lfo.addOutput(lfoCircuit_.out, lfoCircuit_.ref);
        setPot(lfo, lfoCircuit_.depth, model.knobs[kDepth].ohms, pos[kDepth]);
        setContacts();
        lfo.prepare(fs / lfoEvery, {model.lfoVcc, 0.0});
        const auto& dc = lfo.dcNodeVoltages();
        sweepNow = dc[(size_t)lfoCircuit_.out] - dc[(size_t)lfoCircuit_.ref];
        lfoU[0] = model.lfoVcc;
        lfoU[1] = kKickVolts;
    }
    sweepMean = sweepNow;
    if (model.clock != nullptr) hz = model.clock(pos[kTime], sweepNow, parts);
    hzStep = 0.0;
    prepared = true;

    bias_ = {};
    for (int k = 0; k < numProbes; ++k) {
        const Probe& p = probes[(size_t)k];
        bias_[(size_t)k] = {p.name, circuit(p.stage).dcNodeVoltages()[(size_t)p.node]};
    }
    dryRest = circuits[(size_t)guitarCircuit].y[(size_t)dryIndex] = circuit(guitarCircuit).dcNodeVoltages()[(size_t)dryNode];
    input.prepare(fs, cfg.source, cfg.diCompensation);
}

void Echo::build(const PartValues& values, Source source) {
    numCircuits_ = numChips_ = numProbes = 0;
    outCircuit = guitarCircuit = dryNode = -1;
    pots = {};
    probes = {};
    for (Chip& c : chips) c = {};
    Builder path(*this, source);
    model_->build(path, values);
    if (outCircuit < 0 || dryNode < 0) throw std::logic_error("no output, or no dry signal");
    for (int k = 0; k < numChips_; ++k) {
        const Chip& c = chips[(size_t)k];
        if (!c.placed || c.output < 0) throw std::logic_error("a chip without its output or input");
        if ((c.headOhms > 0.0) != (model_->slide != nullptr)) throw std::logic_error("a tape has a slide, a chip a clock");
    }
}

// The circuits' operating points in order, each one's carried nodes at the earlier ones'. A chip's
// output rests at what its input's rest makes it, which a later circuit sets: again, once those
// are known (nothing but the chips leads back, and only capacitors lead on from them).
void Echo::settle(double sampleRate) {
    for (int k = 0; k < numChips_; ++k) {
        Chip& c = chips[(size_t)k];
        if (c.headOhms > 0.0) {
            c.tape.prepare(c.tapeParams, sampleRate, delayAt(pos[kTime]), delayAt(1.0));
            c.tape.setWear(model_->wear(pos[kDepth]));
            continue;
        }
        c.line.prepare(c.params, sampleRate, c.params.centre);
        c.rest = c.line.transfer(c.params.centre);
    }
    for (int round = 0; round < 4; ++round) {
        for (int i = 0; i < numCircuits_; ++i) {
            Circuit& c = circuits[(size_t)i];
            std::vector<double> dc((size_t)c.numInputs, 0.0);
            for (int n = 0; n < c.numInputs; ++n) {
                const Feed& f = c.feeds[(size_t)n];
                switch (f.kind) {
                case Feed::kSignal: break;
                case Feed::kFixed: dc[(size_t)n] = f.volts; break;
                case Feed::kLink: dc[(size_t)n] = circuit(f.from).dcNodeVoltages()[(size_t)f.node]; break;
                case Feed::kChip: dc[(size_t)n] = chips[(size_t)f.from].rest; break;
                }
                c.u[(size_t)n] = dc[(size_t)n];
            }
            if (c.rectifier >= 0) c.compander.prepare(c.dk, sampleRate);
            c.dk.prepare(sampleRate, dc);
        }
        bool settled = true;
        for (int k = 0; k < numChips_; ++k) {
            Chip& c = chips[(size_t)k];
            chipIns[(size_t)k] = circuit(c.circuit).dcNodeVoltages()[(size_t)c.node];
            if (c.headOhms > 0.0) continue;  // the tape gives nothing at rest
            const double rest = c.line.transfer(chipIns[(size_t)k]);
            settled &= std::abs(rest - c.rest) < 1e-9;
            c.rest = rest;
            c.line.prepare(c.params, sampleRate, chipIns[(size_t)k]);
        }
        if (settled) break;
    }
}

void Echo::setPotOf(int role) {
    const KnobPot& p = pots[(size_t)role];
    if (p.circuit >= 0) setPot(circuits[(size_t)p.circuit].dk, p.pot, model_->knobs[(size_t)role].ohms, pos[(size_t)role]);
}

void Echo::setContacts() {
    for (const auto& c : lfoCircuit_.contacts)
        if (c.id >= 0) lfo.setResistor(c.id, mode_ == 0 ? c.up : c.down);
}

void Echo::setControls(const std::array<double, kMaxKnobs>& rotations) { setPositions(positionsFor(*model_, rotations)); }

void Echo::setPositions(const Positions& t) {
    std::array<bool, kMaxCircuits> moved{};
    for (int k = 0; k < kMaxKnobs; ++k) {
        const double v = std::clamp(t[(size_t)k], 0.0, 1.0);
        if (v == pos[(size_t)k]) continue;
        pos[(size_t)k] = v;
        if (!prepared) continue;
        setPotOf(k);
        if (const int c = pots[(size_t)k].circuit; c >= 0) moved[(size_t)c] = true;
        if ((k == kTime || k == kDepth) && model_->slide != nullptr) moveSlide();
        if (k == kDepth && model_->buildLfo != nullptr) {
            setPot(lfo, lfoCircuit_.depth, model_->knobs[kDepth].ohms, v);
            lfo.updateMatrices();
        }
    }
    positionsSet = true;
    for (int c = 0; c < numCircuits_; ++c)
        if (moved[(size_t)c]) circuits[(size_t)c].dk.updateMatrices();
}

void Echo::moveSlide() {
    chips[0].tape.setDelay(model_->slide(pos[kTime], parts));
    chips[0].tape.setWear(model_->wear(pos[kDepth]));
}

void Echo::setMode(int position) {
    position = std::clamp(position, 0, 1);
    if (position == mode_) return;
    mode_ = position;
    if (!prepared || model_->buildLfo == nullptr) return;
    setContacts();
    lfo.updateMatrices();
}

int Echo::lastIterations() const {
    int n = 0;
    for (int c = 0; c < numCircuits_; ++c) n += circuit(c).lastIterations();
    return n;
}

int Echo::lastFactorizations() const {
    int n = 0;
    for (int c = 0; c < numCircuits_; ++c) n += circuit(c).lastFactorizations();
    return n;
}

bool Echo::lastFellBack() const {
    for (int c = 0; c < numCircuits_; ++c)
        if (circuit(c).lastFellBack()) return true;
    return false;
}

// The next step of the LFO, and the clock on its way there from where it is, for the samples until then.
void Echo::sweep() {
    lfoCount = lfoEvery;
    if (model_->clock == nullptr) return;
    if (model_->buildLfo != nullptr) {
        lfo.process(lfoU, &sweepNow);
        lfoU[1] = 0.0;
        sweepMean += (sweepNow - sweepMean) * lfoEvery / (fs * kMeanSeconds);
    }
    const double target = model_->clock(pos[kTime], sweepNow, parts);
    hzStep = (target - hz) / lfoEvery;
}

double Echo::process(double vin) {
    vin = input.process(vin);
    if (lfoCount == 0) sweep();
    --lfoCount;
    hz += hzStep;

    for (int i = 0; i < numCircuits_; ++i) {
        Circuit& c = circuits[(size_t)i];
        for (int n = 0; n < c.numInputs; ++n) {
            const Feed& f = c.feeds[(size_t)n];
            if (f.kind == Feed::kLink)
                c.u[(size_t)n] = circuits[(size_t)f.from].y[(size_t)f.output];
            else if (f.kind == Feed::kChip)
                c.u[(size_t)n] = chipVolts(f.from);
            else if (f.kind == Feed::kSignal)
                c.u[(size_t)n] = vin;
        }
        c.dk.process(c.u.data(), c.y.data());
        if (c.rectifier >= 0) c.compander.step(c.dk, c.y[(size_t)c.rectifier]);
    }
    for (int k = 0; k < numChips_; ++k) {
        Chip& c = chips[(size_t)k];
        chipIns[(size_t)k] = circuits[(size_t)c.circuit].y[(size_t)c.output];
        if (c.headOhms > 0.0)
            c.tape.process(chipIns[(size_t)k] / c.headOhms);
        else
            c.line.process(chipIns[(size_t)k], hz);
    }
    return circuits[(size_t)outCircuit].y[(size_t)outIndex];
}

}  // namespace echo

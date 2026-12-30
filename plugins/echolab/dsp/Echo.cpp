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
        return addGuitar(dk(), feed(kSignalLine), source).jack;
    }
    int supply(double volts) override {
        const int line = kFixedLines + numFixed++;
        const int node = feed(line);  // throws before there are too many
        e.lines[(size_t)line] = volts;
        return node;
    }
    void next() override {
        if (e.numCircuits_ >= kMaxCircuits) throw std::logic_error("too many circuits");
        here(e.numCircuits_++) = Circuit{};
    }
    int carry(int from, int node) override {
        if (from < 0 || from >= current()) throw std::logic_error("carry: from an earlier circuit");
        return feed(output(from, node));
    }
    int fromChip(int k, const BbdParams& p) override {
        chip(k).params = p;
        chip(k).placed = true;
        const int n = dk().addNode();
        dk().addResistor(feed(kChipLines + k), n, p.outputOhms);
        return n;
    }
    void toChip(int k, int node) override { chip(k).in = output(current(), node); }
    int fromTape(int k, const TapeParams& p) override {
        chip(k).tapeParams = p;
        chip(k).placed = true;
        return feed(kChipLines + k);
    }
    void toTape(int k, int node, double ohms) override {
        toChip(k, node);
        chip(k).headOhms = ohms;
    }
    void addCompander(const CompanderPins& pins, double farads) override {
        if (here().rectifier >= 0) throw std::logic_error("one compander half to a circuit");
        here().compander.add(dk(), pins, farads);
        here().rectifier = addOutput(current(), pins.rectifier, pins.ref);
    }
    void setKnob(int role, const Pot& pot) override {
        if (!e.model_->hasKnob(role)) throw std::logic_error("a pot for a knob the model doesn't have");
        e.pots[(size_t)role] = {current(), pot};
    }
    void setOutput(int node) override {
        dk().addResistor(node, gnd, kAmpLoad);
        e.outLine = output(current(), node);
    }
    void setDry(int node) override {
        if (current() != e.guitarCircuit) throw std::logic_error("setDry: in the guitar's circuit");
        e.dryLine = output(current(), node);
    }
    void addProbe(const char* name, int node) override {
        if (e.numProbes >= kMaxProbes) throw std::logic_error("too many probes");
        e.probes[(size_t)e.numProbes++] = {name, node, current()};
    }

private:
    // A source in this circuit that holds what is on `line`: its node.
    int feed(int line) {
        const int node = dk().addNode(), k = dk().addVoltageSource(node, gnd);
        if (k >= kMaxInputs) throw std::logic_error("too many sources in one circuit");
        here().inputs[(size_t)k] = line;
        here().numInputs = k + 1;
        return node;
    }
    // The line of a circuit's node, the same one for all who ask for it.
    int output(int circuit, int node) {
        const Circuit& c = here(circuit);
        const auto end = c.nodes.begin() + c.numOutputs, it = std::find(c.nodes.begin(), end, node);
        return it != end ? outputLines(circuit) + (int)(it - c.nodes.begin()) : addOutput(circuit, node, gnd);
    }
    int addOutput(int circuit, int node, int ref) {
        Circuit& c = here(circuit);
        const int k = c.dk.addOutput(node, ref);
        if (k >= kMaxOutputs) throw std::logic_error("too many outputs from one circuit");
        c.nodes[(size_t)k] = ref == gnd ? node : -1;
        c.numOutputs = k + 1;
        return outputLines(circuit) + k;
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
    int numFixed = 0;  // the fixed voltages' lines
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
    dryRest = lines[(size_t)dryLine];
    input.prepare(fs, cfg.source, cfg.diCompensation);
}

void Echo::build(const PartValues& values, Source source) {
    numCircuits_ = numChips_ = numProbes = 0;
    outLine = guitarCircuit = dryLine = -1;
    lines = {};
    pots = {};
    probes = {};
    for (Chip& c : chips) c = {};
    Builder path(*this, source);
    model_->build(path, values);
    if (outLine < 0 || dryLine < 0) throw std::logic_error("no output, or no dry signal");
    for (int k = 0; k < numChips_; ++k) {
        const Chip& c = chips[(size_t)k];
        if (!c.placed || c.in < 0) throw std::logic_error("a chip without its output or input");
        if ((c.headOhms > 0.0) != (model_->slide != nullptr)) throw std::logic_error("a tape has a slide, a chip a clock");
    }
}

// The circuits' operating points in order, each one's carried nodes at the earlier ones', and all the
// lines at them. A chip's output rests at what its input's rest makes it, which a later circuit sets:
// again, once those are known (nothing but the chips leads back, and only capacitors lead on from them).
void Echo::settle(double sampleRate) {
    for (int k = 0; k < numChips_; ++k) {
        Chip& c = chips[(size_t)k];
        if (c.headOhms > 0.0) {
            c.tape.prepare(c.tapeParams, sampleRate, delayAt(pos[kTime]), delayAt(1.0));
            c.tape.setWear(model_->wear(pos[kDepth]));
            continue;
        }
        c.line.prepare(c.params, sampleRate, c.params.centre);
        c.rest = lines[(size_t)(kChipLines + k)] = c.line.transfer(c.params.centre);
    }
    for (int round = 0; round < 4; ++round) {
        for (int i = 0; i < numCircuits_; ++i) {
            Circuit& c = circuits[(size_t)i];
            std::vector<double> dc;
            for (int n = 0; n < c.numInputs; ++n) dc.push_back(lines[(size_t)c.inputs[(size_t)n]]);
            if (c.rectifier >= 0) c.compander.prepare(c.dk, sampleRate);
            c.dk.prepare(sampleRate, dc);
            for (int n = 0; n < c.numOutputs; ++n)
                if (const int node = c.nodes[(size_t)n]; node >= 0)
                    lines[(size_t)(outputLines(i) + n)] = c.dk.dcNodeVoltages()[(size_t)node];
        }
        bool settled = true;
        for (int k = 0; k < numChips_; ++k) {
            Chip& c = chips[(size_t)k];
            if (c.headOhms > 0.0) continue;  // the tape gives nothing at rest
            const double rest = c.line.transfer(chipIn(k));
            settled &= std::abs(rest - c.rest) < 1e-9;
            c.rest = lines[(size_t)(kChipLines + k)] = rest;
            c.line.prepare(c.params, sampleRate, chipIn(k));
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

    lines[kSignalLine] = vin;
    for (int k = 0; k < numChips_; ++k) lines[(size_t)(kChipLines + k)] = chipVolts(k);
    for (int i = 0; i < numCircuits_; ++i) {
        Circuit& c = circuits[(size_t)i];
        double u[kMaxInputs];
        for (size_t n = 0; n < (size_t)c.numInputs; ++n) u[n] = lines[(size_t)c.inputs[n]];
        c.dk.process(u, &lines[(size_t)outputLines(i)]);
        if (c.rectifier >= 0) c.compander.step(c.dk, lines[(size_t)c.rectifier]);
    }
    for (int k = 0; k < numChips_; ++k) {
        Chip& c = chips[(size_t)k];
        if (c.headOhms > 0.0)
            c.tape.process(chipIn(k) / c.headOhms);
        else
            c.line.process(chipIn(k), hz);
    }
    return lines[(size_t)outLine];
}

}  // namespace echo

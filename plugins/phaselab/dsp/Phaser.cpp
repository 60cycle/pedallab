#include "Phaser.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace phase {

namespace {
constexpr double kAmpLoad = 1e6;   // amp input impedance at the output jack
constexpr double kKickVolts = 1.0;  // LfoCircuit::kick, for the first sample
// A photocell's fixed part (DKCircuit::addConductance): what it is at the DC solve's start.
constexpr double kCellBaseOhms = 100e3;

bool inCircuit(const Pot& p) { return p.wiperToA >= 0 || p.wiperToB >= 0; }
}  // namespace

Positions positionsFor(const PhaseModel& model, const std::array<double, kMaxKnobs>& rotations) {
    Positions t{};
    for (int k = 0; k < kMaxKnobs; ++k)
        t[(size_t)k] = model.hasKnob(k) ? model.knobToPot(k, rotations[(size_t)k]) : 0.5;
    return t;
}

// The audio path a model builds: Phaser's circuits, from the first.
class Phaser::Builder final : public AudioPath {
public:
    explicit Builder(Phaser& p) : ph(p) { start(); }

    DKCircuit& dk() override { return here().dk; }
    int vcc() const override { return ph.stages[(size_t)current].vcc; }
    int stage() const override { return current; }

    int split(int node) override {
        const int from = current;
        start();
        return carry(from, node);
    }
    int carry(int from, int node) override {
        if (from < 0 || from >= current) throw std::logic_error("carry: from an earlier circuit");
        const int out = ph.stages[(size_t)from].dk.addOutput(node, gnd);
        if (out >= kMaxOutputs) throw std::logic_error("too many outputs from one circuit");
        const int n = dk().addNode();
        feed(dk().addVoltageSource(n, gnd), {Feed::kLink, from, out, node});
        return n;
    }
    int later(int key) override {
        const int n = dk().addNode();
        feed(dk().addVoltageSource(n, gnd), {Feed::kReturn, key, -1, 0});
        return n;
    }
    void returnFrom(int key, int node) override {
        for (int s = 0; s < current; ++s)
            for (int i = 0; i < ph.stages[(size_t)s].numInputs; ++i) {
                Feed& f = ph.stages[(size_t)s].feeds[(size_t)i];
                if (f.kind != Feed::kReturn || f.b >= 0 || f.a != key) continue;
                f = {Feed::kReturn, current, dk().addOutput(node, gnd), node};
                if (f.b >= kMaxOutputs) throw std::logic_error("too many outputs from one circuit");
                return;
            }
        throw std::logic_error("returnFrom: no earlier circuit asked for this key");
    }
    void setOutput(int node) override {
        ph.outStage = current;
        ph.outNode = node;
    }
    void addControl(int node) override {
        if (ph.numControls_ >= kMaxControls) throw std::logic_error("too many controls");
        feed(dk().addVoltageSource(node, gnd), {Feed::kControl, ph.numControls_++});
    }
    int addOta(int inPos, int inNeg, int out, const OtaParams& p) override {
        if (ph.numOtas_ >= kMaxOtas) throw std::logic_error("too many OTAs");
        const int id = dk().addOta(inPos, inNeg, out, -1, p);
        ph.otas[(size_t)ph.numOtas_++] = {current, id};
        return id;
    }
    void addCell(int a, int b, const PhotocellParams& params) override { newCell(a, b).params = params; }
    void addVactrol(int a, int b, const VactrolParams& params) override {
        Cell& c = newCell(a, b);
        c.vactrol = true;
        c.vparams = params;
    }
    void setKnob(int role, const Pot& pot) override { ph.addPot(role, current, pot); }
    void addMode(int resistor, double up, double down) override { ph.addContact(current, resistor, up, down); }
    void addProbe(const char* name, int node) override {
        if (ph.numProbes >= kMaxProbes) throw std::logic_error("too many probes");
        ph.probes[(size_t)ph.numProbes++] = {name, node, current};
    }
    // The signal's source, in the first circuit.
    void addSignal(int node) { feed(dk().addVoltageSource(node, gnd), {Feed::kSignal}); }

private:
    Stage& here() { return ph.stages[(size_t)current]; }
    Cell& newCell(int a, int b) {
        if (ph.numCells_ >= kMaxCells) throw std::logic_error("too many photocells");
        Cell& c = ph.cells[(size_t)ph.numCells_++];
        c = Cell{};
        c.stage = current;
        c.id = dk().addConductance(a, b, 1.0 / kCellBaseOhms);
        return c;
    }
    void start() {
        if (ph.numStages_ >= kMaxStages) throw std::logic_error("too many circuits in the audio path");
        current = ph.numStages_++;
        Stage& s = here();
        s = Stage{};
        s.vcc = s.dk.addNode();
        feed(s.dk.addVoltageSource(s.vcc, gnd), {Feed::kSupply});
    }
    void feed(int input, Feed f) {
        if (input >= kMaxInputs) throw std::logic_error("too many sources in one circuit");
        here().feeds[(size_t)input] = f;
        here().numInputs = std::max(here().numInputs, input + 1);
    }

    Phaser& ph;
    int current = 0;
};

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
    numPots = numContacts = 0;
    buildLfo(parts);
    buildAudioPath(parts, cfg.source);
    Moved moved{};  // nothing solved yet: no matrices to update
    for (int k = 0; k < kMaxKnobs; ++k) movePots(k, pos[(size_t)k], moved);
    moveSwitch(moved);

    settleLfo(fs);
    settleStages(fs, model.vcc);
    if (sweep.kick >= 0) lfoU[(size_t)sweep.kick] = kKickVolts;
    prepared = true;
    readProbes();

    useComp = cfg.source != Source::Line && cfg.diCompensation;
    if (useComp) comp.design(fs, pickup(cfg.source));
}

// The LFO: its supply, then the kick if the model has one (LfoCircuit::kick); as its outputs, the
// voltages it gives the audio path; its knobs' pots and its switch's contacts.
void Phaser::buildLfo(const PartValues& parts) {
    lfo = DKCircuit();
    const int vcc = lfo.addNode();
    lfo.addVoltageSource(vcc, gnd);
    sweep = model_->buildLfo(lfo, vcc, parts);
    if (lfo.numInputs() > (int)lfoU.size()) throw std::logic_error("an LFO has a supply and a kick, no more inputs");
    numLfoOutputs = 0;
    while (numLfoOutputs < kMaxControls && sweep.outputs[(size_t)numLfoOutputs] > 0) ++numLfoOutputs;
    for (int k = 0; k < numLfoOutputs; ++k) lfo.addOutput(sweep.outputs[(size_t)k], gnd);
    biasOutput = sweep.bias.a >= 0 ? lfo.addOutput(sweep.bias.a, sweep.bias.b) : -1;
    ledOutput = sweep.led.a >= 0 ? lfo.addOutput(sweep.led.a, sweep.led.b) : -1;
    for (int k = 0; k < kMaxKnobs; ++k)
        if (inCircuit(sweep.knobs[(size_t)k])) addPot(k, kLfo, sweep.knobs[(size_t)k]);
    for (const auto& c : sweep.contacts)
        if (c.id >= 0) addContact(kLfo, c.id, c.up, c.down);
}

// The audio path: the guitar into the first circuit, the model's circuits, the amp on the output;
// then the checks that it meets the LFO as the model says.
void Phaser::buildAudioPath(const PartValues& parts, Source source) {
    numStages_ = numControls_ = numCells_ = numOtas_ = numProbes = 0;
    probes = {};
    outNode = -1;
    {
        Builder path(*this);
        const int src = path.dk().addNode();
        path.addSignal(src);
        const Guitar guitar = addGuitar(path.dk(), src, source);
        model_->build(path, guitar.jack, parts);
    }
    if (numControls_ != numLfoOutputs) throw std::logic_error("the audio path's controls are not the LFO's outputs");
    if ((numOtas_ > 0) != (biasOutput >= 0)) throw std::logic_error("OTAs without the LFO's bias current, or it without them");
    for (int k = 0; k < numCells_; ++k)
        if (cells[(size_t)k].vactrol ? ledOutput < 0 : sweep.lamp < 0)
            throw std::logic_error("a photocell without its light: a vactrol's needs the LFO's LED, another the lamp");
    for (int s = 0; s < numStages_; ++s)
        for (int i = 0; i < stages[(size_t)s].numInputs; ++i)
            if (const Feed& f = stages[(size_t)s].feeds[(size_t)i]; f.kind == Feed::kReturn && f.b < 0)
                throw std::logic_error("a later() node without returnFrom()");
    if (outNode < 0 || outStage != numStages_ - 1) throw std::logic_error("the output is in the last circuit");
    DKCircuit& last = stages[(size_t)outStage].dk;
    last.addResistor(outNode, gnd, kAmpLoad);
    outIndex = last.addOutput(outNode, gnd);
}

void Phaser::addPot(int role, int c, const Pot& pot) {
    if (role < 0 || role >= kMaxKnobs || !model_->hasKnob(role)) throw std::logic_error("a pot for a knob the model doesn't have");
    if (numPots >= (int)pots.size()) throw std::logic_error("too many pots");
    pots[(size_t)numPots++] = {role, c, pot};
}

void Phaser::addContact(int c, int id, double up, double down) {
    if (numContacts >= (int)contacts.size()) throw std::logic_error("too many switch contacts");
    contacts[(size_t)numContacts++] = {c, id, {up, down}};
}

// The LFO's operating point, the lamp at the temperature it keeps there (or the LED's current),
// the cells in its light; the control voltages and the OTAs' bias it gives the audio path.
void Phaser::settleLfo(double fs) {
    lfoU = {model_->lfoSupply(), 0.0};
    const std::vector<double> lfoDc(lfoU.begin(), lfoU.begin() + lfo.numInputs());
    lfo.prepare(fs, lfoDc);
    if (hasLamp()) {
        lamp.prepare(sweep.lampParams, fs);
        settleLamp();
    }
    const auto& dc = lfo.dcNodeVoltages();
    // the current through one of its resistors (LfoCircuit::Current)
    const auto through = [&dc](const LfoCircuit::Current& r) { return (dc[(size_t)r.a] - dc[(size_t)r.b]) / r.ohms; };
    for (int k = 0; k < numLfoOutputs; ++k) lfoY[(size_t)k] = dc[(size_t)sweep.outputs[(size_t)k]];
    for (int k = 0; k < numControls_; ++k) controlVolts[(size_t)k] = held ? held->volts[(size_t)k] : lfoY[(size_t)k];
    if (biasOutput >= 0) setBias(held ? held->biasAmps : through(sweep.bias));
    if (ledOutput >= 0) ledAmps_ = through(sweep.led);
    for (int k = 0; k < numCells_; ++k) {
        Cell& c = cells[(size_t)k];
        if (c.vactrol)
            c.vcell.prepare(c.vparams, fs);
        else
            c.cell.prepare(c.params, fs);
        c.settle(hasLamp() ? lamp.light() : 0.0, ledAmps_);
        stages[(size_t)c.stage].dk.setConductance(c.id, held ? 1.0 / held->cellOhms[(size_t)k] : c.conductance());
    }
}

// The probes' voltages at the operating points: the audio path's, then the LFO's.
void Phaser::readProbes() {
    bias_ = {};
    for (size_t k = 0; k < kMaxProbes; ++k) {
        if (const Probe& p = probes[k]; p.name != nullptr)
            bias_[k] = {p.name, stages[(size_t)p.stage].dk.dcNodeVoltages()[(size_t)p.node]};
        if (const Probe& p = sweep.probes[k]; p.name != nullptr)
            bias_[kMaxProbes + k] = {p.name, lfo.dcNodeVoltages()[(size_t)p.node]};
    }
}

// The audio path's circuits in order, each one's carried nodes at the earlier ones' DC. A node
// returned from a later circuit starts at 0 V; while that circuit's DC differs, again (a few
// rounds: the coupling is weak).
void Phaser::settleStages(double fs, double vcc) {
    for (int round = 0; round < 20; ++round) {
        bool settled = true;
        for (int s = 0; s < numStages_; ++s) {
            Stage& st = stages[(size_t)s];
            std::vector<double> dc((size_t)st.numInputs, 0.0);
            for (int i = 0; i < st.numInputs; ++i) {
                const Feed& f = st.feeds[(size_t)i];
                switch (f.kind) {
                case Feed::kSignal: break;
                case Feed::kSupply: dc[(size_t)i] = vcc; break;
                case Feed::kLink: dc[(size_t)i] = stages[(size_t)f.a].dk.dcNodeVoltages()[(size_t)f.node]; break;
                case Feed::kControl: dc[(size_t)i] = controlVolts[(size_t)f.a]; break;
                case Feed::kReturn: dc[(size_t)i] = round == 0 ? 0.0 : stages[(size_t)f.a].dk.dcNodeVoltages()[(size_t)f.node]; break;
                }
                st.u[(size_t)i] = st.before[(size_t)i] = dc[(size_t)i];
            }
            st.dk.prepare(fs, dc);
        }
        for (int s = 0; s < numStages_; ++s)
            for (int i = 0; i < stages[(size_t)s].numInputs; ++i)
                if (const Feed& f = stages[(size_t)s].feeds[(size_t)i]; f.kind == Feed::kReturn)
                    settled &= std::abs(stages[(size_t)f.a].dk.dcNodeVoltages()[(size_t)f.node] - stages[(size_t)s].u[(size_t)i]) < 1e-9;
        if (settled) break;
    }
    // the later circuits' outputs, as the first sample's returns read them
    for (int s = 0; s < numStages_; ++s)
        for (int i = 0; i < stages[(size_t)s].numInputs; ++i)
            if (const Feed& f = stages[(size_t)s].feeds[(size_t)i]; f.kind == Feed::kReturn)
                stages[(size_t)f.a].y[(size_t)f.b] = stages[(size_t)s].u[(size_t)i];
}

// The lamp's temperature at the LFO's operating point: what its power there keeps it at, the
// power depending on its resistance, the resistance on its temperature. A few rounds settle it
// (each one damps the last's error: about T^0.3 for a filament fed a current).
void Phaser::settleLamp() {
    const std::vector<double> dc(lfoU.begin(), lfoU.begin() + lfo.numInputs());
    for (int it = 0; it < 100; ++it) {
        lfo.setConductance(sweep.lamp, 1.0 / lamp.ohms());
        lfo.solveOperatingPoint(dc);
        const double v = lfo.conductanceVolts(sweep.lamp), before = lamp.kelvin();
        lamp.settle(v * v / lamp.ohms());
        if (std::abs(lamp.kelvin() - before) < 1e-6) break;
    }
    lfo.setConductance(sweep.lamp, 1.0 / lamp.ohms());
    lfo.solveOperatingPoint(dc);
}

// The OTAs' bias current, `amps` in all: an equal share each.
void Phaser::setBias(double amps) {
    biasAmps_ = amps;
    for (int k = 0; k < numOtas_; ++k) {
        const Ota& o = otas[(size_t)k];
        stages[(size_t)o.stage].dk.setOtaBias(o.id, amps / numOtas_);
    }
}

void Phaser::movePots(int role, double t, Moved& moved) {
    for (int i = 0; i < numPots; ++i)
        if (const KnobPot& p = pots[(size_t)i]; p.role == role) {
            setPot(circuit(p.circuit), p.pot, model_->knobs[(size_t)role].ohms, t);
            moved[(size_t)p.circuit] = true;
        }
}

void Phaser::moveSwitch(Moved& moved) {
    for (int i = 0; i < numContacts; ++i) {
        const Contact& c = contacts[(size_t)i];
        circuit(c.circuit).setResistor(c.id, c.ohms[(size_t)mode_]);
        moved[(size_t)c.circuit] = true;
    }
}

void Phaser::updateMoved(const Moved& moved) {
    for (int s = 0; s < numStages_; ++s)
        if (moved[(size_t)s]) stages[(size_t)s].dk.updateMatrices();
    if (moved[kLfo]) lfo.updateMatrices();
}

void Phaser::setControls(const std::array<double, kMaxKnobs>& rotations) {
    setPositions(positionsFor(*model_, rotations));
}

void Phaser::setPositions(const Positions& t) {
    Moved moved{};
    for (size_t k = 0; k < pos.size(); ++k) {
        const double v = std::clamp(t[k], 0.0, 1.0);
        if (v == pos[k]) continue;
        pos[k] = v;
        movePots((int)k, v, moved);
    }
    positionsSet = true;
    if (prepared) updateMoved(moved);
}

void Phaser::setMode(int position) {
    position = std::clamp(position, 0, 1);
    if (position == mode_) return;
    mode_ = position;
    if (!prepared) return;
    Moved moved{};
    moveSwitch(moved);
    updateMoved(moved);
}

void Phaser::hold(std::optional<Held> values) {
    held = values;
    if (!prepared || !held) return;
    for (int k = 0; k < numCells_; ++k)
        stages[(size_t)cells[(size_t)k].stage].dk.setConductance(cells[(size_t)k].id, 1.0 / held->cellOhms[(size_t)k]);
    if (numOtas_ > 0) setBias(held->biasAmps);
}

double Phaser::cellOhms(int k) const {
    const Cell& c = cells[(size_t)k];
    return 1.0 / stages[(size_t)c.stage].dk.conductance(c.id);
}

double Phaser::lampAmps() const {
    return hasLamp() ? lfo.conductanceVolts(sweep.lamp) * lfo.conductance(sweep.lamp) : 0.0;
}

double Phaser::sweepSignal() const {
    if (numControls_ > 0) return controlVolts[0];
    if (numCells_ > 0) {
        const double g = stages[(size_t)cells[0].stage].dk.conductance(cells[0].id);
        return cells[0].vactrol ? g : std::log(g);
    }
    if (numOtas_ > 0) return std::log(std::max(biasAmps_, 1e-12));
    return 0.0;
}

int Phaser::lastIterations() const {
    int n = 0;
    for (int s = 0; s < numStages_; ++s) n += stages[(size_t)s].dk.lastIterations();
    return n;
}

void Phaser::fillInputs(Stage& st, double vin) {
    for (int i = 0; i < st.numInputs; ++i) {
        const Feed& f = st.feeds[(size_t)i];
        switch (f.kind) {
        case Feed::kSignal: st.u[(size_t)i] = vin; break;
        case Feed::kSupply: break;
        case Feed::kLink: st.u[(size_t)i] = stages[(size_t)f.a].y[(size_t)f.b]; break;
        case Feed::kControl: st.u[(size_t)i] = controlVolts[(size_t)f.a]; break;
        case Feed::kReturn: {  // the later circuit has not run yet: its outputs are a sample old
            const double last = stages[(size_t)f.a].y[(size_t)f.b];
            st.u[(size_t)i] = 2.0 * last - st.before[(size_t)i];
            st.before[(size_t)i] = last;
            break;
        }
        }
    }
}

double Phaser::process(double vin) {
    if (useComp) vin = comp.process(vin);
    lfo.process(lfoU.data(), lfoY.data());
    if (sweep.kick >= 0) lfoU[(size_t)sweep.kick] = 0.0;
    for (int k = 0; k < numControls_; ++k) controlVolts[(size_t)k] = held ? held->volts[(size_t)k] : lfoY[(size_t)k];
    if (biasOutput >= 0 && !held) setBias(lfoY[(size_t)biasOutput] / sweep.bias.ohms);
    if (hasLamp()) {
        // this sample's power at the filament's resistance now; the new resistance from the next
        const double g = lfo.conductance(sweep.lamp), v = lfo.conductanceVolts(sweep.lamp);
        lamp.step(v * v * g);
        lfo.setConductance(sweep.lamp, 1.0 / lamp.ohms());
    }
    if (ledOutput >= 0) ledAmps_ = lfoY[(size_t)ledOutput] / sweep.led.ohms;
    if (numCells_ > 0) {
        const double light = hasLamp() ? lamp.light() : 0.0;
        for (int k = 0; k < numCells_; ++k) {
            Cell& c = cells[(size_t)k];
            c.step(light, ledAmps_);
            if (!held) stages[(size_t)c.stage].dk.setConductance(c.id, c.conductance());
        }
    }
    for (int s = 0; s < numStages_; ++s) {
        Stage& st = stages[(size_t)s];
        fillInputs(st, vin);
        st.dk.process(st.u.data(), st.y.data());
    }
    return stages[(size_t)outStage].y[(size_t)outIndex];
}

}  // namespace phase

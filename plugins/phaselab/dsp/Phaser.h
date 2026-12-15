// Runs any phaser model: guitar (or line) source -> the model's audio path -> amp input,
// swept by the model's LFO circuit.
//
// Every sample: the LFO circuit first, then its lamp or LED and the photocells it lights (if the
// model has them), then the audio path's circuits in order, each control node held at an LFO
// output's voltage, each OTA at its share of the LFO's bias current and each carried node at
// its earlier circuit's. The LFO is small, so running
// it at the audio rate costs little, and its op-amp's fast feedback (the Phase 90's C8)
// settles in a few samples there, where a lower rate would leave it ringing.
//
// Units: process() takes and returns volts. Copyable (the plugin copies one channel's state
// into the other). Not thread-safe: one instance per audio channel.
#pragma once

#include <array>
#include <optional>

#include "DKCircuit.h"
#include "PhaseModel.h"
#include "Source.h"

namespace phase {

struct PhaserConfig {
    Source source = Source::SingleCoil;
    // With a pickup source, undo the pickup response already in a DI recording
    // (see DiCompensation). Off: the input is taken as the pickup's own voltage.
    bool diCompensation = true;
    // Part values (PhaseModel::parts); the model's own if not set.
    std::optional<PartValues> parts;
};

// A probe's DC voltage at the operating point (AudioPath::addProbe, then LfoCircuit::probes).
struct BiasPoint {
    const char* name = nullptr;  // nullptr: unused slot
    double volts = 0.0;
};
using Bias = std::array<BiasPoint, 2 * kMaxProbes>;

// Pot positions t (0..1, see pedal::Pot) of the model's knobs, by role.
using Positions = std::array<double, kMaxKnobs>;

// The pots' positions for the knobs as the player turns them: rotations 0..1 (the model's
// tapers).
Positions positionsFor(const PhaseModel& model, const std::array<double, kMaxKnobs>& rotations);

// What the static checks hold instead of the LFO's sweep: the control voltages, the
// photocells' resistances, the OTAs' bias current (all of them: LfoCircuit::bias).
struct Held {
    std::array<double, kMaxControls> volts{};
    std::array<double, kMaxCells> cellOhms{};
    double biasAmps = 0.0;
};

class Phaser {
public:
    // Starts at the circuits' DC operating points (the LFO at the middle of its swing, the
    // lamp and the photocells settled there) with the pots and the switch where setPositions()
    // and setMode() put them (before the first prepare, or for the same model), or else at the
    // model's starting rotations and the switch up.
    void prepare(const PhaseModel& model, double sampleRate, const PhaserConfig& config = {});

    // positionsFor() these. Needs prepare().
    void setControls(const std::array<double, kMaxKnobs>& rotations);
    // The pots' positions directly (the SPICE references sweep these). One matrix update.
    void setPositions(const Positions& t);
    const Positions& positions() const { return pos; }
    void setMode(int position);  // the Mode switch: 0 up, 1 down
    int mode() const { return mode_; }

    // Holds the controls and the photocells at these values, the LFO's own ignored: the static
    // responses the SPICE reference checks. nullopt: the LFO drives them again.
    void hold(std::optional<Held> values);

    double process(double vin);

    int numControls() const { return numControls_; }
    int numCells() const { return numCells_; }
    int numOtas() const { return numOtas_; }
    // The control voltages of the last sample (the JFET gates), and the LFO's alone.
    double control(int k) const { return controlVolts[(size_t)k]; }
    double lfoOutput(int k) const { return lfoY[(size_t)k]; }
    double cellOhms(int k) const;  // photocell k's resistance now
    bool hasLamp() const { return sweep.lamp >= 0; }
    double lampAmps() const;
    double lampKelvin() const { return lamp.kelvin(); }
    bool hasLed() const { return ledOutput >= 0; }
    double ledAmps() const { return ledAmps_; }  // the vactrol's LED's current now
    double biasAmps() const { return biasAmps_; }  // the OTAs' bias current now (all of them)
    // What the display's SWEEP row follows: the first control voltage, or else the log of the
    // first photocell's conductance or of the OTAs' bias (where the notches are); a vactrol's
    // conductance itself (how far a tremolo dips the level: most of its log is the dark).
    double sweepSignal() const;

    const PhaseModel& model() const { return *model_; }
    int numStages() const { return numStages_; }
    const DKCircuit& stage(int s) const { return stages[(size_t)s].dk; }
    const DKCircuit& lfoCircuit() const { return lfo; }
    // The audio path's Newton iterations in the last sample, summed over its circuits.
    int lastIterations() const;
    // The models' probes at the DC operating points prepare() found.
    const Bias& bias() const { return bias_; }

private:
    class Builder;  // the AudioPath a model builds
    static constexpr int kMaxInputs = 8, kMaxOutputs = 8;
    // A circuit: the audio path's 0, 1, ..., or the LFO.
    static constexpr int kLfo = kMaxStages;
    using Moved = std::array<bool, kMaxStages + 1>;  // by circuit: its variable resistors changed
    // What a circuit's input source holds: the signal, its supply, a node of an earlier circuit
    // (circuit a's output b, node `node` there), control a, or a node of a later circuit as it
    // was (kReturn, the same fields; key a until returnFrom() names the node: b -1).
    struct Feed {
        enum Kind : unsigned char { kSignal, kSupply, kLink, kControl, kReturn } kind = kSupply;
        int a = 0, b = 0, node = 0;
    };
    struct Stage {
        DKCircuit dk;
        int vcc = 0, numInputs = 0;
        std::array<Feed, kMaxInputs> feeds{};
        std::array<double, kMaxInputs> u{};
        std::array<double, kMaxInputs> before{};  // a kReturn feed's value two samples back
        std::array<double, kMaxOutputs> y{};
    };
    struct Cell {  // lit by the lamp, or a vactrol's by the LED
        int stage = 0, id = -1;
        bool vactrol = false;
        PhotocellParams params;
        Photocell cell;
        VactrolParams vparams;
        VactrolCell vcell;
        void settle(double light, double ledAmps) { vactrol ? vcell.settle(ledAmps) : cell.settle(light); }
        void step(double light, double ledAmps) { vactrol ? vcell.step(ledAmps) : cell.step(light); }
        double conductance() const { return vactrol ? vcell.conductance() : cell.conductance(); }
    };
    // A knob's pot, in the audio path or the LFO: a knob may have one in each.
    struct KnobPot {
        int role = 0, circuit = kLfo;
        Pot pot;
    };
    // A contact of the Mode switch, in the audio path or the LFO: its resistance up and down.
    struct Contact {
        int circuit = kLfo, id = -1;
        std::array<double, 2> ohms{};
    };
    struct Ota {
        int stage = 0, id = -1;
    };

    void buildLfo(const PartValues& parts);
    void buildAudioPath(const PartValues& parts, Source source);
    void addPot(int role, int circuit, const Pot& pot);
    void addContact(int circuit, int id, double up, double down);
    DKCircuit& circuit(int c) { return c == kLfo ? lfo : stages[(size_t)c].dk; }
    // Role k's pots to position t, the switch's contacts to mode(): the circuits they are in
    // marked in `moved`, whose matrices updateMoved() then updates.
    void movePots(int role, double t, Moved& moved);
    void moveSwitch(Moved& moved);
    void updateMoved(const Moved& moved);
    void settleLfo(double fs);
    void settleLamp();
    void settleStages(double fs, double vcc);
    void readProbes();
    void setBias(double amps);
    void fillInputs(Stage& s, double vin);

    const PhaseModel* model_ = nullptr;
    DKCircuit lfo;
    LfoCircuit sweep;
    std::array<Stage, kMaxStages> stages;
    int numStages_ = 0, outStage = 0, outIndex = 0, outNode = -1;
    std::array<KnobPot, 2 * kMaxKnobs> pots{};
    int numPots = 0;
    std::array<Contact, 6> contacts{};  // four in the audio path (AudioPath::addMode), two in the LFO
    int numContacts = 0;
    std::array<Probe, kMaxProbes> probes{};
    int numProbes = 0;
    std::array<Cell, kMaxCells> cells{};
    int numCells_ = 0, numControls_ = 0, numLfoOutputs = 0;
    std::array<Ota, kMaxOtas> otas{};
    int numOtas_ = 0, biasOutput = -1;  // the LFO's output that is the bias resistor's voltage
    double biasAmps_ = 0.0;
    int ledOutput = -1;  // the LFO's output that is the LED's resistor's voltage
    double ledAmps_ = 0.0;
    Lamp lamp;
    // LFO inputs: supply, then its kick.
    std::array<double, 2> lfoU{};
    std::array<double, kMaxControls + 2> lfoY{};  // the controls, then the bias's and the LED's resistors' voltages
    std::array<double, kMaxControls> controlVolts{};
    std::optional<Held> held;
    Positions pos{};
    int mode_ = 0;
    bool positionsSet = false, prepared = false;
    bool useComp = false;
    DiCompensation comp;
    Bias bias_{};
};

}  // namespace phase

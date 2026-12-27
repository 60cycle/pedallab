// Generic nodal DK-method circuit simulator (Yeh / Holters & Zoelzer).
//
// The circuit is described as a netlist (resistors, capacitors, inductors,
// voltage sources, voltage-controlled voltage sources, NPN and PNP transistors, JFETs,
// diodes, diode clamps, transconductance amplifiers and vacuum tubes). Reactive elements are
// discretised with the
// trapezoidal rule; the result is a non-linear state-space system
//
//   p    = D x + E u
//   v    = p + F i(v)          (solved per sample with Newton's method; in a large circuit, with
//                               the last factored Newton matrix first: a chord method)
//   y    = Dy x + Ey u + Fy i
//   x'   = A x + B u + C i
//
// where x holds one state per capacitor/inductor, u the source voltages,
// v/i the voltages/currents of the non-linear ports (two per transistor and per JFET, one
// per clamp, per diode or antiparallel diode pair and per variable conductance, one or two
// per OTA, two per triode, three per pentode) and y the probed outputs. A port's current flows
// between the nodes whose voltage
// it is, except an OTA's: it senses its inputs and drives its output.
//
// States are physical (Gx*v + i of each reactive element), so variable
// resistors (a potentiometer) can change at any time without a discontinuity.
// Their effect on the matrices is applied as an exact low-rank (Woodbury)
// update, so moving them is cheap: setResistor() then updateMatrices().
// A variable inductor works the same way: the change of its trapezoidal
// conductance is a hidden variable resistor across it (setInductor()).
#pragma once

#include <limits>
#include <vector>

#include "Dense.h"
#include "Lanes.h"

namespace pedal {

// The thermal voltage kT/q at 27 C, as in SPICE (V): the junctions' Vt below, unless a model
// sets its own.
inline constexpr double kThermalVoltage = 0.0258646;

// Ebers-Moll transistor plus the Gummel-Poon terms that matter at audio
// frequencies and these bias currents: forward Early effect, base-emitter leakage,
// base-collector leakage (a germanium transistor's), and its speed: charge storage and
// junction capacitance (a germanium audio transistor's gain falls from a few kHz). The same parameters describe a PNP
// (addPnp), every voltage and current reversed.
// Defaults: MPSA18. Models state their transistors explicitly (Transistors.h).
struct NpnParams {
    double Is = 33.58e-15;  // saturation current (A)
    double Bf = 2365.0;     // forward current gain
    double Br = 5.774;      // reverse current gain
    double Vaf = 100.0;     // forward Early voltage (V)
    double Ise = 166.7e-15; // base-emitter leakage saturation current (A); 0: none
    double Ne = 1.579;      // base-emitter leakage emission coefficient
    double Isc = 0.0;       // base-collector leakage saturation current (A); 0: none
    double Nc = 2.0;        // base-collector leakage emission coefficient
    double Vt = kThermalVoltage;  // thermal voltage (V)
    // Speed; all 0 is an instant transistor. Charge storage as in SPICE: the forward transit
    // time Tf puts a diffusion charge Tf iF (1 - vbc/Vaf) on the B-E junction, the reverse
    // transit time Tr a charge Tr iR on B-C, and the junction capacitances add Cje vbe and
    // Cjc vbc: constants (SPICE's Cje and Cjc with Mje = Mjc = 0), as the data books give
    // them at one bias only.
    double Tf = 0.0;   // forward transit time (s): about 1 / (2 pi fT)
    double Tr = 0.0;   // reverse transit time (s)
    double Cje = 0.0;  // B-E junction capacitance (F)
    double Cjc = 0.0;  // B-C junction capacitance (F)
};

// A junction diode, anode to cathode: i = Is (exp(v / (N Vt)) - 1). No series resistance
// or breakdown: in these circuits they sit in series with kilohms and never break down.
// Defaults: 1N914 / 1N4148 (National Semiconductor's card, Transistors.h).
struct DiodeParams {
    double Is = 0.1e-12;    // saturation current (A)
    double N = 1.0;         // emission coefficient
    double Vt = kThermalVoltage;  // thermal voltage (V)
};

// An N-channel JFET, Shichman-Hodges (SPICE's level 1, its doping tail B = 1). The channel:
//   id = Beta vds (2 vgst - vds) (1 + Lambda vds)   below saturation, 0 < vds < vgst
//   id = Beta vgst^2 (1 + Lambda vds)               in saturation, vds >= vgst
// with vgst = vgs - Vto, and none at all below pinch-off (vgst <= 0). For vds < 0 the drain
// and source swap roles, so the channel is a resistor for small vds either way: 1 / (2 Beta
// vgst), with an even-order bend. The gate is two junctions, to the source and to the drain:
// i = Is (exp(v / (N Vt)) - 1). No series resistances and no capacitances.
struct JfetParams {
    double Vto = -2.0;      // threshold (pinch-off) voltage (V): negative for an N-channel JFET
    double Beta = 1e-4;     // transconductance parameter (A/V^2): Idss = Beta Vto^2
    double Lambda = 0.0;    // channel-length modulation (1/V)
    double Is = 1e-14;      // gate junctions' saturation current (A)
    double N = 1.0;         // their emission coefficient
    double Vt = kThermalVoltage;  // thermal voltage (V)
};

// Two ideal diodes (saturation current Is, emission coefficient 1) from a node to two
// fixed voltages: one conducts above vHigh, the other below vLow. An op-amp's output
// limit, as one non-linear port.
struct ClampParams {
    double vHigh = 7.0, vLow = 2.0;  // voltages the diodes go to (V)
    double Is = 1e-14;               // saturation current (A)
    double Vt = kThermalVoltage;     // thermal voltage (V)
};

// An operational transconductance amplifier (RCA's CA3080, and the one in a CA3094): a
// differential pair whose tail current, mirrored from its bias pin, is mirrored to its output:
//   i = gain Iabc tanh((v(in+) - v(in-)) / (2 Vt))
// from ground into the output node, Iabc the current into the bias pin: the mirror's input, a
// diode to ground (V-). Its output resistance, input currents and the output's voltage limits
// are left out.
struct OtaParams {
    double Is = 0.382e-15;  // the bias pin's diode: saturation current (A)
    double N = 1.0;         // its emission coefficient
    double gain = 1.0;      // the tail current per ampere into the bias pin
    double Vt = kThermalVoltage;  // thermal voltage (V)
};

// A vacuum triode, Norman Koren's model ("Improved vacuum tube models for SPICE simulations",
// 1996), from plate to cathode:
//   E1 = (vpk / Kp) ln(1 + exp(Kp (1/Mu + vgk / sqrt(Kvb + vpk^2))))
//   ip = 2 E1^Ex / Kg1      while E1 > 0, else none
// The grid, driven positive, conducts to the cathode as his subcircuit's does: a diode in series
// with Rgi (> 0). The capacitances between the electrodes are capacitors in the netlist
// (core/dsp/Tubes.h). Defaults: his 12AX7.
struct TriodeParams {
    double Mu = 100.0;    // amplification factor
    double Ex = 1.4;      // exponent
    double Kg1 = 1060.0;  // inverse perveance
    double Kp = 600.0;    // the knee at low plate voltage
    double Kvb = 300.0;   // the knee's width (V^2)
    double Rgi = 2000.0;  // the conducting grid's resistance (ohm)
    double Is = 1e-9;     // its diode's saturation current (A)
    double Vt = kThermalVoltage;  // and thermal voltage (V)
};

// A pentode or beam tetrode, Koren's model: the screen grid g2 sets the current, the plate takes
// most of it above its knee:
//   E1  = (vg2k / Kp) ln(1 + exp(Kp (1/Mu + vg1k / vg2k)))
//   ip  = 2 E1^Ex / Kg1 atan(vpk / Kvb)           while vg2k > 0 and vpk > 0, else none
//   ig2 = (vg1k + vg2k / Mu)^1.5 / Kg2            while that sum and vg2k are > 0, else none
// and the control grid g1 as a triode's.
struct PentodeParams {
    double Mu = 8.7;      // the screen's amplification factor
    double Ex = 1.35;
    double Kg1 = 1460.0;  // the plate's inverse perveance
    double Kg2 = 4500.0;  // the screen's
    double Kp = 48.0;
    double Kvb = 12.0;    // the plate's knee (V)
    double Rgi = 1000.0;
    double Is = 1e-9;
    double Vt = kThermalVoltage;
};

class DKCircuit {
public:
    static constexpr int ground = 0;
    // Ohms that stand for an open circuit: a variable resistor that is, for now, not there.
    static constexpr double kOpen = 1e30;

    int addNode();
    // Returns the resistor id. Only variable resistors may change after prepare().
    int addResistor(int a, int b, double ohms, bool variable = false);
    void addCapacitor(int a, int b, double farads);
    // Returns the inductor id. Only variable inductors may change after prepare().
    int addInductor(int a, int b, double henries, bool variable = false);
    int addVoltageSource(int pos, int neg);           // returns input index into u
    // v(outPos) - v(outNeg) = gain * (v(ctrlPos) - v(ctrlNeg)); no current into the control pins.
    void addVcvs(int outPos, int outNeg, int ctrlPos, int ctrlNeg, double gain);
    // An ideal transformer: v(s) - v(sn) = turns * (v(p) - v(pn)), and the power into one
    // winding comes out of the other. No inductance and no resistance: add the magnetizing
    // inductance across p-pn and the windings' resistances in series. Several secondaries on
    // one primary (a centre-tapped winding is two) are one call each.
    void addTransformer(int p, int pn, int s, int sn, double turns);
    void addNpn(int c, int b, int e, const NpnParams& p);
    void addPnp(int c, int b, int e, const NpnParams& p);
    void addNjf(int d, int g, int s, const JfetParams& p);
    void addDiode(int anode, int cathode, const DiodeParams& p);
    // Two equal diodes antiparallel between a and b (a clipping pair), as one port.
    void addDiodePair(int a, int b, const DiodeParams& p);
    void addClamp(int node, const ClampParams& p);    // the diodes' other ends are fixed voltages
    // An OTA (OtaParams) driving `out`, biased by the current into its pin `abc`; abc -1: no
    // pin, its bias set by setOtaBias() (one shared from another circuit). Returns its id.
    int addOta(int inPos, int inNeg, int out, int abc, const OtaParams& p);
    void addTriode(int plate, int grid, int cathode, const TriodeParams& p);
    void addPentode(int plate, int screen, int grid, int cathode, const PentodeParams& p);
    // A resistor whose value may change every sample (an LDR, a lamp's filament), at no
    // matrix update: `siemens` is a fixed resistor in the circuit, and a port of the Newton
    // solve carries the difference to the value now (linear, and none while it is the same).
    // Returns its id.
    int addConductance(int a, int b, double siemens);
    int addOutput(int pos, int neg);                  // returns output index into y

    void setResistor(int id, double ohms);
    void setConductance(int id, double siemens) { conductances[(size_t)id].g = siemens; }
    void setOtaBias(int id, double amps) { otas[(size_t)id].bias = amps > 0.0 ? amps : 0.0; }
    double conductance(int id) const { return conductances[(size_t)id].g; }
    // The voltage across a conductance (a - b) at the last step, or at the operating point.
    double conductanceVolts(int id) const { return v[(size_t)(firstConductancePort() + id)]; }
    void setInductor(int id, double henries);
    double inductance(int id) const { return reactives[(size_t)id].value; }

    // Builds the discrete system for this sample rate, finds the DC operating
    // point for the given source voltages and initialises the states from it.
    void prepare(double sampleRate, const std::vector<double>& dcSources);

    // Applies the current values of the variable resistors. Keeps the states.
    void updateMatrices();
    // Finds the DC operating point again, with the conductances as they are now (a lamp's
    // filament at the temperature its current keeps it), and starts from it.
    void solveOperatingPoint(const std::vector<double>& dcSources) { solveDc(dcSources); }

    // One time step. u: source voltages (size numInputs), y: the outputs (addOutput's).
    void process(const double* u, double* y);

    int numInputs() const { return (int)sources.size(); }
    // The last step's Newton steps, the chord method's included.
    int lastIterations() const { return iterations; }
    // Whether the last step's Newton solve failed to converge in its 60 iterations and fell back
    // to solveFlip(): 60 to 80 iterations for a latch's flip it has made before, a few hundred
    // for one it has not.
    bool lastFellBack() const { return fellBack; }
    // Of those, the ones that built and factored the step's matrix (0: the chord method's alone).
    int lastFactorizations() const { return factorizations; }

    // Node voltages of the DC operating point found by prepare() (index = node id).
    const std::vector<double>& dcNodeVoltages() const { return dcVoltages; }

private:
    struct Branch { int a, b; double value; double base = 0; };  // base: a variable one's value in K0
    // gx: trapezoidal conductance now; gxBase: the one stamped by buildBase (a variable inductor's
    // difference is its resistor `delta`); vLast: its voltage at the last step.
    struct Reactive { int a, b; double value; bool inductor; double gx = 0, gxBase = 0, vLast = 0; int delta = -1; };
    // sign: +1 NPN, -1 PNP.
    struct Bjt {
        int c, b, e;
        NpnParams p;
        double sign = 1.0, vcrit = 0;
    };
    // What bjtCurrents() takes of one transistor (Num a double), or of several side by side, a lane each
    // (Num a detail::Two or Quad): their cards; their Terms (below); their charges (Tf, Tr) at the last two
    // steps. The charges now and their slopes are currents()' scratch, for the step being solved.
    template <class Num> struct BjtLanes {
        int port[detail::kLanes<Num>];  // the first of each
        int on, off;                    // their first junctions in the list (junctions): b-e, b-c
        // One of them has Ise, Isc, or any of Tf, Tr, Cje and Cjc. Where the other has none, its zeros
        // make zeros of what it gets.
        bool leaks, leaksBack, charged;
        Num sign, Is, Ise, Isc, Tf, Tr, Cje, Cjc;
        detail::Divisors<detail::kLanes<Num>> Bf, Br, Vaf;
        mutable Num vbe, early, iF, iR;
        struct Charges { Num qbe, qbc; } last, before;  // q[n-1], q[n-2]
        mutable Charges now;
        mutable Num dqbeBe, dqbeBc, dqbcBc;
    };
    // A device's Terms: what its currents and their slopes both take, worked out with the currents
    // (its ports' voltages; a transistor's vbe, 1 - vbc/Vaf, iF and iR), beside the exponentials of
    // its junctions (junctionExp). `terms`: those of the currents last worked out alone
    // (deviceCurrents()), kept for their slopes; an OTA's are kept whenever they are worked out.
    // sign: +1 N-channel, -1 P-channel.
    struct Jfet {
        int d, g, s;
        JfetParams p;
        double sign = 1.0, vcrit = 0;
        struct Terms { double vgs, vgd; };
        mutable Terms terms{};
    };
    // What fourJfets() takes of four JFETs side by side. Aligned here: GCC gives a Quad 16 bytes outside the
    // functions for a CPU with AVX, and those load it as one on 32.
    struct alignas(sizeof(detail::Quad)) JfetFour {
        int port, gates;  // the first of the first one's ports and junctions (in the list): the others' follow
        detail::Quad sign, Vto, Beta, Lambda, Is;
        mutable detail::Quad vgs, vgd;  // their Terms
    };
    struct Vcvs { int op, on, cp, cn; double gain; };
    struct Transformer { int p, pn, s, sn; double turns; };
    struct Clamp {
        int node;
        ClampParams p;
        double vcrit = 0;
        double idleFrom = 0, idleTo = 0;             // between these voltages it carries nothing
        struct Terms { bool idle; double eh, el; };  // idle: it is between them
        mutable Terms terms{};
    };
    struct Diode {
        int a, b;
        DiodeParams p;
        double vcrit = 0;
        bool pair = false;
    };
    struct Conductance { int a, b; double g0, g; };  // g0: the fixed resistor's
    // port: its first port, from firstOtaPort(); inputs: its inputs' port, of all of them, set by prepare();
    // bias: Iabc without a pin (setOtaBias).
    struct Ota {
        int inP, inN, out, abc;
        OtaParams p;
        int port = 0, inputs = 0;
        double bias = 0, vcrit = 0;
        detail::Divisor twoVt{};
        struct Terms { double x, t, ch; };  // the inputs' v / 2Vt, its tanh and its cosh (workOutOtas())
        mutable Terms terms{};
    };
    struct OtaPort { int ota; bool pin; };  // an OTA's port: its bias pin's diode, or its inputs
    // A triode (g2 -1) or a pentode; port: its first port, from firstTubePort(). Its ports are
    // the grid's, the plate's and (a pentode's) the screen's, each against the cathode.
    // gridLog, invMu: ln(Is Rgi / Vt) and 1 / Mu, worked out once; Vt to Ex: the parameters of
    // those names, as divisors. The rest is tubeCurrents()' scratch, from one of its stages to the
    // next: w the grid's Wright omega (before that, its voltage in Vt), arg the softplus' argument,
    // e the exp of -|arg|, soft and slope the softplus and its slope, root sqrt(Kvb + vpk^2) (a
    // triode's), e1 Koren's E1 (before that, the voltage in front of its ln: a triode's vpk, a
    // pentode's vg2k), power E1^(Ex - 1), knee a pentode's atan(vpk / Kvb); on: the plate conducts.
    struct Tube {
        int p, g, k, g2;
        PentodeParams q;
        int port = 0;
        double gridLog = 0, invMu = 0;
        detail::Divisor Vt, Rgi, Kp, Kg1, Ex;
        mutable double w = 0, arg = 0, e = 0, soft = 0, slope = 0, root = 0, e1 = 0, power = 0, knee = 0;
        mutable bool on = false;
    };
    // Four triodes for fourTriodes(), a lane of the CPU's vectors each: their first ports among all the
    // circuit's, and what their Tube and its parameters have by the same names.
    struct Triodes {
        int port[4];
        alignas(32) double Is[4], gridLog[4], invMu[4], Kvb[4];
        detail::Divisors<4> Rgi, Vt, Kp, Ex, Kg1;
    };
    struct TubePort { int tube; int electrode; };  // 0 the grid, 1 the plate, 2 the screen

    int numNodes = 0;
    std::vector<Branch> resistors;
    std::vector<int> variableIds;  // indices into resistors
    std::vector<Reactive> reactives;
    std::vector<int> variableInductors;  // indices into reactives
    std::vector<Branch> sources;
    std::vector<Vcvs> vcvss;
    std::vector<Transformer> transformers;
    std::vector<Bjt> bjts;
    // The transistors again, as bjtCurrents() takes them: four at a time, two at a time, then an
    // odd one. Set by prepare() (layOutBjts()).
    std::vector<BjtLanes<detail::Quad>> bjtFours;
    std::vector<BjtLanes<detail::Two>> bjtPairs;
    std::vector<BjtLanes<double>> oddBjts;
    std::vector<Jfet> jfets;
    std::vector<JfetFour> jfetFours;  // of these, those that go four at a time (layOutJfets())
    std::vector<Clamp> clamps;
    std::vector<Diode> diodes;
    std::vector<Conductance> conductances;
    std::vector<Ota> otas;
    std::vector<OtaPort> otaPorts;
    std::vector<Tube> tubes;
    std::vector<TubePort> tubePorts;
    std::vector<Branch> outputs;

    // Sizes: nx states, nu inputs, nv non-linear ports (2 per transistor, then 2 per JFET,
    // then 1 per clamp, 1 per diode, 1 per conductance, then per OTA its pin's and its inputs',
    // then per tube its grid's, its plate's and a pentode's screen's),
    // ny outputs, nr variable resistors, m MNA unknowns (nodes, sources, VCVSs).
    int nx = 0, nu = 0, nv = 0, ny = 0, nr = 0, m = 0;
    int ins = 0, outs = 0;  // what drives the system: x, u, i; what comes out of it: x, y, v
    double fs = 48000.0;

    // All these are kept by input, a row for each (a state, a source, a port's current) with what it
    // does to every output, so that a product adds up whole rows (sumRows()): transposed, against
    // the formulas.
    // Projected inverse of the system with the variable resistors at their base values (K0), and
    // the low-rank factors that move them to their values now: K = K0 - L dG W Pr. Pr has what each
    // input does to the variable resistors' voltages, L what their currents do.
    detail::Mat K0, K, L, Pr, M0, W;

    // State-space matrices: P = [D E] on [x u]; S = [A B C; Dy Ey Fy] on z = [x u i], the next
    // state, then the outputs. The states and the ports' currents live in z, and the ports'
    // voltages in v; g is their Newton step.
    detail::Mat P, F, S;
    std::vector<double> z, p, v, g, vPrev;
    double* x() { return z.data(); }
    double* i() { return z.data() + (nx + nu); }
    detail::Mat J;  // the ports' current Jacobian: block diagonal, only the blocks are written
    // Scratch for updateMatrices() and process(), sized by prepare(): they run on the audio
    // thread (Wah::setControls, Wah::process) and must not allocate.
    detail::Mat potA, LdG, LW, newtonWork;
    std::vector<int> livePorts;      // newtonSolve(): the ports in the elimination, then the others
    std::vector<double*> stepRows;   // their rows of the step's matrix, for the solve at hand
    std::vector<const double*> effects;  // and of its F, what their currents do to every voltage (stepByCurrents())
    std::vector<int> pivots;         // where eliminate() found its pivots, the last time
    detail::FewPorts fewPorts;       // a small circuit's ports, for its steps by columns (smallStep())
    detail::StepOrders stepOrders;   // what the last steps by rows left for those, and a tube circuit's (movingStep())
    // The last matrix newtonSolve() eliminated for the circuit's own step (newtonWork, livePorts),
    // kept for chordSolve(), and the ports its pivot rows are; keptLive: its live ports, -1 none yet.
    detail::Mat keptWork;
    std::vector<int> keptLivePorts, keptOrder;
    int keptLive = -1;
    // Its factors as the chord steps read them, where these have a kernel of their own (kChordFactors); laid
    // out for the first of them (keptReady).
    detail::ChordFactors chordFactors;
    bool keptReady = false;
    // Its inverse, over all the ports: a row for each element of the residual, with what it does to every
    // port's step (invertKept()). keptUses: the samples it has been used for, counted up to kInvertAt.
    detail::Mat keptInverse, inverseWork;
    int keptUses = 0;
    bool chordAtOnce = false;  // chordSolve() converged in its first step, at the last sample
    std::vector<double> vStart;  // process(): the predicted v, to start Newton from
    int factorizations = 0;  // see lastFactorizations()
    std::vector<detail::PortBlock> blocks;  // per port, blockStart() and blockSize(), set by prepare()
    // How limitPort() limits a port's step: a junction's (with its sign: +1, or -1 reversed), an
    // antiparallel pair's, a clamp's (towards whichever rail it heads: the one on its side of mid,
    // halfway between them; above `from`, up to the upper rail, it changes nothing), within a window
    // (vt: its half width), a tube's plate's (no further down than a tenth), or not at all.
    struct PortLimit {
        enum Kind : unsigned char { kNone, kJunction, kPair, kClamp, kWindow, kPlate } kind = kNone;
        double sign = 1.0, vt = 0.0, vcrit = 0.0, high = 0.0, low = 0.0, mid = 0.0;
        double from = std::numeric_limits<double>::infinity();  // only a clamp's is within reach
    };
    std::vector<PortLimit> limits;  // per port, limitOf(), set by prepare()
    // Per port, the least step its limit can change (leastStep()): nearly every step is smaller,
    // and movePorts() takes it as it is. Beside it the limit's from and high, for takeStep() to look
    // at four ports of any kind at once (moveByFours()). Set by prepare().
    std::vector<double> least, from, high;
    std::vector<double> before;  // takeStep(): the voltages that the step moved
    // The clamps' ports, which have no such step: whether their limit changes a voltage is a matter
    // of where it is (PortLimit::from). movePorts() has a loop of their own for them.
    int firstClampPort = 0, endClampPort = 0;
    // The first port of the JFETs, nBjtPorts(), of the OTAs, firstOtaPort(), and of the tubes,
    // firstTubePort(), which every sample and every step need. Set by prepare().
    int firstJfetPort = 0, firstOta = 0, firstTube = 0;
    // The junctions of the transistors, the JFETs, the diodes and the OTAs' pins, listed for
    // deviceCurrents() to work out the exponential e^(v / N Vt) and the slope Is e^(v / N Vt) / (N Vt) of
    // them all before it goes through the devices (workOutJunctions()). Of each: the port whose voltage v
    // is; its N Vt and its Is, both less than 0 where it conducts at negative voltages (a PNP's, a pair's
    // second diode); its exponential and its slope, at the last voltages asked for.
    // First those that conduct in a circuit at work, then those that are mostly biased off (a
    // transistor's collector, a JFET's gate). In both the transistors' come first, those of a kind that
    // transistors side by side have next to each other; from nextOn and nextOff on, the others'.
    // numJunctions in all, then the last one again to make up whole fours. Set by prepare()
    // (listJunctions()).
    struct Junctions {  // four of them
        int port[4];
        detail::Divisors<4> nvt;
        alignas(32) double Is[4];
    };
    std::vector<Junctions> junctions;
    int numJunctions = 0, nextOn = 0, nextOff = 0;
    mutable std::vector<double> junctionExp, junctionSlope;
    // The tubes again, as tubeCurrents() goes through them: the triodes by four where the CPU can
    // (fourTriodes(), which takes one of the others along), and the others, or all of them, one by
    // one. Set by prepare() (sortTubes()).
    std::vector<Triodes> triodes;
    std::vector<Tube> singleTubes;
    std::vector<double> step;
    // Newton's step is solved for the currents (stepByCurrents()), not the voltages: in a circuit
    // with tubes. Any other keeps the step it has, and the chord method with it. reach: the
    // largest element of F, the most a port's current does to a voltage (ohms); updateMatrices()
    // keeps it.
    bool byCurrents = false;
    double reach = 0.0;
    std::vector<double> potDG, potStep;  // per variable resistor: 1/R - 1/base; scratch
    std::vector<double> outScale;  // per output: 2 gx for a state, else 1
    // process(): S z. It then changes places with z, its states the next sample's: as long as z.
    std::vector<double> next;
    std::vector<double> dcVoltages;
    int iterations = 0;
    bool fellBack = false;  // process(): see lastFellBack()
    bool charging = false;  // transistor charges in currents(): where any has them, but not while finding the DC point
    double shunt = 0.0;     // a conductance across every junction port (solveShunted, solveFlip)
    // The voltages the shunt pulls the ports toward: 0 V (solveShunted), or with shuntToFlip
    // flipFrom, solveFlip's last step.
    bool shuntToFlip = false;
    std::vector<double> flipFrom;
    // solveFlip(): the jumps (v after less v before) of the last flips it solved, one per row,
    // numJumps of them; lastJump the row written last.
    detail::Mat jumps;
    int numJumps = 0, lastJump = 0;

    // Port k's incidence: the nodes whose voltage it is (A - B), and those its current flows
    // between (from A to B through the element): the same nodes, but for an OTA's inputs, whose
    // current flows from ground into its output. Its block: the ports of one element, whose
    // currents depend on each other's voltages. A transistor's are b->e, b->c; a JFET's g->s,
    // g->d; an OTA's its bias pin's (if it has the pin) and its inputs'; a tube's g->k, p->k and
    // (a pentode's) g2->k.
    int nBjtPorts() const { return 2 * (int)bjts.size(); }
    int nTwoPorts() const { return nBjtPorts() + 2 * (int)jfets.size(); }  // transistors and JFETs
    int firstDiodePort() const { return nTwoPorts() + (int)clamps.size(); }
    int firstConductancePort() const { return firstDiodePort() + (int)diodes.size(); }
    int firstOtaPort() const { return firstConductancePort() + (int)conductances.size(); }
    int firstTubePort() const { return firstOtaPort() + (int)otaPorts.size(); }
    const Jfet& jfetOf(int k) const { return jfets[(size_t)((k - nBjtPorts()) / 2)]; }
    const OtaPort& otaPortOf(int k) const { return otaPorts[(size_t)(k - firstOtaPort())]; }
    const Ota& otaOf(int k) const { return otas[(size_t)otaPortOf(k).ota]; }
    const TubePort& tubePortOf(int k) const { return tubePorts[(size_t)(k - firstTubePort())]; }
    const Tube& tubeOf(int k) const { return tubes[(size_t)tubePortOf(k).tube]; }
    int tubeNode(int k) const {
        const Tube& t = tubeOf(k);
        const int e = tubePortOf(k).electrode;
        return e == 0 ? t.g : e == 1 ? t.p : t.g2;
    }
    int portA(int k) const {
        if (k < nBjtPorts()) return bjts[(size_t)(k / 2)].b;
        if (k < nTwoPorts()) return jfetOf(k).g;
        if (k < firstDiodePort()) return clamps[(size_t)(k - nTwoPorts())].node;
        if (k < firstConductancePort()) return diodes[(size_t)(k - firstDiodePort())].a;
        if (k < firstOtaPort()) return conductances[(size_t)(k - firstConductancePort())].a;
        if (k >= firstTubePort()) return tubeNode(k);
        return otaPortOf(k).pin ? otaOf(k).abc : otaOf(k).inP;
    }
    int portB(int k) const {
        if (k < nBjtPorts()) return k % 2 == 0 ? bjts[(size_t)(k / 2)].e : bjts[(size_t)(k / 2)].c;
        if (k < nTwoPorts()) return k % 2 == 0 ? jfetOf(k).s : jfetOf(k).d;
        if (k < firstDiodePort()) return ground;
        if (k < firstConductancePort()) return diodes[(size_t)(k - firstDiodePort())].b;
        if (k < firstOtaPort()) return conductances[(size_t)(k - firstConductancePort())].b;
        if (k >= firstTubePort()) return tubeOf(k).k;
        return otaPortOf(k).pin ? ground : otaOf(k).inN;
    }
    bool otaPin(int k) const { return k >= firstOtaPort() && k < firstTubePort() && otaPortOf(k).pin; }
    bool otaInputs(int k) const { return k >= firstOtaPort() && k < firstTubePort() && !otaPortOf(k).pin; }
    int currentA(int k) const { return otaInputs(k) ? ground : portA(k); }
    int currentB(int k) const { return otaInputs(k) ? otaOf(k).out : portB(k); }
    int blockStart(int k) const {
        if (k < nTwoPorts()) return k & ~1;
        if (k >= firstTubePort()) return firstTubePort() + tubeOf(k).port;
        return k < firstOtaPort() ? k : firstOtaPort() + otaOf(k).port;
    }
    int blockSize(int k) const {
        if (k < nTwoPorts()) return 2;
        if (k >= firstTubePort()) return tubeOf(k).g2 < 0 ? 2 : 3;
        return k < firstOtaPort() || otaOf(k).abc < 0 ? 1 : 2;
    }
    PortLimit limitOf(int k) const;
    static double leastStep(const PortLimit& l);
    static double limitClamp(const PortLimit& l, double target, double old);
    double limitPort(int k, double target, double old) const;
    template <class Target> bool movePorts(Target target);
    template <class Fn> void eachBlock(int from, Fn fn) const;
    // Size m, or m + the inductors for DC.
    void stampSystem(detail::Mat& M, bool dc) const;
    // The ports' currents at the voltages vj (ij) and their slopes (jac). jac has to start out
    // cleared, as prepare() leaves J: a tube's slopes that are always 0 are not written.
    void currents(const double* vj, double* ij, detail::Mat& jac) const;
    // Those of every device but the tubes, or one part of them (Part: Values, Slopes or Both, in
    // DKCircuit.cpp). The currents alone keep each device's terms; the slopes alone are those of
    // the currents last worked out alone, from the terms and the exponentials kept, and take no
    // voltages.
    template <class Part> void deviceCurrents(const double* vj, double* ij, detail::Mat& jac) const;
    // Its transistors, one, two or four.
    template <class Part, class Num>
    void bjtCurrents(const BjtLanes<Num>& q, const double* vj, double* ij, detail::Mat& jac) const;
    template <class Fn> void eachBjts(Fn fn);  // fn(BjtLanes) of all the transistors
    template <class Num> BjtLanes<Num> bjtLanes(int first) const;
    // The transistor in lane l.
    template <class Num> const Bjt& bjtOf(const BjtLanes<Num>& q, int l) const { return bjts[(size_t)(q.port[l] / 2)]; }
    void layOutBjts();
    // Four of its JFETs.
    template <class Part> void fourJfets(const JfetFour& q, const double* vj, double* ij, detail::Mat& jac) const;
    void layOutJfets();
    // The junctions' exponentials and slopes for it, before it goes through the devices; four at once
    // where the CPU can.
    template <class Part> void workOutJunctions(const double* vj) const;
    template <class Part> void workOutFourJunctions(const double* vj) const;
    // The OTAs' terms likewise.
    template <class Part> void workOutOtas(const double* vj) const;
    template <class Part> void workOutFourOtas(const double* vj) const;
    void listJunctions();
    // The tubes', both parts, and those of four triodes at once.
    void tubeCurrents(const double* vj, double* ij, detail::Mat& jac) const;
    static void soften(const Tube& t, double ln);
    template <bool company>
    static void fourTriodes(const Triodes& t, const Tube* one, const double* vj, double* ij, detail::Mat& jac);
    void sortTubes();
    void addBjt(int c, int b, int e, const NpnParams& p, double sign);
    void addJfet(int d, int g, int s, const JfetParams& p, double sign);
    void addTube(int plate, int screen, int grid, int cathode, const PentodeParams& p);  // screen -1: a triode
    void buildBase();
    void solveDc(const std::vector<double>& dcSources);
    bool newtonSolve(const double* pp, const detail::Mat& FF, int maxIterations);
    bool chordSolve(const double* pp, int maxIterations);
    // A step of either: what it has to take off, the ports it solves for, its matrix, the other
    // ports' steps, and taking it.
    void residual(const double* pp, const detail::Mat& FF);
    int findLive();
    void stepMatrix(const detail::Mat& FF, int na);
    void spreadStep(const detail::Mat& work, const std::vector<int>& ports, int na);
    bool stepByVoltages(const detail::Mat& FF);
    detail::Stepped stepByAnother(const double* pp);
    bool stepByCurrents(const detail::Mat& FF, double still);
    bool takeStep(double& largest);
    bool takeStepByOne(double& largest);
    // Steps g taken to v, converged: currents to first order, the charges.
    void finishStep();
    void invertKept();
    void keepCharges();  // the transistors', for the next step
    bool solveShunted(const double* pp, const detail::Mat& FF, int maxIterations);
    bool solveFlip();
};

}  // namespace pedal

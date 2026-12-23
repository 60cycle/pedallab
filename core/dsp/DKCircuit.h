// Generic nodal DK-method circuit simulator (Yeh / Holters & Zoelzer).
//
// The circuit is described as a netlist (resistors, capacitors, inductors,
// voltage sources, voltage-controlled voltage sources, NPN and PNP transistors, JFETs,
// diodes, diode clamps and transconductance amplifiers). Reactive elements are discretised with the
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
// per OTA) and y the probed outputs. A port's current flows between the nodes whose voltage
// it is, except an OTA's: it senses its inputs and drives its output.
//
// States are physical (Gx*v + i of each reactive element), so variable
// resistors (a potentiometer) can change at any time without a discontinuity.
// Their effect on the matrices is applied as an exact low-rank (Woodbury)
// update, so moving them is cheap: setResistor() then updateMatrices().
// A variable inductor works the same way: the change of its trapezoidal
// conductance is a hidden variable resistor across it (setInductor()).
#pragma once

#include <vector>

#include "Dense.h"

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
    double Ise = 166.7e-15; // base-emitter leakage saturation current (A)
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
    // sign: +1 NPN, -1 PNP. The charges (Tf, Tr) at the last two steps; the Now values and
    // their slopes are currents()' scratch, for the step being solved.
    struct Bjt {
        int c, b, e;
        NpnParams p;
        double sign = 1.0, vcrit = 0;
        bool charged = false;  // Tf, Tr, Cje or Cjc set
        double qbeLast = 0, qbcLast = 0, qbe2 = 0, qbc2 = 0;  // q[n-1], q[n-2]
        mutable double qbeNow = 0, qbcNow = 0, dqbeBe = 0, dqbeBc = 0, dqbcBc = 0;
    };
    // sign: +1 N-channel, -1 P-channel.
    struct Jfet { int d, g, s; JfetParams p; double sign = 1.0, vcrit = 0; };
    struct Vcvs { int op, on, cp, cn; double gain; };
    struct Transformer { int p, pn, s, sn; double turns; };
    struct Clamp { int node; ClampParams p; double vcrit = 0; };
    struct Diode { int a, b; DiodeParams p; double vcrit = 0; bool pair = false; };
    struct Conductance { int a, b; double g0, g; };  // g0: the fixed resistor's
    // port: its first port, from firstOtaPort(); bias: Iabc without a pin (setOtaBias).
    struct Ota { int inP, inN, out, abc; OtaParams p; int port = 0; double bias = 0, vcrit = 0; };
    struct OtaPort { int ota; bool pin; };  // an OTA's port: its bias pin's diode, or its inputs

    int numNodes = 0;
    std::vector<Branch> resistors;
    std::vector<int> variableIds;  // indices into resistors
    std::vector<Reactive> reactives;
    std::vector<int> variableInductors;  // indices into reactives
    std::vector<Branch> sources;
    std::vector<Vcvs> vcvss;
    std::vector<Transformer> transformers;
    std::vector<Bjt> bjts;
    std::vector<Jfet> jfets;
    std::vector<Clamp> clamps;
    std::vector<Diode> diodes;
    std::vector<Conductance> conductances;
    std::vector<Ota> otas;
    std::vector<OtaPort> otaPorts;
    std::vector<Branch> outputs;

    // Sizes: nx states, nu inputs, nv non-linear ports (2 per transistor, then 2 per JFET,
    // then 1 per clamp, 1 per diode, 1 per conductance, then per OTA its pin's and its inputs'),
    // ny outputs, nr variable resistors, m MNA unknowns (nodes, sources, VCVSs).
    int nx = 0, nu = 0, nv = 0, ny = 0, nr = 0, m = 0;
    int ins = 0, outs = 0;  // what drives the system: x, u, i; what comes out of it: x, y, v
    double fs = 48000.0;

    // All these are kept by input, a row for each (a state, a source, a port's current) with what it
    // does to every output, so that a product adds up whole rows (addRows()): transposed, against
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
    double* i() { return z.data() + nx + nu; }
    detail::Mat J;  // the ports' current Jacobian: block diagonal, only the blocks are written
    // Scratch for updateMatrices() and process(), sized by prepare(): they run on the audio
    // thread (Wah::setControls, Wah::process) and must not allocate.
    detail::Mat potA, LdG, LW, newtonWork;
    std::vector<int> livePorts;      // newtonSolve(): the ports in the elimination, then the others
    std::vector<double*> stepRows;   // their rows of the step's matrix, for the solve at hand
    std::vector<int> pivots;         // where eliminate() found its pivots, the last time
    // The last matrix newtonSolve() eliminated for the circuit's own step (newtonWork, livePorts),
    // kept for chordSolve(), and the ports its pivot rows are; keptLive: its live ports, -1 none yet.
    detail::Mat keptWork;
    std::vector<int> keptLivePorts, keptOrder;
    int keptLive = -1;
    std::vector<double> vStart;  // process(): the predicted v, to start Newton from
    int factorizations = 0;  // see lastFactorizations()
    struct PortBlock { int start, size; };
    std::vector<PortBlock> blocks;  // per port, blockStart() and blockSize(), set by prepare()
    // How limitPort() limits a port's step: a junction's (with its sign: +1, or -1 reversed), an
    // antiparallel pair's, a clamp's (towards whichever rail it heads), within a window (vt: its
    // half width), or not at all.
    struct PortLimit {
        enum Kind : unsigned char { kNone, kJunction, kPair, kClamp, kWindow } kind = kNone;
        double sign = 1.0, vt = 0.0, vcrit = 0.0, high = 0.0, low = 0.0;
    };
    std::vector<PortLimit> limits;  // per port, limitOf(), set by prepare()
    std::vector<double> step;
    std::vector<double> potDG, potStep;  // per variable resistor: 1/R - 1/base; scratch
    std::vector<double> outScale;  // per output: 2 gx for a state, else 1
    std::vector<double> next;  // process(): S z
    std::vector<double> dcVoltages;
    int iterations = 0;
    bool fellBack = false;  // process(): see lastFellBack()
    bool charging = false;  // transistor charges in currents(): not while finding the DC point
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
    // g->d; an OTA's its bias pin's (if it has the pin) and its inputs'.
    int nBjtPorts() const { return 2 * (int)bjts.size(); }
    int nTwoPorts() const { return nBjtPorts() + 2 * (int)jfets.size(); }  // transistors and JFETs
    int firstDiodePort() const { return nTwoPorts() + (int)clamps.size(); }
    int firstConductancePort() const { return firstDiodePort() + (int)diodes.size(); }
    int firstOtaPort() const { return firstConductancePort() + (int)conductances.size(); }
    const Jfet& jfetOf(int k) const { return jfets[(size_t)((k - nBjtPorts()) / 2)]; }
    const OtaPort& otaPortOf(int k) const { return otaPorts[(size_t)(k - firstOtaPort())]; }
    const Ota& otaOf(int k) const { return otas[(size_t)otaPortOf(k).ota]; }
    int portA(int k) const {
        if (k < nBjtPorts()) return bjts[(size_t)(k / 2)].b;
        if (k < nTwoPorts()) return jfetOf(k).g;
        if (k < firstDiodePort()) return clamps[(size_t)(k - nTwoPorts())].node;
        if (k < firstConductancePort()) return diodes[(size_t)(k - firstDiodePort())].a;
        if (k < firstOtaPort()) return conductances[(size_t)(k - firstConductancePort())].a;
        return otaPortOf(k).pin ? otaOf(k).abc : otaOf(k).inP;
    }
    int portB(int k) const {
        if (k < nBjtPorts()) return k % 2 == 0 ? bjts[(size_t)(k / 2)].e : bjts[(size_t)(k / 2)].c;
        if (k < nTwoPorts()) return k % 2 == 0 ? jfetOf(k).s : jfetOf(k).d;
        if (k < firstDiodePort()) return ground;
        if (k < firstConductancePort()) return diodes[(size_t)(k - firstDiodePort())].b;
        if (k < firstOtaPort()) return conductances[(size_t)(k - firstConductancePort())].b;
        return otaPortOf(k).pin ? ground : otaOf(k).inN;
    }
    bool otaInputs(int k) const { return k >= firstOtaPort() && !otaPortOf(k).pin; }
    int currentA(int k) const { return otaInputs(k) ? ground : portA(k); }
    int currentB(int k) const { return otaInputs(k) ? otaOf(k).out : portB(k); }
    int blockStart(int k) const {
        if (k < nTwoPorts()) return k & ~1;
        return k < firstOtaPort() ? k : firstOtaPort() + otaOf(k).port;
    }
    int blockSize(int k) const {
        if (k < nTwoPorts()) return 2;
        return k < firstOtaPort() || otaOf(k).abc < 0 ? 1 : 2;
    }
    PortLimit limitOf(int k) const;
    double limitPort(int k, double target, double old) const;
    // Size m, or m + the inductors for DC.
    void stampSystem(detail::Mat& M, bool dc) const;
    void currents(const double* vj, double* ij, detail::Mat& jac) const;
    void addBjt(int c, int b, int e, const NpnParams& p, double sign);
    void addJfet(int d, int g, int s, const JfetParams& p, double sign);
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
    bool takeStep(double& largest);
    // Steps g taken to v, converged: currents to first order, the charges.
    void finishStep();
    bool solveShunted(const double* pp, const detail::Mat& FF, int maxIterations);
    bool solveFlip();
};

}  // namespace pedal

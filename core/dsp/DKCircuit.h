// Generic nodal DK-method circuit simulator (Yeh / Holters & Zoelzer).
//
// The circuit is described as a netlist (resistors, capacitors, inductors,
// voltage sources, voltage-controlled voltage sources, NPN transistors and diode
// clamps). Reactive elements are discretised with the
// trapezoidal rule; the result is a non-linear state-space system
//
//   p    = D x + E u
//   v    = p + F i(v)          (solved per sample with Newton's method)
//   y    = Dy x + Ey u + Fy i
//   x'   = A x + B u + C i
//
// where x holds one state per capacitor/inductor, u the source voltages,
// v/i the voltages/currents of the non-linear ports (two per NPN, one per clamp)
// and y the probed outputs.
//
// States are physical (Gx*v + i of each reactive element), so variable
// resistors (a potentiometer) can change at any time without a discontinuity.
// Their effect on the matrices is applied as an exact low-rank (Woodbury)
// update, so moving them is cheap: setResistor() then updateMatrices().
// A variable inductor works the same way: the change of its trapezoidal
// conductance is a hidden variable resistor across it (setInductor()).
#pragma once

#include <utility>
#include <vector>

#include "Dense.h"

namespace pedal {

// Ebers-Moll transistor plus the Gummel-Poon terms that matter at audio
// frequencies and these bias currents: forward Early effect and base-emitter leakage.
// Defaults: MPSA18. Models state their transistors explicitly (Transistors.h).
struct NpnParams {
    double Is = 33.58e-15;  // saturation current (A)
    double Bf = 2365.0;     // forward current gain
    double Br = 5.774;      // reverse current gain
    double Vaf = 100.0;     // forward Early voltage (V)
    double Ise = 166.7e-15; // base-emitter leakage saturation current (A)
    double Ne = 1.579;      // base-emitter leakage emission coefficient
    double Vt = 0.0258646;  // thermal voltage at 27 C, as in SPICE (V)
};

// Two ideal diodes (saturation current Is, emission coefficient 1) from a node to two
// fixed voltages: one conducts above vHigh, the other below vLow. An op-amp's output
// limit, as one non-linear port.
struct ClampParams {
    double vHigh = 7.0, vLow = 2.0;  // voltages the diodes go to (V)
    double Is = 1e-14;               // saturation current (A)
    double Vt = 0.0258646;           // thermal voltage at 27 C (V)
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
    void addNpn(int c, int b, int e, const NpnParams& p);
    void addClamp(int node, const ClampParams& p);    // the diodes' other ends are fixed voltages
    int addOutput(int pos, int neg);                  // returns output index into y

    void setResistor(int id, double ohms);
    void setInductor(int id, double henries);
    double inductance(int id) const { return reactives[(size_t)id].value; }
    // The nodes an inductor connects (a, b).
    std::pair<int, int> inductorNodes(int id) const { return {reactives[(size_t)id].a, reactives[(size_t)id].b}; }

    // Builds the discrete system for this sample rate, finds the DC operating
    // point for the given source voltages and initialises the states from it.
    void prepare(double sampleRate, const std::vector<double>& dcSources);

    // Applies the current values of the variable resistors. Keeps the states.
    void updateMatrices();

    // One time step. u: source voltages (size numInputs), y: outputs (size numOutputs).
    void process(const double* u, double* y);

    int numInputs() const { return (int)sources.size(); }
    int numOutputs() const { return (int)outputs.size(); }
    int lastIterations() const { return iterations; }

    // Node voltages of the DC operating point found by prepare() (index = node id).
    const std::vector<double>& dcNodeVoltages() const { return dcVoltages; }

private:
    struct Branch { int a, b; double value; bool variable; };
    // gx: trapezoidal conductance now; gxBase: the one stamped by buildBase (a variable inductor's
    // difference is its resistor `delta`); vLast: its voltage at the last step.
    struct Reactive { int a, b; double value; bool inductor; double gx = 0, gxBase = 0, vLast = 0; int delta = -1; };
    struct Npn { int c, b, e; NpnParams p; double vcrit = 0; };
    struct Vcvs { int op, on, cp, cn; double gain; };
    struct Clamp { int node; ClampParams p; double vcrit = 0; };

    int numNodes = 0;
    std::vector<Branch> resistors;
    std::vector<int> variableIds;  // indices into resistors
    std::vector<Reactive> reactives;
    std::vector<Branch> sources;
    std::vector<Vcvs> vcvss;
    std::vector<Npn> npns;
    std::vector<Clamp> clamps;
    std::vector<Branch> outputs;

    // Sizes: nx states, nu inputs, nv non-linear ports (2 per NPN, then 1 per clamp),
    // ny outputs, nr variable resistors, m MNA unknowns (nodes, sources, VCVSs).
    int nx = 0, nu = 0, nv = 0, ny = 0, nr = 0, m = 0;
    int rows = 0, cols = 0;  // rows: x, v, y projections; cols: x, u, i excitations
    double fs = 48000.0;

    // Projected inverse of the system without the variable resistors (K0) and
    // the low-rank factors that add them back: K = K0 - L W Pr.
    detail::Mat K0, K, L, Pr, M0, W;

    // State-space matrices, and the state, the ports' voltages, currents and Newton step.
    detail::Mat A, B, C, D, E, F, Dy, Ey, Fy;
    std::vector<double> x, p, v, i, g;
    detail::Mat J;  // the ports' current Jacobian: block diagonal, only the blocks are written
    // Scratch for updateMatrices() and process(), sized by prepare(): they run on the audio
    // thread (Wah::setControls, Wah::process) and must not allocate.
    detail::Mat potA, LW, newtonWork;
    std::vector<double> xNext;
    std::vector<double> dcVoltages;
    int iterations = 0;

    // Port k's incidence (current flows from A to B through the element) and its block:
    // the ports of one element, whose currents depend on each other's voltages.
    int nNpnPorts() const { return 2 * (int)npns.size(); }
    int portA(int k) const { return k < nNpnPorts() ? npns[(size_t)(k / 2)].b : clamps[(size_t)(k - nNpnPorts())].node; }
    int portB(int k) const {
        if (k >= nNpnPorts()) return ground;
        return k % 2 == 0 ? npns[(size_t)(k / 2)].e : npns[(size_t)(k / 2)].c;
    }
    int blockStart(int k) const { return k < nNpnPorts() ? (k & ~1) : k; }
    int blockSize(int k) const { return k < nNpnPorts() ? 2 : 1; }
    double limitPort(int k, double target, double old) const;
    // Size m, or m + the inductors for DC.
    void stampSystem(detail::Mat& M, bool dc, bool withVariable) const;
    void currents(const double* vj, double* ij, detail::Mat& jac) const;
    void buildBase();
    void solveDc(const std::vector<double>& dcSources);
    bool newtonSolve(const double* pp, const detail::Mat& FF, int maxIterations);
};

}  // namespace pedal

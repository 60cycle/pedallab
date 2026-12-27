#include "DKCircuit.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "Exp.h"
#include "Log1p.h"
#include "Pow.h"
#include "Tanh.h"

// Whether fourTriodes() is there: where exp4() and its kind are, but not in a build that is itself for a CPU
// with fused multiply-adds (-march=native). There GCC fuses products of tubeCurrents() with the sums that
// take them, and not the same ones in vectors.
#if PEDALLAB_EXP4 && !defined(__FMA__)
#define PEDALLAB_FOUR_TRIODES 1
#else
#define PEDALLAB_FOUR_TRIODES 0
#endif

namespace pedal {

using detail::Mat, detail::SetTo, detail::AddTo, detail::Residual, detail::sumPass,
    detail::sumWideRows, detail::sumWideRowsAvx, detail::subtractFromRows, detail::dotAdd, detail::smallDot,
    detail::minusDots, detail::anyAbove, detail::maxAbs, detail::isZero, detail::kChordFactors,
    detail::luDecompose, detail::luSolve, detail::smallSolve, detail::eliminate, detail::solveAgain,
    detail::divisor, detail::over, detail::kFewPorts, detail::kLiveSlope, detail::kConverged, detail::Stepped,
    detail::smallStep, detail::smallStepAvx, detail::movingStep, detail::movingStepAvx, detail::Two,
    detail::StepOrder, detail::kLanes, detail::ofEach, detail::load, detail::lane, detail::quotient;

namespace {

// A step limitPort() changed by more than this (V) was limited; by less, only rounded, on its way
// through a clamp's voltage and back.
constexpr double kLimited = 1e-12;
// process() tries chordSolve() first in a circuit of at least kChordPorts ports, where building
// and factoring the step's matrix is most of a step's cost (in a smaller one, and in one with
// tubes, the currents are, and the chord's extra steps cost more than they save). A chord step
// must be at most kChordRatio of the last, and kChordIterations of them converge, or Newton takes
// over.
constexpr int kChordPorts = 10;
constexpr double kChordRatio = 0.3;
constexpr int kChordIterations = 8;
// chordSolve() takes a kept matrix's inverse from this sample on that it is used for. Working it out costs
// several steps, and many a matrix is replaced after one sample or two.
constexpr int kInvertAt = 3;
// stepByCurrents() solves for a port's current where it moves with the voltages: where one of its
// slopes, times the most a current does to a voltage (the largest element of the step's F, in
// ohms: megohms in a sample's, a teraohm at DC for a node only capacitors hold), is above this.
// Below it the current is a millionth of the step, and the step that ends a solve is under
// kConverged: within 1e-12 V.
constexpr double kMoving = 1e-6;

// What deviceCurrents() works out: the currents (values), their slopes, or both. Types of this
// file's own rather than an enum in DKCircuit.h: deviceCurrents() of each is then a function of
// this file's own, which GCC inlines into its one caller. One of an enum's value it leaves a call,
// through the PLT in a plugin.
struct Values { static constexpr bool values = true, slopes = false; };
struct Slopes { static constexpr bool values = false, slopes = true; };
struct Both { static constexpr bool values = true, slopes = true; };

// An OTA's slope takes the cosh of no more than this: its square is still a number.
constexpr double kMostCosh = 300.0;

// A tube's grid this many Vt under its cathode carries -Is, whatever more it is: Is e^-38 is under
// half the last bit of Is.
constexpr double kGridOff = -38.0;

// e^x, up to e^80, and none below e^-80: what a junction biased that far off adds is lost next to
// the 1 it is taken from, and its slope next to any other's.
double safeExp(double x) { return x < -80.0 ? 0.0 : std::exp(std::min(x, 80.0)); }

// A junction's critical voltage, from which SPICE limits its steps (pnjlim).
double vcrit(double vt, double is) { return vt * std::log(vt / (std::sqrt(2.0) * is)); }

// SPICE junction voltage limiting: keeps Newton from overshooting on the exponential.
double pnjlim(double vnew, double vold, double vt, double vcrit) {
    if (vnew > vcrit && std::abs(vnew - vold) > 2.0 * vt) {
        if (vold > 0.0) {
            const double arg = 1.0 + (vnew - vold) / vt;
            return arg > 0.0 ? vold + vt * std::log(arg) : vcrit;
        }
        return vt * std::log(vnew / vt);
    }
    return vnew;
}

// The w with w + ln w = x (Wright's omega function): what a diode in series with a resistor
// carries, in closed form. Newton's method from e^x below 1 and x - ln x above; far below 0 its
// series e^x - e^2x + ..., whose next term (3/2 e^3x) is lost in rounding.
double wrightOmega(double x) {
    if (x < -19.0) {
        const double e = safeExp(x);
        return e - e * e;
    }
    double w = x < 1.0 ? std::exp(x) : x - std::log(x);
    for (int n = 0; n < 8; ++n) {
        const double step = w * (w + std::log(w) - x) / (w + 1.0);
        w -= step;
        if (std::abs(step) <= 1e-15 * w) break;
    }
    return w;
}

// Value of an incidence (a, b) applied to a node-voltage vector (index = node - 1).
inline double proj(const double* s, int a, int b) {
    return (a ? s[a - 1] : 0.0) - (b ? s[b - 1] : 0.0);
}

// From how many columns on a matrix is a wide one, whose products are handed to a function (Dense.h):
// from eight to the twin, on a CPU with AVX (asked here once), else from twelve to the kernel.
const bool kAvx = detail::hasAvx();
const int kWide = kAvx ? 8 : 12;

// A product b M of the kind given (SetTo, AddTo, Residual), `to` its vectors: sumRows(). A narrower
// matrix is a single pass, which runs here: the call would cost about what a wider pass saves.
template <class Kind, class... Vectors>
inline void product(const Mat& M, const double* b, Vectors... to) {
    if (M.width() < kWide) sumPass<Kind, 8>(M, 0, b, to...);
    else if (kAvx) sumWideRowsAvx<Kind>(M, b, to...);
    else sumWideRows<Kind>(M, b, to...);
}

#if PEDALLAB_EXP4
const bool kExp4 = detail::hasExp4(), kTanh4 = detail::hasTanh4();
// From how many OTAs on workOutOtas() takes them four at a time: the library is quicker with one.
constexpr size_t kFewestOtas = 2;
#endif

// A chord step by the kept matrix's factors (Dense.h).
const auto chordStep = kAvx ? detail::chordStepAvx : detail::chordStep;

// The Newton steps by columns (Dense.h), for each number of ports that take part from 1 on: of a circuit of
// up to four ports, of one of up to eight, and of one with tubes.
template <int lanes, int... n>
auto stepsOfFew(std::integer_sequence<int, n...>) {
    return std::array{kAvx ? smallStepAvx<n + 1, lanes> : smallStep<n + 1, lanes>...};
}
template <int... n>
auto stepsOfMoving(std::integer_sequence<int, n...>) {
    return std::array{kAvx ? movingStepAvx<n + 1> : movingStep<n + 1>...};
}
const auto stepOf4 = stepsOfFew<4>(std::make_integer_sequence<int, 4>{});
const auto stepOf8 = stepsOfFew<8>(std::make_integer_sequence<int, kFewPorts>{});
const auto stepOfMoving = stepsOfMoving(std::make_integer_sequence<int, kFewPorts>{});

}  // namespace

int DKCircuit::addNode() { return ++numNodes; }

int DKCircuit::addResistor(int a, int b, double ohms, bool variable) {
    resistors.push_back({a, b, ohms});
    if (variable) variableIds.push_back((int)resistors.size() - 1);
    return (int)resistors.size() - 1;
}

void DKCircuit::addCapacitor(int a, int b, double f) { reactives.push_back({a, b, f, false}); }
int DKCircuit::addInductor(int a, int b, double h, bool variable) {
    reactives.push_back({a, b, h, true});
    if (variable) {
        reactives.back().delta = addResistor(a, b, kOpen, true);
        variableInductors.push_back((int)reactives.size() - 1);
    }
    return (int)reactives.size() - 1;
}

int DKCircuit::addVoltageSource(int pos, int neg) {
    sources.push_back({pos, neg, 0.0});
    return (int)sources.size() - 1;
}

void DKCircuit::addVcvs(int outPos, int outNeg, int ctrlPos, int ctrlNeg, double gain) {
    vcvss.push_back({outPos, outNeg, ctrlPos, ctrlNeg, gain});
}

void DKCircuit::addTransformer(int p, int pn, int s, int sn, double turns) {
    transformers.push_back({p, pn, s, sn, turns});
}

void DKCircuit::addBjt(int c, int b, int e, const NpnParams& p, double sign) {
    bjts.push_back({.c = c, .b = b, .e = e, .p = p, .sign = sign, .vcrit = vcrit(p.Vt, p.Is)});
}

void DKCircuit::addNpn(int c, int b, int e, const NpnParams& p) { addBjt(c, b, e, p, 1.0); }

void DKCircuit::addPnp(int c, int b, int e, const NpnParams& p) { addBjt(c, b, e, p, -1.0); }

void DKCircuit::addJfet(int d, int g, int s, const JfetParams& p, double sign) {
    jfets.push_back({.d = d, .g = g, .s = s, .p = p, .sign = sign, .vcrit = vcrit(p.N * p.Vt, p.Is)});
}

void DKCircuit::addNjf(int d, int g, int s, const JfetParams& p) { addJfet(d, g, s, p, 1.0); }

void DKCircuit::addDiode(int anode, int cathode, const DiodeParams& p) {
    diodes.push_back({anode, cathode, p, vcrit(p.N * p.Vt, p.Is)});
}

void DKCircuit::addDiodePair(int a, int b, const DiodeParams& p) {
    diodes.push_back({a, b, p, vcrit(p.N * p.Vt, p.Is), true});
}

// Between its rails, 40 Vt from both (about 1 V), a clamp carries under Is e^-40 (1e-31 A from the
// op-amps' 1e-14): none, and the Newton step leaves it out.
void DKCircuit::addClamp(int node, const ClampParams& p) {
    clamps.push_back({node, p, vcrit(p.Vt, p.Is), p.vLow + 40.0 * p.Vt, p.vHigh - 40.0 * p.Vt});
}

int DKCircuit::addOta(int inPos, int inNeg, int out, int abc, const OtaParams& p) {
    const int id = (int)otas.size();
    otas.push_back({.inP = inPos, .inN = inNeg, .out = out, .abc = abc, .p = p, .port = (int)otaPorts.size(),
                    .vcrit = vcrit(p.N * p.Vt, p.Is)});
    if (abc >= 0) otaPorts.push_back({id, true});
    otaPorts.push_back({id, false});
    return id;
}

void DKCircuit::addTriode(int plate, int grid, int cathode, const TriodeParams& p) {
    addTube(plate, -1, grid, cathode,
            {.Mu = p.Mu, .Ex = p.Ex, .Kg1 = p.Kg1, .Kg2 = 0.0, .Kp = p.Kp, .Kvb = p.Kvb, .Rgi = p.Rgi, .Is = p.Is, .Vt = p.Vt});
}

void DKCircuit::addPentode(int plate, int screen, int grid, int cathode, const PentodeParams& p) {
    addTube(plate, screen, grid, cathode, p);
}

void DKCircuit::addTube(int plate, int screen, int grid, int cathode, const PentodeParams& p) {
    tubes.push_back({.p = plate, .g = grid, .k = cathode, .g2 = screen, .q = p, .port = (int)tubePorts.size(),
                     .gridLog = std::log(p.Is * p.Rgi / p.Vt), .invMu = 1.0 / p.Mu,
                     .Vt = divisor(p.Vt), .Rgi = divisor(p.Rgi), .Kp = divisor(p.Kp), .Kg1 = divisor(p.Kg1),
                     .Ex = divisor(p.Ex)});
    for (int e = 0; e < (screen < 0 ? 2 : 3); ++e) tubePorts.push_back({(int)tubes.size() - 1, e});
}

int DKCircuit::addConductance(int a, int b, double siemens) {
    addResistor(a, b, 1.0 / siemens);
    conductances.push_back({a, b, siemens, siemens});
    return (int)conductances.size() - 1;
}

int DKCircuit::addOutput(int pos, int neg) {
    outputs.push_back({pos, neg, 0.0});
    return (int)outputs.size() - 1;
}

void DKCircuit::setResistor(int id, double ohms) { resistors[id].value = ohms; }

void DKCircuit::setInductor(int id, double henries) {
    auto& r = reactives[id];
    r.value = henries;
    if (r.delta < 0 || fs <= 0.0) return;
    // conductance to add to the stamped one: positive for a smaller inductor, negative for a larger
    const double d = 1.0 / (2.0 * fs * henries) - r.gxBase;
    resistors[r.delta].value = std::abs(d) < 1e-15 ? kOpen : 1.0 / d;
}

// Transistor currents. Ports per transistor: (vbe, vbc). Branch currents:
// b->e carries the emitter current, b->c carries minus the collector current.
//   ic = (iF - iR)(1 - vbc/Vaf) - iR/Br
//   ib = iF/Bf + Ise (exp(vbe/(Ne Vt)) - 1) + iR/Br + Isc (exp(vbc/(Nc Vt)) - 1)
// A PNP runs the same equations on the reversed voltages and reverses the currents, so
// its Jacobian is the NPN's at the reversed voltages.
// Charges (when charging): qbe = Tf iF (1 - vbc/Vaf) for vbe > 0, else Tf iF, plus Cje vbe;
// qbc = Tr iR + Cjc vbc. The junction capacitances are here rather than linear capacitors in
// the network so they share the damped integration: on a low-resistance path they make modes
// far faster than a sample.
// Their currents add to the ports' (b->e, b->c), by BDF2 (Gear-2): i = fs (1.5 q[n] - 2 q[n-1]
// + 0.5 q[n-2]). Second order like the trapezoidal rule of the linear capacitors, but damped: a
// junction switching off leaves its charge with nothing else to settle it, and the trapezoidal
// rule then rings at the sample rate (SPICE avoids that with smaller steps).
//
// The equations are written for one transistor (Num a double) or for several side by side (a Two or a
// Quad, Lanes.h). A transistor's equations divide by its constants, and where that takes the CPU's one
// divider, two transistors go through it in the time of one. Part: see deviceCurrents().
template <class Part, class Num>
inline void DKCircuit::bjtCurrents(const BjtLanes<Num>& q, const double* vj, double* ij, Mat& jac) const {
    constexpr bool values = Part::values, slopes = Part::slopes, keep = values && !slopes;
    constexpr int lanes = kLanes<Num>;
    const Num s = q.sign;
    // The junctions' exponentials and slopes. A card without base-emitter leakage (Ise 0) has no junction
    // for it: el and gL are 0, as for one biased far off. Beside a transistor that has one it gets one
    // too, whose el its Ise makes a zero of. Either way ib and dib_be get a zero added below, which
    // changes neither by a bit, as neither is ever -0. The same goes for Isc.
    const auto take = [&](int at, Num& e, Num& slope) {
        e = load<Num>(junctionExp.data() + at);
        slope = load<Num>(junctionSlope.data() + at);
    };
    Num ef, gF, er, gR, el{}, gL{}, ec{}, gC{};
    take(q.on, ef, gF);
    take(q.off, er, gR);
    if (q.leaks) take(q.on + lanes, el, gL);
    if (q.leaksBack) take(q.off + lanes, ec, gC);
    // worked out with the currents; the slopes alone start from the ones kept
    Num vbe = q.vbe, vbc{}, early = q.early, iF = q.iF, iR = q.iR;
    if (values) {
        // the voltages one by one, as they were stored just now (workOutFourJunctions())
        const auto volts = [&](int port) { return ofEach<Num>([&](int l) { return vj[q.port[l] + port]; }); };
        vbe = s * volts(0);
        vbc = s * volts(1);
        early = 1.0 - vbc / load<Num>(q.Vaf.by);  // ready long before the exponentials: quotient() would gain nothing
        iF = q.Is * (ef - 1.0);
        iR = q.Is * (er - 1.0);
    }
    if (keep) {
        q.vbe = vbe;
        q.early = early;
        q.iF = iF;
        q.iR = iR;
    }
    const Num ic = (iF - iR) * early - quotient(iR, q.Br);
    Num ib = quotient(iF, q.Bf) + q.Ise * (el - 1.0) + quotient(iR, q.Br);
    const Num dic_be = gF * early;
    const Num dic_bc = -gR * early - quotient(iF - iR, q.Vaf) - quotient(gR, q.Br);
    const Num dib_be = quotient(gF, q.Bf) + gL;
    Num dib_bc = quotient(gR, q.Br);
    if (q.leaksBack) {
        ib += q.Isc * (ec - 1.0);
        dib_bc += gC;
    }
    Num ie = s * (ic + ib), minusIc = -s * ic;  // the ports' currents
    Num g00 = dic_be + dib_be, g01 = dic_bc + dib_bc, g10 = -dic_be, g11 = -dic_bc;
    if (charging && q.charged) {
        const double k = 1.5 * fs;
        if (values) {
            q.now.qbe = q.Tf * iF;
            q.now.qbe = vbe > 0.0 ? q.now.qbe * early : q.now.qbe;
            q.now.qbe += q.Cje * vbe;
            q.now.qbc = q.Tr * iR + q.Cjc * vbc;
            ie += s * fs * (1.5 * q.now.qbe - 2.0 * q.last.qbe + 0.5 * q.before.qbe);
            minusIc += s * fs * (1.5 * q.now.qbc - 2.0 * q.last.qbc + 0.5 * q.before.qbc);
        }
        if (slopes) {
            q.dqbeBe = q.Tf * gF;
            q.dqbeBe = vbe > 0.0 ? q.dqbeBe * early : q.dqbeBe;
            q.dqbeBe += q.Cje;
            q.dqbeBc = vbe > 0.0 ? -q.Tf * iF / load<Num>(q.Vaf.by) : Num{};
            q.dqbcBc = q.Tr * gR + q.Cjc;
            g00 += k * q.dqbeBe;
            g01 += k * q.dqbeBc;
            g11 += k * q.dqbcBc;
        }
    }
    for (int l = 0; l < lanes; ++l) {
        const int r0 = q.port[l], r1 = r0 + 1;
        if (values) {
            ij[r0] = lane(ie, l);
            ij[r1] = lane(minusIc, l);
        }
        if (slopes) {
            double *const row0 = jac.row(r0), *const row1 = jac.row(r1);
            row0[r0] = lane(g00, l);
            row0[r1] = lane(g01, l);
            row1[r0] = lane(g10, l);
            row1[r1] = lane(g11, l);
        }
    }
}

#if PEDALLAB_QUAD
// For four transistors it is a function of its own, for a CPU with AVX2: as part of one for any CPU, GCC would
// take a Quad in halves.
#define PEDALLAB_FOUR_BJTS(Part)                                               \
    template __attribute__((target("avx2"))) void DKCircuit::bjtCurrents<Part>( \
        const BjtLanes<detail::Quad>&, const double*, double*, Mat&) const;
PEDALLAB_FOUR_BJTS(Values)
PEDALLAB_FOUR_BJTS(Slopes)
PEDALLAB_FOUR_BJTS(Both)
#undef PEDALLAB_FOUR_BJTS
#endif

// A JFET's channel (q: its card, JfetParams, or those of four, JfetFour) in normal mode: f(vgst, v = vds >= 0) and its
// slopes in vgst (gm) and vds (gds). One JFET goes one way, four side by side go them all, and each keeps its own.
template <class Num, class Card>
inline void jfetChannel(const Card& q, const Num& vgst, const Num& v, Num& f, Num& gm, Num& gds) {
    const auto off = vgst <= 0.0;
    if constexpr (kLanes<Num> == 1) {
        if (off) {
            f = gm = gds = 0.0;
            return;
        }
    }
    const Num lam = 1.0 + q.Lambda * v;
    const Num c = v * (2.0 * vgst - v);
    const auto below = v < vgst;  // below saturation
    f = below ? q.Beta * c * lam : q.Beta * vgst * vgst * lam;
    gm = below ? 2.0 * q.Beta * v * lam : 2.0 * q.Beta * vgst * lam;
    gds = below ? 2.0 * q.Beta * (vgst - v) * lam + q.Beta * q.Lambda * c : q.Beta * q.Lambda * vgst * vgst;
    if constexpr (kLanes<Num> > 1) {
        f = off ? Num{} : f;
        gm = off ? Num{} : gm;
        gds = off ? Num{} : gds;
    }
}

#if PEDALLAB_QUAD
template __attribute__((target("avx2"))) void jfetChannel(const DKCircuit::JfetFour&, const detail::Quad&,
                                                          const detail::Quad&, detail::Quad&, detail::Quad&,
                                                          detail::Quad&);

// p[0], p[2], p[4] and p[6]: of four JFETs' numbers, two of each JFET, the first ones.
static inline detail::Quad ofFourJfets(const double* p) { return detail::Quad{p[0], p[2], p[4], p[6]}; }

// Four JFETs side by side: what deviceCurrents() does with one.
template <class Part>
__attribute__((target("avx2"))) void DKCircuit::fourJfets(const JfetFour& q, const double* vj, double* ij, Mat& jac) const {
    using detail::Quad;
    constexpr bool values = Part::values, slopes = Part::slopes, keep = values && !slopes;
    const double *const e = junctionExp.data() + q.gates, *const g = junctionSlope.data() + q.gates;
    Quad vgs = q.vgs, vgd = q.vgd;
    if (values) {
        vgs = q.sign * ofFourJfets(vj + q.port);
        vgd = q.sign * ofFourJfets(vj + q.port + 1);
    }
    if (keep) {
        q.vgs = vgs;
        q.vgd = vgd;
    }
    const Quad vds = vgs - vgd;
    const auto normal = vds >= 0.0;  // else drain and source are swapped
    const Quad vgst = (normal ? vgs : vgd) - q.Vto, v = normal ? vds : -vds;
    Quad f, gm, gds;
    jfetChannel(q, vgst, v, f, gm, gds);
    const Quad both = gm + gds;
    const Quad id = normal ? f : -f, didGs = normal ? both : gds, didGd = normal ? -gds : -both;
    if (values) {
        const Quad is = q.sign * (q.Is * (ofFourJfets(e) - 1.0) + id);
        const Quad ix = q.sign * (q.Is * (ofFourJfets(e + 1) - 1.0) - id);
        for (int l = 0; l < 4; ++l) {
            ij[q.port + 2 * l] = is[l];
            ij[q.port + 2 * l + 1] = ix[l];
        }
    }
    if (slopes) {
        const Quad g00 = ofFourJfets(g) + didGs, g10 = -didGs, g11 = ofFourJfets(g + 1) - didGd;
        for (int l = 0; l < 4; ++l) {
            const int r0 = q.port + 2 * l, r1 = r0 + 1;
            double *const row0 = jac.row(r0), *const row1 = jac.row(r1);
            row0[r0] = g00[l];
            row0[r1] = didGd[l];
            row1[r0] = g10[l];
            row1[r1] = g11[l];
        }
    }
}
#endif

// The other devices.
// JFET ports (vgs, vgd): g->s carries the gate-source junction's current plus the channel's
// (drain to source), g->d the gate-drain junction's minus the channel's. A P-channel JFET is
// the N-channel's on reversed voltages, like a PNP.
// Clamp ports (node to ground): i = Is (exp((v - vHigh)/Vt) - 1) - Is (exp((vLow - v)/Vt) - 1).
// Diode ports (anode to cathode): i = Is (exp(v/(N Vt)) - 1); a pair's: i = Is (exp(v/(N Vt)) - exp(-v/(N Vt))).
// OTA ports: its bias pin's diode, as a diode's (if it has the pin), then its inputs':
// gain Iabc tanh(v / 2Vt) (OtaParams), Iabc the pin's current or the bias set.
// Tube ports (grid, plate and a pentode's screen, each to the cathode): TriodeParams and
// PentodeParams in DKCircuit.h. The grid is a diode (Is, Vt) in series with Rgi: with w the
// Wright omega of ln(Is Rgi / Vt) + (v + Is Rgi) / Vt, its current is w Vt / Rgi - Is.
// jac is block diagonal (2x2 per transistor, 1x1 per clamp and diode, 1x1 or 2x2 per OTA, 2x2
// per triode, 3x3 per pentode); only those entries are written. Some of a tube's are 0 whatever
// its voltages (its grid's current depends on the grid alone, its screen's not on the plate): they
// are never written, and stay the 0 that prepare() made them.
//
// deviceCurrents() works out every device but the tubes, and of each its currents (Part::values),
// their slopes (Part::slopes) or both: the chord method takes the currents alone in every step,
// and their slopes only after the step that converges; half of a transistor's divisions are its
// slopes'. A device's equations are written once, each statement for the part that needs it. The
// currents alone keep the device's terms, and the slopes alone start from those, so they are the
// same to the bit as with the currents. The terms are the device's voltages, and a transistor's vbe,
// 1 - vbc/Vaf, iF and iR: a compiler may fuse a product into the sum that takes it (FMA), and one
// worked out a second time, for the slopes alone, could round differently.
//
// The junctions' exponentials and slopes come before the devices, all of them (workOutJunctions()). In
// the devices' loops each exponential was a call, which leaves nothing in the vector registers. And
// with the exponentials there all at once, the slopes' divisions, one by one, would queue for the CPU's
// one divider. An OTA's tanh and cosh need nothing of the other devices either, and are begun as early
// (workOutOtas()).
template <class Part>
void DKCircuit::deviceCurrents(const double* vj, double* ij, Mat& jac) const {
    constexpr bool values = Part::values, slopes = Part::slopes, keep = values && !slopes;
    const double *const ej = junctionExp.data(), *const gj = junctionSlope.data();
    workOutJunctions<Part>(vj);
    if (!otas.empty()) workOutOtas<Part>(vj);
    if constexpr (kLanes<detail::Quad> == 4)
        for (const auto& q : bjtFours) bjtCurrents<Part>(q, vj, ij, jac);
    if constexpr (kLanes<Two> == 2)  // else all the others are in oddBjts (layOutBjts())
        for (const auto& q : bjtPairs) bjtCurrents<Part>(q, vj, ij, jac);
    for (const auto& q : oddBjts) bjtCurrents<Part>(q, vj, ij, jac);
    int on = nextOn, off = nextOff;  // the next junction of those that conduct, and of those mostly off
    size_t n = 0;  // the next JFET
#if PEDALLAB_QUAD
    // Four at a time only for the chord method: the small circuits, which Newton's solves, have two at most,
    // and would pay for the question.
    if constexpr (!(values && slopes))
        for (const JfetFour& q : jfetFours) {
            fourJfets<Part>(q, vj, ij, jac);
            n += 4;
            off += 8;
        }
#endif
    for (; n < jfets.size(); ++n) {
        const Jfet& j = jfets[n];
        const JfetParams& q = j.p;
        const double s = j.sign;
        const int r0 = firstJfetPort + (int)(2 * n), r1 = r0 + 1;
        Jfet::Terms terms = j.terms;
        auto& [vgs, vgd] = terms;
        const double egs = ej[off], ggs = gj[off++], egd = ej[off], ggd = gj[off++];
        if (values) {
            vgs = s * vj[r0];
            vgd = s * vj[r1];
        }
        const double vds = vgs - vgd;
        double f, gm, gds, id, didGs, didGd;
        if (vds >= 0.0) {  // id = f(vgs - Vto, vds)
            jfetChannel(q, vgs - q.Vto, vds, f, gm, gds);
            id = f;
            didGs = gm + gds;
            didGd = -gds;
        } else {  // drain and source swapped: id = -f(vgd - Vto, -vds)
            jfetChannel(q, vgd - q.Vto, -vds, f, gm, gds);
            id = -f;
            didGs = gds;
            didGd = -(gm + gds);
        }
        if (values) {
            ij[r0] = s * (q.Is * (egs - 1.0) + id);
            ij[r1] = s * (q.Is * (egd - 1.0) - id);
        }
        if (keep) j.terms = terms;
        if (slopes) {
            jac(r0, r0) = ggs + didGs;
            jac(r0, r1) = didGd;
            jac(r1, r0) = -didGs;
            jac(r1, r1) = ggd - didGd;
        }
    }
    for (int n = 0, count = (int)clamps.size(); n < count; ++n) {
        const Clamp& c = clamps[(size_t)n];
        const ClampParams& q = c.p;
        const int r = firstClampPort + n;
        Clamp::Terms terms = c.terms;
        auto& [idle, eh, el] = terms;
        if (values) {
            idle = vj[r] < c.idleTo && vj[r] > c.idleFrom;
            if (!idle) {
                eh = safeExp((vj[r] - q.vHigh) / q.Vt);
                el = safeExp((q.vLow - vj[r]) / q.Vt);
            }
        }
        if (keep) c.terms = terms;
        if (idle) {
            if (values) ij[r] = 0.0;
            if (slopes) jac(r, r) = 0.0;
            continue;
        }
        if (values) ij[r] = q.Is * (eh - 1.0) - q.Is * (el - 1.0);
        if (slopes) jac(r, r) = q.Is * (eh + el) / q.Vt;
    }
    for (size_t n = 0; n < diodes.size(); ++n) {
        const Diode& d = diodes[n];
        const DiodeParams& q = d.p;
        const int r = endClampPort + (int)n;  // theirs follow the clamps'
        const double e = ej[on], ge = gj[on++];
        if (d.pair) {
            const double en = ej[on++];
            if (values) ij[r] = q.Is * (e - en);
            if (slopes) jac(r, r) = q.Is * (e + en) / (q.N * q.Vt);
        } else {
            if (values) ij[r] = q.Is * (e - 1.0);
            if (slopes) jac(r, r) = ge;
        }
    }
    for (size_t n = 0; n < conductances.size(); ++n) {
        const int r = firstConductancePort() + (int)n;
        const double dg = conductances[n].g - conductances[n].g0;
        if (values) ij[r] = dg * vj[r];
        if (slopes) jac(r, r) = dg;
    }
    for (const Ota& o : otas) {
        int r = firstOtaPort() + o.port;
        const auto& [x, t, ch] = o.terms;
        double bias = o.bias, dBias = 0.0;
        if (o.abc >= 0) {  // the bias pin's diode, then the inputs
            bias = o.p.Is * (ej[on] - 1.0);
            dBias = gj[on++];
            if (values) ij[r] = bias;
            if (slopes) {
                jac(r, r) = dBias;
                jac(r, r + 1) = 0.0;
            }
            ++r;
        }
        const double twoVt = 2.0 * o.p.Vt;
        if (values) ij[r] = o.p.gain * bias * t;
        if (slopes) {
            jac(r, r) = o.p.gain * bias / (ch * ch * twoVt);  // 1 - t^2, without losing it to rounding
            if (o.abc >= 0) jac(r, r - 1) = o.p.gain * dBias * t;
        }
    }
}

// Of every junction, at the voltage of its port in vj: the exponential e = safeExp(v / (N Vt)), for the currents,
// and Is e / (N Vt), for the slopes; for the slopes alone, of the exponentials last worked out.
template <class Part>
void DKCircuit::workOutJunctions(const double* vj) const {
#if PEDALLAB_EXP4
    if (kExp4) return workOutFourJunctions<Part>(vj);
#endif
    for (int k = 0; k < numJunctions; ++k) {
        const Junctions& four = junctions[(size_t)(k / 4)];
        const double nvt = four.nvt.by[k % 4];
        double& e = junctionExp[(size_t)k];
        if (Part::values) e = safeExp(vj[four.port[k % 4]] / nvt);
        if (Part::slopes) junctionSlope[(size_t)k] = four.Is[k % 4] * e / nvt;
    }
}

#if PEDALLAB_EXP4
// workOutJunctions() four at a time. Four that are all biased far off, as those listed last often are,
// take no exponential. Every sum is in exp4(): in a function built for fused multiply-adds GCC would
// fuse one here with the product it takes.
template <class Part>
__attribute__((target("avx2,fma"))) void DKCircuit::workOutFourJunctions(const double* vj) const {
    const __m256d least = _mm256_set1_pd(-80.0), most = _mm256_set1_pd(80.0);
    double *e = junctionExp.data(), *slope = junctionSlope.data();
    for (const Junctions& four : junctions) {
        const __m256d nvt = _mm256_load_pd(four.nvt.by);
        __m256d e4;
        if (Part::values) {
            // the voltages one by one, as they were stored just now: a load of several at once would wait
            // until they are all in the cache
            const auto& [a, b, c, d] = four.port;
            const __m256d volts = _mm256_setr_pd(vj[a], vj[b], vj[c], vj[d]);
            // A tiny quotient's last bits do not matter: its exponential is 1.
            __m256d x = detail::quotient(volts, four.nvt);
            __m256d off = _mm256_setzero_pd();
            if (_mm256_movemask_pd(_mm256_cmp_pd(x, least, _CMP_GE_OQ)) != 0b1111) {  // far off, or not a number
                x = _mm256_div_pd(volts, nvt);
                off = _mm256_cmp_pd(x, least, _CMP_LT_OQ);
            }
            if (_mm256_movemask_pd(off) == 0b1111) {
                e4 = _mm256_setzero_pd();
            } else {
                // min and max give their second operand where either is not a number, so x stays one that is not
                const __m256d held = _mm256_max_pd(least, _mm256_min_pd(most, x));
                e4 = _mm256_andnot_pd(off, detail::exp4(held));
            }
            _mm256_storeu_pd(e, e4);
        } else {
            e4 = _mm256_loadu_pd(e);
        }
        if (Part::slopes) {  // of a current that is 0 or far from tiny: e^-80 Is at least
            const __m256d amps = _mm256_mul_pd(_mm256_load_pd(four.Is), e4);
            _mm256_storeu_pd(slope, detail::quotient(amps, four.nvt));
        }
        e += 4;
        slope += 4;
    }
}
#endif

// The OTAs' terms at the voltages vj: v / 2Vt of their inputs and its tanh, for the currents, and its cosh, for
// the slopes; for the slopes alone, at the voltages of the currents last worked out.
template <class Part>
void DKCircuit::workOutOtas(const double* vj) const {
#if PEDALLAB_EXP4
    if (kTanh4 && otas.size() >= kFewestOtas) return workOutFourOtas<Part>(vj);
#endif
    for (const Ota& o : otas) {
        auto& [x, t, ch] = o.terms;
        if (Part::values) {
            x = over(vj[o.inputs], o.twoVt);
            t = std::tanh(x);
        }
        if (Part::slopes) ch = std::cosh(std::min(std::abs(x), kMostCosh));
    }
}

#if PEDALLAB_EXP4
// workOutOtas() four at a time, the last one again to make up whole fours.
template <class Part>
__attribute__((target("avx2,fma"))) void DKCircuit::workOutFourOtas(const double* vj) const {
    for (size_t k = 0, last = otas.size() - 1; k <= last; k += 4) {
        const Ota &a = otas[k], &b = otas[std::min(k + 1, last)], &c = otas[std::min(k + 2, last)], &d = otas[std::min(k + 3, last)];
        __m256d x = _mm256_setr_pd(a.terms.x, b.terms.x, c.terms.x, d.terms.x);
        if (Part::values) {
            const __m256d volts = _mm256_setr_pd(vj[a.inputs], vj[b.inputs], vj[c.inputs], vj[d.inputs]);
            const __m256d vt = _mm256_setr_pd(a.p.Vt, b.p.Vt, c.p.Vt, d.p.Vt);
            x = _mm256_div_pd(volts, _mm256_mul_pd(_mm256_set1_pd(2.0), vt));
            const __m256d t = detail::tanh4(x);
            int lane = 0;
            for (const Ota* o : {&a, &b, &c, &d}) {
                o->terms.x = x[lane];
                o->terms.t = t[lane++];
            }
        }
        if (Part::slopes) {
            // min gives its second operand where either is not a number, so x stays one that is not
            const __m256d ch = detail::cosh4(_mm256_min_pd(_mm256_set1_pd(kMostCosh), detail::abs4(x)));
            int lane = 0;
            for (const Ota* o : {&a, &b, &c, &d}) o->terms.ch = ch[lane++];
        }
    }
}
#endif

// A tube's softplus ln(1 + e^arg) and its slope 1 / (1 + e^-arg), without overflow, and Koren's E1.
// ln: the ln(1 + e^-|arg|).
inline void DKCircuit::soften(const Tube& t, double ln) {
    if (t.arg > 0.0) {
        t.slope = 1.0 / (1.0 + t.e);
        t.soft = t.arg + ln;
    } else {
        t.slope = t.e / (1.0 + t.e);
        t.soft = ln;
    }
    t.e1 = t.e1 * t.soft / t.q.Kp;  // from the voltage that the first stage left there
}

#if PEDALLAB_FOUR_TRIODES

// A number of each of four tubes. GCC and Clang have the arithmetic, the comparisons and ?: for it.
using Four = __m256d;

// safeExp() of four numbers, none of them above 0.
__attribute__((target("avx2,fma"))) static Four safeExp4(Four x) {
    const Four e = detail::exp4(x);  // where x is too far down for it, any number: it is not taken
    return x < -80.0 ? 0.0 : e;
}

// The currents of four triodes and their slopes, a tube a lane: what tubeCurrents() works out for one, by the
// same operations on the same numbers in the same order, so the same results to the bit. A change to one of
// the two is a change to both. Where a tube goes one of two ways, the lanes go both and each keeps its own.
//
// Any CPU that gets here has fused multiply-adds (hasLog1p4()), but the function is compiled without them: GCC
// would fuse products with the sums that take them, which rounds otherwise. The library's functions need
// them, and are calls from here.
//
// one (where there is `company`): a tube that tubeCurrents() takes by itself, a pentode beside the triodes.
// Its three calls go between the triodes' own, the same number in all four lanes: each then runs while the
// triodes' does. Before or after them, it would keep the CPU's window from what comes next.
template <bool company>
__attribute__((target("avx2"))) void DKCircuit::fourTriodes(const Triodes& t, const Tube* one, const double* vj,
                                                            double* ij, Mat& jac) {
    const auto& [a, b, c, d] = t.port;
    const Four vg = {vj[a], vj[b], vj[c], vj[d]}, vp = {vj[a + 1], vj[b + 1], vj[c + 1], vj[d + 1]};
    const Four Is = _mm256_load_pd(t.Is), Rgi = _mm256_load_pd(t.Rgi.by), Vt = _mm256_load_pd(t.Vt.by);
    const Four gridLog = _mm256_load_pd(t.gridLog), invMu = _mm256_load_pd(t.invMu), Kp = _mm256_load_pd(t.Kp.by);
    const Four Kvb = _mm256_load_pd(t.Kvb), Ex = _mm256_load_pd(t.Ex.by);

    // First what takes longest: the plates' softplus' argument.
    const Four root = _mm256_sqrt_pd(Kvb + vp * vp), arg = Kp * (invMu + vg / root);

    // The grids. Few conduct at a time: wrightOmega() stays a call for each that does.
    const Four volts = over(vg + Is * Rgi, t.Vt), x = gridLog + volts;
    const auto omega = [&](int k) { return volts[k] < kGridOff ? 0.0 : wrightOmega(x[k]); };
    const Four w = {omega(0), omega(1), omega(2), omega(3)};
    // Most often w is 0, for which over() would have to divide: such a lane goes along with 1.
    const auto still = w == 0.0;
    const Four grid = (still ? 0.0 : over((still ? 1.0 : w) * Vt, t.Rgi)) - Is, gridByGrid = w / ((1.0 + w) * Rgi);

    // The plates. One that is off goes along with 1 V, which pow4() has no trouble with, and is 0 in the end.
    const auto off = vp <= 0.0;
    const auto up = arg > 0.0;
    const Four e = safeExp4(up ? -arg : arg);
    if constexpr (company) one->e = safeExp4(_mm256_set1_pd(-std::abs(one->arg)))[0];
    const Four ln = detail::log1p4(e);
    if constexpr (company) soften(*one, detail::log1p4(_mm256_set1_pd(one->e))[0]);
    const Four slope = (up ? 1.0 : e) / (1.0 + e), soft = up ? arg + ln : ln;
    const Four e1 = over((off ? 1.0 : vp) * soft, t.Kp), power = detail::pow4(e1, Ex - 1.0);
    if constexpr (company) one->power = detail::pow4(_mm256_set1_pd(one->e1), _mm256_set1_pd(one->q.Ex - 1.0))[0];
    const Four dIp = over(2.0 * Ex * power, t.Kg1);
    const Four plate = off ? 0.0 : over(dIp * e1, t.Ex);
    const Four plateByGrid = off ? 0.0 : dIp * vp * slope / root;
    const Four plateByPlate = off ? 0.0 : dIp * (over(soft, t.Kp) - slope * vg * vp * vp / (root * root * root));

    for (int k = 0; k < 4; ++k) {
        const int r = t.port[k];
        ij[r] = grid[k];
        ij[r + 1] = plate[k];
        jac(r, r) = gridByGrid[k];
        jac(r + 1, r) = plateByGrid[k];
        jac(r + 1, r + 1) = plateByPlate[k];
    }
}

#endif

// The tubes, a stage at a time. A tube's currents take a chain of library calls, each waiting
// for the last (the grid's exp; the plate's exp, log1p and pow), but for none of another
// tube's. Stage by stage the CPU has every tube's call under way at once; tube by tube it has
// one, and waits. Each tube's operations are the same and in the same order either way.
void DKCircuit::tubeCurrents(const double* vj, double* ij, Mat& jac) const {
    for (const Tube& t : singleTubes) {  // what the calls take
        const PentodeParams& q = t.q;
        const int r = firstTube + t.port;
        const double vg = vj[r], vp = vj[r + 1];
        t.w = (vg + q.Is * q.Rgi) / q.Vt;
        if (t.g2 < 0) {
            t.on = !(vp <= 0.0);
            if (!t.on) continue;
            t.e1 = vp;
            t.root = std::sqrt(q.Kvb + vp * vp);
            t.arg = q.Kp * (t.invMu + vg / t.root);
        } else {
            const double vs = vj[r + 2];
            t.on = !(vs <= 0.0) && !(vp <= 0.0);
            t.e1 = vs;
            if (!t.on) continue;
            t.arg = q.Kp * (t.invMu + vg / vs);
            t.knee = std::atan(vp / q.Kvb);  // it takes the voltage alone: later, the step would wait for it
        }
    }
    // A grid kGridOff Vt below its cathode: its current is -Is to the last bit, and it takes no exp.
    for (const Tube& t : singleTubes) t.w = t.w < kGridOff ? 0.0 : wrightOmega(t.gridLog + t.w);
    std::span<const Tube> alone = singleTubes;
#if PEDALLAB_FOUR_TRIODES
    for (const Triodes& t : triodes) {  // each four takes one of the others along
        if (alone.empty() || !alone.front().on) fourTriodes<false>(t, nullptr, vj, ij, jac);
        else fourTriodes<true>(t, &alone.front(), vj, ij, jac);
        if (!alone.empty()) alone = alone.subspan(1);
    }
#endif
    for (const Tube& t : alone)
        if (t.on) t.e = safeExp(-std::abs(t.arg));
    for (const Tube& t : alone)
        if (t.on) soften(t, std::log1p(t.e));
    for (const Tube& t : alone)
        if (t.on) t.power = std::pow(t.e1, t.q.Ex - 1.0);
    for (const Tube& t : singleTubes) {  // the currents and their slopes, each written once
        const PentodeParams& q = t.q;
        const int r = firstTube + t.port;
        const double vg = vj[r], vp = vj[r + 1];
        jac(r, r) = t.w / ((1.0 + t.w) * q.Rgi);
        ij[r] = t.w * q.Vt / q.Rgi - q.Is;
        if (t.g2 < 0) {
            if (!t.on) {
                ij[r + 1] = jac(r + 1, r) = jac(r + 1, r + 1) = 0.0;
                continue;
            }
            const double dIp = 2.0 * q.Ex * t.power / q.Kg1;
            ij[r + 1] = dIp * t.e1 / q.Ex;
            jac(r + 1, r) = dIp * vp * t.slope / t.root;
            jac(r + 1, r + 1) = dIp * (t.soft / q.Kp - t.slope * vg * vp * vp / (t.root * t.root * t.root));
            continue;
        }
        const double vs = vj[r + 2];
        if (const double sum = vg + vs / q.Mu; vs > 0.0 && sum > 0.0) {
            const double root = std::sqrt(sum);
            ij[r + 2] = sum * root / q.Kg2;
            jac(r + 2, r) = 1.5 * root / q.Kg2;
            jac(r + 2, r + 2) = 1.5 * root / (q.Kg2 * q.Mu);
        } else {
            ij[r + 2] = jac(r + 2, r) = jac(r + 2, r + 2) = 0.0;
        }
        if (!t.on) {
            ij[r + 1] = jac(r + 1, r) = jac(r + 1, r + 1) = jac(r + 1, r + 2) = 0.0;
            continue;
        }
        const double dF = 2.0 * q.Ex * t.power / q.Kg1, f = dF * t.e1 / q.Ex;
        const double x = vp / q.Kvb;
        ij[r + 1] = f * t.knee;
        jac(r + 1, r) = t.knee * dF * t.slope;
        jac(r + 1, r + 1) = f / (q.Kvb * (1.0 + x * x));
        jac(r + 1, r + 2) = t.knee * dF * (t.soft / q.Kp - t.slope * vg / vs);
    }
}

void DKCircuit::currents(const double* vj, double* ij, Mat& jac) const {
    // A circuit of tubes alone, its first port a tube's, has no other device to go through.
    if (firstTube > 0) deviceCurrents<Both>(vj, ij, jac);
    if (!tubes.empty()) tubeCurrents(vj, ij, jac);
    if (shunt > 0.0)  // solveShunted(), solveFlip(): every junction and tube port (not a conductance's, nor an OTA's inputs)
        for (int k = 0; k < nv; ++k)
            if (k < firstConductancePort() || otaPin(k) || k >= firstTubePort()) {
                ij[k] += shunt * (vj[k] - (shuntToFlip ? flipFrom[(size_t)k] : 0.0));
                jac(k, k) += shunt;
            }
}

// SPICE junction limiting for port k: per transistor or JFET gate junction (a PNP's or
// P-channel's on its reversed voltage), per diode, or for whichever clamp diode the step heads
// towards; an OTA's inputs, by its tanh. What it needs of the port, set once by prepare().
DKCircuit::PortLimit DKCircuit::limitOf(int k) const {
    if (k < nBjtPorts()) {
        const Bjt& q = bjts[(size_t)(k / 2)];
        return {PortLimit::kJunction, q.sign, q.p.Vt, q.vcrit};
    }
    if (k < nTwoPorts()) {
        const Jfet& j = jfetOf(k);
        return {PortLimit::kJunction, j.sign, j.p.N * j.p.Vt, j.vcrit};
    }
    // A tube's grid has no exponential to overshoot on: Rgi is in series. Its plate: a tube
    // turned on hard takes its plate from the supply down to the knee of its curves, and a step
    // from up there, where the current hardly moves with the plate, lands far below 0 V, where
    // there is none at all: the next one is back at the supply. No further down than a tenth.
    if (k >= firstTubePort()) return {tubePortOf(k).electrode == 1 ? PortLimit::kPlate : PortLimit::kNone};
    if (k >= firstOtaPort()) {
        const Ota& o = otaOf(k);
        if (otaPortOf(k).pin) return {PortLimit::kJunction, 1.0, o.p.N * o.p.Vt, o.vcrit};
        // The inputs: the current flattens a few 2 Vt out (tanh), where a step sees no slope and
        // would jump from one end to the other, past where the circuit balances it: 4 Vt at most.
        return {PortLimit::kWindow, 1.0, 4.0 * o.p.Vt};
    }
    if (k >= firstConductancePort()) return {PortLimit::kNone};  // linear: no limit
    if (k >= firstDiodePort()) {
        const Diode& d = diodes[(size_t)(k - firstDiodePort())];
        return {d.pair ? PortLimit::kPair : PortLimit::kJunction, 1.0, d.p.N * d.p.Vt, d.vcrit};
    }
    // A clamp. Between its rails, where neither diode is near its critical voltage, all its limit does
    // is take the voltage v to a rail and back (limitClamp()): v - rail, then + rail. That gives v
    // itself, to the bit, wherever the difference is exact, and movePorts() can leave it out there.
    // The difference is exact
    //  - above the middle: a number and one up to twice as large have an exact difference (Sterbenz'
    //    lemma), and half the upper rail is under the middle, unless the lower rail is under 0 V;
    //  - below it too, if the lower rail is a multiple of the last place (ulp) of `half`, the largest
    //    difference there: each difference is then a multiple of that or of v's own last place,
    //    whichever is finer, and fits a double's 53 bits. 2 V is such a rail, and 1.1 V on a 9 V
    //    supply; an LM358's 0.65 V is not.
    const Clamp& c = clamps[(size_t)(k - nTwoPorts())];
    const double high = c.p.vHigh, low = c.p.vLow, mid = 0.5 * (high + low), half = mid - low;
    const bool below = low >= 0.0 && isZero(std::fmod(low, std::nextafter(half, high) - half));
    const double from = below ? low : std::max(mid, 0.5 * high);
    return {PortLimit::kClamp, 1.0, c.p.Vt, c.vcrit, high, low, mid, from};
}

// A clamp's limit: its diode's, on the voltage to the rail the target is nearer.
inline double DKCircuit::limitClamp(const PortLimit& l, double target, double old) {
    if (target > l.mid) return l.high + pnjlim(target - l.high, old - l.high, l.vt, l.vcrit);
    return l.low - pnjlim(l.low - target, l.low - old, l.vt, l.vcrit);
}

// Where port k may go on a step from old to target. Not inline: movePorts() needs it only for the
// few steps large enough to be limited, and its loops are shorter without it.
double DKCircuit::limitPort(int k, double target, double old) const {
    const PortLimit& l = limits[(size_t)k];
    switch (l.kind) {
    case PortLimit::kJunction: return l.sign * pnjlim(l.sign * target, l.sign * old, l.vt, l.vcrit);
    case PortLimit::kPair:  // the reverse diode below 0 V
        return target < 0.0 ? -pnjlim(-target, -old, l.vt, l.vcrit) : pnjlim(target, old, l.vt, l.vcrit);
    case PortLimit::kClamp: return limitClamp(l, target, old);
    case PortLimit::kWindow: return std::clamp(target, old - l.vt, old + l.vt);
    case PortLimit::kPlate: return old > 0.5 ? std::max(target, 0.1 * old) : target;
    case PortLimit::kNone: break;
    }
    return target;
}

// The least step, in size (V), that limitPort() can change with the limit l: where target - old,
// as the machine subtracts them, is smaller, limitPort() returns the target itself, to the bit.
//  - A junction's or a pair's: pnjlim() changes no step of 2 Vt or less. A junction's sign, which
//    its voltages and then the result are multiplied by, is +1 or -1: exact.
//  - A window's: its half width. The window's ends are old - vt and old + vt, each rounded to the
//    nearest number, so a target outside is vt or more from old, and still is once that is rounded.
//  - A plate's: it is stopped only from above 0.5 V, at a tenth of that, which is a step of 0.45 V
//    at least: 0.4, with room for the rounding.
//  - No limit: none, however large.
//  - A clamp's: any. Its voltage is taken to the rail and back, which can round it: whether it does
//    is a matter of where the step ends, not of its size (PortLimit::from).
double DKCircuit::leastStep(const PortLimit& l) {
    switch (l.kind) {
    case PortLimit::kJunction:
    case PortLimit::kPair: return 2.0 * l.vt;
    case PortLimit::kWindow: return l.vt;
    case PortLimit::kPlate: return 0.4;
    case PortLimit::kNone: return std::numeric_limits<double>::infinity();
    case PortLimit::kClamp: break;
    }
    return 0.0;
}

// MNA system matrix [[G, Nu^T], [Nu, 0]], plus one row and column per VCVS and per
// transformer secondary.
// Transient (size m): reactive elements as their trapezoidal conductances.
// DC (size m + number of inductors): capacitors open, gmin on every node, and each
// inductor an exact short with its own current unknown (row m, m+1, ... in reactive
// order), as SPICE does. A tiny resistance instead would make the matrix too badly
// conditioned next to the megohm bias resistors some circuits have.
void DKCircuit::stampSystem(Mat& M, bool dc) const {
    int size = m;
    if (dc)
        for (const auto& r : reactives) size += r.inductor ? 1 : 0;
    M.assign(size, size);
    auto stampG = [&M](int a, int b, double g) {
        if (a) M(a - 1, a - 1) += g;
        if (b) M(b - 1, b - 1) += g;
        if (a && b) {
            M(a - 1, b - 1) -= g;
            M(b - 1, a - 1) -= g;
        }
    };
    auto stampBranch = [&M](int row, int a, int b) {
        if (a) {
            M(row, a - 1) = 1.0;
            M(a - 1, row) = 1.0;
        }
        if (b) {
            M(row, b - 1) = -1.0;
            M(b - 1, row) = -1.0;
        }
    };
    for (const auto& r : resistors)
        stampG(r.a, r.b, 1.0 / r.value);
    int branch = m;
    for (const auto& r : reactives) {
        if (!dc) stampG(r.a, r.b, r.gxBase);
        else if (r.inductor) stampBranch(branch++, r.a, r.b);
    }
    if (dc)
        for (int k = 0; k < numNodes; ++k) M(k, k) += 1e-12;
    for (size_t j = 0; j < sources.size(); ++j) stampBranch(numNodes + (int)j, sources[j].a, sources[j].b);
    // VCVS: its current enters op and leaves on; its row is v(op) - v(on) - gain (v(cp) - v(cn)) = 0.
    for (size_t j = 0; j < vcvss.size(); ++j) {
        const Vcvs& e = vcvss[j];
        const int row = numNodes + nu + (int)j;
        if (e.op) {
            M(row, e.op - 1) += 1.0;
            M(e.op - 1, row) += 1.0;
        }
        if (e.on) {
            M(row, e.on - 1) += -1.0;
            M(e.on - 1, row) += -1.0;
        }
        if (e.cp) M(row, e.cp - 1) += -e.gain;
        if (e.cn) M(row, e.cn - 1) += e.gain;
    }
    // Transformer: its unknown is the current j into the secondary at s, so the primary takes
    // -turns j at p (no power lost); its row is v(s) - v(sn) - turns (v(p) - v(pn)) = 0. The
    // same incidence in both, so the stamp is symmetric.
    for (size_t j = 0; j < transformers.size(); ++j) {
        const Transformer& t = transformers[j];
        const int row = numNodes + nu + (int)vcvss.size() + (int)j;
        const std::pair<int, double> legs[] = {{t.s, 1.0}, {t.sn, -1.0}, {t.p, -t.turns}, {t.pn, t.turns}};
        for (const auto& [node, w] : legs) {
            if (!node) continue;
            M(row, node - 1) += w;
            M(node - 1, row) += w;
        }
    }
}

void DKCircuit::prepare(double sampleRate, const std::vector<double>& dcSources) {
    fs = sampleRate;
    nx = (int)reactives.size();
    nu = (int)sources.size();
    nv = 2 * (int)(bjts.size() + jfets.size()) +
         (int)(clamps.size() + diodes.size() + conductances.size() + otaPorts.size() + tubePorts.size());
    ny = (int)outputs.size();
    nr = (int)variableIds.size();
    m = numNodes + nu + (int)vcvss.size() + (int)transformers.size();
    ins = nx + nu + nv;
    outs = nx + ny + nv;
    if ((int)dcSources.size() != nu) throw std::invalid_argument("dcSources size");

    const double T = 1.0 / fs;
    for (auto& r : reactives) {
        r.gx = r.gxBase = r.inductor ? T / (2.0 * r.value) : 2.0 * r.value / T;
        r.vLast = 0.0;
        if (r.delta >= 0) resistors[r.delta].value = kOpen;
    }

    // the ports' voltages, each vector of them as long as F's rows, padding included: residual()
    p.assign((size_t)Mat::padded(nv), 0.0);
    v = vPrev = before = g = p;
    J.assign(nv, nv);
    P.assign(nx + nu, nv);
    F.assign(nv, nv);
    S.assign(ins, nx + ny);
    potA.assign(nr, nr);
    potDG.assign(nr, 0.0);
    potStep = potDG;
    LdG.assign(nr, outs);
    LW = LdG;
    outScale.assign((size_t)outs, 1.0);
    newtonWork.assign(nv, nv);
    livePorts.assign(nv, 0);
    stepRows.assign((size_t)Mat::padded(nv), nullptr);
    effects.assign(nv + 1, nullptr);  // stepByCurrents() takes them two at a time: one more for an odd number
    pivots.resize((size_t)nv);
    for (int k = 0; k < nv; ++k) pivots[(size_t)k] = k;
    fewPorts = {};
    fewPorts.nv = nv;
    keptWork = newtonWork;
    keptInverse = inverseWork = newtonWork;
    keptLivePorts = livePorts;
    keptOrder.assign(stepRows.size(), 0);
    chordFactors.size(nv);
    keptLive = -1;
    vStart = p;
    blocks.resize((size_t)nv);
    limits.resize((size_t)nv);
    least.assign(p.size(), std::numeric_limits<double>::infinity());
    from = high = p;
    for (int k = 0; k < nv; ++k) {
        blocks[(size_t)k] = {blockStart(k), blockSize(k)};
        limits[(size_t)k] = limitOf(k);
        least[(size_t)k] = leastStep(limits[(size_t)k]);
        from[(size_t)k] = limits[(size_t)k].from;
        high[(size_t)k] = limits[(size_t)k].high;
        if (k < kFewPorts) {
            fewPorts.least[k] = least[(size_t)k];
            fewPorts.from[k] = limits[(size_t)k].from;
            fewPorts.high[k] = limits[(size_t)k].high;
        }
    }
    firstJfetPort = nBjtPorts();
    firstClampPort = nTwoPorts();
    endClampPort = firstDiodePort();
    firstOta = firstOtaPort();
    firstTube = firstTubePort();
    layOutBjts();
    for (Ota& o : otas) {
        o.inputs = firstOtaPort() + o.port + (o.abc >= 0 ? 1 : 0);
        o.twoVt = divisor(2.0 * o.p.Vt);
    }
    listJunctions();
    layOutJfets();
    step.assign(stepRows.size(), 0.0);
    byCurrents = !tubes.empty();
    sortTubes();
    stepOrders = {};
    for (StepOrder& o : stepOrders.order) o.byCurrents = byCurrents;
    flipFrom = p;
    jumps.assign(2, nv);
    numJumps = lastJump = 0;
    // z and next change places after every sample (process()): each is as long as the longer.
    z.assign((size_t)std::max(ins, S.width()), 0.0);
    next.assign(z.size(), 0.0);

    buildBase();
    updateMatrices();
    solveDc(dcSources);
}

template <class Fn>
inline void DKCircuit::eachBjts(Fn fn) {
    for (auto& q : bjtFours) fn(q);
    for (auto& q : bjtPairs) fn(q);
    for (auto& q : oddBjts) fn(q);
}

// What bjtCurrents() takes of the transistor `first`, and of those after it, as many as a Num has lanes. Past
// the last transistor that one goes along again, and what it writes, it writes twice.
template <class Num>
DKCircuit::BjtLanes<Num> DKCircuit::bjtLanes(int first) const {
    BjtLanes<Num> q{};
    const auto card = [&](double NpnParams::* number) { return ofEach<Num>([&](int l) { return bjtOf(q, l).p.*number; }); };
    for (int l = 0; l < kLanes<Num>; ++l) q.port[l] = 2 * std::min(first + l, (int)bjts.size() - 1);
    q.sign = ofEach<Num>([&](int l) { return bjtOf(q, l).sign; });
    q.Is = card(&NpnParams::Is);
    q.Ise = card(&NpnParams::Ise);
    q.Isc = card(&NpnParams::Isc);
    q.Tf = card(&NpnParams::Tf);
    q.Tr = card(&NpnParams::Tr);
    q.Cje = card(&NpnParams::Cje);
    q.Cjc = card(&NpnParams::Cjc);
    for (int l = 0; l < kLanes<Num>; ++l) {
        const NpnParams& p = bjtOf(q, l).p;
        q.Bf.set(l, divisor(p.Bf));
        q.Br.set(l, divisor(p.Br));
        q.Vaf.set(l, divisor(p.Vaf));
        q.leaks |= !isZero(p.Ise);
        q.leaksBack |= p.Isc > 0.0;
        q.charged |= p.Tf > 0.0 || p.Tr > 0.0 || p.Cje > 0.0 || p.Cjc > 0.0;
    }
    return q;
}

// The transistors four at a time, where the CPU and the compiler can (Lanes.h), then two at a time, the rest one
// by one. Three left over make a four too, but not where only some of them leak: with a leak for all, there
// would be more exponentials to work out.
void DKCircuit::layOutBjts() {
    bjtFours.clear();
    bjtPairs.clear();
    oddBjts.clear();
    const int count = (int)bjts.size();
    const auto leaks = [this](int n) { return !isZero(bjts[(size_t)n].p.Ise); };
    const auto alike = [&](int n) { return leaks(n) == leaks(n + 1) && leaks(n) == leaks(n + 2); };
    int n = 0;
    if (kLanes<detail::Quad> == 4 && detail::hasExp4())
        for (; n + 4 <= count || (n + 3 == count && alike(n)); n += 4)
            bjtFours.push_back(bjtLanes<detail::Quad>(n));
    if (kLanes<Two> == 2)
        for (; n + 2 <= count; n += 2) bjtPairs.push_back(bjtLanes<Two>(n));
    for (; n < count; ++n) oddBjts.push_back(bjtLanes<double>(n));
}

// The junctions that conduct, then those that are mostly off, each in the order in which
// deviceCurrents() goes through the devices, and transistors side by side through their lanes.
void DKCircuit::listJunctions() {
    struct Junction { int port; double nvt, Is; };
    std::vector<Junction> list;
    const auto add = [&](int port, double sign, double nvt, double is) {
        list.push_back({port, sign * nvt, sign * is});
    };
    const auto again = [&] { list.push_back(Junction(list.back())); };
    const auto each = [this]<class Num>(const BjtLanes<Num>& q, auto fn) {  // fn of every lane's port and transistor
        for (int l = 0; l < kLanes<Num>; ++l) fn(q.port[l], bjtOf(q, l));
    };
    eachBjts([&](auto& q) {
        q.on = (int)list.size();
        each(q, [&](int port, const Bjt& b) { add(port, b.sign, b.p.Vt, b.p.Is); });
        if (q.leaks) each(q, [&](int port, const Bjt& b) { add(port, b.sign, b.p.Ne * b.p.Vt, b.p.Ise); });
    });
    nextOn = (int)list.size();
    int k = firstDiodePort();
    for (const Diode& d : diodes) {
        add(k, 1.0, d.p.N * d.p.Vt, d.p.Is);
        if (d.pair) add(k, -1.0, d.p.N * d.p.Vt, d.p.Is);
        ++k;
    }
    for (const Ota& o : otas)
        if (o.abc >= 0) add(firstOtaPort() + o.port, 1.0, o.p.N * o.p.Vt, o.p.Is);
    // A pair takes its two with one load, which has to be out of one of the fours that workOutFourJunctions()
    // stores: from an even place on, as all of the pairs' above are. A four takes one of those whole.
    while (list.size() % (!bjtFours.empty() ? 4 : !bjtPairs.empty() ? 2 : 1) != 0) again();
    eachBjts([&](auto& q) {
        q.off = (int)list.size();
        each(q, [&](int port, const Bjt& b) { add(port + 1, b.sign, b.p.Vt, b.p.Is); });
        if (q.leaksBack) each(q, [&](int port, const Bjt& b) { add(port + 1, b.sign, b.p.Nc * b.p.Vt, b.p.Isc); });
    });
    nextOff = (int)list.size();
    k = firstJfetPort;
    for (const Jfet& j : jfets) {
        for (int port : {k, k + 1}) add(port, j.sign, j.p.N * j.p.Vt, j.p.Is);
        k += 2;
    }
    numJunctions = (int)list.size();
    while (list.size() % 4 != 0) again();
    junctions.assign(list.size() / 4, {});
    for (size_t n = 0; n < list.size(); ++n) {
        Junctions& four = junctions[n / 4];
        four.port[n % 4] = list[n].port;
        four.nvt.set((int)(n % 4), divisor(list[n].nvt));
        four.Is[n % 4] = list[n].Is;
    }
    junctionExp.assign(list.size(), 0.0);
    junctionSlope = junctionExp;
}

// The JFETs that go four at a time, where the CPU and the compiler can: all but the last one, two or three.
void DKCircuit::layOutJfets() {
    jfetFours.clear();
    if (kLanes<detail::Quad> != 4 || !detail::hasExp4()) return;
    for (int n = 0; n + 4 <= (int)jfets.size(); n += 4) {
        const auto each = [&](auto of) { return ofEach<detail::Quad>([&](int l) { return of(jfets[(size_t)(n + l)]); }); };
        JfetFour q{};
        q.port = firstJfetPort + 2 * n;
        q.gates = nextOff + 2 * n;
        q.sign = each([](const Jfet& j) { return j.sign; });
        q.Vto = each([](const Jfet& j) { return j.p.Vto; });
        q.Beta = each([](const Jfet& j) { return j.p.Beta; });
        q.Lambda = each([](const Jfet& j) { return j.p.Lambda; });
        q.Is = each([](const Jfet& j) { return j.p.Is; });
        jfetFours.push_back(q);
    }
}

// Which tubes tubeCurrents() takes by four, and which one by one.
void DKCircuit::sortTubes() {
    static const bool byFour = PEDALLAB_FOUR_TRIODES && detail::hasLog1p4();  // and exp4() and pow4() with it
    triodes.clear();
    singleTubes.clear();
    int lane = 0;  // the next triode's
    for (const Tube& t : tubes) {
        if (!byFour || t.g2 >= 0) {
            singleTubes.push_back(t);
            continue;
        }
        if (lane == 0) triodes.emplace_back();
        Triodes& four = triodes.back();
        // the lanes after its own too: they are the next ones', or stay copies of the last
        for (int k = lane; k < 4; ++k) {
            four.port[k] = firstTube + t.port;
            four.Is[k] = t.q.Is;
            four.gridLog[k] = t.gridLog;
            four.invMu[k] = t.invMu;
            four.Kvb[k] = t.q.Kvb;
            four.Rgi.set(k, t.Rgi);
            four.Vt.set(k, t.Vt);
            four.Kp.set(k, t.Kp);
            four.Ex.set(k, t.Ex);
            four.Kg1.set(k, t.Kg1);
        }
        lane = (lane + 1) % 4;
    }
}

// Solves the system, the variable resistors at their values now (their base values from
// here on), for every input and projects the solutions; also the factors for moving
// the variable resistors. Keeping them in the base system means a node reached only through
// a pot (a collector whose load is the pot) still has a solvable base system.
void DKCircuit::buildBase() {
    Mat S;
    std::vector<double> sol(m);
    std::vector<int> piv;
    for (int id : variableIds) resistors[id].base = resistors[id].value;
    stampSystem(S, false);  // size m
    if (!luDecompose(S, piv)) throw std::runtime_error("singular circuit matrix");

    K0.assign(ins, outs);
    K.assign(ins, outs);
    L.assign(nr, outs);
    Pr.assign(ins, nr);
    M0.assign(nr, nr);
    W.assign(nr, nr);

    auto setIncidence = [&](int a, int b) {
        std::fill(sol.begin(), sol.end(), 0.0);
        if (a) sol[a - 1] += 1.0;
        if (b) sol[b - 1] -= 1.0;
    };
    auto outProj = [&](int r) {
        if (r < nx) return proj(sol.data(), reactives[r].a, reactives[r].b);
        if (r < nx + ny) return proj(sol.data(), outputs[r - nx].a, outputs[r - nx].b);
        return proj(sol.data(), portA(r - nx - ny), portB(r - nx - ny));
    };
    auto varProj = [&](int k) {
        const auto& rr = resistors[variableIds[k]];
        return proj(sol.data(), rr.a, rr.b);
    };

    for (int c = 0; c < ins; ++c) {
        if (c < nx) setIncidence(reactives[c].a, reactives[c].b);
        else if (c < nx + nu) {
            std::fill(sol.begin(), sol.end(), 0.0);
            sol[numNodes + c - nx] = 1.0;
        } else setIncidence(currentA(c - nx - nu), currentB(c - nx - nu));
        luSolve(S, piv, sol.data());
        for (int r = 0; r < outs; ++r) K0(c, r) = outProj(r);
        for (int k = 0; k < nr; ++k) Pr(c, k) = varProj(k);
    }
    for (int k = 0; k < nr; ++k) {
        const auto& rr = resistors[variableIds[k]];
        setIncidence(rr.a, rr.b);
        luSolve(S, piv, sol.data());
        for (int r = 0; r < outs; ++r) L(k, r) = outProj(r);
        for (int j = 0; j < nr; ++j) M0(j, k) = varProj(j);
    }
}

// Woodbury: with the variable resistors' change of conductance dG = diag(1/R - 1/base) on
// incidences U,
//   P (S0 + U dG U^T)^-1 Q = K0 - L dG (I + U^T S0^-1 U dG)^-1 Pr,
// exact at dG = 0 (a resistor still at its base value).
void DKCircuit::updateMatrices() {
    for (int l : variableInductors) {
        auto& re = reactives[l];
        const double gx = 1.0 / (2.0 * fs * re.value);
        // the state is gx v + i: keep the inductor's voltage and current, so no click
        x()[l] += (gx - re.gx) * re.vLast;
        re.gx = gx;
    }
    K = K0;
    if (nr) {
        for (int k = 0; k < nr; ++k) {
            const auto& rr = resistors[variableIds[k]];
            potDG[k] = 1.0 / rr.value - 1.0 / rr.base;
        }
        for (int r = 0; r < nr; ++r)
            for (int c = 0; c < nr; ++c) {
                potA(r, c) = (r == c ? 1.0 : 0.0) + M0(r, c) * potDG[c];
                W(r, c) = r == c ? 1.0 : 0.0;
            }
        if (!smallSolve(potA, W)) throw std::runtime_error("singular pot update");
        // LW = -L dG W, a row per variable resistor; one that has not moved adds nothing to them
        for (int k = 0; k < nr; ++k)
            for (int r = 0; r < outs; ++r) LdG(k, r) = L(k, r) * -potDG[k];
        for (int c = 0; c < nr; ++c) {
            for (int k = 0; k < nr; ++k) potStep[k] = isZero(potDG[k]) ? 0.0 : W(k, c);
            product<SetTo>(LdG, potStep.data(), LW.row(c));
        }
        for (int c = 0; c < ins; ++c) product<AddTo>(LW, Pr.row(c), K.row(c));
    }

    // From voltages to what the state-space form takes: the next state is 2 gx times a reactive's
    // voltage, less its state for a capacitor and plus it for an inductor; an inductor's state
    // drives it backwards, as does a port's current.
    auto sign = [&](int l) { return reactives[l].inductor ? -1.0 : 1.0; };
    for (int l = 0; l < nx; ++l) outScale[(size_t)l] = 2.0 * reactives[l].gx;
    for (int c = 0; c < ins; ++c) {
        const double s = c < nx ? sign(c) : c < nx + nu ? 1.0 : -1.0;
        const double* k = K.row(c);
        double* state = S.row(c);
        for (int r = 0; r < nx + ny; ++r) state[r] = outScale[(size_t)r] * k[r] * s;
        if (c < nx) state[c] -= sign(c);
        double* port = c < nx + nu ? P.row(c) : F.row(c - nx - nu);
        for (int q = 0; q < nv; ++q) port[q] = k[nx + ny + q] * s;
    }
    if (byCurrents) reach = maxAbs(F);
    stepOrders.lay(F, blocks.data());
}

void DKCircuit::solveDc(const std::vector<double>& dcSources) {
    // DC network: capacitors open, inductors shorted. Its solution (node voltages,
    // source and inductor currents) is
    //   X = X0 + XF i,  with X0 = G^-1 [0; u; 0] and XF = -G^-1 Nn^T,
    // so the junction voltages obey v = p0 + Fdc i. Solve that small system with
    // the same limited Newton iteration as the per-sample solver.
    charging = false;
    Mat G;
    std::vector<int> pv;
    stampSystem(G, true);
    const int md = G.rows();
    if (!luDecompose(G, pv)) throw std::runtime_error("singular DC matrix");
    std::vector<double> X0(md, 0.0), col(md), p0(p.size());
    Mat XF, Fdc;
    XF.assign(md, nv);
    Fdc.assign(nv, nv);

    for (int j = 0; j < nu; ++j) X0[numNodes + j] = dcSources[j];
    luSolve(G, pv, X0.data());
    for (int k = 0; k < nv; ++k) {
        std::fill(col.begin(), col.end(), 0.0);
        if (currentA(k)) col[currentA(k) - 1] -= 1.0;
        if (currentB(k)) col[currentB(k) - 1] += 1.0;
        luSolve(G, pv, col.data());
        for (int a = 0; a < md; ++a) XF(a, k) = col[a];
    }
    for (int r = 0; r < nv; ++r) {
        p0[r] = proj(X0.data(), portA(r), portB(r));
        for (int k = 0; k < nv; ++k) {
            const double va = portA(r) ? XF(portA(r) - 1, k) : 0.0;
            const double vb = portB(r) ? XF(portB(r) - 1, k) : 0.0;
            Fdc(k, r) = va - vb;
        }
    }

    // Source stepping: ramp the supplies so each Newton solve starts near its solution. Where a
    // step fails, solve with all the sources at once, from zero: an op-amp's clamps are fixed
    // voltages, so at a low supply its output sits on one, and a latch (the Tremulator's
    // comparator) can find no way between them.
    std::fill(v.begin(), v.end(), 0.0);
    std::vector<double> ps(p.size());
    const int steps = 20;
    bool stepped = true;
    for (int s = 1; s <= steps && stepped; ++s) {
        for (int r = 0; r < nv; ++r) ps[r] = p0[r] * s / steps;
        stepped = newtonSolve(ps.data(), Fdc, 500) || solveShunted(ps.data(), Fdc, 500);
    }
    if (!stepped) {
        std::fill(v.begin(), v.end(), 0.0);
        if (!newtonSolve(p0.data(), Fdc, 500) && !solveShunted(p0.data(), Fdc, 500))
            throw std::runtime_error("DC operating point did not converge");
    }
    std::vector<double> X(md);
    for (int a = 0; a < md; ++a) X[a] = dotAdd(X0[a], XF.row(a), i(), nv);

    dcVoltages.assign(numNodes + 1, 0.0);
    for (int k = 1; k <= numNodes; ++k) dcVoltages[k] = X[k - 1];

    // States from the operating point: x = Gx v + i (capacitors carry no DC current,
    // inductors carry their branch current).
    int branch = m;
    for (int l = 0; l < nx; ++l) {
        const auto& re = reactives[l];
        const double vx = proj(X.data(), re.a, re.b);
        const double ix = re.inductor ? X[branch++] : 0.0;
        x()[l] = re.gx * vx + ix;
    }
    for (int k = 0; k < nv; ++k) v[k] = proj(X.data(), portA(k), portB(k));
    vPrev = v;
    // The transistors' charges at the operating point, carrying no current. Where none has any,
    // charging stays false, and a step leaves them out with one question instead of one each.
    charging = false;
    eachBjts([this]<class Num>(BjtLanes<Num>& q) {
        charging |= q.charged;
        q.last = q.before = typename BjtLanes<Num>::Charges{};
    });
    currents(v.data(), i(), J);
    eachBjts([](auto& q) {
        q.last = q.before = q.now;
    });
    currents(v.data(), i(), J);
}

// A DC point Newton's method cannot reach: with every junction shunted the solution is unique;
// continued from there as the shunt is taken away a decade at a time (SPICE's gmin stepping),
// it ends at the circuit's. iterations: all of them.
bool DKCircuit::solveShunted(const double* pp, const Mat& FF, int maxIterations) {
    int total = 0;
    bool ok = true;
    for (shunt = 1e-2; shunt > 1e-12 && ok; shunt *= 0.1) {
        ok = newtonSolve(pp, FF, maxIterations);
        total += iterations;
    }
    shunt = 0.0;
    ok = ok && newtonSolve(pp, FF, maxIterations);
    iterations += total;
    return ok;
}

// A step whose Newton solve found no solution near the last one (process(): vPrev the last
// step's, p this one's). Its solution has folded over: a latch (a comparator, two transistors
// feeding each other back) flips, the state it was in is gone, and the circuit jumps to the
// other. Its transistors' capacitances make the jump in a fraction of a microsecond, inside
// the step; finding where it lands:
//  - a latch flips between the same states, so first Newton from the last step's solution plus
//    each of the last two jumps it made, the older first (a latch's flips alternate);
//  - else the jump followed in pseudo-time: a conductance across every junction pulls it toward
//    its voltage at the last pseudo-step, as a capacitance would, so each pseudo-step has a
//    solution near the last. Each one solved, the conductance halves; where one fails, it is
//    four times as strong. Where a pseudo-step hardly moves, Newton on the step itself
//    (pseudo-transient continuation).
// Gmin stepping (solveShunted), which pulls toward 0 V, ends on the fold here: the Small
// Stone's LFO was left on an unconverged state for up to a dozen steps at each turn of its sweep.
// iterations: all of them. Returns false where neither finds a solution (v the last tried).
bool DKCircuit::solveFlip() {
    constexpr int kJumpIterations = 10, kPseudoIterations = 8, kPseudoSteps = 300;
    int total = iterations;
    bool ok = false;
    int used = -1;  // the jump that found it
    for (int t = 0; t < numJumps && !ok; ++t) {
        const int j = numJumps == 2 ? (lastJump + 1 + t) % 2 : t;
        const double* d = jumps.row(j);
        for (int k = 0; k < nv; ++k) v[k] = vPrev[k] + d[k];
        ok = newtonSolve(p.data(), F, kJumpIterations);
        total += iterations;
        if (ok) used = j;
    }
    if (!ok) {
        std::copy(vPrev.begin(), vPrev.end(), v.begin());
        std::copy(vPrev.begin(), vPrev.end(), flipFrom.begin());
        shuntToFlip = true;
        double g0 = 1e-4;
        for (int s = 0; s < kPseudoSteps && !ok; ++s) {
            shunt = g0;
            const bool stepped = newtonSolve(p.data(), F, kPseudoIterations);
            total += iterations;
            if (!stepped) {
                std::copy(flipFrom.begin(), flipFrom.end(), v.begin());
                g0 *= 4.0;
                continue;
            }
            double moved = 0.0;
            for (int k = 0; k < nv; ++k) moved = std::max(moved, std::abs(v[k] - flipFrom[(size_t)k]));
            std::copy(v.begin(), v.end(), flipFrom.begin());
            g0 *= 0.5;
            if (moved < 1e-4) {
                shunt = 0.0;
                ok = newtonSolve(p.data(), F, 60);
                total += iterations;
                if (!ok) std::copy(flipFrom.begin(), flipFrom.end(), v.begin());
            }
        }
        shunt = 0.0;
        shuntToFlip = false;
        if (!ok) currents(v.data(), i(), J);  // the currents of the state it stops on
    }
    if (ok) {  // keep the jump: in the row it came from, else in place of the older
        lastJump = used >= 0 ? used : numJumps < 2 ? numJumps++ : 1 - lastJump;
        double* d = jumps.row(lastJump);
        for (int k = 0; k < nv; ++k) d[k] = v[k] - vPrev[k];
    }
    iterations = total;
    return ok;
}

// g = what v is over pp + FF i, for the step to take off; i: the ports' currents at v. pp and v are read
// padding included. v is read two or four numbers in one piece, where movePorts() stored them one at a
// time: that has to wait until they are in the cache. The currents, worked out in between, give them
// the time. Inline, like takeStep().
inline void DKCircuit::residual(const double* pp, const Mat& FF) {
    product<Residual>(FF, i(), pp, v.data(), g.data());
}

// fn(k, size) for each block of ports from port `from` on: its first port and its size. Every size but a pentode's, 1
// or 2, is passed as a constant that its type holds, so that fn is compiled for each: its loops over
// the block, counted from 0, are then written out by every compiler, inlined or not. A device has
// few slopes, and a loop's bookkeeping costs more than going through them.
template <class Fn>
inline void DKCircuit::eachBlock(int from, Fn fn) const {
    for (int k = from; k < nv;) {
        const int size = blocks[(size_t)k].size;
        if (size == 2) fn(k, std::integral_constant<int, 2>{});
        else if (size == 1) fn(k, std::integral_constant<int, 1>{});
        else fn(k, size);
        k += size;
    }
}

// The ports whose current moves with their voltage, in order, then the others; returns how many
// do. A block with a negligible slope (an op-amp clamp between its rails, a junction biased off)
// has the column -1 on its own row: its step follows from the others', so the elimination is over
// the rest. The residual has every current: the solution is the same, only the steps to it differ,
// by the slopes left out (below kLiveSlope, against ports of at most megohms).
// Inline, like takeStep(): every step by rows begins with it.
inline int DKCircuit::findLive() {
    int na = 0, others = nv;
    eachBlock(0, [&](int k, auto size) {
        bool live = false;
        for (int r = 0; r < size && !live; ++r) live = anyAbove(J.row(k + r) + k, size, kLiveSlope);
        for (int r = 0; r < size; ++r) livePorts[(size_t)(live ? na++ : --others)] = k + r;
    });
    return na;
}

// The step's matrix, FF J - I, over the na live columns: a row per port. A live block's columns are
// what its ports' currents do (their rows of FF) times its slopes.
void DKCircuit::stepMatrix(const Mat& FF, int na) {
    for (int b = 0; b < na;) {
        const auto [c, size] = blocks[(size_t)livePorts[(size_t)b]];
        if (size == 1) {
            const double slope = J(c, c);
            const double* f = FF.row(c);
            for (int r = 0; r < nv; ++r) newtonWork(r, b) = f[r] * slope;
            newtonWork(c, b) = -1.0 + f[c] * slope;
        } else if (size > 2) {  // a pentode's
            for (int j = 0; j < size; ++j) {
                for (int r = 0; r < nv; ++r) {
                    double x = r == c + j ? -1.0 : 0.0;
                    for (int k = 0; k < size; ++k) x += FF(c + k, r) * J(c + k, c + j);
                    newtonWork(r, b + j) = x;
                }
            }
        } else {
            const double j00 = J(c, c), j01 = J(c, c + 1), j10 = J(c + 1, c), j11 = J(c + 1, c + 1);
            const double *f0 = FF.row(c), *f1 = FF.row(c + 1);
            const auto pair = [&](int r, double i0, double i1) {
                const double x0 = i0 + f0[r] * j00 + f1[r] * j10, x1 = i1 + f0[r] * j01 + f1[r] * j11;
                double* w = newtonWork.row(r) + b;
                w[0] = x0;
                w[1] = x1;
            };
            for (int r = 0; r < c; ++r) pair(r, 0.0, 0.0);
            pair(c, -1.0, 0.0);
            pair(c + 1, 0.0, -1.0);
            for (int r = c + 2; r < nv; ++r) pair(r, 0.0, 0.0);
        }
        b += size;
    }
}

// The live ports' steps, in g, and from them the others': a left-out port's row of the step's
// matrix says -its step + the live ones' = its residual.
void DKCircuit::spreadStep(const Mat& work, const std::vector<int>& ports, int na) {
    for (int d = na; d < nv; ++d) {
        const int r = ports[(size_t)d];
        g[r] = dotAdd(-g[r], work.row(r), step.data(), na);
    }
    for (int a = 0; a < na; ++a) g[ports[(size_t)a]] = step[(size_t)a];
}

// Moves every port's voltage on to target(k, its voltage now), limited (limitPort()): by a step of
// Newton's (takeStep()), or to process()'s prediction. True where a port's was limited.
// Nearly every step is under its port's least (leastStep()) and taken as it is, for a subtraction
// and a comparison whatever the port's kind. The clamps, a range of the ports, have a loop of their
// own: nearly every one is between its rails, where its voltage is taken as it is too, for two
// comparisons (PortLimit::from). stepByColumns() (Dense.h) asks the same of a small circuit's steps.
// Declared inline, like takeStep(): it is every step's way to the next one's currents, and left to
// decide by its size GCC makes it a call there, which a sample feels (about 4 % of its time).
template <class Target>
inline bool DKCircuit::movePorts(Target target) {
    bool limited = false;
    const auto limitedTo = [&](int k, double to, double lim) {
        limited |= std::abs(lim - to) > kLimited;
        v[k] = lim;
    };
    const auto unclamped = [&](int k, int end) {  // ports k to end, none of them a clamp's
        for (; k < end; ++k) {
            const double old = v[k], to = target(k, old);
            if (std::abs(to - old) < least[(size_t)k]) v[k] = to;
            else limitedTo(k, to, limitPort(k, to, old));
        }
    };
    unclamped(0, firstClampPort);
    for (int k = firstClampPort; k < endClampPort; ++k) {
        const PortLimit& l = limits[(size_t)k];
        const double old = v[k], to = target(k, old);
        if (to > l.from && !(to > l.high)) [[likely]] v[k] = to;
        else limitedTo(k, to, limitClamp(l, to, old));
    }
    unclamped(endClampPort, nv);
    return limited;
}

// Moves v by the step in g, each port's limited (movePorts()). True where that was the last: none
// was limited, none above kConverged; finishStep() is then due. `largest`: the largest (V).
// A circuit of more than kFewPorts ports moves four at a time where the CPU has AVX, and then limits
// those that need it, a few in a hundred steps.
// Inline, for the solvers' loops: a small circuit has few enough ports for a call to be felt.
inline bool DKCircuit::takeStep(double& largest) {
#if defined(__GNUC__) && defined(__x86_64__)
    if (kAvx && nv > kFewPorts && nv <= 64) {
        bool limited = false;
        for (auto left = detail::moveByFours(nv, g.data(), least.data(), from.data(), high.data(), v.data(),
                                             before.data(), largest);
             left != 0; left &= left - 1) {
            const int k = std::countr_zero(left);
            const double to = v[k], lim = limitPort(k, to, before[(size_t)k]);
            limited |= std::abs(lim - to) > kLimited;
            v[k] = lim;
        }
        return !limited && largest < kConverged;
    }
#endif
    return takeStepByOne(largest);
}

bool DKCircuit::takeStepByOne(double& largest) {
    // the largest so far. Not `largest` itself: through a reference it is loaded and stored per port
    double most = 0.0;
    const bool limited = movePorts([&](int k, double old) {
        most = std::max(most, std::abs(g[k]));
        return old + g[k];
    });
    largest = most;
    return !limited && largest < kConverged;
}

// Newton's step from the residual in g, left in g: solved for the live ports' voltages. False where
// its matrix is singular.
bool DKCircuit::stepByVoltages(const Mat& FF) {
    const int na = findLive();
    stepMatrix(FF, na);
    for (int a = 0; a < na; ++a) {
        const int r = livePorts[(size_t)a];
        stepRows[(size_t)a] = newtonWork.row(r);
        step[(size_t)a] = g[r];
    }
    if (!eliminate(stepRows.data(), pivots.data(), step.data(), na)) return false;
    spreadStep(newtonWork, livePorts, na);
    if (nv <= kFewPorts && &FF == &F)
        stepOrders.keep(F, J, blocks.data(), livePorts.data(), pivots.data(), na, kLiveSlope);
    // the circuit's own step: keep its factors for chordSolve()
    if (nv >= kChordPorts && &FF == &F && shunt == 0.0) {
        std::swap(newtonWork, keptWork);
        keptUses = 0;
        std::swap(livePorts, keptLivePorts);
        keptLive = na;
        std::copy_n(keptLivePorts.begin(), na, keptOrder.begin());
        for (int k = 0; k < na; ++k) std::swap(keptOrder[(size_t)k], keptOrder[(size_t)pivots[(size_t)k]]);
        keptReady = false;
    }
    return true;
}

// The same step, solved for the currents: it moves the currents by di = J dv and the voltages by
// dv = FF di - g, so (I - J FF) di = -J g. That is over the ports whose current moves (a slope
// above `still` in their row of J: kMoving), fewer than the live ports in a circuit with tubes
// (byCurrents): a grid's does only while it conducts. Then dv from them.
// Nearly every step of a sample is solved by columns; by rows, then, only where the moving ports or the
// pivots are others than at any of the steps whose order is kept.
bool DKCircuit::stepByCurrents(const Mat& FF, double still) {
    const bool own = &FF == &F;  // the circuit's own step: stepOrders is for F
    if (own) {
        const auto byColumns = [&](const StepOrder& o) {
            return stepOfMoving[(size_t)o.count - 1](o, F, J, still, g.data());
        };
        if (stepOrders.count > 0 && byColumns(stepOrders.last())) return true;
        if (stepOrders.another(F, J.row(0), blocks.data(), still, byColumns)) return true;
    }
    int* const moving = livePorts.data();
    const double** const effect = effects.data();
    int n = 0;
    for (int a = 0; a < nv; ++a) {
        const auto [c0, size] = blocks[(size_t)a];
        if (!anyAbove(J.row(a) + c0, size, still)) continue;
        moving[n] = a;
        effect[n++] = FF.row(a);
    }
    double* const di = step.data();
    const int even = n + (n & 1);  // eliminate() takes the elements two at a time: with an odd one out, one more
    effect[n] = FF.row(0);         // that one is any port's: it only goes along
    for (int r = 0; r < n; ++r) {
        const auto [c0, size] = blocks[(size_t)moving[r]];
        const double* slopes = J.row(moving[r]) + c0;
        double* row = newtonWork.row(r);
        minusDots(effect, even, c0, size, slopes, row);
        row[r] += 1.0;
        stepRows[(size_t)r] = row;
        di[r] = -smallDot(slopes, g.data() + c0, size);
    }
    if (!eliminate(stepRows.data(), pivots.data(), di, n)) return false;
    subtractFromRows(effect, n, FF.width(), di, g.data());  // dv = FF di - g, left in g (as wide as FF's rows)
    if (own) stepOrders.keep(F, J, blocks.data(), moving, pivots.data(), n, still);
    return true;
}

// A small circuit's step by columns, by the order of a step before the last (StepOrders). A function of its
// own: it is seldom needed, and in newtonSolve()'s loop it would cost every step a few instructions.
Stepped DKCircuit::stepByAnother(const double* pp) {
    const auto* byColumns = nv <= 4 ? stepOf4.data() : stepOf8.data();
    Stepped done = Stepped::none;
    stepOrders.another(F, J.row(0), blocks.data(), kLiveSlope, [&](const StepOrder& o) {
        done = byColumns[o.count - 1](o, fewPorts, F, J, i(), pp, v.data(), g.data());
        return done != Stepped::none;
    });
    return done;
}

// Solves v = pp + FF i(v) for v (starting from the current v); leaves i = i(v). Newton converges
// quadratically: after a step < 1 uV the error is ~1e-11 V.
bool DKCircuit::newtonSolve(const double* pp, const Mat& FF, int maxIterations) {
    // stepByCurrents(): a current moves where a slope of its is above this (S): kMoving over FF's reach
    const double still = byCurrents ? kMoving / (&FF == &F ? reach : maxAbs(FF)) : 0.0;
    // In a small circuit nearly every step is taken by columns, from its residual to the voltages it
    // leads to; by rows, then, only where the live ports or the pivots are others than at any of the
    // steps whose order is kept.
    const bool few = nv <= kFewPorts && !byCurrents && &FF == &F;  // stepOrders is for F
    const auto* byColumns = nv <= 4 ? stepOf4.data() : stepOf8.data();
    for (iterations = 1; iterations <= maxIterations; ++iterations) {
        currents(v.data(), i(), J);
        ++factorizations;
        const int count = few ? stepOrders.count : 0;
        Stepped done = count > 0
            ? byColumns[count - 1](stepOrders.last(), fewPorts, F, J, i(), pp, v.data(), g.data()) : Stepped::none;
        if (few && done == Stepped::none) [[unlikely]] done = stepByAnother(pp);
        if (done == Stepped::moved) continue;
        if (done == Stepped::none) {
            residual(pp, FF);
            if (!(byCurrents ? stepByCurrents(FF, still) : stepByVoltages(FF))) return false;
        }
        double largest;
        if (done == Stepped::last || takeStep(largest)) {
            finishStep();
            return true;
        }
    }
    currents(v.data(), i(), J);
    return false;
}

void DKCircuit::finishStep() {
    // first-order update of the currents to the final v: first the ports known to be in pairs (transistors,
    // JFETs) and those on their own, then the OTAs' and the tubes', whose blocks have to be looked up
    double* const amps = i();
    detail::addBlocks<2>(J, 0, firstClampPort, g.data(), amps);
    detail::addBlocks<1>(J, firstClampPort, firstOta, g.data(), amps);
    eachBlock(firstOta, [&](int k, auto size) {
        for (int r = 0; r < size; ++r)
            for (int c = 0; c < size; ++c) amps[k + r] += J(k + r, k + c) * g[k + c];
    });
    if (charging)
        eachBjts([this]<class Num>(const BjtLanes<Num>& q) {
            if (!q.charged) return;
            const auto moved = [&](int port) {
                return ofEach<Num>([&](int l) { return g[(size_t)(q.port[l] + port)]; });
            };
            const Num dbe = q.sign * moved(0), dbc = q.sign * moved(1);
            q.now.qbe += q.dqbeBe * dbe + q.dqbeBc * dbc;
            q.now.qbc += q.dqbcBc * dbc;
        });
}

// keptInverse, from the kept matrix's factors: the steps that a residual of 1 at each pivot's port alone gives,
// all of them side by side, as chordStep() finds one.
void DKCircuit::invertKept() {
    const int na = keptLive;
    Mat& X = inverseWork;  // a row for each port, in keptLivePorts' order, a column for each pivot
    X.reshape(nv, na);
    for (int r = 0; r < nv; ++r) std::fill_n(X.row(r), X.width(), 0.0);
    const auto takeOff = [&X](int row, double factor, int from) {
        double* const x = X.row(row);
        const double* const y = X.row(from);
        for (int j = 0; j < X.width(); ++j) x[j] -= factor * y[j];
    };
    const auto pivotRow = [this](int a) { return keptWork.row(keptOrder[(size_t)a]); };
    for (int a = 0; a < na; ++a) {
        X(a, a) = 1.0;
        for (int c = 0; c < a; ++c) takeOff(a, pivotRow(a)[c], c);
    }
    for (int a = na - 1; a >= 0; --a) {
        for (int c = a + 1; c < na; ++c) takeOff(a, pivotRow(a)[c], c);
        for (int j = 0; j < X.width(); ++j) X.row(a)[j] /= pivotRow(a)[a];
    }
    for (int d = na; d < nv; ++d)  // the ports left out of the elimination, as spreadStep()
        for (int c = 0; c < na; ++c) takeOff(d, -keptWork.row(keptLivePorts[(size_t)d])[c], c);

    for (int r = 0; r < nv; ++r) std::fill_n(keptInverse.row(r), keptInverse.width(), 0.0);
    for (int r = 0; r < nv; ++r) {
        const int port = keptLivePorts[(size_t)r];
        for (int a = 0; a < na; ++a) keptInverse(keptOrder[(size_t)a], port) = X(r, a);
        if (r >= na) keptInverse(port, port) = -1.0;
    }
}

// Solves v = p + F i(v) for v as newtonSolve() does, but every step with the matrix of the last
// step newtonSolve() factored (keptWork), a chord method: a step costs a back substitution, or from
// the matrix's third sample on (kInvertAt) a product with its inverse, which waits for no element before
// the next, instead of building and factoring the matrix, but converges only linearly. False where a step
// is more than kChordRatio of the last (the matrix is too far from this sample's), or after
// maxIterations; v is then wherever it got to. A step takes the currents alone, as the matrix is
// kept: their slopes are worked out once, after the step that converges, for finishStep(). That
// leaves no port out: a circuit that keeps a matrix has no tubes, and nothing shunts a port here.
bool DKCircuit::chordSolve(const double* pp, int maxIterations) {
    const int na = keptLive;
    if (keptUses < kInvertAt && ++keptUses == kInvertAt) invertKept();
    const bool inverted = keptUses == kInvertAt;
    if (!kChordFactors) {
        for (int a = 0; a < na; ++a) stepRows[(size_t)a] = keptWork.row(keptOrder[(size_t)a]);
    } else if (!keptReady) {
        // not as soon as newtonSolve() keeps the matrix: in the Dyna Comp two of three are replaced before
        // they are used
        chordFactors.take(keptWork, keptOrder.data(), keptLivePorts.data(), na, nv);
        keptReady = true;
    }
    // Where the last sample's first step converged, this sample's likely will (a still or quiet
    // input), and its steps take the slopes with their currents: the two parts apart cost about a
    // quarter more instructions than together, and save nothing where the first step is the last.
    const bool alone = !chordAtOnce;
    chordAtOnce = false;
    double last = 1e300, largest;
    for (int it = 1; it <= maxIterations; ++it) {
        ++iterations;
        if (alone) deviceCurrents<Values>(v.data(), i(), J);
        else currents(v.data(), i(), J);
        residual(pp, F);
        if (inverted) {
            product<SetTo>(keptInverse, g.data(), step.data());
            std::swap(g, step);
        } else if (kChordFactors) {
            chordStep(chordFactors, g.data());
        } else {
            for (int a = 0; a < na; ++a) step[(size_t)a] = g[keptOrder[(size_t)a]];
            solveAgain(stepRows.data(), step.data(), na);
            spreadStep(keptWork, keptLivePorts, na);
        }
        if (takeStep(largest)) {
            if (alone) deviceCurrents<Slopes>(nullptr, nullptr, J);
            chordAtOnce = it == 1;
            finishStep();
            return true;
        }
        if (!(largest < kChordRatio * last)) return false;
        last = largest;
    }
    return false;
}

// The transistors' charges move on to the step just taken. A call, from the few circuits that have any: as part
// of process(), GCC makes slower code of that one's products.
#if defined(__GNUC__)
__attribute__((noinline))
#endif
void DKCircuit::keepCharges() {
    eachBjts([](auto& q) {
        if (!q.charged) return;
        q.before = q.last;
        q.last = q.now;
    });
}

void DKCircuit::process(const double* u, double* y) {
    for (int j = 0; j < nu; ++j) z[(size_t)(nx + j)] = u[j];
    product<SetTo>(P, z.data(), p.data());
    if (nv) {
        // predicted: each port as far on again as it moved over the last sample
        movePorts([this](int k, double now) {
            const double predicted = 2.0 * now - vPrev[k];
            vPrev[k] = now;
            return predicted;
        });
        // The chord steps first (kChordPorts), then, where they don't converge, Newton from the
        // same prediction.
        factorizations = 0;
        int chord = 0;
        bool solved = false;
        if (nv >= kChordPorts && keptLive >= 0) {
            std::copy(v.begin(), v.end(), vStart.begin());
            iterations = 0;
            solved = chordSolve(p.data(), kChordIterations);
            chord = iterations;
            if (!solved) std::copy(vStart.begin(), vStart.end(), v.begin());
        }
        fellBack = false;
        if (!solved) {
            fellBack = !newtonSolve(p.data(), F, 60);
            iterations += chord;
            if (fellBack) solveFlip();
        }
        if (charging) keepCharges();
    }
    product<SetTo>(S, z.data(), next.data());
    for (int r = 0; r < ny; ++r) y[r] = next[(size_t)(nx + r)];
    // a variable inductor's voltage now (x' = 2 gx v + x), for setInductor()
    for (int k : variableInductors) {
        auto& l = reactives[(size_t)k];
        l.vLast = (next[(size_t)k] - x()[k]) / (2.0 * l.gx);
    }
    // The next states are in place for the next sample without a copy: z and next change places.
    // After the states, z then has outputs and old currents, and none of them is read: a sample
    // writes its sources first, and the solve every current before it uses one.
    std::swap(z, next);
}

}  // namespace pedal

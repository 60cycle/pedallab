#include "DKCircuit.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pedal {

using detail::Mat;

namespace {

// In-place LU decomposition with partial pivoting of a square matrix.
bool luDecompose(Mat& a, std::vector<int>& piv) {
    const int n = a.rows();
    piv.resize((size_t)n);
    for (int k = 0; k < n; ++k) {
        int best = k;
        double bestAbs = std::abs(a(k, k));
        for (int r = k + 1; r < n; ++r)
            if (std::abs(a(r, k)) > bestAbs) {
                best = r;
                bestAbs = std::abs(a(r, k));
            }
        if (bestAbs == 0.0) return false;
        piv[(size_t)k] = best;
        if (best != k)
            for (int c = 0; c < n; ++c) std::swap(a(k, c), a(best, c));
        const double inv = 1.0 / a(k, k);
        for (int r = k + 1; r < n; ++r) {
            const double f = (a(r, k) *= inv);
            if (f != 0.0)
                for (int c = k + 1; c < n; ++c) a(r, c) -= f * a(k, c);
        }
    }
    return true;
}

// luDecompose swaps whole rows, multipliers included, so the multipliers are in the
// final row order: apply every interchange to b first, then substitute.
void luSolve(const Mat& lu, const std::vector<int>& piv, double* b) {
    const int n = lu.rows();
    for (int k = 0; k < n; ++k) std::swap(b[k], b[piv[(size_t)k]]);
    for (int k = 0; k < n; ++k)
        for (int r = k + 1; r < n; ++r) b[r] -= lu(r, k) * b[k];
    for (int k = n - 1; k >= 0; --k) {
        for (int c = k + 1; c < n; ++c) b[k] -= lu(k, c) * b[c];
        b[k] /= lu(k, k);
    }
}

// Small dense solve (Gaussian elimination, partial pivoting) of a x = b for
// nrhs right-hand sides stored row-major in b (n x nrhs). a (n x n, row-major) is destroyed.
bool smallSolve(double* a, double* b, int n, int nrhs) {
    for (int k = 0; k < n; ++k) {
        int best = k;
        for (int r = k + 1; r < n; ++r)
            if (std::abs(a[r * n + k]) > std::abs(a[best * n + k])) best = r;
        if (a[best * n + k] == 0.0) return false;
        if (best != k) {
            for (int c = 0; c < n; ++c) std::swap(a[k * n + c], a[best * n + c]);
            for (int c = 0; c < nrhs; ++c) std::swap(b[k * nrhs + c], b[best * nrhs + c]);
        }
        for (int r = k + 1; r < n; ++r) {
            const double f = a[r * n + k] / a[k * n + k];
            for (int c = k; c < n; ++c) a[r * n + c] -= f * a[k * n + c];
            for (int c = 0; c < nrhs; ++c) b[r * nrhs + c] -= f * b[k * nrhs + c];
        }
    }
    for (int k = n - 1; k >= 0; --k) {
        for (int c = 0; c < nrhs; ++c) {
            double acc = b[k * nrhs + c];
            for (int j = k + 1; j < n; ++j) acc -= a[k * n + j] * b[j * nrhs + c];
            b[k * nrhs + c] = acc / a[k * n + k];
        }
    }
    return true;
}

// smallSolve for one right-hand side, as the Newton step needs: the same operations in the same
// order, less those on the entries below the diagonal, which elimination zeroes and nothing reads.
bool solveOne(double* a, double* b, int n) {
    for (int k = 0; k < n; ++k) {
        double* ak = a + k * n;
        int best = k;
        for (int r = k + 1; r < n; ++r)
            if (std::abs(a[r * n + k]) > std::abs(a[best * n + k])) best = r;
        if (a[best * n + k] == 0.0) return false;
        if (best != k) {
            for (int c = k; c < n; ++c) std::swap(ak[c], a[best * n + c]);
            std::swap(b[k], b[best]);
        }
        for (int r = k + 1; r < n; ++r) {
            double* ar = a + r * n;
            const double f = ar[k] / ak[k];
            for (int c = k + 1; c < n; ++c) ar[c] -= f * ak[c];
            b[r] -= f * b[k];
        }
    }
    for (int k = n - 1; k >= 0; --k) {
        const double* ak = a + k * n;
        double acc = b[k];
        for (int j = k + 1; j < n; ++j) acc -= ak[j] * b[j];
        b[k] = acc / ak[k];
    }
    return true;
}

// acc plus the dot product of a and b over n elements, added in order.
double dotAdd(double acc, const double* a, const double* b, int n) {
    for (int k = 0; k < n; ++k) acc += a[k] * b[k];
    return acc;
}

// acc[r] += M's row r . b, for every row of M: dotAdd's sums, four rows at a time, so that the four
// chains of additions overlap (each row still adds in order: the same result).
void addProducts(const Mat& M, const double* b, double* acc) {
    const int rows = M.rows(), n = M.cols();
    int r = 0;
    for (; r + 4 <= rows; r += 4) {
        const double *m0 = M.row(r), *m1 = M.row(r + 1), *m2 = M.row(r + 2), *m3 = M.row(r + 3);
        double a0 = acc[r], a1 = acc[r + 1], a2 = acc[r + 2], a3 = acc[r + 3];
        for (int k = 0; k < n; ++k) {
            a0 += m0[k] * b[k];
            a1 += m1[k] * b[k];
            a2 += m2[k] * b[k];
            a3 += m3[k] * b[k];
        }
        acc[r] = a0;
        acc[r + 1] = a1;
        acc[r + 2] = a2;
        acc[r + 3] = a3;
    }
    for (; r < rows; ++r) acc[r] = dotAdd(acc[r], M.row(r), b, n);
}

double safeExp(double x) { return std::exp(std::min(x, 80.0)); }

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

// Value of an incidence (a, b) applied to a node-voltage vector (index = node - 1).
inline double proj(const double* s, int a, int b) {
    return (a ? s[a - 1] : 0.0) - (b ? s[b - 1] : 0.0);
}

}  // namespace

int DKCircuit::addNode() { return ++numNodes; }

int DKCircuit::addResistor(int a, int b, double ohms, bool variable) {
    resistors.push_back({a, b, ohms, variable});
    if (variable) variableIds.push_back((int)resistors.size() - 1);
    return (int)resistors.size() - 1;
}

void DKCircuit::addCapacitor(int a, int b, double f) { reactives.push_back({a, b, f, false}); }
int DKCircuit::addInductor(int a, int b, double h, bool variable) {
    reactives.push_back({a, b, h, true});
    if (variable) reactives.back().delta = addResistor(a, b, kOpen, true);
    return (int)reactives.size() - 1;
}

int DKCircuit::addVoltageSource(int pos, int neg) {
    sources.push_back({pos, neg, 0.0, false});
    return (int)sources.size() - 1;
}

void DKCircuit::addVcvs(int outPos, int outNeg, int ctrlPos, int ctrlNeg, double gain) {
    vcvss.push_back({outPos, outNeg, ctrlPos, ctrlNeg, gain});
}

void DKCircuit::addTransformer(int p, int pn, int s, int sn, double turns) {
    transformers.push_back({p, pn, s, sn, turns});
}

void DKCircuit::addBjt(int c, int b, int e, const NpnParams& p, double sign) {
    Bjt q{.c = c, .b = b, .e = e, .p = p, .sign = sign, .vcrit = vcrit(p.Vt, p.Is)};
    q.charged = p.Tf > 0.0 || p.Tr > 0.0 || p.Cje > 0.0 || p.Cjc > 0.0;
    bjts.push_back(q);
}

void DKCircuit::addNpn(int c, int b, int e, const NpnParams& p) { addBjt(c, b, e, p, 1.0); }

void DKCircuit::addPnp(int c, int b, int e, const NpnParams& p) { addBjt(c, b, e, p, -1.0); }

void DKCircuit::addJfet(int d, int g, int s, const JfetParams& p, double sign) {
    jfets.push_back({.d = d, .g = g, .s = s, .p = p, .sign = sign, .vcrit = vcrit(p.N * p.Vt, p.Is)});
}

void DKCircuit::addNjf(int d, int g, int s, const JfetParams& p) { addJfet(d, g, s, p, 1.0); }

void DKCircuit::addPjf(int d, int g, int s, const JfetParams& p) { addJfet(d, g, s, p, -1.0); }

void DKCircuit::addDiode(int anode, int cathode, const DiodeParams& p) {
    diodes.push_back({anode, cathode, p, vcrit(p.N * p.Vt, p.Is)});
}

void DKCircuit::addDiodePair(int a, int b, const DiodeParams& p) {
    diodes.push_back({a, b, p, vcrit(p.N * p.Vt, p.Is), true});
}

void DKCircuit::addClamp(int node, const ClampParams& p) { clamps.push_back({node, p, vcrit(p.Vt, p.Is)}); }

int DKCircuit::addOta(int inPos, int inNeg, int out, int abc, const OtaParams& p) {
    const int id = (int)otas.size();
    otas.push_back({.inP = inPos, .inN = inNeg, .out = out, .abc = abc, .p = p, .port = (int)otaPorts.size(),
                    .vcrit = vcrit(p.N * p.Vt, p.Is)});
    if (abc >= 0) otaPorts.push_back({id, true});
    otaPorts.push_back({id, false});
    return id;
}

int DKCircuit::addConductance(int a, int b, double siemens) {
    addResistor(a, b, 1.0 / siemens);
    conductances.push_back({a, b, siemens, siemens});
    return (int)conductances.size() - 1;
}

int DKCircuit::addOutput(int pos, int neg) {
    outputs.push_back({pos, neg, 0.0, false});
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
// JFET ports (vgs, vgd): g->s carries the gate-source junction's current plus the channel's
// (drain to source), g->d the gate-drain junction's minus the channel's. A P-channel JFET is
// the N-channel's on reversed voltages, like a PNP.
// Clamp ports (node to ground): i = Is (exp((v - vHigh)/Vt) - 1) - Is (exp((vLow - v)/Vt) - 1).
// Diode ports (anode to cathode): i = Is (exp(v/(N Vt)) - 1); a pair's: i = Is (exp(v/(N Vt)) - exp(-v/(N Vt))).
// OTA ports: its bias pin's diode, as a diode's (if it has the pin), then its inputs':
// gain Iabc tanh(v / 2Vt) (OtaParams), Iabc the pin's current or the bias set.
// jac is block diagonal (2x2 per transistor, 1x1 per clamp and diode, 1x1 or 2x2 per OTA);
// only those entries are written.
void DKCircuit::currents(const double* vj, double* ij, Mat& jac) const {
    for (size_t n = 0; n < bjts.size(); ++n) {
        const NpnParams& q = bjts[n].p;
        const double s = bjts[n].sign;
        const double vbe = s * vj[2 * n], vbc = s * vj[2 * n + 1];
        const double ef = safeExp(vbe / q.Vt), er = safeExp(vbc / q.Vt), el = safeExp(vbe / (q.Ne * q.Vt));
        const double iF = q.Is * (ef - 1.0), iR = q.Is * (er - 1.0);
        const double gF = q.Is * ef / q.Vt, gR = q.Is * er / q.Vt, gL = q.Ise * el / (q.Ne * q.Vt);
        const double early = 1.0 - vbc / q.Vaf;
        const double ic = (iF - iR) * early - iR / q.Br;
        double ib = iF / q.Bf + q.Ise * (el - 1.0) + iR / q.Br;
        const double dic_be = gF * early;
        const double dic_bc = -gR * early - (iF - iR) / q.Vaf - gR / q.Br;
        const double dib_be = gF / q.Bf + gL;
        double dib_bc = gR / q.Br;
        if (q.Isc > 0.0) {
            const double ec = safeExp(vbc / (q.Nc * q.Vt));
            ib += q.Isc * (ec - 1.0);
            dib_bc += q.Isc * ec / (q.Nc * q.Vt);
        }
        const int r0 = (int)(2 * n), r1 = r0 + 1;
        ij[r0] = s * (ic + ib);
        ij[r1] = -s * ic;
        jac(r0, r0) = dic_be + dib_be;
        jac(r0, r1) = dic_bc + dib_bc;
        jac(r1, r0) = -dic_be;
        jac(r1, r1) = -dic_bc;
        const Bjt& h = bjts[n];
        if (charging && h.charged) {
            const double k = 1.5 * fs;
            h.qbeNow = q.Tf * iF;
            h.dqbeBe = q.Tf * gF;
            h.dqbeBc = 0.0;
            if (vbe > 0.0) {
                h.qbeNow *= early;
                h.dqbeBe *= early;
                h.dqbeBc = -q.Tf * iF / q.Vaf;
            }
            h.qbeNow += q.Cje * vbe;
            h.dqbeBe += q.Cje;
            h.qbcNow = q.Tr * iR + q.Cjc * vbc;
            h.dqbcBc = q.Tr * gR + q.Cjc;
            ij[r0] += s * fs * (1.5 * h.qbeNow - 2.0 * h.qbeLast + 0.5 * h.qbe2);
            ij[r1] += s * fs * (1.5 * h.qbcNow - 2.0 * h.qbcLast + 0.5 * h.qbc2);
            jac(r0, r0) += k * h.dqbeBe;
            jac(r0, r1) += k * h.dqbeBc;
            jac(r1, r1) += k * h.dqbcBc;
        }
    }
    for (size_t n = 0; n < jfets.size(); ++n) {
        const JfetParams& q = jfets[n].p;
        const double s = jfets[n].sign;
        const int r0 = nBjtPorts() + (int)(2 * n), r1 = r0 + 1;
        const double vgs = s * vj[r0], vgd = s * vj[r1], vds = vgs - vgd;
        // The channel in normal mode: f(vgst, vds >= 0) and its slopes in vgst (gm) and vds (gds).
        auto channel = [&q](double vgst, double v, double& f, double& gm, double& gds) {
            if (vgst <= 0.0) {
                f = gm = gds = 0.0;
                return;
            }
            const double lam = 1.0 + q.Lambda * v;
            if (v < vgst) {
                const double c = v * (2.0 * vgst - v);
                f = q.Beta * c * lam;
                gm = 2.0 * q.Beta * v * lam;
                gds = 2.0 * q.Beta * (vgst - v) * lam + q.Beta * q.Lambda * c;
            } else {
                f = q.Beta * vgst * vgst * lam;
                gm = 2.0 * q.Beta * vgst * lam;
                gds = q.Beta * q.Lambda * vgst * vgst;
            }
        };
        double f, gm, gds, id, didGs, didGd;
        if (vds >= 0.0) {  // id = f(vgs - Vto, vds)
            channel(vgs - q.Vto, vds, f, gm, gds);
            id = f;
            didGs = gm + gds;
            didGd = -gds;
        } else {  // drain and source swapped: id = -f(vgd - Vto, -vds)
            channel(vgd - q.Vto, -vds, f, gm, gds);
            id = -f;
            didGs = gds;
            didGd = -(gm + gds);
        }
        const double nvt = q.N * q.Vt, egs = safeExp(vgs / nvt), egd = safeExp(vgd / nvt);
        ij[r0] = s * (q.Is * (egs - 1.0) + id);
        ij[r1] = s * (q.Is * (egd - 1.0) - id);
        jac(r0, r0) = q.Is * egs / nvt + didGs;
        jac(r0, r1) = didGd;
        jac(r1, r0) = -didGs;
        jac(r1, r1) = q.Is * egd / nvt - didGd;
    }
    for (size_t n = 0; n < clamps.size(); ++n) {
        const ClampParams& q = clamps[n].p;
        const int r = nTwoPorts() + (int)n;
        // Between its rails, 40 Vt from both (about 1 V), a clamp carries under Is e^-40
        // (1e-31 A from the op-amps' 1e-14): none, and the Newton step leaves it out.
        if (vj[r] < q.vHigh - 40.0 * q.Vt && vj[r] > q.vLow + 40.0 * q.Vt) {
            ij[r] = 0.0;
            jac(r, r) = 0.0;
            continue;
        }
        const double eh = safeExp((vj[r] - q.vHigh) / q.Vt), el = safeExp((q.vLow - vj[r]) / q.Vt);
        ij[r] = q.Is * (eh - 1.0) - q.Is * (el - 1.0);
        jac(r, r) = q.Is * (eh + el) / q.Vt;
    }
    for (size_t n = 0; n < diodes.size(); ++n) {
        const DiodeParams& q = diodes[n].p;
        const int r = firstDiodePort() + (int)n;
        const double nvt = q.N * q.Vt, e = safeExp(vj[r] / nvt);
        if (diodes[n].pair) {
            const double en = safeExp(-vj[r] / nvt);
            ij[r] = q.Is * (e - en);
            jac(r, r) = q.Is * (e + en) / nvt;
        } else {
            ij[r] = q.Is * (e - 1.0);
            jac(r, r) = q.Is * e / nvt;
        }
    }
    for (size_t n = 0; n < conductances.size(); ++n) {
        const int r = firstConductancePort() + (int)n;
        const double dg = conductances[n].g - conductances[n].g0;
        ij[r] = dg * vj[r];
        jac(r, r) = dg;
    }
    for (const Ota& o : otas) {
        int r = firstOtaPort() + o.port;
        double bias = o.bias, dBias = 0.0;
        if (o.abc >= 0) {  // the bias pin's diode, then the inputs
            const double nvt = o.p.N * o.p.Vt, e = safeExp(vj[r] / nvt);
            bias = o.p.Is * (e - 1.0);
            dBias = o.p.Is * e / nvt;
            ij[r] = bias;
            jac(r, r) = dBias;
            jac(r, r + 1) = 0.0;
            ++r;
        }
        const double twoVt = 2.0 * o.p.Vt, x = vj[r] / twoVt, t = std::tanh(x), ch = std::cosh(std::min(std::abs(x), 300.0));
        ij[r] = o.p.gain * bias * t;
        jac(r, r) = o.p.gain * bias / (ch * ch * twoVt);  // 1 - t^2, without losing it to rounding
        if (o.abc >= 0) jac(r, r - 1) = o.p.gain * dBias * t;
    }
    if (shunt > 0.0)  // solveShunted(), solveFlip(): every junction port (not a conductance's, nor an OTA's inputs)
        for (int k = 0; k < nv; ++k)
            if (k < firstConductancePort() || (k >= firstOtaPort() && otaPortOf(k).pin)) {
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
    const Clamp& c = clamps[(size_t)(k - nTwoPorts())];
    return {PortLimit::kClamp, 1.0, c.p.Vt, c.vcrit, c.p.vHigh, c.p.vLow};
}

inline double DKCircuit::limitPort(int k, double target, double old) const {
    const PortLimit& l = limits[(size_t)k];
    switch (l.kind) {
    case PortLimit::kJunction: return l.sign * pnjlim(l.sign * target, l.sign * old, l.vt, l.vcrit);
    case PortLimit::kPair:  // the reverse diode below 0 V
        return target < 0.0 ? -pnjlim(-target, -old, l.vt, l.vcrit) : pnjlim(target, old, l.vt, l.vcrit);
    case PortLimit::kClamp:
        if (target > 0.5 * (l.high + l.low)) return l.high + pnjlim(target - l.high, old - l.high, l.vt, l.vcrit);
        return l.low - pnjlim(l.low - target, l.low - old, l.vt, l.vcrit);
    case PortLimit::kWindow: return std::clamp(target, old - l.vt, old + l.vt);
    case PortLimit::kNone: break;
    }
    return target;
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
    nv = 2 * (int)(bjts.size() + jfets.size()) + (int)(clamps.size() + diodes.size() + conductances.size() + otaPorts.size());
    ny = (int)outputs.size();
    nr = (int)variableIds.size();
    m = numNodes + nu + (int)vcvss.size() + (int)transformers.size();
    rows = nx + nv + ny;
    cols = nx + nu + nv;
    if ((int)dcSources.size() != nu) throw std::invalid_argument("dcSources size");

    const double T = 1.0 / fs;
    for (auto& r : reactives) {
        r.gx = r.gxBase = r.inductor ? T / (2.0 * r.value) : 2.0 * r.value / T;
        r.vLast = 0.0;
        if (r.delta >= 0) resistors[r.delta].value = kOpen;
    }

    x.assign(nx, 0.0);
    p.assign(nv, 0.0);
    v.assign(nv, 0.0);
    vPrev.assign(nv, 0.0);
    i.assign(nv, 0.0);
    g.assign(nv, 0.0);
    J.assign(nv, nv);
    P.assign(nv, nx + nu);
    F.assign(nv, nv);
    S.assign(nx + ny, nx + nu + nv);
    potA.assign(nr, nr);
    potDG.assign(nr, 0.0);
    LW.assign(rows, nr);
    newtonWork.assign(nv, nv);
    livePorts.assign(nv, 0);
    portLive.assign(nv, 1);
    stepRow.assign(nv, 0);
    blocks.resize((size_t)nv);
    limits.resize((size_t)nv);
    for (int k = 0; k < nv; ++k) {
        blocks[(size_t)k] = {blockStart(k), blockSize(k)};
        limits[(size_t)k] = limitOf(k);
    }
    step.assign(nv, 0.0);
    flipFrom.assign(nv, 0.0);
    jumps.assign(2, nv);
    numJumps = lastJump = 0;
    z.assign(nx + nu + nv, 0.0);
    next.assign(nx + ny, 0.0);

    buildBase();
    updateMatrices();
    solveDc(dcSources);
}

// Solves the system, the variable resistors at their values now (their base values from
// here on), for every excitation and projects the solutions; also the factors for moving
// the variable resistors. Keeping them in the base system means a node reached only through
// a pot (a collector whose load is the pot) still has a solvable base system.
void DKCircuit::buildBase() {
    Mat S;
    std::vector<double> sol(m);
    std::vector<int> piv;
    for (int id : variableIds) resistors[id].base = resistors[id].value;
    stampSystem(S, false);  // size m
    if (!luDecompose(S, piv)) throw std::runtime_error("singular circuit matrix");

    K0.assign(rows, cols);
    K.assign(rows, cols);
    L.assign(rows, nr);
    Pr.assign(nr, cols);
    M0.assign(nr, nr);
    W.assign(nr, nr);

    auto setIncidence = [&](int a, int b) {
        std::fill(sol.begin(), sol.end(), 0.0);
        if (a) sol[a - 1] += 1.0;
        if (b) sol[b - 1] -= 1.0;
    };
    auto rowProj = [&](int r) {
        if (r < nx) return proj(sol.data(), reactives[r].a, reactives[r].b);
        if (r < nx + nv) return proj(sol.data(), portA(r - nx), portB(r - nx));
        const auto& o = outputs[r - nx - nv];
        return proj(sol.data(), o.a, o.b);
    };
    auto varProj = [&](int k) {
        const auto& rr = resistors[variableIds[k]];
        return proj(sol.data(), rr.a, rr.b);
    };

    for (int c = 0; c < cols; ++c) {
        if (c < nx) setIncidence(reactives[c].a, reactives[c].b);
        else if (c < nx + nu) {
            std::fill(sol.begin(), sol.end(), 0.0);
            sol[numNodes + c - nx] = 1.0;
        } else setIncidence(currentA(c - nx - nu), currentB(c - nx - nu));
        luSolve(S, piv, sol.data());
        for (int r = 0; r < rows; ++r) K0(r, c) = rowProj(r);
        for (int k = 0; k < nr; ++k) Pr(k, c) = varProj(k);
    }
    for (int k = 0; k < nr; ++k) {
        const auto& rr = resistors[variableIds[k]];
        setIncidence(rr.a, rr.b);
        luSolve(S, piv, sol.data());
        for (int r = 0; r < rows; ++r) L(r, k) = rowProj(r);
        for (int j = 0; j < nr; ++j) M0(j, k) = varProj(j);
    }
}

// Woodbury: with the variable resistors' change of conductance dG = diag(1/R - 1/base) on
// incidences U,
//   P (S0 + U dG U^T)^-1 Q = K0 - L dG (I + U^T S0^-1 U dG)^-1 Pr,
// exact at dG = 0 (a resistor still at its base value).
void DKCircuit::updateMatrices() {
    for (int l = 0; l < nx; ++l) {
        auto& re = reactives[l];
        if (re.delta < 0) continue;
        const double gx = 1.0 / (2.0 * fs * re.value);
        // the state is gx v + i: keep the inductor's voltage and current, so no click
        x[l] += (gx - re.gx) * re.vLast;
        re.gx = gx;
    }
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
        if (!smallSolve(potA.data(), W.data(), nr, nr)) throw std::runtime_error("singular pot update");
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < nr; ++c) {
                double acc = 0.0;
                for (int k = 0; k < nr; ++k) acc += L(r, k) * potDG[k] * W(k, c);
                LW(r, c) = acc;
            }
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c) {
                double acc = K0(r, c);
                for (int k = 0; k < nr; ++k) acc -= LW(r, k) * Pr(k, c);
                K(r, c) = acc;
            }
    } else {
        K = K0;
    }

    auto sign = [&](int l) { return reactives[l].inductor ? -1.0 : 1.0; };
    for (int r = 0; r < nx; ++r) {  // A, B, C
        const double two = 2.0 * reactives[r].gx;
        for (int l = 0; l < nx; ++l) S(r, l) = two * K(r, l) * sign(l) - (r == l ? sign(r) : 0.0);
        for (int j = 0; j < nu; ++j) S(r, nx + j) = two * K(r, nx + j);
        for (int q = 0; q < nv; ++q) S(r, nx + nu + q) = -two * K(r, nx + nu + q);
    }
    for (int r = 0; r < nv; ++r) {  // D, E; F
        for (int l = 0; l < nx; ++l) P(r, l) = K(nx + r, l) * sign(l);
        for (int j = 0; j < nu; ++j) P(r, nx + j) = K(nx + r, nx + j);
        for (int q = 0; q < nv; ++q) F(r, q) = -K(nx + r, nx + nu + q);
    }
    for (int r = 0; r < ny; ++r) {  // Dy, Ey, Fy
        for (int l = 0; l < nx; ++l) S(nx + r, l) = K(nx + nv + r, l) * sign(l);
        for (int j = 0; j < nu; ++j) S(nx + r, nx + j) = K(nx + nv + r, nx + j);
        for (int q = 0; q < nv; ++q) S(nx + r, nx + nu + q) = -K(nx + nv + r, nx + nu + q);
    }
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
    std::vector<double> X0(md, 0.0), col(md), p0(nv);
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
            Fdc(r, k) = va - vb;
        }
    }

    // Source stepping: ramp the supplies so each Newton solve starts near its solution. Where a
    // step fails, solve with all the sources at once, from zero: an op-amp's clamps are fixed
    // voltages, so at a low supply its output sits on one, and a latch (the Tremulator's
    // comparator) can find no way between them.
    std::fill(v.begin(), v.end(), 0.0);
    std::vector<double> ps(nv);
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
    for (int a = 0; a < md; ++a) X[a] = dotAdd(X0[a], XF.row(a), i.data(), nv);

    dcVoltages.assign(numNodes + 1, 0.0);
    for (int k = 1; k <= numNodes; ++k) dcVoltages[k] = X[k - 1];

    // States from the operating point: x = Gx v + i (capacitors carry no DC current,
    // inductors carry their branch current).
    int branch = m;
    for (int l = 0; l < nx; ++l) {
        const auto& re = reactives[l];
        const double vx = proj(X.data(), re.a, re.b);
        const double ix = re.inductor ? X[branch++] : 0.0;
        x[l] = re.gx * vx + ix;
    }
    for (int k = 0; k < nv; ++k) v[k] = proj(X.data(), portA(k), portB(k));
    vPrev = v;
    // The transistors' charges at the operating point, carrying no current.
    charging = true;
    for (auto& q : bjts) q.qbeLast = q.qbcLast = q.qbe2 = q.qbc2 = 0.0;
    currents(v.data(), i.data(), J);
    for (auto& q : bjts) {
        q.qbeLast = q.qbe2 = q.qbeNow;
        q.qbcLast = q.qbc2 = q.qbcNow;
    }
    currents(v.data(), i.data(), J);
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
        if (!ok) currents(v.data(), i.data(), J);  // the currents of the state it stops on
    }
    if (ok) {  // keep the jump: in the row it came from, else in place of the older
        lastJump = used >= 0 ? used : numJumps < 2 ? numJumps++ : 1 - lastJump;
        double* d = jumps.row(lastJump);
        for (int k = 0; k < nv; ++k) d[k] = v[k] - vPrev[k];
    }
    iterations = total;
    return ok;
}

// Solves v = pp + FF i(v) for v (starting from the current v); leaves i = i(v).
bool DKCircuit::newtonSolve(const double* pp, const Mat& FF, int maxIterations) {
    for (iterations = 1; iterations <= maxIterations; ++iterations) {
        currents(v.data(), i.data(), J);
        // Residual g = pp + FF i - v; Jacobian FF * J - I (J is block diagonal).
        for (int r = 0; r < nv; ++r) g[r] = pp[r] - v[r];
        addProducts(FF, i.data(), g.data());
        for (int r = 0; r < nv; ++r) g[r] = -g[r];
        // The ports whose current moves with their voltage. A block with a negligible slope (an
        // op-amp clamp between its rails, a junction biased off) has the column -1 on its own
        // row: its step follows from the others', so the elimination is over the rest. The
        // residual has every current: the solution is the same, only the steps to it differ,
        // by the slopes left out (below 1e-18 S, against ports of at most megohms).
        int na = 0;
        for (int k = 0; k < nv; k += blocks[(size_t)k].size) {
            const int b1 = k + blocks[(size_t)k].size;
            bool live = false;
            for (int r = k; r < b1 && !live; ++r)
                for (int c = k; c < b1; ++c) live |= std::abs(J(r, c)) > 1e-18;
            for (int r = k; r < b1; ++r) portLive[(size_t)r] = live;
            if (live)
                for (int r = k; r < b1; ++r) livePorts[(size_t)na++] = r;
        }
        // The step's matrix, FF J - I, over the live columns: the live rows (na x na), then the
        // left-out ports' rows, for their steps after the solve. Column b, port c's: FF's columns
        // of c's block times J's entries in c's column there (one or two).
        double* work = newtonWork.data();
        for (int r = 0, a = 0, d = 0; r < nv; ++r) {
            if (portLive[(size_t)r]) step[(size_t)a] = g[r];
            stepRow[(size_t)r] = (portLive[(size_t)r] ? a++ : na + d++) * na;
        }
        for (int b = 0; b < na; ++b) {
            const int c = livePorts[(size_t)b];
            const int b0 = blocks[(size_t)c].start;
            const double j0 = J(b0, c);
            if (blocks[(size_t)c].size == 1) {
                for (int r = 0; r < nv; ++r) {
                    double w = r == c ? -1.0 : 0.0;
                    w += FF.row(r)[b0] * j0;
                    work[stepRow[(size_t)r] + b] = w;
                }
            } else {
                const double j1 = J(b0 + 1, c);
                for (int r = 0; r < nv; ++r) {
                    const double* fr = FF.row(r) + b0;
                    double w = r == c ? -1.0 : 0.0;
                    w += fr[0] * j0;
                    w += fr[1] * j1;
                    work[stepRow[(size_t)r] + b] = w;
                }
            }
        }
        if (!solveOne(work, step.data(), na)) return false;
        for (int r = 0, d = 0; r < nv; ++r) {  // a left-out port's row: -step(r) + the others' = g(r)
            if (portLive[(size_t)r]) continue;
            const double* row = work + (na + d++) * na;
            double w = -g[r];
            for (int b = 0; b < na; ++b) w += row[b] * step[(size_t)b];
            g[r] = w;
        }
        for (int a = 0; a < na; ++a) g[livePorts[(size_t)a]] = step[(size_t)a];
        bool limited = false;
        double maxStep = 0.0;
        for (int k = 0; k < nv; ++k) {
            const double target = v[k] + g[k];
            const double lim = limitPort(k, target, v[k]);
            limited |= lim != target;
            maxStep = std::max(maxStep, std::abs(g[k]));
            v[k] = lim;
        }
        if (!limited && maxStep < 1e-6) {
            // Converged: first-order update of the currents to the final v
            // (Newton converges quadratically: after a step < 1 uV the error is ~1e-11 V).
            for (int r = 0; r < nv; ++r) {
                const int b0 = blocks[(size_t)r].start, b1 = b0 + blocks[(size_t)r].size;
                for (int c = b0; c < b1; ++c) i[r] += J(r, c) * g[c];
            }
            if (charging)
                for (size_t n = 0; n < bjts.size(); ++n) {
                    const Bjt& q = bjts[n];
                    if (!q.charged) continue;
                    const double dbe = q.sign * g[2 * n], dbc = q.sign * g[2 * n + 1];
                    q.qbeNow += q.dqbeBe * dbe + q.dqbeBc * dbc;
                    q.qbcNow += q.dqbcBc * dbc;
                }
            return true;
        }
    }
    currents(v.data(), i.data(), J);
    return false;
}

void DKCircuit::process(const double* u, double* y) {
    for (int l = 0; l < nx; ++l) z[(size_t)l] = x[(size_t)l];
    for (int j = 0; j < nu; ++j) z[(size_t)(nx + j)] = u[j];
    std::fill(p.begin(), p.end(), 0.0);
    addProducts(P, z.data(), p.data());
    if (nv) {
        for (int k = 0; k < nv; ++k) {
            const double now = v[k];
            v[k] = limitPort(k, 2.0 * now - vPrev[k], now);
            vPrev[k] = now;
        }
        fellBack = !newtonSolve(p.data(), F, 60);
        if (fellBack) solveFlip();
        for (auto& q : bjts) {  // the charges move on to this step
            if (!q.charged) continue;
            q.qbe2 = q.qbeLast;
            q.qbc2 = q.qbcLast;
            q.qbeLast = q.qbeNow;
            q.qbcLast = q.qbcNow;
        }
    }
    for (int q = 0; q < nv; ++q) z[(size_t)(nx + nu + q)] = i[(size_t)q];
    std::fill(next.begin(), next.end(), 0.0);
    addProducts(S, z.data(), next.data());
    for (int r = 0; r < ny; ++r) y[r] = next[(size_t)(nx + r)];
    for (int r = 0; r < nx; ++r) {
        // a variable inductor's voltage now (x' = 2 gx v + x), for setInductor()
        if (reactives[r].delta >= 0) reactives[r].vLast = (next[(size_t)r] - x[(size_t)r]) / (2.0 * reactives[r].gx);
        x[(size_t)r] = next[(size_t)r];
    }
}

}  // namespace pedal

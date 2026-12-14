#include "DKCircuit.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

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
bool smallSolve(double* a, double* b, int n, int nrhs = 1) {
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

// acc plus the dot product of a and b over n elements, added in order.
double dotAdd(double acc, const double* a, const double* b, int n) {
    for (int k = 0; k < n; ++k) acc += a[k] * b[k];
    return acc;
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

void DKCircuit::addNpn(int c, int b, int e, const NpnParams& p) { npns.push_back({c, b, e, p, vcrit(p.Vt, p.Is)}); }

void DKCircuit::addClamp(int node, const ClampParams& p) { clamps.push_back({node, p, vcrit(p.Vt, p.Is)}); }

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

// Transistor currents. Ports per NPN: (vbe, vbc). Branch currents:
// b->e carries the emitter current, b->c carries minus the collector current.
//   ic = (iF - iR)(1 - vbc/Vaf) - iR/Br
//   ib = iF/Bf + Ise (exp(vbe/(Ne Vt)) - 1) + iR/Br
// Clamp ports (node to ground): i = Is (exp((v - vHigh)/Vt) - 1) - Is (exp((vLow - v)/Vt) - 1).
// jac is block diagonal (2x2 per NPN, 1x1 per clamp); only those entries are written.
void DKCircuit::currents(const double* vj, double* ij, Mat& jac) const {
    for (size_t n = 0; n < npns.size(); ++n) {
        const NpnParams& q = npns[n].p;
        const double vbe = vj[2 * n], vbc = vj[2 * n + 1];
        const double ef = safeExp(vbe / q.Vt), er = safeExp(vbc / q.Vt), el = safeExp(vbe / (q.Ne * q.Vt));
        const double iF = q.Is * (ef - 1.0), iR = q.Is * (er - 1.0);
        const double gF = q.Is * ef / q.Vt, gR = q.Is * er / q.Vt, gL = q.Ise * el / (q.Ne * q.Vt);
        const double early = 1.0 - vbc / q.Vaf;
        const double ic = (iF - iR) * early - iR / q.Br;
        const double ib = iF / q.Bf + q.Ise * (el - 1.0) + iR / q.Br;
        const double dic_be = gF * early;
        const double dic_bc = -gR * early - (iF - iR) / q.Vaf - gR / q.Br;
        const double dib_be = gF / q.Bf + gL;
        const double dib_bc = gR / q.Br;
        const int r0 = (int)(2 * n), r1 = r0 + 1;
        ij[r0] = ic + ib;
        ij[r1] = -ic;
        jac(r0, r0) = dic_be + dib_be;
        jac(r0, r1) = dic_bc + dib_bc;
        jac(r1, r0) = -dic_be;
        jac(r1, r1) = -dic_bc;
    }
    for (size_t n = 0; n < clamps.size(); ++n) {
        const ClampParams& q = clamps[n].p;
        const int r = nNpnPorts() + (int)n;
        const double eh = safeExp((vj[r] - q.vHigh) / q.Vt), el = safeExp((q.vLow - vj[r]) / q.Vt);
        ij[r] = q.Is * (eh - 1.0) - q.Is * (el - 1.0);
        jac(r, r) = q.Is * (eh + el) / q.Vt;
    }
}

// SPICE junction limiting for port k: per NPN junction, or for whichever clamp diode
// the step heads towards.
double DKCircuit::limitPort(int k, double target, double old) const {
    if (k < nNpnPorts()) {
        const Npn& q = npns[(size_t)(k / 2)];
        return pnjlim(target, old, q.p.Vt, q.vcrit);
    }
    const Clamp& c = clamps[(size_t)(k - nNpnPorts())];
    if (target > 0.5 * (c.p.vHigh + c.p.vLow))
        return c.p.vHigh + pnjlim(target - c.p.vHigh, old - c.p.vHigh, c.p.Vt, c.vcrit);
    return c.p.vLow - pnjlim(c.p.vLow - target, c.p.vLow - old, c.p.Vt, c.vcrit);
}

// MNA system matrix [[G, Nu^T], [Nu, 0]], plus one row and column per VCVS.
// Transient (size m): reactive elements as their trapezoidal conductances.
// DC (size m + number of inductors): capacitors open, gmin on every node, and each
// inductor an exact short with its own current unknown (row m, m+1, ... in reactive
// order), as SPICE does. A tiny resistance instead would make the matrix too badly
// conditioned next to the megohm bias resistors some circuits have.
void DKCircuit::stampSystem(Mat& M, bool dc, bool withVariable) const {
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
        if (withVariable || !r.variable) stampG(r.a, r.b, 1.0 / r.value);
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
}

void DKCircuit::prepare(double sampleRate, const std::vector<double>& dcSources) {
    fs = sampleRate;
    nx = (int)reactives.size();
    nu = (int)sources.size();
    nv = 2 * (int)npns.size() + (int)clamps.size();
    ny = (int)outputs.size();
    nr = (int)variableIds.size();
    m = numNodes + nu + (int)vcvss.size();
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
    i.assign(nv, 0.0);
    g.assign(nv, 0.0);
    J.assign(nv, nv);
    A.assign(nx, nx);
    B.assign(nx, nu);
    C.assign(nx, nv);
    D.assign(nv, nx);
    E.assign(nv, nu);
    F.assign(nv, nv);
    Dy.assign(ny, nx);
    Ey.assign(ny, nu);
    Fy.assign(ny, nv);
    potA.assign(nr, nr);
    LW.assign(rows, nr);
    newtonWork.assign(nv, nv);
    xNext.assign(nx, 0.0);

    buildBase();
    updateMatrices();
    solveDc(dcSources);
}

// Solves the system without the variable resistors for every excitation and
// projects the solutions; also the factors for adding the variable resistors.
void DKCircuit::buildBase() {
    Mat S;
    std::vector<double> sol(m);
    std::vector<int> piv;
    stampSystem(S, false, false);  // size m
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
        } else setIncidence(portA(c - nx - nu), portB(c - nx - nu));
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

// Woodbury: with the variable resistors as conductances diag(1/R) on incidences U,
//   P (S0 + U diag(1/R) U^T)^-1 Q = K0 - L (diag(R) + U^T S0^-1 U)^-1 Pr.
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
        for (int r = 0; r < nr; ++r)
            for (int c = 0; c < nr; ++c) {
                potA(r, c) = M0(r, c) + (r == c ? resistors[variableIds[r]].value : 0.0);
                W(r, c) = r == c ? 1.0 : 0.0;
            }
        if (!smallSolve(potA.data(), W.data(), nr, nr)) throw std::runtime_error("singular pot update");
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < nr; ++c) {
                double acc = 0.0;
                for (int k = 0; k < nr; ++k) acc += L(r, k) * W(k, c);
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

    auto z = [&](int l) { return reactives[l].inductor ? -1.0 : 1.0; };
    for (int r = 0; r < nx; ++r) {
        const double two = 2.0 * reactives[r].gx;
        for (int l = 0; l < nx; ++l) A(r, l) = two * K(r, l) * z(l) - (r == l ? z(r) : 0.0);
        for (int j = 0; j < nu; ++j) B(r, j) = two * K(r, nx + j);
        for (int q = 0; q < nv; ++q) C(r, q) = -two * K(r, nx + nu + q);
    }
    for (int r = 0; r < nv; ++r) {
        for (int l = 0; l < nx; ++l) D(r, l) = K(nx + r, l) * z(l);
        for (int j = 0; j < nu; ++j) E(r, j) = K(nx + r, nx + j);
        for (int q = 0; q < nv; ++q) F(r, q) = -K(nx + r, nx + nu + q);
    }
    for (int r = 0; r < ny; ++r) {
        for (int l = 0; l < nx; ++l) Dy(r, l) = K(nx + nv + r, l) * z(l);
        for (int j = 0; j < nu; ++j) Ey(r, j) = K(nx + nv + r, nx + j);
        for (int q = 0; q < nv; ++q) Fy(r, q) = -K(nx + nv + r, nx + nu + q);
    }
}

void DKCircuit::solveDc(const std::vector<double>& dcSources) {
    // DC network: capacitors open, inductors shorted. Its solution (node voltages,
    // source and inductor currents) is
    //   X = X0 + XF i,  with X0 = G^-1 [0; u; 0] and XF = -G^-1 Nn^T,
    // so the junction voltages obey v = p0 + Fdc i. Solve that small system with
    // the same limited Newton iteration as the per-sample solver.
    Mat G;
    std::vector<int> pv;
    stampSystem(G, true, true);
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
        if (portA(k)) col[portA(k) - 1] -= 1.0;
        if (portB(k)) col[portB(k) - 1] += 1.0;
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

    // Source stepping: ramp the supplies so each Newton solve starts near its solution.
    std::fill(v.begin(), v.end(), 0.0);
    std::vector<double> ps(nv);
    const int steps = 20;
    for (int s = 1; s <= steps; ++s) {
        for (int r = 0; r < nv; ++r) ps[r] = p0[r] * s / steps;
        if (!newtonSolve(ps.data(), Fdc, 500)) throw std::runtime_error("DC operating point did not converge");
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
    currents(v.data(), i.data(), J);
}

// Solves v = pp + FF i(v) for v (starting from the current v); leaves i = i(v).
bool DKCircuit::newtonSolve(const double* pp, const Mat& FF, int maxIterations) {
    for (iterations = 1; iterations <= maxIterations; ++iterations) {
        currents(v.data(), i.data(), J);
        // Residual g = pp + FF i - v; Jacobian FF * J - I (J is block diagonal).
        for (int r = 0; r < nv; ++r) {
            const double* fr = FF.row(r);
            g[r] = -dotAdd(pp[r] - v[r], fr, i.data(), nv);
            for (int c = 0; c < nv; ++c) {
                const int b0 = blockStart(c), b1 = b0 + blockSize(c);
                double w = r == c ? -1.0 : 0.0;
                for (int q = b0; q < b1; ++q) w += fr[q] * J(q, c);
                newtonWork(r, c) = w;
            }
        }
        if (!smallSolve(newtonWork.data(), g.data(), nv)) return false;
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
                const int b0 = blockStart(r), b1 = b0 + blockSize(r);
                for (int c = b0; c < b1; ++c) i[r] += J(r, c) * g[c];
            }
            return true;
        }
    }
    currents(v.data(), i.data(), J);
    return false;
}

void DKCircuit::process(const double* u, double* y) {
    for (int r = 0; r < nv; ++r) p[r] = dotAdd(dotAdd(0.0, D.row(r), x.data(), nx), E.row(r), u, nu);
    if (nv) newtonSolve(p.data(), F, 60);
    for (int r = 0; r < ny; ++r)
        y[r] = dotAdd(dotAdd(dotAdd(0.0, Dy.row(r), x.data(), nx), Ey.row(r), u, nu), Fy.row(r), i.data(), nv);
    for (int r = 0; r < nx; ++r) {
        const double next =
            dotAdd(dotAdd(dotAdd(0.0, A.row(r), x.data(), nx), B.row(r), u, nu), C.row(r), i.data(), nv);
        xNext[r] = next;
        // a variable inductor's voltage now (x' = 2 gx v + x), for setInductor()
        if (reactives[r].delta >= 0) reactives[r].vLast = (next - x[r]) / (2.0 * reactives[r].gx);
    }
    std::copy(xNext.begin(), xNext.end(), x.begin());
}

}  // namespace pedal

#include "DKCircuit.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace wah {

namespace {

// In-place LU decomposition with partial pivoting of an n x n row-major matrix.
bool luDecompose(std::vector<double>& a, std::vector<int>& piv, int n) {
    piv.resize(n);
    for (int k = 0; k < n; ++k) {
        int best = k;
        double bestAbs = std::abs(a[k * n + k]);
        for (int r = k + 1; r < n; ++r)
            if (std::abs(a[r * n + k]) > bestAbs) { best = r; bestAbs = std::abs(a[r * n + k]); }
        if (bestAbs == 0.0) return false;
        piv[k] = best;
        if (best != k)
            for (int c = 0; c < n; ++c) std::swap(a[k * n + c], a[best * n + c]);
        const double inv = 1.0 / a[k * n + k];
        for (int r = k + 1; r < n; ++r) {
            const double f = (a[r * n + k] *= inv);
            if (f != 0.0)
                for (int c = k + 1; c < n; ++c) a[r * n + c] -= f * a[k * n + c];
        }
    }
    return true;
}

// luDecompose swaps whole rows, multipliers included, so the multipliers are in the
// final row order: apply every interchange to b first, then substitute.
void luSolve(const std::vector<double>& lu, const std::vector<int>& piv, int n, double* b) {
    for (int k = 0; k < n; ++k) std::swap(b[k], b[piv[k]]);
    for (int k = 0; k < n; ++k)
        for (int r = k + 1; r < n; ++r) b[r] -= lu[r * n + k] * b[k];
    for (int k = n - 1; k >= 0; --k) {
        for (int c = k + 1; c < n; ++c) b[k] -= lu[k * n + c] * b[c];
        b[k] /= lu[k * n + k];
    }
}

// Small dense solve (Gaussian elimination, partial pivoting) of a x = b for
// nrhs right-hand sides stored row-major in b (n x nrhs). a is destroyed.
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

double safeExp(double x) { return std::exp(std::min(x, 80.0)); }

constexpr double kOpen = 1e30;  // ohms: a variable inductor's difference resistor when there is none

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

void DKCircuit::addNpn(int c, int b, int e, const NpnParams& p) {
    npns.push_back({c, b, e, p, p.Vt * std::log(p.Vt / (std::sqrt(2.0) * p.Is))});
}

void DKCircuit::addClamp(int node, const ClampParams& p) {
    clamps.push_back({node, p, p.Vt * std::log(p.Vt / (std::sqrt(2.0) * p.Is))});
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

// Transistor currents. Ports per NPN: (vbe, vbc). Branch currents:
// b->e carries the emitter current, b->c carries minus the collector current.
//   ic = (iF - iR)(1 - vbc/Vaf) - iR/Br
//   ib = iF/Bf + Ise (exp(vbe/(Ne Vt)) - 1) + iR/Br
// Clamp ports (node to ground): i = Is (exp((v - vHigh)/Vt) - 1) - Is (exp((vLow - v)/Vt) - 1).
// jac is block diagonal (2x2 per NPN, 1x1 per clamp); only those entries are written.
void DKCircuit::currents(const double* vj, double* ij, double* jac) const {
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
        jac[r0 * nv + r0] = dic_be + dib_be;
        jac[r0 * nv + r1] = dic_bc + dib_bc;
        jac[r1 * nv + r0] = -dic_be;
        jac[r1 * nv + r1] = -dic_bc;
    }
    for (size_t n = 0; n < clamps.size(); ++n) {
        const ClampParams& q = clamps[n].p;
        const int r = nNpnPorts() + (int)n;
        const double eh = safeExp((vj[r] - q.vHigh) / q.Vt), el = safeExp((q.vLow - vj[r]) / q.Vt);
        ij[r] = q.Is * (eh - 1.0) - q.Is * (el - 1.0);
        jac[r * nv + r] = q.Is * (eh + el) / q.Vt;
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
int DKCircuit::stampSystem(std::vector<double>& M, bool dc, bool withVariable) const {
    int size = m;
    if (dc)
        for (const auto& r : reactives) size += r.inductor ? 1 : 0;
    M.assign((size_t)size * size, 0.0);
    auto stampG = [&](int a, int b, double g) {
        if (a) M[(a - 1) * size + (a - 1)] += g;
        if (b) M[(b - 1) * size + (b - 1)] += g;
        if (a && b) { M[(a - 1) * size + (b - 1)] -= g; M[(b - 1) * size + (a - 1)] -= g; }
    };
    auto stampBranch = [&](int row, int a, int b) {
        if (a) { M[row * size + a - 1] = 1.0; M[(a - 1) * size + row] = 1.0; }
        if (b) { M[row * size + b - 1] = -1.0; M[(b - 1) * size + row] = -1.0; }
    };
    for (const auto& r : resistors)
        if (withVariable || !r.variable) stampG(r.a, r.b, 1.0 / r.value);
    int branch = m;
    for (const auto& r : reactives) {
        if (!dc) stampG(r.a, r.b, r.gxBase);
        else if (r.inductor) stampBranch(branch++, r.a, r.b);
    }
    if (dc)
        for (int k = 0; k < numNodes; ++k) M[k * size + k] += 1e-12;
    for (size_t j = 0; j < sources.size(); ++j) stampBranch(numNodes + (int)j, sources[j].a, sources[j].b);
    // VCVS: its current enters op and leaves on; its row is v(op) - v(on) - gain (v(cp) - v(cn)) = 0.
    for (size_t j = 0; j < vcvss.size(); ++j) {
        const Vcvs& e = vcvss[j];
        const int row = numNodes + nu + (int)j;
        auto add = [&](int r, int c, double val) { M[(size_t)r * size + c] += val; };
        if (e.op) { add(row, e.op - 1, 1.0); add(e.op - 1, row, 1.0); }
        if (e.on) { add(row, e.on - 1, -1.0); add(e.on - 1, row, -1.0); }
        if (e.cp) add(row, e.cp - 1, -e.gain);
        if (e.cn) add(row, e.cn - 1, e.gain);
    }
    return size;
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
    if (nv > 8 || nx > 64 || nr > 8) throw std::invalid_argument("circuit too large for the scratch buffers");
    if ((int)dcSources.size() != nu) throw std::invalid_argument("dcSources size");

    const double T = 1.0 / fs;
    for (auto& r : reactives) {
        r.gx = r.gxBase = r.inductor ? T / (2.0 * r.value) : 2.0 * r.value / T;
        r.vLast = 0.0;
        if (r.delta >= 0) resistors[r.delta].value = kOpen;
    }

    x.assign(nx, 0.0); p.assign(nv, 0.0); v.assign(nv, 0.0); i.assign(nv, 0.0);
    J.assign((size_t)nv * nv, 0.0); g.assign(nv, 0.0);
    A.assign((size_t)nx * nx, 0.0); B.assign((size_t)nx * nu, 0.0); C.assign((size_t)nx * nv, 0.0);
    D.assign((size_t)nv * nx, 0.0); E.assign((size_t)nv * nu, 0.0); F.assign((size_t)nv * nv, 0.0);
    Dy.assign((size_t)ny * nx, 0.0); Ey.assign((size_t)ny * nu, 0.0); Fy.assign((size_t)ny * nv, 0.0);

    buildBase();
    updateMatrices();
    solveDc(dcSources);
}

// Solves the system without the variable resistors for every excitation and
// projects the solutions; also the factors for adding the variable resistors.
void DKCircuit::buildBase() {
    std::vector<double> S, sol(m);
    std::vector<int> piv;
    stampSystem(S, false, false);  // size m
    if (!luDecompose(S, piv, m)) throw std::runtime_error("singular circuit matrix");

    K0.assign((size_t)rows * cols, 0.0); K.assign((size_t)rows * cols, 0.0);
    L.assign((size_t)rows * nr, 0.0); Pr.assign((size_t)nr * cols, 0.0);
    M0.assign((size_t)nr * nr, 0.0); W.assign((size_t)nr * nr, 0.0);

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
        else if (c < nx + nu) { std::fill(sol.begin(), sol.end(), 0.0); sol[numNodes + c - nx] = 1.0; }
        else setIncidence(portA(c - nx - nu), portB(c - nx - nu));
        luSolve(S, piv, m, sol.data());
        for (int r = 0; r < rows; ++r) K0[r * cols + c] = rowProj(r);
        for (int k = 0; k < nr; ++k) Pr[k * cols + c] = varProj(k);
    }
    for (int k = 0; k < nr; ++k) {
        const auto& rr = resistors[variableIds[k]];
        setIncidence(rr.a, rr.b);
        luSolve(S, piv, m, sol.data());
        for (int r = 0; r < rows; ++r) L[r * nr + k] = rowProj(r);
        for (int j = 0; j < nr; ++j) M0[j * nr + k] = varProj(j);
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
        double a[64];
        for (int r = 0; r < nr; ++r)
            for (int c = 0; c < nr; ++c) {
                a[r * nr + c] = M0[r * nr + c] + (r == c ? resistors[variableIds[r]].value : 0.0);
                W[r * nr + c] = r == c ? 1.0 : 0.0;
            }
        if (!smallSolve(a, W.data(), nr, nr)) throw std::runtime_error("singular pot update");
        double LW[64 * 8];
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < nr; ++c) {
                double acc = 0.0;
                for (int k = 0; k < nr; ++k) acc += L[r * nr + k] * W[k * nr + c];
                LW[r * nr + c] = acc;
            }
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c) {
                double acc = K0[r * cols + c];
                for (int k = 0; k < nr; ++k) acc -= LW[r * nr + k] * Pr[k * cols + c];
                K[r * cols + c] = acc;
            }
    } else {
        K = K0;
    }

    auto k = [&](int r, int c) { return K[r * cols + c]; };
    auto z = [&](int l) { return reactives[l].inductor ? -1.0 : 1.0; };
    for (int r = 0; r < nx; ++r) {
        const double two = 2.0 * reactives[r].gx;
        for (int l = 0; l < nx; ++l) A[r * nx + l] = two * k(r, l) * z(l) - (r == l ? z(r) : 0.0);
        for (int j = 0; j < nu; ++j) B[r * nu + j] = two * k(r, nx + j);
        for (int q = 0; q < nv; ++q) C[r * nv + q] = -two * k(r, nx + nu + q);
    }
    for (int r = 0; r < nv; ++r) {
        for (int l = 0; l < nx; ++l) D[r * nx + l] = k(nx + r, l) * z(l);
        for (int j = 0; j < nu; ++j) E[r * nu + j] = k(nx + r, nx + j);
        for (int q = 0; q < nv; ++q) F[r * nv + q] = -k(nx + r, nx + nu + q);
    }
    for (int r = 0; r < ny; ++r) {
        for (int l = 0; l < nx; ++l) Dy[r * nx + l] = k(nx + nv + r, l) * z(l);
        for (int j = 0; j < nu; ++j) Ey[r * nu + j] = k(nx + nv + r, nx + j);
        for (int q = 0; q < nv; ++q) Fy[r * nv + q] = -k(nx + nv + r, nx + nu + q);
    }
}

void DKCircuit::solveDc(const std::vector<double>& dcSources) {
    // DC network: capacitors open, inductors shorted. Its solution (node voltages,
    // source and inductor currents) is
    //   X = X0 + XF i,  with X0 = G^-1 [0; u; 0] and XF = -G^-1 Nn^T,
    // so the junction voltages obey v = p0 + Fdc i. Solve that small system with
    // the same limited Newton iteration as the per-sample solver.
    std::vector<double> G;
    std::vector<int> pv;
    const int md = stampSystem(G, true, true);
    if (!luDecompose(G, pv, md)) throw std::runtime_error("singular DC matrix");
    std::vector<double> X0(md, 0.0), XF((size_t)md * nv, 0.0), col(md), p0(nv), Fdc((size_t)nv * nv);

    for (int j = 0; j < nu; ++j) X0[numNodes + j] = dcSources[j];
    luSolve(G, pv, md, X0.data());
    for (int k = 0; k < nv; ++k) {
        std::fill(col.begin(), col.end(), 0.0);
        if (portA(k)) col[portA(k) - 1] -= 1.0;
        if (portB(k)) col[portB(k) - 1] += 1.0;
        luSolve(G, pv, md, col.data());
        for (int a = 0; a < md; ++a) XF[a * nv + k] = col[a];
    }
    for (int r = 0; r < nv; ++r) {
        p0[r] = proj(X0.data(), portA(r), portB(r));
        for (int k = 0; k < nv; ++k) {
            const double va = portA(r) ? XF[(portA(r) - 1) * nv + k] : 0.0;
            const double vb = portB(r) ? XF[(portB(r) - 1) * nv + k] : 0.0;
            Fdc[r * nv + k] = va - vb;
        }
    }

    // Source stepping: ramp the supplies so each Newton solve starts near its solution.
    std::fill(v.begin(), v.end(), 0.0);
    std::vector<double> ps(nv);
    const int steps = 20;
    for (int s = 1; s <= steps; ++s) {
        for (int r = 0; r < nv; ++r) ps[r] = p0[r] * s / steps;
        if (!newtonSolve(ps.data(), Fdc.data(), 500)) throw std::runtime_error("DC operating point did not converge");
    }
    std::vector<double> X(md);
    for (int a = 0; a < md; ++a) {
        double acc = X0[a];
        for (int k = 0; k < nv; ++k) acc += XF[a * nv + k] * i[k];
        X[a] = acc;
    }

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
    double jac[64];
    currents(v.data(), i.data(), jac);
}

// Solves v = pp + FF i(v) for v (starting from the current v); leaves i = i(v).
bool DKCircuit::newtonSolve(const double* pp, const double* FF, int maxIterations) {
    double* jac = J.data();
    double work[64];
    for (iterations = 1; iterations <= maxIterations; ++iterations) {
        currents(v.data(), i.data(), jac);
        // Residual g = pp + FF i - v; Jacobian FF * jac - I (jac is block diagonal).
        for (int r = 0; r < nv; ++r) {
            double acc = pp[r] - v[r];
            for (int k = 0; k < nv; ++k) acc += FF[r * nv + k] * i[k];
            g[r] = -acc;
            for (int c = 0; c < nv; ++c) {
                const int b0 = blockStart(c), b1 = b0 + blockSize(c);
                double w = r == c ? -1.0 : 0.0;
                for (int q = b0; q < b1; ++q) w += FF[r * nv + q] * jac[q * nv + c];
                work[r * nv + c] = w;
            }
        }
        if (!smallSolve(work, g.data(), nv)) return false;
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
                for (int c = b0; c < b1; ++c) i[r] += jac[r * nv + c] * g[c];
            }
            return true;
        }
    }
    currents(v.data(), i.data(), jac);
    return false;
}

void DKCircuit::process(const double* u, double* y) {
    for (int r = 0; r < nv; ++r) {
        double acc = 0.0;
        for (int k = 0; k < nx; ++k) acc += D[r * nx + k] * x[k];
        for (int k = 0; k < nu; ++k) acc += E[r * nu + k] * u[k];
        p[r] = acc;
    }
    if (nv) newtonSolve(p.data(), F.data(), 60);
    for (int r = 0; r < ny; ++r) {
        double acc = 0.0;
        for (int k = 0; k < nx; ++k) acc += Dy[r * nx + k] * x[k];
        for (int k = 0; k < nu; ++k) acc += Ey[r * nu + k] * u[k];
        for (int k = 0; k < nv; ++k) acc += Fy[r * nv + k] * i[k];
        y[r] = acc;
    }
    double xn[64];
    for (int r = 0; r < nx; ++r) {
        double acc = 0.0;
        for (int k = 0; k < nx; ++k) acc += A[r * nx + k] * x[k];
        for (int k = 0; k < nu; ++k) acc += B[r * nu + k] * u[k];
        for (int k = 0; k < nv; ++k) acc += C[r * nv + k] * i[k];
        xn[r] = acc;
        // a variable inductor's voltage now (x' = 2 gx v + x), for setInductor()
        if (reactives[r].delta >= 0) reactives[r].vLast = (acc - x[r]) / (2.0 * reactives[r].gx);
    }
    std::copy(xn, xn + nx, x.begin());
}

}  // namespace wah

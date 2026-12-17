// The dense matrix DKCircuit keeps its state-space system in, and the solvers and products it
// runs on it. Internal to the circuit solver.
#pragma once

#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace pedal::detail {

// Row-major matrix. assign() is the only call that allocates; copying one onto another of the
// same size does not (the plugin copies a whole engine on the audio thread).
class Mat {
public:
    void assign(int rows, int cols) {
        r = rows;
        c = cols;
        d.assign((size_t)rows * (size_t)cols, 0.0);
    }
    int rows() const { return r; }
    int cols() const { return c; }
    double& operator()(int row, int col) { return d[(size_t)row * (size_t)c + (size_t)col]; }
    double operator()(int row, int col) const { return d[(size_t)row * (size_t)c + (size_t)col]; }
    double* row(int i) { return d.data() + (size_t)i * (size_t)c; }
    const double* row(int i) const { return d.data() + (size_t)i * (size_t)c; }
    double* data() { return d.data(); }

private:
    std::vector<double> d;
    int r = 0, c = 0;
};

// x is exactly zero, of either sign: the solvers test pivots and multipliers exactly, on purpose,
// so -Wfloat-equal, which the plugins build with, is off for it.
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wfloat-equal"
#endif
inline bool isZero(double x) { return x == 0.0; }
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// In-place LU decomposition with partial pivoting of a square matrix.
inline bool luDecompose(Mat& a, std::vector<int>& piv) {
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
        if (isZero(bestAbs)) return false;
        piv[(size_t)k] = best;
        if (best != k)
            for (int c = 0; c < n; ++c) std::swap(a(k, c), a(best, c));
        const double inv = 1.0 / a(k, k);
        for (int r = k + 1; r < n; ++r) {
            const double f = (a(r, k) *= inv);
            if (!isZero(f))
                for (int c = k + 1; c < n; ++c) a(r, c) -= f * a(k, c);
        }
    }
    return true;
}

// luDecompose swaps whole rows, multipliers included, so the multipliers are in the
// final row order: apply every interchange to b first, then substitute.
inline void luSolve(const Mat& lu, const std::vector<int>& piv, double* b) {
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
inline bool smallSolve(double* a, double* b, int n, int nrhs) {
    for (int k = 0; k < n; ++k) {
        int best = k;
        for (int r = k + 1; r < n; ++r)
            if (std::abs(a[r * n + k]) > std::abs(a[best * n + k])) best = r;
        if (isZero(a[best * n + k])) return false;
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

// Gaussian elimination with partial pivoting of a (n x n, row-major) in place, in two halves so
// that the factors can be used again: factorOne() leaves the multipliers below the diagonal and
// the rows it swapped in piv, solveFactored() then solves a x = b for any b, in place. One of
// each does smallSolve's operations for one right-hand side, in the same order (the Newton step).
inline bool factorOne(double* a, int* piv, int n) {
    for (int k = 0; k < n; ++k) {
        double* ak = a + k * n;
        int best = k;
        for (int r = k + 1; r < n; ++r)
            if (std::abs(a[r * n + k]) > std::abs(a[best * n + k])) best = r;
        piv[k] = best;
        if (isZero(a[best * n + k])) return false;
        if (best != k)
            for (int c = 0; c < n; ++c) std::swap(ak[c], a[best * n + c]);
        for (int r = k + 1; r < n; ++r) {
            double* ar = a + r * n;
            const double f = ar[k] / ak[k];
            for (int c = k + 1; c < n; ++c) ar[c] -= f * ak[c];
            ar[k] = f;
        }
    }
    return true;
}

inline void solveFactored(const double* a, const int* piv, double* b, int n) {
    for (int k = 0; k < n; ++k)
        if (piv[k] != k) std::swap(b[k], b[piv[k]]);
    for (int k = 0; k < n; ++k)
        for (int r = k + 1; r < n; ++r) b[r] -= a[r * n + k] * b[k];
    for (int k = n - 1; k >= 0; --k) {
        const double* ak = a + k * n;
        double acc = b[k];
        for (int j = k + 1; j < n; ++j) acc -= ak[j] * b[j];
        b[k] = acc / ak[k];
    }
}

// acc plus the dot product of a and b over n elements, added in order.
inline double dotAdd(double acc, const double* a, const double* b, int n) {
    for (int k = 0; k < n; ++k) acc += a[k] * b[k];
    return acc;
}

// acc[r] += M's row r . b, for every row of M: dotAdd's sums, four rows at a time, so that the four
// chains of additions overlap (each row still adds in order: the same result).
inline void addProducts(const Mat& M, const double* b, double* acc) {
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

}  // namespace pedal::detail

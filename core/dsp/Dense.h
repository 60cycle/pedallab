// The dense matrix DKCircuit keeps its state-space system in, and the solvers and products it
// runs on it. Internal to the circuit solver.
#pragma once

#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

// In the body of a short sum over what a solve has just found, for GCC: the loop stays an element
// at a time. GCC would make a vector loop of it, which is no quicker through the sum (it multiplies
// two elements at once, but the additions still wait for each other) and loads b two elements in
// one piece, which the solve stored as two: a CPU passes a load the data of one store still on its
// way, not of two, and holds the load until both are in the cache. An empty assembly statement
// keeps a loop from GCC's vectorizer in every version (its pragma for that came with GCC 14; the
// Linux release is built with 11) and adds no instruction.
// Not for Clang: for Apple Silicon it makes vector loops of these sums too, and they round each
// product before adding it where its scalar loop fuses the two: without them, other bits.
#if defined(__GNUC__) && !defined(__clang__)
#define PEDALLAB_KEEP_SCALAR __asm__ volatile("")
#else
#define PEDALLAB_KEEP_SCALAR ((void)0)
#endif

namespace pedal::detail {

// Row-major matrix, its rows padded to whole groups of kGroup elements, so that a loop over a row can
// take a group at a time with no rest. assign() is the only call that allocates; copying one onto
// another of the same size does not (the plugin copies a whole engine on the audio thread).
class Mat {
public:
    static constexpr int kGroup = 4;
    static int padded(int cols) { return (cols + kGroup - 1) / kGroup * kGroup; }
    void assign(int rows, int cols) {
        r = rows;
        c = cols;
        w = padded(cols);
        d.assign((size_t)rows * (size_t)w, 0.0);
    }
    int rows() const { return r; }
    int cols() const { return c; }
    int width() const { return w; }  // a row's elements, padding included
    double& operator()(int row, int col) { return d[(size_t)row * (size_t)w + (size_t)col]; }
    double operator()(int row, int col) const { return d[(size_t)row * (size_t)w + (size_t)col]; }
    double* row(int i) { return d.data() + (size_t)i * (size_t)w; }
    const double* row(int i) const { return d.data() + (size_t)i * (size_t)w; }

private:
    std::vector<double> d;
    int r = 0, c = 0, w = 0;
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

// Twins. An x86-64 build runs on any CPU of that kind, so its vector code takes two doubles at a
// time (SSE2), where a CPU with AVX takes four. A kernel below with enough of them to take has a
// twin: a function compiled for a CPU with AVX (PEDALLAB_FOR_AVX), the kernel's own code inlined
// into it (PEDALLAB_INLINE: called, it would run as the build made it). The same operations on the
// same numbers in the same order, so the same results to the bit: AVX brings no fused
// multiply-add. GCC and Clang make such a function, the calling file's own (static), so that a
// plugin calls it directly, as it does that file's other functions. With another compiler, or
// for another kind of CPU, a twin is its kernel once more and hasAvx() is false.
#if defined(__GNUC__) && defined(__x86_64__)
#define PEDALLAB_FOR_AVX __attribute__((target("avx"))) static inline
#define PEDALLAB_INLINE __attribute__((always_inline)) inline
#else
#define PEDALLAB_FOR_AVX inline
#define PEDALLAB_INLINE inline
#endif

// Whether this CPU runs the twins. For whoever chooses between a kernel and its twin to ask
// once: the twin is a call where the kernel is inlined, worth it only from a size on.
inline bool hasAvx() {
#if defined(__GNUC__) && defined(__x86_64__)
    __builtin_cpu_init();
    return __builtin_cpu_supports("avx") != 0;
#else
    return false;
#endif
}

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

// Small dense solve (Gaussian elimination, partial pivoting) of a x = b in place for the columns
// of b. a is destroyed.
inline bool smallSolve(Mat& a, Mat& b) {
    const int n = a.rows(), nrhs = b.cols();
    for (int k = 0; k < n; ++k) {
        int best = k;
        for (int r = k + 1; r < n; ++r)
            if (std::abs(a(r, k)) > std::abs(a(best, k))) best = r;
        if (isZero(a(best, k))) return false;
        if (best != k) {
            for (int c = 0; c < n; ++c) std::swap(a(k, c), a(best, c));
            for (int c = 0; c < nrhs; ++c) std::swap(b(k, c), b(best, c));
        }
        for (int r = k + 1; r < n; ++r) {
            const double f = a(r, k) / a(k, k);
            for (int c = k; c < n; ++c) a(r, c) -= f * a(k, c);
            for (int c = 0; c < nrhs; ++c) b(r, c) -= f * b(k, c);
        }
    }
    for (int k = n - 1; k >= 0; --k) {
        for (int c = 0; c < nrhs; ++c) {
            double acc = b(k, c);
            for (int j = k + 1; j < n; ++j) acc -= a(k, j) * b(j, c);
            b(k, c) = acc / a(k, k);
        }
    }
    return true;
}

// Code for a size. A solve of a few unknowns is loops of a few passes each, and their counters,
// tests and branches are more than their arithmetic. A kernel marked PEDALLAB_SIZED is inlined into
// every call of it, so that a call with a size the compiler knows is code for that size alone: the
// same operations on the same numbers in the same order, with little of the loops' bookkeeping
// left. GCC and Clang inline it as told; another compiler does as it sees fit.
#if defined(__GNUC__)
#define PEDALLAB_SIZED __attribute__((always_inline)) inline
#else
#define PEDALLAB_SIZED inline
#endif
// In front of such a kernel's loop over the unknowns, for GCC: where it knows their number, up to
// 8, the loop becomes its passes one after the other. Left alone GCC finds that too much code: it
// keeps the loop and tests in every pass how far the loops inside go. It leaves a loop of a size
// it does not know as it is. Not for Clang, which would take that one eight passes at a time.
#if defined(__GNUC__) && !defined(__clang__)
#define PEDALLAB_UNROLL _Pragma("GCC unroll 8")
#else
#define PEDALLAB_UNROLL
#endif

// The end of a solve: b's elements from the last up, each less what those after it carry, over its
// row's diagonal. (`last`, the element just found, stays in a register: each waits for the one before.)
PEDALLAB_SIZED void backSubstitute(const double* const* row, double* b, int n) {
    double last = 0.0;
    PEDALLAB_UNROLL
    for (int k = n - 1; k >= 0; --k) {
        const double* rk = row[k];
        double acc = b[k];
        if (k + 1 < n) acc -= rk[k + 1] * last;
        for (int c = k + 2; c < n; ++c) acc -= rk[c] * b[c];
        b[k] = last = acc / rk[k];
    }
}

// Solves a x = b in place by Gaussian elimination with partial pivoting. row: pointers to a's n rows
// (a Mat's: where n is odd, their elements still go two at a time). They end up in the
// pivots' order, holding a's factors for solveAgain(): the multipliers below the diagonal, and from
// the diagonal on what was left. pivot: the row each step took, of those left; in, the last solve's,
// whose pivots are nearly always this one's too. Checking them first is quicker than searching: the
// CPU goes on with the division while it checks, where it has to wait for a search.
// This is its code, for any n: eliminate() is the one to call.
PEDALLAB_SIZED bool eliminateOf(double** row, int* pivot, double* b, int n) {
    PEDALLAB_UNROLL
    for (int k = 0; k < n; ++k) {
        int best = pivot[k] < n ? pivot[k] : k;
        double most = std::abs(row[best][k]);
        int asLarge = 0;
        for (int r = k; r < n; ++r) asLarge += std::abs(row[r][k]) >= most;
        if (asLarge != 1) {  // not the largest alone: the first of the largest
            best = k;
            most = std::abs(row[k][k]);
            for (int r = k + 1; r < n; ++r)
                if (const double x = std::abs(row[r][k]); x > most) {
                    best = r;
                    most = x;
                }
        }
        pivot[k] = best;
        if (isZero(most)) return false;
        std::swap(row[k], row[best]);
        std::swap(b[k], b[best]);
        const double* rk = row[k];
        for (int r = k + 1; r < n; ++r) {
            double* rr = row[r];
            if (isZero(rr[k])) continue;
            const double f = rr[k] / rk[k];
            for (int c = (k + 1) & ~1; c < n; c += 2) {
                const double x0 = rr[c] - f * rk[c], x1 = rr[c + 1] - f * rk[c + 1];
                rr[c] = x0;
                rr[c + 1] = x1;
            }
            rr[k] = f;
            b[r] -= f * b[k];
        }
    }
    backSubstitute(row, b, n);
    return true;
}

// eliminateOf(), a system of up to 8 unknowns by the code for its size (PEDALLAB_SIZED). That is what
// a Newton step of a circuit of few ports, or of one with tubes, solves in every iteration.
// No size from 10 on may have code of its own: on Apple Silicon the back substitution's sums would
// come out in other bits. Clang's loop for them takes eight products at a time, each rounded on its
// own, and fuses only the ones left over with their subtraction, as the code for a size does every
// one. A system of up to 9 unknowns has no sum of eight.
inline bool eliminate(double** row, int* pivot, double* b, int n) {
    switch (n) {
    case 1: return eliminateOf(row, pivot, b, 1);
    case 2: return eliminateOf(row, pivot, b, 2);
    case 3: return eliminateOf(row, pivot, b, 3);
    case 4: return eliminateOf(row, pivot, b, 4);
    case 5: return eliminateOf(row, pivot, b, 5);
    case 6: return eliminateOf(row, pivot, b, 6);
    case 7: return eliminateOf(row, pivot, b, 7);
    case 8: return eliminateOf(row, pivot, b, 8);
    default: return eliminateOf(row, pivot, b, n);
    }
}

// Solves a x = b for another b, in place, with the rows eliminate() left; b in their order.
inline void solveAgain(const double* const* row, double* b, int n) {
    for (int r = 1; r < n; ++r) {
        const double* rr = row[r];
        double acc = b[r];
        for (int c = 0; c < r; ++c) {
            acc -= rr[c] * b[c];
            PEDALLAB_KEEP_SCALAR;
        }
        b[r] = acc;
    }
    backSubstitute(row, b, n);
}

// acc plus the dot product of a and b over n elements, added in order.
inline double dotAdd(double acc, const double* a, const double* b, int n) {
    for (int k = 0; k < n; ++k) {
        acc += a[k] * b[k];
        PEDALLAB_KEEP_SCALAR;
    }
    return acc;
}

// The dot product of a and b over n elements, a few: up to three written out, where a loop's
// bookkeeping costs more than its sums.
inline double smallDot(const double* a, const double* b, int n) {
    switch (n) {
    case 1: return a[0] * b[0];
    case 2: return a[0] * b[0] + a[1] * b[1];
    case 3: return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    default: return dotAdd(0.0, a, b, n);
    }
}

// minusDots()'s sums over the elements k... of the rows, from m on. a's elements are loaded before
// the loop, each by itself, and stay in registers: read in the loop, GCC loads two in one piece, and
// they are slopes that have just been stored one at a time (PEDALLAB_KEEP_SCALAR says why that is
// slow).
template <int... k>
inline void minusPairs(std::integer_sequence<int, k...>, const double* m, int stride, const int* rows, int n,
                       const double* a, double* out) {
    const double f[] = {a[k]...};
    for (int r = 0; r < n; r += 2) {
        const double* m0 = m + (size_t)rows[r] * (size_t)stride;
        const double* m1 = m + (size_t)rows[r + 1] * (size_t)stride;
        const double x0 = -(... + (f[k] * m0[k])), x1 = -(... + (f[k] * m1[k]));
        out[r] = x0;
        out[r + 1] = x1;
    }
}

// out = for each of the n rows of M that `rows` lists, minus the smallDot() of a's size elements, one
// to three, and the row's from column c on. Two rows at a time: n is even.
inline void minusDots(const Mat& M, const int* rows, int n, int c, int size, const double* a, double* out) {
    switch (size) {
    case 1: return minusPairs(std::make_integer_sequence<int, 1>{}, M.row(0) + c, M.width(), rows, n, a, out);
    case 2: return minusPairs(std::make_integer_sequence<int, 2>{}, M.row(0) + c, M.width(), rows, n, a, out);
    default: return minusPairs(std::make_integer_sequence<int, 3>{}, M.row(0) + c, M.width(), rows, n, a, out);
    }
}

// Whether one of a's n elements is above `limit` in size; a few: up to three written out, like
// smallDot()'s sums.
inline bool anyAbove(const double* a, int n, double limit) {
    switch (n) {
    case 1: return std::abs(a[0]) > limit;
    case 2: return std::abs(a[0]) > limit || std::abs(a[1]) > limit;
    case 3: return std::abs(a[0]) > limit || std::abs(a[1]) > limit || std::abs(a[2]) > limit;
    default:
        for (int k = 0; k < n; ++k)
            if (std::abs(a[k]) > limit) return true;
        return false;
    }
}

// The largest of M's elements, in size.
inline double maxAbs(const Mat& M) {
    double most = 0.0;
    for (int r = 0; r < M.rows(); ++r)
        for (int c = 0; c < M.cols(); ++c)
            if (const double x = std::abs(M(r, c)); x > most) most = x;
    return most;
}

// sumRows()'s sums for the columns c... from m on: a sum each, which the compiler keeps in registers
// (an array of them, in loops, it keeps in memory). They start from what out has (`onto`), or from
// +0.0: what out would have, cleared, with nothing to clear and nothing to load.
template <bool onto, int... c>
PEDALLAB_INLINE void sumColumns(std::integer_sequence<int, c...>, const double* m, int stride, int rows,
                                const double* b, double* out) {
    double sum[] = {(onto ? out[c] : 0.0)...};
    for (int k = 0; k < rows; ++k, m += stride) {
        const double f = b[k];
        if (isZero(f)) continue;
        ((sum[c] += f * m[c]), ...);
    }
    ((out[c] = sum[c]), ...);
}

// One pass over the rows for all the columns M has from c on, n at most. A row is whole groups (Mat),
// so they are n, a group fewer or fewer still, and each number has a pass of its own: a pass has as
// many sums as it was compiled for.
template <bool onto, int n>
PEDALLAB_INLINE void sumPass(const Mat& M, int c, const double* b, double* out) {
    if (M.width() - c == n)
        sumColumns<onto>(std::make_integer_sequence<int, n>{}, M.row(0) + c, M.width(), M.rows(), b, out + c);
    else if constexpr (n > Mat::kGroup) sumPass<onto, n - Mat::kGroup>(M, c, b, out);
}

// To each of M's columns its rows' elements times theirs of b, added in the rows' order: onto what
// out has (out += b M), or onto +0.0 (out = b M: what out cleared and then added to would have, to
// the bit). The sums go side by side, `most` columns to a pass, and those left over in one more. A
// sum's additions wait for each other but not for another sum's: the more columns a pass takes, the
// more of them are under way at once, where pass after pass each leaves most of the CPU's adders
// idle. `most`: as many as the CPU has registers for, with some to spare; more would go through
// memory. A row whose b is exactly 0 (the current of a clamp between its rails) adds nothing and is
// passed over. out: M.width() elements.
template <bool onto, int most>
PEDALLAB_INLINE void sumRows(const Mat& M, const double* b, double* out) {
    int c = 0;
    for (; c + most <= M.width(); c += most)
        sumColumns<onto>(std::make_integer_sequence<int, most>{}, M.row(0) + c, M.width(), M.rows(), b, out + c);
    sumPass<onto, most - Mat::kGroup>(M, c, b, out);
}

// sumRows() for a matrix of many columns, a function to call, and its twin: a pass's sums are in
// eight registers, of two each or of four.
template <bool onto>
void sumWideRows(const Mat& M, const double* b, double* out) { sumRows<onto, 16>(M, b, out); }
template <bool onto>
PEDALLAB_FOR_AVX void sumWideRowsAvx(const Mat& M, const double* b, double* out) { sumRows<onto, 32>(M, b, out); }

// subtractFromRows()'s sums for the columns c... from m on, in registers like sumColumns()'s: each
// starts from minus what out has.
template <int... c>
inline void subtractFromColumns(std::integer_sequence<int, c...>, const double* m, int stride, const int* rows, int n,
                                const double* b, double* out) {
    double sum[] = {-out[c]...};
    // Clang, left alone, takes two rows a pass here for arm64 and then rounds each product before
    // adding it, where the rows left over fuse the two, as a sum kept in memory always does: other
    // bits than before. Told to leave the loop as it is, it fuses every one.
#if defined(__clang__)
#pragma clang loop vectorize(disable) interleave(disable)
#endif
    for (int k = 0; k < n; ++k) {
        const double f = b[k];
        const double* row = m + (size_t)rows[k] * (size_t)stride;
        ((sum[c] += f * row[c]), ...);
    }
    ((out[c] = sum[c]), ...);
}

// out = b M - out over the n rows of M that `rows` lists: to minus what each column has, its listed
// rows' elements times theirs of b, added in the list's order. Every one of them, a zero b's too:
// passed over, as sumRows() does, it could leave a zero of the other sign. The sums go side by side,
// eight at a time, and stay in registers from the first row to the last: kept in out, each addition
// would wait for the last one's store to come back. out: M.width() elements.
inline void subtractFromRows(const Mat& M, const int* rows, int n, const double* b, double* out) {
    int c = 0;
    for (; c + 8 <= M.width(); c += 8)
        subtractFromColumns(std::make_integer_sequence<int, 8>{}, M.row(0) + c, M.width(), rows, n, b, out + c);
    if (c < M.width())
        subtractFromColumns(std::make_integer_sequence<int, Mat::kGroup>{}, M.row(0) + c, M.width(), rows, n, b,
                            out + c);
}

#undef PEDALLAB_FOR_AVX
#undef PEDALLAB_INLINE
#undef PEDALLAB_SIZED
#undef PEDALLAB_UNROLL
#undef PEDALLAB_KEEP_SCALAR

}  // namespace pedal::detail

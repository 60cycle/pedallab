// The dense matrix DKCircuit keeps its state-space system in, and the solvers and products it
// runs on it. Internal to the circuit solver.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "Divisor.h"

#if defined(__GNUC__) && defined(__x86_64__)
#include <immintrin.h>
#endif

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

// In front of a loop that adds products up in registers, for Clang: on Apple Silicon every product is
// then fused with its addition, as it is for a sum kept in memory. Left alone, Clang takes two or more
// at a time there and rounds each product before adding it: other bits.
#if defined(__clang__)
#define PEDALLAB_FUSED _Pragma("clang loop vectorize(disable) interleave(disable)")
#else
#define PEDALLAB_FUSED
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
    // Another shape, in the memory assign() made for a larger one. Its elements are for the caller to set.
    void reshape(int rows, int cols) {
        r = rows;
        c = cols;
        w = padded(cols);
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
// twin: a function compiled for a CPU with AVX and AVX2 (PEDALLAB_FOR_AVX; AVX2 spreads a number
// that is in a register over a vector in one instruction), the kernel's own code inlined
// into it (PEDALLAB_INLINE: called, it would run as the build made it). The same operations on the
// same numbers in the same order, so the same results to the bit: AVX brings no fused
// multiply-add. GCC and Clang make such a function, the calling file's own (static), so that a
// plugin calls it directly, as it does that file's other functions. With another compiler, or
// for another kind of CPU, a twin is its kernel once more and hasAvx() is false.
#if defined(__GNUC__) && defined(__x86_64__)
#define PEDALLAB_FOR_AVX __attribute__((target("avx2"))) static inline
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
    return __builtin_cpu_supports("avx2") != 0;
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

// backSubstitute() by pivots that eliminate() has only just found. It is one chain, half as long like this: an
// unknown waits neither for its division, whose divisor has long been there (sooner()), nor for the products
// whose factor is 0, up to half of them. Such a product would have taken a zero off: that changes no number, only
// the sign of a zero, which is of no account (as in a step by columns, below). Where a quotient was not the
// division's, or not finite, which `off` shows, backSubstitute() does it all again.
// Not where nothing comes sooner: there it is backSubstitute(), whose bits no other loop gives on Apple Silicon.
PEDALLAB_SIZED void backSubstituteSooner(const double* const* row, double* b, int n) {
    constexpr int kMost = 32;
    if (!kFused || n > kMost) return backSubstitute(row, b, n);
    double x[kMost], last = 0.0, off = 0.0;
    PEDALLAB_UNROLL
    for (int k = n - 1; k >= 0; --k) {
        const double* rk = row[k];
        double acc = b[k];
        if (k + 1 < n) acc -= rk[k + 1] * last;
        for (int c = k + 2; c < n; ++c)
            if (!isZero(rk[c])) acc -= rk[c] * x[c];
        x[k] = last = sooner(acc, untested(rk[k]), off);
    }
    if (off <= 0.0) [[likely]] std::copy_n(x, n, b);
    else backSubstitute(row, b, n);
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
    backSubstituteSooner(row, b, n);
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

// minusDots()'s sums over the elements k... of the rows, from column c on. a's elements are loaded
// before the loop, each by itself, and stay in registers: read in the loop, GCC loads two in one
// piece, and they are slopes that have just been stored one at a time (PEDALLAB_KEEP_SCALAR says why
// that is slow).
template <int... k>
inline void minusPairs(std::integer_sequence<int, k...>, const double* const* row, int n, int c, const double* a,
                       double* out) {
    const double f[] = {a[k]...};
    for (int r = 0; r < n; r += 2) {
        const double *m0 = row[r] + c, *m1 = row[r + 1] + c;
        const double x0 = -(... + (f[k] * m0[k])), x1 = -(... + (f[k] * m1[k]));
        out[r] = x0;
        out[r + 1] = x1;
    }
}

// out = for each of n rows (row: pointers to them), minus the smallDot() of a's size elements, one to
// three, and the row's from column c on. Two rows at a time: n is even.
inline void minusDots(const double* const* row, int n, int c, int size, const double* a, double* out) {
    switch (size) {
    case 1: return minusPairs(std::make_integer_sequence<int, 1>{}, row, n, c, a, out);
    case 2: return minusPairs(std::make_integer_sequence<int, 2>{}, row, n, c, a, out);
    default: return minusPairs(std::make_integer_sequence<int, 3>{}, row, n, c, a, out);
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

// out += J b over the ports from `from` up to `end`, all of devices of `size` ports: J has nothing but the
// devices' blocks, along its diagonal.
template <int size>
inline void addBlocks(const Mat& J, int from, int end, const double* b, double* out) {
    for (int k = from; k < end; k += size)
        for (int r = k; r < k + size; ++r) {
            double sum = out[r];
            for (int c = k; c < k + size; ++c) sum += J(r, c) * b[c];
            out[r] = sum;
            PEDALLAB_KEEP_SCALAR;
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

// The kinds of product sumRows() works out: what the sum of column c starts from, and where it ends.
// out = b M. From +0.0: what out would have, cleared, with nothing to clear and nothing to load.
struct SetTo {
    double* out;
    PEDALLAB_INLINE double start(int) const { return 0.0; }
    PEDALLAB_INLINE void end(int c, double sum) const { out[c] = sum; }
};
// out += b M.
struct AddTo {
    double* out;
    PEDALLAB_INLINE double start(int c) const { return out[c]; }
    PEDALLAB_INLINE void end(int c, double sum) const { out[c] = sum; }
};
// out = -((p - v) + b M): what v is over p + b M. The difference, the product and the sign in one
// pass: one after the other, each would load from out what the last had only just stored there.
struct Residual {
    const double *p, *v;
    double* out;
    PEDALLAB_INLINE double start(int c) const { return p[c] - v[c]; }
    PEDALLAB_INLINE void end(int c, double sum) const { out[c] = -sum; }
};

// out = x row + b M - out, for a number x that has only just been found and is still in a register: Every hands
// it to each column.
struct Every {
    double x;
    PEDALLAB_INLINE Every operator+(int) const { return *this; }
};
struct TakeFrom {
    Every every;
    const double* row;
    double* out;
    PEDALLAB_INLINE double start(int c) const { return -out[c] + every.x * row[c]; }
    PEDALLAB_INLINE void end(int c, double sum) const { out[c] = sum; }
};

// sumRows()'s sums for the columns c... from m on: a sum each, which the compiler keeps in registers
// (an array of them, in loops, it keeps in memory).
template <class Kind, int... c>
PEDALLAB_INLINE void sumColumns(std::integer_sequence<int, c...>, const double* m, int stride, int rows,
                                const double* b, const Kind& to) {
    double sum[] = {to.start(c)...};
    PEDALLAB_FUSED
    for (int k = 0; k < rows; ++k, m += stride) {
        const double f = b[k];
        ((sum[c] += f * m[c]), ...);
        PEDALLAB_KEEP_SCALAR;  // a row at a time: else GCC may take several and turn them into columns
    }
    (to.end(c, sum[c]), ...);
}

// One pass over the rows for all the columns M has from c on, n at most. A row is whole groups (Mat),
// so they are n, a group fewer or fewer still, and each number has a pass of its own: a pass has as
// many sums as it was compiled for.
template <class Kind, int n, class... Vectors>
PEDALLAB_INLINE void sumPass(const Mat& M, int c, const double* b, Vectors... to) {
    if (M.width() - c == n)
        sumColumns(std::make_integer_sequence<int, n>{}, M.row(0) + c, M.width(), M.rows(), b, Kind{(to + c)...});
    else if constexpr (n > Mat::kGroup) sumPass<Kind, n - Mat::kGroup>(M, c, b, to...);
}

// To each of M's columns its rows' elements times theirs of b, added in the rows' order, onto what the
// kind of product (SetTo, AddTo, ...) starts from. `to`: that kind's vectors, in its own order.
// The sums go side by side, `most` columns to a pass, and those left over in one more. A
// sum's additions wait for each other but not for another sum's: the more columns a pass takes, the
// more of them are under way at once, where pass after pass each leaves most of the CPU's adders
// idle. `most`: as many as the CPU has registers for, with some to spare; more would go through
// memory. A row whose b is exactly 0 (the current of a clamp between its rails) is added like the
// others: it changes no sum, but for the sign of a zero, and a test of every row for it would cost more
// than it saved. `to`: M.width() elements each.
template <class Kind, int most, class... Vectors>
PEDALLAB_INLINE void sumRows(const Mat& M, const double* b, Vectors... to) {
    int c = 0;
    for (; c + most <= M.width(); c += most)
        sumColumns(std::make_integer_sequence<int, most>{}, M.row(0) + c, M.width(), M.rows(), b, Kind{(to + c)...});
    sumPass<Kind, most - Mat::kGroup>(M, c, b, to...);
}

// sumRows() for a matrix of many columns, a function to call, and its twin: a pass's sums are in
// eight registers, of two each or of four. The vectors come one by one, so in registers: a Kind of
// three would go through memory.
template <class Kind, class... Vectors>
void sumWideRows(const Mat& M, const double* b, Vectors... to) { sumRows<Kind, 16>(M, b, to...); }
template <class Kind, class... Vectors>
PEDALLAB_FOR_AVX void sumWideRowsAvx(const Mat& M, const double* b, Vectors... to) { sumRows<Kind, 32>(M, b, to...); }

// x, one lane of a vector just worked out, for a loop over lanes that takes it in each. GCC spreads such a lane
// over a vector by the instruction that swaps halves (vperm2f128, 3 cycles) after another one, and the solve waits
// for it. The empty assembly statement asks for the lane in a register of its own: getting it there and spreading
// it from there are instructions of one cycle. The statement gives a vector, of which x is the first: GCC 11 does
// not make vectors of sums whose factor comes from such a statement itself.
PEDALLAB_SIZED double alone(double x) {
#if defined(__GNUC__) && !defined(__clang__) && defined(__x86_64__)
    __m128d first;
    __asm__("" : "=x"(first) : "0"(x));
    return first[0];
#else
    return x;
#endif
}

// subtractFromRows()'s sums for the columns c..., counted from `from`, in registers like
// sumColumns()'s: each starts from minus what out has.
template <int... c>
inline void subtractFromColumns(std::integer_sequence<int, c...>, const double* const* row, int n, int from,
                                const double* b, double* out) {
    double sum[] = {-out[c]...};
    PEDALLAB_FUSED
    for (int k = 0; k < n; ++k) {
        const double f = alone(b[k]);  // else GCC may take some of the columns one or two at a time
        const double* rk = row[k] + from;
        ((sum[c] += f * rk[c]), ...);
    }
    ((out[c] = sum[c]), ...);
}

// out = b M - out over n rows (row: pointers to them) of `width` elements, a Mat's whole groups: to
// minus what each column has, its rows' elements times theirs of b, added in the rows' order. The sums
// go side by side, up to twelve in a pass over the rows (Surf 61 has as many), and stay in registers
// from the first row to the last: kept in out, each addition would wait for the last one's store to
// come back.
inline void subtractFromRows(const double* const* row, int n, int width, const double* b, double* out) {
    int c = 0;
    for (; c + 12 <= width; c += 12)
        subtractFromColumns(std::make_integer_sequence<int, 12>{}, row, n, c, b, out + c);
    if (width - c == 8) subtractFromColumns(std::make_integer_sequence<int, 8>{}, row, n, c, b, out + c);
    else if (c < width) subtractFromColumns(std::make_integer_sequence<int, Mat::kGroup>{}, row, n, c, b, out + c);
}

#if defined(__GNUC__) && defined(__x86_64__)
// DKCircuit::takeStep()'s loop over n ports, up to 64, for a CPU with AVX: four at a time, whatever their
// kinds. v moves by the step in g; `was`: where it was; largest: the largest step, in size. Returns, a bit
// each, the ports whose limit may still change where they went: those that movePorts() would not take as they
// are. least, from, high: what FewPorts has by those names. Every list is in whole fours, zeros after the
// last port (`least`: infinity).
// The steps are read one by one, as a solve has just stored them: a load of four at once would wait until
// they are all in the cache. The empty assembly statement keeps GCC from making one of each two.
PEDALLAB_FOR_AVX std::uint64_t moveByFours(int n, const double* g, const double* least, const double* from,
                                           const double* high, double* v, double* was, double& largest) {
    const auto two = [](const double* x) {
        __m128d first = _mm_load_sd(x);
        __asm__("" : "+x"(first));
        return _mm_loadh_pd(first, x + 1);
    };
    const __m256d sign = _mm256_set1_pd(-0.0);
    __m256d most = _mm256_setzero_pd();
    std::uint64_t asTheyAre = 0;
    for (int k = 0; k < n; k += 4) {
        const __m256d step = _mm256_setr_m128d(two(g + k), two(g + k + 2));
        const __m256d old = _mm256_loadu_pd(v + k), to = _mm256_add_pd(old, step);
        const __m256d size = _mm256_andnot_pd(sign, _mm256_sub_pd(to, old));
        const __m256d small = _mm256_cmp_pd(size, _mm256_loadu_pd(least + k), _CMP_LT_OQ);
        const __m256d inside = _mm256_and_pd(_mm256_cmp_pd(to, _mm256_loadu_pd(from + k), _CMP_GT_OQ),
                                             _mm256_cmp_pd(to, _mm256_loadu_pd(high + k), _CMP_NGT_UQ));
        asTheyAre |= (std::uint64_t)_mm256_movemask_pd(_mm256_or_pd(small, inside)) << k;
        most = _mm256_max_pd(_mm256_andnot_pd(sign, step), most);  // the second one where a step is not a number
        _mm256_storeu_pd(was + k, old);
        _mm256_storeu_pd(v + k, to);
    }
    largest = std::max(std::max(most[0], most[1]), std::max(most[2], most[3]));
    return ~asTheyAre & (~std::uint64_t{0} >> (64 - n));
}
#endif

// fn(r) for every lane r, from the four on that lane `from` is in. Four to a loop, which GCC makes vectors of.
// It is told to leave that loop a loop until then: unrolled with those around it (PEDALLAB_UNROLL), it stays a
// lane at a time.
template <int lanes, class Fn>
PEDALLAB_SIZED void eachLane(int from, Fn fn) {
    PEDALLAB_UNROLL
    for (int first = from & ~3; first < lanes; first += 4) {
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC unroll 1
#endif
        for (int r = first; r < first + 4; ++r) fn(r);
    }
}

// A chord step (DKCircuit::chordSolve()): the step from a residual by the factors that eliminate() has left of
// an earlier step's matrix, which is kept.
//
// It makes the sums of solveAgain() and dotAdd(), each in the same order, so the step is the same to the bit. But
// all steps with a kept matrix read its elements in the same order, and up to half of them are exactly 0. So
// ChordFactors::take() lays out the others in that order, once, and a step goes straight through them. A product
// that is left out would have taken a zero off: that changes no number, only the sign of a zero, which is of no
// account (as in a step by columns, below). With an infinite element it would be NaN; the chord steps end there
// either way.
//
// For x86-64, in a build that does not fuse a product into the sum that takes it: there a sum has the same bits
// however its loop is written. Not on Apple Silicon: Clang fuses the products there with their additions, but
// not all: it takes eight at a time, each rounded on its own, and fuses those left over. No other loop gives
// those bits, and a chord step there is solveAgain() and dotAdd() themselves.
#if (defined(__x86_64__) || defined(_M_X64)) && !defined(__FP_FAST_FMA)
inline constexpr bool kChordFactors = true;
#else
inline constexpr bool kChordFactors = false;
#endif

struct ChordFactors {
    struct Element { double factor = 0.0; std::ptrdiff_t at = 0; };  // of the unknown at x[at]
    // An unknown of the back substitution, from the last one up: its row's factors of the unknown found just
    // before it and of the one before that, where it has any, how many `others` it has, and where it goes in x.
    struct Unknown {
        double byLast = 0.0, byEarlier = 0.0;
        Divisor pivot;
        bool takesLast = false, takesEarlier = false;
        int others = 0, at = 0;
    };
    struct LeftOut { int port = 0, others = 0; };  // a port without a pivot, and how many `others` it has

    int live = 0, left = 0;        // how many ports have a pivot, and how many were left out of the elimination
    std::vector<int> order;        // for each pivot, the port whose row it is; in whole fours
    std::vector<double> below;     // the multipliers below the diagonal: four rows together, column by column
    std::vector<char> takesLast;   // for each of these rows, whether its multiplier of the row before is not 0
    std::vector<Unknown> unknowns;
    std::vector<Element> others;   // the unknowns', one after the other, then the left-out ports'
    std::vector<LeftOut> leftOut;
    // Where the left-out ports have many elements: their rows as columns, a column for each port from `first` on,
    // for their sums to go side by side; the first unknown's elements, the last one found, by themselves
    // (nearest). The unknowns are then in x by their pivots, else by their ports.
    bool together = false;
    int first = 0;
    std::vector<double> nearest;
    Mat beside;
    std::vector<int> ports;        // the unknowns' ports
    std::vector<double> found;     // what a step finds on its way

    // Room for n ports. It allocates; take() does not.
    void size(int n) {
        const size_t whole = (size_t)Mat::padded(n);
        order.assign(whole, 0);
        below.assign(whole * (whole + 4), 0.0);
        takesLast.assign(whole, 0);
        unknowns.assign(whole, {});
        others.assign(whole * whole, {});
        leftOut.assign(whole, {});
        nearest.assign(whole, 0.0);
        beside.assign(n, n);
        ports.assign(whole, 0);
        found.assign(whole, 0.0);
    }

    // The factors of `work`, which has a row for each of n ports: `count` pivots, in the rows of the ports that
    // `pivots` lists. columns: the ports of its unknowns, then those left out.
    void take(const Mat& work, const int* pivots, const int* columns, int count, int n) {
        live = count;
        left = n - live;
        std::copy_n(pivots, live, order.begin());
        std::copy_n(columns, live, ports.begin());
        const auto pivotRow = [&](int k) { return work.row(pivots[k]); };
        double* l = below.data();
        for (int r = 0; r < live; r += 4)  // past the last row: any port, multipliers of 0
            for (int c = 0; c < r + 3; ++c, l += 4)
                for (int k = 0; k < 4; ++k) l[k] = r + k < live && c < r + k ? pivotRow(r + k)[c] : 0.0;
        for (int r = 1; r < live; ++r) takesLast[(size_t)r] = !isZero(pivotRow(r)[r - 1]);

        // Each element is written, and the next one over it where it is zero: a test of each would be a branch
        // that the CPU cannot foresee.
        Element* e = others.data();
        const auto list = [&](const double* row, int from, bool byPort) {
            const Element* const start = e;
            for (int c = from; c < live; ++c) {
                *e = {row[c], byPort ? columns[c] : c};
                e += isZero(row[c]) ? 0 : 1;
            }
            return (int)(e - start);
        };
        int elements = 0;
        for (int d = live; d < n; ++d) {
            const double* row = work.row(columns[d]);
            elements += live - (int)std::count(row, row + live, 0.0);
        }
        together = elements > 2 * live;  // side by side they take a pass for each unknown, the work of two elements
        for (int k = live - 1; k >= 0; --k) {
            const double* row = pivotRow(k);
            Unknown& u = unknowns[(size_t)(live - 1 - k)];
            u.byLast = k + 1 < live ? row[k + 1] : 0.0;
            u.byEarlier = k + 2 < live ? row[k + 2] : 0.0;
            u.takesLast = !isZero(u.byLast);
            u.takesEarlier = !isZero(u.byEarlier);
            u.pivot = divisor(row[k]);
            u.others = list(row, k + 3, !together);
            u.at = together ? k : columns[k];
        }
        if (together) {
            // the first of its group, for g to have whole groups from it on; findLive() lists from the last down
            first = columns[n - 1] / Mat::kGroup * Mat::kGroup;
            beside.reshape(live - 1, n - first);
            for (int r = first; r < Mat::padded(n); ++r)
                for (int a = 0; a < live; ++a)
                    (a ? beside.row(a - 1) : nearest.data())[r - first] = r < n ? work(r, a) : 0.0;
        } else {
            for (int d = live; d < n; ++d)
                leftOut[(size_t)(d - live)] = {columns[d], list(work.row(columns[d]), 0, true)};
        }
    }
};

// Four numbers side by side: for GCC and Clang a vector of the CPU's, or two. takeOff(): from each of s one of
// the four at l, times x.
#if defined(__GNUC__)
using Four = double __attribute__((vector_size(32)));
PEDALLAB_INLINE void takeOff(Four& s, const double* l, double x) {
    using Loose = double __attribute__((vector_size(32), aligned(8), may_alias));
    s -= *(const Loose*)l * x;
}
#else
struct Four {
    double lane[4];
    double operator[](int k) const { return lane[k]; }
};
inline void takeOff(Four& s, const double* l, double x) {
    for (int k = 0; k < 4; ++k) s.lane[k] -= l[k] * x;
}
#endif

// The step from the residual in g, left in g: the forward and the back substitution, then the left-out ports,
// whose rows say -their step + the unknowns' = their residual.
//
// Read back from memory, a number that has only just been stored comes out late: it takes a CPU about as long
// as a product and a subtraction. So the forward substitution goes four rows at a time and has the last four
// found in registers, the back substitution the last two: a row waits for the last one or, where that needed
// no others itself (in the Phase 90 every other does not), for the one before it. The forward substitution's
// rows wait for the row before them only where they take it (takesLast), and the back substitution has its
// first number from the register that the forward one left it in. Each of the four is stored as soon as it is
// found, before the next one's factors are read: stored together at the end, GCC makes one wide store of the
// four, and that waits for the last of them.
// most: as sumRows().
template <int most>
PEDALLAB_INLINE void chordStepBy(ChordFactors& m, double* g) {
    double* const y = m.found.data();
    const double* l = m.below.data();
    double x0 = 0.0, x1 = 0.0, x2 = 0.0, x3 = 0.0;
    for (int r = 0; r < m.live; r += 4) {
        const int* port = m.order.data() + r;
        const char* takesLast = m.takesLast.data() + r;
        Four s = {g[port[0]], g[port[1]], g[port[2]], g[port[3]]};
        for (int c = 0; c < r - 4; ++c, l += 4) takeOff(s, l, y[c]);
        if (r > 0) {
            takeOff(s, l, x0);
            takeOff(s, l + 4, x1);
            takeOff(s, l + 8, x2);
            takeOff(s, l + 12, x3);
            l += 16;
        }
        y[r] = x0 = s[0];
        x1 = s[1];
        if (takesLast[1]) x1 -= l[1] * x0;
        y[r + 1] = x1;
        x2 = s[2] - l[2] * x0;
        if (takesLast[2]) x2 -= l[6] * x1;
        y[r + 2] = x2;
        x3 = s[3] - l[3] * x0;
        x3 -= l[7] * x1;
        if (takesLast[3]) x3 -= l[11] * x2;
        y[r + 3] = x3;
        l += 12;
    }

    const int lane = m.live % 4;
    double acc = lane == 1 ? x0 : lane == 2 ? x1 : lane == 3 ? x2 : x3;  // the last row's
    double* const x = m.together ? y : g;
    const ChordFactors::Element* e = m.others.data();
    double last = 0.0, earlier = 0.0;
    const ChordFactors::Unknown* u = m.unknowns.data();
    for (int k = m.live - 1; k >= 0; --k, ++u) {
        if (k < m.live - 1) acc = y[k];
        if (u->takesLast) acc -= u->byLast * last;
        if (u->takesEarlier) acc -= u->byEarlier * earlier;
        for (const auto* end = e + u->others; e != end; ++e) acc -= e->factor * x[e->at];
        earlier = last;
        x[u->at] = last = over(acc, u->pivot);
    }

    if (m.together) {
        sumRows<TakeFrom, most>(m.beside, y + 1, Every{last}, m.nearest.data(), g + m.first);
        for (int a = 0; a < m.live; ++a) g[m.ports[(size_t)a]] = y[a];
    } else {
        for (int d = 0; d < m.left; ++d) {
            const auto [port, others] = m.leftOut[(size_t)d];
            double acc = -g[port];
            for (const auto* end = e + others; e != end; ++e) acc += e->factor * g[e->at];
            g[port] = acc;
        }
    }
}

// chordStepBy(), a function to call, and its twin.
inline void chordStep(ChordFactors& m, double* g) { chordStepBy<16>(m, g); }
PEDALLAB_FOR_AVX void chordStepAvx(ChordFactors& m, double* g) { chordStepBy<32>(m, g); }

// Newton's steps by columns: stepByColumns() for a circuit of a few ports, stepByMoving() for one with tubes.
// Solved by rows (DKCircuit's stepByVoltages() and stepByCurrents()), a step's matrix has a row for each port,
// and every part of the work is a loop over the ports with a few numbers in each. Here it is kept by columns, a
// number for each port, and a port is a lane of the CPU's vectors: a column is built, and a pivot's row taken
// off the others, two or four ports at a time. Each number comes from the same operations in the same order as
// by rows, so the step is the same to the bit.
//
// No pivot is searched for and no row is moved. The ports that take part and the pivots are those of the last
// step (StepOrder), as they nearly always are again. The slopes and the multipliers show where they are not:
// then they are mostly those of a step not long before (StepOrders), and else that step is solved by rows. The
// lanes are in the order of the pivots: the k-th is in lane k, a place the compiler knows. Its own multiplier
// is 1, so the lane takes itself off and is 0 from then on, its later multipliers too: none has to be left out.
//
// Only a zero can come out otherwise, with the other sign: by rows nothing is subtracted where the
// multiplier is 0, here a zero is, and -0 - -0 is +0. The sign of a zero decides the sign of other
// zeros and nothing else: no voltage, current or output is another number for it.

constexpr int kFewPorts = 8;  // the most that take part, and the most a circuit has for stepByColumns()

// A port's block: the ports of its element (a transistor's two), the first and how many. Their
// currents depend on each other's voltages, on no other port's.
struct PortBlock { int start, size; };

// A block is live, and in the elimination, where one of its slopes is above this in size (S).
constexpr double kLiveSlope = 1e-18;

// Newton has converged when no port's step is above this (V) and none was limited.
constexpr double kConverged = 1e-6;

constexpr double kInfinite = std::numeric_limits<double>::infinity();

// What a step solved by rows found, for the steps by columns after it.
struct StepOrder {
    static constexpr int kParts = 3;      // the most ports a block has, a pentode's
    static constexpr int kMostIdle = 32;  // the most slopes the ports left out may have
    bool byCurrents = false;   // for stepByMoving(), whose matrix is I - J F, not F J - I
    bool laid = false;         // lay() has been here since F last changed
    int count = 0;             // how many ports took part; 0: none, more than have lanes, or no step yet
    int port[kFewPorts] = {};  // which, in order: the columns
    int lane[kFewPorts] = {};  // each lane's: the same in the order of their pivots, then those left out
    // The slopes that tell which ports take part, by their places in J: of each that does its largest, and all
    // of those left out.
    int numSteep = 0, numIdle = 0, steep[kFewPorts] = {}, idle[kMostIdle] = {};
    // For each pivot, the largest a lane's multiplier may be, in size, for eliminate() to take the same one
    // again. That takes the first of the largest, the rows in the order that its swaps have left: a row after
    // the pivot's may have as large a number, a multiplier of 1; a row before it only a smaller one, at most
    // the last number under 1 (a quotient of two different numbers never rounds to 1). A port left out may
    // have any.
    alignas(32) double most[kFewPorts][kFewPorts] = {};
    // What each column is built from, by lane: the 1 or -1 of its own port, and the elements of F that the
    // slopes are multiplied with.
    alignas(32) double own[kFewPorts][kFewPorts] = {}, effect[kParts][kFewPorts][kFewPorts] = {};
    // Where those slopes are in J, for each column, or by currents for each lane, and where the voltages are that
    // these are the slopes by. A smaller block's last ones are elements outside of it, which are 0.
    int slope[kParts][kFewPorts] = {}, volt[kParts][kFewPorts] = {};

    // ports: the n that took part, in order, by a slope above `limit` of their own or of their block;
    // pivots: eliminate()'s, of the rows left each time.
    void keep(const Mat& F, const Mat& J, const PortBlock* blocks, const int* ports, const int* pivots, int n,
              double limit) {
        count = numSteep = numIdle = 0;
        if (n > kFewPorts) return;
        for (int p = 0, a = 0, others = n; p < J.rows(); ++p) {
            const auto [start, size] = blocks[p];
            const int first = p * J.width() + start;
            if (a < n && ports[a] == p) {
                port[a] = lane[a] = p;
                ++a;
                double largest = limit;
                for (int k = 0; k < size; ++k)
                    if (const double x = std::abs(J(p, start + k)); x > largest) {
                        largest = x;
                        steep[numSteep] = first + k;
                    }
                numSteep += largest > limit;
            } else {
                if (numIdle + size > kMostIdle) return;
                for (int k = 0; k < size; ++k) idle[numIdle++] = first + k;
                if (others < kFewPorts) lane[others++] = p;
            }
        }
        for (int k = 0; k < n; ++k) std::swap(lane[k], lane[pivots[k]]);
        int rows[kFewPorts];  // the rows' lanes, in the order at each pivot: from the last back, its swap undone
        for (int l = 0; l < kFewPorts; ++l) rows[l] = l;
        for (int k = n - 1; k >= 0; --k) {
            std::swap(rows[k], rows[pivots[k]]);
            for (int r = k; r < kFewPorts; ++r)
                most[k][rows[r]] = r < pivots[k] ? 1.0 - 0x1p-53 : r < n ? 1.0 : kInfinite;
        }
        count = n;
        lay(F, blocks);
    }

    // What the columns are built from, for F as it is now: again where a knob has moved.
    void lay(const Mat& F, const PortBlock* blocks) {
        laid = true;
        const int width = F.width();
        for (int c = 0; c < count; ++c)
            for (int l = 0; l < kFewPorts; ++l) own[c][l] = lane[l] != port[c] ? 0.0 : byCurrents ? 1.0 : -1.0;
        if (byCurrents) {
            for (int l = 0; l < kFewPorts; ++l) {
                const auto [start, size] = blocks[lane[l]];
                for (int k = 0; k < kParts; ++k) {
                    volt[k][l] = (start + k) % width;
                    slope[k][l] = lane[l] * width + volt[k][l];
                    for (int c = 0; c < count; ++c) effect[k][c][l] = k < size ? F(port[c], start + k) : 0.0;
                }
            }
        } else {
            for (int c = 0; c < count; ++c) {
                const auto [start, size] = blocks[port[c]];
                for (int k = 0; k < 2; ++k) {
                    slope[k][c] = k < size ? (start + k) * width + port[c] : start * width + (start + k) % width;
                    const double* f = F.row(k < size ? start + k : start);
                    for (int l = 0; l < width; ++l) effect[k][c][l] = f[lane[l]];
                }
            }
        }
    }

    // Whether the same ports take part, by the slopes j as they are now.
    bool samePorts(const double* j, double limit) const {
        const auto above = [&](int at) { return std::abs(j[at]) > limit; };
        return std::all_of(steep, steep + numSteep, above) && std::none_of(idle, idle + numIdle, above);
    }
};

// The orders of the last few steps that had one of their own: as a signal swings, a circuit goes back and forth
// between a few. A step by columns takes the last one's; where that is not its own, another() finds it.
struct StepOrders {
    static constexpr int kept = 4;
    int count = 0;  // the ports in last(); 0: the last step had none, or too many, or there was none yet
    StepOrder order[kept];
    int recent[kept] = {0, 1, 2, 3};  // their places in `order`, the last used first

    const StepOrder& last() const { return order[recent[0]]; }

    void use(int a) {
        std::rotate(recent, recent + a, recent + a + 1);
        count = last().count;
    }

    // Whether step(order) solves the step by an order other than the last: the first that does is the last from
    // here on. Only those whose ports are the ones that take part, by the slopes j, are tried: the pivots show
    // only in the step itself, and one in vain is lost time.
    template <class Step>
    bool another(const Mat& F, const double* j, const PortBlock* blocks, double limit, Step step) {
        for (int a = count > 0 ? 1 : 0; a < kept; ++a) {
            StepOrder& o = order[recent[a]];
            if (o.count == 0 || !o.samePorts(j, limit)) continue;
            if (!o.laid) o.lay(F, blocks);
            if (!step(o)) continue;
            use(a);
            return true;
        }
        return false;
    }

    // StepOrder::keep(), in place of the one not used for longest. A step without ports has no order, and
    // leaves those kept as they are.
    void keep(const Mat& F, const Mat& J, const PortBlock* blocks, const int* ports, const int* pivots, int n,
              double limit) {
        if (n == 0 || n > kFewPorts) {
            count = 0;
            return;
        }
        order[recent[kept - 1]].keep(F, J, blocks, ports, pivots, n, limit);
        use(kept - 1);
    }

    // F has changed: the last one is laid out again at once, the others if they are used again.
    void lay(const Mat& F, const PortBlock* blocks) {
        for (StepOrder& o : order) o.laid = false;
        if (count > 0) order[recent[0]].lay(F, blocks);
    }
};

// The n unknowns of a step, solved by columns: what the two kinds of step have in common.
template <int n>
struct Columns {
    static constexpr int kLanes = (n + 3) / 4 * 4;  // those that take part: n, in whole fours
    alignas(32) double a[kFewPorts][kFewPorts];     // the matrix, by column
    alignas(32) double f[kFewPorts][kFewPorts];     // each pivot's multipliers
    alignas(32) double over[kFewPorts];             // 1 for a lane that had one too large
    double u[kFewPorts][kFewPorts];                 // the pivots' rows, as their turn comes
    double x[kFewPorts];                            // the unknowns
    Divisor by[kFewPorts];                          // the pivots again, for back()
    double off = 0.0;                               // not 0: an unknown of back()'s is wrong (sooner())

    // eliminate(), column after column: the pivots before it are taken off it, then it is divided by its own,
    // which gives that one's multipliers.
    PEDALLAB_SIZED void eliminate(const StepOrder& o) {
        eachLane<kLanes>(0, [&](int r) { over[r] = 0.0; });
        PEDALLAB_UNROLL
        for (int c = 0; c < n; ++c) {
            PEDALLAB_UNROLL
            for (int k = 0; k < c; ++k) {
                const double y = u[k][c] = alone(a[c][k]);
                eachLane<kLanes>(k + 1, [&](int r) { a[c][r] = a[c][r] - f[k][r] * y; });
            }
            const double pivot = u[c][c] = alone(a[c][c]);
            if (c + 1 == n) break;
            eachLane<kLanes>(c + 1, [&](int r) {
                f[c][r] = a[c][r] / pivot;
                over[r] = std::abs(f[c][r]) <= o.most[c][r] ? over[r] : 1.0;  // a NaN too: a pivot of 0
            });
        }
    }

    // The pivots taken off the right-hand side b, and the last unknown.
    PEDALLAB_SIZED void forward(double* b) {
        PEDALLAB_UNROLL
        for (int c = 0; c + 1 < n; ++c) {
            const double y = x[c] = b[c];
            eachLane<kLanes>(c + 1, [&](int r) { b[r] = b[r] - f[c][r] * y; });
        }
        x[n - 1] = b[n - 1] / u[n - 1][n - 1];
        // The pivots' own divisions, for back(): here there is time for them. Each beside its pivot's column, they
        // would take the CPU's one divider from the columns' divisions, which wait for each other.
        PEDALLAB_UNROLL
        for (int k = n - 2; k >= 0; --k) by[k] = untested(u[k][k]);
    }

    // Whether the pivots are this step's too, asked once and here: the CPU does not wait for the answer, but
    // goes on. The last unknown comes first (it is not finite over a last pivot of 0): it takes all of the
    // work on b, which GCC would else put off until after the test, and so would the CPU.
    PEDALLAB_SIZED bool pivotsHold() const {
        double anyOver = 0.0;
        for (int r = 0; r < kLanes; ++r) anyOver += over[r];
        return std::isfinite(x[n - 1]) && !(anyOver > 0.0);
    }

    // Unknown k, from those after it: backSubstitute(). Each waits for the one before, but its pivot has long
    // been there.
    PEDALLAB_SIZED double back(int k) {
        double acc = x[k];
        PEDALLAB_FUSED
        for (int c = k + 1; c < n; ++c) {
            acc -= u[k][c] * x[c];
            PEDALLAB_KEEP_SCALAR;
        }
        return x[k] = sooner(acc, by[k], off);
    }
};

// A small circuit's ports, for its steps by columns.
struct FewPorts {
    int nv = 0;
    // Per port, where a step is taken as it is, whatever the port's limit (DKCircuit::movePorts()): where
    // it is under `least`, in size, or, a clamp's, where it ends above `from` and not above `high`.
    double least[kFewPorts] = {}, from[kFewPorts] = {}, high[kFewPorts] = {};
};

// How far a small circuit's step by columns got.
enum class Stepped {
    none,   // nowhere: the live ports or the pivots are not those of the order kept
    found,  // the step is in g, and v as it was: a port's limit may change its step
    moved,  // v has moved by the step
    last    // the same, and no port's step was above kConverged
};

// DKCircuit's residual(), stepByVoltages() and takeStep() in one, where n ports are live: the step of
// v = pp + F i from the voltages v, left in g, and v moved by it. i and J: the currents at v and their slopes,
// 0 outside the blocks. l: the lanes; F's and J's rows, pp, v and g have as many elements, zeros past port nv.
template <int n, int... l>
PEDALLAB_SIZED Stepped stepByColumns(std::integer_sequence<int, l...>, const StepOrder& o, const FewPorts& ports,
                                     const Mat& F, const Mat& J, const double* i, const double* pp, double* v,
                                     double* g) {
    constexpr int lanes = sizeof...(l);
    const double* j = J.row(0);
    Columns<n> by;
    alignas(32) double built[kFewPorts][kFewPorts];  // the matrix again, for the ports left out
    PEDALLAB_UNROLL
    for (int c = 0; c < n; ++c) {
        const double s0 = j[o.slope[0][c]], s1 = j[o.slope[1][c]];
        const double *own = o.own[c], *e0 = o.effect[0][c], *e1 = o.effect[1][c];
        eachLane<lanes>(0, [&](int r) { by.a[c][r] = built[c][r] = own[r] + e0[r] * s0 + e1[r] * s1; });
    }
    by.eliminate(o);

    // The residual, by itself: as one more column it would have to be there before the elimination.
    // Here it takes next to no time. The divisions above wait for each other, and a CPU works ahead
    // on this meanwhile; in front of them it would hold them up. It is of v, not of v's copy: GCC 11, which
    // builds the Linux release, stores that in two halves, and a load of the whole waits for both.
    alignas(32) double old[kFewPorts], rest[kFewPorts];
    eachLane<lanes>(0, [&](int r) { old[r] = v[r]; });
    sumColumns(std::make_integer_sequence<int, lanes>{}, F.row(0), lanes, ports.nv, i, Residual{pp, v, rest});
    alignas(32) double b[] = {rest[o.lane[l]]...};
    by.forward(b);
    if (!by.pivotsHold() || !o.samePorts(j, kLiveSlope)) [[unlikely]] return Stepped::none;

    // Port r's step is x, and its voltage moves on by it at once: the next currents wait for it. That is
    // right for nearly every step. Where the port's limit may change it, `largest`, the largest step in
    // size, comes out infinite, and v goes back to where it was.
    double largest = 0.0;
    const auto move = [&](int r, double x) {
        const double to = old[r] + x;
        v[r] = to;
        g[r] = x;
        const bool asItIs = std::abs(to - old[r]) < ports.least[r] || (to > ports.from[r] && !(to > ports.high[r]));
        largest = std::max(largest, asItIs ? std::abs(x) : kInfinite);
    };
    move(o.port[n - 1], by.x[n - 1]);
    PEDALLAB_UNROLL
    for (int k = n - 2; k >= 0; --k) move(o.port[k], by.back(k));
    if (!(by.off <= 0.0)) [[unlikely]] {
        eachLane<lanes>(0, [&](int r) { v[r] = old[r]; });
        return Stepped::none;
    }
    if (n < lanes && n < ports.nv) {  // the ports left out: minus the residual, and what the live ones' steps do
        alignas(32) double left[] = {-rest[o.lane[l]]...};
        PEDALLAB_UNROLL
        PEDALLAB_FUSED
        for (int c = 0; c < n; ++c) {
            const double x = by.x[c];
            eachLane<lanes>(n, [&](int r) { left[r] += built[c][r] * x; });
        }
        for (int a = n; a < ports.nv; ++a) move(o.lane[a], left[a]);
    }
    if (largest < kConverged) return Stepped::last;
    if (largest < kInfinite) return Stepped::moved;
    eachLane<lanes>(0, [&](int r) { v[r] = old[r]; });
    return Stepped::found;
}

// DKCircuit::stepByCurrents(), where n currents move: the step from the residual in g, left in g: di from
// (I - J F) di = -J g, then F di - g. False, and g as it was, where the currents that move (by a slope above
// `still`) or the pivots are not those of `o`. J: the slopes, 0 outside the blocks. l: the lanes, n in whole
// fours.
template <int n, int... l>
PEDALLAB_SIZED bool stepByMoving(std::integer_sequence<int, l...>, const StepOrder& o, const Mat& F, const Mat& J,
                                 double still, double* g) {
    constexpr int lanes = sizeof...(l);
    // The slopes and the voltages by lane, loaded one at a time, as they have just been stored
    // (PEDALLAB_KEEP_SCALAR says why).
    const double* j = J.row(0);
    alignas(32) const double s0[] = {j[o.slope[0][l]]...}, s1[] = {j[o.slope[1][l]]...}, s2[] = {j[o.slope[2][l]]...};
    alignas(32) const double g0[] = {g[o.volt[0][l]]...}, g1[] = {g[o.volt[1][l]]...}, g2[] = {g[o.volt[2][l]]...};
    Columns<n> by;
    alignas(32) double b[kFewPorts];  // the right-hand side
    PEDALLAB_UNROLL
    for (int c = 0; c < n; ++c) {
        const double *own = o.own[c], *e0 = o.effect[0][c], *e1 = o.effect[1][c], *e2 = o.effect[2][c];
        eachLane<lanes>(0, [&](int r) { by.a[c][r] = own[r] - (s0[r] * e0[r] + s1[r] * e1[r] + s2[r] * e2[r]); });
    }
    eachLane<lanes>(0, [&](int r) { b[r] = -(s0[r] * g0[r] + s1[r] * g1[r] + s2[r] * g2[r]); });
    by.eliminate(o);
    by.forward(b);
    if (!by.pivotsHold() || !o.samePorts(j, still)) [[unlikely]] return false;
    PEDALLAB_UNROLL
    for (int k = n - 2; k >= 0; --k) by.back(k);
    if (!(by.off <= 0.0)) [[unlikely]] return false;
    const double* row[kFewPorts];
    PEDALLAB_UNROLL
    for (int c = 0; c < n; ++c) row[c] = F.row(o.port[c]);
    subtractFromRows(row, n, F.width(), by.x, g);
    return true;
}

// The two, functions to call for each n, and their twins.
template <int n, int lanes>
Stepped smallStep(const StepOrder& o, const FewPorts& ports, const Mat& F, const Mat& J, const double* i,
                  const double* pp, double* v, double* g) {
    return stepByColumns<n>(std::make_integer_sequence<int, lanes>{}, o, ports, F, J, i, pp, v, g);
}
template <int n, int lanes>
PEDALLAB_FOR_AVX Stepped smallStepAvx(const StepOrder& o, const FewPorts& ports, const Mat& F, const Mat& J,
                                      const double* i, const double* pp, double* v, double* g) {
    return stepByColumns<n>(std::make_integer_sequence<int, lanes>{}, o, ports, F, J, i, pp, v, g);
}
template <int n>
bool movingStep(const StepOrder& o, const Mat& F, const Mat& J, double still, double* g) {
    return stepByMoving<n>(std::make_integer_sequence<int, (n + 3) / 4 * 4>{}, o, F, J, still, g);
}
template <int n>
PEDALLAB_FOR_AVX bool movingStepAvx(const StepOrder& o, const Mat& F, const Mat& J, double still, double* g) {
    return stepByMoving<n>(std::make_integer_sequence<int, (n + 3) / 4 * 4>{}, o, F, J, still, g);
}

#undef PEDALLAB_FUSED
#undef PEDALLAB_FOR_AVX
#undef PEDALLAB_INLINE
#undef PEDALLAB_SIZED
#undef PEDALLAB_UNROLL
#undef PEDALLAB_KEEP_SCALAR

}  // namespace pedal::detail

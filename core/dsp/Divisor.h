// Division by a number that is known long before what it divides: the same double in half the time.
//
// A division takes a CPU 13 cycles or so, a product 3 and a fused multiply-add 4, and the solver's longest
// chains are divisions that wait for each other. Many of their divisors are known beforehand: the pivots of
// a matrix that is kept. With 1 / d = high + low, high its first 53 bits and low the next, x / d is
// x high + (x low): the last product first, then the other one and the sum in one rounding.
//
// That is the double nearest to x / d, as a division gives, unless x / d lies closer to the middle between
// two doubles than the two errors made: those of low and of x low, together under 2^-106 for x and d from 1 to
// 2. With x = X 2^-52 and d = Y 2^-52 (X and Y whole), a quotient of 1 or more is further than that from any
// such middle, and one under 1 is too, unless X 2^54 is one more or one less than a multiple of Y. An even Y
// has no such X, an odd one has two that add up to Y, so that at most one of them is a double's (2^52 or
// more). divisor() tries that one. After N. Brisebarre, J.-M. Muller and S. K. Raina, "Accelerating correctly
// rounded floating-point division when the divisor is known in advance", IEEE Transactions on Computers 53
// (2004).
#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>

#if defined(__GNUC__) && defined(__x86_64__)
#define PEDALLAB_KNOWN_DIVISORS 1
#include <immintrin.h>
#else
#define PEDALLAB_KNOWN_DIVISORS 0
#endif

namespace pedal::detail {

#if PEDALLAB_KNOWN_DIVISORS
inline const bool kFused = [] {
    __builtin_cpu_init();
    return __builtin_cpu_supports("fma") != 0;
}();
#else
inline constexpr bool kFused = false;
#endif

struct Divisor {
    double by = 1.0;
    double high = 0.0, low = 0.0;  // 1 / by in two parts; both 0 where over() is to divide
};

// n of them, a lane of the CPU's vectors each.
template <int n>
struct Divisors {
    alignas(8 * n) double by[(std::size_t)n] = {}, high[(std::size_t)n] = {}, low[(std::size_t)n] = {};
    // Each is in two parts, or infinite: its parts 0 then give the 0 that a division gives.
    bool known = false;

    void set(int lane, const Divisor& d) {
        by[lane] = d.by, high[lane] = d.high, low[lane] = d.low;
        known = kFused;
        for (int l = 0; l < n; ++l) known = known && (std::abs(high[l]) > 0.0 || std::isinf(by[l]));
    }
};

#if PEDALLAB_KNOWN_DIVISORS

// a b + c in one rounding. An assembly statement, so that the function it is in need not be one for a CPU
// with fused multiply-adds: there GCC would fuse any product with the sum that takes it.
inline double fused(double a, double b, double c) {
    __asm__("vfmadd231sd %2, %1, %0" : "+x"(c) : "x"(a), "xm"(b));
    return c;
}

// x / d, to the bit. The quotient is divided for where the two parts are 0, and where it is so small that
// x low may have lost bits, is 0 (its sign could be wrong) or is not a number (as an infinite x can make it).
inline double over(double x, const Divisor& d) {
    const double quotient = fused(x, d.high, x * d.low);
    if (std::abs(quotient) >= 0x1p-900) [[likely]] return quotient;
    return x / d.by;
}

// Four of them side by side without over()'s look at the quotients. d: known, or they are 0.
__attribute__((target("avx2"), always_inline)) inline __m256d inTwoParts(__m256d x, const Divisors<4>& d) {
    __m256d q = x * _mm256_load_pd(d.low);
    __asm__("vfmadd231pd %2, %1, %0" : "+x"(q) : "x"(x), "m"(d.high));
    return q;
}

// Four of them for a caller to whom it does not matter if a tiny one has other last bits, or if that of an
// infinite x is not a number.
__attribute__((target("avx2"), always_inline)) inline __m256d quotient(__m256d x, const Divisors<4>& d) {
    if (d.known) [[likely]] return inTwoParts(x, d);
    return x / _mm256_load_pd(d.by);
}

// Four of them side by side. Where one has to be divided for, all four are.
__attribute__((target("avx2"), always_inline)) inline __m256d over(__m256d x, const Divisors<4>& d) {
    const __m256d q = inTwoParts(x, d);
    const __m256d size = _mm256_andnot_pd(_mm256_set1_pd(-0.0), q);
    const __m256d sound = _mm256_cmp_pd(size, _mm256_set1_pd(0x1p-900), _CMP_GE_OQ);
    if (_mm256_movemask_pd(sound) == 15) [[likely]] return q;
    return x / _mm256_load_pd(d.by);
}

__extension__ typedef unsigned __int128 Wide;

// d to divide by. One in sixty does not pass and stays a division.
inline Divisor divisor(double d) {
    const double size = std::abs(d);
    if (!kFused || !(size > 0x1p-100 && size < 0x1p100)) return {d};
    Divisor known{d, 1.0 / d};
    known.low = fused(-d, known.high, 1.0) / d;
    constexpr std::uint64_t one = std::uint64_t{1} << 52;
    const std::uint64_t Y = (std::bit_cast<std::uint64_t>(d) & (one - 1)) | one;
    if (Y & 1) {
        std::uint64_t v = (3 * Y) ^ 2;  // 1 / Y modulo 2^64: right in its last 5 bits, then in 10, 20, 40, 80
        for (int n = 0; n < 4; ++n) v *= 2 - Y * v;
        const std::uint64_t t = (0 - v) & (4 * one - 1);  // Y t + 1 is a multiple of 2^54
        std::uint64_t X = (std::uint64_t)(((Wide)Y * t + 1) >> 54);
        X = std::max(X, Y - X);
        if (X >= one && std::abs(over((double)X, known) - (double)X / d) > 0.0) return {d};
    }
    return known;
}

// d to divide by with sooner(), before there is time for divisor()'s test.
inline Divisor untested(double d) {
    if (!kFused) return {d};
    const double high = 1.0 / d;
    return {d, high, fused(-high, d, 1.0) * high};
}

// x / d, sooner than the CPU divides, which it does as well: `off` grows by how far the two are apart. That is
// 0 but for one quotient in 2^50 or so; where it is not, or not a number, the caller has to divide after all.
inline double sooner(double x, const Divisor& d, double& off) {
    if (!kFused) return x / d.by;
    const double quotient = fused(x, d.high, x * d.low);
    off += std::abs(quotient - x / d.by);
    return quotient;
}

#else

inline double over(double x, const Divisor& d) { return x / d.by; }
inline Divisor divisor(double d) { return {d}; }
inline Divisor untested(double d) { return {d}; }
inline double sooner(double x, const Divisor& d, double&) { return x / d.by; }

#endif

}  // namespace pedal::detail

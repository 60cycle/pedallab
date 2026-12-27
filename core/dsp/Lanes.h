// Numbers side by side, for equations that several devices of a kind go through at once
// (DKCircuit::bjtCurrents()). They are written once, for a Num: a double, for one device, a Two, for two, or
// a Quad, for four, a lane each.
#pragma once

#include <cstring>

#include "Divisor.h"

namespace pedal::detail {

// Two numbers. What is done to a Two is done to both at once, each with the bits it has by itself, and the
// CPU's one divider takes no longer over the two than over one. GCC and Clang have a type for it. Another
// compiler (MSVC) takes a double for a Two, and the devices one by one. So does GCC where a build may fuse a
// product into the sum that takes it (-mfma): in an expression of doubles it does that, in one of Twos not, and
// the two would round differently. Clang fuses both alike.
#if defined(__clang__) || (defined(__GNUC__) && !defined(__FP_FAST_FMA))
using Two = double __attribute__((vector_size(16)));
#else
using Two = double;
#endif

// Four numbers, for a function compiled for a CPU with AVX: only on x86-64 and with GCC, as Clang does not let a
// function for any CPU hand one on. Elsewhere no device goes by four.
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__) && !defined(__FP_FAST_FMA)
#define PEDALLAB_QUAD 1
using Quad = double __attribute__((vector_size(32)));
#else
#define PEDALLAB_QUAD 0
using Quad = double;
#endif

// How many numbers a Num has.
template <class Num> inline constexpr int kLanes = sizeof(Num) / sizeof(double);

// The Num of of(0), of(1) and so on, as many as it has.
template <class Num, class Of>
inline Num ofEach(const Of& of) {
    if constexpr (kLanes<Num> == 1) return of(0);
    else if constexpr (kLanes<Num> == 2) return Num{of(0), of(1)};
    else return Num{of(0), of(1), of(2), of(3)};
}

// The Num of the numbers at p.
template <class Num>
inline Num load(const double* p) {
    Num x;
    std::memcpy(&x, p, sizeof x);
    return x;
}

// The number a Num has in lane l.
template <class Num>
inline double lane(const Num& x, int l) {
    if constexpr (kLanes<Num> == 1) return x;
    else return x[l];
}

// x / d, for quotients that are 0 or far from tiny: a zero may have the other sign, and that of an infinite x may
// not be a number.
template <class Num>
inline Num quotient(Num x, const Divisors<kLanes<Num>>& d) {
#if PEDALLAB_KNOWN_DIVISORS
    if (d.known) [[likely]] {
        Num q = x * load<Num>(d.low);
        if constexpr (kLanes<Num> == 1) q = fused(x, d.high[0], q);
        else __asm__("vfmadd231pd %2, %1, %0" : "+x"(q) : "x"(x), "xm"(load<Num>(d.high)));
        return q;
    }
#endif
    return x / load<Num>(d.by);
}

}  // namespace pedal::detail

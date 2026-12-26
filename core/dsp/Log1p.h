// ln(1 + x) of four numbers at once, with the bits of the C library's log1p(): what exp4() is to exp()
// (Exp.h). hasLog1p4() tells whether it may be called.
//
// A tube's softplus ln(1 + e^x) takes a log1p() in every step of the solver. log1p4() works out four side by
// side, step by step as glibc's log1p() does on a CPU with AVX2 and fused multiply-adds, from version 2.39
// on. Each of the four is then the number that std::log1p() gives there, to the bit. An older glibc may have
// no such log1p() (Ubuntu 22.04's has not), and now and then another last bit: hasLog1p4() is false there.
//
// The algorithm and its constants are Sun's, in the order that glibc gave them (s_log1p.c):
//
//   Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
//
//   Developed at SunPro, a Sun Microsystems, Inc. business.
//   Permission to use, copy, modify, and distribute this software is freely granted, provided that this
//   notice is preserved.
//
//   Modified by Naohiko Shimizu/Tokai University, Japan 1997/08/25, for performance improvement on
//   pipelined processors.
#pragma once

#include <cmath>

#include "Exp.h"

#if PEDALLAB_EXP4

namespace pedal::detail {

// The library's own, one after the other.
__attribute__((target("avx2,fma"), noinline, cold)) static inline __m256d log1pOneByOne(__m256d x) {
    return _mm256_setr_pd(std::log1p(x[0]), std::log1p(x[1]), std::log1p(x[2]), std::log1p(x[3]));
}

// 1 + x is 1 + f, or from about sqrt(2) on 2 (1 + f), and with s = f / (2 + f) ln(1 + f) is
// f - f^2 / 2 + s (f^2 / 2 + R), R from a polynomial in s^2. Under 2^-29 it is x - x^2 / 2. The four take all
// of these ways, and each keeps its own. That holds for x from 0 to just under 1; where one of the four is
// not there, the library works out them all.
// As in exp4() every fused operation is written out. A product that GCC would fuse with the sums that take
// it goes through an empty assembly statement or a mask, which GCC does not look past.
// A function to call, the calling file's own (static), so that a plugin calls it directly.
__attribute__((target("avx2,fma"))) static inline __m256d log1p4(__m256d x) {
    // by the sign bit: a number under 0 and -0 have it, one that is too large or no number is given it
    const __m256d outside = _mm256_or_pd(x, _mm256_cmp_pd(x, _mm256_set1_pd(1.0 - 0x1p-18), _CMP_NLE_UQ));
    if (_mm256_movemask_pd(outside)) [[unlikely]] return log1pOneByOne(x);

    const __m256d one = _mm256_set1_pd(1.0);
    const __m256d large = _mm256_cmp_pd(x, _mm256_set1_pd(0x1.a827ap-2), _CMP_GE_OQ);
    const __m256d u = _mm256_add_pd(one, x);
    const __m256d f = _mm256_blendv_pd(x, _mm256_fmsub_pd(u, _mm256_set1_pd(0.5), one), large);
    // for the large ones ln2, in two parts, and to the second what the rounding of 1 + x left out
    const __m256d left = _mm256_div_pd(_mm256_sub_pd(x, _mm256_sub_pd(u, one)), u);
    const __m256d ln2 = _mm256_and_pd(large, _mm256_set1_pd(0x1.62e42feep-1));
    const __m256d ln2Rest = _mm256_and_pd(large, _mm256_add_pd(left, _mm256_set1_pd(0x1.a39ef35793c76p-33)));

    __m256d half = _mm256_mul_pd(_mm256_mul_pd(_mm256_set1_pd(0.5), f), f);  // f^2 / 2
    __asm__("" : "+x"(half));
    const __m256d s = _mm256_div_pd(f, _mm256_add_pd(_mm256_set1_pd(2.0), f));
    const __m256d z = _mm256_mul_pd(s, s), z2 = _mm256_mul_pd(z, z), z4 = _mm256_mul_pd(z2, z2);
    const __m256d c23 = _mm256_fmadd_pd(z, _mm256_set1_pd(0x1.2492494229359p-2), _mm256_set1_pd(0x1.999999997fa04p-2));
    const __m256d c45 = _mm256_fmadd_pd(z, _mm256_set1_pd(0x1.7466496cb03dep-3), _mm256_set1_pd(0x1.c71c51d8e78afp-3));
    const __m256d c67 = _mm256_fmadd_pd(z, _mm256_set1_pd(0x1.2f112df3e5244p-3), _mm256_set1_pd(0x1.39a09d078c69fp-3));
    __m256d R = _mm256_fmadd_pd(z, _mm256_set1_pd(0x1.5555555555593p-1), _mm256_mul_pd(z2, c23));
    R = _mm256_fmadd_pd(z4, c45, R);
    R = _mm256_fmadd_pd(_mm256_mul_pd(z2, z4), c67, R);
    const __m256d notTiny = _mm256_cmp_pd(x, _mm256_set1_pd(0x1p-29), _CMP_GE_OQ);
    const __m256d t = _mm256_and_pd(notTiny, _mm256_mul_pd(s, _mm256_add_pd(half, R)));
    return _mm256_sub_pd(ln2, _mm256_sub_pd(_mm256_sub_pd(half, _mm256_add_pd(t, ln2Rest)), f));
}

// Whether the library's log1p() is the one that log1p4() does. At these four the older one, which has no fused
// multiply-adds, has another last bit.
__attribute__((target("avx2,fma"))) static inline bool log1p4IsTheLibrarys() {
    __m256d x = _mm256_setr_pd(0x1.c6c621a9b8a72p-3, 0x1.dcf5972c0bdebp-2, 0x1.24e3da6ecea99p-1, 0x1.1ca250dd13febp-1);
    __asm__("" : "+x"(x));  // or the compiler would work out the library's here and now
    return _mm256_movemask_pd(_mm256_cmp_pd(log1p4(x), log1pOneByOne(x), _CMP_NEQ_UQ)) == 0;
}

}  // namespace pedal::detail

#endif

namespace pedal::detail {

// Whether log1p4() is there, this CPU runs it, and the C library's log1p() has its bits.
inline bool hasLog1p4() {
#if PEDALLAB_EXP4
    return hasExp4() && log1p4IsTheLibrarys();
#else
    return false;
#endif
}

}  // namespace pedal::detail

// tanh x and cosh x of four numbers at once, with the bits of the C library's tanh() and cosh(): what exp4()
// is to exp() (Exp.h). hasTanh4() tells whether they may be called.
//
// An OTA takes a tanh() in every step of the solver, and a cosh() for its slope. tanh4() and cosh4() work out
// four side by side, step by step as a newer glibc's do on a CPU with AVX2 and fused multiply-adds (Debian's
// 2.36 does). Each of the four is then the number that std::tanh() or std::cosh() gives there, to the bit. An
// older glibc has no expm1() for such a CPU, which both are made from (Ubuntu 22.04's 2.35 has not), and now
// and then another last bit: hasTanh4() is false there.
//
// The algorithm and its constants are Sun's, in the order that glibc gave them (s_tanh.c, e_cosh.c and
// s_expm1.c; Log1p.LICENSE.txt has the notice too):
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

// From here on (half of ln2, rounded up a little) expm1() takes a power of two out of e^x first, and cosh()
// goes by exp().
inline constexpr double kHalfLn2 = 0x1.62e43p-2;

__attribute__((target("avx2,fma"), always_inline)) inline __m256d abs4(__m256d x) {
    return _mm256_andnot_pd(_mm256_set1_pd(-0.0), x);
}

// The heart of expm1(), for x up to half of ln2 either way: with h = x^2 / 2, e^x - 1 is x - (x e - h) for
// this e, from a polynomial in h. As in exp4() every fused operation is written out. A product that GCC would
// fuse with the sum that takes it goes through an empty assembly statement, which GCC does not look past.
struct Expm1Terms { __m256d h, e; };
__attribute__((target("avx2,fma"), always_inline)) inline Expm1Terms expm1Terms(__m256d x) {
    const __m256d half = _mm256_mul_pd(_mm256_set1_pd(0.5), x), h = _mm256_mul_pd(x, half);
    const __m256d h2 = _mm256_mul_pd(h, h), h4 = _mm256_mul_pd(h2, h2);
    const __m256d q01 = _mm256_fmadd_pd(h, _mm256_set1_pd(-0x1.11111111110f4p-5), _mm256_set1_pd(1.0));
    const __m256d q23 = _mm256_fmadd_pd(h, _mm256_set1_pd(-0x1.4ce199eaadbb7p-14), _mm256_set1_pd(0x1.a01a019fe5585p-10));
    const __m256d q45 = _mm256_fmadd_pd(h, _mm256_set1_pd(-0x1.afdb76e09c32dp-23), _mm256_set1_pd(0x1.0cfca86e65239p-18));
    const __m256d r = _mm256_fmadd_pd(h4, q45, _mm256_fmadd_pd(h2, q23, q01));
    const __m256d t = _mm256_fnmadd_pd(r, half, _mm256_set1_pd(3.0));
    const __m256d under = _mm256_fnmadd_pd(x, t, _mm256_set1_pd(6.0));
    __m256d e = _mm256_mul_pd(_mm256_div_pd(_mm256_sub_pd(r, t), under), h);
    __asm__("" : "+x"(e));
    return {h, e};
}

// With t = e^a - 1, tanh |x| is 1 - 2 / (t + 2) for a = 2|x| from 1 on, and -t / (t + 2) for a = -2|x| below.
// a = k ln2 + r with a whole k, and e^a - 1 = 2^k (e^r - 1 + 1 - 2^-k), whose sums go one of three ways by k.
// The four take all of these ways, and each keeps its own. Where k is 0 for all four, as at most signals, there
// is one way, and a short one.
// A function to call, the calling file's own (static), so that a plugin calls it directly.
__attribute__((target("avx2,fma"))) static inline __m256d tanh4(__m256d x) {
    const __m256d one = _mm256_set1_pd(1.0), two = _mm256_set1_pd(2.0), minus = _mm256_set1_pd(-0.0);
    // from 22 on it is 1; min gives its second operand where either is not a number, so x stays one that is not
    const __m256d size = _mm256_min_pd(_mm256_set1_pd(22.0), abs4(x));
    const __m256d large = _mm256_cmp_pd(size, one, _CMP_GE_OQ);
    const __m256d down = _mm256_andnot_pd(large, minus);  // the sign of a and k
    const __m256d twice = _mm256_add_pd(size, size), a = _mm256_or_pd(twice, down);

    const __m256d whole = _mm256_cmp_pd(twice, _mm256_set1_pd(kHalfLn2), _CMP_LT_OQ);  // k is 0
    if (_mm256_movemask_pd(whole) == 0b1111) {
        const auto [h, e] = expm1Terms(a);
        const __m256d t = _mm256_sub_pd(a, _mm256_fmsub_pd(a, e, h));
        return _mm256_or_pd(abs4(_mm256_div_pd(t, _mm256_add_pd(t, two))), _mm256_and_pd(x, minus));
    }
    __m256d parts = _mm256_mul_pd(twice, _mm256_set1_pd(0x1.71547652b82fep0));  // 1 / ln2
    __asm__("" : "+x"(parts));
    const __m256d rounded = _mm256_round_pd(_mm256_add_pd(parts, _mm256_set1_pd(0.5)),
                                            _MM_FROUND_TO_ZERO | _MM_FROUND_NO_EXC);
    const __m256d k = _mm256_andnot_pd(whole, _mm256_or_pd(rounded, down));
    // ln2 in two parts, and what the rounding of r left out
    const __m256d high = _mm256_fnmadd_pd(k, _mm256_set1_pd(0x1.62e42feep-1), a);
    __m256d low = _mm256_mul_pd(k, _mm256_set1_pd(0x1.a39ef35793c76p-33));
    __asm__("" : "+x"(low));
    const __m256d r = _mm256_sub_pd(high, low);
    const __m256d left = _mm256_sub_pd(_mm256_sub_pd(high, r), low);

    const auto [h, e] = expm1Terms(r);
    // e^r - 1 is r - rest; where k is 0 nothing was left out, and h goes into the fused operation
    __m256d rest = _mm256_fmsub_pd(r, _mm256_sub_pd(e, left), _mm256_blendv_pd(left, h, whole));
    rest = _mm256_sub_pd(rest, _mm256_andnot_pd(whole, h));

    // 2^k and 2^-k: k added to a number so large that its low bits are then the exponent's
    const __m256d shift = _mm256_set1_pd(0x1.8p52 + 1023);
    const __m256d power = _mm256_castsi256_pd(_mm256_slli_epi64(_mm256_castpd_si256(_mm256_add_pd(shift, k)), 52));
    const __m256d inverse = _mm256_castsi256_pd(_mm256_slli_epi64(_mm256_castpd_si256(_mm256_sub_pd(shift, k)), 52));
    // k under -1: the 1 is taken off at the end. (So the library does over 56 too, where the tanh is 1 anyway.)
    const __m256d under = _mm256_cmp_pd(k, _mm256_set1_pd(-1.5), _CMP_LT_OQ);
    const __m256d over = _mm256_cmp_pd(k, _mm256_set1_pd(19.5), _CMP_GT_OQ);
    const __m256d near = _mm256_sub_pd(_mm256_sub_pd(one, _mm256_andnot_pd(under, inverse)), _mm256_sub_pd(rest, r));
    const __m256d far = _mm256_add_pd(_mm256_sub_pd(r, _mm256_add_pd(rest, inverse)), one);
    const __m256d t = _mm256_sub_pd(_mm256_mul_pd(_mm256_blendv_pd(near, far, over), power), _mm256_and_pd(under, one));

    const __m256d part = _mm256_div_pd(_mm256_blendv_pd(_mm256_xor_pd(t, minus), two, large), _mm256_add_pd(t, two));
    const __m256d result = _mm256_blendv_pd(part, _mm256_sub_pd(one, part), large);
    return _mm256_or_pd(abs4(result), _mm256_and_pd(x, minus));
}

// For x between -512 and 512. With t = e^|x| - 1, cosh x is 1 + t^2 / (2 (1 + t)) up to half of ln2, and
// e^|x| / 2 + 1 / (2 e^|x|) above.
__attribute__((target("avx2,fma"))) static inline __m256d cosh4(__m256d x) {
    const __m256d one = _mm256_set1_pd(1.0), half = _mm256_set1_pd(0.5), size = abs4(x);
    const __m256d small = _mm256_cmp_pd(size, _mm256_set1_pd(kHalfLn2), _CMP_LT_OQ);
    const auto [h, e] = expm1Terms(size);
    const __m256d t = _mm256_sub_pd(size, _mm256_fmsub_pd(size, e, h)), u = _mm256_add_pd(one, t);
    const __m256d square = _mm256_mul_pd(t, t), twice = _mm256_add_pd(u, u);
    if (_mm256_movemask_pd(small) == 0b1111) return _mm256_add_pd(one, _mm256_div_pd(square, twice));
    const __m256d power = exp4(size);
    const __m256d part = _mm256_div_pd(_mm256_blendv_pd(half, square, small), _mm256_blendv_pd(power, twice, small));
    return _mm256_add_pd(_mm256_blendv_pd(_mm256_mul_pd(half, power), one, small), part);
}

// Whether the library's tanh() and cosh() are the ones that tanh4() and cosh4() do. At these the older ones,
// which have no fused multiply-adds, have another last bit, and so has the number nearest to the true one.
__attribute__((target("avx2,fma"))) static inline bool tanh4IsTheLibrarys() {
    __m256d x = _mm256_setr_pd(0x1.4d79b799a84c9p-3, 0x1.dbd8cd0ce53b4p-3, 0x1.b33a1750c48bfp-1, 0x1.e9ae9025da9eep+0);
    __m256d y = _mm256_setr_pd(0x1.30f6f25e9798p-3, 0x1.90680306a5eb3p-4, 0x1.0563b495fff9ap-2, 0x1.5b4574c8bf536p-2);
    __asm__("" : "+x"(x), "+x"(y));  // or the compiler would work out the library's here and now
    const __m256d tanhs = _mm256_setr_pd(std::tanh(x[0]), std::tanh(x[1]), std::tanh(x[2]), std::tanh(x[3]));
    const __m256d coshs = _mm256_setr_pd(std::cosh(y[0]), std::cosh(y[1]), std::cosh(y[2]), std::cosh(y[3]));
    return _mm256_movemask_pd(_mm256_or_pd(_mm256_cmp_pd(tanh4(x), tanhs, _CMP_NEQ_UQ),
                                           _mm256_cmp_pd(cosh4(y), coshs, _CMP_NEQ_UQ))) == 0;
}

}  // namespace pedal::detail

#endif

namespace pedal::detail {

// Whether tanh4() and cosh4() are there, this CPU runs them, and the C library's have their bits.
inline bool hasTanh4() {
#if PEDALLAB_EXP4
    return hasExp4() && tanh4IsTheLibrarys();
#else
    return false;
#endif
}

}  // namespace pedal::detail

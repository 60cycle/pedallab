// x^y of four numbers at once, with the bits of the C library's pow(): what exp4() is to exp() (Exp.h, with
// hasExp4(), which tells whether either may be called, and the table of the powers of two, which both take).
//
// A tube's plate takes a pow() in every step of the solver. pow4() works out four side by side, step by
// step as glibc's pow() does on a CPU with AVX2 and fused multiply-adds (since version 2.28). Each of the
// four is then the number that std::pow() gives, to the bit.
//
// The algorithm, its constants and its table are those of Arm's Optimized Routines (math/pow.c and
// math/pow_log_data.c), which glibc's pow() is made from: Copyright (c) 2018-2020, Arm Limited, under the
// MIT licence (Exp.LICENSE.txt has its text).
#pragma once

#include <cmath>

#include "Exp.h"

#if PEDALLAB_EXP4

namespace pedal::detail {

// The numbers from 0x1.69555p-1 to twice that, in 128 parts. For each part, with c near its middle: 1 / c,
// of so few bits that z / c - 1 is exact for any z there; ln c; and what the rounding of ln c left out.
struct alignas(32) LogStep { double inverse, log, rest; };
inline constexpr LogStep kLogSteps[128] = {
    {0x1.6ap+0, -0x1.62c82f2b9c8p-2, 0x1.ab4242837568p-48}, {0x1.68p+0, -0x1.5d1bdbf5808p-2, -0x1.ca508d8e0f72p-46},
    {0x1.66p+0, -0x1.57677174558p-2, -0x1.362a4d5b6506dp-45}, {0x1.64p+0, -0x1.51aad872df8p-2, -0x1.684e49eb067d5p-49},
    {0x1.62p+0, -0x1.4be5f957778p-2, -0x1.41b6993293eep-47}, {0x1.6p+0, -0x1.4618bc21c6p-2, 0x1.3d82f484c84ccp-46},
    {0x1.5ep+0, -0x1.404308686a8p-2, 0x1.c42f3ed820b3ap-50}, {0x1.5cp+0, -0x1.3a64c556948p-2, 0x1.0b1c68651946p-45},
    {0x1.5ap+0, -0x1.347dd9a988p-2, 0x1.5594dd4c58092p-45}, {0x1.58p+0, -0x1.2e8e2bae12p-2, 0x1.67b1e99b72bd8p-45},
    {0x1.56p+0, -0x1.2895a13de88p-2, 0x1.5ca14b6cfb03fp-46}, {0x1.56p+0, -0x1.2895a13de88p-2, 0x1.5ca14b6cfb03fp-46},
    {0x1.54p+0, -0x1.22941fbcf78p-2, -0x1.65a242853da76p-46}, {0x1.52p+0, -0x1.1c898c16998p-2, -0x1.fafbc68e75404p-46},
    {0x1.5p+0, -0x1.1675cababa8p-2, 0x1.f1fc63382a8fp-46}, {0x1.4ep+0, -0x1.1058bf9ae48p-2, -0x1.6a8c4fd055a66p-45},
    {0x1.4cp+0, -0x1.0a324e2739p-2, -0x1.c6bee7ef4030ep-47}, {0x1.4ap+0, -0x1.0402594b4dp-2, -0x1.036b89ef42d7fp-48},
    {0x1.4ap+0, -0x1.0402594b4dp-2, -0x1.036b89ef42d7fp-48}, {0x1.48p+0, -0x1.fb9186d5e4p-3, 0x1.d572aab993c87p-47},
    {0x1.46p+0, -0x1.ef0adcbdc6p-3, 0x1.b26b79c86af24p-45}, {0x1.44p+0, -0x1.e27076e2afp-3, -0x1.72f4f543fff1p-46},
    {0x1.42p+0, -0x1.d5c216b4fcp-3, 0x1.1ba91bbca681bp-45}, {0x1.4p+0, -0x1.c8ff7c79aap-3, 0x1.7794f689f8434p-45},
    {0x1.4p+0, -0x1.c8ff7c79aap-3, 0x1.7794f689f8434p-45}, {0x1.3ep+0, -0x1.bc286742d9p-3, 0x1.94eb0318bb78fp-46},
    {0x1.3cp+0, -0x1.af3c94e80cp-3, 0x1.a4e633fcd9066p-52}, {0x1.3ap+0, -0x1.a23bc1fe2bp-3, -0x1.58c64dc46c1eap-45},
    {0x1.3ap+0, -0x1.a23bc1fe2bp-3, -0x1.58c64dc46c1eap-45}, {0x1.38p+0, -0x1.9525a9cf45p-3, -0x1.ad1d904c1d4e3p-45},
    {0x1.36p+0, -0x1.87fa06520dp-3, 0x1.bbdbf7fdbfa09p-45}, {0x1.34p+0, -0x1.7ab890210ep-3, 0x1.bdb9072534a58p-45},
    {0x1.34p+0, -0x1.7ab890210ep-3, 0x1.bdb9072534a58p-45}, {0x1.32p+0, -0x1.6d60fe719dp-3, -0x1.0e46aa3b2e266p-46},
    {0x1.3p+0, -0x1.5ff3070a79p-3, -0x1.e9e439f105039p-46}, {0x1.3p+0, -0x1.5ff3070a79p-3, -0x1.e9e439f105039p-46},
    {0x1.2ep+0, -0x1.526e5e3a1bp-3, -0x1.0de8b90075b8fp-45}, {0x1.2cp+0, -0x1.44d2b6ccb8p-3, 0x1.70cc16135783cp-46},
    {0x1.2cp+0, -0x1.44d2b6ccb8p-3, 0x1.70cc16135783cp-46}, {0x1.2ap+0, -0x1.371fc201e9p-3, 0x1.178864d27543ap-48},
    {0x1.28p+0, -0x1.29552f81ffp-3, -0x1.48d301771c408p-45}, {0x1.26p+0, -0x1.1b72ad52f6p-3, -0x1.e80a41811a396p-45},
    {0x1.26p+0, -0x1.1b72ad52f6p-3, -0x1.e80a41811a396p-45}, {0x1.24p+0, -0x1.0d77e7cd09p-3, 0x1.a699688e85bf4p-47},
    {0x1.24p+0, -0x1.0d77e7cd09p-3, 0x1.a699688e85bf4p-47}, {0x1.22p+0, -0x1.fec9131dbep-4, -0x1.575545ca333f2p-45},
    {0x1.2p+0, -0x1.e27076e2bp-4, 0x1.a342c2af0003cp-45}, {0x1.2p+0, -0x1.e27076e2bp-4, 0x1.a342c2af0003cp-45},
    {0x1.1ep+0, -0x1.c5e548f5bcp-4, -0x1.d0c57585fbe06p-46}, {0x1.1cp+0, -0x1.a926d3a4aep-4, 0x1.53935e85baac8p-45},
    {0x1.1cp+0, -0x1.a926d3a4aep-4, 0x1.53935e85baac8p-45}, {0x1.1ap+0, -0x1.8c345d631ap-4, 0x1.37c294d2f5668p-46},
    {0x1.1ap+0, -0x1.8c345d631ap-4, 0x1.37c294d2f5668p-46}, {0x1.18p+0, -0x1.6f0d28ae56p-4, -0x1.69737c93373dap-45},
    {0x1.16p+0, -0x1.51b073f062p-4, 0x1.f025b61c65e57p-46}, {0x1.16p+0, -0x1.51b073f062p-4, 0x1.f025b61c65e57p-46},
    {0x1.14p+0, -0x1.341d7961bep-4, 0x1.c5edaccf913dfp-45}, {0x1.14p+0, -0x1.341d7961bep-4, 0x1.c5edaccf913dfp-45},
    {0x1.12p+0, -0x1.16536eea38p-4, 0x1.47c5e768fa309p-46}, {0x1.1p+0, -0x1.f0a30c0118p-5, 0x1.d599e83368e91p-45},
    {0x1.1p+0, -0x1.f0a30c0118p-5, 0x1.d599e83368e91p-45}, {0x1.0ep+0, -0x1.b42dd71198p-5, 0x1.c827ae5d6704cp-46},
    {0x1.0ep+0, -0x1.b42dd71198p-5, 0x1.c827ae5d6704cp-46}, {0x1.0cp+0, -0x1.77458f632cp-5, -0x1.cfc4634f2a1eep-45},
    {0x1.0cp+0, -0x1.77458f632cp-5, -0x1.cfc4634f2a1eep-45}, {0x1.0ap+0, -0x1.39e87b9fecp-5, 0x1.502b7f526feaap-48},
    {0x1.0ap+0, -0x1.39e87b9fecp-5, 0x1.502b7f526feaap-48}, {0x1.08p+0, -0x1.f829b0e78p-6, -0x1.980267c7e09e4p-45},
    {0x1.08p+0, -0x1.f829b0e78p-6, -0x1.980267c7e09e4p-45}, {0x1.06p+0, -0x1.7b91b07d58p-6, -0x1.88d5493faa639p-45},
    {0x1.04p+0, -0x1.fc0a8b0fcp-7, -0x1.f1e7cf6d3a69cp-50}, {0x1.04p+0, -0x1.fc0a8b0fcp-7, -0x1.f1e7cf6d3a69cp-50},
    {0x1.02p+0, -0x1.fe02a6b1p-8, -0x1.9e23f0dda40e4p-46}, {0x1.02p+0, -0x1.fe02a6b1p-8, -0x1.9e23f0dda40e4p-46},
    {0x1p+0, 0, 0}, {0x1p+0, 0, 0},
    {0x1.fcp-1, 0x1.010157589p-7, -0x1.0c76b999d2be8p-46}, {0x1.f8p-1, 0x1.0205658938p-6, -0x1.3dc5b06e2f7d2p-45},
    {0x1.f4p-1, 0x1.8492528c9p-6, -0x1.aa0ba325a0c34p-45}, {0x1.fp-1, 0x1.0415d89e74p-5, 0x1.111c05cf1d753p-47},
    {0x1.ecp-1, 0x1.466aed42ep-5, -0x1.c167375bdfd28p-45}, {0x1.e8p-1, 0x1.894aa149fcp-5, -0x1.97995d05a267dp-46},
    {0x1.e4p-1, 0x1.ccb73cdddcp-5, -0x1.a68f247d82807p-46}, {0x1.e2p-1, 0x1.eea31c006cp-5, -0x1.e113e4fc93b7bp-47},
    {0x1.dep-1, 0x1.1973bd1466p-4, -0x1.5325d560d9e9bp-45}, {0x1.dap-1, 0x1.3bdf5a7d1ep-4, 0x1.cc85ea5db4ed7p-45},
    {0x1.d6p-1, 0x1.5e95a4d97ap-4, -0x1.c69063c5d1d1ep-45}, {0x1.d4p-1, 0x1.700d30aeacp-4, 0x1.c1e8da99ded32p-49},
    {0x1.dp-1, 0x1.9335e5d594p-4, 0x1.3115c3abd47dap-45}, {0x1.ccp-1, 0x1.b6ac88dad6p-4, -0x1.390802bf768e5p-46},
    {0x1.cap-1, 0x1.c885801bc4p-4, 0x1.646d1c65aacd3p-45}, {0x1.c6p-1, 0x1.ec739830a2p-4, -0x1.dc068afe645ep-45},
    {0x1.c4p-1, 0x1.fe89139dbep-4, -0x1.534d64fa10afdp-45}, {0x1.cp-1, 0x1.1178e8227ep-3, 0x1.1ef78ce2d07f2p-45},
    {0x1.bep-1, 0x1.1aa2b7e23fp-3, 0x1.ca78e44389934p-45}, {0x1.bap-1, 0x1.2d1610c868p-3, 0x1.39d6ccb81b4a1p-47},
    {0x1.b8p-1, 0x1.365fcb0159p-3, 0x1.62fa8234b7289p-51}, {0x1.b4p-1, 0x1.4913d8333bp-3, 0x1.5837954fdb678p-45},
    {0x1.b2p-1, 0x1.527e5e4a1bp-3, 0x1.633e8e5697dc7p-45}, {0x1.aep-1, 0x1.6574ebe8c1p-3, 0x1.9cf8b2c3c2e78p-46},
    {0x1.acp-1, 0x1.6f0128b757p-3, -0x1.5118de59c21e1p-45}, {0x1.aap-1, 0x1.7898d85445p-3, -0x1.c661070914305p-46},
    {0x1.a6p-1, 0x1.8beafeb39p-3, -0x1.73d54aae92cd1p-47}, {0x1.a4p-1, 0x1.95a5adcf7p-3, 0x1.7f22858a0ff6fp-47},
    {0x1.ap-1, 0x1.a93ed3c8aep-3, -0x1.8724350562169p-45}, {0x1.9ep-1, 0x1.b31d8575bdp-3, -0x1.c358d4eace1aap-47},
    {0x1.9cp-1, 0x1.bd087383bep-3, -0x1.d4bc4595412b6p-45}, {0x1.9ap-1, 0x1.c6ffbc6f01p-3, -0x1.1ec72c5962bd2p-48},
    {0x1.96p-1, 0x1.db13db0d49p-3, -0x1.aff2af715b035p-45}, {0x1.94p-1, 0x1.e530effe71p-3, 0x1.212276041f43p-51},
    {0x1.92p-1, 0x1.ef5ade4ddp-3, -0x1.a211565bb8e11p-51}, {0x1.9p-1, 0x1.f991c6cb3bp-3, 0x1.bcbecca0cdf3p-46},
    {0x1.8cp-1, 0x1.07138604d58p-2, 0x1.89cdb16ed4e91p-48}, {0x1.8ap-1, 0x1.0c42d67616p-2, 0x1.7188b163ceae9p-45},
    {0x1.88p-1, 0x1.1178e8227e8p-2, -0x1.c210e63a5f01cp-45}, {0x1.86p-1, 0x1.16b5ccbacf8p-2, 0x1.b9acdf7a51681p-45},
    {0x1.84p-1, 0x1.1bf99635a68p-2, 0x1.ca6ed5147bdb7p-45}, {0x1.82p-1, 0x1.214456d0eb8p-2, 0x1.a87deba46baeap-47},
    {0x1.7ep-1, 0x1.2bef07cdc9p-2, 0x1.a9cfa4a5004f4p-45}, {0x1.7cp-1, 0x1.314f1e1d36p-2, -0x1.8e27ad3213cb8p-45},
    {0x1.7ap-1, 0x1.36b6776be1p-2, 0x1.16ecdb0f177c8p-46}, {0x1.78p-1, 0x1.3c25277333p-2, 0x1.83b54b606bd5cp-46},
    {0x1.76p-1, 0x1.419b423d5e8p-2, 0x1.8e436ec90e09dp-47}, {0x1.74p-1, 0x1.4718dc271c8p-2, -0x1.f27ce0967d675p-45},
    {0x1.72p-1, 0x1.4c9e09e173p-2, -0x1.e20891b0ad8a4p-45}, {0x1.7p-1, 0x1.522ae0738ap-2, 0x1.ebe708164c759p-45},
    {0x1.6ep-1, 0x1.57bf753c8dp-2, 0x1.fadedee5d40efp-46}, {0x1.6cp-1, 0x1.5d5bddf596p-2, -0x1.a0b2a08a465dcp-47},
};

// e^(x + xRest), where xRest is what the rounding of x left out: exp4(), but for the line that adds it to r.
__attribute__((target("avx2,fma"), always_inline)) inline __m256d exp4(__m256d x, __m256d xRest) {
    const __m256d large = _mm256_set1_pd(0x1.8p52);
    const __m256d shifted = _mm256_fmadd_pd(x, _mm256_set1_pd(0x1.71547652b82fep0 * 128), large);
    const __m256i k = _mm256_castpd_si256(shifted);
    const __m256d whole = _mm256_sub_pd(shifted, large);
    __m256d r = _mm256_fmadd_pd(whole, _mm256_set1_pd(-0x1.62e42fefa0000p-8), x);
    r = _mm256_fmadd_pd(whole, _mm256_set1_pd(-0x1.cf79abc9e3b3ap-47), r);
    r = _mm256_add_pd(r, xRest);
    const __m256i at = _mm256_and_si256(_mm256_slli_epi64(k, 4), _mm256_set1_epi64x(127 * sizeof(PowerOfTwo)));
    const __m128i at01 = _mm256_castsi256_si128(at), at23 = _mm256_extracti128_si256(at, 1);
    const char* table = reinterpret_cast<const char*>(kPowersOfTwo);
    const __m128d e0 = _mm_load_pd(reinterpret_cast<const double*>(table + _mm_cvtsi128_si64(at01)));
    const __m128d e1 = _mm_load_pd(reinterpret_cast<const double*>(table + _mm_extract_epi64(at01, 1)));
    const __m128d e2 = _mm_load_pd(reinterpret_cast<const double*>(table + _mm_cvtsi128_si64(at23)));
    const __m128d e3 = _mm_load_pd(reinterpret_cast<const double*>(table + _mm_extract_epi64(at23, 1)));
    const __m256d e02 = _mm256_insertf128_pd(_mm256_castpd128_pd256(e0), e2, 1);
    const __m256d e13 = _mm256_insertf128_pd(_mm256_castpd128_pd256(e1), e3, 1);
    const __m256d rest = _mm256_unpacklo_pd(e02, e13);
    const __m256i bits = _mm256_castpd_si256(_mm256_unpackhi_pd(e02, e13));
    const __m256d power = _mm256_castsi256_pd(_mm256_add_epi64(bits, _mm256_slli_epi64(k, 45)));
    const __m256d r2 = _mm256_mul_pd(r, r);
    const __m256d c23 = _mm256_fmadd_pd(r, _mm256_set1_pd(0x1.555555555543cp-3), _mm256_set1_pd(0x1.ffffffffffdbdp-2));
    const __m256d c45 = _mm256_fmadd_pd(r, _mm256_set1_pd(0x1.1111167a4d017p-7), _mm256_set1_pd(0x1.55555cf172b91p-5));
    const __m256d low = _mm256_fmadd_pd(c23, r2, _mm256_add_pd(rest, r));
    const __m256d more = _mm256_fmadd_pd(_mm256_mul_pd(r2, r2), c45, low);
    return _mm256_fmadd_pd(power, more, power);
}

// The library's own, one after the other.
__attribute__((target("avx2,fma"), noinline, cold)) static inline __m256d powOneByOne(__m256d x, __m256d y) {
    return _mm256_setr_pd(std::pow(x[0], y[0]), std::pow(x[1], y[1]), std::pow(x[2], y[2]), std::pow(x[3], y[3]));
}

// x^y = e^(y ln x). x = 2^k z, with z in the table's range, and r = z / c - 1: ln x is k ln2 + ln c, from the
// table, and ln(1 + r), from a polynomial. It is kept in two numbers, the second what the rounding of the
// first left out, and so is y ln x. That holds for a normal x above 0 and a y ln x between -512 and 512;
// where one of the four is not of that kind, the library works out them all.
// As in exp4() every fused operation is written out. The one product that GCC would fuse with the sums that
// take it goes through an empty assembly statement, which GCC does not look past.
// A function to call, the calling file's own (static), so that a plugin calls it directly.
__attribute__((target("avx2,fma"))) static inline __m256d pow4(__m256d x, __m256d y) {
    const __m256d one = _mm256_set1_pd(1.0);
    const __m256i bits = _mm256_castpd_si256(x);
    const __m256i above = _mm256_sub_epi64(bits, _mm256_set1_epi64x(0x3fe6955500000000));  // 0x1.69555p-1's bits
    // k is what stands in the exponent's place there, and x without it is z
    const __m256i exponent = _mm256_and_si256(above, _mm256_set1_epi64x(-(1LL << 52)));
    const __m256d z = _mm256_castsi256_pd(_mm256_sub_epi64(bits, exponent));
    const __m256i upperHalves = _mm256_setr_epi32(1, 3, 5, 7, 1, 3, 5, 7);
    const __m256i whole = _mm256_permutevar8x32_epi32(_mm256_srai_epi32(above, 20), upperHalves);
    const __m256d k = _mm256_cvtepi32_pd(_mm256_castsi256_si128(whole));

    // the four entries of the table, one a load, then sorted into their columns
    const __m256i at = _mm256_and_si256(_mm256_srli_epi64(above, 40), _mm256_set1_epi64x(127 * sizeof(LogStep)));
    const __m128i at01 = _mm256_castsi256_si128(at), at23 = _mm256_extracti128_si256(at, 1);
    const char* table = reinterpret_cast<const char*>(kLogSteps);
    const __m256d e0 = _mm256_load_pd(reinterpret_cast<const double*>(table + _mm_cvtsi128_si64(at01)));
    const __m256d e1 = _mm256_load_pd(reinterpret_cast<const double*>(table + _mm_extract_epi64(at01, 1)));
    const __m256d e2 = _mm256_load_pd(reinterpret_cast<const double*>(table + _mm_cvtsi128_si64(at23)));
    const __m256d e3 = _mm256_load_pd(reinterpret_cast<const double*>(table + _mm_extract_epi64(at23, 1)));
    const __m256d even01 = _mm256_unpacklo_pd(e0, e1), even23 = _mm256_unpacklo_pd(e2, e3);
    const __m256d inverse = _mm256_permute2f128_pd(even01, even23, 0x20);
    const __m256d logC = _mm256_permute2f128_pd(_mm256_unpackhi_pd(e0, e1), _mm256_unpackhi_pd(e2, e3), 0x20);
    const __m256d logCRest = _mm256_permute2f128_pd(even01, even23, 0x31);

    // k ln2 + ln c + r - r^2 / 2, and what each of its roundings left out
    const __m256d r = _mm256_fmsub_pd(z, inverse, one);
    const __m256d sum1 = _mm256_fmadd_pd(k, _mm256_set1_pd(0x1.62e42fefa3800p-1), logC);  // ln2 in two parts
    const __m256d rest1 = _mm256_fmadd_pd(k, _mm256_set1_pd(0x1.ef35793c76730p-45), logCRest);
    const __m256d sum2 = _mm256_add_pd(sum1, r);
    const __m256d rest2 = _mm256_add_pd(_mm256_sub_pd(sum1, sum2), r);
    const __m256d half = _mm256_mul_pd(_mm256_set1_pd(-0.5), r);
    __m256d r2 = _mm256_mul_pd(r, half);  // -r^2 / 2
    __asm__("" : "+x"(r2));
    const __m256d rest3 = _mm256_fmsub_pd(half, r, r2);
    const __m256d sum3 = _mm256_add_pd(sum2, r2);
    const __m256d rest4 = _mm256_add_pd(_mm256_sub_pd(sum2, sum3), r2);
    // the rest of ln(1 + r), with those: r r2 (a1 + r a2 + r2 (a3 + r a4 + r2 (a5 + r a6)))
    const __m256d a12 = _mm256_fmadd_pd(r, _mm256_set1_pd(0x1.0000000000006p-1), _mm256_set1_pd(-0x1.555555555556p-1));
    const __m256d a34 = _mm256_fmadd_pd(r, _mm256_set1_pd(-0x1.555555529a47ap-1), _mm256_set1_pd(0x1.999999959554ep-1));
    const __m256d a56 = _mm256_fmadd_pd(r, _mm256_set1_pd(0x1.0002b8b263fc3p0), _mm256_set1_pd(-0x1.2495b9b4845e9p0));
    const __m256d a = _mm256_fmadd_pd(r2, _mm256_fmadd_pd(r2, a56, a34), a12);
    const __m256d rests = _mm256_add_pd(_mm256_add_pd(_mm256_add_pd(rest1, rest2), rest3), rest4);
    const __m256d low = _mm256_fmadd_pd(_mm256_mul_pd(r, r2), a, rests);
    const __m256d log = _mm256_add_pd(sum3, low);
    const __m256d logRest = _mm256_add_pd(_mm256_sub_pd(sum3, log), low);

    const __m256d e = _mm256_mul_pd(y, log);
    const __m256d eRest = _mm256_fmadd_pd(y, logRest, _mm256_fmsub_pd(y, log, e));
    const __m256d normal = _mm256_and_pd(_mm256_cmp_pd(x, _mm256_set1_pd(0x1p-1022), _CMP_GE_OQ),
                                         _mm256_cmp_pd(x, _mm256_set1_pd(INFINITY), _CMP_LT_OQ));
    const __m256d size = _mm256_andnot_pd(_mm256_set1_pd(-0.0), e);
    const __m256d here = _mm256_and_pd(normal, _mm256_cmp_pd(size, _mm256_set1_pd(512.0), _CMP_LT_OQ));
    if (_mm256_movemask_pd(here) != 15) [[unlikely]] return powOneByOne(x, y);
    return exp4(e, eRest);
}

}  // namespace pedal::detail

#endif

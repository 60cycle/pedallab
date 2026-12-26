#include "Tank.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace reverb {

namespace {

constexpr double kPi = std::numbers::pi;

// ---- The springs.
//
// A spring's turns bend in their own plane as a wave runs along its wire (the curved-rod model of
// Fletcher, Tarnopolskaya and de Hoog that Parker and Bilbao use: "Spring reverberation: a
// physical perspective", DAFx-09, and "A virtual model of spring reverberation", IEEE TASLP
// 2010). A wave of q radians a turn has the frequency
//   f(q) = F q (1 - q^2) / sqrt(1 + q^2)
// which rises to the transition frequency at q = kPeak and falls again; its slope is the wave's
// speed, greatest at q = 0. So two numbers a spring can be measured by give all of it: the time a
// low note takes from end to end, and the transition frequency.
double dispersion(double q) { return q * (1.0 - q * q) / std::sqrt(1.0 + q * q); }
constexpr double kPeak = 0.531010056459569;  // where it peaks
const double kPeakValue = dispersion(kPeak);

// The pans.
//
// The long ones are Accutronics': the maker gives the delays (34 and 41 ms for type 4; 33, 37 and
// 41 ms for type 9) and the decay (code 3, long: 2.75 to 4 s). The transition frequency and the
// treble's damping are those M. van Walstijn measured on a spring of a type 9 pan ("Numerical
// calculation of modal spring reverb parameters", DAFx2020): 4.3 kHz, and a loss that grows
// with the square of the frequency, 1e-8 s.
//
// The short ones are the two that Parker and Bilbao measured and published the impulse responses
// of, each spring alone (research.spa.aalto.fi/publications/papers/dafx09-sr): an Olson X-82,
// "very similar to the Accutronics Type 1", and the pan of a Leem Pro KA-1210, "similar to the
// Type 8". Read from those responses: half the time between a spring's echoes at 300 to 900 Hz,
// where its spectrum ends, and the decay of its bands, which the damping McQuillan and van
// Walstijn fitted to the Leem's (DAFx20in21: 3e-9 s) agrees with.
const Pan kPans[] = {
    {"2short", "2 SHORT", 2, {{{0.0168, 2300.0}, {0.0208, 1950.0}}}, 2.8, 3e-9},
    {"2long", "2 LONG", 2, {{{0.034, 4300.0}, {0.041, 4300.0}}}, 3.4, 1e-8},
    {"3short", "3 SHORT", 3, {{{0.0221, 3400.0}, {0.0234, 4100.0}, {0.0278, 3950.0}}}, 2.7, 3e-9},
    {"3long", "3 LONG", 3, {{{0.033, 4300.0}, {0.037, 4300.0}, {0.041, 4300.0}}}, 3.4, 1e-8},
};

// How fast a mode at `hz` dies away (1/s): the pan's decay time in the low notes, and its damping.
double lossAt(double hz, const Pan& pan) {
    const double w = 2.0 * kPi * hz;
    return 3.0 * std::numbers::ln10 / pan.decay + pan.damping * w * w;
}

// ---- The transducers.
//
// The input coil's ampere-turns magnetize a core whose gap twists the springs' magnets. Every
// input coil of the maker's chart is rated at 3.5 ampere-turns RMS, and the core saturates: with
// ten times the rated current "you will be lucky to get even twice the output" (R. Elliott, "Care
// and Feeding of Spring Reverb Tanks", who measured it). A tanh that levels off at kSaturation
// does that.
constexpr double kSaturation = 10.0;  // ampere-turns
// What one spring's first echo passes, in volts from a 2250 ohm output coil per ampere-turn. No
// maker gives it: it is set so that the 6G15 returns what Fender's service drawing of the
// reissue prints (6 mV at the pan's output with 50 mV at the input and the knobs half up;
// `springtool levels`).
constexpr double kGain = 4.0e-4;
// A firm kick, in volts RMS from that coil as it starts.
constexpr double kKick = 0.05;

// The filters between the circuit's rate and the tank's reach kHalf tank samples each way.
constexpr int kHalf = 6;
constexpr size_t kLanes = 8;  // modes run in groups of this many

// A Kaiser window's Bessel function.
double besselI0(double x) {
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 40; ++k) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }
    return sum;
}

// A number in -1..1 for mode n of spring s, the same every time: how a kick falls on it.
double scatter(int s, int n) {
    unsigned h = (unsigned)(s + 1) * 2654435761u ^ (unsigned)n * 2246822519u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return (double)(h & 0xffffffu) / (double)0x7fffff - 1.0;
}

// A tank sample for `count` modes, whole groups of kLanes: each turns and decays, takes the input
// `in` and adds its share of the output to its lane's sum; the lanes' sum is the tank's output.
// The arrays are told apart (__restrict), so the compiler runs a group side by side without first
// checking, group after group, that none overlaps another: that check was most of the tank's cost.
// The lanes are added up here too: left to the caller, the 8-float kernel's sums would be written
// to memory in one piece and read back in two, and the CPU waits with such a read until the write
// is done. Always inline: each kernel below is this loop, built for what its CPUs can do, so both
// do the same operations in the same order and the output is the same to the bit.
#if defined(__GNUC__)
[[gnu::always_inline]]
#endif
inline double turnGroups(float* __restrict re, float* __restrict im, const float* __restrict rotRe,
                         const float* __restrict rotIm, const float* __restrict outRe, const float* __restrict outIm,
                         size_t count, float in) {
    float sum[kLanes] = {};
    for (size_t b = 0; b < count; b += kLanes)
        for (size_t l = 0; l < kLanes; ++l) {
            const size_t m = b + l;
            const float r = re[m] * rotRe[m] - im[m] * rotIm[m] + in;
            const float i = re[m] * rotIm[m] + im[m] * rotRe[m];
            re[m] = r;
            im[m] = i;
            sum[l] += r * outRe[m] + i * outIm[m];
        }
    double y = 0.0;
    for (const float s : sum) y += s;
    return y;
}

// The kernel for x86-64 CPUs with AVX: a group of eight modes is one 8-float operation, where the
// plain one (SSE2, all that every x86-64 CPU has) takes two of four: half the instructions. AVX
// alone, not AVX2 or FMA: a fused multiply-add rounds once where the loop rounds twice, and the
// output would differ. GCC and Clang build it (the attribute and the builtin are theirs); other
// compilers, MSVC among them, and other CPUs have the plain kernel only.
#if defined(__x86_64__) && defined(__GNUC__)
[[gnu::target("avx")]] double turnGroupsAvx(float* __restrict re, float* __restrict im, const float* __restrict rotRe,
                                            const float* __restrict rotIm, const float* __restrict outRe,
                                            const float* __restrict outIm, size_t count, float in) {
    return turnGroups(re, im, rotRe, rotIm, outRe, outIm, count, in);
}
// Whether this CPU has AVX, asked once as the plugin loads. The compiler's own start-up, which
// finds it out, may run after this one: hence the init.
const bool kHasAvx = [] {
    __builtin_cpu_init();
    return __builtin_cpu_supports("avx") != 0;
}();
#endif

// turnGroups() by the kernel for this CPU.
double turnModes(float* __restrict re, float* __restrict im, const float* __restrict rotRe,
                 const float* __restrict rotIm, const float* __restrict outRe, const float* __restrict outIm,
                 size_t count, float in) {
#if defined(__x86_64__) && defined(__GNUC__)
    if (kHasAvx) return turnGroupsAvx(re, im, rotRe, rotIm, outRe, outIm, count, in);
#endif
    return turnGroups(re, im, rotRe, rotIm, outRe, outIm, count, in);
}

}  // namespace

namespace coil {
// Accutronics' chart of its coils gives the impedance at 1 kHz (here a type 4 pan's), the DC
// resistance and the input coils' turns; the inductance is what is left of the impedance.
const Coil inputA{.ohms = 0.81, .henries = 1.27e-3, .turns = 124.0};
const Coil inputE{.ohms = 58.0, .henries = 95e-3, .turns = 1100.0};
const Coil inputF{.ohms = 200.0, .henries = 233e-3, .turns = 1700.0};
// The chart has no turns for the output coils: 1, and what another coil than B puts out follows
// from its inductance.
const Coil outputB{.ohms = 200.0, .henries = 0.357, .turns = 1.0};
}  // namespace coil

std::span<const Pan> pans() { return kPans; }

void Tank::prepare(double sampleRate, int pan, const Coil& input, const Coil& output) {
    factor = std::max(1, (int)std::lround(sampleRate / 48000.0));
    const double fs = sampleRate / factor;  // the tank's rate
    turns = input.turns;
    const double gain = kGain * std::sqrt(output.henries / coil::outputB.henries);

    // The filter: a windowed sinc at the circuit's rate, cut at half the tank's.
    const int n = 2 * kHalf * factor + 1;
    taps.assign((size_t)n, 0.0);
    if (factor == 1) taps[(size_t)kHalf] = 1.0;  // nothing to filter: the same delay
    else {
        const double beta = 9.0;
        double sum = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = i - kHalf * factor, x = t / factor, w = t / (kHalf * factor);
            const double sinc = t == 0.0 ? 1.0 : std::sin(kPi * x) / (kPi * x);
            taps[(size_t)i] = sinc * besselI0(beta * std::sqrt(std::max(0.0, 1.0 - w * w))) / besselI0(beta);
            sum += taps[(size_t)i];
        }
        for (double& t : taps) t /= sum;
    }
    inRing.assign((size_t)n, 0.0);
    outRing.assign((size_t)(2 * kHalf + 1), 0.0);
    inPos = outPos = phase = 0;

    // The modes. Mode m of a spring has m half waves along its wire: q = m dq, with dq from the
    // delay (the wire's length over the speed at q = 0). A spring passes every echo whole at any
    // frequency, so a mode's share is the gap to its neighbours (a comb of modes 1 / 2T apart, one
    // way and the other in turn, is an echo every 2T from T on).
    const int latency = 2 * kHalf;  // tank samples through both filters
    size_t most = 0;
    tables.assign(std::size(kPans), {});
    for (size_t p = 0; p < std::size(kPans); ++p) {
        const Pan& spec = kPans[p];
        Modes& t = tables[p];
        double kicked = 0.0;
        for (int s = 0; s < spec.count; ++s) {
            const Spring& spring = spec.springs[(size_t)s];
            const double dq = kPeakValue / (2.0 * spring.transition * spring.delay);
            const auto hzAt = [&](double m) { return spring.transition * dispersion(m * dq) / kPeakValue; };
            for (int m = 1; (m + 0.5) * dq < kPeak; ++m) {
                const double hz = hzAt(m), gap = hzAt(m + 0.5) - hzAt(m - 0.5);
                const double sigma = lossAt(hz, spec);
                const std::complex<double> turn = std::exp(std::complex<double>(-sigma, 2.0 * kPi * hz) / fs);
                const double sign = m % 2 == 0 ? 1.0 : -1.0;
                const std::complex<double> out = sign * gain * 2.0 * gap / fs * std::pow(turn, latency);
                const double k = scatter(s, m) * std::sqrt(150.0 / std::max(hz, 150.0));
                kicked += 0.5 * std::norm(out) * k * k;
                t.rotRe.push_back((float)turn.real());
                t.rotIm.push_back((float)turn.imag());
                t.outRe.push_back((float)out.real());
                t.outIm.push_back((float)-out.imag());
                t.kick.push_back((float)k);
            }
        }
        for (float& k : t.kick) k *= (float)(kKick / std::sqrt(kicked));
        while (t.rotRe.size() % kLanes != 0)  // whole groups: modes that do nothing
            for (auto* v : {&t.rotRe, &t.rotIm, &t.outRe, &t.outIm, &t.kick}) v->push_back(0.0f);
        most = std::max(most, t.rotRe.size());
    }
    re.assign(most, 0.0f);
    im.assign(most, 0.0f);
    current = std::clamp(pan, 0, (int)std::size(kPans) - 1);
}

void Tank::setPan(int pan) {
    pan = std::clamp(pan, 0, (int)tables.size() - 1);
    if (pan == current) return;
    current = pan;
    std::fill(re.begin(), re.end(), 0.0f);
    std::fill(im.begin(), im.end(), 0.0f);
    std::fill(outRing.begin(), outRing.end(), 0.0);
}

void Tank::kick(double strength) {
    const Modes& t = tables[(size_t)current];
    for (size_t n = 0; n < t.kick.size(); ++n) im[n] += (float)strength * t.kick[n];
}

double Tank::process(double amps) {
    const int n = (int)inRing.size();
    inRing[(size_t)inPos] = kSaturation * std::tanh(amps * turns / kSaturation);
    if (phase == 0) {
        // the ampere-turns at the tank's rate, then the modes, a tank sample on
        double x = 0.0;
        for (int i = 0, k = inPos; i < n; ++i, k = k == 0 ? n - 1 : k - 1) x += taps[(size_t)i] * inRing[(size_t)k];
        const Modes& t = tables[(size_t)current];
        const double y = turnModes(re.data(), im.data(), t.rotRe.data(), t.rotIm.data(), t.outRe.data(),
                                   t.outIm.data(), t.rotRe.size(),
                                   (float)x + 1e-18f);  // never quite at rest: no denormals
        outPos = (outPos + 1) % (int)outRing.size();
        outRing[(size_t)outPos] = y;
    }
    // the voltage at the circuit's rate: this phase of the filter over the last tank samples
    double y = 0.0;
    const int m = (int)outRing.size();
    for (int j = 0, k = outPos; phase + j * factor < n; ++j, k = k == 0 ? m - 1 : k - 1)
        y += taps[(size_t)(phase + j * factor)] * outRing[(size_t)k];
    inPos = (inPos + 1) % n;
    phase = (phase + 1) % factor;
    return y * factor;
}

}  // namespace reverb

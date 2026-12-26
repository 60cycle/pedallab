// A spring reverb pan (an Accutronics tank and its like): what its springs do to the current in
// its input coil, as the voltage they induce in its output coil. The coils themselves are parts of
// the circuit (reverb::Reverb puts them in the netlist), so the drive stage sees the input coil's
// inductance and the recovery stage the output coil's.
//
// A spring is a transmission line for the twist its input magnet gives it, and a dispersive one:
// low notes travel fastest, and nothing above its transition frequency arrives. Between its two
// ends it rings at every frequency that fits, so its response is a sum of modes, each a decaying
// sine: their frequencies follow from the spring's delay and its dispersion, their decay from
// the pan's decay time. The sum is the spring's whole response, every echo with its chirp.
// Tank.cpp says where the numbers come from.
//
// The modes run at 44 to 64 kHz whatever the circuit's rate (the springs carry nothing above
// 5 kHz): the current is filtered down to it, the voltage back up, and the modes make up for the
// filters' delay.
#pragma once

#include <array>
#include <cstddef>
#include <new>
#include <span>
#include <vector>

namespace reverb {

// A pan's coil: its DC resistance, its inductance and its turns.
struct Coil { double ohms = 0.0, henries = 0.0, turns = 0.0; };

// The coils by their letter in a pan's type code (Tank.cpp).
namespace coil {
extern const Coil inputA;   // 8 ohm at 1 kHz: tube circuits with a transformer
extern const Coil inputE;   // 600 ohm: op-amp and transistor drivers
extern const Coil inputF;   // 1475 ohm: a tube or a transistor straight into the coil
extern const Coil outputB;  // 2250 ohm
}  // namespace coil

// What every input coil is rated at: the drive the maker calls nominal (RMS).
inline constexpr double kRatedAmpereTurns = 3.5;

// One of a pan's springs (a transmission line: two springs joined in the long pans).
struct Spring {
    double delay = 0.0;       // s: a low note's time from end to end
    double transition = 0.0;  // Hz: the highest it carries
};

struct Pan {
    const char* id;    // Stable key. Never change or reuse one.
    const char* name;  // Shown to the user.
    int count;
    std::array<Spring, 3> springs;
    double decay;    // s to -60 dB, in the low notes
    double damping;  // s: what the loss (1/s) grows by with the square of the frequency (rad/s)
};

// In the TANK knob's order.
std::span<const Pan> pans();
// Where the TANK knob starts, and what the benchmark plays: 2 LONG, the 6G15's own.
inline constexpr int kDefaultPan = 1;

class Tank {
public:
    // Off the audio thread: the modes of every pan for a circuit at `sampleRate`, between coils
    // `input` and `output`. Starts at rest on pan `pan`.
    void prepare(double sampleRate, int pan, const Coil& input, const Coil& output);
    // Another pan (audio thread: nothing is allocated). Its springs start at rest.
    void setPan(int pan);
    int pan() const { return current; }

    // One circuit sample: the input coil's current (A) in, the output coil's induced voltage (V)
    // out, from the currents before this one.
    double process(double amps);
    // Kicks the pan, its springs thrown about: `strength` 1 a firm kick.
    void kick(double strength);

private:
    // The modes' arrays start on a cache line (64 bytes), which the default allocator does not see
    // to. Where the CPU takes a group of eight floats in one piece (Tank.cpp's AVX kernel), every
    // other group of an array 16 bytes off lies across two lines, and each read or write of it is
    // two accesses for one.
    template <class T>
    struct Aligned {
        using value_type = T;
        static constexpr std::align_val_t kLine{64};
        Aligned() = default;
        template <class U>
        Aligned(const Aligned<U>&) {}
        T* allocate(size_t n) { return static_cast<T*>(::operator new(n * sizeof(T), kLine)); }
        void deallocate(T* p, size_t) { ::operator delete(p, kLine); }
        bool operator==(const Aligned&) const { return true; }
    };
    using Floats = std::vector<float, Aligned<float>>;

    struct Modes {
        Floats rotRe, rotIm;  // a sample's turn and decay
        Floats outRe, outIm;  // its share of the output, the filters' delay made up for
        Floats kick;          // what a firm kick gives it
    };

    std::vector<Modes> tables;  // per pan
    Floats re, im;              // the modes' state, sized for the largest pan
    int current = 0;
    double turns = 1.0;         // the input coil's
    int factor = 1;             // circuit samples per tank sample
    int phase = 0;
    std::vector<double> taps;   // the filter down and up (the same one)
    std::vector<double> inRing, outRing;  // the last ampere-turns at the circuit's rate, the last volts at the tank's
    int inPos = 0, outPos = 0;
};

}  // namespace reverb

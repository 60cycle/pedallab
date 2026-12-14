// Transistor parameters shared by the models: the same values as
// reference/spice/transistors.lib, as far as the engine's model (Ebers-Moll with Early
// effect and B-E leakage, DKCircuit.h NpnParams) can hold them.
#pragma once

#include <limits>

#include "../DKCircuit.h"

namespace wah::models::npn {

inline constexpr double kNoEarly = std::numeric_limits<double>::infinity();

// The terms of the MPSA18 Gummel-Poon card that matter at audio frequencies.
inline constexpr NpnParams MPSA18{.Is = 33.58e-15, .Bf = 2365.0, .Br = 5.774, .Vaf = 100.0, .Ise = 166.7e-15, .Ne = 1.579};

// The guitarix wahs' transistors: guitarix gives only Is, Bf and Br.
inline constexpr NpnParams BC109C{.Is = 7.049e-15, .Bf = 677.0, .Br = 2.359, .Vaf = kNoEarly, .Ise = 0.0};
inline constexpr NpnParams BC368{.Is = 14.06e-15, .Bf = 187.6, .Br = 4.541, .Vaf = kNoEarly, .Ise = 0.0};

// The Morley Bad Horsie 2's transistor: the terms of the 2N3904 card in transistors.lib.
inline constexpr NpnParams N2N3904{.Is = 6.734e-15, .Bf = 416.4, .Br = 0.7371, .Vaf = 74.03, .Ise = 6.734e-15, .Ne = 1.259};

}  // namespace wah::models::npn

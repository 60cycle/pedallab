// Vacuum tubes in a DKCircuit netlist: Norman Koren's parameter sets ("Improved vacuum tube
// models for SPICE simulations", 1996) and the capacitances between a tube's electrodes, the same
// as core/spice/tubes.lib.
#pragma once

#include "DKCircuit.h"

namespace pedal {

// The capacitances between a tube's electrodes (F): cathode to grid, grid to plate (which the
// stage's gain multiplies: the Miller effect), cathode to plate.
struct TubeCaps { double ccg = 0.0, cgp = 0.0, ccp = 0.0; };

struct Triode { TriodeParams params; TubeCaps caps; };
struct Pentode { PentodeParams params; TubeCaps caps; };

namespace tube {

// One half of a 12AX7 (ECC83, 7025).
inline constexpr Triode T12AX7{{.Mu = 100.0, .Ex = 1.4, .Kg1 = 1060.0, .Kp = 600.0, .Kvb = 300.0, .Rgi = 2000.0},
                               {.ccg = 2.3e-12, .cgp = 2.4e-12, .ccp = 0.9e-12}};
// One half of a 12AT7 (ECC81).
inline constexpr Triode T12AT7{{.Mu = 60.0, .Ex = 1.35, .Kg1 = 460.0, .Kp = 300.0, .Kvb = 300.0, .Rgi = 2000.0},
                               {.ccg = 2.7e-12, .cgp = 2.2e-12, .ccp = 1.0e-12}};

// A 6K6GT, a small power pentode. Koren has no set for it: this one is fitted to the data sheet's
// class A points (RCA's and Tung-Sol's agree; core/spice/tubes.lib lists them).
inline constexpr Pentode T6K6GT{{.Mu = 6.8, .Ex = 1.305, .Kg1 = 4250.0, .Kg2 = 14800.0, .Kp = 48.0, .Kvb = 26.0, .Rgi = 1000.0},
                                {.ccg = 5.5e-12, .cgp = 0.5e-12, .ccp = 6.0e-12}};

}  // namespace tube

inline void addTubeCaps(DKCircuit& dk, int plate, int grid, int cathode, const TubeCaps& c) {
    if (c.ccg > 0.0) dk.addCapacitor(grid, cathode, c.ccg);
    if (c.cgp > 0.0) dk.addCapacitor(grid, plate, c.cgp);
    if (c.ccp > 0.0) dk.addCapacitor(plate, cathode, c.ccp);
}

// A triode with its capacitances.
inline void addTriode(DKCircuit& dk, int plate, int grid, int cathode, const Triode& t) {
    dk.addTriode(plate, grid, cathode, t.params);
    addTubeCaps(dk, plate, grid, cathode, t.caps);
}

// A pentode with its capacitances (the grid's to cathode and screen together as ccg).
inline void addPentode(DKCircuit& dk, int plate, int screen, int grid, int cathode, const Pentode& t) {
    dk.addPentode(plate, screen, grid, cathode, t.params);
    addTubeCaps(dk, plate, grid, cathode, t.caps);
}

}  // namespace pedal

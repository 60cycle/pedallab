// The dense matrix DKCircuit keeps its state-space system in. Internal to the circuit solver
// (its solvers are in DKCircuit.cpp).
#pragma once

#include <cstddef>
#include <vector>

namespace pedal::detail {

// Row-major matrix. assign() is the only call that allocates; copying one onto another of the
// same size does not (the plugin copies a whole engine on the audio thread).
class Mat {
public:
    void assign(int rows, int cols) {
        r = rows;
        c = cols;
        d.assign((size_t)rows * (size_t)cols, 0.0);
    }
    int rows() const { return r; }
    int cols() const { return c; }
    double& operator()(int row, int col) { return d[(size_t)row * (size_t)c + (size_t)col]; }
    double operator()(int row, int col) const { return d[(size_t)row * (size_t)c + (size_t)col]; }
    double* row(int i) { return d.data() + (size_t)i * (size_t)c; }
    const double* row(int i) const { return d.data() + (size_t)i * (size_t)c; }
    double* data() { return d.data(); }

private:
    std::vector<double> d;
    int r = 0, c = 0;
};

}  // namespace pedal::detail

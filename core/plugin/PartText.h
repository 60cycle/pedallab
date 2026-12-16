// Part values as the Guts panels show and take them: "4.7k", "1M", "0.289", and the log
// slider range they move on.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>

namespace ui {

inline juce::String partText(double v) {
    if (v >= 1e6) return juce::String(v / 1e6, 2) + "M";
    if (v >= 1e4) return juce::String(v / 1e3, 1) + "k";
    return juce::String(v, v >= 100.0 ? 0 : v >= 10.0 ? 1 : 3);
}

inline double parsePart(const juce::String& text) {  // "4.7k", "1M", "95"
    const auto t = text.trim();
    const double v = t.getDoubleValue();
    if (t.endsWithIgnoreCase("k")) return v * 1e3;
    if (t.endsWithChar('M') || t.endsWithIgnoreCase("meg")) return v * 1e6;
    return v;
}

// lo .. hi on a log scale; linear from 0 (a trimmer turned all the way down), as a log can't be.
inline juce::NormalisableRange<double> logRange(double lo, double hi) {
    if (lo <= 0.0) return {lo, hi};
    return {lo, hi, [](double a, double b, double p) { return a * std::pow(b / a, p); },
            [](double a, double b, double v) { return std::log(v / a) / std::log(b / a); },
            [](double a, double b, double v) { return juce::jlimit(a, b, v); }};
}

}  // namespace ui

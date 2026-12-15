// What the labs' offline tools (wahtool, fuzztool, phasetool) read from their command lines.
#pragma once

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

#include "Source.h"

namespace args {

// line, single or humbucker; anything else ends the tool.
inline pedal::Source source(const std::string& s) {
    if (s == "line") return pedal::Source::Line;
    if (s == "single") return pedal::Source::SingleCoil;
    if (s == "humbucker") return pedal::Source::Humbucker;
    std::fprintf(stderr, "unknown source %s\n", s.c_str());
    std::exit(2);
}

// Comma-separated numbers.
inline std::vector<double> list(const std::string& s) {
    std::vector<double> v;
    std::stringstream ss(s);
    for (std::string item; std::getline(ss, item, ',');) v.push_back(std::atof(item.c_str()));
    return v;
}

}  // namespace args

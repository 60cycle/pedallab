// What the labs' offline tools (wahtool, fuzztool, phasetool, comptool) read from their command lines, and
// the files they write there: one that can't be written ends the tool with a message (exit 1).
#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include "Model.h"
#include "Source.h"

namespace args {

// `--model <id>` at the front, taken off the arguments: that model, else the first of `all`.
// `given`: it was there. An unknown id ends the tool.
template <class Model>
const Model* model(int& argc, char**& argv, std::span<const Model* const> all, const char* tool, bool& given) {
    given = argc >= 3 && std::strcmp(argv[1], "--model") == 0;
    if (!given) return all[0];
    const Model* m = pedal::findModel(all, argv[2]);
    if (m == nullptr) {
        std::fprintf(stderr, "unknown model %s (see: %s models)\n", argv[2], tool);
        std::exit(2);
    }
    argc -= 2;
    argv += 2;
    return m;
}

// Whether the last argument is `flag` (such as nocomp). It is taken off the arguments, so it is
// never read as a path or a number.
inline bool takeLast(int& argc, char** argv, const char* flag) {
    if (argc < 3 || std::strcmp(argv[argc - 1], flag) != 0) return false;
    --argc;
    return true;
}

// The file at `path`, opened for writing; one that can't be opened ends the tool.
inline FILE* output(const char* path) {
    FILE* fh = std::fopen(path, "w");
    if (fh == nullptr) {
        std::fprintf(stderr, "cannot write %s\n", path);
        std::exit(1);
    }
    return fh;
}

// Closes what output() opened; a write that failed (a full disk) ends the tool.
inline void close(FILE* fh, const char* path) {
    const bool failed = std::ferror(fh) != 0;
    if (std::fclose(fh) != 0 || failed) {
        std::fprintf(stderr, "cannot write %s\n", path);
        std::exit(1);
    }
}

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

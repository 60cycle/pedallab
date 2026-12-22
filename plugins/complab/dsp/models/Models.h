// All compressor models: a file per circuit in this folder (DynaComp.cpp builds the Ross too).
#pragma once

#include <span>
#include <string_view>

#include "../CompModel.h"

namespace comp::models {

extern const CompModel dynaComp;
extern const CompModel ross;
extern const CompModel squeezer;
extern const CompModel diamond;

// In menu order. The plugin saves a model by its id, so the order may change freely.
std::span<const CompModel* const> all();

// nullptr if unknown.
inline const CompModel* find(std::string_view id) { return findModel(all(), id); }

}  // namespace comp::models

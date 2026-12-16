// All wah models, one file each in this folder.
#pragma once

#include <span>
#include <string_view>

#include "../WahModel.h"

namespace wah::models {

extern const WahModel gcb95, v847, colorsound, boomerang, badhorsie2, badhorsie2contour;

// In menu order. The plugin saves a model by its id, so the order may change freely.
std::span<const WahModel* const> all();

// nullptr if unknown.
inline const WahModel* find(std::string_view id) { return findModel(all(), id); }

}  // namespace wah::models

// All spring reverb models: a file per circuit in this folder.
#pragma once

#include <span>
#include <string_view>

#include "../ReverbModel.h"

namespace reverb::models {

extern const ReverbModel reverb6g15;
extern const ReverbModel princeton;

// In menu order. The plugin saves a model by its id, so the order may change freely.
std::span<const ReverbModel* const> all();

// nullptr if unknown.
inline const ReverbModel* find(std::string_view id) { return findModel(all(), id); }

}  // namespace reverb::models

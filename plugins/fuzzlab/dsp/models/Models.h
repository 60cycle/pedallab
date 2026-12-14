// All fuzz models: a file per circuit in this folder (FuzzFace.cpp builds both Fuzz Faces).
#pragma once

#include <span>
#include <string_view>

#include "../FuzzModel.h"

namespace fuzz::models {

extern const FuzzModel fuzzfaceSi;
extern const FuzzModel fuzzfaceGe;
extern const FuzzModel rangemaster;
extern const FuzzModel toneBenderMk2;
extern const FuzzModel bigMuff;
extern const FuzzModel octavia;

// In menu order. The plugin saves a model by its id, so the order may change freely.
std::span<const FuzzModel* const> all();

// nullptr if unknown.
const FuzzModel* find(std::string_view id);

// Position of a model in all(); 0 if it is not one of them.
int indexOf(const FuzzModel& model);

}  // namespace fuzz::models

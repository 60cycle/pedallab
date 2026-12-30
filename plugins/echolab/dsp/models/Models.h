// All echo models: a file per circuit in this folder.
#pragma once

#include <span>
#include <string_view>

#include "../EchoModel.h"

namespace echo::models {

extern const EchoModel dm2;
extern const EchoModel memoryman;
extern const EchoModel echoplex;

// In menu order. The plugin saves a model by its id, so the order may change freely.
std::span<const EchoModel* const> all();

// nullptr if unknown.
inline const EchoModel* find(std::string_view id) { return findModel(all(), id); }

}  // namespace echo::models

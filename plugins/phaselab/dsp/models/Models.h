// All phaser models: a file per circuit in this folder.
#pragma once

#include <span>
#include <string_view>

#include "../PhaseModel.h"

namespace phase::models {

extern const PhaseModel phase90;
extern const PhaseModel phase45;
extern const PhaseModel univibe;
extern const PhaseModel smallstone;
extern const PhaseModel tremulator;

// In menu order. The plugin saves a model by its id, so the order may change freely.
std::span<const PhaseModel* const> all();

// nullptr if unknown.
const PhaseModel* find(std::string_view id);

// Position of a model in all(); 0 if it is not one of them.
int indexOf(const PhaseModel& model);

}  // namespace phase::models

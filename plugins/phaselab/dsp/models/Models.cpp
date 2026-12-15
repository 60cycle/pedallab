#include "Models.h"

#include <array>

namespace phase::models {

std::span<const PhaseModel* const> all() {
    static const std::array list{&phase90, &phase45, &univibe, &smallstone, &tremulator};
    return list;
}

const PhaseModel* find(std::string_view id) {
    for (const PhaseModel* m : all())
        if (id == m->id) return m;
    return nullptr;
}

}  // namespace phase::models

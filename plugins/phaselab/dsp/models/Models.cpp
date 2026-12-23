#include "Models.h"

#include <array>

namespace phase::models {

std::span<const PhaseModel* const> all() {
    static const std::array list{&phase90, &phase45, &univibe, &smallstone, &tremulator};
    return list;
}

}  // namespace phase::models

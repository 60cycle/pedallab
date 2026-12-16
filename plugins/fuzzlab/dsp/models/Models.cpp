#include "Models.h"

#include <array>

namespace fuzz::models {

std::span<const FuzzModel* const> all() {
    static const std::array list{&fuzzfaceSi, &fuzzfaceGe, &rangemaster, &toneBenderMk2, &bigMuff, &octavia};
    return list;
}

}  // namespace fuzz::models

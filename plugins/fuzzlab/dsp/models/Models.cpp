#include "Models.h"

#include <array>

namespace fuzz::models {

std::span<const FuzzModel* const> all() {
    static const std::array list{&fuzzfaceSi, &fuzzfaceGe, &rangemaster, &toneBenderMk2, &bigMuff, &octavia};
    return list;
}

const FuzzModel* find(std::string_view id) {
    for (const FuzzModel* m : all())
        if (id == m->id) return m;
    return nullptr;
}

}  // namespace fuzz::models

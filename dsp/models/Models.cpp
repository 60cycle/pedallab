#include "Models.h"

#include <array>

namespace wah::models {

std::span<const WahModel* const> all() {
    static const std::array list{&gcb95, &v847, &colorsound, &boomerang, &badhorsie2, &badhorsie2contour};
    return list;
}

const WahModel* find(std::string_view id) {
    for (const WahModel* m : all())
        if (id == m->id) return m;
    return nullptr;
}

}  // namespace wah::models

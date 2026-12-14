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

int indexOf(const FuzzModel& model) {
    const auto list = all();
    for (size_t k = 0; k < list.size(); ++k)
        if (list[k] == &model) return (int)k;
    return 0;
}

}  // namespace fuzz::models

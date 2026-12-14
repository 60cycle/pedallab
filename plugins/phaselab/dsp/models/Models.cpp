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

int indexOf(const PhaseModel& model) {
    const auto list = all();
    for (size_t k = 0; k < list.size(); ++k)
        if (list[k] == &model) return (int)k;
    return 0;
}

}  // namespace phase::models

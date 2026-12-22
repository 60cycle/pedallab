#include "Models.h"

#include <array>

namespace comp::models {

std::span<const CompModel* const> all() {
    static const std::array list{&dynaComp, &ross, &squeezer, &diamond};
    return list;
}

}  // namespace comp::models

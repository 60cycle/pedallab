#include "Models.h"

#include <array>

namespace comp::models {

std::span<const CompModel* const> all() {
    static const std::array list{&dynaComp, &ross, &squeezer};
    return list;
}

}  // namespace comp::models

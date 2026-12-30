#include "Models.h"

#include <array>

namespace echo::models {

std::span<const EchoModel* const> all() {
    static const std::array list{&dm2, &memoryman, &echoplex};
    return list;
}

}  // namespace echo::models

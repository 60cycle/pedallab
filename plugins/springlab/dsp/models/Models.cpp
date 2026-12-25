#include "Models.h"

#include <array>

namespace reverb::models {

std::span<const ReverbModel* const> all() {
    static const std::array list{&reverb6g15, &princeton};
    return list;
}

}  // namespace reverb::models

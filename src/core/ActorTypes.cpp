#include "ActorTypes.h"

namespace fr {

std::string ActorTypeName(int32_t type) {
    switch (type) {
        case 0: return "eAT_Civilian";
        case 1: return "eAT_Guard";
        case 2: return "eAT_Hitman";
        case 3: return "eAT_Last";
        default: break;
    }
    return "actor type " + std::to_string(type);
}

} // namespace fr

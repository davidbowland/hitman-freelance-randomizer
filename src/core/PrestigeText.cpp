#include "PrestigeText.h"

namespace fr {

const PrestigeChoice* PrestigeChoiceByObjective(int32_t objective) {
    for (const PrestigeChoice& choice : kPrestigeChoices) {
        if (choice.objective == objective)
            return &choice;
    }

    return nullptr;
}

std::string PrestigeChoiceText(int32_t objective) {
    const PrestigeChoice* choice = PrestigeChoiceByObjective(objective);
    return std::to_string(objective) + " " + (choice ? choice->name : "(unknown)");
}

} // namespace fr

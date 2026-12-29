#include "RandomizerLogTopics.h"

namespace fr {

std::span<LogTopic* const> RandomizerLogTopicsToLoad() {
    static constexpr LogTopic* kTopics[] = {
        &topics::Missions,      &topics::Loadout,     &topics::SupplierCrates, &topics::CommonObjectives,
        &topics::PrestigeCards, &topics::MapVariants, &topics::Targets,        &topics::DoorLocks,
        &topics::Weapons,       &topics::Money,       &topics::AiDifficulty,   &topics::Safehouse,
    };
    return kTopics;
}

std::span<LogTopic* const> RandomizerLogTopicsToShow() {
    static constexpr LogTopic* kTopics[] = {
        &topics::Missions,     &topics::Loadout,          &topics::SupplierCrates, &topics::Weapons,
        &topics::MapVariants,  &topics::SafeSpots,        &topics::DoorLocks,      &topics::Targets,
        &topics::AiDifficulty, &topics::CommonObjectives, &topics::PrestigeCards,  &topics::Money,
        &topics::Safehouse,
    };
    return kTopics;
}

} // namespace fr

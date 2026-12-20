#include "FreelancerMaps.h"

#include "TextNoCase.h"

#include <array>

namespace fr {

namespace {

// The scene resources as the Freelancer contracts name them (Peacock contractdata/SNUG, Metadata.ScenePath), some
// with capitals: Variants.cpp's map table, in its order (tests/test_freelancer_maps.cpp keeps the two the same).
constexpr std::array<FreelancerMap, 36> kMaps {{
    {"Bangkok mild", "assembly:/_pro/scenes/missions/Bangkok/scene_tiger_mild_sicbo.entity"},
    {"Bangkok hot", "assembly:/_pro/scenes/missions/bangkok/scene_tiger_hot_sicbo.entity"},
    {"Hokkaido mild", "assembly:/_PRO/Scenes/Missions/hokkaido/scene_snowcrane_mild_shogi.entity"},
    {"Hokkaido hot", "assembly:/_pro/scenes/missions/hokkaido/scene_snowcrane_hot_shogi.entity"},
    {"Sapienza mild", "assembly:/_PRO/Scenes/Missions/CoastalTown/scene_costaltown_mild_bingo.entity"},
    {"Sapienza hot", "assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_hot_bingo.entity"},
    {"Paris mild", "assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity"},
    {"Paris hot", "assembly:/_pro/scenes/missions/paris/scene_peacock_hot_craps.entity"},
    {"Haven mild", "assembly:/_pro/scenes/missions/opulent/mission_stingray/scene_opulent_mild_hilo.entity"},
    {"Haven hot", "assembly:/_pro/scenes/missions/opulent/mission_stingray/scene_opulent_hot_hilo.entity"},
    {"Chongqing mild", "assembly:/_pro/scenes/missions/wet/scene_wet_mild_mahjong.entity"},
    {"Chongqing hot", "assembly:/_pro/scenes/missions/wet/scene_wet_hot_mahjong.entity"},
    {"Colorado mild", "assembly:/_pro/scenes/missions/colorado_2/scene_bull_mild_spades.entity"},
    {"Colorado hot", "assembly:/_pro/scenes/missions/colorado_2/scene_bull_hot_spades.entity"},
    {"Dartmoor mild", "assembly:/_pro/scenes/missions/ancestral/scene_ancestral_mild_bridge.entity"},
    {"Dartmoor hot", "assembly:/_pro/scenes/missions/ancestral/scene_ancestral_hot_bridge.entity"},
    {"Berlin mild", "assembly:/_pro/scenes/missions/edgy/mission_fox/scene_edgy_mild_meyer.entity"},
    {"Berlin hot", "assembly:/_pro/scenes/missions/edgy/mission_fox/scene_edgy_hot_meyer.entity"},
    {"Whittleton Creek mild", "assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity"},
    {"Whittleton Creek hot", "assembly:/_pro/scenes/missions/skunk/scene_skunk_hot_solitaire.entity"},
    {"Mendoza mild", "assembly:/_pro/scenes/missions/elegant/scene_elegant_mild_sapo.entity"},
    {"Mendoza hot", "assembly:/_pro/scenes/missions/elegant/scene_elegant_hot_sapo.entity"},
    {"Isle of Sgail mild", "assembly:/_pro/scenes/missions/theark/scene_magpie_mild_whist.entity"},
    {"Isle of Sgail hot", "assembly:/_pro/scenes/missions/theark/scene_magpie_hot_whist.entity"},
    {"Santa Fortuna mild", "assembly:/_pro/scenes/missions/colombia/scene_hippo_mild_trompo.entity"},
    {"Santa Fortuna hot", "assembly:/_pro/scenes/missions/colombia/scene_hippo_hot_trompo.entity"},
    {"Marrakesh mild", "assembly:/_pro/scenes/missions/Marrakesh/scene_spider_mild_mancala.entity"},
    {"Marrakesh hot", "assembly:/_pro/scenes/missions/Marrakesh/scene_spider_hot_mancala.entity"},
    {"Dubai mild", "assembly:/_pro/scenes/missions/golden/mission_gecko/scene_golden_mild_chess.entity"},
    {"Dubai hot", "assembly:/_pro/scenes/missions/golden/mission_gecko/scene_golden_hot_chess.entity"},
    {"Miami mild", "assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_pinochle.entity"},
    {"Miami hot", "assembly:/_pro/scenes/missions/miami/scene_flamingo_hot_pinochle.entity"},
    {"Mumbai mild", "assembly:/_pro/scenes/missions/mumbai/scene_mongoose_mild_ludo.entity"},
    {"Mumbai hot", "assembly:/_pro/scenes/missions/mumbai/scene_mongoose_hot_ludo.entity"},
    {"Ambrose Island mild", "assembly:/_pro/scenes/missions/rocky/scene_rocky_mild_poker.entity"},
    {"Ambrose Island hot", "assembly:/_pro/scenes/missions/rocky/scene_rocky_hot_poker.entity"},
}};

} // namespace

std::span<const FreelancerMap> FreelancerMaps() {
    return kMaps;
}

const FreelancerMap* FindFreelancerMap(std::string_view p_Scene) {
    for (const FreelancerMap& s_Map : kMaps) {
        if (EqualsNoCase(s_Map.scene, p_Scene))
            return &s_Map;
    }

    return nullptr;
}

} // namespace fr

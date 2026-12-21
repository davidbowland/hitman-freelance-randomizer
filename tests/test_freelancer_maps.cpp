#include "doctest.h"

#include "FreelancerMaps.h"
#include "Variants.h"

#include <span>
#include <string>
#include <string_view>

namespace {

std::string Upper(std::string_view p_Text) {
    std::string s_Out(p_Text);

    for (char& c : s_Out) {
        if (c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
    }

    return s_Out;
}

std::string Lower(std::string_view p_Text) {
    std::string s_Out(p_Text);

    for (char& c : s_Out) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }

    return s_Out;
}

} // namespace

TEST_CASE("FreelancerMaps and the variant maps agree") {
    const std::span<const fr::FreelancerMap> s_Maps = fr::FreelancerMaps();
    const std::span<const fr::VariantMap> s_Variants = fr::AllVariantMaps();

    REQUIRE(!s_Maps.empty());
    REQUIRE(s_Maps.size() == s_Variants.size());

    for (size_t i = 0; i < s_Maps.size(); ++i) {
        CAPTURE(i);
        CHECK(s_Maps[i].name == s_Variants[i].name);
        CHECK(s_Maps[i].scene == s_Variants[i].scene);
    }
}

TEST_CASE("FindFreelancerMap ignores case") {
    for (const fr::FreelancerMap& s_Map : fr::FreelancerMaps()) {
        CAPTURE(s_Map.name);
        CHECK(fr::FindFreelancerMap(s_Map.scene) == &s_Map);
        CHECK(fr::FindFreelancerMap(Upper(s_Map.scene)) == &s_Map);
        CHECK(fr::FindFreelancerMap(Lower(s_Map.scene)) == &s_Map);
    }

    // Hokkaido mild's contract spells its scene with capitals ("_PRO/Scenes/Missions"); it is found in lower case.
    // Mumbai hot's is all lower case; it is found spelled with capitals.
    const fr::FreelancerMap* s_Hokkaido =
        fr::FindFreelancerMap("assembly:/_pro/scenes/missions/hokkaido/scene_snowcrane_mild_shogi.entity");
    REQUIRE(s_Hokkaido != nullptr);
    CHECK(s_Hokkaido->name == "Hokkaido mild");

    const fr::FreelancerMap* s_Mumbai =
        fr::FindFreelancerMap("assembly:/_PRO/Scenes/Missions/Mumbai/scene_mongoose_hot_ludo.entity");
    REQUIRE(s_Mumbai != nullptr);
    CHECK(s_Mumbai->name == "Mumbai hot");
}

TEST_CASE("FindFreelancerMap: not a Freelancer map") {
    CHECK(fr::FindFreelancerMap("assembly:/_pro/scenes/missions/snug/scene_vanilla.entity") == nullptr);
    CHECK(fr::FindFreelancerMap("") == nullptr);
    // A mission scene's path with a piece missing or added is not one.
    CHECK(fr::FindFreelancerMap("assembly:/_pro/scenes/missions/mumbai/scene_mongoose_mild_ludo") == nullptr);
    CHECK(fr::FindFreelancerMap("assembly:/_pro/scenes/missions/mumbai/scene_mongoose_mild_ludo.entity ") == nullptr);
}

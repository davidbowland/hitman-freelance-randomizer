#include "CaseModels.h"

#include "ClientReqs.h"
#include "Rng.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace fr {

namespace {

constexpr DeliveryCase kBriefcaseKind = DeliveryCase::Briefcase;

// Setting id, pro.repo id, Runtime (chunk0patch4) and in-game name. Append-only: a new entry takes the next id.
// A comment above a row gives pro.repo's own name where it differs.
// clang-format off
constexpr std::array<CaseModel, 27> kModels {{
    // Gold Briefcase
    {1, {kBriefcaseKind, "d5f7e973-fbd8-477e-a34e-37985bedd831", 0x007D9E8AE8D9832Full, "Golden Briefcase"}},
    // ICA Briefcase Classic
    {2, {kBriefcaseKind, "c1238ece-fcbf-4ab9-bcfb-9371d5e3b576", 0x007CA8A98F464B3Bull, "Black Leather Briefcase"}},
    // ICA Briefcase Deluxe
    {3, {kBriefcaseKind, "8cb03c05-feba-444a-9ef6-fcb918620e43", 0x00BAF9A125195588ull, "ICA Executive Briefcase"}},
    {4, {kBriefcaseKind, "d5d55894-a37a-4a39-b192-7c09b040c73e", 0x009BCC3359E9AE26ull, "ICA Briefcase MK III"}},
    // ICA Briefcase Purple
    {5, {kBriefcaseKind, "3e7af76c-d4c7-48f3-8e86-b1cea07eef55", 0x005FA41EA33D1369ull, "Purple Streak ICA Briefcase"}},
    // ICA Briefcase Slow MK II
    {6, {kBriefcaseKind, "8493fe56-8303-4285-94c1-06f96c604dba", 0x001E8CA75C5D894Dull, "ICA Executive Briefcase MK II"}},
    // ICA Briefcase Stadia
    {7, {kBriefcaseKind, "adf6a54d-eb23-44d1-94c4-34d3195e368a", 0x0098F488ACCDE110ull, "Orange Pinstripe Briefcase"}},
    {8, {kBriefcaseKind, "97152c6c-4410-45ab-9e27-50150ce05f9b", 0x000EF50FA64140D6ull, "Leather Briefcase"}},
    {9, {kBriefcaseKind, "83e194ed-a937-4680-8eb0-7a939bec1df8", 0x0003059AFD3B30E1ull, "Military Briefcase"}},
    // Briefcase S1 Traveler
    {10, {kBriefcaseKind, "8e2ccfc2-67d9-4ac1-87db-76e7535cd18d", 0x00AEE20CAE050DB4ull, "Aluminum Travel Briefcase (Season 1)"}},
    // Briefcase S3 Traveler
    {11, {kBriefcaseKind, "7b71cf70-ce68-4ad2-b29a-3b2b3bacf11c", 0x0069B46B64A52836ull, "Aluminum Travel Briefcase (Season 3)"}},
    // Briefcase HM3 Traveler
    {12, {kBriefcaseKind, "d299f56d-120a-4395-adb7-98310ee725d4", 0x008EF580BAB178DEull, "Urban Briefcase"}},
    // Briefcase - Sports Pack A
    {13, {kBriefcaseKind, "56a7e2d3-9b95-4d7a-bcbb-f05aaadd13b6", 0x001F6EDAAE259B7Full, "Tactician's Briefcase"}},
    // DJ Suitcase Tomorrowland
    {14, {kBriefcaseKind, "763217e5-8e47-4ae1-88a1-88f13b0f73eb", 0x00014A76D72319B5ull, "Club Boom 12\" Flightcase"}},
    // Tool Box
    {15, {kBriefcaseKind, "d21f52a2-988b-4e97-8f47-9d1c6b341adc", 0x00314B8C7300F501ull, "Toolbox"}},
    // Arctic Tool Box
    {16, {kBriefcaseKind, "1082607a-6bb0-49c9-ab77-e631f7a603f3", 0x0072D96663C7DDC6ull, "Arctic Toolbox"}},
    // (S3) Chinese Suitcase
    {17, {kBriefcaseKind, "7ef0c49f-a5dc-421e-abe9-c94fe17ea0f9", 0x00BA718D9F4BF6BDull, "Chinese Briefcase"}},
    // (S3) Hunting Briefcase
    {18, {kBriefcaseKind, "7185b682-6c9d-4684-9b5d-d25c336f5cbd", 0x00068994D84A7CC6ull, "Hunter's Briefcase"}},
    // (S3) Jager7 Briefcase
    {19, {kBriefcaseKind, "1a760328-9f72-4ad8-80f8-e642d045146b", 0x0057F8991D3A2ED3ull, "Jager 7 Sniper Case"}},
    // (S3) Sieger 300 Briefcase
    {20, {kBriefcaseKind, "4c2dfff7-9bb4-4cf0-b749-3916175912b8", 0x002B7C02E9F318D1ull, "Sieger 300 Sniper Case"}},
    // (GREENTINI) Container_Briefcase_A
    {21, {kBriefcaseKind, "2eae400c-a045-40dc-aa7d-c984a574090b", 0x00F4B437CE0C70EBull, "Big Biz Briefcase"}},
    // (SUMMER) Container_Briefcase_A
    {22, {kBriefcaseKind, "c55d7ede-9071-4afe-bf90-5d770cca674a", 0x00C35C6645026ED8ull, "Croquet Case"}},
    // ICA Briefcase Birth
    {23, {kBriefcaseKind, "6a86aea4-77db-4b54-a23a-bb90a398a157", 0x004543B261198D20ull, "Premiere White Briefcase"}},
    // ICA Briefcase Death
    {24, {kBriefcaseKind, "d27e9671-c2cb-4d32-b64f-c401140a4de2", 0x004177D5413E0F8Eull, "Ultimate Black Briefcase"}},
    // ICA Briefcase Life
    {25, {kBriefcaseKind, "411cfaca-502b-41e3-9a97-311f6644d5a1", 0x00E08624E91A532Full, "Crimson Red Briefcase"}},
    {26, kBouquetCase},
    {27, kLeatherBagCase},
}};
// clang-format on

// The enabled entries in setting-id order; only the briefcase models when modelsOnly.
std::vector<const CaseModel*> Enabled(const std::set<int32_t>& enabled, bool modelsOnly) {
    std::vector<const CaseModel*> on;

    for (const CaseModel& model : kModels) {
        if (enabled.contains(model.settingId) && (!modelsOnly || model.info.kind == DeliveryCase::Briefcase))
            on.push_back(&model);
    }

    return on;
}

} // namespace

std::span<const CaseModel> CaseModels() {
    return kModels;
}

const CaseModel* FindCaseModelBySettingId(int32_t id) {
    for (const CaseModel& model : kModels) {
        if (model.settingId == id)
            return &model;
    }

    return nullptr;
}

std::set<int32_t> AllCaseModelIds() {
    std::set<int32_t> ids;

    for (const CaseModel& model : kModels)
        ids.insert(model.settingId);

    return ids;
}

std::set<int32_t> CaseModelIdsOn(const std::set<int32_t>& excluded) {
    std::set<int32_t> ids;

    for (const CaseModel& model : kModels) {
        if (!excluded.contains(model.settingId))
            ids.insert(model.settingId);
    }

    return ids;
}

std::set<int32_t> ParseCaseModelIds(std::string_view text, std::vector<std::string>& bad) {
    std::set<int32_t> ids = ParseClientReqIds(text, bad);

    for (auto it = ids.begin(); it != ids.end();) {
        if (FindCaseModelBySettingId(*it)) {
            ++it;
            continue;
        }

        bad.push_back(std::to_string(*it));
        it = ids.erase(it);
    }

    return ids;
}

CaseModelChoice ChooseCaseModel(double chance, const std::set<int32_t>& enabled, int32_t seed, std::string_view scene,
                                int32_t startCount) {
    const double odds = std::isnan(chance) ? 0.0 : std::clamp(chance, 0.0, 1.0);

    if (odds <= 0.0)
        return {nullptr, "briefcase chance 0"};

    const std::vector<const CaseModel*> on = Enabled(enabled, false);

    if (on.empty())
        return {nullptr, "every briefcase excluded"};

    const double roll = UniformFromHash(DialHash(seed, scene, "loadout_briefcase_model", startCount));
    char text[128];

    if (roll >= odds) {
        std::snprintf(text, sizeof(text), "roll %.3f against the %.0f%% chance: the ICA Briefcase", roll, odds * 100.0);
        return {nullptr, text};
    }

    const uint64_t pick = DialHash(seed, scene, "loadout_briefcase_model_pick", startCount) % on.size();
    std::snprintf(text, sizeof(text), "roll %.3f against the %.0f%% chance; one of %zu not excluded", roll,
                  odds * 100.0, on.size());
    return {&on[pick]->info, text};
}

CaseModelChoice FitCaseModel(const CaseModelChoice& pick, const std::set<int32_t>& enabled, const LoadoutItem* item,
                             int32_t seed, std::string_view scene, int32_t startCount) {
    if (!pick.model || pick.model->kind == DeliveryCase::Briefcase)
        return pick;

    const CaseFit fit = item ? JudgeSmallCaseFit(*item) : CaseFit {false, "no item known"};

    if (fit.fits)
        return {pick.model, pick.why + "; the item " + fit.why};

    const std::vector<const CaseModel*> models = Enabled(enabled, true);
    const std::string why =
        pick.why + "; the " + std::string(pick.model->name) + " does not hold the item (" + fit.why + ")";

    if (models.empty())
        return {nullptr, why + " and every briefcase model is excluded: the ICA Briefcase"};

    const uint64_t refit = DialHash(seed, scene, "loadout_briefcase_model_fit", startCount) % models.size();
    return {&models[refit]->info,
            why + ", so one of " + std::to_string(models.size()) + " briefcase models not excluded"};
}

} // namespace fr

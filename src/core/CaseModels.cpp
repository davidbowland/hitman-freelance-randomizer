#include "CaseModels.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

namespace fr {

namespace {

constexpr DeliveryCase kModel = DeliveryCase::Briefcase; // unused for these

// pro.repo id and Runtime (chunk0patch4), cycle order: the likeliest to work first (Gold is confirmed), the
// uncertain ones from kFirstUncertain on.
constexpr std::array<DeliveryCaseInfo, 25> kModels {{
    {kModel, "d5f7e973-fbd8-477e-a34e-37985bedd831", 0x007D9E8AE8D9832Full, "Gold Briefcase"},
    {kModel, "c1238ece-fcbf-4ab9-bcfb-9371d5e3b576", 0x007CA8A98F464B3Bull, "ICA Briefcase Classic"},
    {kModel, "8cb03c05-feba-444a-9ef6-fcb918620e43", 0x00BAF9A125195588ull, "ICA Briefcase Deluxe"},
    {kModel, "d5d55894-a37a-4a39-b192-7c09b040c73e", 0x009BCC3359E9AE26ull, "ICA Briefcase MK III"},
    {kModel, "3e7af76c-d4c7-48f3-8e86-b1cea07eef55", 0x005FA41EA33D1369ull, "ICA Briefcase Purple"},
    {kModel, "8493fe56-8303-4285-94c1-06f96c604dba", 0x001E8CA75C5D894Dull, "ICA Briefcase Slow MK II"},
    {kModel, "adf6a54d-eb23-44d1-94c4-34d3195e368a", 0x0098F488ACCDE110ull, "ICA Briefcase Stadia"},
    {kModel, "97152c6c-4410-45ab-9e27-50150ce05f9b", 0x000EF50FA64140D6ull, "Leather Briefcase"},
    {kModel, "83e194ed-a937-4680-8eb0-7a939bec1df8", 0x0003059AFD3B30E1ull, "Military Briefcase"},
    {kModel, "8e2ccfc2-67d9-4ac1-87db-76e7535cd18d", 0x00AEE20CAE050DB4ull, "Briefcase S1 Traveler"},
    {kModel, "7b71cf70-ce68-4ad2-b29a-3b2b3bacf11c", 0x0069B46B64A52836ull, "Briefcase S3 Traveler"},
    {kModel, "d299f56d-120a-4395-adb7-98310ee725d4", 0x008EF580BAB178DEull, "Briefcase HM3 Traveler"},
    {kModel, "56a7e2d3-9b95-4d7a-bcbb-f05aaadd13b6", 0x001F6EDAAE259B7Full, "Briefcase - Sports Pack A"},
    {kModel, "763217e5-8e47-4ae1-88a1-88f13b0f73eb", 0x00014A76D72319B5ull, "DJ Suitcase Tomorrowland"},
    {kModel, "d21f52a2-988b-4e97-8f47-9d1c6b341adc", 0x00314B8C7300F501ull, "Tool Box"},
    {kModel, "1082607a-6bb0-49c9-ab77-e631f7a603f3", 0x0072D96663C7DDC6ull, "Arctic Tool Box"},
    // Uncertain from here on (kFirstUncertain): the season and event cases, then the ICA Birth / Death / Life.
    {kModel, "7ef0c49f-a5dc-421e-abe9-c94fe17ea0f9", 0x00BA718D9F4BF6BDull, "(S3) Chinese Suitcase"},
    {kModel, "7185b682-6c9d-4684-9b5d-d25c336f5cbd", 0x00068994D84A7CC6ull, "(S3) Hunting Briefcase"},
    {kModel, "1a760328-9f72-4ad8-80f8-e642d045146b", 0x0057F8991D3A2ED3ull, "(S3) Jager7 Briefcase"},
    {kModel, "4c2dfff7-9bb4-4cf0-b749-3916175912b8", 0x002B7C02E9F318D1ull, "(S3) Sieger 300 Briefcase"},
    {kModel, "2eae400c-a045-40dc-aa7d-c984a574090b", 0x00F4B437CE0C70EBull, "(GREENTINI) Container_Briefcase_A"},
    {kModel, "c55d7ede-9071-4afe-bf90-5d770cca674a", 0x00C35C6645026ED8ull, "(SUMMER) Container_Briefcase_A"},
    {kModel, "6a86aea4-77db-4b54-a23a-bb90a398a157", 0x004543B261198D20ull, "ICA Briefcase Birth"},
    {kModel, "d27e9671-c2cb-4d32-b64f-c401140a4de2", 0x004177D5413E0F8Eull, "ICA Briefcase Death"},
    {kModel, "411cfaca-502b-41e3-9a97-311f6644d5a1", 0x00E08624E91A532Full, "ICA Briefcase Life"},
}};

constexpr size_t kFirstUncertain = 16;
static_assert(kFirstUncertain <= kModels.size());

std::string Lower(std::string_view text) {
    std::string s_Out(text);
    std::transform(s_Out.begin(), s_Out.end(), s_Out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s_Out;
}

std::string_view Trim(std::string_view text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
        text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
        text.remove_suffix(1);
    return text;
}

} // namespace

std::span<const DeliveryCaseInfo> CaseModels() { return kModels; }

const DeliveryCaseInfo& CaseModelInCycle(uint32_t start, uint32_t step) {
    return kModels[(start % kModels.size() + step % kModels.size()) % kModels.size()];
}

bool CaseModelUncertain(const DeliveryCaseInfo& model) {
    for (size_t i = kFirstUncertain; i < kModels.size(); ++i) {
        if (&kModels[i] == &model)
            return true;
    }

    return false;
}

std::optional<uint32_t> ParseCaseModelStart(std::string_view text) {
    const std::string_view s_Text = Trim(text);

    if (s_Text.empty())
        return 0;

    if (std::all_of(s_Text.begin(), s_Text.end(), [](unsigned char c) { return std::isdigit(c) != 0; })) {
        if (s_Text.size() > 4)
            return std::nullopt;

        const uint32_t s_Number = static_cast<uint32_t>(std::stoul(std::string(s_Text)));

        if (s_Number < 1 || s_Number > kModels.size())
            return std::nullopt;

        return s_Number - 1;
    }

    const std::string s_Wanted = Lower(s_Text);

    for (size_t i = 0; i < kModels.size(); ++i) {
        if (Lower(kModels[i].name) == s_Wanted)
            return static_cast<uint32_t>(i);
    }

    std::optional<uint32_t> s_Found;

    for (size_t i = 0; i < kModels.size(); ++i) {
        if (Lower(kModels[i].name).find(s_Wanted) == std::string::npos)
            continue;

        if (s_Found)
            return std::nullopt; // ambiguous

        s_Found = static_cast<uint32_t>(i);
    }

    return s_Found;
}

const DeliveryCaseInfo* FindCaseModel(std::string_view id) {
    for (const DeliveryCaseInfo& model : kModels) {
        if (model.id == id)
            return &model;
    }

    return nullptr;
}

} // namespace fr

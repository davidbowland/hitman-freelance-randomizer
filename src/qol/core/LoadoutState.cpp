#include "LoadoutState.h"

#include "JsonScan.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <utility>

namespace fr {

namespace {

std::string_view Trim(std::string_view text) {
    while (!text.empty() &&
           (text.front() == ' ' || text.front() == '\t' || text.front() == '\r' || text.front() == '\n'))
        text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' || text.back() == '\n'))
        text.remove_suffix(1);
    return text;
}

std::string_view Unquote(std::string_view text) {
    text = Trim(text);
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
        text = text.substr(1, text.size() - 2);
    return text;
}

// "*_ClientReq01" .. but not "Hot_ClientReqsFailed".
bool IsClientReqKey(std::string_view key) {
    const size_t at = key.find("_ClientReq");
    if (at == std::string_view::npos)
        return false;
    const std::string_view rest = key.substr(at + 10);
    return !rest.empty() && std::all_of(rest.begin(), rest.end(), [](char c) { return c >= '0' && c <= '9'; });
}

std::string JoinGuids(const std::vector<Guid>& ids) {
    std::string text;
    for (const Guid& id : ids) {
        if (!text.empty())
            text += ',';
        text += FormatGuid(id);
    }
    return text;
}

constexpr std::string_view kStateHeader = "freelancerrandomizer loadout state 1";

} // namespace

std::optional<int32_t> ParseCpdInt(std::string_view value) {
    value = Trim(value);
    double number = 0.0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
    if (value.empty() || error != std::errc() || end != value.data() + value.size() || !std::isfinite(number) ||
        number != std::floor(number) || number < -2147483648.0 || number > 2147483647.0)
        return std::nullopt;
    return static_cast<int32_t>(number);
}

// --- LoadoutState ------------------------------------------------------------

bool LoadoutState::Empty() const {
    return lists.empty() && ints.empty() && !slotsTotal && !slotsUsed;
}

const std::vector<Guid>* LoadoutState::List(std::string_view key) const {
    const auto it = lists.find(std::string(key));
    return it == lists.end() ? nullptr : &it->second;
}

std::optional<int32_t> LoadoutState::Int(std::string_view key) const {
    const auto it = ints.find(std::string(key));
    return it == ints.end() ? std::nullopt : std::optional<int32_t>(it->second);
}

std::vector<std::string> JsonStringArray(std::string_view json) {
    std::vector<std::string> out;
    json = Trim(json);

    if (json.size() < 2 || json.front() != '[' || json.back() != ']')
        return out;

    size_t i = 1;
    while (i < json.size() - 1) {
        const char c = json[i];
        if (c == '"') {
            std::string value;
            ++i;
            while (i < json.size() - 1 && json[i] != '"') {
                if (json[i] == '\\' && i + 1 < json.size() - 1)
                    ++i;
                value += json[i++];
            }
            ++i; // the closing quote
            out.push_back(std::move(value));
        }
        else if (c == ',' || c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            ++i;
        }
        else {
            return {}; // not an array of strings
        }
    }

    return out;
}

size_t CountOf(const std::vector<Guid>* list, const Guid& id) {
    return list ? static_cast<size_t>(std::count(list->begin(), list->end(), id)) : 0;
}

CpdMerge MergeCpdSet(LoadoutState& state, std::string_view eventJson) {
    static constexpr std::array<std::string_view, 4> kParts {"Items", "OptinPayoutObjective", "CPD_CampaignStep",
                                                             "_ClientReq"};
    CpdMerge merge;

    for (const JsonMember& member : JsonMembersWithKeyContaining(eventJson, kParts)) {
        const std::string key(member.key);
        const std::string_view value = Trim(member.value);

        if (key.size() > 5 && key.ends_with("Items") && value.starts_with("[")) {
            std::vector<Guid> ids;
            for (const std::string& text : JsonStringArray(value)) {
                if (const auto id = ParseGuid(text))
                    ids.push_back(*id);
                else
                    ++merge.badIds;
            }
            merge.lists.push_back(key + " (" + std::to_string(ids.size()) + ")");
            state.lists[key] = std::move(ids);

            if (key == "TransientItems")
                state.caseStale = false;

            continue;
        }

        if (key == "OptinPayoutObjective" || key == "CPD_CampaignStep" || IsClientReqKey(key)) {
            if (const auto number = ParseCpdInt(Unquote(value))) {
                state.ints[key] = *number;
                merge.ints.push_back(key + " " + std::to_string(*number));
            }
        }
    }

    return merge;
}

std::optional<int32_t> GearSlotsValue(std::string_view eventJson) {
    static constexpr std::array<std::string_view, 1> kParts {"Value"};

    for (const JsonMember& member : JsonMembersWithKeyContaining(eventJson, kParts)) {
        if (member.key == "Value")
            return ParseCpdInt(Unquote(member.value));
    }

    return std::nullopt;
}

std::string FormatLoadoutState(const LoadoutState& state, std::string_view section) {
    std::string text;
    const std::string prefix = std::string(section) + ".";

    for (const auto& [key, ids] : state.lists)
        text += prefix + "list." + key + "=" + JoinGuids(ids) + "\n";
    for (const auto& [key, value] : state.ints)
        text += prefix + "int." + key + "=" + std::to_string(value) + "\n";
    if (state.slotsTotal)
        text += prefix + "slots_total=" + std::to_string(*state.slotsTotal) + "\n";
    if (state.slotsUsed)
        text += prefix + "slots_used=" + std::to_string(*state.slotsUsed) + "\n";
    if (state.caseStale)
        text += prefix + "case_stale=1\n";
    text += prefix + "updated=" + std::to_string(state.updatedUnix) + "\n";
    return text;
}

std::optional<LoadoutState> ParseLoadoutState(std::string_view text, std::string_view section) {
    if (text.find(kStateHeader) == std::string_view::npos)
        return std::nullopt;

    LoadoutState state;
    bool any = false;
    const std::string prefix = std::string(section) + ".";

    while (!text.empty()) {
        const size_t end = text.find('\n');
        const std::string_view line = Trim(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);

        if (!line.starts_with(prefix))
            continue;

        const size_t eq = line.find('=');
        if (eq == std::string_view::npos)
            continue;

        const std::string_view key = line.substr(prefix.size(), eq - prefix.size());
        const std::string_view value = line.substr(eq + 1);

        if (key.starts_with("list.")) {
            std::vector<Guid> ids;
            size_t at = 0;
            while (at < value.size()) {
                const size_t comma = value.find(',', at);
                const std::string_view part =
                    value.substr(at, comma == std::string_view::npos ? value.npos : comma - at);
                if (const auto id = ParseGuid(Trim(part)))
                    ids.push_back(*id);
                if (comma == std::string_view::npos)
                    break;
                at = comma + 1;
            }
            state.lists[std::string(key.substr(5))] = std::move(ids);
            any = true;
        }
        else if (key.starts_with("int.")) {
            if (const auto number = ParseCpdInt(value)) {
                state.ints[std::string(key.substr(4))] = *number;
                any = true;
            }
        }
        else if (key == "slots_total" || key == "slots_used") {
            if (const auto number = ParseCpdInt(value)) {
                (key == "slots_total" ? state.slotsTotal : state.slotsUsed) = *number;
                any = true;
            }
        }
        else if (key == "case_stale") {
            state.caseStale = value == "1";
        }
        else if (key == "updated") {
            int64_t unix = 0;
            const auto [ptr, error] = std::from_chars(value.data(), value.data() + value.size(), unix);
            if (error == std::errc() && ptr == value.data() + value.size())
                state.updatedUnix = unix;
        }
    }

    if (!any)
        return std::nullopt;

    return state;
}

std::string_view LoadoutStateHeader() {
    return kStateHeader;
}

} // namespace fr

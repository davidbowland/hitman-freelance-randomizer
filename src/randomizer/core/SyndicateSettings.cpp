#include "SyndicateSettings.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <utility>

namespace fr {

namespace {

constexpr char kSeparator = '|';

// Takes the next word off the front of rest.
std::string_view NextWord(std::string_view& rest) {
    rest.remove_prefix(std::min(rest.find_first_not_of(' '), rest.size()));
    const std::string_view word = rest.substr(0, rest.find(' '));
    rest.remove_prefix(word.size());
    return word;
}

} // namespace

void SyndicateSettings::Keep(int32_t seed, ClientReqSettings settings) {
    if (seed == 0)
        return;

    std::erase_if(m_Kept, [seed](const Kept& entry) { return entry.seed == seed; });
    m_Kept.push_back({seed, std::move(settings)});

    if (m_Kept.size() > kMaxKept)
        m_Kept.erase(m_Kept.begin());
}

const ClientReqSettings* SyndicateSettings::Find(int32_t seed) const {
    const auto found =
        std::find_if(m_Kept.begin(), m_Kept.end(), [seed](const Kept& entry) { return entry.seed == seed; });
    return found == m_Kept.end() ? nullptr : &found->settings;
}

std::string SyndicateSettings::Text() const {
    std::string text;

    for (const Kept& kept : m_Kept) {
        if (!text.empty())
            text += std::string(" ") + kSeparator + " ";

        text += std::to_string(kept.seed) + (kept.settings.on ? " on " : " off ");
        text += ClientReqModeName(kept.settings.mode);

        if (!kept.settings.excluded.empty())
            text += " " + FormatClientReqIds(kept.settings.excluded);
    }

    return text;
}

SyndicateSettings SyndicateSettings::Parse(std::string_view text) {
    SyndicateSettings out;

    while (!text.empty()) {
        std::string_view entry = text.substr(0, text.find(kSeparator));
        text.remove_prefix(std::min(entry.size() + 1, text.size()));

        const std::string_view seedText = NextWord(entry);
        const std::string_view on = NextWord(entry);
        const std::optional<ClientReqMode> mode = ParseClientReqMode(NextWord(entry));
        int32_t seed = 0;
        const char* const end = seedText.data() + seedText.size();
        const auto [stop, error] = std::from_chars(seedText.data(), end, seed);

        if (error != std::errc() || stop != end || (on != "on" && on != "off") || !mode)
            continue;

        std::vector<std::string> bad;
        out.Keep(seed, {on == "on", *mode, ParseClientReqIds(entry, bad)});
    }

    return out;
}

} // namespace fr

#include "SettingsTable.h"

#include "TextNoCase.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>

namespace fr {

namespace {

std::string_view Trim(std::string_view s) {
    constexpr std::string_view ws = " \t\r\n\f\v";
    const size_t first = s.find_first_not_of(ws);

    if (first == std::string_view::npos)
        return {};

    return s.substr(first, s.find_last_not_of(ws) - first + 1);
}

std::string Lower(std::string_view s) {
    std::string out(s);

    for (char& ch : out)
        ch = ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;

    return out;
}

// A list's entries, trimmed, empty ones dropped, numbers in canonical form.
std::set<std::string> ListEntries(std::string_view text) {
    std::set<std::string> out;

    while (true) {
        const size_t comma = text.find(',');
        const std::string_view entry = Trim(text.substr(0, comma));

        if (!entry.empty()) {
            const auto number = ParseSettingNumber(entry);
            out.insert(number ? FormatSettingNumber(*number) : std::string(entry));
        }

        if (comma == std::string_view::npos)
            break;

        text.remove_prefix(comma + 1);
    }

    return out;
}

// Whether the config load reads a number row's ini text as 0.
bool LoadsAsZero(const SettingInfo& info, std::string_view text) {
    const double value = LoadSettingNumber(info, text).value;
    return (info.type == SettingType::Int ? std::round(value) : value) == 0.0;
}

} // namespace

bool SettingIsCheckbox(const SettingInfo& info) {
    return info.type == SettingType::Bool || (info.type == SettingType::Choice && info.checkbox);
}

bool SettingChecked(const SettingInfo& info, std::string_view text) {
    if (info.type == SettingType::Choice)
        return ResolveChoice(info, text).value != "off";

    return SettingBoolOr(info, text);
}

std::string SettingCheckedValue(const SettingInfo& info, bool on) {
    if (info.type != SettingType::Choice)
        return on ? "true" : "false";

    if (!on)
        return "off";

    for (const std::string_view choice : SettingChoices(info)) {
        if (choice != "off")
            return std::string(choice);
    }

    return std::string(info.def);
}

SettingApplies SettingAppliesWhile(SettingApplies applies, bool live) {
    return live || applies == SettingApplies::Now ? applies : SettingApplies::Restart;
}

std::vector<std::string_view> SettingChoices(const SettingInfo& info) {
    std::vector<std::string_view> out;
    std::string_view rest = info.choices;

    if (info.type != SettingType::Choice)
        return out;

    while (true) {
        const size_t bar = rest.find('|');
        out.push_back(rest.substr(0, bar));

        if (bar == std::string_view::npos)
            break;

        rest.remove_prefix(bar + 1);
    }

    return out;
}

int SettingChoiceIndex(const SettingInfo& info, std::string_view text) {
    const std::string wanted = Lower(Trim(text));
    const std::vector<std::string_view> choices = SettingChoices(info);

    for (size_t i = 0; i < choices.size(); ++i) {
        if (Lower(choices[i]) == wanted)
            return static_cast<int>(i);
    }

    return -1;
}

ResolvedChoice ResolveChoice(const SettingInfo& info, std::string_view text) {
    const int index = SettingChoiceIndex(info, text);

    if (index < 0)
        return {std::string(info.def), true};

    return {std::string(SettingChoices(info)[static_cast<size_t>(index)]), false};
}

std::optional<bool> ParseSettingBool(std::string_view text) {
    const std::string word = Lower(Trim(text));

    if (word == "true" || word == "1" || word == "yes" || word == "on" || word == "y")
        return true;

    if (word == "false" || word == "0" || word == "no" || word == "off" || word == "n")
        return false;

    return std::nullopt;
}

std::optional<double> ParseSettingNumber(std::string_view text) {
    text = Trim(text);

    if (!text.empty() && text.front() == '+')
        text.remove_prefix(1);

    double value = 0.0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);

    if (text.empty() || error != std::errc() || end != text.data() + text.size() || !std::isfinite(value))
        return std::nullopt;

    return value;
}

std::optional<int32_t> ParseSettingInt(std::string_view text) {
    const auto value = ParseSettingNumber(text);

    if (!value)
        return std::nullopt;

    const double rounded = std::round(*value);

    if (rounded < static_cast<double>(INT32_MIN) || rounded > static_cast<double>(INT32_MAX))
        return std::nullopt;

    return static_cast<int32_t>(rounded);
}

std::string FormatSettingNumber(double value) {
    if (value == 0.0)
        return "0"; // never "-0"

    char buffer[64];
    const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), value);
    return error == std::errc() ? std::string(buffer, end) : std::to_string(value);
}

std::string FormatClock(int seconds) {
    // Wider than int, so the lowest int has a positive counterpart.
    const int64_t total = std::abs(static_cast<int64_t>(seconds));
    const std::string rest = std::to_string(total % 60);
    return (seconds < 0 ? "-" : "") + std::to_string(total / 60) + (rest.size() < 2 ? ":0" : ":") + rest;
}

double PercentToFraction(double percent) {
    return percent / 100.0;
}

double FractionToPercent(double fraction) {
    return std::round(fraction * 100.0 * 1e6) / 1e6;
}

std::string PercentText(double fraction) {
    return FormatSettingNumber(FractionToPercent(fraction)) + "%";
}

std::string NormalizeSettingNumber(const SettingInfo& info, double value) {
    if (!std::isfinite(value))
        value = SettingNumberOr(info, info.def);

    if (info.max > info.min)
        value = std::clamp(value, info.min, info.max);

    if (info.step > 0.0) {
        value = std::round(value / info.step) * info.step;
        // Snapping can leave float noise (0.35000000000000003): round to the step's decimals.
        value = std::round(value * 1e6) / 1e6;

        if (info.max > info.min)
            value = std::clamp(value, info.min, info.max);
    }

    if (info.type == SettingType::Int)
        value = std::round(value);

    return FormatSettingNumber(value);
}

int SettingStepCount(const SettingInfo& info) {
    if (info.step <= 0.0 || info.max <= info.min)
        return 0;

    return static_cast<int>(std::floor((info.max - info.min) / info.step + 1e-6));
}

int SettingStepIndex(const SettingInfo& info, double value) {
    if (info.step <= 0.0 || !std::isfinite(value))
        return 0;

    return std::clamp(static_cast<int>(std::lround((value - info.min) / info.step)), 0, SettingStepCount(info));
}

double SettingStepValue(const SettingInfo& info, int index) {
    // Through the ini text, so the value has no float noise (0.35, not 0.35000000000000003).
    return SettingNumberOr(info, NormalizeSettingNumber(info, info.min + index * info.step));
}

double SettingNumberOr(const SettingInfo& info, std::string_view text) {
    if (const auto value = ParseSettingNumber(text))
        return *value;

    return ParseSettingNumber(info.def).value_or(0.0);
}

LoadedSettingNumber LoadSettingNumber(const SettingInfo& info, std::string_view text) {
    const auto parsed = ParseSettingNumber(text);

    if (!parsed)
        return {SettingNumberOr(info, info.def), SettingNumberFix::NotANumber};

    const double value = std::clamp(*parsed, info.min, info.max);
    return {value, value == *parsed ? SettingNumberFix::None : SettingNumberFix::Clamped};
}

bool SettingBoolOr(const SettingInfo& info, std::string_view text) {
    if (const auto value = ParseSettingBool(text))
        return *value;

    return ParseSettingBool(info.def).value_or(false);
}

std::string SettingNumberLabel(const SettingInfo& info, std::string_view text) {
    if (info.clock) {
        if (const auto seconds = ParseSettingInt(text))
            return FormatClock(*seconds);
    }

    std::string out(text);

    if (!info.unit.empty())
        out.append(" ").append(info.unit);

    return out;
}

std::optional<std::string> NotBothZeroPartnerText(const SettingInfo& info, std::string_view text,
                                                  const SettingInfo& partner, std::string_view partnerText) {
    if (!LoadsAsZero(info, text) || !LoadsAsZero(partner, partnerText))
        return std::nullopt;

    return NormalizeSettingNumber(partner, partner.step);
}

bool SameSettingValue(const SettingInfo& info, std::string_view a, std::string_view b) {
    switch (info.type) {
        case SettingType::Bool: return ParseSettingBool(a) == ParseSettingBool(b) && ParseSettingBool(a).has_value();
        case SettingType::Int:
        case SettingType::Number: {
            const auto x = ParseSettingNumber(a);
            const auto y = ParseSettingNumber(b);

            if (!x || !y)
                return !x && !y && Trim(a) == Trim(b);

            return std::abs(*x - *y) <= 1e-9 * std::max({1.0, std::abs(*x), std::abs(*y)});
        }
        case SettingType::Choice: return Lower(Trim(a)) == Lower(Trim(b));
        case SettingType::List: return ListEntries(a) == ListEntries(b);
    }

    return false;
}

bool IsDefaultSetting(const SettingInfo& info, std::string_view text) {
    return SameSettingValue(info, text, info.def);
}

void SortSettingListOptions(std::vector<SettingListOption>& options) {
    std::sort(options.begin(), options.end(), [](const SettingListOption& a, const SettingListOption& b) {
        if (LessNoCase(a.name, b.name))
            return true;

        if (LessNoCase(b.name, a.name))
            return false;

        return a.id < b.id;
    });
}

std::string SettingText(bool value) {
    return value ? "true" : "false";
}

std::string SettingText(int32_t value) {
    return std::to_string(value);
}

std::string SettingText(double value) {
    return FormatSettingNumber(value);
}

} // namespace fr

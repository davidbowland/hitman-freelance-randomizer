#include "JsonScan.h"

#include "TextNoCase.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>

namespace fr {

namespace {

constexpr std::array<std::string_view, 6> kSensitiveWords {
    "token", "ticket", "authorization", "session", "password", "refresh",
};

// --- JSON scanning ---

struct Cursor {
    std::string_view s;
    size_t i = 0;

    void SkipSpace() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n'))
            ++i;
    }
};

// Past the string starting at c.i (on its opening quote); false when unterminated.
bool SkipString(Cursor& c) {
    ++c.i;

    while (c.i < c.s.size()) {
        if (c.s[c.i] == '\\') {
            c.i += 2;
            continue;
        }

        if (c.s[c.i++] == '"')
            return true;
    }

    return false;
}

bool ScanValue(Cursor& c, std::span<const std::string_view> parts, std::vector<JsonMember>& out, int depth);

bool ScanObject(Cursor& c, std::span<const std::string_view> parts, std::vector<JsonMember>& out, int depth) {
    ++c.i; // {
    c.SkipSpace();

    if (c.i < c.s.size() && c.s[c.i] == '}') {
        ++c.i;
        return true;
    }

    while (c.i < c.s.size()) {
        c.SkipSpace();

        if (c.i >= c.s.size() || c.s[c.i] != '"')
            return false;

        const size_t keyStart = c.i + 1;

        if (!SkipString(c))
            return false;

        const std::string_view key = c.s.substr(keyStart, c.i - 1 - keyStart);
        c.SkipSpace();

        if (c.i >= c.s.size() || c.s[c.i] != ':')
            return false;

        ++c.i;
        c.SkipSpace();
        const size_t valueStart = c.i;
        const bool matched = ContainsAnyNoCase(key, parts);
        std::vector<JsonMember> ignored;

        if (!ScanValue(c, parts, matched ? ignored : out, depth + 1))
            return false;

        if (matched)
            out.push_back({key, c.s.substr(valueStart, c.i - valueStart)});

        c.SkipSpace();

        if (c.i < c.s.size() && c.s[c.i] == ',') {
            ++c.i;
            continue;
        }

        if (c.i < c.s.size() && c.s[c.i] == '}') {
            ++c.i;
            return true;
        }

        return false;
    }

    return false;
}

bool ScanArray(Cursor& c, std::span<const std::string_view> parts, std::vector<JsonMember>& out, int depth) {
    ++c.i; // [
    c.SkipSpace();

    if (c.i < c.s.size() && c.s[c.i] == ']') {
        ++c.i;
        return true;
    }

    while (c.i < c.s.size()) {
        c.SkipSpace();

        if (!ScanValue(c, parts, out, depth + 1))
            return false;

        c.SkipSpace();

        if (c.i < c.s.size() && c.s[c.i] == ',') {
            ++c.i;
            continue;
        }

        if (c.i < c.s.size() && c.s[c.i] == ']') {
            ++c.i;
            return true;
        }

        return false;
    }

    return false;
}

bool ScanValue(Cursor& c, std::span<const std::string_view> parts, std::vector<JsonMember>& out, int depth) {
    if (depth > 64 || c.i >= c.s.size())
        return false;

    switch (c.s[c.i]) {
        case '{': return ScanObject(c, parts, out, depth);
        case '[': return ScanArray(c, parts, out, depth);
        case '"': return SkipString(c);
        default: break;
    }

    // A number, true, false or null: up to the next delimiter.
    const size_t start = c.i;

    while (c.i < c.s.size() && c.s[c.i] != ',' && c.s[c.i] != '}' && c.s[c.i] != ']' && c.s[c.i] != ' ' &&
           c.s[c.i] != '\t' && c.s[c.i] != '\r' && c.s[c.i] != '\n')
        ++c.i;

    return c.i > start;
}

// Scans json fully; returns false when malformed, with the end of the
// well-formed prefix in *scanned.
bool ScanAll(std::string_view json, std::span<const std::string_view> parts, std::vector<JsonMember>& out,
             size_t* scanned) {
    Cursor c {json};
    c.SkipSpace();
    bool ok = c.i < json.size() && ScanValue(c, parts, out, 0);
    *scanned = c.i;
    c.SkipSpace();
    return ok && c.i == json.size(); // trailing text is not scanned
}

// --- JSON fields ---

bool IsJsonSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// The position just after `"key":` (whitespace after the colon skipped) for
// the first occurrence of key as a key, or npos.
size_t ValueStart(std::string_view json, std::string_view key) {
    size_t from = 0;

    while (from < json.size()) {
        const size_t quote = json.find('"', from);

        if (quote == std::string_view::npos)
            return std::string_view::npos;

        const size_t end = quote + 1 + key.size();

        if (json.substr(quote + 1, key.size()) == key && end < json.size() && json[end] == '"') {
            size_t at = end + 1;

            while (at < json.size() && (json[at] == ' ' || json[at] == '\t'))
                ++at;

            if (at < json.size() && json[at] == ':') {
                ++at;

                while (at < json.size() && (json[at] == ' ' || json[at] == '\t'))
                    ++at;

                return at;
            }
        }

        // Skip this whole string so a value equal to the key is never taken as one.
        size_t close = quote + 1;

        while (close < json.size() && json[close] != '"')
            close += json[close] == '\\' ? 2 : 1;

        from = close + 1;
    }

    return std::string_view::npos;
}

// JsonScalarsWithKeyContaining for one part; appends to found.
void ScalarsForPart(std::string_view json, std::string_view part, std::vector<JsonScalar>& found) {
    if (part.empty())
        return;

    for (size_t at = json.find(part); at != std::string_view::npos; at = json.find(part, at + 1)) {
        // The match lies in a key: its opening quote follows '{' or ',' and its
        // closing quote is followed by ':' (a string value is preceded by ':').
        const size_t open = at == 0 ? std::string_view::npos : json.rfind('"', at - 1);
        const size_t close = json.find('"', at + part.size());

        if (open == std::string_view::npos || open == 0 || close == std::string_view::npos || close + 2 >= json.size())
            continue;

        if ((json[open - 1] != '{' && json[open - 1] != ',') || json[close + 1] != ':')
            continue;

        const size_t valueAt = close + 2;
        size_t valueEnd = 0;

        if (json[valueAt] == '{' || json[valueAt] == '[')
            continue;

        if (json[valueAt] == '"') {
            valueEnd = json.find('"', valueAt + 1);

            if (valueEnd == std::string_view::npos)
                continue;

            ++valueEnd;
        }
        else {
            valueEnd = std::min(json.find_first_of(",}]", valueAt), json.size());

            if (valueEnd == valueAt)
                continue;
        }

        found.push_back({json.substr(open + 1, close - open - 1), json.substr(valueAt, valueEnd - valueAt)});
        // A key containing the part twice is reported once.
        at = close;
    }
}

} // namespace

bool HasSensitiveWord(std::string_view text) {
    return ContainsAnyNoCase(text, kSensitiveWords);
}

std::string RedactJson(std::string_view json) {
    std::vector<JsonMember> members;
    size_t scanned = 0;
    const bool ok = ScanAll(json, kSensitiveWords, members, &scanned);
    std::string out;
    size_t at = 0;

    for (const JsonMember& member : members) {
        const size_t begin = static_cast<size_t>(member.value.data() - json.data());
        out.append(json.substr(at, begin - at));
        out += "\"<redacted>\"";
        at = begin + member.value.size();
    }

    if (ok) {
        out.append(json.substr(at));
        return out;
    }

    // Malformed: keep only the scanned prefix, and only if it has no
    // sensitive word left (a key the scan had not finished).
    const std::string_view rest = json.substr(at, scanned > at ? scanned - at : 0);

    if (!HasSensitiveWord(rest))
        out.append(rest);

    return out + " <cut: malformed>";
}

bool ContainsAnyNoCase(std::string_view text, std::span<const std::string_view> parts) {
    return std::any_of(parts.begin(), parts.end(),
                       [&](std::string_view part) { return FindNoCase(text, part) != std::string_view::npos; });
}

std::vector<JsonMember> JsonMembersWithKeyContaining(std::string_view json, std::span<const std::string_view> parts) {
    std::vector<JsonMember> out;
    Cursor c {json};
    c.SkipSpace();

    if (c.i < json.size())
        ScanValue(c, parts, out, 0);

    return out;
}

std::string_view JsonEventName(std::string_view json) {
    constexpr std::string_view key = "\"Name\"";
    const size_t keyAt = json.find(key);

    if (keyAt == std::string_view::npos)
        return {};

    size_t at = keyAt + key.size();

    while (at < json.size() && IsJsonSpace(json[at]))
        ++at;

    if (at >= json.size() || json[at] != ':')
        return {};

    ++at;

    while (at < json.size() && IsJsonSpace(json[at]))
        ++at;

    if (at >= json.size() || json[at] != '"')
        return {};

    const size_t start = at + 1;
    const size_t end = json.find('"', start);

    if (end == std::string_view::npos)
        return {};

    return json.substr(start, end - start);
}

std::optional<std::string_view> JsonStringField(std::string_view json, std::string_view key) {
    const size_t at = ValueStart(json, key);

    if (at == std::string_view::npos || at >= json.size() || json[at] != '"')
        return std::nullopt;

    size_t close = at + 1;

    while (close < json.size() && json[close] != '"')
        close += json[close] == '\\' ? 2 : 1;

    if (close >= json.size())
        return std::nullopt;

    return json.substr(at + 1, close - at - 1);
}

std::optional<double> JsonNumberField(std::string_view json, std::string_view key) {
    const size_t at = ValueStart(json, key);

    if (at == std::string_view::npos)
        return std::nullopt;

    size_t end = at;

    while (end < json.size() && (std::isdigit(static_cast<unsigned char>(json[end])) || json[end] == '-' ||
                                 json[end] == '+' || json[end] == '.' || json[end] == 'e' || json[end] == 'E')) {
        ++end;
    }

    if (end == at)
        return std::nullopt;

    const std::string text(json.substr(at, end - at));
    char* parsed = nullptr;
    const double value = std::strtod(text.c_str(), &parsed);

    if (parsed != text.c_str() + text.size() || !std::isfinite(value))
        return std::nullopt;

    return value;
}

std::vector<JsonScalar> JsonScalarsWithKeyContaining(std::string_view json, std::span<const std::string_view> parts) {
    std::vector<JsonScalar> found;

    for (const std::string_view part : parts)
        ScalarsForPart(json, part, found);

    // Text order; a key matched by more than one part once.
    std::sort(found.begin(), found.end(),
              [](const JsonScalar& a, const JsonScalar& b) { return a.key.data() < b.key.data(); });
    found.erase(std::unique(found.begin(), found.end(),
                            [](const JsonScalar& a, const JsonScalar& b) { return a.key.data() == b.key.data(); }),
                found.end());
    return found;
}

std::string OneLine(std::string_view text, size_t maxChars) {
    std::string line(text.substr(0, maxChars));

    for (char& c : line) {
        const auto u = static_cast<unsigned char>(c);

        if (u < 0x20 || u == 0x7F)
            c = ' ';
    }

    if (text.size() > maxChars)
        line += "... (" + std::to_string(text.size()) + " chars)";

    return line;
}

} // namespace fr

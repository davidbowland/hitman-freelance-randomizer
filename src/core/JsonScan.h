#pragma once

// A JSON member scanner for game event JSON (CpdSet keys at any depth), readers of an event's name and fields, and
// the credential redaction every logged event JSON goes through.

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// text contains any of parts, ignoring ASCII case (an empty part never matches).
bool ContainsAnyNoCase(std::string_view text, std::span<const std::string_view> parts);

// One member of a JSON object: its key and the raw text of its value (a
// scalar with its quotes, or a whole object or array).
struct JsonMember {
    std::string_view key;
    std::string_view value;
};

// Every member, at any depth, whose key contains any of parts (ignoring ASCII
// case), in text order. Members inside a matched value are not listed again.
// Malformed JSON stops the scan; what was found before is kept.
std::vector<JsonMember> JsonMembersWithKeyContaining(std::string_view json, std::span<const std::string_view> parts);

// A key and its value's text in single-line JSON.
struct JsonScalar {
    std::string_view key;
    std::string_view value;
};

// The keys containing any of parts whose value is a scalar (true, false,
// null, a number, or a string with its quotes), each once, in text order, in
// compact single-line JSON such as a CpdSet's. Keys whose value is an object
// or array are skipped.
std::vector<JsonScalar> JsonScalarsWithKeyContaining(std::string_view json, std::span<const std::string_view> parts);

// The text with control characters (line breaks, tabs) replaced by spaces,
// cut after maxChars characters with a "... (<total> chars)" note.
std::string OneLine(std::string_view text, size_t maxChars);

// --- JSON fields (single-line event JSON as ZDynamicObject_ToString writes it) ---

// The event's "Name" string in its JSON text, or empty.
std::string_view JsonEventName(std::string_view json);

// The first string value of key (exact key match) without its quotes, or empty.
std::optional<std::string_view> JsonStringField(std::string_view json, std::string_view key);

// The first number value of key (exact key match), or empty when missing or
// not a number.
std::optional<double> JsonNumberField(std::string_view json, std::string_view key);

// --- Credentials: never logged ---

// text contains a word that may carry credentials (token, ticket,
// authorization, session, password, refresh), ignoring ASCII case.
bool HasSensitiveWord(std::string_view text);

// The JSON with the value of every member whose key has a sensitive word (at
// any depth) replaced by "<redacted>". Text after a malformed point is cut
// (with " <cut: malformed>"), so nothing unscanned is returned.
std::string RedactJson(std::string_view json);

} // namespace fr

#include "doctest.h"

#include "JsonScan.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::array<std::string_view, 3> kCpdParts {"Payout", "Money", "Merces"};

} // namespace

TEST_CASE("contains_any_ignores_case") {
    constexpr std::array<std::string_view, 2> parts {"abc", ""};
    CHECK(fr::ContainsAnyNoCase("xxABcx", parts));
    CHECK_FALSE(fr::ContainsAnyNoCase("xyz", parts)); // the empty part never matches
}

TEST_CASE("json_members_with_key_at_any_depth") {
    constexpr std::array<std::string_view, 2> parts {"item", "reward"};
    const std::string_view json = R"({"Name":"CpdSet","Value":{"MyMoney":10,"InventoryItems":[{"Id":"a"},{"Id":"b"}],)"
                                  R"("Nested":{"LastReward":"x\"y","n":1},"itemcount": 3 },"Id":"z"})";
    const std::vector<fr::JsonMember> members = fr::JsonMembersWithKeyContaining(json, parts);
    REQUIRE(members.size() == 3);
    CHECK(members[0].key == "InventoryItems");
    CHECK(members[0].value == R"([{"Id":"a"},{"Id":"b"}])");
    CHECK(members[1].key == "LastReward");
    CHECK(members[1].value == R"("x\"y")");
    CHECK(members[2].key == "itemcount");
    CHECK(members[2].value == "3");

    // A matched object's own keys are not listed again.
    constexpr std::array<std::string_view, 1> outer {"reward"};
    const std::vector<fr::JsonMember> nested =
        fr::JsonMembersWithKeyContaining(R"({"Reward":{"RewardId":1},"b":2})", outer);
    REQUIRE(nested.size() == 1);
    CHECK(nested[0].value == R"({"RewardId":1})");

    // Strings that look like keys inside values are not keys.
    CHECK(fr::JsonMembersWithKeyContaining(R"({"a":"\"item\":1"})", parts).empty());

    // Malformed: what was found first is kept.
    const std::vector<fr::JsonMember> cut = fr::JsonMembersWithKeyContaining(R"({"item":1,"reward":[1,2)", parts);
    REQUIRE(cut.size() == 1);
    CHECK(cut[0].key == "item");
    CHECK(fr::JsonMembersWithKeyContaining("", parts).empty());
}

TEST_CASE("json_cpd_scalars") {
    constexpr std::string_view cpd =
        R"({"Name":"CpdSet","Value":{"MyMoney":4112.000000,"MyPayout":6750.000000,"Sapo_BasePayout":250.000000,)"
        R"("CPD_TotalMercesEarned":37844622,"PayoutTable":{"MyPayout":1},"Sapo_Name":"Payout","Other":1}})";
    const auto found = fr::JsonScalarsWithKeyContaining(cpd, kCpdParts);

    REQUIRE(found.size() == 5);
    CHECK(found[0].key == "MyMoney");
    CHECK(found[0].value == "4112.000000");
    CHECK(found[1].key == "MyPayout");
    CHECK(found[1].value == "6750.000000");
    CHECK(found[2].key == "Sapo_BasePayout");
    CHECK(found[2].value == "250.000000");
    CHECK(found[3].key == "CPD_TotalMercesEarned");
    CHECK(found[3].value == "37844622");
    // Nested scalars are found; the object-valued "PayoutTable" and the string
    // value "Payout" are not keys with scalars.
    CHECK(found[4].key == "MyPayout");
    CHECK(found[4].value == "1");
}

TEST_CASE("json_cpd_scalars_once_per_key") {
    // A key containing two parts, and a part twice in one key.
    constexpr std::string_view json = R"({"MercesPayout":5,"PayoutPayout":"x","Plain":2})";
    const auto found = fr::JsonScalarsWithKeyContaining(json, kCpdParts);

    REQUIRE(found.size() == 2);
    CHECK(found[0].key == "MercesPayout");
    CHECK(found[0].value == "5");
    CHECK(found[1].key == "PayoutPayout");
    CHECK(found[1].value == "\"x\"");

    CHECK(fr::JsonScalarsWithKeyContaining("", kCpdParts).empty());
    CHECK(fr::JsonScalarsWithKeyContaining(json, {}).empty());
}

TEST_CASE("json_one_line") {
    CHECK(fr::OneLine("a\nb\tc\r", 100) == "a b c ");
    CHECK(fr::OneLine("abcdef", 3) == "abc... (6 chars)");
    CHECK(fr::OneLine("abc", 3) == "abc");
    CHECK(fr::OneLine("", 3).empty());
    CHECK(fr::OneLine("a\x01"
                      "b\x7f",
                      100) == "a b ");
}

TEST_CASE("credentials_are_redacted") {
    CHECK(fr::HasSensitiveWord("Authorization"));
    CHECK(fr::HasSensitiveWord("ContractSessionId"));
    CHECK(fr::HasSensitiveWord("refresh_token"));
    CHECK(fr::HasSensitiveWord("x-ticket"));
    CHECK(fr::HasSensitiveWord("Password"));
    CHECK_FALSE(fr::HasSensitiveWord("RepositoryId"));

    const std::string redacted = fr::RedactJson(
        R"({"Name":"X","SessionId":"abc","Value":{"token":{"a":"secret"},"Item":"ok"},"auth":[{"Ticket":"t1"}]})");
    CHECK(
        redacted ==
        R"({"Name":"X","SessionId":"<redacted>","Value":{"token":"<redacted>","Item":"ok"},"auth":[{"Ticket":"<redacted>"}]})");
    CHECK(redacted.find("secret") == std::string::npos);
    CHECK(redacted.find("t1") == std::string::npos);

    // Nothing to redact: unchanged. A scalar is fine too.
    CHECK(fr::RedactJson(R"({"a":1})") == R"({"a":1})");
    CHECK(fr::RedactJson(R"("plain")") == R"("plain")");

    // Malformed: an unfinished sensitive member is never returned.
    const std::string cut = fr::RedactJson(R"({"a":1,"access_token":"abc)");
    CHECK(cut.find("abc") == std::string::npos);
    CHECK(cut.find("<cut: malformed>") != std::string::npos);
    CHECK(fr::RedactJson("not json token=abc").find("abc") == std::string::npos);
}

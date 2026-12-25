#include "doctest.h"

#include "ToiletSwitch.h"

#include <cstdint>
#include <initializer_list>

namespace {

constexpr int32_t kAll = fr::kOperationAll;
constexpr int32_t kNone = fr::kOperationNone;

// A level start on a switch of this type: the type it has afterwards.
int32_t AfterLevelStart(bool on, int32_t type) {
    return fr::ToiletSwitchTypeToWrite(on, type).value_or(type);
}

} // namespace

TEST_CASE("toilet switch: on reverses the game's switch, off gives it back") {
    for (const int32_t type : {kAll, kNone}) {
        CAPTURE(type);
        CHECK(AfterLevelStart(true, type) == kNone);
        CHECK(AfterLevelStart(false, type) == kAll);
    }
}

TEST_CASE("toilet switch: a restart that keeps the switch writes nothing more") {
    for (const bool on : {true, false}) {
        CAPTURE(on);

        for (const int32_t type : {kAll, kNone})
            CHECK_FALSE(fr::ToiletSwitchTypeToWrite(on, AfterLevelStart(on, type)).has_value());
    }
}

TEST_CASE("toilet switch: another type is left alone") {
    for (const bool on : {true, false}) {
        for (const int32_t type : {-1, 2, 5})
            CHECK_FALSE(fr::ToiletSwitchTypeToWrite(on, type).has_value());
    }
}

TEST_CASE("toilet switch: only a switch with the bathroom's trigger as its one input is as expected") {
    constexpr uintptr_t trigger = 0x1000;
    constexpr uintptr_t other = 0x2000;
    constexpr std::string_view name = "ZValueBool_Operation_Signal";

    CHECK(fr::ToiletSwitchAsExpected(name, {trigger}, trigger));
    CHECK_FALSE(fr::ToiletSwitchAsExpected("ZValueBool_Basic", {trigger}, trigger));
    CHECK_FALSE(fr::ToiletSwitchAsExpected("", {trigger}, trigger));
    CHECK_FALSE(fr::ToiletSwitchAsExpected(name, {}, trigger));
    CHECK_FALSE(fr::ToiletSwitchAsExpected(name, {other}, trigger));
    CHECK_FALSE(fr::ToiletSwitchAsExpected(name, {trigger, other}, trigger));
    CHECK_FALSE(fr::ToiletSwitchAsExpected(name, {0}, 0)); // neither found
}

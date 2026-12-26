#include "doctest.h"

#include "CampaignBooks.h"
#include "ClientReqs.h"
#include "Collections.h"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace {

// Entities of a made-up scene: two nested collections and three objectives.
constexpr uint64_t kKills = 0x1000;
constexpr uint64_t kOthers = 0x2000;
constexpr uint64_t kSuitOnly = 0x3000;
constexpr uint64_t kSniper = 0x4000;
constexpr uint64_t kSpotted = 0x5000;

const std::map<uint64_t, int32_t> kIds {{kSuitOnly, 3}, {kSniper, 38}, {kSpotted, 5}};
const std::set<uint64_t> kKnown {kKills, kOthers, kSuitOnly, kSniper, kSpotted};

} // namespace

TEST_CASE("campaign books: the first whole reference to each objective is kept") {
    const std::vector<std::vector<fr::BookRef>> collections {
        {{kKills, 0x1008}, {kOthers, 0x2008}},                            // a merged collection: no objective itself
        {{kSniper, 0}, {0, 0x4008}, {0x9999, 0x9998}, {kSniper, 0x4008}}, // broken or unknown ones come first
        {{kSniper, 0x4010}, {kSuitOnly, 0x3008}},                         // a second reference to the same objective
    };

    const std::map<int32_t, fr::BookRef> refs = fr::BookRefsById(collections, kIds);

    CHECK(refs == std::map<int32_t, fr::BookRef> {{3, {kSuitOnly, 0x3008}}, {38, {kSniper, 0x4008}}});
}

TEST_CASE("campaign books: only an array of known, whole references is replaced") {
    using Refs = std::vector<fr::BookRef>;

    // The game's own: collections. The mod's: definitions.
    CHECK(fr::BookArrayProblem(Refs {{kKills, 0x1008}, {kOthers, 0x2008}}, kKnown).empty());
    CHECK(fr::BookArrayProblem(Refs {{kSniper, 0x4008}}, kKnown).empty());

    CHECK_FALSE(fr::BookArrayProblem(Refs {}, kKnown).empty());
    CHECK_FALSE(fr::BookArrayProblem(Refs {{kKills, 0x1008}, {0x9999, 0x9998}}, kKnown).empty());
    CHECK_FALSE(fr::BookArrayProblem(Refs {{kKills, 0x1008}, {0, 0x2008}}, kKnown).empty());
    CHECK_FALSE(fr::BookArrayProblem(Refs {{kKills, 0x1008}, {kOthers, 0}}, kKnown).empty());
}

TEST_CASE("campaign books: a list keeps the pool's order and is never partial") {
    const std::map<int32_t, fr::BookRef> refs {
        {3, {kSuitOnly, 0x3008}}, {5, {kSpotted, 0x5008}}, {38, {kSniper, 0x4008}}};

    const fr::BookList whole = fr::MakeBookList(std::vector<int32_t> {38, 3, 5}, refs);
    CHECK(whole.why.empty());
    CHECK(whole.refs == std::vector<fr::BookRef> {{kSniper, 0x4008}, {kSuitOnly, 0x3008}, {kSpotted, 0x5008}});

    const fr::BookList missing = fr::MakeBookList(std::vector<int32_t> {38, 18, 5}, refs);
    CHECK(missing.refs.empty());
    CHECK(missing.why.find(fr::ClientReqLabel(18)) != std::string::npos);

    const fr::BookList none = fr::MakeBookList(std::vector<int32_t> {}, refs);
    CHECK(none.refs.empty());
    CHECK_FALSE(none.why.empty());
}

TEST_CASE("campaign books: the written header reads back as the same elements") {
    // One element too: that many bytes could be stored inline.
    for (const size_t count : {size_t {1}, size_t {8}}) {
        CAPTURE(count);
        std::vector<fr::BookRef> buffer;
        for (size_t i = 0; i < count; ++i)
            buffer.push_back({0x1000 + i * 0x100, 0x1008 + i * 0x100});

        const fr::RawArrayHeader header = fr::BookArrayHeader(reinterpret_cast<uintptr_t>(buffer.data()), count);
        const auto span = fr::ArrayElements(reinterpret_cast<uintptr_t>(&header), static_cast<uintptr_t>(header.begin),
                                            static_cast<uintptr_t>(header.end), header.third, sizeof(fr::BookRef), 256);

        REQUIRE(span);
        CHECK_FALSE(span->isInline);
        REQUIRE(span->count == count);
        const auto* elements = reinterpret_cast<const fr::BookRef*>(span->begin);
        CHECK(std::vector<fr::BookRef>(elements, elements + span->count) == buffer);
    }
}

TEST_CASE("campaign books: the game's list goes back only over what the mod wrote") {
    constexpr uint64_t kId = 0xf934e22962d2fd73;
    const fr::RawArrayHeader written = fr::BookArrayHeader(0x10000, 8);

    CHECK(fr::BookRestorable(kId, kId, written, written));

    CHECK_FALSE(fr::BookRestorable(kId + 1, kId, written, written));
    CHECK_FALSE(fr::BookRestorable(std::nullopt, kId, written, written));
    CHECK_FALSE(fr::BookRestorable(kId, kId, std::nullopt, written));

    // The game wrote any one of the three values since.
    for (uint64_t fr::RawArrayHeader::* field :
         {&fr::RawArrayHeader::begin, &fr::RawArrayHeader::end, &fr::RawArrayHeader::third}) {
        fr::RawArrayHeader changed = written;
        changed.*field += 16;
        CHECK_FALSE(fr::BookRestorable(kId, kId, changed, written));
    }
}

TEST_CASE("campaign books: every campaign type previewed has an index of its own that names it") {
    std::set<int32_t> indexes;

    for (const fr::ClientReqTypePreview& preview : fr::PreviewClientReqCampaignTypes(540499871, {}, {})) {
        CAPTURE(preview.name);
        const std::optional<int32_t> index = fr::CampaignTypeIndex(preview.name);
        REQUIRE(index);
        CHECK(fr::CampaignTypeNameForIndex(*index) == preview.name);
        indexes.insert(*index);
    }

    CHECK(indexes.size() == 8);
    CHECK_FALSE(fr::CampaignTypeIndex("Tax Evasion"));
    CHECK_FALSE(fr::CampaignTypeIndex(""));
}

#include "doctest.h"

#include "GameIds.h"
#include "LootAmounts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr std::string_view kScene = "assembly:/_pro/scenes/missions/elegant/scene_elegant_mild_sapo.entity";
constexpr std::array<fr::MoneyKind, fr::kMoneyKinds> kKinds {
    fr::MoneyKind::Safe, fr::MoneyKind::Crate, fr::MoneyKind::Mule, fr::MoneyKind::Vault, fr::MoneyKind::VaultPickup};

std::vector<int32_t> Amounts(fr::MoneyKind kind, size_t n) {
    std::vector<int32_t> out;
    out.reserve(n);

    // Many seeds and spawn numbers, as many campaigns would give.
    for (size_t i = 0; i < n; ++i)
        out.push_back(
            fr::RollLootAmount(static_cast<int32_t>(0x5EED0000u + i / 16), kScene, kind, static_cast<uint32_t>(i % 16))
                .amount);

    return out;
}

double Share(const std::vector<int32_t>& amounts, int32_t above) {
    return static_cast<double>(std::count_if(amounts.begin(), amounts.end(), [&](int32_t a) { return a > above; })) /
           static_cast<double>(amounts.size());
}

int32_t Median(std::vector<int32_t> amounts) {
    std::nth_element(amounts.begin(), amounts.begin() + static_cast<std::ptrdiff_t>(amounts.size() / 2), amounts.end());
    return amounts[amounts.size() / 2];
}

} // namespace

TEST_CASE("loot_amount_money_item_sizes") {
    // Each money item by its TBLU or its TEMP.
    CHECK(fr::MoneyItemSizeOf(fr::kMoneyItemSmallTblu) == fr::MoneyItemSize::Small);
    CHECK(fr::MoneyItemSizeOf(fr::kMoneyItemSmallTemp) == fr::MoneyItemSize::Small);
    CHECK(fr::MoneyItemSizeOf(fr::kMoneyItemMediumTblu) == fr::MoneyItemSize::Medium);
    CHECK(fr::MoneyItemSizeOf(fr::kMoneyItemMediumTemp) == fr::MoneyItemSize::Medium);
    CHECK(fr::MoneyItemSizeOf(fr::kMoneyItemLargeTblu) == fr::MoneyItemSize::Large);
    CHECK(fr::MoneyItemSizeOf(fr::kMoneyItemLargeTemp) == fr::MoneyItemSize::Large);
    CHECK(fr::MoneyItemSizeOf(0x008DEEB5FD16A5B0ull) == fr::MoneyItemSize::RewardCrate); // crate merces option's item
    CHECK(std::string_view(fr::MoneyItemSizeName(fr::MoneyItemSize::RewardCrate)) == "reward crate");
    CHECK(fr::MoneyItemSizeOf(0) == fr::MoneyItemSize::None);
    CHECK(fr::MoneyItemSizeOf(0x00B09C0C1A885059ull) == fr::MoneyItemSize::None); // the mules' ZSpatialEntity spawns
    CHECK(fr::MoneyItemSizeOf(0x007F98BF08B2FF1Bull) == fr::MoneyItemSize::None); // a money stack, not an item
}

TEST_CASE("loot_amount_classify_by_owner") {
    using K = fr::LootKind;
    const auto classify = [](fr::MoneyItemSize size, std::initializer_list<K> owners) {
        const std::vector<K> list(owners);
        return fr::ClassifyMoneyItem(size, list);
    };

    // Mule: money stack inside the money-mule setpiece (item -> stack #39 -> mule #8).
    auto g = classify(fr::MoneyItemSize::Small, {K::MoneyStack, K::MoneyMule});
    CHECK(g.kind == fr::MoneyKind::Mule);
    CHECK(g.known);

    // Safe: the large stack inside the safe setpiece, whatever the item size.
    g = classify(fr::MoneyItemSize::Small, {K::MoneyStack, K::Safe});
    CHECK(g.kind == fr::MoneyKind::Safe);
    CHECK(g.known);

    // Crate merces: any crate setpiece.
    for (const K crate : {K::Stash, K::StashItems, K::SupplyCrate, K::SelectableMerces, K::SelectableItem}) {
        g = classify(fr::MoneyItemSize::Small, {K::GlobalMoney, crate, K::Safe});
        CHECK(g.kind == fr::MoneyKind::Crate);
        CHECK(g.known);
    }

    // The innermost deciding owner wins.
    CHECK(classify(fr::MoneyItemSize::Large, {K::MoneyMule, K::Safe}).kind == fr::MoneyKind::Mule);

    // No deciding owner: by size, unknown.
    g = classify(fr::MoneyItemSize::Small, {});
    CHECK(g.kind == fr::MoneyKind::Mule);
    CHECK_FALSE(g.known);
    g = classify(fr::MoneyItemSize::Medium, {K::MoneyStack, K::GlobalMoney, K::MoneyEarnToken, K::MoneyItem});
    CHECK(g.kind == fr::MoneyKind::Safe);
    CHECK_FALSE(g.known);
    CHECK(classify(fr::MoneyItemSize::Large, {}).kind == fr::MoneyKind::Safe);
    CHECK(classify(fr::MoneyItemSize::None, {}).kind == fr::MoneyKind::Mule);
    // The crate merces item: Crate from its selectable-item owner, and by size when no owner is found.
    g = classify(fr::MoneyItemSize::RewardCrate, {K::SelectableItem});
    CHECK(g.kind == fr::MoneyKind::Crate);
    CHECK(g.known);
    g = classify(fr::MoneyItemSize::RewardCrate, {});
    CHECK(g.kind == fr::MoneyKind::Crate);
    CHECK_FALSE(g.known);
}

TEST_CASE("loot_amount_vault_loose_merces_are_their_own_kind") {
    using K = fr::LootKind;
    const auto classify = [](uint64_t itemId, const std::vector<uint64_t>& above, const std::vector<K>& owners) {
        return fr::ClassifyMoneyItem(fr::MoneyItemSize::Small, owners, fr::IsVaultPickup(itemId, above));
    };

    // New York: the loose merces in the vault (item 5b58bfa322200002 under
    // ZItemSpawner 5b58bfa3222173fa) are known as such, by either id.
    const std::vector<uint64_t> spawner {0x1234ull, 0x5b58bfa3222173faull, 0x006f1b125c1acd3bull};

    // Whatever setpiece is above them.
    const std::vector<std::vector<K>> ownerLists {{}, {K::MoneyStack}, {K::Safe}, {K::SupplyCrate}};

    for (const std::vector<K>& owners : ownerLists) {
        const fr::MoneyKindGuess byItem = classify(0x5b58bfa322200002ull, {}, owners);
        CHECK(byItem.kind == fr::MoneyKind::VaultPickup);
        CHECK(byItem.known);
        const fr::MoneyKindGuess bySpawner = classify(0x77ull, spawner, owners);
        CHECK(bySpawner.kind == fr::MoneyKind::VaultPickup);
        CHECK(bySpawner.known);
    }

    // The money of the mule setpiece in the vault is not taken for them: its owners decide.
    const std::vector<uint64_t> setpiece {0x01e018a77e7655caull, 0x07605304064b5adbull};
    CHECK_FALSE(fr::IsVaultPickup(0xa4eb51f995ac0002ull, setpiece));
    CHECK_FALSE(classify(0xa4eb51f995ac0002ull, setpiece, {}).known);
    CHECK(classify(0xa4eb51f995ac0002ull, setpiece, {K::MoneyStack, K::MoneyMule}).known);
    CHECK_FALSE(fr::IsVaultPickup(0, {}));
}

TEST_CASE("loot_amount_bounds_and_step") {
    for (const fr::MoneyKind kind : kKinds) {
        const fr::LootAmountRange range = fr::LootAmountRangeOf(kind);

        for (const int32_t a : Amounts(kind, 20'000)) {
            CHECK(a % fr::kLootAmountStep == 0);
            CHECK(a >= range.lo);
            CHECK(a <= range.hi);
        }
    }
}

TEST_CASE("loot_amount_deterministic") {
    for (const fr::MoneyKind kind : kKinds) {
        for (uint32_t i = 0; i < 50; ++i) {
            const fr::LootAmountRoll a = fr::RollLootAmount(-1081469652, kScene, kind, i);
            const fr::LootAmountRoll b = fr::RollLootAmount(-1081469652, kScene, kind, i);
            CHECK(a.amount == b.amount);
            CHECK(a.draw.value == b.draw.value);
            CHECK(a.draw.tries == b.draw.tries);
        }
    }

    // The scene resource is hashed case-insensitively (as dials).
    CHECK(fr::RollLootAmount(7, "Assembly:/X.entity", fr::MoneyKind::Safe, 3).amount ==
          fr::RollLootAmount(7, "assembly:/x.entity", fr::MoneyKind::Safe, 3).amount);
}

TEST_CASE("loot_amount_items_differ") {
    // Eight mules in one scene: not all the same amount (and most differ).
    for (const fr::MoneyKind kind : kKinds) {
        std::set<int32_t> distinct;

        for (uint32_t i = 0; i < 8; ++i)
            distinct.insert(fr::RollLootAmount(-1081469652, kScene, kind, i).amount);

        CHECK(distinct.size() >= 5);
    }

    // The hash depends on every input.
    const uint64_t h = fr::LootAmountHash(42, kScene, fr::MoneyKind::Mule, 0);
    CHECK(h != fr::LootAmountHash(43, kScene, fr::MoneyKind::Mule, 0));
    CHECK(h != fr::LootAmountHash(42, "assembly:/other.entity", fr::MoneyKind::Mule, 0));
    CHECK(h != fr::LootAmountHash(42, kScene, fr::MoneyKind::Safe, 0));
    CHECK(h != fr::LootAmountHash(42, kScene, fr::MoneyKind::Mule, 1));

    // Over many seeds, spawn #0 and spawn #1 rarely agree.
    size_t same = 0;

    for (int32_t seed = 1; seed <= 1000; ++seed) {
        same += fr::RollLootAmount(seed, kScene, fr::MoneyKind::Mule, 0).amount ==
                fr::RollLootAmount(seed, kScene, fr::MoneyKind::Mule, 1).amount;
    }

    CHECK(same < 100);
}

TEST_CASE("loot_amount_shape") {
    constexpr size_t n = 40'000;

    // Safe: center ~3,600, a few percent above 8,000, reaching 10,000.
    const std::vector<int32_t> safe = Amounts(fr::MoneyKind::Safe, n);
    CHECK(Median(safe) >= 3400);
    CHECK(Median(safe) <= 3850);
    CHECK(Share(safe, 8000) >= 0.008);
    CHECK(Share(safe, 8000) <= 0.12);
    CHECK(*std::max_element(safe.begin(), safe.end()) >= 9600);
    CHECK(*std::min_element(safe.begin(), safe.end()) <= 1650);

    // Crate: center ~1,250, a thin tail toward 5,000.
    const std::vector<int32_t> crate = Amounts(fr::MoneyKind::Crate, n);
    CHECK(Median(crate) >= 1150);
    CHECK(Median(crate) <= 1350);
    CHECK(Share(crate, 2500) >= 0.07);
    CHECK(Share(crate, 2500) <= 0.16);
    CHECK(Share(crate, 4000) > 0.0);
    CHECK(Share(crate, 4000) <= 0.03);
    CHECK(*std::max_element(crate.begin(), crate.end()) >= 4700);
    CHECK(*std::min_element(crate.begin(), crate.end()) <= 350);

    // Mule: center ~1,150, a few percent below 500 and above 2,500.
    const std::vector<int32_t> mule = Amounts(fr::MoneyKind::Mule, n);
    CHECK(Median(mule) >= 1075);
    CHECK(Median(mule) <= 1250);
    CHECK(Share(mule, 2500) >= 0.04);
    CHECK(Share(mule, 2500) <= 0.12);
    CHECK(1.0 - Share(mule, 499) >= 0.04);
    CHECK(1.0 - Share(mule, 499) <= 0.11);
    CHECK(*std::max_element(mule.begin(), mule.end()) >= 3300);
    CHECK(*std::min_element(mule.begin(), mule.end()) <= 350);

    // Bank vault: center ~8,600, ~4% above 20,000, reaching 25,000, never below 4,000.
    const std::vector<int32_t> vault = Amounts(fr::MoneyKind::Vault, n);
    CHECK(Median(vault) >= 8200);
    CHECK(Median(vault) <= 9000);
    CHECK(Share(vault, 20000) >= 0.025);
    CHECK(Share(vault, 20000) <= 0.06);
    CHECK(Share(vault, 15000) >= 0.10);
    CHECK(Share(vault, 15000) <= 0.18);
    CHECK(*std::max_element(vault.begin(), vault.end()) >= 24500);
    CHECK(*std::min_element(vault.begin(), vault.end()) <= 4200);

    // The vault's loose merces: the safe's shape.
    const std::vector<int32_t> pickup = Amounts(fr::MoneyKind::VaultPickup, n);
    CHECK(std::abs(Median(pickup) - Median(safe)) <= 150);
    CHECK(Share(pickup, 8000) == doctest::Approx(Share(safe, 8000)).epsilon(0.15));
    CHECK(*std::max_element(pickup.begin(), pickup.end()) >= 9600);
    CHECK(*std::min_element(pickup.begin(), pickup.end()) <= 1650);

    // No pile-up at the bounds (redrawn, not clamped): the end steps hold no
    // more than a few times their neighbors.
    for (const fr::MoneyKind kind : kKinds) {
        const fr::LootAmountRange range = fr::LootAmountRangeOf(kind);
        const std::vector<int32_t>& a = kind == fr::MoneyKind::Safe    ? safe
                                        : kind == fr::MoneyKind::Crate ? crate
                                        : kind == fr::MoneyKind::Mule  ? mule
                                        : kind == fr::MoneyKind::Vault ? vault
                                                                       : pickup;
        const auto count = [&](int32_t v) { return std::count(a.begin(), a.end(), v); };
        const auto lo = static_cast<int32_t>(range.lo);
        const auto hi = static_cast<int32_t>(range.hi);
        CHECK(count(lo) <= 3 * count(lo + 50) + 5);
        CHECK(count(hi) <= 3 * count(hi - 50) + 5);
    }
}

TEST_CASE("loot_amount_draws: the vault's loose merces and the other kinds never move each other's amounts") {
    using K = fr::MoneyKind;
    // Each kind's amounts in one load, in the order its items came.
    const auto load = [](const std::vector<K>& order) {
        fr::LootAmountDraws draws;
        std::map<K, std::vector<int32_t>> amounts;

        for (const K kind : order)
            amounts[kind].push_back(draws.Next(-1081469652, kScene, kind).roll.amount);

        return amounts;
    };

    const auto without = load({K::Vault, K::Safe, K::Mule, K::Crate, K::Safe, K::Mule, K::Crate, K::Safe});
    const auto alone = load({K::VaultPickup});

    for (const std::vector<K>& order : {
             std::vector<K> {K::VaultPickup, K::Vault, K::Safe, K::Mule, K::Crate, K::Safe, K::Mule, K::Crate, K::Safe},
             std::vector<K> {K::Vault, K::Safe, K::Mule, K::Crate, K::VaultPickup, K::Safe, K::Mule, K::Crate, K::Safe},
             std::vector<K> {K::Crate, K::Crate, K::Mule, K::Mule, K::Safe, K::Safe, K::Safe, K::Vault, K::VaultPickup},
         }) {
        auto with = load(order);
        CHECK(with[K::VaultPickup] == alone.at(K::VaultPickup));
        with.erase(K::VaultPickup);
        CHECK(with == without);
    }
}

TEST_CASE("loot_amount_draws: the vault's loose merces don't copy a safe's amount") {
    size_t same = 0;

    for (int32_t seed = 1; seed <= 1000; ++seed) {
        fr::LootAmountDraws draws;
        const int32_t safe = draws.Next(seed, kScene, fr::MoneyKind::Safe).roll.amount;
        same += draws.Next(seed, kScene, fr::MoneyKind::VaultPickup).roll.amount == safe;
    }

    CHECK(same < 100);
}

TEST_CASE("loot_amount_draws: the vault's loose merces follow the safe bounds") {
    // Ranges that don't overlap: safe, crate, mule, vault.
    fr::LootAmountDraws draws;
    draws.SetBounds({{{20000, 30000}, {250, 500}, {1000, 2000}, {50000, 60000}}});
    std::set<int32_t> distinct;

    for (int i = 0; i < 500; ++i) {
        const int32_t amount = draws.Next(77, kScene, fr::MoneyKind::VaultPickup).roll.amount;
        CHECK(amount >= 20000);
        CHECK(amount <= 30000);
        distinct.insert(amount);
    }

    CHECK(distinct.size() > 50);

    // The rack keeps the vault bounds.
    const int32_t rack = draws.Next(77, kScene, fr::MoneyKind::Vault).roll.amount;
    CHECK(rack >= 50000);
    CHECK(rack <= 60000);
}

TEST_CASE("loot_amount_draws: a restart repeats the amounts") {
    fr::LootAmountDraws draws;
    const auto play = [&] {
        std::vector<int32_t> amounts;

        for (const fr::MoneyKind kind : kKinds) {
            for (int i = 0; i < 4; ++i)
                amounts.push_back(draws.Next(42, kScene, kind).roll.amount);
        }

        return amounts;
    };

    const std::vector<int32_t> first = play();
    CHECK(play() != first); // the same load going on: later draws
    draws.Restart();
    CHECK(play() == first);
}

TEST_CASE("loot_amount_names") {
    CHECK(std::string_view(fr::MoneyKindName(fr::MoneyKind::Safe)) == "safe");
    CHECK(std::string_view(fr::MoneyKindName(fr::MoneyKind::Crate)) == "supply crate");
    CHECK(std::string_view(fr::MoneyKindName(fr::MoneyKind::Mule)) == "money mule");
    CHECK(std::string_view(fr::MoneyKindName(fr::MoneyKind::Vault)) == "bank vault");
    // The log tells the vault's loose merces from every other kind.
    std::set<std::string_view> names;

    for (const fr::MoneyKind kind : kKinds)
        names.insert(fr::MoneyKindName(kind));

    CHECK(names.size() == kKinds.size());
    CHECK(std::string_view(fr::LootAmountKey(fr::MoneyKind::Vault)) == "vault");
    CHECK(std::string_view(fr::MoneyItemSizeName(fr::MoneyItemSize::Medium)) == "medium");
    CHECK(fr::LootAmountStream(fr::MoneyKind::Safe) != fr::LootAmountStream(fr::MoneyKind::Mule));
    CHECK(fr::LootAmountStream(fr::MoneyKind::Crate) != fr::LootAmountStream(fr::MoneyKind::Mule));
    CHECK(fr::LootAmountStream(fr::MoneyKind::Vault) != fr::LootAmountStream(fr::MoneyKind::Mule));
    CHECK(fr::LootAmountStream(fr::MoneyKind::Vault) != fr::LootAmountStream(fr::MoneyKind::Safe));
}

TEST_CASE("loot_amount_bounds: sanitizing clamps and swaps") {
    const fr::LootBoundsFix ok = fr::SanitizeLootAmountBounds(250, 5000);
    CHECK(ok.bounds == fr::LootAmountBounds {250, 5000});
    CHECK_FALSE(ok.rounded);
    CHECK_FALSE(ok.clamped);
    CHECK_FALSE(ok.swapped);

    const fr::LootBoundsFix swapped = fr::SanitizeLootAmountBounds(9000, 2000);
    CHECK(swapped.bounds == fr::LootAmountBounds {2000, 9000});
    CHECK(swapped.swapped);
    CHECK_FALSE(swapped.clamped);

    const fr::LootBoundsFix clamped = fr::SanitizeLootAmountBounds(-5, 2'000'000);
    CHECK(clamped.bounds == fr::LootAmountBounds {fr::kMinLootAmount, fr::kMaxLootAmount});
    CHECK(clamped.clamped);
    CHECK_FALSE(clamped.swapped);

    const fr::LootBoundsFix both = fr::SanitizeLootAmountBounds(500'000, 0);
    CHECK(both.bounds == fr::LootAmountBounds {fr::kMinLootAmount, fr::kMaxLootAmount});
    CHECK(both.clamped);
    CHECK(both.swapped);
}

TEST_CASE("loot_amount_bounds: bounds off the step are rounded, so every amount stays in range") {
    const fr::LootBoundsFix odd = fr::SanitizeLootAmountBounds(260, 290);
    CHECK(odd.bounds == fr::LootAmountBounds {250, 300});
    CHECK(odd.rounded);
    CHECK_FALSE(odd.clamped);
    CHECK_FALSE(odd.swapped);

    CHECK(fr::SanitizeLootAmountBounds(275, 324).bounds == fr::LootAmountBounds {300, 300}); // halves up
    CHECK(fr::SanitizeLootAmountBounds(10, 20).bounds == fr::LootAmountBounds {50, 50});
    CHECK(fr::SanitizeLootAmountBounds(99'990, 100'024).bounds == fr::LootAmountBounds {100'000, 100'000});

    // Every snapped amount of every kind lies within the sanitized bounds.
    for (const auto& [min, max] : {std::pair {260, 290}, std::pair {1010, 1040}, std::pair {77, 123}}) {
        const fr::LootAmountBounds bounds = fr::SanitizeLootAmountBounds(min, max).bounds;

        for (const fr::MoneyKind kind : kKinds) {
            const fr::LootAmountRange range = fr::LootAmountRangeOf(kind, bounds);

            for (int32_t seed = 0; seed < 200; ++seed) {
                const int64_t amount = fr::RollLootAmount(seed, "scene_x", kind, 0x1234 + seed, range).amount;
                CHECK(amount >= bounds.min);
                CHECK(amount <= bounds.max);
                CHECK(amount % fr::kLootAmountStep == 0);
            }
        }
    }
}

TEST_CASE("loot_amount_bounds: the default bounds draw exactly as before") {
    for (const fr::MoneyKind kind : kKinds) {
        const fr::LootAmountRange a = fr::LootAmountRangeOf(kind);
        const fr::LootAmountRange b = fr::LootAmountRangeOf(kind, fr::DefaultLootAmountBounds(kind));
        CHECK(a.median == b.median);
        CHECK(a.sigma == b.sigma);
        CHECK(a.lo == b.lo);
        CHECK(a.hi == b.hi);

        for (uint32_t i = 0; i < 200; ++i)
            CHECK(fr::RollLootAmount(-1081469652, kScene, kind, i).amount ==
                  fr::RollLootAmount(-1081469652, kScene, kind, i, b).amount);
    }
}

TEST_CASE("loot_amount_bounds: other bounds hold every amount and keep the shape") {
    // Safes at 10,000-60,000: the same place of the median (log scale), the same share redrawn.
    const fr::LootAmountRange def = fr::LootAmountRangeOf(fr::MoneyKind::Safe);
    const fr::LootAmountRange wide = fr::LootAmountRangeOf(fr::MoneyKind::Safe, {10000, 60000});
    CHECK(wide.lo == 10000.0);
    CHECK(wide.hi == 60000.0);
    CHECK(wide.median > 10000.0);
    CHECK(wide.median < 60000.0);
    CHECK(std::log(wide.median / wide.lo) / std::log(wide.hi / wide.lo) ==
          doctest::Approx(std::log(def.median / def.lo) / std::log(def.hi / def.lo)));
    CHECK((std::log(wide.lo / wide.median) / wide.sigma) == doctest::Approx(std::log(def.lo / def.median) / def.sigma));

    std::set<int32_t> distinct;

    for (uint32_t i = 0; i < 2000; ++i) {
        const int32_t amount = fr::RollLootAmount(77, kScene, fr::MoneyKind::Safe, i, wide).amount;
        CHECK(amount >= 10000);
        CHECK(amount <= 60000);
        CHECK(amount % fr::kLootAmountStep == 0);
        distinct.insert(amount);
    }

    CHECK(distinct.size() > 100);

    // Equal bounds: always that amount.
    const fr::LootAmountRange fixed = fr::LootAmountRangeOf(fr::MoneyKind::Mule, {2000, 2000});
    CHECK(fixed.sigma == 0.0);

    for (uint32_t i = 0; i < 50; ++i)
        CHECK(fr::RollLootAmount(5, kScene, fr::MoneyKind::Mule, i, fixed).amount == 2000);

    // A bound off the step: amounts stay inside it, in steps of 50.
    const fr::LootAmountRange odd = fr::LootAmountRangeOf(fr::MoneyKind::Crate, {275, 1025});

    for (uint32_t i = 0; i < 500; ++i) {
        const int32_t amount = fr::RollLootAmount(9, kScene, fr::MoneyKind::Crate, i, odd).amount;
        CHECK(amount >= 300);
        CHECK(amount <= 1000);
    }
}

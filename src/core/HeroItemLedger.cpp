#include "HeroItemLedger.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace fr {

std::optional<HeroItemEvent> ParseHeroItemEvent(std::string_view name) {
    if (name == "ItemPickedUp")
        return HeroItemEvent::PickedUp;
    if (name == "ItemRemovedFromInventory")
        return HeroItemEvent::Removed;
    if (name == "ItemDropped")
        return HeroItemEvent::Dropped;
    if (name == "ItemThrown")
        return HeroItemEvent::Thrown;
    return std::nullopt;
}

void HeroItemLedger::Tick(double seconds) {
    if (seconds > 0)
        m_Clock += seconds;
}

void HeroItemLedger::Expect(const Guid& id, bool given) {
    Entry& e = m_Items[id];

    if (given) {
        ++e.given;
        ++e.givenPending;
        e.doubts.given = true;
    }
    else {
        ++e.own;
        e.ownPending.push_back(m_Clock);
        ++e.sources.created;
    }
}

void HeroItemLedger::HandedOut(const Guid& id) {
    Entry& e = m_Items[id];
    ++e.own;
    e.ownPending.push_back(m_Clock);
    ++e.sources.handedOut;
}

void HeroItemLedger::Retract(const Guid& id, bool given) {
    const auto it = m_Items.find(id);

    if (it == m_Items.end())
        return;

    Entry& e = it->second;

    if (given) {
        if (e.givenPending > 0 && e.given > 0) {
            --e.givenPending;
            --e.given;
        }
    }
    else {
        e.doubts.failedCreate = true;

        if (!e.ownPending.empty() && e.own > 0) {
            e.ownPending.pop_back();
            --e.own;

            if (e.sources.created > 0)
                --e.sources.created;
        }
    }
}

void HeroItemLedger::SupplierBriefcase(const Guid& id) {
    m_Items[id].doubts.supplierBriefcase = true;
}

void HeroItemLedger::Event(HeroItemEvent event, const Guid& id, double at) {
    Entry& e = m_Items[id];

    if (event == HeroItemEvent::PickedUp) {
        if (e.givenPending > 0)
            --e.givenPending; // a given item arriving: counted at its Expect
        else if (!e.ownPending.empty()) {
            // The newest delivery's, when it is recent enough; else nothing says which copy this is.
            if (m_Clock - e.ownPending.back() <= kDeliveryPickupSeconds) {
                e.ownPending.pop_back();
                e.doubts.pickup = e.doubts.pickup || e.sources.removed > 0;
            }
            else {
                e.ownPending.erase(e.ownPending.begin());
                e.doubts.pickup = true;
            }
        }
        else if (e.givenOut > 0) {
            --e.givenOut; // a given item he dropped, picked up again
            ++e.given;
        }
        else {
            ++e.own;
            ++e.sources.pickedUp;
        }
        return;
    }

    // A removal of another kind just after one of this id is the same removal.
    if (e.lastRemoval && *e.lastRemoval != event && std::abs(at - e.lastRemovalAt) <= kHeroItemSameRemovalSeconds) {
        e.lastRemoval.reset();
        return;
    }

    if (e.lastRemoval == HeroItemEvent::Removed)
        e.doubts.bareRemoval = true; // its pair never came

    e.lastRemoval = event;
    e.lastRemovalAt = at;

    if (e.given > 0) {
        --e.given;
        ++e.givenOut;
        e.givenPending = std::min(e.givenPending, e.given);
    }
    else if (e.own > 0) {
        --e.own;

        // Which copy left isn't known: the oldest delivery stays, so a pickup to come is sooner a late one.
        if (e.ownPending.size() > e.own)
            e.ownPending.resize(e.own);

        ++e.sources.removed;
    }
    else {
        e.doubts.extraRemoval = true;
    }
}

size_t HeroItemLedger::Own(const Guid& id) const {
    const auto it = m_Items.find(id);
    return it == m_Items.end() ? 0 : it->second.own;
}

size_t HeroItemLedger::Given(const Guid& id) const {
    const auto it = m_Items.find(id);
    return it == m_Items.end() ? 0 : it->second.given;
}

size_t HeroItemLedger::GivenPending(const Guid& id) const {
    const auto it = m_Items.find(id);
    return it == m_Items.end() ? 0 : it->second.givenPending;
}

LedgerDoubts HeroItemLedger::Doubts(const Guid& id) const {
    LedgerDoubts out;

    if (const auto it = m_Items.find(id); it != m_Items.end()) {
        out = it->second.doubts;
        // The last removal, its pair not come (yet).
        out.bareRemoval = out.bareRemoval || it->second.lastRemoval == HeroItemEvent::Removed;
    }

    out.unread = m_Unread;
    return out;
}

OwnSources HeroItemLedger::Sources(const Guid& id) const {
    const auto it = m_Items.find(id);
    return it == m_Items.end() ? OwnSources {} : it->second.sources;
}

std::string DescribeOwnSources(const OwnSources& sources) {
    std::string out;
    const auto add = [&](size_t count, std::string_view what, bool countFirst) {
        if (count == 0)
            return;
        if (!out.empty())
            out += ", ";
        out += countFirst ? std::to_string(count) + " " + std::string(what)
                          : std::string(what) + " " + std::to_string(count);
    };
    add(sources.handedOut, "handed out", false);
    add(sources.created, "the mod's CreateItem", false);
    add(sources.pickedUp, "picked up", false);
    add(sources.removed, "removed", true);
    return out.empty() ? std::string("none") : out;
}

LockpickCarry HeroItemLedger::Carry(const std::function<bool(const Guid&)>& isLockpick) const {
    LockpickCarry out;

    // Given items of other kinds (the item grants') are not lockpicks either.
    for (const auto& [id, e] : m_Items) {
        if ((e.own == 0 && e.given == 0) || !isLockpick || !isLockpick(id))
            continue;
        out.own += e.own;
        out.given += e.given;
    }

    return out;
}

std::vector<Guid> HeroItemLedger::Carried() const {
    std::vector<Guid> out;

    for (const auto& [id, e] : m_Items) {
        if (e.own + e.given > 0)
            out.push_back(id);
    }

    return out;
}

std::vector<Guid> HeroItemLedger::Touched() const {
    std::vector<Guid> out;

    for (const auto& [id, e] : m_Items) {
        if (e.sources.handedOut + e.sources.created + e.sources.pickedUp > 0)
            out.push_back(id);
    }

    return out;
}

} // namespace fr

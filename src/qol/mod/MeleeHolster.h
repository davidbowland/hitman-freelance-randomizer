#pragma once

// Holstering long melee weapons (holster_long_melee; see qol/core/LongMeleeHolster.h). Writes the "HolsterAbility" of
// each long melee weapon 47 can't holster (eHolsterTemporarilyOnly, what the katana has) in pro.repo, in place, at
// the same moments as MaceConceal, so a weapon built after that goes on 47's back. The strings are copied with
// ZString's own refcounting: the new text from another pro.repo entry that holds it, the vanilla text kept in a
// ZString this holds, and put back at a non-Freelancer scene, with the option off and at mod unload.

#include "Guid.h"
#include "Repository.h"

#include <Glacier/ZString.h>

#include <set>

class MeleeHolster {
public:
    explicit MeleeHolster(ProRepository& p_Repo) : m_Repo(p_Repo) {}

    // Game thread: makes every long melee weapon holsterable (logged).
    void Apply(const char* p_When) noexcept;

    // Game thread: puts back every value this wrote that still holds it. A weapon whose write faults stays in Items,
    // so the next restore tries it again.
    void Restore(const char* p_When) noexcept;

    // Game thread: the weapons this wrote and has not put back.
    const std::set<fr::Guid>& Items() const { return m_Written; }

private:
    ProRepository& m_Repo;
    ZString m_Vanilla; // eCanNotBeHolstered as the game holds it (refcount held), once m_HasVanilla
    bool m_HasVanilla = false;
    std::set<fr::Guid> m_Written;
    bool m_LoggedWeapons = false; // the weapons are logged by name once per session
};

#pragma once

// The common objectives settings (client_reqs, client_reqs_mode, client_reqs_exclude) each syndicate was chosen with.
// A syndicate keeps its objectives, so a rewrite or a repair of them follows these settings, not ones changed since
// (which are the next syndicate's). In the code a syndicate is a "campaign", known by the seed it was generated with.

#include "ClientReqs.h"

#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

struct ClientReqSettings {
    bool on = false;
    ClientReqMode mode = kDefaultClientReqMode;
    std::set<int32_t> excluded;

    bool operator==(const ClientReqSettings&) const = default;
};

class SyndicateSettings {
public:
    // More than the syndicate under way: the game can go back to a started one after others were chosen
    // (HeldCampaign.h).
    static constexpr size_t kMaxKept = 8;

    // Keeps this syndicate's settings (in place of any it had), dropping the oldest past kMaxKept. A seed of 0 is
    // unknown and not kept.
    void Keep(int32_t seed, ClientReqSettings settings);
    // Null when none are kept. Valid until the next Keep.
    const ClientReqSettings* Find(int32_t seed) const;

    // [campaign] client_reqs_settings: "<seed> <on|off> <mode> <excluded ids>" per syndicate, oldest first, separated
    // by '|'.
    std::string Text() const;
    // Entries that can't be read are skipped.
    static SyndicateSettings Parse(std::string_view text);

private:
    struct Kept {
        int32_t seed;
        ClientReqSettings settings;
    };
    std::vector<Kept> m_Kept;
};

} // namespace fr

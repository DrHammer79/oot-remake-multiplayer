#pragma once
// fix-rewards-items-off-0144: what marks an item "given once for the group" is shared only when the items are.
// With LICHII_COOP_ITEMS=0 the bags, bottles, wallets and heart pieces stay each player's own; sharing the Bool
// that says "this prize was given" then took the prize from everyone but the first winner (Anju's bottle, the
// galleries, a scrub's sale, a Great Fairy's gift). Items on: every switch is as it was.
// One decision for every site in coop_hook.cpp (the start merge, the watcher's pickups, the hold, the guard).
#include <cstdint>
#include <string_view>
#include <vector>

#include "coop/host/game_items.hpp"
#include "coop/protocol/messages/flags.hpp"

namespace CoopItemOnce {

struct Gate {
    bool items = true;        // LICHII_COOP_ITEMS not 0: the item flags are shared
    bool rewards = true;      // row 272's once-per-save reward Bools (game_items.hpp rewards::)
    bool scrub_sale = true;   // a Business Scrub's one-time sale (coop_scrub_sale.h kSaleFlags)
    bool gifts = true;        // one-time gifts (coop_shop_sale.h kOnceGifts: Great Fairies, cows, ...)
    bool shop_sale = false;   // a randomizer seed's one-time shelves (sold counters)
};

// `items_env`: LICHII_COOP_ITEMS ("" when unset); the other switches as the hook reads them.
inline Gate For(std::string_view items_env, bool scrub_sale_on, bool shop_sale_on, bool seed_has_shops) {
    const bool items = items_env != "0";
    return Gate{items, items, items && scrub_sale_on, items && shop_sale_on, items && shop_sale_on && seed_has_shops};
}

// Row 272: the once-per-save reward Bools, given once for the group, each family guarded on its own. Only when
// Gate::rewards; `scrub_sale`: Gate::scrub_sale (C2-5: a scrub's bag tier is paid by its own sale Bool).
template <class Watcher>
void ShareRewards(Watcher& w, bool scrub_sale) {
    for (const auto family : coop::host::rewards::kFamilies) {
        std::vector<coop::protocol::FlagKey> sources = coop::host::rewards::sources(family);
        if (scrub_sale) {
            const auto sales = coop::host::rewards::sales(family);
            sources.insert(sources.end(), sales.begin(), sales.end());
        }
        w.guard_reward(coop::host::rewards::units(family), sources);
    }
    for (const auto& r : coop::host::rewards::kOther) {
        w.share_pickup_named(coop::protocol::FlagKey(r.hash, std::uint16_t{0}));
    }
}

}  // namespace CoopItemOnce

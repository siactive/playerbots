#include "FactionMarketLedger.h"

#include "AuctionHouse/AuctionHouseMgr.h"
#include "Entities/Player.h"
#include "Globals/ObjectMgr.h"
#include "Globals/SharedDefines.h"
#include "playerbot/RandomPlayerbotMgr.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace ai
{
    MarketFaction GetMarketFactionForBot(Player const* bot)
    {
        if (!bot)
            return MarketFaction::Alliance;
        return bot->GetTeam() == HORDE ? MarketFaction::Horde : MarketFaction::Alliance;
    }

    namespace
    {
        constexpr float kEwmaAlpha = 0.25f;
        constexpr uint32 kDecayIntervalSec = 3600u; // Hourly gentle decay (~24h rolling window)

        float ComputeScarcityScore(uint32 activeListings, uint32 sales24h, uint32 expired24h)
        {
            float base = 1.0f;
            if (activeListings == 0)
            {
                base = (sales24h > 0)
                    ? std::min(3.0f, 1.8f + 0.25f * static_cast<float>(sales24h))
                    : 1.35f;
            }
            else
            {
                if (activeListings <= 3)
                    base = 1.50f - 0.10f * static_cast<float>(activeListings - 1u);
                else if (activeListings <= 12)
                    base = 1.25f - 0.045f * static_cast<float>(activeListings - 3u);
                else
                    base = std::max(0.35f, 0.845f - 0.025f * static_cast<float>(activeListings - 12u));

                base += std::min(1.0f, 0.18f * static_cast<float>(sales24h));
            }

            if (expired24h > sales24h)
            {
                float const excessExp = static_cast<float>(expired24h - sales24h);
                base /= (1.0f + 0.15f * excessExp);
            }

            return std::clamp(base, 0.1f, 3.0f);
        }

        bool IsEquipClass(uint32 itemClass)
        {
            return itemClass == ITEM_CLASS_WEAPON || itemClass == ITEM_CLASS_ARMOR;
        }
    }

    FactionMarketLedger& FactionMarketLedger::Instance()
    {
        static FactionMarketLedger s_instance;
        return s_instance;
    }

    FactionMarketLedger::FactionMarketLedger()
        : m_snapshot(std::make_shared<MarketSnapshot>())
        , m_lastDecaySec(static_cast<uint32>(std::time(nullptr)))
    {
    }

    void FactionMarketLedger::OnAuctionSold(uint32 houseId, uint32 itemEntry, uint32 itemCount, uint32 totalPrice)
    {
        if (itemEntry == 0 || itemCount == 0 || totalPrice == 0)
            return;

        uint8 const fIdx = static_cast<uint8>(GetMarketFactionForHouse(houseId));
        if (fIdx >= static_cast<uint8>(MarketFaction::Count))
            return;

        uint32 const unitPrice = std::max<uint32>(1u, totalPrice / itemCount);

        std::lock_guard<std::mutex> lock(m_historyMutex);
        RollingItemHistory& h = m_history[fIdx][itemEntry];
        if (h.ewmaClearingPrice == 0)
        {
            h.ewmaClearingPrice = unitPrice;
        }
        else
        {
            double const blended = (1.0 - kEwmaAlpha) * static_cast<double>(h.ewmaClearingPrice) +
                                   kEwmaAlpha * static_cast<double>(unitPrice);
            h.ewmaClearingPrice = std::max<uint32>(1u, static_cast<uint32>(std::llround(blended)));
        }

        if (h.salesCount24h < 100000u)
            ++h.salesCount24h;
        uint64 const newUnits = static_cast<uint64>(h.soldUnits24h) + itemCount;
        h.soldUnits24h = newUnits > 10000000u ? 10000000u : static_cast<uint32>(newUnits);
    }

    void FactionMarketLedger::OnAuctionExpired(uint32 houseId, uint32 itemEntry, uint32 /*itemCount*/)
    {
        if (itemEntry == 0)
            return;

        uint8 const fIdx = static_cast<uint8>(GetMarketFactionForHouse(houseId));
        if (fIdx >= static_cast<uint8>(MarketFaction::Count))
            return;

        std::lock_guard<std::mutex> lock(m_historyMutex);
        RollingItemHistory& h = m_history[fIdx][itemEntry];
        if (h.expiredCount24h < 100000u)
            ++h.expiredCount24h;
    }

    void FactionMarketLedger::RefreshFromAuctionHouse()
    {
        uint32 const nowSec = static_cast<uint32>(std::time(nullptr));

        struct RawAuction
        {
            uint8  factionIdx   = 0;
            uint32 auctionId    = 0;
            uint32 houseId      = 0;
            uint32 itemEntry    = 0;
            uint32 itemCount    = 0;
            uint32 buyout       = 0;
            uint32 ownerGuidLow = 0;
        };

        // Step 1: Copy raw auction listings under m_ahActionMutex, then immediately release.
        std::vector<RawAuction> rawAuctions;
        {
            std::lock_guard<std::mutex> ahLock(sRandomPlayerbotMgr.m_ahActionMutex);
            constexpr AuctionHouseType kHouses[3] = {
                AUCTION_HOUSE_ALLIANCE,
                AUCTION_HOUSE_HORDE,
                AUCTION_HOUSE_NEUTRAL
            };
            size_t totalEstimate = 0;
            for (AuctionHouseType ht : kHouses)
            {
                if (AuctionHouseObject* ahObj = sAuctionMgr.GetAuctionsMap(ht))
                    totalEstimate += ahObj->GetCount();
            }
            rawAuctions.reserve(totalEstimate);

            for (AuctionHouseType ht : kHouses)
            {
                AuctionHouseObject* ahObj = sAuctionMgr.GetAuctionsMap(ht);
                if (!ahObj)
                    continue;

                uint8 const defaultFactionIdx = static_cast<uint8>(GetMarketFactionForHouseType(static_cast<uint32>(ht)));
                AuctionHouseObject::AuctionEntryMap const& entries = ahObj->GetAuctions();
                for (auto const& kv : entries)
                {
                    AuctionEntry const* entry = kv.second;
                    if (!entry || entry->buyout == 0 || entry->itemCount == 0 || entry->itemTemplate == 0)
                        continue;

                    uint32 const hId = entry->auctionHouseEntry ? entry->auctionHouseEntry->houseId : 0u;
                    uint8 const fIdx = hId ? static_cast<uint8>(GetMarketFactionForHouse(hId)) : defaultFactionIdx;

                    rawAuctions.push_back(RawAuction{
                        fIdx,
                        entry->Id,
                        hId,
                        entry->itemTemplate,
                        entry->itemCount,
                        entry->buyout,
                        entry->owner
                    });
                }
            }
        }

        // Step 2: Snapshot (and gently hourly-decay) rolling sales/expiry history under m_historyMutex.
        std::array<std::unordered_map<uint32, RollingItemHistory>, static_cast<size_t>(MarketFaction::Count)> histCopy;
        {
            std::lock_guard<std::mutex> hLock(m_historyMutex);
            if (nowSec >= m_lastDecaySec && (nowSec - m_lastDecaySec) >= kDecayIntervalSec)
            {
                uint32 const hours = std::min<uint32>(24u, (nowSec - m_lastDecaySec) / kDecayIntervalSec);
                m_lastDecaySec = nowSec;
                for (auto& factionMap : m_history)
                {
                    for (auto it = factionMap.begin(); it != factionMap.end(); )
                    {
                        RollingItemHistory& h = it->second;
                        for (uint32 step = 0; step < hours; ++step)
                        {
                            h.salesCount24h   = (h.salesCount24h * 23u) / 24u;
                            h.soldUnits24h    = (h.soldUnits24h * 23u) / 24u;
                            h.expiredCount24h = (h.expiredCount24h * 23u) / 24u;
                        }
                        if (h.salesCount24h == 0 && h.expiredCount24h == 0 && h.ewmaClearingPrice == 0)
                            it = factionMap.erase(it);
                        else
                            ++it;
                    }
                }
            }
            histCopy = m_history;
        }

        // Step 3: Build brand-new immutable MarketSnapshot completely lock-free!
        auto snap = std::make_shared<MarketSnapshot>();
        snap->updatedAtSec = nowSec;

        std::array<std::unordered_map<uint32, std::vector<uint32>>, static_cast<size_t>(MarketFaction::Count)> unitBuyoutsByItem;

        for (RawAuction const& raw : rawAuctions)
        {
            if (raw.factionIdx >= static_cast<uint8>(MarketFaction::Count))
                continue;

            ItemPrototype const* proto = sObjectMgr.GetItemPrototype(raw.itemEntry);
            if (!proto)
                continue;

            uint32 const unitBuyout = std::max<uint32>(1u, raw.buyout / raw.itemCount);

            IndexedAuctionEntry idxEntry;
            idxEntry.auctionId    = raw.auctionId;
            idxEntry.houseId      = raw.houseId;
            idxEntry.itemEntry    = raw.itemEntry;
            idxEntry.itemCount    = raw.itemCount;
            idxEntry.buyout       = raw.buyout;
            idxEntry.unitBuyout   = unitBuyout;
            idxEntry.itemClass    = proto->Class;
            idxEntry.itemSubClass = proto->SubClass;
            idxEntry.reqLevel     = proto->RequiredLevel;
            idxEntry.quality      = proto->Quality;
            idxEntry.ownerGuidLow = raw.ownerGuidLow;

            FactionMarketData& fData = snap->factions[raw.factionIdx];
            fData.auctionsByItem[raw.itemEntry].push_back(idxEntry);
            unitBuyoutsByItem[raw.factionIdx][raw.itemEntry].push_back(unitBuyout);

            ItemMarketStats& st = fData.items[raw.itemEntry];
            ++st.activeListingCount;
            uint64 const units = static_cast<uint64>(st.activeTotalUnits) + raw.itemCount;
            st.activeTotalUnits = units > UINT32_MAX ? UINT32_MAX : static_cast<uint32>(units);

            if (st.lowestUnitBuyout == 0 || unitBuyout < st.lowestUnitBuyout)
            {
                st.lowestUnitBuyout  = unitBuyout;
                st.cheapestAuctionId = raw.auctionId;
                st.cheapestHouseId   = raw.houseId;
                st.cheapestBuyout    = raw.buyout;
                st.cheapestCount     = raw.itemCount;
            }

            if (IsEquipClass(proto->Class))
                fData.equipAuctions.push_back(idxEntry);
            else if (proto->Class == ITEM_CLASS_RECIPE)
                fData.recipeAuctions.push_back(idxEntry);
            else if (proto->Class == ITEM_CLASS_CONTAINER || proto->Class == ITEM_CLASS_QUIVER)
                fData.bagAuctions.push_back(idxEntry);
            else if (proto->Class == ITEM_CLASS_TRADE_GOODS)
                fData.tradeGoodAuctions.push_back(idxEntry);
            else if (proto->Class == ITEM_CLASS_CONSUMABLE)
                fData.consumableAuctions.push_back(idxEntry);
            else if (proto->Class == ITEM_CLASS_PROJECTILE)
                fData.ammoAuctions.push_back(idxEntry);
        }

        auto sortByUnitBuyout = [](IndexedAuctionEntry const& a, IndexedAuctionEntry const& b)
        {
            if (a.unitBuyout != b.unitBuyout)
                return a.unitBuyout < b.unitBuyout;
            return a.auctionId < b.auctionId;
        };

        for (size_t fIdx = 0; fIdx < static_cast<size_t>(MarketFaction::Count); ++fIdx)
        {
            FactionMarketData& fData = snap->factions[fIdx];

            // Sort per-item auction vectors ascending by unitBuyout and cap at kMaxIndexedLotsPerItem.
            for (auto& [itemId, vec] : fData.auctionsByItem)
            {
                std::sort(vec.begin(), vec.end(), sortByUnitBuyout);
                if (vec.size() > FactionMarketData::kMaxIndexedLotsPerItem)
                    vec.resize(FactionMarketData::kMaxIndexedLotsPerItem);
            }

            // Compute median unit buyout for active items.
            for (auto& [itemId, prices] : unitBuyoutsByItem[fIdx])
            {
                if (prices.empty())
                    continue;
                size_t const mid = prices.size() / 2u;
                std::nth_element(prices.begin(), prices.begin() + mid, prices.end());
                fData.items[itemId].medianUnitBuyout = prices[mid];
            }

            // Merge rolling history into active items AND seed history-only items (sold out -> high scarcity!).
            for (auto const& [itemId, hist] : histCopy[fIdx])
            {
                ItemMarketStats& st = fData.items[itemId];
                st.ewmaClearingPrice = hist.ewmaClearingPrice;
                st.salesCount24h     = hist.salesCount24h;
                st.soldUnits24h      = hist.soldUnits24h;
                st.expiredCount24h   = hist.expiredCount24h;
            }

            // Compute final scarcity scores.
            for (auto& [itemId, st] : fData.items)
            {
                st.scarcityScore = ComputeScarcityScore(st.activeListingCount, st.salesCount24h, st.expiredCount24h);
            }

            // Sort category slices ascending by unitBuyout so buyer scans see best value first.
            std::sort(fData.equipAuctions.begin(), fData.equipAuctions.end(), sortByUnitBuyout);
            std::sort(fData.recipeAuctions.begin(), fData.recipeAuctions.end(), sortByUnitBuyout);
            std::sort(fData.bagAuctions.begin(), fData.bagAuctions.end(), sortByUnitBuyout);
            std::sort(fData.tradeGoodAuctions.begin(), fData.tradeGoodAuctions.end(), sortByUnitBuyout);
            std::sort(fData.consumableAuctions.begin(), fData.consumableAuctions.end(), sortByUnitBuyout);
            std::sort(fData.ammoAuctions.begin(), fData.ammoAuctions.end(), sortByUnitBuyout);
        }

        // Step 4: Publish immutable snapshot under brief unique lock.
        {
            std::unique_lock<std::shared_mutex> sLock(m_snapshotMutex);
            m_snapshot = std::move(snap);
        }
    }

    std::shared_ptr<const MarketSnapshot> FactionMarketLedger::GetSnapshot() const
    {
        std::shared_lock<std::shared_mutex> lock(m_snapshotMutex);
        return m_snapshot;
    }

    bool FactionMarketLedger::GetItemStats(MarketFaction faction, uint32 itemId, ItemMarketStats& out) const
    {
        if (itemId == 0)
            return false;

        std::shared_ptr<const MarketSnapshot> snap = GetSnapshot();
        if (!snap)
            return false;

        FactionMarketData const& fData = snap->GetFaction(faction);
        auto it = fData.items.find(itemId);
        if (it == fData.items.end())
            return false;

        out = it->second;
        return true;
    }

    bool FactionMarketLedger::GetItemStats(Player const* bot, uint32 itemId, ItemMarketStats& out) const
    {
        return GetItemStats(GetMarketFactionForBot(bot), itemId, out);
    }

    uint32 FactionMarketLedger::GetFactionMedianBuyout(Player const* bot, uint32 itemId) const
    {
        ItemMarketStats st;
        if (!GetItemStats(bot, itemId, st))
            return 0;
        return st.medianUnitBuyout;
    }

    uint32 FactionMarketLedger::GetFactionLowestBuyout(Player const* bot, uint32 itemId) const
    {
        ItemMarketStats st;
        if (!GetItemStats(bot, itemId, st))
            return 0;
        return st.lowestUnitBuyout;
    }

    uint32 FactionMarketLedger::GetFactionClearingOrMarketPrice(Player const* bot, uint32 itemId) const
    {
        ItemMarketStats st;
        if (!GetItemStats(bot, itemId, st))
            return 0;

        if (st.ewmaClearingPrice > 0 && st.medianUnitBuyout > 0)
        {
            // Blend real sales clearing price (60%) with live faction median (40%) for smooth anchoring.
            uint64 const blended = (static_cast<uint64>(st.ewmaClearingPrice) * 6u +
                                    static_cast<uint64>(st.medianUnitBuyout) * 4u) / 10u;
            return blended > UINT32_MAX ? UINT32_MAX : static_cast<uint32>(blended);
        }
        if (st.ewmaClearingPrice > 0)
            return st.ewmaClearingPrice;
        if (st.medianUnitBuyout > 0)
            return st.medianUnitBuyout;
        return st.lowestUnitBuyout;
    }

    uint32 FactionMarketLedger::GetFactionListingCount(Player const* bot, uint32 itemId) const
    {
        ItemMarketStats st;
        if (!GetItemStats(bot, itemId, st))
            return 0;
        return st.activeListingCount;
    }

    float FactionMarketLedger::GetFactionScarcityScore(Player const* bot, uint32 itemId) const
    {
        ItemMarketStats st;
        if (!GetItemStats(bot, itemId, st))
            return 1.35f; // Unlisted item -> moderate scarcity
        return st.scarcityScore;
    }

    size_t FactionMarketLedger::FindCheapestAuctionsForItem(MarketFaction faction, uint32 itemId, std::vector<IndexedAuctionEntry>& out, size_t maxCount) const
    {
        out.clear();
        if (itemId == 0 || maxCount == 0)
            return 0;

        std::shared_ptr<const MarketSnapshot> snap = GetSnapshot();
        if (!snap)
            return 0;

        FactionMarketData const& fData = snap->GetFaction(faction);
        auto it = fData.auctionsByItem.find(itemId);
        if (it == fData.auctionsByItem.end() || it->second.empty())
            return 0;

        size_t const take = std::min(maxCount, it->second.size());
        out.assign(it->second.begin(), it->second.begin() + take);
        return take;
    }

    size_t FactionMarketLedger::FindCheapestAuctionsForItem(Player const* bot, uint32 itemId, std::vector<IndexedAuctionEntry>& out, size_t maxCount) const
    {
        return FindCheapestAuctionsForItem(GetMarketFactionForBot(bot), itemId, out, maxCount);
    }
}

#pragma once

#include "Common.h"

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

class Player;

namespace ai
{
    enum class MarketFaction : uint8
    {
        Alliance = 0,
        Horde    = 1,
        Neutral  = 2,
        Count    = 3
    };

    inline MarketFaction GetMarketFactionForHouse(uint32 houseId)
    {
        switch (houseId)
        {
            case 1: // Stormwind
            case 2: // Ironforge
            case 3: // Darnassus
                return MarketFaction::Alliance;
            case 4: // Undercity
            case 5: // Thunder Bluff
            case 6: // Orgrimmar
                return MarketFaction::Horde;
            case 7: // Neutral (Booty Bay / Gadgetzan / Everlook)
            default:
                return MarketFaction::Neutral;
        }
    }

    inline MarketFaction GetMarketFactionForHouseType(uint32 houseType)
    {
        switch (houseType)
        {
            case 0:  return MarketFaction::Alliance;
            case 1:  return MarketFaction::Horde;
            default: return MarketFaction::Neutral;
        }
    }

    MarketFaction GetMarketFactionForBot(Player const* bot);

    struct ItemMarketStats
    {
        uint32 activeListingCount = 0;
        uint32 activeTotalUnits   = 0;
        uint32 lowestUnitBuyout   = 0;
        uint32 medianUnitBuyout   = 0;
        uint32 ewmaClearingPrice  = 0; // Per-unit EWMA of real AH sales (alpha = 0.25)
        uint32 salesCount24h      = 0;
        uint32 soldUnits24h       = 0;
        uint32 expiredCount24h    = 0;
        float  scarcityScore      = 1.0f; // 0.0f..3.0f (higher = scarcer / higher real demand)
        uint32 cheapestAuctionId  = 0;
        uint32 cheapestHouseId    = 0;
        uint32 cheapestBuyout     = 0;
        uint32 cheapestCount      = 0;
    };

    struct IndexedAuctionEntry
    {
        uint32 auctionId    = 0;
        uint32 houseId      = 0;
        uint32 itemEntry    = 0;
        uint32 itemCount    = 0;
        uint32 buyout       = 0;
        uint32 unitBuyout   = 0;
        uint32 itemClass    = 0;
        uint32 itemSubClass = 0;
        uint32 reqLevel     = 0;
        uint32 quality      = 0;
        uint32 ownerGuidLow = 0;
    };

    struct FactionMarketData
    {
        static constexpr size_t kMaxIndexedLotsPerItem = 20;

        std::unordered_map<uint32 /*itemId*/, ItemMarketStats> items;
        std::unordered_map<uint32 /*itemId*/, std::vector<IndexedAuctionEntry>> auctionsByItem; // Sorted ascending by unitBuyout

        // Pre-indexed category slices for O(1)/O(K) targeted buying (eliminates O(N) std::map::next sampling)
        std::vector<IndexedAuctionEntry> equipAuctions;
        std::vector<IndexedAuctionEntry> recipeAuctions;
        std::vector<IndexedAuctionEntry> bagAuctions;
        std::vector<IndexedAuctionEntry> tradeGoodAuctions;
        std::vector<IndexedAuctionEntry> consumableAuctions;
        std::vector<IndexedAuctionEntry> ammoAuctions;
    };

    struct MarketSnapshot
    {
        std::array<FactionMarketData, static_cast<size_t>(MarketFaction::Count)> factions;
        uint32 updatedAtSec = 0;

        FactionMarketData const& GetFaction(MarketFaction faction) const
        {
            uint8 const idx = static_cast<uint8>(faction);
            return factions[idx < static_cast<uint8>(MarketFaction::Count) ? idx : 0u];
        }
    };

    // Double-buffered, faction-isolated AH market ledger & indexed buyer snapshot.
    // Stage A (SenseThreads) reads call GetSnapshot() (short shared_lock ptr copy, ZERO m_ahActionMutex!).
    class FactionMarketLedger
    {
    public:
        static FactionMarketLedger& Instance();

        // Core AuctionHouseMgr event hooks (O(1), thread-safe, zero DB queries, zero lock nesting).
        void OnAuctionSold(uint32 houseId, uint32 itemEntry, uint32 itemCount, uint32 totalPrice);
        void OnAuctionExpired(uint32 houseId, uint32 itemEntry, uint32 itemCount);

        // World-thread periodic refresh (10s cadence): rebuilds immutable MarketSnapshot from sAuctionMgr
        // and swaps atomically. Never holds m_ahActionMutex across snapshot build/swap.
        void RefreshFromAuctionHouse();

        // Stage A safe read API (zero m_ahActionMutex contention).
        std::shared_ptr<const MarketSnapshot> GetSnapshot() const;

        bool GetItemStats(MarketFaction faction, uint32 itemId, ItemMarketStats& out) const;
        bool GetItemStats(Player const* bot, uint32 itemId, ItemMarketStats& out) const;

        uint32 GetFactionMedianBuyout(Player const* bot, uint32 itemId) const;
        uint32 GetFactionLowestBuyout(Player const* bot, uint32 itemId) const;
        uint32 GetFactionClearingOrMarketPrice(Player const* bot, uint32 itemId) const;
        uint32 GetFactionListingCount(Player const* bot, uint32 itemId) const;
        float  GetFactionScarcityScore(Player const* bot, uint32 itemId) const;

        size_t FindCheapestAuctionsForItem(Player const* bot, uint32 itemId, std::vector<IndexedAuctionEntry>& out, size_t maxCount = 5) const;
        size_t FindCheapestAuctionsForItem(MarketFaction faction, uint32 itemId, std::vector<IndexedAuctionEntry>& out, size_t maxCount = 5) const;

    private:
        FactionMarketLedger();

        struct RollingItemHistory
        {
            uint32 ewmaClearingPrice = 0;
            uint32 salesCount24h     = 0;
            uint32 soldUnits24h      = 0;
            uint32 expiredCount24h   = 0;
        };

        mutable std::shared_mutex m_snapshotMutex;
        std::shared_ptr<const MarketSnapshot> m_snapshot;

        mutable std::mutex m_historyMutex;
        std::array<std::unordered_map<uint32, RollingItemHistory>, static_cast<size_t>(MarketFaction::Count)> m_history;
        uint32 m_lastDecaySec = 0;
    };
}

#define sFactionMarketLedger ai::FactionMarketLedger::Instance()

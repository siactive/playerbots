
#include "playerbot/playerbot.h"
#include "AhAction.h"
#include "playerbot/BotBudgetPlanner.h"
#include "playerbot/FactionMarketLedger.h"
#include "playerbot/strategy/values/ItemCountValue.h"
#include "playerbot/RandomItemMgr.h"
#include "playerbot/strategy/values/BudgetValues.h"
#include "playerbot/strategy/values/CraftValues.h"
#include "playerbot/strategy/values/ItemUsageValue.h"
#include <algorithm>
#include <unordered_set>

using namespace ai;

bool AhAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    std::string text = event.getParam();

    std::list<ObjectGuid> npcs = AI_VALUE(std::list<ObjectGuid>, "nearest npcs");
    for (std::list<ObjectGuid>::iterator i = npcs.begin(); i != npcs.end(); i++)
    {
        Unit* npc = bot->GetNPCIfCanInteractWith(*i, UNIT_NPC_FLAG_AUCTIONEER);
        if (!npc)
            continue;

        if (!sRandomPlayerbotMgr.m_ahActionMutex.try_lock()) //Another bot is using the Auction right now. Try again later.
            return false;

        bool doneAuction = ExecuteCommand(requester, text, npc);

        sRandomPlayerbotMgr.m_ahActionMutex.unlock();

        return doneAuction;
    }

    ai->TellPlayerNoFacing(requester, "Cannot find auctioneer nearby");
    return false;
}

uint32 AhAction::GetPostTime()
{
    return 8 * HOUR / MINUTE;
}

static bool GetEndgameAhPriceBand(uint32 itemId, uint32& outFloor, uint32& outMax)
{
    if (!sPlayerbotAIConfig.endgameEconomyAndResistance)
        return false;

    switch (itemId)
    {
        case 13506: // Flask of Petrification
        case 13510: // Flask of the Titans
        case 13511: // Flask of Distilled Wisdom
        case 13512: // Flask of Supreme Power
        case 13513: // Flask of Chromatic Resistance
            outFloor = 25 * GOLD;
            outMax   = 90 * GOLD;
            return true;
        case 13468: // Black Lotus
            outFloor = 20 * GOLD;
            outMax   = 75 * GOLD;
            return true;
        case 12360: // Arcanite Bar
            outFloor = 18 * GOLD;
            outMax   = 45 * GOLD;
            return true;
        case 12811: // Righteous Orb
            outFloor = 15 * GOLD;
            outMax   = 40 * GOLD;
            return true;
        case 14342: // Mooncloth
            outFloor = 12 * GOLD;
            outMax   = 35 * GOLD;
            return true;
        case 15407: // Cured Rugged Hide
            outFloor = 12 * GOLD;
            outMax   = 35 * GOLD;
            return true;
        case 15409: // Refined Deeprock Salt
            outFloor = 10 * GOLD;
            outMax   = 30 * GOLD;
            return true;
        case 15417: // Devilsaur Leather
            outFloor = 5 * GOLD;
            outMax   = 18 * GOLD;
            return true;
        default:
            return false;
    }
}

bool AhAction::ExecuteCommand(Player* requester, std::string text, Unit* auctioneer)
{
    uint32 time = GetPostTime();

    if (text == "vendor")
    {
        AuctionHouseEntry const* auctionHouseEntry = bot->GetSession()->GetCheckedAuctionHouseForAuctioneer(auctioneer->GetObjectGuid());
        if (!auctionHouseEntry)
            return false;

        std::list<Item*> items = AI_VALUE2(std::list<Item*>, "inventory items", "usage " + std::to_string((uint8)ItemUsage::ITEM_USAGE_AH));

        bool postedItem = false;

        std::map<uint32, uint32> pricePerItemCache;

        //resulting undercut value for reporting
        uint32 resultingUndercut = 0;
        uint32 postedItems = 0;
        uint32 queuedDeposits = 0;

        for (auto item : items)
        {
            RESET_AI_VALUE2(ItemUsage, "item usage", ItemQualifier(item).GetQualifier());
            if(AI_VALUE2(ItemUsage, "item usage", ItemQualifier(item).GetQualifier()) != ItemUsage::ITEM_USAGE_AH)
                continue;

            auto pmo = sPerformanceMonitor.start(PERF_MON_VALUE, "IsMoreProfitableToSellToAHThanToVendor", ai);
            bool isMoreProfitableToSellToAHThanToVendor = ItemUsageValue::IsMoreProfitableToSellToAHThanToVendor(item->GetProto(), bot);
            pmo.reset();

            if (!isMoreProfitableToSellToAHThanToVendor)
                continue;

            uint32 deposit = AuctionHouseMgr::GetAuctionDeposit(auctionHouseEntry, time * MINUTE, item);

            RESET_AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::ah);
            uint32 freeMoney = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::ah);

            if (deposit + queuedDeposits > freeMoney)
            {
                if (sPlayerbotAIConfig.livingEconomyOverhaul)
                    continue;
                return false;
            }

            const ItemPrototype* proto = item->GetProto();

            if (!pricePerItemCache[proto->ItemId])
            {
                uint32 pricePerItem = 0;
                if (sPlayerbotAIConfig.livingEconomyOverhaul)
                {
                    uint32 floorPrice = ItemUsageValue::GetAHFloorPricePerItem(proto);
                    uint32 maxPrice = std::max<uint32>(floorPrice, ItemUsageValue::GetBotAHSellMaxPrice(proto));
                    uint32 endgameFloor = 0;
                    uint32 endgameMax = 0;
                    bool const isEndgameExempt = GetEndgameAhPriceBand(proto->ItemId, endgameFloor, endgameMax);
                    if (isEndgameExempt)
                    {
                        floorPrice = std::max<uint32>(floorPrice, endgameFloor);
                        maxPrice = std::max<uint32>(maxPrice, endgameMax);
                    }
                    bool const isRawTradeGood = (proto->Class == ITEM_CLASS_TRADE_GOODS && !ItemUsageValue::IsItemSoldByAnyVendor(proto));
                    if (!isEndgameExempt && proto->Quality == ITEM_QUALITY_NORMAL && proto->SellPrice > 0 &&
                        (proto->Class == ITEM_CLASS_CONSUMABLE || proto->Class == ITEM_CLASS_TRADE_GOODS))
                    {
                        uint32 const saneWhiteCap = isRawTradeGood
                            ? std::max<uint32>(proto->SellPrice * 30u, 150u)
                            : std::max<uint32>(proto->SellPrice * 12u, 20u);
                        maxPrice = std::max<uint32>(floorPrice, std::min<uint32>(maxPrice, saneWhiteCap));
                    }
                    MarketFaction const sellFaction = GetMarketFactionForHouse(auctionHouseEntry->houseId);
                    ItemMarketStats marketStats;
                    bool const hasMarketStats = sFactionMarketLedger.GetItemStats(sellFaction, proto->ItemId, marketStats);
                    uint32 const factionLots = hasMarketStats ? marketStats.activeListingCount : 0u;
                    uint32 const lowestFaction = hasMarketStats ? marketStats.lowestUnitBuyout : 0u;
                    uint32 const medianFaction = hasMarketStats ? marketStats.medianUnitBuyout : 0u;
                    uint32 const clearingPrice = hasMarketStats ? marketStats.ewmaClearingPrice : 0u;
                    float const scarcity = hasMarketStats ? marketStats.scarcityScore : 1.35f;

                    uint32 const marketAnchor = (clearingPrice > 0 && medianFaction > 0)
                        ? static_cast<uint32>((static_cast<uint64>(clearingPrice) * 6ull + static_cast<uint64>(medianFaction) * 4ull) / 10ull)
                        : (clearingPrice > 0 ? clearingPrice : medianFaction);
                    // Anti-undercut-cliff guard: if the cheapest listing is an outlier < 70% of clearing/median,
                    // price against the clearing/median anchor instead of spiraling down to vendor floor.
                    bool const lowestIsOutlier = (marketAnchor > floorPrice && lowestFaction > 0 && lowestFaction < (marketAnchor * 70u) / 100u);

                    if (isRawTradeGood && factionLots < 12)
                    {
                        if (lowestFaction == 0 && marketAnchor == 0)
                        {
                            uint32 const baseVal = std::max<uint32>(floorPrice, ItemUsageValue::GetItemBaseValue(proto));
                            pricePerItem = (baseVal * urand(140, 190)) / 100u;
                        }
                        else if (lowestIsOutlier || lowestFaction == 0)
                        {
                            uint32 const pct = std::clamp<uint32>(static_cast<uint32>(95.0f + scarcity * 10.0f), 98u, 120u);
                            pricePerItem = std::max<uint32>(floorPrice, (marketAnchor * urand(pct - 3u, pct + 3u)) / 100u);
                        }
                        else
                        {
                            pricePerItem = std::max<uint32>(floorPrice, (lowestFaction * urand(98, 105)) / 100u);
                        }
                    }
                    else if (factionLots < 5 && lowestFaction == 0)
                    {
                        uint32 const baseVal = marketAnchor > floorPrice
                            ? marketAnchor
                            : std::max<uint32>(1u, ItemUsageValue::GetItemBaseValue(proto));
                        uint32 const pct = marketAnchor > floorPrice
                            ? std::clamp<uint32>(static_cast<uint32>(98.0f + scarcity * 10.0f), 100u, 125u)
                            : urand(125, 175);
                        pricePerItem = (baseVal * pct) / 100u;
                    }
                    else if (lowestIsOutlier)
                    {
                        pricePerItem = (marketAnchor * urand(94, 102)) / 100u;
                    }
                    else if (lowestFaction > floorPrice)
                    {
                        pricePerItem = (lowestFaction * urand(95, 99)) / 100u;
                    }
                    else if (marketAnchor > floorPrice)
                    {
                        pricePerItem = (marketAnchor * urand(92, 100)) / 100u;
                    }
                    else
                    {
                        pricePerItem = (ItemUsageValue::GetBotSellPrice(proto, bot) * urand(85, 115)) / 100u;
                    }

                    pricePerItem = std::clamp(pricePerItem, std::max<uint32>(1u, floorPrice), std::max<uint32>(1u, maxPrice));
                }
                else
                {
                    uint32 basePerItem = ItemUsageValue::GetBotSellPrice(proto, bot);
                    uint32 initialPricePercentage = urand(75, 100);
                    pricePerItem = (basePerItem * initialPricePercentage) / 100;
                }
                if (!pricePerItem)
                    pricePerItem = 1;
                pricePerItemCache[proto->ItemId] = pricePerItem;
            }

            bool didPost = PostItem(requester, item, pricePerItemCache[proto->ItemId] * item->GetCount(), auctioneer, time);

            if (didPost)
            {
                    postedItem |= true;
                    postedItems++;
                    queuedDeposits += deposit;
            }

            if (sPlayerbotAIConfig.livingEconomyOverhaul)
            {
                if (postedItems >= 12 && !urand(0, 3))
                    break;
            }
            else if (!urand(0, 5 + (items.size()- postedItems)/10))
                break;
        }

        if (sPlayerbotAIConfig.livingEconomyOverhaul)
        {
            if (postedItem)
            {
                SET_AI_VALUE2(time_t, "manual time", "last openworld rawmat ah trip", ::time(nullptr));
                bool const capitalLevelingDone = bot->GetLevel() < DEFAULT_MAX_LEVEL &&
                    WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL) &&
                    AI_VALUE(uint8, "bag space") < 85 &&
                    postedItems < 12;
                SET_AI_VALUE2(time_t, "manual time", "last ah sell empty", capitalLevelingDone ? ::time(nullptr) : 0);
            }
            else if (!items.empty())
            {
                // All candidate AH items failed deposit/profitability/tradability checks: back off
                // so the bot exits the AH ring instead of looping across adjacent Auctioneers.
                SET_AI_VALUE2(time_t, "manual time", "last ah sell empty", ::time(nullptr));
            }
        }

        return postedItem;
    }

    int pos = text.find(" ");
    if (pos == std::string::npos) return false;

    std::string priceStr = text.substr(0, pos);
    uint32 price = ChatHelper::parseMoney(priceStr);

    std::list<Item*> found = ai->InventoryParseItems(text, IterateItemsMask::ITERATE_ITEMS_IN_BAGS);
    if (found.empty())
        return false;

    Item* item = *found.begin();

    return PostItem(requester, item, price, auctioneer, time);
}

bool AhAction::PostItem(Player* requester, Item* item, uint32 price, Unit* auctioneer, uint32 time)
{
    ObjectGuid itemGuid = item->GetObjectGuid();
    ItemPrototype const* proto = item->GetProto();

    ItemQualifier itemQualifier(item);

    uint32 cnt = item->GetCount();

    // Items and a zero bid the auction house refuses are not sent
    if (!item->CanBeTraded() || (proto->Flags & ITEM_FLAG_CONJURED) || item->GetUInt32Value(ITEM_FIELD_DURATION) || !(uint64(price) * 95 / 100))
        return false;

    WorldPacket packet(CMSG_AUCTION_SELL_ITEM);
    packet << auctioneer->GetObjectGuid();
    packet << itemGuid;
    packet << uint32(uint64(price) * 95 / 100); //bid price?
    packet << price; //buyout price?
    packet << time;

    // The item and the deposit leave the bot when the world thread handles the packet
    ai->QueuePacket(packet);

    sPlayerbotAIConfig.logEvent(ai, "AhAction", proto->Name1, std::to_string(proto->ItemId));

    std::ostringstream out;
    out << "Posting " << ChatHelper::formatItem(itemQualifier, cnt) << " for " << ChatHelper::formatMoney(price) << " to the AH";
    ai->TellPlayerNoFacing(requester, out.str(), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
    return true;
}

bool AhBidAction::ExecuteCommand(Player* requester, std::string text, Unit* auctioneer)
{
    AuctionHouseEntry const* auctionHouseEntry = bot->GetSession()->GetCheckedAuctionHouseForAuctioneer(auctioneer->GetObjectGuid());
    if (!auctionHouseEntry)
        return false;

    // always return pointer
    AuctionHouseObject* auctionHouse = sAuctionMgr.GetAuctionsMap(auctionHouseEntry);

    if (!auctionHouse)
        return false;

    AuctionHouseObject::AuctionEntryMap const& map = auctionHouse->GetAuctions();

    if (map.empty())
    {
        if (text == "vendor" && sPlayerbotAIConfig.livingEconomyOverhaul)
            SET_AI_VALUE2(time_t, "manual time", "last capital ah shop", time(nullptr));
        return false;
    }

    AuctionEntry* auction = nullptr;

    std::vector<std::pair<AuctionEntry*, uint32>> auctionPowers;

    if (text == "vendor")
    {
        ItemUsage usage;
        auto data = WorldPacket();
        uint32 count, totalcount = 0;
        auctionHouse->BuildListBidderItems(data, bot, 9999, count, totalcount);

        if (totalcount > 10) //Already have 10 bids, stop.
        {
            if (sPlayerbotAIConfig.livingEconomyOverhaul)
                SET_AI_VALUE2(time_t, "manual time", "last capital ah shop", time(nullptr));
            return false;
        }

        std::unordered_map <ItemUsage, int32> freeMoney;

        freeMoney[ItemUsage::ITEM_USAGE_EQUIP] = freeMoney[ItemUsage::ITEM_USAGE_BAD_EQUIP] = (uint32)NeedMoneyFor::gear;
        freeMoney[ItemUsage::ITEM_USAGE_USE] = (uint32)NeedMoneyFor::consumables;
        freeMoney[ItemUsage::ITEM_USAGE_SKILL] = freeMoney[ItemUsage::ITEM_USAGE_DISENCHANT] =(uint32)NeedMoneyFor::tradeskill;
        freeMoney[ItemUsage::ITEM_USAGE_AMMO] = (uint32)NeedMoneyFor::ammo;
        freeMoney[ItemUsage::ITEM_USAGE_QUEST] = freeMoney[ItemUsage::ITEM_USAGE_AH] = freeMoney[ItemUsage::ITEM_USAGE_VENDOR] = freeMoney[ItemUsage::ITEM_USAGE_FORCE_NEED] = freeMoney[ItemUsage::ITEM_USAGE_FORCE_GREED] = (uint32)NeedMoneyFor::anything;

        Item* curMh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
        bool const isBareHanded = !curMh || !ItemUsageValue::IsRealCombatMainhand(curMh->GetProto());

        auto isReserveTankShieldBuy = [&](ItemPrototype const* p) -> bool
        {
            return sPlayerbotAIConfig.livingEconomyOverhaul && p &&
                p->Class == ITEM_CLASS_ARMOR &&
                p->SubClass == ITEM_SUBCLASS_ARMOR_SHIELD &&
                p->Quality >= ITEM_QUALITY_UNCOMMON &&
                ItemUsageValue::NeedsReserveTankShield(bot, p);
        };

        auto isEndgameAhRecipeId = [](uint32 itemId) -> bool
        {
            switch (itemId)
            {
                case 13494: // Recipe: Greater Fire Protection Potion
                case 13495: // Recipe: Greater Frost Protection Potion
                case 13496: // Recipe: Greater Nature Protection Potion
                case 13497: // Recipe: Greater Arcane Protection Potion
                case 13499: // Recipe: Greater Shadow Protection Potion
                case 13518: // Recipe: Flask of Petrification
                case 13519: // Recipe: Flask of the Titans
                case 13520: // Recipe: Flask of Distilled Wisdom
                case 13521: // Recipe: Flask of Supreme Power
                case 13522: // Recipe: Flask of Chromatic Resistance
                case 16252: // Formula: Enchant Weapon - Crusader
                    return true;
                default:
                    return false; // Explicitly excludes 13498
            }
        };

        auto isEndgameRecipeBuy = [&](ItemPrototype const* p) -> bool
        {
            if (!p || p->Class != ITEM_CLASS_RECIPE || !isEndgameAhRecipeId(p->ItemId))
                return false;
            if (bot->GetLevel() < 55 || bot->GetLevel() > 60)
                return false;
            bool const matchesProf =
                (p->SubClass == ITEM_SUBCLASS_ALCHEMY_RECIPE && ai->HasSkill(SKILL_ALCHEMY)) ||
                (p->SubClass == ITEM_SUBCLASS_ENCHANTING_FORMULA && ai->HasSkill(SKILL_ENCHANTING));
            if (!matchesProf)
                return false;
            uint32 const recipeSpell = ItemUsageValue::GetRecipeSpell(p);
            if (recipeSpell && bot->HasSpell(recipeSpell))
                return false;
            return !bot->HasItemCount(p->ItemId, 1, true);
        };

        auto isEndgameProtPotionBuy = [&](ItemPrototype const* p) -> bool
        {
            if (sPlayerbotAIConfig.cheatFreePotions || !p)
                return false;
            bool const isGfpp = (p->ItemId == 13457);
            bool const isOtherProt = sPlayerbotAIConfig.endgameEconomyAndResistance &&
                (p->ItemId == 13456 || p->ItemId == 13458 || p->ItemId == 13459);
            if (!isGfpp && !isOtherProt)
                return false;
            if (bot->GetLevel() < 55 || bot->GetLevel() > 60)
                return false;
            if (bot->GetItemCount(p->ItemId, false) >= 5u)
                return false;
            uint32 const mapId = bot->GetMapId();
            if (mapId == 249 || mapId == 409 ||
                (isOtherProt && (mapId == 469 || mapId == 309 || mapId == 509 || mapId == 531 || mapId == 533)))
                return true;
            if (bot->GetGroup() && bot->GetGroup()->IsRaidGroup())
                return true;
            if (sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot))
                return true;
            return sPlayerbotAIConfig.randomBotRaidNearby || (bot->GetLevel() >= 60 && !bot->InBattleGround());
        };

        BotBudgetSnapshot const budgetSnap = BotBudgetPlanner::ComputeBudget(ai);
        uint32 const baseReserve = budgetSnap.repairReserve + budgetSnap.ammoReserve + budgetSnap.sustenanceReserve + budgetSnap.poisonReserve;

        auto getAhBuyBudget = [&](ItemUsage u, ItemPrototype const* buyProto = nullptr) -> uint32
        {
            auto it = freeMoney.find(u);
            if (it == freeMoney.end())
                return 0;

            uint32 budget = AI_VALUE2(uint32, "free money for", it->second);
            if (sPlayerbotAIConfig.livingEconomyOverhaul && !ai->HasCheat(BotCheatMask::gold))
            {
                bool const useSkillSlice = (u == ItemUsage::ITEM_USAGE_SKILL);
                bool const isEndgameRecipeSkill = useSkillSlice && isEndgameRecipeBuy(buyProto);
                bool const isProtPotionUseSlice = (u == ItemUsage::ITEM_USAGE_USE) && isEndgameProtPotionBuy(buyProto);
                bool const useDeBootstrapSlice =
                    (u == ItemUsage::ITEM_USAGE_DISENCHANT && ai->HasSkill(SKILL_ENCHANTING) &&
                     (bot->GetSkillValue(SKILL_ENCHANTING) < 75 || !bot->HasItemCount(6218, 1) || bot->GetItemCount(10940, false) < 5));
                bool const isBagUpgrade = buyProto &&
                    (u == ItemUsage::ITEM_USAGE_EQUIP || u == ItemUsage::ITEM_USAGE_BAD_EQUIP) &&
                    buyProto->Class == ITEM_CLASS_CONTAINER && buyProto->SubClass == ITEM_SUBCLASS_CONTAINER;
                bool const isHunterRangedUpgrade = buyProto &&
                    bot->getClass() == CLASS_HUNTER &&
                    (u == ItemUsage::ITEM_USAGE_EQUIP || u == ItemUsage::ITEM_USAGE_BAD_EQUIP) &&
                    buyProto->Class == ITEM_CLASS_WEAPON &&
                    buyProto->Quality >= ITEM_QUALITY_UNCOMMON &&
                    (buyProto->SubClass == ITEM_SUBCLASS_WEAPON_BOW ||
                     buyProto->SubClass == ITEM_SUBCLASS_WEAPON_GUN ||
                     buyProto->SubClass == ITEM_SUBCLASS_WEAPON_CROSSBOW);
                bool const isCasterWandUpgrade = buyProto &&
                    (bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_MAGE || bot->getClass() == CLASS_WARLOCK) &&
                    (u == ItemUsage::ITEM_USAGE_EQUIP || u == ItemUsage::ITEM_USAGE_BAD_EQUIP) &&
                    buyProto->Class == ITEM_CLASS_WEAPON &&
                    buyProto->SubClass == ITEM_SUBCLASS_WEAPON_WAND &&
                    (buyProto->Quality >= ITEM_QUALITY_UNCOMMON ||
                     (buyProto->Quality >= ITEM_QUALITY_NORMAL && !bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED)));
                bool const isBareHandedMainhand = isBareHanded && buyProto &&
                    (u == ItemUsage::ITEM_USAGE_EQUIP || u == ItemUsage::ITEM_USAGE_BAD_EQUIP) &&
                    ItemUsageValue::IsRealCombatMainhand(buyProto) &&
                    buyProto->Quality >= ITEM_QUALITY_NORMAL &&
                    sRandomItemMgr.ShouldEquipWeaponForPlayer(bot, sRandomItemMgr.GetPlayerSpecId(bot), buyProto);
                bool const isGreenGearUpgrade = buyProto &&
                    (u == ItemUsage::ITEM_USAGE_EQUIP || u == ItemUsage::ITEM_USAGE_BAD_EQUIP) &&
                    (buyProto->Class == ITEM_CLASS_ARMOR || buyProto->Class == ITEM_CLASS_WEAPON) &&
                    buyProto->Quality >= ITEM_QUALITY_UNCOMMON;
                bool const isReserveTankShield = isReserveTankShieldBuy(buyProto) &&
                    (u == ItemUsage::ITEM_USAGE_EQUIP || u == ItemUsage::ITEM_USAGE_BAD_EQUIP);

                if (u == ItemUsage::ITEM_USAGE_AMMO)
                {
                    return std::max<uint32>(budget, BotBudgetPlanner::GetFreeMoneyFor(ai, BudgetCategory::Ammo, budgetSnap));
                }

                uint32 const rawMoney = bot->GetMoney();
                uint32 const lvl = bot->GetLevel();
                uint32 const tradeBudget = BotBudgetPlanner::GetFreeMoneyFor(ai, BudgetCategory::AhTradeGoods, budgetSnap);
                uint32 const gearBudget = BotBudgetPlanner::GetFreeMoneyFor(ai, BudgetCategory::GearUpgrade, budgetSnap);

                if (useSkillSlice)
                {
                    uint32 const endgameSkillCap = sPlayerbotAIConfig.endgameEconomyAndResistance
                        ? (lvl < 50 ? 30000u : 250000u)
                        : 10000u;
                    uint32 const levelCap = isEndgameRecipeSkill ? 100000u : (lvl < 20 ? 1500u : (budgetSnap.inMountRamp ? 3500u : (lvl < 40 ? 2500u : endgameSkillCap)));
                    budget = std::max<uint32>(budget, std::min<uint32>(tradeBudget, levelCap));
                }
                else if (isProtPotionUseSlice)
                {
                    uint32 const protSlice = (rawMoney > baseReserve) ? ((rawMoney - baseReserve) / 4u) : 0u;
                    budget = std::max<uint32>(budget, std::min<uint32>(protSlice, 50000u));
                }
                else if (useDeBootstrapSlice)
                {
                    uint32 const levelCap = lvl < 20 ? 1800u : (budgetSnap.inMountRamp ? 2000u : (lvl < 40 ? 2500u : 10000u));
                    budget = std::max<uint32>(budget, std::min<uint32>(tradeBudget, levelCap));
                }
                else if (isBagUpgrade && (!budgetSnap.inMountRamp ? (lvl < 38 || budgetSnap.mountVaultReserve == 0) : (lvl < 36)))
                {
                    uint32 const levelCap = lvl < 20 ? 1000u : (budgetSnap.inMountRamp ? 2500u : (lvl < 40 ? 5000u : 25000u));
                    budget = std::max<uint32>(budget, std::min<uint32>(gearBudget, levelCap));
                }
                else if (isHunterRangedUpgrade || isCasterWandUpgrade || isBareHandedMainhand)
                {
                    Item* eqItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
                    ItemPrototype const* eqProto = eqItem ? eqItem->GetProto() : nullptr;
                    bool const mountGuardOk = (isBareHandedMainhand ||
                        lvl < 38 ||
                        budgetSnap.mountVaultReserve == 0 ||
                        !eqProto ||
                        eqProto->Quality == ITEM_QUALITY_POOR ||
                        buyProto->ItemLevel >= eqProto->ItemLevel + 10);
                    if (mountGuardOk)
                    {
                        uint32 const essentialReserve = baseReserve + std::min<uint32>(budgetSnap.classSpellsReserve, rawMoney / 3u);
                        if (rawMoney > essentialReserve)
                        {
                            uint32 const hunterSlice = ((rawMoney - essentialReserve) * 55u) / 100u;
                            uint32 const levelCap = lvl < 20 ? 3500u : (lvl < 38 ? 15000u : 50000u);
                            budget = std::max<uint32>(budget, std::min<uint32>(hunterSlice, levelCap));
                        }
                    }
                }
                else if (isReserveTankShield)
                {
                    uint32 const shieldPool = PlayerbotAI::IsTank(bot)
                        ? (rawMoney > baseReserve ? ((rawMoney - baseReserve) * 45u) / 100u : 0u)
                        : gearBudget;
                    uint32 const levelCap = lvl < 20 ? 2000u : (lvl < 30 ? 6000u : (lvl < 40 ? 15000u : 40000u));
                    budget = std::max<uint32>(budget, std::min<uint32>(shieldPool, levelCap));
                }
                else if (isGreenGearUpgrade && (budgetSnap.inMountRamp ? (lvl < 36) : (lvl < 38)))
                {
                    uint32 const lowCap = (buyProto->Class == ITEM_CLASS_WEAPON) ? 2500u : 1000u;
                    uint32 const levelCap = lvl < 20 ? lowCap : (budgetSnap.inMountRamp ? 2500u : 5000u);
                    budget = std::max<uint32>(budget, std::min<uint32>(gearBudget, levelCap));
                }
            }
            return budget;
        };

        // O(1)/O(K) pre-indexed candidate selection via FactionMarketLedger (zero O(N) std::map::next sampling).
        MarketFaction const ahFaction = GetMarketFactionForHouse(auctionHouseEntry->houseId);
        std::shared_ptr<const MarketSnapshot> marketSnap = sFactionMarketLedger.GetSnapshot();
        std::vector<uint32> candidateAuctionIds;
        std::unordered_set<uint32> seenAuctionIds;
        candidateAuctionIds.reserve(320);

        auto addCandidateId = [&](uint32 auctionId)
        {
            if (auctionId && seenAuctionIds.insert(auctionId).second)
                candidateAuctionIds.push_back(auctionId);
        };

        uint32 const botGuidLow = bot->GetGUIDLow();
        uint32 const botLevel = bot->GetLevel();
        FactionMarketData const* market = marketSnap ? &marketSnap->GetFaction(ahFaction) : nullptr;

        if (market && !market->items.empty() && !sPlayerbotAIConfig.botCheckAllAuctionListings)
        {
            // 1. Targeted O(1) lookup for reagents of this bot's active crafting spells
            std::unordered_set<uint32> neededCraftReagents;
            for (uint32 sid : AI_VALUE(std::vector<uint32>, "craft spells"))
            {
                SpellEntry const* spInfo = sServerFacade.LookupSpellInfo(sid);
                if (!spInfo)
                    continue;
                for (uint8 r = 0; r < MAX_SPELL_REAGENTS; ++r)
                {
                    if (spInfo->Reagent[r] > 0 && spInfo->ReagentCount[r] > 0)
                        neededCraftReagents.insert(static_cast<uint32>(spInfo->Reagent[r]));
                }
            }
            for (uint32 reagentId : neededCraftReagents)
            {
                auto it = market->auctionsByItem.find(reagentId);
                if (it == market->auctionsByItem.end())
                    continue;
                uint32 added = 0;
                for (IndexedAuctionEntry const& e : it->second)
                {
                    if (e.ownerGuidLow == botGuidLow)
                        continue;
                    addCandidateId(e.auctionId);
                    if (++added >= 2u)
                        break;
                }
            }

            // 2. Targeted O(1) lookups for lvl 55-60 endgame protection potions & endgame recipes
            if (botLevel >= 55)
            {
                if (!sPlayerbotAIConfig.cheatFreePotions)
                {
                    static constexpr uint32 kProtPotIds[] = { 13457, 13456, 13458, 13459 };
                    for (uint32 potId : kProtPotIds)
                    {
                        auto it = market->auctionsByItem.find(potId);
                        if (it == market->auctionsByItem.end())
                            continue;
                        uint32 added = 0;
                        for (IndexedAuctionEntry const& e : it->second)
                        {
                            if (e.ownerGuidLow == botGuidLow)
                                continue;
                            addCandidateId(e.auctionId);
                            if (++added >= 2u)
                                break;
                        }
                    }
                }
                if (ai->HasSkill(SKILL_ALCHEMY) || ai->HasSkill(SKILL_ENCHANTING))
                {
                    static constexpr uint32 kEndgameRecIds[] = { 13494, 13495, 13496, 13497, 13499, 13518, 13519, 13520, 13521, 13522, 16252 };
                    for (uint32 recId : kEndgameRecIds)
                    {
                        auto it = market->auctionsByItem.find(recId);
                        if (it == market->auctionsByItem.end())
                            continue;
                        for (IndexedAuctionEntry const& e : it->second)
                        {
                            if (e.ownerGuidLow == botGuidLow)
                                continue;
                            addCandidateId(e.auctionId);
                            break;
                        }
                    }
                }
            }

            // 3. Ammo slice when organic ammo is enabled and bot uses bows/guns/crossbows
            if (!sPlayerbotAIConfig.cheatFreeAmmo && !market->ammoAuctions.empty())
            {
                if (Item* rangedItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED))
                {
                    ItemPrototype const* rProto = rangedItem->GetProto();
                    uint32 wantAmmoSub = 0xFFFFFFFFu;
                    if (rProto->SubClass == ITEM_SUBCLASS_WEAPON_BOW || rProto->SubClass == ITEM_SUBCLASS_WEAPON_CROSSBOW)
                        wantAmmoSub = ITEM_SUBCLASS_ARROW;
                    else if (rProto->SubClass == ITEM_SUBCLASS_WEAPON_GUN)
                        wantAmmoSub = ITEM_SUBCLASS_BULLET;

                    if (wantAmmoSub != 0xFFFFFFFFu)
                    {
                        uint32 added = 0;
                        for (IndexedAuctionEntry const& e : market->ammoAuctions)
                        {
                            if (e.ownerGuidLow == botGuidLow || e.itemSubClass != wantAmmoSub || e.reqLevel > botLevel)
                                continue;
                            if (botLevel > 15 && e.reqLevel + 20 < botLevel)
                                continue;
                            addCandidateId(e.auctionId);
                            if (++added >= 24u)
                                break;
                        }
                    }
                }
            }

            // 4. Bags (up to 24 cheapest)
            {
                uint32 added = 0;
                for (IndexedAuctionEntry const& e : market->bagAuctions)
                {
                    if (e.ownerGuidLow == botGuidLow || e.reqLevel > botLevel)
                        continue;
                    addCandidateId(e.auctionId);
                    if (++added >= 24u)
                        break;
                }
            }

            // 5. Consumables (organic food/water/pet-food/potions/elixirs/poisons, up to 50 level-appropriate lots)
            {
                uint32 added = 0;
                for (IndexedAuctionEntry const& e : market->consumableAuctions)
                {
                    if (e.ownerGuidLow == botGuidLow || e.reqLevel > botLevel)
                        continue;
                    if (e.reqLevel > 1 && e.reqLevel + 15 < botLevel)
                        continue;
                    addCandidateId(e.auctionId);
                    if (++added >= 50u)
                        break;
                }
            }

            // 6. Recipes (up to 40 level-appropriate lots)
            {
                uint32 added = 0;
                for (IndexedAuctionEntry const& e : market->recipeAuctions)
                {
                    if (e.ownerGuidLow == botGuidLow || e.reqLevel > botLevel)
                        continue;
                    addCandidateId(e.auctionId);
                    if (++added >= 40u)
                        break;
                }
            }

            // 7. Equipment upgrades (+ Enchanter disenchant greens, up to 120 level-appropriate lots)
            {
                bool const isEnchanter = ai->HasSkill(SKILL_ENCHANTING);
                bool const needsWand = (bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_MAGE || bot->getClass() == CLASS_WARLOCK) &&
                    !bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
                uint32 addedEquip = 0;
                uint32 addedDe = 0;
                for (IndexedAuctionEntry const& e : market->equipAuctions)
                {
                    if (e.ownerGuidLow == botGuidLow || e.reqLevel > botLevel)
                        continue;
                    bool const isLevelMatch = (botLevel <= 15) || (e.reqLevel + 14 >= botLevel) || isBareHanded ||
                        (needsWand && e.itemClass == ITEM_CLASS_WEAPON && e.itemSubClass == ITEM_SUBCLASS_WEAPON_WAND) ||
                        (e.itemClass == ITEM_CLASS_ARMOR && e.itemSubClass == ITEM_SUBCLASS_ARMOR_SHIELD);
                    if (isLevelMatch && addedEquip < 100u)
                    {
                        addCandidateId(e.auctionId);
                        ++addedEquip;
                    }
                    else if (isEnchanter && e.quality == ITEM_QUALITY_UNCOMMON && addedDe < 20u)
                    {
                        addCandidateId(e.auctionId);
                        ++addedDe;
                    }
                    if (addedEquip >= 100u && (!isEnchanter || addedDe >= 20u))
                        break;
                }
            }

            // 8. Trade goods slice (general flipping / unindexed crafting demand, up to 60 lots via O(1) vector indexing)
            if (!market->tradeGoodAuctions.empty())
            {
                size_t const tgSize = market->tradeGoodAuctions.size();
                size_t const take = std::min<size_t>(tgSize, 60u);
                size_t const stride = std::max<size_t>(1u, tgSize / take);
                size_t const offset = urand(0u, static_cast<uint32>(stride - 1u));
                for (size_t idx = offset; idx < tgSize; idx += stride)
                {
                    IndexedAuctionEntry const& e = market->tradeGoodAuctions[idx];
                    if (e.ownerGuidLow != botGuidLow)
                        addCandidateId(e.auctionId);
                }
            }
        }
        else
        {
            // Boot-window or botCheckAllAuctionListings fallback: linear iterator pass (zero O(N) std::next).
            size_t const maxFallback = sPlayerbotAIConfig.botCheckAllAuctionListings ? map.size() : std::min<size_t>(map.size(), 250u);
            size_t const stride = maxFallback ? std::max<size_t>(1u, map.size() / maxFallback) : 1u;
            size_t idx = 0;
            for (auto const& kv : map)
            {
                if ((idx++ % stride) != 0)
                    continue;
                if (kv.second && kv.second->owner != botGuidLow)
                    addCandidateId(kv.second->Id);
                if (candidateAuctionIds.size() >= maxFallback)
                    break;
            }
        }

        for (uint32 candidateId : candidateAuctionIds)
        {
            auction = auctionHouse->GetAuction(candidateId);

            if (!auction)
                continue;

            if (auction->owner == botGuidLow)
                continue;

            // Resolved once for the whole iteration, so every use below is
            // visibly covered. itemCount is the load-bearing half: a malformed
            // row carrying 0 reaches `totalCost / itemCount` in the vendor arm
            // and the same division inside IsWorthBuyingFromAhToResellAtAH. The
            // prototype can be null once the item leaves item_template while its
            // auction lives on, and both arms dereference it.
            ItemPrototype const* proto = sObjectMgr.GetItemPrototype(auction->itemTemplate);
            if (!proto || !auction->itemCount)
                continue;

            uint32 totalCost = std::min(auction->buyout, uint32(std::max(auction->bid, auction->startbid) * frand(1.05f, 1.25f)));

            if (sPlayerbotAIConfig.livingEconomyOverhaul && !ai->HasCheat(BotCheatMask::gold) && totalCost > bot->GetMoney())
                continue;

            usage = AI_VALUE2(ItemUsage, "item usage", ItemQualifier(auction).GetQualifier());
            bool const isReserveShield = isReserveTankShieldBuy(proto);
            if (isReserveShield && usage != ItemUsage::ITEM_USAGE_EQUIP && usage != ItemUsage::ITEM_USAGE_BAD_EQUIP)
                usage = ItemUsage::ITEM_USAGE_EQUIP;
            bool const isProtPotionBuy = isEndgameProtPotionBuy(proto);
            if (isProtPotionBuy && usage != ItemUsage::ITEM_USAGE_USE)
                usage = ItemUsage::ITEM_USAGE_USE;

            if (freeMoney.find(usage) == freeMoney.end() || totalCost > getAhBuyBudget(usage, proto))
                continue;

            uint32 power = 1;

            switch (usage)
            {
            case ItemUsage::ITEM_USAGE_EQUIP:
            case ItemUsage::ITEM_USAGE_BAD_EQUIP:
                if (sPlayerbotAIConfig.livingEconomyOverhaul && proto->Class == ITEM_CLASS_CONTAINER)
                    power = std::max<uint32>(1500u, proto->ContainerSlots * 250u);
                else
                {
                    power = sRandomItemMgr.GetLiveStatWeight(bot, auction->itemTemplate);
                    if (power > 0 && auction->itemRandomPropertyId != 0)
                    {
                        ItemQualifier aq(auction);
                        power = std::max(power, sRandomItemMgr.ItemStatWeight(bot, aq));
                    }
                    if (isReserveShield)
                        power = std::max<uint32>(power, 800u);
                    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
                        (bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_MAGE || bot->getClass() == CLASS_WARLOCK) &&
                        proto->Class == ITEM_CLASS_WEAPON &&
                        proto->SubClass == ITEM_SUBCLASS_WEAPON_WAND &&
                        !bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED))
                        power = std::max<uint32>(power, 1200u);
                    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
                        isBareHanded &&
                        ItemUsageValue::IsRealCombatMainhand(proto))
                        power = std::max<uint32>(power, 1200u);
                }
                break;
            case ItemUsage::ITEM_USAGE_AMMO:
                power = 700u;
                break;
            case ItemUsage::ITEM_USAGE_USE:
                power = sPlayerbotAIConfig.livingEconomyOverhaul
                    ? (isProtPotionBuy ? 900u : 450u)
                    : 1u;
                break;
            case ItemUsage::ITEM_USAGE_SKILL:
            {
                if (!sPlayerbotAIConfig.cheatFreeCrafting && proto->Class != ITEM_CLASS_RECIPE)
                {
                    uint32 endgameFloor = 0;
                    uint32 endgameMax = 0;
                    bool const isEndgameExempt = GetEndgameAhPriceBand(proto->ItemId, endgameFloor, endgameMax);
                    uint32 const saneRawTradeCap = (!isEndgameExempt &&
                        sPlayerbotAIConfig.livingEconomyOverhaul &&
                        proto->Class == ITEM_CLASS_TRADE_GOODS &&
                        !ItemUsageValue::IsItemSoldByAnyVendor(proto) &&
                        proto->SellPrice > 0)
                        ? std::max<uint32>(proto->SellPrice * 30u, 150u)
                        : 0u;
                    uint32 maxUnitPrice = std::max({ ItemUsageValue::GetBotAHSellMaxPrice(proto), proto->BuyPrice, saneRawTradeCap, endgameMax });
                    if (maxUnitPrice > 0 && (totalCost / auction->itemCount) > static_cast<uint32>(maxUnitPrice * 1.5f))
                        continue;
                }
                power = 500;
                if (sPlayerbotAIConfig.livingEconomyOverhaul && isEndgameRecipeBuy(proto))
                {
                    power = 1200u;
                }
                else if (sPlayerbotAIConfig.livingEconomyOverhaul && proto->Class != ITEM_CLASS_RECIPE)
                {
                    uint32 const held = bot->GetItemCount(proto->ItemId, false);
                    if (held == 0)
                    {
                        power = 1000;
                    }
                    else if (proto->Class == ITEM_CLASS_TRADE_GOODS)
                    {
                        uint32 maxReq = 0u;
                        for (uint32 sid : AI_VALUE(std::vector<uint32>, "craft spells"))
                        {
                            SpellEntry const* spInfo = sServerFacade.LookupSpellInfo(sid);
                            if (!spInfo)
                                continue;
                            if (CraftSpellsValue::GetCraftMarketTier(sid, bot) != 1u &&
                                !ShouldCraftSpellValue::SpellGivesSkillUp(sid, bot))
                                continue;
                            for (uint8 r = 0; r < MAX_SPELL_REAGENTS; ++r)
                            {
                                if (spInfo->Reagent[r] == static_cast<int32>(proto->ItemId) && spInfo->ReagentCount[r] > maxReq)
                                    maxReq = spInfo->ReagentCount[r];
                            }
                        }

                        // Bolt recipes only list 2 cloth per bolt while finished items need 3-4 bolts (6-8 cloth),
                        // and Miners+BS/Eng need 6-12 Copper Ore per multi-bar craft.
                        if (ai->HasSkill(SKILL_TAILORING) &&
                            (proto->ItemId == 2589 || proto->ItemId == 2592 || proto->ItemId == 4306 || proto->ItemId == 4338 || proto->ItemId == 14047))
                            maxReq = std::max<uint32>(maxReq, 10u);
                        else if (proto->ItemId == 2770 && (ai->HasSkill(SKILL_BLACKSMITHING) || ai->HasSkill(SKILL_ENGINEERING)))
                            maxReq = std::max<uint32>(maxReq, 10u);

                        uint32 const buyCap = std::min<uint32>(std::max<uint32>(1u, proto->GetMaxStackSize()), std::max<uint32>(6u, maxReq));
                        if (held >= buyCap)
                            continue;

                        if (held >= std::max<uint32>(1u, maxReq) &&
                            ItemUsageValue::GetFactionAHListingCount(proto, bot) <= 2u)
                            continue;
                    }
                }
                break;
            }
            case ItemUsage::ITEM_USAGE_DISENCHANT:
            {
                if (sPlayerbotAIConfig.livingEconomyOverhaul)
                {
                    uint32 const deCap = bot->GetLevel() < 20 ? 1800u : (bot->GetLevel() < 40 ? 2000u : 5000u);
                    bool const isDisenchantableGreen =
                        proto->Quality == ITEM_QUALITY_UNCOMMON &&
                        (proto->Class == ITEM_CLASS_ARMOR || proto->Class == ITEM_CLASS_WEAPON);
                    if (!isDisenchantableGreen || totalCost > deCap || totalCost > std::max<uint32>(proto->SellPrice * 4u, 1000u))
                        continue;
                    bool const needsStrangeDust = (bot->GetSkillValue(SKILL_ENCHANTING) < 75u || bot->GetItemCount(10940, false) < 5u);
                    if (needsStrangeDust && proto->ItemLevel <= 20)
                        power = (proto->Class == ITEM_CLASS_ARMOR) ? 750u : ((proto->Class == ITEM_CLASS_WEAPON) ? 650u : 550u);
                    else
                        power = 550u;
                }
                break;
            }
            case ItemUsage::ITEM_USAGE_AH:
            {
                auto pmo = sPerformanceMonitor.start(PERF_MON_VALUE, "IsWorthBuyingFromAhToResellAtAH", ai);
                bool isWorthBuyingFromAhToResellAtAH = ItemUsageValue::IsWorthBuyingFromAhToResellAtAH(proto, totalCost, auction->itemCount, bot);
                pmo.reset();

                if (!isWorthBuyingFromAhToResellAtAH)
                    continue;
                power = 1000;
                break;
            }
            case ItemUsage::ITEM_USAGE_VENDOR:
                //basically if AH price is lower than vendor sell price then it's worth it
                if (totalCost / auction->itemCount >= (int32)proto->SellPrice)
                    continue;
                power = 1000;
                break;
            case ItemUsage::ITEM_USAGE_FORCE_NEED:
            case ItemUsage::ITEM_USAGE_FORCE_GREED:
                power = 1000;
                break;
            }

            uint32 scoredPower = 0u;
            if (sPlayerbotAIConfig.livingEconomyOverhaul && auction->itemCount > 1 &&
                (usage == ItemUsage::ITEM_USAGE_SKILL ||
                 usage == ItemUsage::ITEM_USAGE_USE ||
                 usage == ItemUsage::ITEM_USAGE_AMMO ||
                 usage == ItemUsage::ITEM_USAGE_AH ||
                 usage == ItemUsage::ITEM_USAGE_VENDOR))
            {
                // Score stackable listings by per-unit cost so fair stacks aren't ranked behind overpriced 1-stacks.
                uint64 const count64 = static_cast<uint64>(auction->itemCount);
                scoredPower = static_cast<uint32>((static_cast<uint64>(power) * 1000ull * count64) / (static_cast<uint64>(totalCost) + count64));
            }
            else
            {
                scoredPower = static_cast<uint32>((static_cast<uint64>(power) * 1000ull) / (static_cast<uint64>(totalCost) + 1ull));
            }
            if (sPlayerbotAIConfig.livingEconomyOverhaul &&
                (usage == ItemUsage::ITEM_USAGE_EQUIP || usage == ItemUsage::ITEM_USAGE_BAD_EQUIP))
            {
                bool const isTopEquipPriority =
                    (proto->Class == ITEM_CLASS_CONTAINER) ||
                    (isBareHanded && ItemUsageValue::IsRealCombatMainhand(proto)) ||
                    (proto->Class == ITEM_CLASS_WEAPON &&
                     ((bot->getClass() == CLASS_HUNTER &&
                       (proto->SubClass == ITEM_SUBCLASS_WEAPON_BOW ||
                        proto->SubClass == ITEM_SUBCLASS_WEAPON_GUN ||
                        proto->SubClass == ITEM_SUBCLASS_WEAPON_CROSSBOW)) ||
                      ((bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_MAGE || bot->getClass() == CLASS_WARLOCK) &&
                       proto->SubClass == ITEM_SUBCLASS_WEAPON_WAND &&
                       !bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED))));
                uint32 const tierOffset = isTopEquipPriority ? 100000000u : 50000000u;
                scoredPower = tierOffset + std::min<uint32>(scoredPower, 40000000u);
            }

            auctionPowers.push_back(std::make_pair(auction, scoredPower));
        }

        std::sort(auctionPowers.begin(), auctionPowers.end(), [](std::pair<AuctionEntry*, uint32> const& i, std::pair<AuctionEntry*, uint32> const& j) { return i.second > j.second; });

        bool bidItems = false;
        uint32 queuedBids = 0;
        uint32 skillBuys = 0;
        uint32 const maxSkillBuysPerVisit =
            (sPlayerbotAIConfig.livingEconomyOverhaul &&
             bot->GetLevel() >= 32 && bot->GetLevel() < 40 &&
             AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::mount) > 0)
            ? 2u : 3u;
        std::unordered_map<uint32, uint32> queuedProtPotionCounts;
        std::unordered_set<uint32> boughtEquipSlots;
        std::unordered_set<uint32> bidEndgameRecipes;

        for (auto auctionPower : auctionPowers)
        {
            auction = auctionPower.first;

            if (!auction)
                continue;

            auction = auctionHouse->GetAuction(auction->Id);

            if (!auction)
                continue;

            usage = AI_VALUE2(ItemUsage, "item usage", ItemQualifier(auction).GetQualifier());
            ItemPrototype const* bidProto = sObjectMgr.GetItemPrototype(auction->itemTemplate);
            bool const isReserveShieldBid = isReserveTankShieldBuy(bidProto);
            if (isReserveShieldBid && usage != ItemUsage::ITEM_USAGE_EQUIP && usage != ItemUsage::ITEM_USAGE_BAD_EQUIP)
                usage = ItemUsage::ITEM_USAGE_EQUIP;
            bool const isProtPotionBid = isEndgameProtPotionBuy(bidProto);
            if (isProtPotionBid && usage != ItemUsage::ITEM_USAGE_USE)
                usage = ItemUsage::ITEM_USAGE_USE;

            if (sPlayerbotAIConfig.livingEconomyOverhaul && usage == ItemUsage::ITEM_USAGE_SKILL && skillBuys >= maxSkillBuysPerVisit)
                continue;

            if (bidProto && isEndgameAhRecipeId(bidProto->ItemId) && bidEndgameRecipes.count(bidProto->ItemId))
                continue;

            if (bidProto && isProtPotionBid && bot->GetItemCount(bidProto->ItemId, false) + queuedProtPotionCounts[bidProto->ItemId] >= 5u)
                continue;

            uint32 currentBidPrice = std::max(auction->bid, auction->startbid);
            uint32 currentBuyoutPrice = auction->buyout;

            bool shouldBuyout = false;

            //determine if should look at buyout or bid price depending on item usage
            uint32 price = currentBuyoutPrice;

            if (usage == ItemUsage::ITEM_USAGE_VENDOR || usage == ItemUsage::ITEM_USAGE_FORCE_GREED || usage == ItemUsage::ITEM_USAGE_NONE)
            {
                //do not care for buyout price for items that bot does not need
                price = currentBidPrice;
            }
            else if (currentBidPrice < static_cast<uint32>(currentBuyoutPrice * 0.3f) && !urand(0,1))
            {
                //if bid price < 30% of buyout, then might as well (50/50) chance consider bid price directly
                price = currentBidPrice;
            }

            if (sPlayerbotAIConfig.livingEconomyOverhaul && bidProto &&
                (usage == ItemUsage::ITEM_USAGE_EQUIP || usage == ItemUsage::ITEM_USAGE_BAD_EQUIP) &&
                boughtEquipSlots.count(bidProto->InventoryType))
                continue;

            //first check if has money for buyout price (if checking against buyout price)
            if (price == currentBuyoutPrice && (freeMoney.find(usage) == freeMoney.end() || price + queuedBids > getAhBuyBudget(usage, bidProto)))
            {
                //check for free money for bid price next if has no money for buyout
                price = currentBidPrice;
            }

            //check if have money for bid price (if checking against bid price)
            if (price != currentBuyoutPrice && (freeMoney.find(usage) == freeMoney.end() || price + queuedBids > getAhBuyBudget(usage, bidProto)))
            {
                if (!urand(0, 5))
                    break;
                else
                    continue;
            }

            freeMoney[ItemUsage::ITEM_USAGE_EQUIP] = freeMoney[ItemUsage::ITEM_USAGE_BAD_EQUIP] = (uint32)NeedMoneyFor::gear;
            freeMoney[ItemUsage::ITEM_USAGE_USE] = (uint32)NeedMoneyFor::consumables;
            freeMoney[ItemUsage::ITEM_USAGE_SKILL] = freeMoney[ItemUsage::ITEM_USAGE_DISENCHANT] = (uint32)NeedMoneyFor::tradeskill;
            freeMoney[ItemUsage::ITEM_USAGE_AMMO] = (uint32)NeedMoneyFor::ammo;
            freeMoney[ItemUsage::ITEM_USAGE_QUEST] = freeMoney[ItemUsage::ITEM_USAGE_AH] = freeMoney[ItemUsage::ITEM_USAGE_VENDOR] = freeMoney[ItemUsage::ITEM_USAGE_FORCE_NEED] = freeMoney[ItemUsage::ITEM_USAGE_FORCE_GREED] = (uint32)NeedMoneyFor::anything;
         
            ItemUsage reportUsage = isReserveShieldBid
                ? ItemUsage::ITEM_USAGE_EQUIP
                : (isProtPotionBid ? ItemUsage::ITEM_USAGE_USE : AI_VALUE2(ItemUsage, "item usage", ItemQualifier(auction).GetQualifier()));

            std::string reason = ItemUsageValue::ReasonForNeed(reportUsage, auction, auction->itemCount, bot);            

            bidItems = BidItem(requester, auction, price, auctioneer, price == currentBuyoutPrice, reason);

            if (bidItems)
            {
                totalcount++;
                queuedBids += price;
                if (reportUsage == ItemUsage::ITEM_USAGE_SKILL)
                    ++skillBuys;
                if (bidProto && isEndgameAhRecipeId(bidProto->ItemId))
                    bidEndgameRecipes.insert(bidProto->ItemId);
                if (bidProto && isProtPotionBid)
                    queuedProtPotionCounts[bidProto->ItemId] += auction->itemCount;
                if (sPlayerbotAIConfig.livingEconomyOverhaul && bidProto &&
                    (reportUsage == ItemUsage::ITEM_USAGE_EQUIP || reportUsage == ItemUsage::ITEM_USAGE_BAD_EQUIP))
                    boughtEquipSlots.insert(bidProto->InventoryType);
            }

            if (!urand(0, 5) || totalcount > 10)
                break;

            RESET_AI_VALUE2(uint32, "free money for", freeMoney[usage]);
        }

        if (sPlayerbotAIConfig.livingEconomyOverhaul)
            SET_AI_VALUE2(time_t, "manual time", "last capital ah shop", time(nullptr));

        return bidItems;
    }

    int pos = text.find(" ");
    if (pos == std::string::npos) return false;

    std::string priceStr = text.substr(0, pos);
    uint32 price = ChatHelper::parseMoney(priceStr);

    for (auto curAuction : map)
    {
        auction = curAuction.second;

        if (auction->owner == bot->GetGUIDLow())
            continue;

        ItemPrototype const* proto = sObjectMgr.GetItemPrototype(auction->itemTemplate);

        if (!proto)
            continue;

        if(!proto->Name1)
            continue;

        if (!strstri(proto->Name1, text.c_str()))
            continue;

        if (price && auction->bid + 5 > price)
            continue;

        uint32 cost = std::min(auction->buyout, uint32(std::max(auction->bid, auction->startbid) * frand(1.05f, 1.25f)));

        uint32 power = auction->itemCount;
        power *= 1000;
        power /= cost;

        auctionPowers.push_back(std::make_pair(auction, power));
    }

    if (auctionPowers.empty())
        return false;

    std::sort(auctionPowers.begin(), auctionPowers.end(), [](std::pair<AuctionEntry*, uint32> const& i, std::pair<AuctionEntry*, uint32> const& j) { return i.second > j.second; });

    auction = auctionPowers.begin()->first;

    uint32 cost = std::min(auction->buyout, uint32(std::max(auction->bid, auction->startbid) * frand(1.05f, 1.25f)));

    return BidItem(requester, auction, cost, auctioneer, cost == auction->buyout);
}

bool AhBidAction::BidItem(Player* requester, AuctionEntry* auction, uint32 price, Unit* auctioneer, bool isBuyout, std::string reason)
{
    AuctionHouseEntry const* auctionHouseEntry = bot->GetSession()->GetCheckedAuctionHouseForAuctioneer(auctioneer->GetObjectGuid());
    if (!auctionHouseEntry)
        return false;

    // always return pointer
    AuctionHouseObject* auctionHouse = sAuctionMgr.GetAuctionsMap(auctionHouseEntry);

    if (!auctionHouse)
        return false;

    auction = auctionHouse->GetAuction(auction->Id);

    if (!auction)
        return false;

    // Bids the auction house refuses for their price or the bot's money are not sent
    if (price <= auction->bid || price < auction->startbid || price > bot->GetMoney())
        return false;

    if ((price < auction->buyout || !auction->buyout) && price < auction->bid + auction->GetAuctionOutBid())
        return false;


    WorldPacket packet(CMSG_AUCTION_PLACE_BID);
    packet << auctioneer->GetObjectGuid();
    packet << auction->Id;
    packet << price;

    ItemQualifier itemQualifier(auction);
    uint32 count = auction->itemCount;

    ItemPrototype const* proto = sObjectMgr.GetItemPrototype(auction->itemTemplate);

    // Dereferenced unguarded below. Checked here rather than relying on the
    // callers, because the auction is re-fetched from the auction house above
    // and this is the frame that reads the prototype.
    if (!proto)
        return false;

    // The money leaves the bot when the world thread handles the packet
    ai->QueuePacket(packet);

    sPlayerbotAIConfig.logEvent(ai, "AhBidAction", proto->Name1, std::to_string(proto->ItemId));
    std::ostringstream out;
    if (isBuyout)
    {
        out << "Buying out " << ChatHelper::formatItem(itemQualifier, count) << " for " << ChatHelper::formatMoney(price) << " on the AH";
    }
    else
    {
        out << "Bidding " << ChatHelper::formatMoney(price) << " on " << ChatHelper::formatItem(itemQualifier, count) << " on the AH";
    }
    if (!reason.empty())
        out << " " << reason;
    ai->TellPlayerNoFacing(requester, out.str(), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
    return true;
}

static std::string TrimAuctionText(const std::string& text)
{
    size_t begin = text.find_first_not_of(' ');
    if (begin == std::string::npos)
        return "";

    size_t end = text.find_last_not_of(' ');
    return text.substr(begin, end - begin + 1);
}

static uint32 ParseAuctionPrice(const std::string& text)
{
    uint64 copper = 0;
    uint64 accumulated = 0;
    bool hasUnit = false;
    bool hasDigits = false;

    for (char c : text)
    {
        if (std::isdigit((unsigned char)c))
        {
            accumulated = std::min<uint64>(accumulated * 10 + (c - '0'), MAX_MONEY_AMOUNT);
            hasDigits = true;
        }
        else if (c == 'g' || c == 'G')
        {
            copper += accumulated * GOLD;
            accumulated = 0;
            hasUnit = true;
        }
        else if (c == 's' || c == 'S')
        {
            copper += accumulated * SILVER;
            accumulated = 0;
            hasUnit = true;
        }
        else if (c == 'c' || c == 'C')
        {
            copper += accumulated;
            accumulated = 0;
            hasUnit = true;
        }
        else if (c != ' ')
            return 0;
    }

    if (!hasDigits)
        return 0;

    copper += hasUnit ? accumulated : accumulated * GOLD;
    return uint32(std::min<uint64>(copper, MAX_MONEY_AMOUNT));
}

bool AuctionCommandAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    std::string param = TrimAuctionText(event.getParam());

    std::string command = param;
    std::string rest;
    size_t space = param.find(' ');
    if (space != std::string::npos)
    {
        command = param.substr(0, space);
        rest = TrimAuctionText(param.substr(space + 1));
    }
    std::transform(command.begin(), command.end(), command.begin(), [](unsigned char c) { return (char)std::tolower(c); });

    if (param.empty() || command == "list")
        return ListAuctions(requester);

    bool add = command == "add";
    bool cancel = command == "remove" || command == "cancel";
    if ((!add && !cancel) || rest.empty())
    {
        ai->TellPlayerNoFacing(requester, "Usage: auction | auction add [item] <money> | auction remove [item] or <auction id>", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
        return false;
    }

    Unit* auctioneer = FindAuctioneer();
    if (!auctioneer)
    {
        ai->TellPlayerNoFacing(requester, add ? "I need to be near an auctioneer to post an auction" : "I need to be near an auctioneer to cancel an auction", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
        return false;
    }

    std::unique_lock<std::mutex> guard(sRandomPlayerbotMgr.m_ahActionMutex, std::try_to_lock);
    if (!guard.owns_lock())
    {
        ai->TellPlayerNoFacing(requester, "The auction house is busy, try again.", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
        return false;
    }

    if (add)
        return AddAuction(requester, rest, auctioneer);

    return RemoveAuctions(requester, rest, auctioneer);
}

Unit* AuctionCommandAction::FindAuctioneer()
{
    std::list<ObjectGuid> npcs = AI_VALUE(std::list<ObjectGuid>, "nearest npcs");
    for (auto& guid : npcs)
    {
        Unit* npc = bot->GetNPCIfCanInteractWith(guid, UNIT_NPC_FLAG_AUCTIONEER);
        if (npc)
            return npc;
    }
    return nullptr;
}

bool AuctionCommandAction::ListAuctions(Player* requester)
{
    static const char* houseNames[MAX_AUCTION_HOUSE_TYPE] = { "Alliance", "Horde", "Neutral" };

    std::vector<std::string> lines;
    time_t now = time(nullptr);

    {
        std::unique_lock<std::mutex> guard(sRandomPlayerbotMgr.m_ahActionMutex, std::try_to_lock);
        if (!guard.owns_lock())
        {
            ai->TellPlayerNoFacing(requester, "The auction house is busy, try again.", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
            return false;
        }

        for (uint32 houseType = 0; houseType < MAX_AUCTION_HOUSE_TYPE; ++houseType)
        {
            AuctionHouseObject* auctionHouse = sAuctionMgr.GetAuctionsMap(AuctionHouseType(houseType));
            if (!auctionHouse)
                continue;

            for (auto const& entry : auctionHouse->GetAuctions())
            {
                AuctionEntry* auction = entry.second;
                if (!auction || auction->owner != bot->GetGUIDLow())
                    continue;

                ItemQualifier itemQualifier(auction);
                std::ostringstream out;
                out << "#" << auction->Id << " " << ChatHelper::formatItem(itemQualifier, auction->itemCount);


                if (auction->bid)
                    out << " bid " << ChatHelper::formatMoney(auction->bid);
                else
                    out << " min bid " << ChatHelper::formatMoney(auction->startbid);

                if (auction->buyout)
                    out << ", buyout " << ChatHelper::formatMoney(auction->buyout);

                if (auction->expireTime > now)
                    out << ", " << secsToTimeString(auction->expireTime - now, true) << " left";
                else
                    out << ", expiring";

                out << " (" << houseNames[houseType] << ")";
                lines.push_back(out.str());
            }
        }
    }

    if (lines.empty())
    {
        ai->TellPlayerNoFacing(requester, "I have no active auctions", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
        return true;
    }

    ai->TellPlayerNoFacing(requester, "My active auctions (" + std::to_string(lines.size()) + "):", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
    const size_t maxLines = 15;
    for (size_t i = 0; i < lines.size() && i < maxLines; ++i)
        ai->TellPlayerNoFacing(requester, lines[i], PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);

    if (lines.size() > maxLines)
        ai->TellPlayerNoFacing(requester, "...and " + std::to_string(lines.size() - maxLines) + " more", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);

    return true;
}

bool AuctionCommandAction::AddAuction(Player* requester, const std::string& param, Unit* auctioneer)
{
    std::string itemText = param;
    uint32 price = 0;

    size_t linkEnd = param.rfind("|r");
    if (linkEnd != std::string::npos)
    {
        itemText = param.substr(0, linkEnd + 2);
        std::string priceText = TrimAuctionText(param.substr(linkEnd + 2));
        price = ParseAuctionPrice(priceText);
        if (!priceText.empty() && !price)
        {
            ai->TellPlayerNoFacing(requester, "Price must look like 5 (gold), 5g, 50s or 5g50s20c", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
            return false;
        }
    }
    else
    {
        size_t lastSpace = param.rfind(' ');
        if (lastSpace != std::string::npos)
        {
            uint32 trailingPrice = ParseAuctionPrice(param.substr(lastSpace + 1));
            if (trailingPrice)
            {
                price = trailingPrice;
                itemText = TrimAuctionText(param.substr(0, lastSpace));
            }
        }
    }

    std::list<Item*> found = ai->InventoryParseItems(itemText, IterateItemsMask::ITERATE_ITEMS_IN_BAGS);
    if (found.empty())
    {
        ai->TellPlayerNoFacing(requester, "I don't have that item in my bags", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
        return false;
    }

    Item* item = found.front();
    ItemPrototype const* proto = item->GetProto();
    if (!proto)
        return false;

    AuctionHouseEntry const* auctionHouseEntry = bot->GetSession()->GetCheckedAuctionHouseForAuctioneer(auctioneer->GetObjectGuid());
    if (!auctionHouseEntry)
        return false;

    if (!price)
    {
        uint64 pricePerItem = (uint64(ItemUsageValue::GetBotSellPrice(proto, bot)) * urand(75, 100)) / 100;
        if (!pricePerItem)
            pricePerItem = 1;
        price = uint32(std::min<uint64>(pricePerItem * item->GetCount(), MAX_MONEY_AMOUNT));
    }

    if (price < 2)
        price = 2;

    uint32 time = GetPostTime();
    uint32 deposit = AuctionHouseMgr::GetAuctionDeposit(auctionHouseEntry, time * MINUTE, item);
    if (deposit > bot->GetMoney())
    {
        std::ostringstream out;
        out << "I need " << ChatHelper::formatMoney(deposit) << " for the deposit on " << ChatHelper::formatItem(item, item->GetCount());
        ai->TellPlayerNoFacing(requester, out.str(), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
        return false;
    }

    ItemQualifier itemQualifier(item);
    uint32 count = item->GetCount();

    if (PostItem(requester, item, price, auctioneer, time))
        return true;

    std::ostringstream out;
    out << "I could not post " << ChatHelper::formatItem(itemQualifier, count) << " to the AH";
    ai->TellPlayerNoFacing(requester, out.str(), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
    return false;
}

bool AuctionCommandAction::RemoveAuctions(Player* requester, const std::string& param, Unit* auctioneer)
{
    AuctionHouseEntry const* auctionHouseEntry = bot->GetSession()->GetCheckedAuctionHouseForAuctioneer(auctioneer->GetObjectGuid());
    if (!auctionHouseEntry)
        return false;

    AuctionHouseObject* auctionHouse = sAuctionMgr.GetAuctionsMap(auctionHouseEntry);
    if (!auctionHouse)
        return false;

    std::set<uint32> itemIds = ChatHelper::ExtractAllItemIds(param);
    uint32 auctionId = 0;
    if (itemIds.empty())
    {
        std::string idText = param[0] == '#' ? param.substr(1) : param;
        if (idText.empty() || idText.size() > 9 || !std::all_of(idText.begin(), idText.end(), [](unsigned char c) { return std::isdigit(c); }))
        {
            ai->TellPlayerNoFacing(requester, "Usage: auction remove [item] or auction remove <auction id>", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
            return false;
        }
        auctionId = std::stoul(idText);
    }

    std::vector<uint32> auctionIds;
    std::vector<std::string> bidAuctions;
    for (auto const& entry : auctionHouse->GetAuctions())
    {
        AuctionEntry* auction = entry.second;
        if (!auction || auction->owner != bot->GetGUIDLow())
            continue;


        if (auctionId ? auction->Id != auctionId : itemIds.find(auction->itemTemplate) == itemIds.end())
            continue;

        if (auction->bid)
        {
            ItemQualifier itemQualifier(auction);
            std::ostringstream out;
            out << "Auction #" << auction->Id << " " << ChatHelper::formatItem(itemQualifier, auction->itemCount) << " has a bid, I can't cancel it";
            bidAuctions.push_back(out.str());
            continue;
        }

        auctionIds.push_back(auction->Id);
    }

    for (const std::string& line : bidAuctions)
        ai->TellPlayerNoFacing(requester, line, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);

    if (auctionIds.empty())
    {
        if (bidAuctions.empty())
            ai->TellPlayerNoFacing(requester, "I have no matching auction at this auction house", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
        return false;
    }

    bool removed = false;
    for (uint32 id : auctionIds)
    {
        AuctionEntry* auction = auctionHouse->GetAuction(id);
        if (!auction || auction->bid)
            continue;

        ItemQualifier itemQualifier(auction);
        uint32 count = auction->itemCount;

        WorldPacket packet(CMSG_AUCTION_REMOVE_ITEM);
        packet << auctioneer->GetObjectGuid();
        packet << id;

        // The auction ends when the world thread handles the packet
        ai->QueuePacket(packet);
        removed = true;

        std::ostringstream out;
        out << "Cancelling auction #" << id << " " << ChatHelper::formatItem(itemQualifier, count) << ", the item is coming back by mail";
        ai->TellPlayerNoFacing(requester, out.str(), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);
    }

    return removed;
}
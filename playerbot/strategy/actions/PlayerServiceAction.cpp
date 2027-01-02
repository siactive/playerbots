#include "playerbot/playerbot.h"
#include "PlayerServiceAction.h"
#include "playerbot/RandomPlayerbotMgr.h"
#include "playerbot/BotSocialMgr.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/values/ItemUsageValue.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"

#include <algorithm>
#include <cctype>
#include <mutex>
#include <unordered_map>

using namespace ai;

namespace
{
    enum class PendingServiceType : uint8
    {
        None = 0,
        Water = 1,
        Food = 2,
        Portal = 3,
        Enchant = 4,
        Lockpick = 5
    };

    struct PendingPlayerService
    {
        uint32 botGuidLow = 0;
        uint32 playerGuidLow = 0;
        PendingServiceType type = PendingServiceType::None;
        uint32 spellId = 0;
        std::string keyword;
        std::string cityName;
        time_t expiresAt = 0;
        bool portalCastDone = false;
        time_t leaveGroupAt = 0;
        bool temporaryGroup = false;
        bool tradeAttempted = false;
    };

    std::mutex s_serviceMutex;
    std::unordered_map<uint64, PendingPlayerService> s_pendingServices;
    std::unordered_map<uint32, time_t> s_ritualClickCooldown;
    std::unordered_map<uint32, time_t> s_lastTradeAdByTeam;
    std::unordered_map<uint32, time_t> s_lastTradeAdByBot;

    uint64 MakeServiceKey(uint32 botGuidLow, uint32 playerGuidLow)
    {
        return (static_cast<uint64>(botGuidLow) << 32) | static_cast<uint64>(playerGuidLow);
    }

    std::string ToLowerTrim(std::string s)
    {
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
            s.erase(s.begin());
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
            s.pop_back();
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    struct SummoningPortalFinder
    {
        WorldObject const* center;
        float range;
        bool operator()(GameObject* go) const
        {
            if (!go || !sServerFacade.isSpawned(go))
                return false;
            if (go->GetGoType() != GAMEOBJECT_TYPE_SUMMONING_RITUAL || go->GetEntry() != 36727)
                return false;
            if (go->GetLootState() != GO_READY && go->GetLootState() != GO_ACTIVATED)
                return false;
            return center->IsWithinDistInMap(go, range);
        }
    };

    Item* FindBestConjuredConsumable(Player* bot, Player* requester, bool wantWater)
    {
        if (!bot || !requester)
            return nullptr;

        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (!ai)
            return nullptr;

        std::string const listName = wantWater ? "water" : "food";
        std::list<Item*> items = ai->InventoryParseItems(listName, IterateItemsMask::ITERATE_ITEMS_IN_BAGS);
        Item* best = nullptr;
        uint32 bestReqLevel = 0;
        uint32 bestCount = 0;

        for (Item* item : items)
        {
            if (!item || item->IsInTrade() || !item->IsConjuredConsumable() || !item->CanBeTraded())
                continue;
            ItemPrototype const* proto = item->GetProto();
            if (!proto || proto->RequiredLevel > requester->GetLevel())
                continue;
            if (requester->CanUseItem(proto) != EQUIP_ERR_OK)
                continue;

            if (!best || proto->RequiredLevel > bestReqLevel ||
                (proto->RequiredLevel == bestReqLevel && item->GetCount() > bestCount))
            {
                best = item;
                bestReqLevel = proto->RequiredLevel;
                bestCount = item->GetCount();
            }
        }
        return best;
    }

    uint32 FindBestConjureSpell(Player* bot, Player* requester, bool wantWater)
    {
        if (!bot || !requester)
            return 0;

        // Classic 1.12.1 Conjure Water / Conjure Food ranks highest -> lowest
        static uint32 const kWaterSpells[] = { 10140, 10139, 10138, 6127, 5506, 5505, 5504 };
        static uint32 const kFoodSpells[]  = { 28612, 10145, 10144, 6129, 990, 597, 587 };

        uint32 const* list = wantWater ? kWaterSpells : kFoodSpells;
        size_t const count = wantWater ? (sizeof(kWaterSpells) / sizeof(kWaterSpells[0]))
                                       : (sizeof(kFoodSpells) / sizeof(kFoodSpells[0]));

        for (size_t i = 0; i < count; ++i)
        {
            uint32 const spellId = list[i];
            if (!bot->HasSpell(spellId))
                continue;

            SpellEntry const* info = sSpellTemplate.LookupEntry<SpellEntry>(spellId);
            if (!info)
                continue;

            uint32 const createdItemId = info->EffectItemType[0];
            ItemPrototype const* proto = createdItemId ? sObjectMgr.GetItemPrototype(createdItemId) : nullptr;
            if (proto && proto->RequiredLevel > requester->GetLevel())
                continue;

            return spellId;
        }
        return 0;
    }

    bool PutItemInTradeSlot(Player* bot, Item* item)
    {
        if (!bot || !item || !bot->GetTradeData() || item->IsInTrade())
            return false;

        TradeData* trade = bot->GetTradeData();
        int8 slot = -1;
        for (uint8 i = 0; i < TRADE_SLOT_TRADED_COUNT; ++i)
        {
            if (trade->GetItem(TradeSlots(i)) == nullptr)
            {
                slot = static_cast<int8>(i);
                break;
            }
        }
        if (slot < 0)
            return false;

        WorldPacket packet(CMSG_SET_TRADE_ITEM, 3);
        packet << static_cast<uint8>(slot) << static_cast<uint8>(item->GetBagSlot()) << static_cast<uint8>(item->GetSlot());
        bot->GetSession()->HandleSetTradeItemOpcode(packet);
        return true;
    }

    bool CanRoguePickTradeBox(Player* bot, Item* item, uint32& outReqSkill)
    {
        outReqSkill = 0;
        if (!bot || !item || bot->getClass() != CLASS_ROGUE || !bot->HasSpell(1804))
            return false;
        if (item->HasFlag(ITEM_FIELD_FLAGS, ITEM_DYNFLAG_UNLOCKED))
            return false;
        uint32 const lockId = item->GetProto()->LockID;
        if (!lockId)
            return false;
        LockEntry const* lockInfo = sLockStore.LookupEntry(lockId);
        if (!lockInfo)
            return false;

        uint32 const botSkill = bot->GetSkillValue(SKILL_LOCKPICKING);
        for (int i = 0; i < MAX_LOCK_CASE; ++i)
        {
            if (lockInfo->Type[i] == LOCK_KEY_SKILL && lockInfo->Index[i] == LOCKTYPE_PICKLOCK)
            {
                outReqSkill = lockInfo->Skill[i];
                return botSkill >= lockInfo->Skill[i];
            }
        }
        return false;
    }

    uint32 PickBestTradeEnchantSpell(Player* bot, Item* item, std::string const& keyword, uint32& outNoMatsSpellId)
    {
        outNoMatsSpellId = 0;
        if (!bot || !item || !bot->HasSkill(SKILL_ENCHANTING))
            return 0;

        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (!ai || !ai->GetAiObjectContext())
            return 0;

        AiObjectContext* context = ai->GetAiObjectContext();
        std::vector<uint32> enchantSpells = context->GetValue<std::vector<uint32>>("enchant spells")->Get();

        uint32 bestSpell = 0;
        int bestScore = -1;
        uint32 bestNoMats = 0;
        int bestNoMatsScore = -1;

        for (uint32 spellId : enchantSpells)
        {
            SpellEntry const* info = sSpellTemplate.LookupEntry<SpellEntry>(spellId);
            if (!info || info->Effect[0] != SPELL_EFFECT_ENCHANT_ITEM)
                continue;
            if (!item->IsFitToSpellRequirements(info))
                continue;

            std::string spellName = info->SpellName[0] ? ToLowerTrim(info->SpellName[0]) : "";
            int score = static_cast<int>(info->spellLevel) * 10 + static_cast<int>(info->baseLevel);
            if (!keyword.empty())
            {
                if (spellName.find(keyword) != std::string::npos)
                    score += 10000;
            }

            bool const canCraft = context->GetValue<bool>("can craft spell", std::to_string(spellId))->Get();
            if (canCraft)
            {
                if (score > bestScore)
                {
                    bestScore = score;
                    bestSpell = spellId;
                }
            }
            else if (score > bestNoMatsScore)
            {
                bestNoMatsScore = score;
                bestNoMats = spellId;
            }
        }

        outNoMatsSpellId = bestNoMats;
        return bestSpell;
    }

    bool ResolvePortalSpell(Team team, std::string const& arg, uint32& outSpellId, std::string& outCity)
    {
        if (team == ALLIANCE)
        {
            if (arg == "sw" || arg == "stormwind")
            {
                outSpellId = 10059;
                outCity = "Stormwind";
                return true;
            }
            if (arg == "if" || arg == "ironforge")
            {
                outSpellId = 11416;
                outCity = "Ironforge";
                return true;
            }
            if (arg == "darn" || arg == "darnassus")
            {
                outSpellId = 11419;
                outCity = "Darnassus";
                return true;
            }
        }
        else if (team == HORDE)
        {
            if (arg == "org" || arg == "orgrimmar")
            {
                outSpellId = 11417;
                outCity = "Orgrimmar";
                return true;
            }
            if (arg == "uc" || arg == "undercity")
            {
                outSpellId = 11418;
                outCity = "Undercity";
                return true;
            }
            if (arg == "tb" || arg == "thunderbluff" || arg == "thunder bluff")
            {
                outSpellId = 11420;
                outCity = "Thunder Bluff";
                return true;
            }
        }
        return false;
    }

    void SendPortalGroupInvite(Player* inviter, Player* invitee)
    {
        if (!inviter || !invitee || !inviter->GetSession())
            return;
        WorldPacket p;
        uint32 rolesMask = 0;
        p << std::string(invitee->GetName());
        p << rolesMask;
        inviter->GetSession()->HandleGroupInviteOpcode(p);
    }
}

bool PlayerServiceAction::IsServiceProviderOrPending(Player* bot, Player* trader)
{
    if (!sPlayerbotAIConfig.playerServicesEnabled || !bot || !trader || !trader->isRealPlayer())
        return false;

    if (bot->GetTeam() != trader->GetTeam() || bot->InBattleGround() || bot->IsInCombat() || bot->IsDead())
        return false;

    {
        std::lock_guard<std::mutex> lock(s_serviceMutex);
        auto it = s_pendingServices.find(MakeServiceKey(bot->GetGUIDLow(), trader->GetGUIDLow()));
        if (it != s_pendingServices.end() && time(nullptr) <= it->second.expiresAt)
            return true;
    }

    if (bot->getClass() == CLASS_MAGE)
        return true;
    if (bot->HasSkill(SKILL_ENCHANTING))
        return true;
    if (bot->getClass() == CLASS_ROGUE && bot->HasSpell(1804))
        return true;

    return false;
}

bool PlayerServiceAction::HandleTradeBegin(Player* bot, Player* trader)
{
    if (!sPlayerbotAIConfig.playerServicesEnabled || !bot || !trader || !trader->isRealPlayer())
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    PendingPlayerService pending;
    bool hasPending = false;
    {
        std::lock_guard<std::mutex> lock(s_serviceMutex);
        auto it = s_pendingServices.find(MakeServiceKey(bot->GetGUIDLow(), trader->GetGUIDLow()));
        if (it != s_pendingServices.end() && time(nullptr) <= it->second.expiresAt)
        {
            pending = it->second;
            hasPending = true;
        }
    }

    if (hasPending && (pending.type == PendingServiceType::Water || pending.type == PendingServiceType::Food))
    {
        bool const wantWater = (pending.type == PendingServiceType::Water);
        if (Item* item = FindBestConjuredConsumable(bot, trader, wantWater))
        {
            PutItemInTradeSlot(bot, item);
            ai->Whisper(wantWater ? "Here's some fresh water—hit Trade whenever you're ready!"
                                  : "Here's some conjured food—hit Trade whenever you're ready!",
                        trader->GetName());
            return true;
        }
        ai->Whisper("Hold on a sec, still conjuring a fresh stack for you!", trader->GetName());
        return true;
    }

    if (bot->HasSkill(SKILL_ENCHANTING) || (bot->getClass() == CLASS_ROGUE && bot->HasSpell(1804)))
    {
        if (hasPending && pending.type == PendingServiceType::Lockpick)
            ai->Whisper("Drop your lockbox in the 'Will not be traded' slot and I'll pop it right open!", trader->GetName());
        else if (hasPending && pending.type == PendingServiceType::Enchant)
            ai->Whisper("Drop your gear in the 'Will not be traded' slot and I'll apply the enchant!", trader->GetName());
        else if (bot->getClass() == CLASS_ROGUE && bot->HasSpell(1804))
            ai->Whisper("Need a lockbox opened? Drop it in the 'Will not be traded' slot!", trader->GetName());
        else if (bot->HasSkill(SKILL_ENCHANTING))
            ai->Whisper("Drop an item in the 'Will not be traded' slot for an enchant (or trade mats if I'm short).", trader->GetName());
        return true;
    }

    if (bot->getClass() == CLASS_MAGE)
    {
        if (Item* water = FindBestConjuredConsumable(bot, trader, true))
            PutItemInTradeSlot(bot, water);
        else if (Item* food = FindBestConjuredConsumable(bot, trader, false))
            PutItemInTradeSlot(bot, food);
        return true;
    }

    return false;
}

bool PlayerServiceAction::TryFulfillTradeService(Player* bot, Player* trader)
{
    if (!sPlayerbotAIConfig.playerServicesEnabled || !bot || !trader || !trader->isRealPlayer())
        return false;

    if (!bot->GetTradeData() || !trader->GetTradeData() || bot->GetTrader() != trader)
        return false;

    if (bot->GetTradeData()->GetSpell() != 0)
        return false;

    Item* nonTraded = trader->GetTradeData()->GetItem(TRADE_SLOT_NONTRADED);
    if (!nonTraded)
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai || bot->IsInCombat() || bot->IsDead() || bot->IsNonMeleeSpellCasted(false))
        return false;

    // 1. Rogue Trade Lockpicking (Pick Lock 1804)
    if (bot->getClass() == CLASS_ROGUE && bot->HasSpell(1804) && nonTraded->GetProto()->LockID != 0)
    {
        uint32 reqSkill = 0;
        if (CanRoguePickTradeBox(bot, nonTraded, reqSkill))
        {
            SpellEntry const* pickSpell = sSpellTemplate.LookupEntry<SpellEntry>(1804);
            if (pickSpell)
            {
                if (bot->IsMoving())
                    ai->StopMoving();

                Spell* spell = new Spell(bot, pickSpell, false);
                SpellCastTargets targets;
                targets.setTradeItemTarget(bot);
                SpellCastResult res = spell->SpellStart(&targets);
                if (res == SPELL_CAST_OK || (bot->GetTradeData() && bot->GetTradeData()->GetSpell() == 1804))
                {
                    ai->Whisper("Picking that lockbox for you now—click Trade once it unlocks!", trader->GetName());
                    return true;
                }
            }
        }
        else if (reqSkill > 0)
        {
            ai->Whisper("Sorry, my Lockpicking is " + std::to_string(bot->GetSkillValue(SKILL_LOCKPICKING)) +
                        " and that lockbox needs " + std::to_string(reqSkill) + ".", trader->GetName());
            return false;
        }
    }

    // 2. Enchanter Trade Enchanting
    if (bot->HasSkill(SKILL_ENCHANTING))
    {
        std::string keyword;
        {
            std::lock_guard<std::mutex> lock(s_serviceMutex);
            auto it = s_pendingServices.find(MakeServiceKey(bot->GetGUIDLow(), trader->GetGUIDLow()));
            if (it != s_pendingServices.end() && it->second.type == PendingServiceType::Enchant && time(nullptr) <= it->second.expiresAt)
                keyword = it->second.keyword;
        }

        uint32 noMatsSpellId = 0;
        uint32 spellId = PickBestTradeEnchantSpell(bot, nonTraded, keyword, noMatsSpellId);
        if (spellId)
        {
            SpellEntry const* info = sSpellTemplate.LookupEntry<SpellEntry>(spellId);
            if (info)
            {
                if (bot->IsMoving())
                    ai->StopMoving();

                Spell* spell = new Spell(bot, info, false);
                SpellCastTargets targets;
                targets.setTradeItemTarget(bot);
                SpellCastResult res = spell->SpellStart(&targets);
                if (res == SPELL_CAST_OK || (bot->GetTradeData() && bot->GetTradeData()->GetSpell() == spellId))
                {
                    ai->Whisper("Applying " + std::string(info->SpellName[0]) + "—hit Trade once it's ready!", trader->GetName());
                    return true;
                }
            }
        }
        else if (noMatsSpellId)
        {
            SpellEntry const* info = sSpellTemplate.LookupEntry<SpellEntry>(noMatsSpellId);
            std::string sname = (info && info->SpellName[0]) ? info->SpellName[0] : "that enchant";
            ai->Whisper("I know " + sname + " for that slot, but I'm short on enchanting mats right now—trade me the mats first if you have them!", trader->GetName());
            return false;
        }
    }

    return false;
}

bool PlayerServiceAction::IsValidServiceTradeAccept(Player* bot, Player* trader)
{
    if (!sPlayerbotAIConfig.playerServicesEnabled || !bot || !trader || !trader->isRealPlayer())
        return false;

    TradeData* botTrade = bot->GetTradeData();
    TradeData* plrTrade = trader->GetTradeData();
    if (!botTrade || !plrTrade)
        return false;

    // Never give away bot gold in an ungrouped stranger service trade.
    if (botTrade->GetMoney() > 0)
        return false;

    // Verify any items the bot is giving are strictly conjured consumables.
    bool botGivingItem = false;
    for (uint8 slot = 0; slot < TRADE_SLOT_TRADED_COUNT; ++slot)
    {
        if (Item* item = botTrade->GetItem(TradeSlots(slot)))
        {
            if (!item->IsConjuredConsumable())
                return false;
            botGivingItem = true;
        }
    }

    // Active trade-slot Enchant or Pick Lock service.
    if (botTrade->GetSpell() != 0 && plrTrade->GetItem(TRADE_SLOT_NONTRADED) != nullptr)
        return true;

    // Mage conjured food/water handoff.
    if (botGivingItem)
        return true;

    // Free tip or enchanting mats handed to a service bot (bot gives nothing).
    bool playerGivingSomething = (plrTrade->GetMoney() > 0);
    for (uint8 slot = 0; slot < TRADE_SLOT_TRADED_COUNT && !playerGivingSomething; ++slot)
    {
        if (plrTrade->GetItem(TradeSlots(slot)) != nullptr)
            playerGivingSomething = true;
    }
    return playerGivingSomething;
}

bool PlayerServiceAction::Execute(Event& event)
{
    if (!sPlayerbotAIConfig.playerServicesEnabled)
        return false;

    if (ai->RunActionInWorldThread(getName(), event))
        return true;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    if (!requester || requester == bot || !requester->isRealPlayer())
        return false;

    if (bot->GetTeam() != requester->GetTeam())
        return false;

    if (bot->InBattleGround() || bot->IsInCombat() || bot->IsDead() || bot->IsTaxiFlying())
    {
        ai->Whisper("Can't help right this second—I'm busy!", requester->GetName());
        return true;
    }

    std::string const cmd = ToLowerTrim(getName());
    std::string const param = ToLowerTrim(event.getParam());

    // Warlock Ritual of Summoning alias ('ritual' / 'ritual <name>')
    if (cmd == "ritual")
    {
        if (bot->getClass() != CLASS_WARLOCK || !bot->HasSpell(698))
        {
            ai->Whisper("I'm not a Warlock with Ritual of Summoning!", requester->GetName());
            return true;
        }
        std::string summonCmd = param.empty() ? "summon" : ("summon " + param);
        bool const castOk = ai->DoSpecificAction("cast", Event("player service", summonCmd, requester), true);
        if (castOk)
            sBotSocialMgr.RecordTrade(bot, requester, "summoning ritual");
        return castOk;
    }

    if (!bot->IsWithinDistInMap(requester, 45.0f))
    {
        ai->Whisper("Come a little closer and I'll hook you up!", requester->GetName());
        return true;
    }

    time_t const now = time(nullptr);
    uint64 const key = MakeServiceKey(bot->GetGUIDLow(), requester->GetGUIDLow());

    // Mage Water / Food
    if (cmd == "water" || cmd == "food")
    {
        bool const wantWater = (cmd == "water");
        if (bot->getClass() != CLASS_MAGE)
        {
            ai->Whisper("You'll want a Mage for conjured " + cmd + "!", requester->GetName());
            return true;
        }

        Item* existing = FindBestConjuredConsumable(bot, requester, wantWater);
        if (!existing || existing->GetCount() < 5)
        {
            uint32 conjureSpell = FindBestConjureSpell(bot, requester, wantWater);
            if (!conjureSpell)
            {
                ai->Whisper("Sorry, I don't know a conjure " + cmd + " rank for your level yet.", requester->GetName());
                return true;
            }
            if (bot->IsMoving())
                ai->StopMoving();
            ai->CastSpell(conjureSpell, bot);
        }

        PendingPlayerService svc;
        svc.botGuidLow = bot->GetGUIDLow();
        svc.playerGuidLow = requester->GetGUIDLow();
        svc.type = wantWater ? PendingServiceType::Water : PendingServiceType::Food;
        svc.expiresAt = now + 90;
        {
            std::lock_guard<std::mutex> lock(s_serviceMutex);
            s_pendingServices[key] = svc;
        }

        if (existing && bot->IsWithinDistInMap(requester, 10.0f) && !bot->GetTrader() && !requester->GetTrader())
        {
            WorldPacket pkt(CMSG_INITIATE_TRADE);
            pkt << requester->GetObjectGuid();
            bot->GetSession()->HandleInitiateTradeOpcode(pkt);
            ai->Whisper("Sure thing—accept trade and I'll drop the " + cmd + " right in!", requester->GetName());
        }
        else
        {
            ai->Whisper("Sure thing! Conjuring " + cmd + " now—open trade with me in a second.", requester->GetName());
        }
        return true;
    }

    // Mage City Portals
    if (cmd == "portal")
    {
        if (bot->getClass() != CLASS_MAGE)
        {
            ai->Whisper("You'll need a lvl 40+ Mage for city portals!", requester->GetName());
            return true;
        }

        uint32 portalSpellId = 0;
        std::string cityName;
        if (!ResolvePortalSpell(bot->GetTeam(), param, portalSpellId, cityName))
        {
            if (bot->GetTeam() == ALLIANCE)
                ai->Whisper("Which city? Whisper 'portal sw', 'portal if', or 'portal darn'.", requester->GetName());
            else
                ai->Whisper("Which city? Whisper 'portal org', 'portal uc', or 'portal tb'.", requester->GetName());
            return true;
        }

        if (!bot->HasSpell(portalSpellId))
        {
            ai->Whisper("Sorry, I haven't learned Portal: " + cityName + " yet!", requester->GetName());
            return true;
        }

        if (!ai->HasCheat(BotCheatMask::item) && !bot->HasItemCount(17032, 1))
        {
            ai->Whisper("Sorry, I'm out of Runes of Portals right now!", requester->GetName());
            return true;
        }

        // Already in the requester's group: cast immediately!
        if (bot->IsInGroup(requester))
        {
            if (bot->IsMoving())
                ai->StopMoving();
            if (ai->CastSpell(portalSpellId, bot))
                sBotSocialMgr.RecordTrade(bot, requester, "portal to " + cityName);
            ai->Whisper("Opening a portal to " + cityName + " right now!", requester->GetName());
            return true;
        }

        if (bot->GetGroup())
        {
            ai->Whisper("Sorry, I'm in a group right now!", requester->GetName());
            return true;
        }

        if (requester->GetGroup())
        {
            ai->Whisper("Invite me to your group and whisper 'portal " + param + "' again and I'll drop a " + cityName + " portal!", requester->GetName());
            return true;
        }

        PendingPlayerService svc;
        svc.botGuidLow = bot->GetGUIDLow();
        svc.playerGuidLow = requester->GetGUIDLow();
        svc.type = PendingServiceType::Portal;
        svc.spellId = portalSpellId;
        svc.cityName = cityName;
        svc.expiresAt = now + 75;
        svc.temporaryGroup = true;
        {
            std::lock_guard<std::mutex> lock(s_serviceMutex);
            s_pendingServices[key] = svc;
        }

        SendPortalGroupInvite(bot, requester);
        ai->Whisper("Sure! Accept the group invite and I'll open a " + cityName + " portal for you.", requester->GetName());
        return true;
    }

    // Enchanter trade service
    if (cmd == "enchant")
    {
        if (!bot->HasSkill(SKILL_ENCHANTING))
        {
            ai->Whisper("I'm not an Enchanter!", requester->GetName());
            return true;
        }

        PendingPlayerService svc;
        svc.botGuidLow = bot->GetGUIDLow();
        svc.playerGuidLow = requester->GetGUIDLow();
        svc.type = PendingServiceType::Enchant;
        svc.keyword = param;
        svc.expiresAt = now + 90;
        {
            std::lock_guard<std::mutex> lock(s_serviceMutex);
            s_pendingServices[key] = svc;
        }

        ai->Whisper("Sure! Open trade and drop your item in the 'Will not be traded' slot (Enchanting " +
                    std::to_string(bot->GetSkillValue(SKILL_ENCHANTING)) + ").", requester->GetName());
        return true;
    }

    // Rogue Lockpicking service
    if (cmd == "lockpick" || cmd == "unlock")
    {
        if (bot->getClass() != CLASS_ROGUE || !bot->HasSpell(1804))
        {
            ai->Whisper("You'll need a Rogue with Pick Lock for lockboxes!", requester->GetName());
            return true;
        }

        PendingPlayerService svc;
        svc.botGuidLow = bot->GetGUIDLow();
        svc.playerGuidLow = requester->GetGUIDLow();
        svc.type = PendingServiceType::Lockpick;
        svc.expiresAt = now + 90;
        {
            std::lock_guard<std::mutex> lock(s_serviceMutex);
            s_pendingServices[key] = svc;
        }

        ai->Whisper("Sure thing—open trade and put the lockbox in the 'Will not be traded' slot (Lockpicking " +
                    std::to_string(bot->GetSkillValue(SKILL_LOCKPICKING)) + ").", requester->GetName());
        return true;
    }

    return false;
}

void PlayerServiceAction::TickActiveServices()
{
    if (!sPlayerbotAIConfig.playerServicesEnabled)
        return;

    time_t const now = time(nullptr);

    // 1. Process pending whisper services (portal casts, delayed portal group leave, mage conjured handoff).
    std::vector<PendingPlayerService> snapshot;
    {
        std::lock_guard<std::mutex> lock(s_serviceMutex);
        for (auto it = s_pendingServices.begin(); it != s_pendingServices.end(); )
        {
            if (now > it->second.expiresAt && (!it->second.portalCastDone || now > it->second.leaveGroupAt + 5))
                it = s_pendingServices.erase(it);
            else
            {
                snapshot.push_back(it->second);
                ++it;
            }
        }
    }

    for (auto& svc : snapshot)
    {
        uint64 const key = MakeServiceKey(svc.botGuidLow, svc.playerGuidLow);
        Player* bot = sObjectMgr.GetPlayer(ObjectGuid(HIGHGUID_PLAYER, svc.botGuidLow));
        Player* plr = sObjectMgr.GetPlayer(ObjectGuid(HIGHGUID_PLAYER, svc.playerGuidLow));

        if (!bot || !bot->IsInWorld() || !bot->GetPlayerbotAI())
        {
            std::lock_guard<std::mutex> lock(s_serviceMutex);
            s_pendingServices.erase(key);
            continue;
        }

        PlayerbotAI* ai = bot->GetPlayerbotAI();

        if (svc.type == PendingServiceType::Portal)
        {
            if (!svc.portalCastDone)
            {
                if (plr && plr->IsInWorld() && bot->IsInGroup(plr) && !bot->IsInCombat() && !bot->IsNonMeleeSpellCasted(false))
                {
                    if (bot->IsMoving())
                        ai->StopMoving();
                    ai->CastSpell(svc.spellId, bot);
                    sBotSocialMgr.RecordTrade(bot, plr, "portal to " + svc.cityName);
                    ai->Whisper("Portal to " + svc.cityName + " coming right up!", plr->GetName());

                    std::lock_guard<std::mutex> lock(s_serviceMutex);
                    auto it = s_pendingServices.find(key);
                    if (it != s_pendingServices.end())
                    {
                        it->second.portalCastDone = true;
                        it->second.leaveGroupAt = now + 25;
                        it->second.expiresAt = now + 35;
                    }
                }
            }
            else if (svc.temporaryGroup)
            {
                bool const plrGone = !plr || !plr->IsInWorld() || plr->GetMapId() != bot->GetMapId();
                if ((plrGone || now >= svc.leaveGroupAt) && !bot->IsNonMeleeSpellCasted(false))
                {
                    if (Group* grp = bot->GetGroup())
                    {
                        if (grp->GetMembersCount() <= 2 && !ai->HasRealPlayerMaster())
                            grp->RemoveMember(bot->GetObjectGuid(), 0);
                    }
                    std::lock_guard<std::mutex> lock(s_serviceMutex);
                    s_pendingServices.erase(key);
                }
            }
        }
        else if ((svc.type == PendingServiceType::Water || svc.type == PendingServiceType::Food) &&
                 plr && plr->IsInWorld() && !bot->IsNonMeleeSpellCasted(false))
        {
            bool const wantWater = (svc.type == PendingServiceType::Water);
            if (bot->GetTrader() == plr && bot->GetTradeData())
            {
                bool alreadyOffered = false;
                for (uint8 slot = 0; slot < TRADE_SLOT_TRADED_COUNT; ++slot)
                {
                    if (bot->GetTradeData()->GetItem(TradeSlots(slot)) != nullptr)
                    {
                        alreadyOffered = true;
                        break;
                    }
                }
                if (!alreadyOffered)
                {
                    if (Item* item = FindBestConjuredConsumable(bot, plr, wantWater))
                        PutItemInTradeSlot(bot, item);
                }
            }
            else if (!svc.tradeAttempted && !bot->GetTrader() && !plr->GetTrader() && bot->IsWithinDistInMap(plr, 10.0f))
            {
                if (FindBestConjuredConsumable(bot, plr, wantWater))
                {
                    WorldPacket pkt(CMSG_INITIATE_TRADE);
                    pkt << plr->GetObjectGuid();
                    bot->GetSession()->HandleInitiateTradeOpcode(pkt);

                    std::lock_guard<std::mutex> lock(s_serviceMutex);
                    auto it = s_pendingServices.find(key);
                    if (it != s_pendingServices.end())
                        it->second.tradeAttempted = true;
                }
            }
        }
    }

    // 2. Scan online real players for active non-traded trade slots (Enchanter / Rogue lockpick)
    //    AND nearby Warlock Summoning Portals (GO 36727) in overworld or dungeons.
    for (auto const& [guidLow, plr] : sRandomPlayerbotMgr.GetPlayers())
    {
        if (!plr || !plr->IsInWorld())
            continue;

        // Auto-apply trade enchant / pick lock as soon as player drops item in TRADE_SLOT_NONTRADED
        if (Player* trader = plr->GetTrader())
        {
            if (trader->GetPlayerbotAI() && trader->GetTradeData() && trader->GetTradeData()->GetSpell() == 0 &&
                plr->GetTradeData() && plr->GetTradeData()->GetItem(TRADE_SLOT_NONTRADED) != nullptr)
            {
                TryFulfillTradeService(trader, plr);
            }
        }

        // Overworld + Dungeon Warlock Ritual of Summoning (GO 36727) helper clickers
        Group* grp = plr->GetGroup();
        if (!grp)
            continue;

        // Find any Summoning Portal (36727) near any party member on the player's map (or near the player)
        GameObject* portal = nullptr;
        for (GroupReference* ref = grp->GetFirstMember(); ref && !portal; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsInWorld() || !member->IsAlive() || member->getClass() != CLASS_WARLOCK)
                continue;
            if (!member->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
                continue;

            GameObjectList gos;
            SummoningPortalFinder check{ member, 15.0f };
            MaNGOS::GameObjectListSearcher<SummoningPortalFinder> searcher(gos, check);
            Cell::VisitAllObjects(member, searcher, 15.0f);
            if (!gos.empty())
                portal = gos.front();
        }

        if (!portal)
            continue;

        uint32 const required = std::max<uint32>(2u, portal->GetGOInfo()->summoningRitual.reqParticipants);
        uint32 channeling = 0;
        std::vector<Player*> helpers;
        for (GroupReference* ref = grp->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsInWorld() || !member->IsAlive() || member->IsInCombat() || member->GetMapId() != portal->GetMapId())
                continue;

            if (member->GetCurrentSpell(CURRENT_CHANNELED_SPELL) && member->IsWithinDistInMap(portal, 12.0f))
            {
                ++channeling;
                continue;
            }

            if (member->GetPlayerbotAI() && member->IsWithinDistInMap(portal, 30.0f))
                helpers.push_back(member);
        }

        if (channeling >= required || helpers.empty())
            continue;

        std::sort(helpers.begin(), helpers.end(), [portal](Player* a, Player* b)
        {
            return a->GetDistance(portal) < b->GetDistance(portal);
        });

        uint32 const needed = required - channeling;
        for (uint32 i = 0; i < needed && i < helpers.size(); ++i)
        {
            Player* helper = helpers[i];
            PlayerbotAI* hAi = helper->GetPlayerbotAI();
            if (!hAi)
                continue;

            auto cdIt = s_ritualClickCooldown.find(helper->GetGUIDLow());
            if (cdIt != s_ritualClickCooldown.end() && now < cdIt->second)
                continue;

            float const interactDist = portal->GetInteractionDistance();
            if (!portal->IsWithinDistInMap(helper, interactDist))
            {
                helper->GetMotionMaster()->MovePoint(0, portal->GetPositionX(), portal->GetPositionY(), portal->GetPositionZ());
                s_ritualClickCooldown[helper->GetGUIDLow()] = now + 2;
                continue;
            }

            if (helper->IsMoving())
                hAi->StopMoving();
            if (helper->IsMounted())
                hAi->Unmount();
            if (helper->IsShapeShifted())
                hAi->RemoveShapeshift();

            sServerFacade.SetFacingTo(helper, portal);
            std::unique_ptr<WorldPacket> packet(new WorldPacket(CMSG_GAMEOBJ_USE));
            *packet << portal->GetObjectGuid();
            helper->GetSession()->QueuePacket(std::move(packet));
            sBotSocialMgr.RecordTrade(helper, plr, "helped summoning portal");
            s_ritualClickCooldown[helper->GetGUIDLow()] = now + 5;
        }
    }
}

std::string PlayerServiceAction::BuildTradeServiceAd(Player* bot)
{
    if (!sPlayerbotAIConfig.playerServicesEnabled || !sPlayerbotAIConfig.llmReactiveChat)
        return "";

    if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsInCombat() || bot->GetGroup() || bot->InBattleGround())
        return "";

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai || ai->IsRealPlayer() || ai->HasRealPlayerMaster())
        return "";

    if (!WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL))
        return "";

    AreaTableEntry const* zone = ai->GetCurrentZone();
    std::string city = zone ? ai->GetLocalizedAreaName(zone) : "town";

    // Collect eligible service offerings for this bot
    std::vector<std::string> ads;

    if (bot->HasSkill(SKILL_ENCHANTING))
    {
        uint32 const skill = bot->GetSkillValue(SKILL_ENCHANTING);
        if (skill >= 50)
        {
            static char const* kEnchFormats[] = {
                "Enchanter LFW in %s (%u skill) — open trade or pst 'enchant'!",
                "LFW Enchanting (%u) in %s, drop item in non-trade slot or pst 'enchant'."
            };
            char buf[256];
            if (urand(0, 1) == 0)
                snprintf(buf, sizeof(buf), kEnchFormats[0], city.c_str(), skill);
            else
                snprintf(buf, sizeof(buf), kEnchFormats[1], skill, city.c_str());
            ads.emplace_back(buf);
        }
    }

    if (bot->getClass() == CLASS_MAGE)
    {
        std::vector<std::string> portals;
        if (bot->GetTeam() == ALLIANCE)
        {
            if (bot->HasSpell(10059)) portals.push_back("SW");
            if (bot->HasSpell(11416)) portals.push_back("IF");
            if (bot->HasSpell(11419)) portals.push_back("Darn");
        }
        else if (bot->GetTeam() == HORDE)
        {
            if (bot->HasSpell(11417)) portals.push_back("Org");
            if (bot->HasSpell(11418)) portals.push_back("UC");
            if (bot->HasSpell(11420)) portals.push_back("TB");
        }

        if (!portals.empty() && (ai->HasCheat(BotCheatMask::item) || bot->HasItemCount(17032, 1)))
        {
            std::string pList;
            for (size_t i = 0; i < portals.size(); ++i)
            {
                if (i > 0) pList += "/";
                pList += portals[i];
            }
            ads.push_back("Mage LFW in " + city + ": Portals (" + pList + ") & conjured water/food — pst 'portal <city>' or 'water'!");
        }
        else if (bot->HasSpell(5504) || bot->HasSpell(587))
        {
            ads.push_back("Mage in " + city + " handing out conjured water/food — pst 'water' or 'food'!");
        }
    }

    if (bot->getClass() == CLASS_ROGUE && bot->HasSpell(1804))
    {
        uint32 const lp = bot->GetSkillValue(SKILL_LOCKPICKING);
        if (lp >= 50)
        {
            ads.push_back("Rogue LFW in " + city + ": Lockpicking (" + std::to_string(lp) + ") — pst 'lockpick' to pop lockboxes!");
        }
    }

    if (ads.empty())
        return "";

    return ads[urand(0, ads.size() - 1)];
}

bool PlayerServiceAction::TrySendTradeServiceAd(Player* bot)
{
    std::string const ad = BuildTradeServiceAd(bot);
    if (ad.empty())
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai || ai->HasStrategy("silent", BotState::BOT_STATE_NON_COMBAT))
        return false;

    Team const team = bot->GetTeam();
    bool hasRealPlayerInCityOrTrade = false;
    for (auto const& [guidLow, plr] : sRandomPlayerbotMgr.GetPlayers())
    {
        if (!plr || !plr->IsInWorld() || plr->GetTeam() != team)
            continue;
        if (WorldPosition(plr).HasAreaFlag(AREA_FLAG_CAPITAL) || bot->IsWithinDistInMap(plr, 150.0f))
        {
            hasRealPlayerInCityOrTrade = true;
            break;
        }
    }
    if (!hasRealPlayerInCityOrTrade)
        return false;

    time_t const now = time(nullptr);
    uint32 const teamKey = static_cast<uint32>(team);
    uint32 const guidLow = bot->GetGUIDLow();

    {
        std::lock_guard<std::mutex> lock(s_serviceMutex);
        auto teamIt = s_lastTradeAdByTeam.find(teamKey);
        if (teamIt != s_lastTradeAdByTeam.end() && (now - teamIt->second) < 240)
            return false;

        auto botIt = s_lastTradeAdByBot.find(guidLow);
        if (botIt != s_lastTradeAdByBot.end() && (now - botIt->second) < 900)
            return false;

        if (s_lastTradeAdByBot.size() > 512)
        {
            for (auto it = s_lastTradeAdByBot.begin(); it != s_lastTradeAdByBot.end(); )
            {
                if (now - it->second > 1800)
                    it = s_lastTradeAdByBot.erase(it);
                else
                    ++it;
            }
        }
    }

    if (!ai->SayToTrade(ad))
        return false;

    std::lock_guard<std::mutex> lock(s_serviceMutex);
    s_lastTradeAdByTeam[teamKey] = now;
    s_lastTradeAdByBot[guidLow] = now;
    return true;
}

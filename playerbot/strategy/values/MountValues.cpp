#include "MountValues.h"
#include "playerbot/ChatHelper.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "BudgetValues.h"
#include "VendorValues.h"
#include "SharedValueContext.h"
#include "Spells/Spell.h"

using namespace ai;

bool MountValue::IsMountCast(Spell const* spell)
{
    return spell && spell->getState() == SPELL_STATE_CASTING && spell->GetCastedTime() > 0 &&
        IsMountSpell(spell->m_spellInfo->Id);
}

uint32 MountValue::GetSpeed(uint32 spellId, bool canFly)
{
#ifdef MANGOSBOT_ZERO
    if (canFly)
        return 0;
#endif

    const SpellEntry* const spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(spellId);

    if (!spellInfo)
        return 0;

    switch (spellInfo->Id) //Aura's hard coded in spell.cpp
    {
    case 783:  //travel form
    case 2645: //ghost wolf   
        if(!canFly)
        return 39;
        break;
    case 33943: //flight form
        if (canFly)
            return 59;
        break;
    case 40120: //swift flight form
        if (canFly)
            return 279;
        break;
    case 26656: //Black AQ mount
        if (!canFly)
            return 99;
    }

    bool isMount = false;
    for (int i = 0; i < 3; i++)
    {
        if (spellInfo->EffectApplyAuraName[i] == SPELL_AURA_MOUNTED)
        {
            isMount = true;
            break;
        }
    }

    if(!isMount)
        return 0;

#ifndef MANGOSBOT_ZERO
    //This part stops bots from mounting flying mounts when they can't fly. This should be tweaked if bots ever are able to normally ride flying mounts in the old-world.
    if (isMount && !canFly)
    {
        for (int i = 0; i < 3; i++)
        {
            if (spellInfo->EffectApplyAuraName[i] == SPELL_AURA_MOD_FLIGHT_SPEED_MOUNTED)
            {
                return 0;
            }
        }
    }
#endif

#ifdef MANGOSBOT_ZERO
    uint32 effect = SPELL_AURA_MOD_INCREASE_MOUNTED_SPEED;
#else
    uint32 effect = canFly ? SPELL_AURA_MOD_FLIGHT_SPEED_MOUNTED : SPELL_AURA_MOD_INCREASE_MOUNTED_SPEED; //If we can fly only look at flight speed. Normal mounts then don't get any speed.
#endif

    if (isMount)
    {
        for (int i = 0; i < 3; i++)
        {
            if (spellInfo->EffectApplyAuraName[i] == effect)
            {
                return spellInfo->EffectBasePoints[i];
            }
        }
    }

    return 0;
}

uint32 MountValue::GetMountSpell(uint32 itemId)
{
    const ItemPrototype* proto = sObjectMgr.GetItemPrototype(itemId);

    if (!proto)
        return 0;

    uint32 speed = 0;
    for (int j = 0; j < MAX_ITEM_PROTO_SPELLS; j++)
    {
        if (GetSpeed(proto->Spells[j].SpellId))
            return proto->Spells[j].SpellId;

        if (GetSpeed(proto->Spells[j].SpellId, true))
            return proto->Spells[j].SpellId;
    }

    return 0;
}

bool MountValue::IsValidLocation(Player* bot)
{
    if (GetSpeed(true)) //Flying mount
    {
        if (bot->GetMapId() != 530 && bot->GetMapId() != 571)
            return false;

#ifdef MANGOSBOT_ONE
        uint32 zone, area;
        bot->GetZoneAndAreaId(zone, area);
        uint32 v_map = GetVirtualMapForMapAndZone(bot->GetMapId(), zone);
        MapEntry const* mapEntry = sMapStore.LookupEntry(v_map);
        if (!mapEntry || mapEntry->addon < 1 || !mapEntry->IsContinent())
            return false;
#endif
#ifdef MANGOSBOT_TWO
        uint32 zone, area;
        bot->GetZoneAndAreaId(zone, area);
        if (!bot->CanStartFlyInArea(bot->GetMapId(), zone, area, false))
            return false;
#endif
    }

    const SpellEntry* const spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(spellId);

    bool isAQ40Mounted = false;

    switch (spellInfo->Id)
    {
    case 25863:    // spell used by ingame item for Black Qiraji mount (legendary reward)
    case 26655:    // spells also related to Black Qiraji mount but use/trigger unknown
    case 26656:
    case 31700:
        if (bot->GetMapId() == 531)
            isAQ40Mounted = true;
        break;
    case 25953:    // spells of the 4 regular AQ40 mounts
    case 26054:
    case 26055:
    case 26056:
        if (bot->GetMapId() == 531)
        {
            isAQ40Mounted = true;
            break;
        }
        else
            return false; //SPELL_FAILED_NOT_HERE;
    default:
        break;
    }

    // Ignore map check if spell have AreaId. AreaId already checked and this prevent special mount spells
    if (bot->GetTypeId() == TYPEID_PLAYER &&
        !isAQ40Mounted &&   // [-ZERO] && !m_spellInfo->AreaId)
        !bot->GetMap()->IsMountAllowed())
    {
        return false;  //SPELL_FAILED_NO_MOUNTS_ALLOWED;
    }

    if (bot->GetAreaId() == 35)
        return false; //SPELL_FAILED_NO_MOUNTS_ALLOWED;

    return true;
}

uint32 CurrentMountSpeedValue::Calculate()
{
    Unit* unit = ai->GetUnit(AI_VALUE(ObjectGuid, getQualifier()));

    if (!unit)
        return 0;

    uint32 mountSpeed = 0;

    for (uint32 auraType = SPELL_AURA_BIND_SIGHT; auraType < TOTAL_AURAS; auraType++)
    {
        Unit::AuraList const& auras = unit->GetAurasByType((AuraType)auraType);

        if (auras.empty())
            continue;

        for (Unit::AuraList::const_iterator i = auras.begin(); i != auras.end(); ++i)
        {
            Aura* aura = *i;
            if (!aura)
                continue;

            SpellEntry const* auraSpell = aura->GetSpellProto();

            uint32 auraSpeed = MountValue::GetSpeed(auraSpell->Id);

            if (auraSpeed < mountSpeed)
                continue;

            mountSpeed = auraSpeed;
        }
    }

    return mountSpeed;
}

std::vector<MountValue> FullMountListValue::Calculate()
{
    std::vector<MountValue> mounts;

    for (uint32 id = 0; id < sItemStorage.GetMaxEntry(); ++id)
    {
        ItemPrototype const* pProto = sItemStorage.LookupEntry<ItemPrototype>(id);
        if (!pProto)
            continue;

        if (!MountValue::GetMountSpell(pProto->ItemId))
            continue;

        mounts.push_back(MountValue(pProto));

        GAI_VALUE2(std::list<int32>, "item vendor list", pProto->ItemId);
    }

    for (uint32 id = 0; id < sSpellTemplate.GetMaxEntry(); ++id)
    {
        SpellEntry const* spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(id);
        if (!spellInfo)
            continue;

        if (!MountValue::IsMountSpell(spellInfo->Id))
            continue;

        mounts.push_back(MountValue(spellInfo->Id));
    }

    return mounts;
}

std::vector<MountValue> MountListValue::Calculate()
{
    std::vector<MountValue> mounts;

	for (auto& mount : AI_VALUE2(std::list<Item*>, "inventory items", "mount"))
		mounts.push_back(MountValue(mount));

    for (PlayerSpellMap::iterator itr = bot->GetSpellMap().begin(); itr != bot->GetSpellMap().end(); ++itr)
        if (itr->second.state != PLAYERSPELL_REMOVED && !itr->second.disabled && !IsPassiveSpell(itr->first))
            if(MountValue::IsMountSpell(itr->first))
                mounts.push_back(MountValue(itr->first));

    return mounts;
}

uint32 MaxMountSpeedValue::Calculate()
{
    bool canFly = !qualifier.empty();

    std::vector<MountValue> mounts = AI_VALUE(std::vector<MountValue>, "mount list");

    uint32 maxSpeed = 0;

    for (auto& mount : mounts)
        maxSpeed = std::max(maxSpeed, mount.GetSpeed(canFly));

    return maxSpeed;
}

std::string MountListValue::Format()
{
    std::ostringstream out; out << "{";
    for (auto& mount : this->Calculate())
    {
        std::string speed = std::to_string(mount.GetSpeed(false) + 1) + "%" + (mount.GetSpeed(true) ? ("/" + (std::to_string(mount.GetSpeed(true) + 1) + "%")) : "");

        SpellEntry const* spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(mount.GetSpellId());
        if (spellInfo && !spellInfo->SpellName[LOCALE_enUS])
            spellInfo = nullptr;

        out << (mount.IsItem() ? "(item)" : "(spell)") << (spellInfo ? chat->formatSpell(spellInfo) : std::string()) << "(" << speed << "),";
    }
    out << "}";
    return out.str();
}

uint32 MountSkillTypeValue::Calculate()
{
    // Classic 1.12.1 uses unified SKILL_RIDING (762) for Apprentice (75) and Journeyman (150) Riding.
    return SKILL_RIDING;
}

std::vector<int32> AvailableMountVendors::Calculate()
{
    std::vector<int32> mountVendors;
    std::vector<MountValue> mountList = GAI_VALUE(std::vector<MountValue>, "full mount list");

#ifdef MANGOSBOT_ZERO
    auto isRacialOrAllowedClassicMountVendor = [this](int32 vendorEntry, CreatureInfo const* cInfo) -> bool
    {
        if (!cInfo)
            return false;

        // Check racial home mount vendor match first (avoids cross-race Exalted rep lockouts and Rank-11 PvP mounts).
        switch (bot->getRace())
        {
            case RACE_HUMAN:    if (vendorEntry == 384 || vendorEntry == 1460) return true; break;
            case RACE_DWARF:    if (vendorEntry == 1261) return true; break;
            case RACE_NIGHTELF: if (vendorEntry == 4730) return true; break;
            case RACE_GNOME:    if (vendorEntry == 7955) return true; break;
            case RACE_ORC:      if (vendorEntry == 3362) return true; break;
            case RACE_UNDEAD:   if (vendorEntry == 4731) return true; break;
            case RACE_TAUREN:   if (vendorEntry == 3685) return true; break;
            case RACE_TROLL:    if (vendorEntry == 7952) return true; break;
            default: break;
        }

        // Cross-race standard mount vendors require Exalted with their home faction.
        switch (vendorEntry)
        {
            case 384: case 1460: return bot->GetReputationRank(72)  >= REP_EXALTED; // Stormwind
            case 1261:           return bot->GetReputationRank(47)  >= REP_EXALTED; // Ironforge
            case 4730:           return bot->GetReputationRank(69)  >= REP_EXALTED; // Darnassus
            case 7955:           return bot->GetReputationRank(54)  >= REP_EXALTED; // Gnomeregan Exiles
            case 3362:           return bot->GetReputationRank(76)  >= REP_EXALTED; // Orgrimmar
            case 4731:           return bot->GetReputationRank(68)  >= REP_EXALTED; // Undercity
            case 3685:           return bot->GetReputationRank(81)  >= REP_EXALTED; // Thunder Bluff
            case 7952:           return bot->GetReputationRank(530) >= REP_EXALTED; // Darkspear Trolls
            default:             return true; // PvP/special vendors filtered by CanBotBuyVendorItem below
        }
    };
#endif

    for (auto& mount : mountList)
    {
        if (!mount.IsItem())
            continue;

        ItemPrototype const* proto = mount.GetItemProto();
        if (!proto)
            continue;

        uint32 itemId = proto->ItemId;

        ItemUsage usage = AI_VALUE2_LAZY(ItemUsage, "item usage", itemId);

        if (usage != ItemUsage::ITEM_USAGE_EQUIP)
            continue;

        for (auto& vendor : GAI_VALUE2(std::list<int32>, "item vendor list", itemId))
        {
#ifdef MANGOSBOT_ZERO
            if (sPlayerbotAIConfig.livingEconomyOverhaul)
            {
                CreatureInfo const* cInfo = sObjectMgr.GetCreatureTemplate(vendor);
                if (!cInfo || !isRacialOrAllowedClassicMountVendor(vendor, cInfo))
                    continue;

                FactionTemplateEntry const* botFte = bot->GetFactionTemplateEntry();
                FactionTemplateEntry const* npcFte = sFactionTemplateStore.LookupEntry(cInfo->Faction);
                if (botFte && npcFte && botFte->IsHostileTo(*npcFte))
                    continue;

                VendorItem const* matchedItem = nullptr;
                auto findVendorItem = [itemId](VendorItemData const* list) -> VendorItem const*
                {
                    if (!list)
                        return nullptr;
                    for (VendorItem const* vi : list->m_items)
                        if (vi && vi->item == itemId)
                            return vi;
                    return nullptr;
                };
                matchedItem = findVendorItem(sObjectMgr.GetNpcVendorItemList(vendor));
                if (!matchedItem && cInfo->VendorTemplateId)
                    matchedItem = findVendorItem(sObjectMgr.GetNpcVendorTemplateItemList(cInfo->VendorTemplateId));

                if (!matchedItem || !VendorHasUsefulItemValue::CanBotBuyVendorItem(bot, cInfo, matchedItem, proto))
                    continue;
            }
#endif
            if (std::find(mountVendors.begin(), mountVendors.end(), vendor) == mountVendors.end())
                mountVendors.push_back(vendor);
        }
    }

    return mountVendors;
}

bool CanTrainMountValue::Calculate()
{
    if (AI_VALUE2(uint32, "train cost", TRAINER_TYPE_MOUNTS) == 0)
        return false;

    if (AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::mount) == 0)
        return false;

    if (!AI_VALUE2(bool, "has all money for", (uint32)NeedMoneyFor::mount))
        return false;

    return true;
}

bool CanBuyMountValue::Calculate()
{
#ifdef MANGOSBOT_ZERO
    uint8 minRidingLevel = 40;
#endif
#ifdef MANGOSBOT_ONE
    uint8 minRidingLevel = 30;
#endif
#ifdef MANGOSBOT_TWO
    uint8 minRidingLevel = 20;
#endif
    if (bot->GetLevel() < minRidingLevel)
        return false;

    if (!AI_VALUE(bool, "can buy"))
        return false;

    if (AI_VALUE2(uint32, "train cost", TRAINER_TYPE_MOUNTS) > 0)
        return false;

    if (AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::mount) == 0)
        return false;

    if (!AI_VALUE2(bool, "has all money for", (uint32)NeedMoneyFor::mount))
        return false;

    return true;
}
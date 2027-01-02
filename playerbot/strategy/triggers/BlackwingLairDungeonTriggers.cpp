#include "playerbot/playerbot.h"
#include "BlackwingLairDungeonTriggers.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Groups/Group.h"
#include "Spells/Spell.h"

using namespace ai;

namespace
{
    Creature* FindBossInRange(Player* bot, uint32 entry, float range)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;
        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, range);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        for (Unit* u : units)
        {
            if (u && u->IsAlive())
                return static_cast<Creature*>(u);
        }
        return nullptr;
    }

    bool IsInBwlSuppressionRoom(Player* bot)
    {
        if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
            return false;

        Map* map = bot->GetMap();
        InstanceData* inst = map ? map->GetInstanceData() : nullptr;
        if (!inst)
            return false;
        uint32 const lashlayerState = inst->GetData(2 /*TYPE_LASHLAYER*/);
        if (lashlayerState == 3 /*DONE*/ || lashlayerState == 1 /*IN_PROGRESS*/)
            return false;

        // Exclude Broodlord Lashlayer (12017)'s tanking/arena platform corner and when Broodlord is in combat nearby.
        if (bot->IsWithinDist3d(-7565.0f, -1042.0f, 450.5f, 22.0f))
            return false;
        if (Creature* broodlord = FindBossInRange(bot, 12017, 65.0f))
        {
            if (broodlord->IsInCombat())
                return false;
        }

        return bot->GetPositionZ() >= 434.0f && bot->GetPositionZ() <= 454.0f &&
               bot->GetPositionX() <= -7555.0f &&
               bot->GetPositionY() >= -1140.0f && bot->GetPositionY() <= -945.0f;
    }

    bool HasSpawnedEggNearby(Player* bot, float range)
    {
        if (!bot || !bot->IsInWorld())
            return false;
        std::list<GameObject*> gos;
        std::set<uint32> entries = { 177807 /*Black Dragon Egg*/ };
        MaNGOS::AllGameObjectEntriesListInObjectRangeCheck g_check(*bot, entries, range);
        MaNGOS::GameObjectListSearcher<MaNGOS::AllGameObjectEntriesListInObjectRangeCheck> searcher(gos, g_check);
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        for (GameObject* go : gos)
        {
            if (go && go->IsSpawned() && go->GetLootState() == GO_READY)
                return true;
        }
        return false;
    }
}

bool BwlSuppressionRoomEnterTrigger::IsActive()
{
    if (!ai || ai->HasStrategy("suppression room", BotState::BOT_STATE_NON_COMBAT))
        return false;
    return IsInBwlSuppressionRoom(bot);
}

bool BwlSuppressionRoomLeaveTrigger::IsActive()
{
    if (!ai || (!ai->HasStrategy("suppression room", BotState::BOT_STATE_NON_COMBAT) &&
               !ai->HasStrategy("suppression room", BotState::BOT_STATE_COMBAT)))
        return false;
    return !IsInBwlSuppressionRoom(bot);
}

bool BwlTaskmasterHealingCircleTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;

    std::list<Unit*> list;
    MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, 12458, 35.0f);
    MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(list, u_check);
    Cell::VisitAllObjects(bot, searcher, 35.0f, ai::IsInParallelBotSense());
    for (Unit* u : list)
    {
        if (!u || !u->IsAlive())
            continue;
        Spell* sp = u->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!sp)
            sp = u->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
        if (sp && sp->m_spellInfo && sp->m_spellInfo->Id == 22458)
            return true;
    }
    return false;
}

bool BwlStartNefarianTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (ai->HasStrategy("nefarian", BotState::BOT_STATE_COMBAT))
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    const std::list<ObjectGuid> attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (const ObjectGuid& guid : attackers)
    {
        Unit* u = ai->GetUnit(guid);
        if (u && (u->GetEntry() == 10162 || u->GetEntry() == 11583 ||
                  (u->GetEntry() >= 14261 && u->GetEntry() <= 14265) || u->GetEntry() == 14302))
            return true;
    }
    return false;
}

bool BwlEndNefarianTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !ai->HasStrategy("nefarian", BotState::BOT_STATE_COMBAT))
        return false;
    if (ai->IsStateActive(BotState::BOT_STATE_COMBAT))
        return false;

    if (bot && bot->IsInWorld() && bot->GetMapId() == 469)
    {
        if (InstanceData* inst = bot->GetMap()->GetInstanceData())
        {
            if (inst->GetData(7 /*TYPE_NEFARIAN*/) == 1 /*IN_PROGRESS*/)
                return false;
        }
    }
    return true;
}

bool BwlOnyxiaCloakTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;

    Item* back = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_BACK);
    if (back && back->GetProto()->ItemId == 15138)
        return false;

    return bot->HasItemCount(15138, 1);
}

bool BwlRazorgoreControlOrbTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (!bot->IsAlive() || bot->GetCharm() || bot->HasAura(23958 /*Mind Exhaustion*/))
        return false;
    if (PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot))
        return false;

    Creature* razorgore = FindBossInRange(bot, 12435, 120.0f);
    if (!razorgore || !razorgore->IsInCombat())
        return false;
    if (!HasSpawnedEggNearby(bot, 120.0f))
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return true;

    Player* chosen = nullptr;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->getSource();
        if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
            continue;

        if (member->GetCharm())
            return false;
        if (Spell* chan = member->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
        {
            if (chan->m_spellInfo && chan->m_spellInfo->Id == 19832)
                return false;
        }

        if (PlayerbotAI::IsTank(member) || PlayerbotAI::IsHeal(member) || member->HasAura(23958))
            continue;

        if (!chosen || member->GetObjectGuid() < chosen->GetObjectGuid())
            chosen = member;
    }

    // Honor sticky Orb controller claim on SquadBlackboard (read-only Stage A check).
    static constexpr uint32 kBwlRazorgoreOrbTaskTag = 0x3001u;
    if (SquadBlackboard* squad = ai->GetSquadBlackboard())
    {
        ObjectGuid const stickyCtrl = squad->GetStickyTaskAssignee(kBwlRazorgoreOrbTaskTag, 1u);
        if (stickyCtrl)
        {
            Player* holder = sObjectMgr.GetPlayer(stickyCtrl);
            if (holder && holder->IsInWorld() && holder->GetMap() == bot->GetMap() && sServerFacade.IsAlive(holder) &&
                !PlayerbotAI::IsTank(holder) && !PlayerbotAI::IsHeal(holder) && !holder->HasAura(23958))
                return stickyCtrl == bot->GetObjectGuid();
        }
    }

    return chosen == bot;
}

bool BwlRazorgoreDriveCharmTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    Unit* charm = bot->GetCharm();
    return charm && charm->IsAlive() && charm->GetEntry() == 12435;
}

bool BwlRazorgoreAddTargetTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (bot->GetCharm())
        return false;
    if (!HasSpawnedEggNearby(bot, 120.0f))
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* curTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (curTarget && curTarget->IsAlive())
    {
        uint32 const e = curTarget->GetEntry();
        if (e == 12557 || e == 12420 || e == 12416 || e == 12422)
            return false;
    }

    for (uint32 addEntry : { 12557u, 12420u, 12416u, 12422u })
    {
        if (FindBossInRange(bot, addEntry, 90.0f))
            return true;
    }
    return false;
}

bool BwlRazorgoreConflagSwapTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (!PlayerbotAI::IsTank(bot) || bot->HasAura(23023 /*Conflagration*/))
        return false;
    if (HasSpawnedEggNearby(bot, 120.0f))
        return false;

    Creature* razorgore = FindBossInRange(bot, 12435, 60.0f);
    if (!razorgore)
        return false;
    Unit* victim = razorgore->GetVictim();
    return victim && victim != bot && victim->HasAura(23023);
}

bool BwlVaelFlankTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (bot->HasAura(23620) || bot->HasAura(18173))
        return false;

    Creature* vael = FindBossInRange(bot, 13020, 45.0f);
    if (!vael || !vael->IsInCombat())
        return false;
    if (vael->GetVictim() == bot)
        return false;

    if (!PlayerbotAI::IsTank(bot) && (ai->IsRanged(bot) || ai->IsHeal(bot)))
        return false;

    if (!bot->IsWithinDistInMap(vael, 15.0f))
        return false;

    return vael->HasInArc(bot, M_PI_F / 4.0f) || !vael->HasInArc(bot, 3.0f * M_PI_F / 4.0f);
}

bool BwlVaelBurningAdrenalineTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (!bot->HasAura(23620) && !bot->HasAura(18173))
        return false;

    Creature* vael = FindBossInRange(bot, 13020, 60.0f);
    if (vael && vael->IsWithinDistInMap(bot, 18.0f))
        return true;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (member && member != bot && member->IsInWorld() && member->GetMap() == bot->GetMap() && sServerFacade.IsAlive(member))
            {
                if (bot->GetDistance(member) < 18.0f)
                    return true;
            }
        }
    }
    return false;
}

bool BwlVaelOtTauntTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (!PlayerbotAI::IsTank(bot) || bot->HasAura(18173) || bot->HasAura(23620))
        return false;

    Creature* vael = FindBossInRange(bot, 13020, 60.0f);
    if (!vael)
        return false;
    Unit* victim = vael->GetVictim();
    return victim && victim != bot && (victim->HasAura(18173) || victim->HasAura(23620));
}

bool BwlBroodlordWallTankTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (!PlayerbotAI::IsTank(bot))
        return false;

    Creature* broodlord = FindBossInRange(bot, 12017, 60.0f);
    if (!broodlord || broodlord->GetVictim() != bot)
        return false;

    return bot->GetPositionZ() < 449.0f || !bot->IsWithinDist3d(-7565.0f, -1042.0f, 450.5f, 18.0f);
}

bool BwlBroodlordBlastWaveRangeTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (PlayerbotAI::IsTank(bot) || (!ai->IsRanged(bot) && !ai->IsHeal(bot)))
        return false;

    Creature* broodlord = FindBossInRange(bot, 12017, 25.0f);
    return broodlord && bot->IsWithinDistInMap(broodlord, 16.0f);
}

bool BwlBroodlordMsHealTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (!ai->IsHeal(bot))
        return false;

    Creature* broodlord = FindBossInRange(bot, 12017, 60.0f);
    if (!broodlord)
        return false;
    Unit* victim = broodlord->GetVictim();
    return victim && victim->IsAlive() && victim->HasAura(24573 /*Mortal Strike*/);
}

bool BwlFiremawOtTauntTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (!PlayerbotAI::IsTank(bot) || bot->HasAura(23341))
    {
        return false;
    }

    Creature* firemaw = FindBossInRange(bot, 11983, 60.0f);
    if (!firemaw || firemaw->GetVictim() == bot)
        return false;

    Spell* sp = firemaw->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (sp && sp->m_spellInfo && sp->m_spellInfo->Id == 23339 /*Wing Buffet*/)
        return true;

    Unit* victim = firemaw->GetVictim();
    if (victim)
    {
        if (Aura* a = victim->GetAura(23341, EFFECT_INDEX_0))
        {
            if (a->GetStackAmount() >= 6)
            {
                Aura* myA = bot->GetAura(23341, EFFECT_INDEX_0);
                if (!myA || myA->GetStackAmount() < 4)
                    return true;
            }
        }
    }
    return false;
}

bool BwlFiremawLosDropTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;

    Creature* firemaw = FindBossInRange(bot, 11983, 80.0f);
    if (!firemaw)
        return false;

    Aura* buffet = bot->GetAura(23341 /*Flame Buffet*/, EFFECT_INDEX_0);
    if (!buffet || buffet->GetStackAmount() < 6)
        return false;

    // Active MT stays until OT takes threat (or >= 9 stacks emergency)
    if (firemaw->GetVictim() == bot && buffet->GetStackAmount() < 9)
        return false;

    // Alternating healer pairs keep at least one active MT healer in range when stacks < 8
    if (ai->IsHeal(bot) && buffet->GetStackAmount() < 8)
    {
        if (Group* group = bot->GetGroup())
        {
            bool otherHealerAvailable = false;
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || member == bot || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                    continue;
                if (!PlayerbotAI::IsHeal(member))
                    continue;
                Aura* mBuffet = member->GetAura(23341, EFFECT_INDEX_0);
                if (!mBuffet || mBuffet->GetStackAmount() < 6)
                {
                    otherHealerAvailable = true;
                    break;
                }
            }
            if (!otherHealerAvailable)
                return false;
        }
    }

    return firemaw->IsWithinLOSInMap(bot);
}

bool BwlEbonrocSwapTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (!PlayerbotAI::IsTank(bot) || bot->HasAura(23340 /*Shadow of Ebonroc*/))
        return false;

    Creature* ebonroc = FindBossInRange(bot, 14601, 60.0f);
    if (!ebonroc || ebonroc->GetVictim() == bot)
        return false;

    Unit* victim = ebonroc->GetVictim();
    return victim && victim->HasAura(23340);
}

bool BwlFlamegorTranqTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (bot->getClass() != CLASS_HUNTER || !bot->HasSpell(19801) || !sServerFacade.IsSpellReady(bot, 19801))
        return false;

    Creature* flamegor = FindBossInRange(bot, 11981, 45.0f);
    return flamegor && flamegor->HasAura(23342 /*Frenzy*/);
}

bool BwlChromaggusCleanseTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;

    uint8 const cls = bot->getClass();
    if (cls != CLASS_PRIEST && cls != CLASS_PALADIN && cls != CLASS_MAGE && cls != CLASS_DRUID && cls != CLASS_SHAMAN)
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->getSource();
        if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
            continue;
        if (bot->GetDistance(member) > 35.0f)
            continue;

        if ((cls == CLASS_PRIEST || cls == CLASS_PALADIN) && (member->HasAura(23153) || member->HasAura(23155)))
            return true;
        if ((cls == CLASS_MAGE || cls == CLASS_DRUID) && member->HasAura(23154))
            return true;
        if ((cls == CLASS_PALADIN || cls == CLASS_DRUID || cls == CLASS_SHAMAN) && member->HasAura(23169))
            return true;
        if (cls == CLASS_SHAMAN && member->HasAura(23155))
            return true;
    }
    return false;
}

bool BwlChromaggusSandTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (!bot->HasAura(23170 /*Brood Affliction: Bronze*/))
        return false;

    return bot->HasItemCount(19183 /*Hourglass Sand*/, 1);
}

bool BwlChromaggusBreathLosTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;

    Creature* chromaggus = FindBossInRange(bot, 14020, 80.0f);
    if (!chromaggus || chromaggus->GetVictim() == bot)
        return false;

    Spell* sp = chromaggus->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!sp || !sp->m_spellInfo)
        return false;

    uint32 const id = sp->m_spellInfo->Id;
    bool const isBreath = (id == 23187 || id == 23189 || id == 23308 || id == 23310 ||
                           id == 23312 || id == 23313 || id == 23315 || id == 23316);
    return isBreath && chromaggus->IsWithinLOSInMap(bot);
}

bool BwlChromaggusTranqTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (bot->getClass() != CLASS_HUNTER || !bot->HasSpell(19801) || !sServerFacade.IsSpellReady(bot, 19801))
        return false;

    Creature* chromaggus = FindBossInRange(bot, 14020, 45.0f);
    return chromaggus && chromaggus->HasAura(23128 /*Frenzy*/);
}

bool BwlNefarianP1Trigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;

    Creature* nefarius = FindBossInRange(bot, 10162, 120.0f);
    if (!nefarius || !nefarius->HasAura(22663 /*Nefarius' Barrier*/))
        return false;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if ((member->HasAura(22667 /*Shadow Command*/) || member->HasCharmer()) && bot->GetDistance(member) <= 45.0f)
                return true;
        }
    }

    for (uint32 drakEntry : { 14261u, 14262u, 14263u, 14264u, 14265u, 14302u })
    {
        if (FindBossInRange(bot, drakEntry, 100.0f))
            return true;
    }
    return false;
}

bool BwlNefarianFearCounterTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;

    Creature* nef = FindBossInRange(bot, 11583, 60.0f);
    if (!nef)
        return false;

    if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(6346) && sServerFacade.IsSpellReady(bot, 6346))
    {
        if (Unit* tank = nef->GetVictim())
        {
            if (!tank->HasAura(6346))
                return true;
        }
    }
    if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(8143) && sServerFacade.IsSpellReady(bot, 8143))
        return true;
    if (bot->getClass() == CLASS_WARRIOR && bot->HasSpell(18499) && sServerFacade.IsSpellReady(bot, 18499))
    {
        Spell* sp = nef->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if ((sp && sp->m_spellInfo && sp->m_spellInfo->Id == 22686) || sServerFacade.IsFeared(bot))
            return true;
    }
    return false;
}

bool BwlNefarianDecurseTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;
    if (bot->getClass() != CLASS_MAGE && bot->getClass() != CLASS_DRUID)
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->getSource();
        if (member && member->IsInWorld() && member->GetMap() == bot->GetMap() && sServerFacade.IsAlive(member) &&
            bot->GetDistance(member) <= 35.0f && member->HasAura(22687 /*Veil of Shadow*/))
            return true;
    }
    return false;
}

bool BwlNefarianClassCallTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;

    // Corrupted Shaman totems
    for (uint32 totemEntry : { 14662u, 14663u, 14664u, 14666u, 14667u })
    {
        if (FindBossInRange(bot, totemEntry, 60.0f))
            return true;
    }

    // Corrupted Infernals (Warlock call)
    if (FindBossInRange(bot, 14668, 60.0f))
        return true;

    // Hunter call (23436): unequip bow if still equipped
    if (bot->getClass() == CLASS_HUNTER && bot->HasAura(23436) && bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED))
        return true;

    // Mage call (23603) dispel on party
    if (bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_PALADIN)
    {
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (member && member->IsInWorld() && member->GetMap() == bot->GetMap() && member->HasAura(23603))
                    return true;
            }
        }
    }

    // Druid call (23398) OT pick up if MT Druid is forced cat
    if (PlayerbotAI::IsTank(bot) && !bot->HasAura(23398))
    {
        if (Creature* nef = FindBossInRange(bot, 11583, 60.0f))
        {
            Unit* victim = nef->GetVictim();
            if (victim && victim != bot && victim->HasAura(23398))
                return true;

            // Rogue call (23414): boss turned away if tanking and a rogue has 23414
            if (victim == bot)
            {
                if (Group* group = bot->GetGroup())
                {
                    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                    {
                        Player* member = ref->getSource();
                        if (member && member->HasAura(23414))
                            return true;
                    }
                }
            }
        }
    }

    // Warrior Class Call (23397): prioritize extra/emergency heals on active Warrior MT stuck in Berserker Stance
    if (ai->IsHeal(bot))
    {
        if (Creature* nef = FindBossInRange(bot, 11583, 60.0f))
        {
            Unit* victim = nef->GetVictim();
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->getSource();
                    if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                        continue;
                    if (member->getClass() == CLASS_WARRIOR && (PlayerbotAI::IsTank(member) || victim == member) &&
                        member->HasAura(23397) && member->GetHealthPercent() < 95.0f && bot->GetDistance(member) <= 40.0f)
                        return true;
                }
            }
        }
    }

    return false;
}

bool BwlNefarianConstructTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
        return false;

    return FindBossInRange(bot, 14605 /*Bone Construct*/, 60.0f) != nullptr;
}

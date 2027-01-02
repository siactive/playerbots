#include "playerbot/playerbot.h"
#include "TempleOfAhnqirajDungeonActions.h"
#include "playerbot/strategy/generic/TempleOfAhnqirajDungeonStrategies.h"
#include "playerbot/strategy/actions/EquipAction.h"
#include "playerbot/strategy/values/HazardsValue.h"
#include "playerbot/strategy/values/PositionValue.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "playerbot/ServerFacade.h"
#include "Entities/GossipDef.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "Maps/MapManager.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace ai;
using namespace ai::TempleOfAhnqiraj;

namespace
{
    void FaceAQ40Target(Player* bot, Unit* target)
    {
        if (!bot || !target || target == bot)
            return;
        if (!sServerFacade.IsInFront(bot, target, sPlayerbotAIConfig.sightDistance, CAST_ANGLE_IN_FRONT))
            sServerFacade.SetFacingTo(bot, target);
    }

    void SwitchAQ40Target(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target)
            return;
        ObjectGuid const guid = target->GetObjectGuid();
        if (ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get() != guid)
        {
            bot->SetSelectionGuid(guid);
            ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Set(guid);
            ai->GetAiObjectContext()->GetValue<ObjectGuid>("attack target")->Set(guid);
        }
    }

    std::list<Creature*> FindAliveAQ40Creatures(Player* bot, uint32 entry, float maxRange)
    {
        std::list<Creature*> result;
        if (!bot || !bot->IsInWorld() || bot->GetMapId() != MAP_TEMPLE_OF_AHNQIRAJ)
            return result;

        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, maxRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());

        for (Unit* u : units)
        {
            Creature* c = dynamic_cast<Creature*>(u);
            if (c && c->IsInWorld() && sServerFacade.IsAlive(c))
                result.push_back(c);
        }
        return result;
    }

    bool TryCastFirstReadySpell(PlayerbotAI* ai, Player* bot, Unit* target, std::initializer_list<uint32> spellIds, uint32& outDuration)
    {
        for (uint32 id : spellIds)
        {
            if (bot->HasSpell(id) && bot->IsSpellReady(id) && ai->CanCastSpell(id, target, 0))
            {
                if (ai->CastSpell(id, target, nullptr, false, &outDuration))
                    return true;
            }
        }
        return false;
    }

    bool TryInterruptUnit(PlayerbotAI* ai, Player* bot, Unit* target, uint32& outDuration)
    {
        if (!ai || !bot || !target)
            return false;

        FaceAQ40Target(bot, target);
        switch (bot->getClass())
        {
            case CLASS_ROGUE:   return TryCastFirstReadySpell(ai, bot, target, { 1766, 1767, 1768, 1769 }, outDuration);
            case CLASS_WARRIOR: return TryCastFirstReadySpell(ai, bot, target, { 6552, 6554, 72, 1671, 1672 }, outDuration);
            case CLASS_MAGE:    return TryCastFirstReadySpell(ai, bot, target, { 2139 }, outDuration);
            case CLASS_SHAMAN:  return TryCastFirstReadySpell(ai, bot, target, { 8042, 8044, 8045, 8046, 10412, 10413, 10414 }, outDuration);
            case CLASS_PALADIN: return TryCastFirstReadySpell(ai, bot, target, { 10308, 5589, 5588, 853 }, outDuration);
            case CLASS_PRIEST:  return TryCastFirstReadySpell(ai, bot, target, { 15487 }, outDuration);
            case CLASS_DRUID:   return TryCastFirstReadySpell(ai, bot, target, { 16979, 8983, 6798, 5211 }, outDuration);
            default:            return false;
        }
    }

    bool TryStunUnit(PlayerbotAI* ai, Player* bot, Unit* target, uint32& outDuration)
    {
        if (!ai || !bot || !target)
            return false;

        FaceAQ40Target(bot, target);
        switch (bot->getClass())
        {
            case CLASS_ROGUE:   return TryCastFirstReadySpell(ai, bot, target, { 8643, 408, 1833 }, outDuration);
            case CLASS_PALADIN: return TryCastFirstReadySpell(ai, bot, target, { 10308, 5589, 5588, 853 }, outDuration);
            case CLASS_WARRIOR: return TryCastFirstReadySpell(ai, bot, target, { 12809, 20252 }, outDuration);
            case CLASS_DRUID:   return TryCastFirstReadySpell(ai, bot, target, { 8983, 6798, 5211, 9827, 9823, 9005 }, outDuration);
            default:            return false;
        }
    }

    bool TryAQ40TankTaunt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target || target->GetVictim() == bot)
            return false;

        FaceAQ40Target(bot, target);
        switch (bot->getClass())
        {
            case CLASS_WARRIOR:
            {
                if (bot->GetShapeshiftForm() != FORM_DEFENSIVESTANCE && bot->HasSpell(71) && ai->CanCastSpell(71, bot, 0))
                    ai->CastSpell(71, bot);
                if (ai->CanCastSpell(355, target, 0) && ai->CastSpell(355, target))
                    return true;
                if (ai->CanCastSpell(694, target, 0) && ai->CastSpell(694, target))
                    return true;
                if (bot->IsWithinDistInMap(target, 10.0f) && ai->CanCastSpell(1161, bot, 0) && ai->CastSpell(1161, bot))
                    return true;
                break;
            }
            case CLASS_DRUID:
            {
                if (bot->GetShapeshiftForm() != FORM_DIREBEAR && bot->GetShapeshiftForm() != FORM_BEAR)
                {
                    if (bot->HasSpell(9634)) ai->CastSpell(9634, bot);
                    else if (bot->HasSpell(5487)) ai->CastSpell(5487, bot);
                }
                if (ai->CanCastSpell(6795, target, 0) && ai->CastSpell(6795, target))
                    return true;
                if (bot->IsWithinDistInMap(target, 10.0f) && ai->CanCastSpell(5209, bot, 0) && ai->CastSpell(5209, bot))
                    return true;
                break;
            }
            case CLASS_PALADIN:
            {
                if (!bot->HasAura(25780) && ai->CanCastSpell(25780, bot, 0))
                    ai->CastSpell(25780, bot);
                if (ai->CanCastSpell(20271, target, 0) && ai->CastSpell(20271, target))
                    return true;
                if (ai->CanCastSpell(853, target, 0) && ai->CastSpell(853, target))
                    return true;
                break;
            }
            default:
                break;
        }
        return false;
    }

    bool IsPointNearAQ40Hazards(WorldPosition const& point, std::list<HazardPosition> const& hazards)
    {
        for (HazardPosition const& hazard : hazards)
        {
            if (point.distance(hazard.first) < hazard.second)
                return true;
        }
        return false;
    }
}

// --- Dungeon-wide Actions ---
bool AQ40AndorgosShortcutAction::Execute(Event& event)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != MAP_TEMPLE_OF_AHNQIRAJ ||
        !bot->IsAlive() || bot->IsInCombat())
        return false;

    InstanceData* inst = bot->GetMap() ? bot->GetMap()->GetInstanceData() : nullptr;
    if (!inst)
        return false;

    bool const twinsOpen = inst->GetData(TYPE_HUHURAN) == AQ40_ENC_DONE && inst->GetData(TYPE_TWINS) != AQ40_ENC_DONE;
    bool const cthunOpen = inst->GetData(TYPE_TWINS) == AQ40_ENC_DONE && inst->GetData(TYPE_CTHUN) != AQ40_ENC_DONE;
    if (!twinsOpen && !cthunOpen)
        return false;

    Creature* andorgos = FindNearestAliveAQ40Creature(bot, NPC_ANDORGOS, 45.0f);
    if (!andorgos || sServerFacade.IsHostileTo(bot, andorgos) || !andorgos->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP))
        return false;

    if (!bot->IsWithinDistInMap(andorgos, INTERACTION_DISTANCE))
    {
        if (!ai->CanMove())
            return false;
        if (!MoveNear(andorgos, std::max(2.0f, INTERACTION_DISTANCE - 1.5f)))
            return MoveTo(andorgos->GetMapId(), andorgos->GetPositionX(), andorgos->GetPositionY(), andorgos->GetPositionZ());
        return true;
    }

    sServerFacade.SetFacingTo(bot, andorgos);
    ObjectGuid const guid = andorgos->GetObjectGuid();

    WorldPacket pHello(CMSG_GOSSIP_HELLO);
    pHello << guid;
    bot->GetSession()->HandleGossipHelloOpcode(pHello);

    if (!bot->GetPlayerMenu() || bot->GetPlayerMenu()->GetGossipMenu().MenuItemCount() == 0)
        return false;

    GossipMenu& menu = bot->GetPlayerMenu()->GetGossipMenu();
    uint32 const count = menu.MenuItemCount();
    uint32 chosenIndex = count - 1;
    uint32 const desiredScriptId = cthunOpen ? 66442u : 66441u;

    for (uint32 i = 0; i < count; ++i)
    {
        if (GossipMenuItemData const* data = menu.GetItemData(i))
        {
            if (data->m_gAction_script == desiredScriptId)
            {
                chosenIndex = i;
                break;
            }
        }
    }

    WorldPacket pSelect(CMSG_GOSSIP_SELECT_OPTION);
    pSelect << guid;
    pSelect << chosenIndex;
    pSelect << std::string();
    bot->GetSession()->HandleGossipSelectOptionOpcode(pSelect);
    bot->GetPlayerMenu()->ClearMenus();

    SetDuration(1500);
    return true;
}

bool AQ40WalkIntoOuroSpawnerAction::Execute(Event& event)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != MAP_TEMPLE_OF_AHNQIRAJ ||
        !bot->IsAlive() || bot->IsInCombat() || !ai->CanMove())
        return false;

    Creature* spawner = FindNearestAliveAQ40Creature(bot, NPC_OURO_SPAWNER, 55.0f);
    if (!spawner)
        return false;

    if (MoveTo(spawner->GetMapId(), spawner->GetPositionX(), spawner->GetPositionY(), spawner->GetPositionZ()))
    {
        SetDuration(1000);
        return true;
    }
    return false;
}

bool AQ40SentinelFocusAction::Execute(Event& event)
{
    std::list<Creature*> sentinels = FindAliveAQ40Creatures(bot, NPC_ANUBISATH_SENTINEL, 60.0f);
    Creature* best = nullptr;
    for (Creature* s : sentinels)
    {
        if (!s->IsInCombat())
            continue;
        if (!best)
        {
            best = s;
            continue;
        }
        bool const sMending = s->HasAura(SPELL_SENTINEL_MENDING);
        bool const bMending = best->HasAura(SPELL_SENTINEL_MENDING);
        if (sMending && !bMending)
            best = s;
        else if (sMending == bMending && s->GetHealthPercent() < best->GetHealthPercent())
            best = s;
    }

    if (!best)
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    return Attack(requester, best);
}

bool AQ40ReflectStopCastAction::Execute(Event& event)
{
    bot->InterruptNonMeleeSpells(false);
    SetDuration(sPlayerbotAIConfig.globalCoolDown);
    return true;
}

bool AQ40DefenderRunOutAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool AQ40DefenderRunOutAction::Execute(Event& event)
{
    std::vector<WorldPosition> threats;
    if (bot->HasAura(SPELL_DEFENDER_PLAGUE))
    {
        if (Group const* group = bot->GetGroup())
        {
            for (Group::MemberSlot const& slot : group->GetMemberSlots())
            {
                Player* member = sObjectMgr.GetPlayer(slot.guid);
                if (member && member != bot && member->IsInWorld() && member->GetMap() == bot->GetMap() &&
                    sServerFacade.IsAlive(member) && bot->IsWithinDistInMap(member, 45.0f))
                    threats.emplace_back(member);
            }
        }
    }

    std::list<Creature*> defenders = FindAliveAQ40Creatures(bot, NPC_ANUBISATH_DEFENDER, 25.0f);
    for (Creature* def : defenders)
    {
        if (def->IsInCombat() && (def->GetHealthPercent() <= 11.5f || IsCastingSpellId(def, SPELL_DEFENDER_EXPLODE)))
            threats.emplace_back(def);
    }

    if (threats.empty())
        return false;

    double avgX = 0.0, avgY = 0.0;
    for (WorldPosition const& p : threats)
    {
        avgX += p.getX();
        avgY += p.getY();
    }
    avgX /= static_cast<double>(threats.size());
    avgY /= static_cast<double>(threats.size());
    WorldPosition const center(bot->GetMapId(), static_cast<float>(avgX), static_cast<float>(avgY), bot->GetPositionZ());
    WorldPosition const botPos(bot);
    float const baseAngle = center.getAngleTo(botPos);

    std::list<HazardPosition> const& hazards = AI_VALUE(std::list<HazardPosition>, "hazards");
    for (float dist : { 24.0f, 28.0f })
    {
        for (uint8 i = 0; i < 12; ++i)
        {
            float const angle = baseAngle + (i % 2 == 0 ? 1.0f : -1.0f) * static_cast<float>((i + 1) / 2) * (M_PI_F / 6.0f);
            WorldPosition cand = center + WorldPosition(0, dist * std::cos(angle), dist * std::sin(angle), 1.0f);
            cand.setZ(cand.getHeight());
            if (!IsPointNearAQ40Hazards(cand, hazards) && botPos.canPathTo(cand, bot))
            {
                if (MoveTo(bot->GetMapId(), cand.getX(), cand.getY(), cand.getZ(), false, IsReaction(), false, true))
                {
                    if (!IsReaction())
                        WaitForReach(botPos.distance(cand));
                    return true;
                }
            }
        }
    }

    return false;
}

bool AQ40ObsidianManaDrainAction::Execute(Event& event)
{
    Creature* target = nullptr;
    for (uint32 entry : { NPC_OBSIDIAN_ERADICATOR, NPC_OBSIDIAN_NULLIFIER })
    {
        std::list<Creature*> mobs = FindAliveAQ40Creatures(bot, entry, 40.0f);
        for (Creature* m : mobs)
        {
            if (m->IsInCombat() && m->GetPower(POWER_MANA) >= 300)
            {
                if (!target || m->GetPower(POWER_MANA) > target->GetPower(POWER_MANA))
                    target = m;
            }
        }
    }
    if (!target)
        return false;

    SwitchAQ40Target(ai, bot, target);
    FaceAQ40Target(bot, target);

    uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
    bool cast = false;
    switch (bot->getClass())
    {
        case CLASS_PRIEST:
            cast = TryCastFirstReadySpell(ai, bot, target, { 10876, 10875, 10874, 8131, 8129 }, spellDuration);
            break;
        case CLASS_WARLOCK:
            cast = TryCastFirstReadySpell(ai, bot, target, { 11704, 11703, 6226, 5138 }, spellDuration);
            break;
        case CLASS_HUNTER:
            cast = TryCastFirstReadySpell(ai, bot, target, { 14280, 14279, 3034 }, spellDuration);
            break;
        default:
            break;
    }

    if (cast)
    {
        SetDuration(spellDuration);
        return true;
    }
    return false;
}

bool AQ40CcMindControlledAction::Execute(Event& event)
{
    Group const* group = bot->GetGroup();
    if (!group)
        return false;

    Player* mcTarget = nullptr;
    for (Group::MemberSlot const& slot : group->GetMemberSlots())
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
            continue;
        if (member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member) || !bot->IsWithinDistInMap(member, 35.0f))
            continue;
        if (!member->HasCharmer() && !member->HasAuraType(SPELL_AURA_MOD_CHARM) &&
            !member->HasAuraType(SPELL_AURA_MOD_POSSESS) &&
            !member->HasAura(SPELL_SKERAM_TRUE_FULFILLMENT) && !member->HasAura(26079))
            continue;
        if (member->HasAuraType(SPELL_AURA_MOD_CONFUSE) || member->HasAuraType(SPELL_AURA_MOD_STUN) ||
            member->HasAuraType(SPELL_AURA_MOD_FEAR))
            continue;
        mcTarget = member;
        break;
    }
    if (!mcTarget)
        return false;

    FaceAQ40Target(bot, mcTarget);
    uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
    bool cast = false;
    switch (bot->getClass())
    {
        case CLASS_MAGE:    cast = TryCastFirstReadySpell(ai, bot, mcTarget, { 12826, 12825, 12824, 118 }, spellDuration); break;
        case CLASS_WARLOCK: cast = TryCastFirstReadySpell(ai, bot, mcTarget, { 6215, 6213, 5782 }, spellDuration); break;
        case CLASS_PRIEST:
            if (bot->IsWithinDistInMap(mcTarget, 8.0f))
                cast = TryCastFirstReadySpell(ai, bot, bot, { 10890, 10888, 8124, 8122 }, spellDuration);
            break;
        case CLASS_PALADIN: cast = TryCastFirstReadySpell(ai, bot, mcTarget, { 10308, 5589, 5588, 853 }, spellDuration); break;
        case CLASS_ROGUE:   cast = TryCastFirstReadySpell(ai, bot, mcTarget, { 8643, 408, 11286, 11285, 8629, 1777, 1776 }, spellDuration); break;
        case CLASS_WARRIOR: cast = TryCastFirstReadySpell(ai, bot, mcTarget, { 12809, 5246 }, spellDuration); break;
        default:            break;
    }

    if (cast)
    {
        SetDuration(spellDuration);
        return true;
    }
    return false;
}

// --- 1. Skeram ---
bool SkeramImageFocusAction::Execute(Event& event)
{
    std::list<Creature*> skerams = FindAliveAQ40Creatures(bot, NPC_SKERAM, 90.0f);
    Creature* bestImage = nullptr;
    for (Creature* c : skerams)
    {
        if (!c->GetSpawnerGuid().IsEmpty())
        {
            if (!bestImage || bot->GetDistance(c) < bot->GetDistance(bestImage))
                bestImage = c;
        }
    }
    if (!bestImage)
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    return Attack(requester, bestImage);
}

bool SkeramInterruptAction::Execute(Event& event)
{
    std::list<Creature*> skerams = FindAliveAQ40Creatures(bot, NPC_SKERAM, 45.0f);
    for (Creature* c : skerams)
    {
        if (IsBossCastingAny(c, SPELL_SKERAM_ARCANE_EXPLOSION, SPELL_SKERAM_TRUE_FULFILLMENT))
        {
            uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
            if (TryInterruptUnit(ai, bot, c, spellDuration))
            {
                SetDuration(spellDuration);
                return true;
            }
        }
    }
    return false;
}

bool SkeramTankPositionAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove() && ai->IsTank(bot);
}

bool SkeramTankPositionAction::Execute(Event& event)
{
    std::list<Creature*> skerams = FindAliveAQ40Creatures(bot, NPC_SKERAM, 85.0f);
    if (skerams.empty())
        return false;

    std::vector<Creature*> targets(skerams.begin(), skerams.end());
    std::sort(targets.begin(), targets.end(), [](Creature* a, Creature* b)
    {
        return a->GetObjectGuid() < b->GetObjectGuid();
    });

    uint32 tankRank = 0;
    SquadBlackboard* squad = ai->GetSquadBlackboard();
    int8 const tankSlot = squad ? squad->GetTankSlotIndex(bot->GetObjectGuid()) : -1;
    if (tankSlot >= 0)
    {
        tankRank = static_cast<uint32>(tankSlot);
    }
    else if (Group const* group = bot->GetGroup())
    {
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (member && member->IsInWorld() && member->GetMap() == bot->GetMap() && sServerFacade.IsAlive(member) &&
                PlayerbotAI::IsTank(member) && member->GetObjectGuid() < bot->GetObjectGuid())
                ++tankRank;
        }
    }

    Creature* assigned = targets[tankRank % targets.size()];
    SwitchAQ40Target(ai, bot, assigned);
    if (!assigned->CanReachWithMeleeAttack(bot))
        return MoveNear(assigned, std::max(2.5f, assigned->GetCombatReach() + 0.5f));

    FaceAQ40Target(bot, assigned);
    return bot->Attack(assigned, true);
}

// --- 2. Bug Trio ---
bool BugTrioKillPriorityAction::Execute(Event& event)
{
    Creature* target = FindAQ40CreatureInCombat(ai, NPC_KRI, 75.0f);
    if (!target)
    {
        Creature* brood = FindNearestAliveAQ40Creature(bot, NPC_YAUJ_BROOD, 40.0f);
        Creature* yauj = FindAQ40CreatureInCombat(ai, NPC_YAUJ, 75.0f);
        if (brood && (!yauj || bot->IsWithinDistInMap(brood, 15.0f)))
            target = brood;
        else if (yauj)
            target = yauj;
        else if (brood)
            target = brood;
        else
            target = FindAQ40CreatureInCombat(ai, NPC_VEM, 75.0f);
    }
    if (!target)
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    return Attack(requester, target);
}

bool BugTrioTankSplitAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove() && ai->IsTank(bot);
}

bool BugTrioTankSplitAction::Execute(Event& event)
{
    std::vector<Creature*> bosses;
    if (Creature* kri = FindAQ40CreatureInCombat(ai, NPC_KRI, 80.0f)) bosses.push_back(kri);
    if (Creature* yauj = FindAQ40CreatureInCombat(ai, NPC_YAUJ, 80.0f)) bosses.push_back(yauj);
    if (Creature* vem = FindAQ40CreatureInCombat(ai, NPC_VEM, 80.0f)) bosses.push_back(vem);
    if (bosses.empty())
        return false;

    uint32 tankRank = 0;
    SquadBlackboard* squad = ai->GetSquadBlackboard();
    int8 const tankSlot = squad ? squad->GetTankSlotIndex(bot->GetObjectGuid()) : -1;
    if (tankSlot >= 0)
    {
        tankRank = static_cast<uint32>(tankSlot);
    }
    else if (Group const* group = bot->GetGroup())
    {
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (member && member->IsInWorld() && member->GetMap() == bot->GetMap() && sServerFacade.IsAlive(member) &&
                PlayerbotAI::IsTank(member) && member->GetObjectGuid() < bot->GetObjectGuid())
                ++tankRank;
        }
    }

    Creature* myBoss = bosses[tankRank % bosses.size()];
    SwitchAQ40Target(ai, bot, myBoss);

    // Pull away from other Bug Trio bosses so they stay >= 25y apart
    WorldPosition const botPos(bot);
    for (Creature* other : bosses)
    {
        if (other == myBoss)
            continue;
        if (myBoss->IsWithinDistInMap(other, 26.0f))
        {
            WorldPosition const otherPos(other);
            float const awayAngle = otherPos.getAngleTo(botPos);
            WorldPosition pullPos = otherPos + WorldPosition(0, 32.0f * std::cos(awayAngle), 32.0f * std::sin(awayAngle), 1.0f);
            pullPos.setZ(pullPos.getHeight());
            if (botPos.canPathTo(pullPos, bot))
            {
                if (MoveTo(bot->GetMapId(), pullPos.getX(), pullPos.getY(), pullPos.getZ(), false, false, false, true))
                {
                    SetDuration(1000);
                    return true;
                }
            }
        }
    }

    if (myBoss->GetVictim() != bot)
        TryAQ40TankTaunt(ai, bot, myBoss);
    return true;
}

bool BugTrioInterruptHealAction::Execute(Event& event)
{
    Creature* yauj = FindAQ40CreatureInCombat(ai, NPC_YAUJ, 50.0f);
    if (!yauj || !IsCastingSpellId(yauj, SPELL_YAUJ_HEAL))
        return false;

    uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
    if (TryInterruptUnit(ai, bot, yauj, spellDuration))
    {
        SetDuration(spellDuration);
        return true;
    }
    return false;
}

bool BugTrioFearCounterAction::Execute(Event& event)
{
    uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
    if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(SPELL_FEAR_WARD) && bot->IsSpellReady(SPELL_FEAR_WARD))
    {
        Player* target = nullptr;
        if (Group const* group = bot->GetGroup())
        {
            for (Group::MemberSlot const& slot : group->GetMemberSlots())
            {
                Player* member = sObjectMgr.GetPlayer(slot.guid);
                if (member && member->IsInWorld() && member->GetMap() == bot->GetMap() && sServerFacade.IsAlive(member) &&
                    PlayerbotAI::IsTank(member) && bot->IsWithinDistInMap(member, 30.0f) && !member->HasAura(SPELL_FEAR_WARD))
                {
                    target = member;
                    break;
                }
            }
        }
        if (!target && !bot->HasAura(SPELL_FEAR_WARD))
            target = bot;
        if (target && ai->CanCastSpell(SPELL_FEAR_WARD, target, 0) &&
            ai->CastSpell(SPELL_FEAR_WARD, target, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }
    if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(SPELL_TREMOR_TOTEM) && bot->IsSpellReady(SPELL_TREMOR_TOTEM) &&
        ai->CanCastSpell(SPELL_TREMOR_TOTEM, bot, 0) && ai->CastSpell(SPELL_TREMOR_TOTEM, bot, nullptr, false, &spellDuration))
    {
        SetDuration(spellDuration);
        return true;
    }
    if (bot->getClass() == CLASS_WARRIOR && bot->HasSpell(SPELL_BERSERKER_RAGE) && bot->IsSpellReady(SPELL_BERSERKER_RAGE))
    {
        if (bot->GetShapeshiftForm() != FORM_BERSERKERSTANCE && bot->HasSpell(2458))
            ai->CastSpell(2458, bot);
        if (ai->CastSpell(SPELL_BERSERKER_RAGE, bot, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }
    return false;
}

// --- 3. Sartura ---
bool SarturaGuardFocusAction::Execute(Event& event)
{
    Creature* guard = FindNearestAliveAQ40Creature(bot, NPC_SARTURA_GUARD, 65.0f);
    if (!guard || !guard->IsInCombat())
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    return Attack(requester, guard);
}

bool SarturaStunAction::Execute(Event& event)
{
    Creature* target = nullptr;
    std::list<Creature*> guards = FindAliveAQ40Creatures(bot, NPC_SARTURA_GUARD, 25.0f);
    for (Creature* g : guards)
    {
        if (g->IsInCombat() && !g->HasAuraType(SPELL_AURA_MOD_STUN))
        {
            target = g;
            break;
        }
    }

    if (!target)
    {
        Creature* sartura = FindAQ40CreatureInCombat(ai, NPC_SARTURA, 25.0f);
        if (sartura && !sartura->HasAuraType(SPELL_AURA_MOD_STUN))
            target = sartura;
    }

    if (!target)
        return false;

    uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
    if (TryStunUnit(ai, bot, target, spellDuration))
    {
        SetDuration(spellDuration);
        return true;
    }
    return false;
}

bool SarturaWhirlwindRunOutAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool SarturaWhirlwindRunOutAction::Execute(Event& event)
{
    Creature* hazard = nullptr;
    Creature* sartura = FindAQ40CreatureInCombat(ai, NPC_SARTURA, 30.0f);
    if (sartura && sartura->HasAura(SPELL_SARTURA_WHIRLWIND) && bot->IsWithinDistInMap(sartura, 14.0f))
        hazard = sartura;

    if (!hazard)
    {
        std::list<Creature*> guards = FindAliveAQ40Creatures(bot, NPC_SARTURA_GUARD, 15.0f);
        for (Creature* g : guards)
        {
            if (g->HasAura(SPELL_SARTURA_GUARD_WHIRLWIND) && bot->IsWithinDistInMap(g, 14.0f))
            {
                hazard = g;
                break;
            }
        }
    }
    if (!hazard)
        return false;

    WorldPosition const botPos(bot);
    WorldPosition const hazPos(hazard);
    float const baseAngle = hazPos.getAngleTo(botPos);
    for (uint8 i = 0; i < 10; ++i)
    {
        float const angle = baseAngle + (i % 2 == 0 ? 1.0f : -1.0f) * static_cast<float>((i + 1) / 2) * (M_PI_F / 5.0f);
        WorldPosition safePos = hazPos + WorldPosition(0, 17.0f * std::cos(angle), 17.0f * std::sin(angle), 1.0f);
        safePos.setZ(safePos.getHeight());
        if (botPos.canPathTo(safePos, bot))
        {
            if (MoveTo(bot->GetMapId(), safePos.getX(), safePos.getY(), safePos.getZ(), false, IsReaction(), false, true))
            {
                if (!IsReaction())
                    WaitForReach(botPos.distance(safePos));
                return true;
            }
        }
    }
    return false;
}

// --- 4. Fankriss ---
bool FankrissWormFocusAction::Execute(Event& event)
{
    Creature* worm = FindNearestAliveAQ40Creature(bot, NPC_SPAWN_OF_FANKRISS, 100.0f);
    if (!worm)
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    bool attacked = Attack(requester, worm);

    if (!worm->HasAuraType(SPELL_AURA_MOD_STUN) && bot->IsWithinDistInMap(worm, 15.0f))
    {
        uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
        if (TryStunUnit(ai, bot, worm, spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }
    return attacked;
}

bool FankrissHatchlingFocusAction::Execute(Event& event)
{
    Creature* hatchling = FindNearestAliveAQ40Creature(bot, NPC_VEKNISS_HATCHLING, 35.0f);
    if (!hatchling || !hatchling->IsInCombat())
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    return Attack(requester, hatchling);
}

bool FankrissTankSwapAction::Execute(Event& event)
{
    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_FANKRISS, 70.0f);
    if (!boss)
        return false;

    SwitchAQ40Target(ai, bot, boss);
    if (!boss->CanReachWithMeleeAttack(bot) && ai->CanMove())
        MoveNear(boss, std::max(2.5f, boss->GetCombatReach() + 0.5f));

    return TryAQ40TankTaunt(ai, bot, boss) || bot->Attack(boss, true);
}

// --- 5. Viscidus ---
bool ViscidusEquipFrostWandAction::isPossible()
{
    return !HasFrostWandEquipped(bot) && FindFrostWandInBags(bot) != nullptr;
}

bool ViscidusEquipFrostWandAction::Execute(Event& event)
{
    Item* wand = FindFrostWandInBags(bot);
    if (!wand)
        return false;

    EquipAction::EquipItem(ai, GetMaster(), wand, true);
    SetDuration(sPlayerbotAIConfig.globalCoolDown);
    return true;
}

bool ViscidusFrostPhaseAction::Execute(Event& event)
{
    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_VISCIDUS, 80.0f);
    if (!boss || IsViscidusFrozen(boss) || IsViscidusShattered(boss))
        return false;

    SwitchAQ40Target(ai, bot, boss);
    FaceAQ40Target(bot, boss);

    uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
    uint8 const cls = bot->getClass();
    if (cls == CLASS_MAGE && bot->HasSpell(SPELL_FROSTBOLT_RANK1) && ai->CanCastSpell(SPELL_FROSTBOLT_RANK1, boss, 0))
    {
        if (ai->CastSpell(SPELL_FROSTBOLT_RANK1, boss, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }
    else if (cls == CLASS_SHAMAN && bot->HasSpell(SPELL_FROST_SHOCK_RANK1) && bot->IsSpellReady(SPELL_FROST_SHOCK_RANK1) &&
             ai->CanCastSpell(SPELL_FROST_SHOCK_RANK1, boss, 0))
    {
        if (ai->CastSpell(SPELL_FROST_SHOCK_RANK1, boss, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }
    else if ((cls == CLASS_PRIEST || cls == CLASS_WARLOCK) && HasFrostWandEquipped(bot))
    {
        if (ai->CastSpell("shoot", boss, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }

    return false;
}

bool ViscidusFrozenShatterAction::Execute(Event& event)
{
    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_VISCIDUS, 80.0f);
    if (!boss || !IsViscidusFrozen(boss))
        return false;

    if (bot->IsNonMeleeSpellCasted(false))
        bot->InterruptNonMeleeSpells(false);

    SwitchAQ40Target(ai, bot, boss);
    FaceAQ40Target(bot, boss);

    if (!boss->CanReachWithMeleeAttack(bot))
    {
        if (ai->CanMove())
            return MoveNear(boss, std::max(2.0f, boss->GetCombatReach()));
        return false;
    }

    return bot->Attack(boss, true);
}

bool ViscidusGlobFocusAction::Execute(Event& event)
{
    Creature* glob = FindNearestAliveAQ40Creature(bot, NPC_GLOB_OF_VISCIDUS, 90.0f);
    if (!glob)
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    return Attack(requester, glob);
}

// --- 6. Princess Huhuran ---
bool HuhuranFrenzyAction::isPossible()
{
    if (bot->getClass() != CLASS_HUNTER || !bot->HasSpell(SPELL_TRANQUILIZING_SHOT) || !bot->IsSpellReady(SPELL_TRANQUILIZING_SHOT))
        return false;
    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_HUHURAN, 75.0f);
    return boss && boss->HasAura(SPELL_HUHURAN_FRENZY);
}

bool HuhuranFrenzyAction::Execute(Event& event)
{
    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_HUHURAN, 75.0f);
    if (!boss || !boss->HasAura(SPELL_HUHURAN_FRENZY))
        return false;

    SwitchAQ40Target(ai, bot, boss);
    FaceAQ40Target(bot, boss);
    uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
    if (ai->CanCastSpell(SPELL_TRANQUILIZING_SHOT, boss, 0) &&
        ai->CastSpell(SPELL_TRANQUILIZING_SHOT, boss, nullptr, false, &spellDuration))
    {
        SetDuration(spellDuration);
        return true;
    }
    return false;
}

bool HuhuranWyvernTankDispelAction::Execute(Event& event)
{
    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_HUHURAN, 75.0f);
    if (!boss)
        return false;

    Player* tankTarget = nullptr;
    if (Group const* group = bot->GetGroup())
    {
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || !member->IsInWorld() || member->IsBeingTeleported())
                continue;
            if (member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (!PlayerbotAI::IsTank(member) && boss->GetVictim() != member)
                continue;
            if (member->HasAura(SPELL_HUHURAN_WYVERN_STING) && bot->IsWithinDistInMap(member, 45.0f))
            {
                tankTarget = member;
                break;
            }
        }
    }
    if (!tankTarget)
        return false;

    if (!bot->IsWithinDistInMap(tankTarget, 30.0f) && ai->CanMove())
        return MoveNear(tankTarget, 25.0f);

    FaceAQ40Target(bot, tankTarget);
    uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
    bool cast = false;
    switch (bot->getClass())
    {
        case CLASS_DRUID:   cast = TryCastFirstReadySpell(ai, bot, tankTarget, { 2893, 8946 }, spellDuration); break;
        case CLASS_PALADIN: cast = TryCastFirstReadySpell(ai, bot, tankTarget, { 4987, 1152 }, spellDuration); break;
        case CLASS_SHAMAN:  cast = TryCastFirstReadySpell(ai, bot, tankTarget, { 526 }, spellDuration); break;
        default:            break;
    }
    if (cast)
    {
        SetDuration(spellDuration);
        return true;
    }
    return false;
}

bool HuhuranRangedSpreadAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool HuhuranRangedSpreadAction::Execute(Event& event)
{
    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_HUHURAN, 75.0f);
    if (!boss)
        return false;

    std::vector<WorldPosition> allies;
    if (Group const* group = bot->GetGroup())
    {
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (member && member != bot && member->IsInWorld() && member->GetMap() == bot->GetMap() && sServerFacade.IsAlive(member))
                allies.emplace_back(member);
        }
    }

    WorldPosition const bossPos(boss);
    WorldPosition const botPos(bot);
    float const baseAngle = bossPos.getAngleTo(botPos);
    float const minBossDist = (boss->GetHealthPercent() <= 32.0f) ? 20.0f : 16.0f;

    WorldPosition bestPos;
    float bestMinDist = -1.0f;
    for (float r : { 24.0f, 28.0f, 32.0f })
    {
        for (uint8 i = 0; i < 16; ++i)
        {
            float const angle = baseAngle + static_cast<float>(i) * (2.0f * M_PI_F / 16.0f);
            WorldPosition cand = bossPos + WorldPosition(0, r * std::cos(angle), r * std::sin(angle), 1.0f);
            cand.setZ(cand.getHeight());
            if (cand.distance(bossPos) < minBossDist || !botPos.canPathTo(cand, bot))
                continue;

            float minAllyDist = 999.0f;
            for (WorldPosition const& a : allies)
                minAllyDist = std::min(minAllyDist, cand.distance(a));

            if (minAllyDist >= 15.0f)
            {
                if (MoveTo(bot->GetMapId(), cand.getX(), cand.getY(), cand.getZ(), false, false, false, true))
                {
                    WaitForReach(botPos.distance(cand));
                    return true;
                }
            }
            if (minAllyDist > bestMinDist)
            {
                bestMinDist = minAllyDist;
                bestPos = cand;
            }
        }
    }

    if (bestMinDist > 0.0f && bestPos.isValid())
        return MoveTo(bot->GetMapId(), bestPos.getX(), bestPos.getY(), bestPos.getZ(), false, false, false, true);

    return false;
}

bool HuhuranBerserkSoakAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool HuhuranBerserkSoakAction::Execute(Event& event)
{
    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_HUHURAN, 75.0f);
    if (!boss)
        return false;

    return MoveNear(boss, 10.0f);
}

// --- 7. Twin Emperors ---
bool TwinEmperorsPositionAndTauntAction::Execute(Event& event)
{
    Creature* veknilash = FindAQ40CreatureInCombat(ai, NPC_VEKNILASH, 150.0f);
    Creature* veklor = FindAQ40CreatureInCombat(ai, NPC_VEKLOR, 150.0f);
    if (!veknilash && !veklor)
        return false;

    // Sticky Warlock tank platform assignment (subKey 0 = Left, 1 = Right) so Twin Emperors
    // Warlock tanks never flip sides mid-pull on a death and always split 1 Left / 1 Right.
    if (IsWarlockTankForTwins(ai, bot))
    {
        static constexpr uint32 kAq40TwinsWarlockTaskTag = 0x4001u;
        if (SquadBlackboard* squad = ai->GetSquadBlackboard())
        {
            ObjectGuid const selfGuid = bot->GetObjectGuid();
            ObjectGuid const leftHolder = squad->GetStickyTaskAssignee(kAq40TwinsWarlockTaskTag, 0u);
            ObjectGuid const rightHolder = squad->GetStickyTaskAssignee(kAq40TwinsWarlockTaskTag, 1u);
            if (leftHolder == selfGuid)
                squad->GetOrClaimStickyTask(kAq40TwinsWarlockTaskTag, 0u, selfGuid, ObjectGuid(), 60000u);
            else if (rightHolder == selfGuid)
                squad->GetOrClaimStickyTask(kAq40TwinsWarlockTaskTag, 1u, selfGuid, ObjectGuid(), 60000u);
            else if (leftHolder.IsEmpty())
                squad->GetOrClaimStickyTask(kAq40TwinsWarlockTaskTag, 0u, selfGuid, ObjectGuid(), 60000u);
            else if (rightHolder.IsEmpty())
                squad->GetOrClaimStickyTask(kAq40TwinsWarlockTaskTag, 1u, selfGuid, ObjectGuid(), 60000u);
        }
    }

    bool const leftSide = IsLeftTwinSideAssigned(ai, bot);
    float const platX = leftSide ? TWINS_LEFT_X : TWINS_RIGHT_X;
    float const platY = leftSide ? TWINS_LEFT_Y : TWINS_RIGHT_Y;
    float const platZ = leftSide ? TWINS_LEFT_Z : TWINS_RIGHT_Z;

    if (ai->IsTank(bot))
    {
        if (veknilash && sServerFacade.GetDistance2d(veknilash, platX, platY) <= 40.0f)
        {
            SwitchAQ40Target(ai, bot, veknilash);
            if (!veknilash->CanReachWithMeleeAttack(bot) && ai->CanMove())
                return MoveNear(veknilash, std::max(2.5f, veknilash->GetCombatReach() + 0.5f));
            TryAQ40TankTaunt(ai, bot, veknilash);
            return bot->Attack(veknilash, true);
        }
        else if (ai->CanMove() && sServerFacade.GetDistance2d(bot, platX, platY) > 10.0f)
        {
            return MoveTo(bot->GetMapId(), platX, platY, platZ, false, IsReaction(), false, true);
        }
        return false;
    }

    if (IsWarlockTankForTwins(ai, bot))
    {
        if (veklor && sServerFacade.GetDistance2d(veklor, platX, platY) <= 40.0f)
        {
            SwitchAQ40Target(ai, bot, veklor);
            FaceAQ40Target(bot, veklor);
            float const d = sServerFacade.GetDistance2d(bot, veklor);
            if ((d < 12.0f || d > 21.0f) && ai->CanMove())
            {
                WorldPosition const bossPos(veklor);
                WorldPosition const botPos(bot);
                float const angle = bossPos.getAngleTo(botPos);
                WorldPosition ringPos = bossPos + WorldPosition(0, 16.0f * std::cos(angle), 16.0f * std::sin(angle), 1.0f);
                ringPos.setZ(ringPos.getHeight());
                if (botPos.canPathTo(ringPos, bot))
                    return MoveTo(bot->GetMapId(), ringPos.getX(), ringPos.getY(), ringPos.getZ(), false, IsReaction(), false, true);
            }
            uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
            if (ai->CastSpell("searing pain", veklor, nullptr, false, &spellDuration))
            {
                SetDuration(spellDuration);
                return true;
            }
        }
        else if (ai->CanMove() && sServerFacade.GetDistance2d(bot, platX, platY) > 14.0f)
        {
            return MoveTo(bot->GetMapId(), platX, platY, platZ, false, IsReaction(), false, true);
        }
        return false;
    }

    if (!ai->IsHeal(bot))
    {
        bool const isPhysicalDps = (!ai->IsRanged(bot)) || bot->getClass() == CLASS_HUNTER;
        Creature* desired = isPhysicalDps ? veknilash : veklor;
        if (desired)
        {
            SwitchAQ40Target(ai, bot, desired);
            return true;
        }
    }

    return false;
}

bool TwinEmperorsHazardDodgeAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool TwinEmperorsHazardDodgeAction::Execute(Event& event)
{
    std::vector<WorldPosition> hazards;
    for (uint32 bugEntry : { NPC_QIRAJI_SCARAB, NPC_QIRAJI_SCORPION })
    {
        std::list<Creature*> bugs = FindAliveAQ40Creatures(bot, bugEntry, 12.0f);
        for (Creature* bug : bugs)
        {
            if (bug->HasAura(SPELL_TWINS_EXPLODE_BUG) || IsCastingSpellId(bug, SPELL_TWINS_EXPLODE_BUG))
                hazards.emplace_back(bug);
        }
    }
    if (bot->HasAura(SPELL_VEKLOR_BLIZZARD))
        hazards.emplace_back(bot);

    if (hazards.empty())
        return false;

    WorldPosition const botPos(bot);
    WorldPosition const origin = hazards.front();
    float const awayAngle = (origin.distance(botPos) > 0.5f) ? origin.getAngleTo(botPos) : bot->GetOrientation() + M_PI_F;
    for (uint8 i = 0; i < 8; ++i)
    {
        float const angle = awayAngle + static_cast<float>(i) * (M_PI_F / 4.0f);
        WorldPosition safePos = botPos + WorldPosition(0, 13.0f * std::cos(angle), 13.0f * std::sin(angle), 1.0f);
        safePos.setZ(safePos.getHeight());
        if (botPos.canPathTo(safePos, bot))
        {
            if (MoveTo(bot->GetMapId(), safePos.getX(), safePos.getY(), safePos.getZ(), false, IsReaction(), false, true))
            {
                if (!IsReaction())
                    WaitForReach(botPos.distance(safePos));
                return true;
            }
        }
    }
    return false;
}

bool TwinEmperorsBugFocusAction::Execute(Event& event)
{
    for (uint32 bugEntry : { NPC_QIRAJI_SCARAB, NPC_QIRAJI_SCORPION })
    {
        std::list<Creature*> bugs = FindAliveAQ40Creatures(bot, bugEntry, 40.0f);
        for (Creature* bug : bugs)
        {
            if (bug->HasAura(SPELL_TWINS_MUTATE_BUG))
            {
                Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
                return Attack(requester, bug);
            }
        }
    }
    return false;
}

// --- 8. Ouro ---
bool OuroTankSwapAction::Execute(Event& event)
{
    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_OURO, 80.0f);
    if (!boss)
        return false;

    if (ai->IsTank(bot))
    {
        SwitchAQ40Target(ai, bot, boss);
        bool const isPrimary = IsPrimaryAQ40Tank(ai, bot);
        Unit* victim = boss->GetVictim();
        bool const needTaunt = !victim || !boss->CanReachWithMeleeAttack(victim) ||
            (victim != bot && (victim->HasAura(SPELL_OURO_SANDBLAST) ||
            (isPrimary && (!victim->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(victim))))));

        if (!isPrimary && victim && victim != bot && !victim->HasAura(SPELL_OURO_SANDBLAST) && ai->CanMove())
        {
            // OT stands 120 deg rear-flank ready to catch Sand Blast swaps
            WorldPosition const bossPos(boss);
            float const flankAngle = boss->GetOrientation() + (M_PI_F * 2.0f / 3.0f);
            float const dist = std::max(4.0f, boss->GetCombatReach() + 1.0f);
            WorldPosition pos = bossPos + WorldPosition(0, dist * std::cos(flankAngle), dist * std::sin(flankAngle), 1.0f);
            pos.setZ(pos.getHeight());
            if (sServerFacade.GetDistance2d(bot, pos.getX(), pos.getY()) > 4.0f)
                return MoveTo(bot->GetMapId(), pos.getX(), pos.getY(), pos.getZ(), false, IsReaction(), false, true);
        }

        if (!boss->CanReachWithMeleeAttack(bot) && ai->CanMove())
            return MoveNear(boss, std::max(2.5f, boss->GetCombatReach() + 0.5f));

        if (needTaunt)
            TryAQ40TankTaunt(ai, bot, boss);
        return bot->Attack(boss, true);
    }

    // Melee DPS stay 180 deg behind Ouro away from Sand Blast
    if (ai->CanMove())
    {
        WorldPosition const bossPos(boss);
        float const behindAngle = boss->GetOrientation() + M_PI_F;
        float const dist = std::max(4.5f, boss->GetCombatReach() + 1.5f);
        WorldPosition pos = bossPos + WorldPosition(0, dist * std::cos(behindAngle), dist * std::sin(behindAngle), 1.0f);
        pos.setZ(pos.getHeight());
        return MoveTo(bot->GetMapId(), pos.getX(), pos.getY(), pos.getZ(), false, IsReaction(), false, true);
    }
    return false;
}

bool OuroScarabFocusAction::Execute(Event& event)
{
    Creature* scarab = FindNearestAliveAQ40Creature(bot, NPC_OURO_SCARAB, 60.0f);
    if (!scarab || !scarab->IsInCombat())
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    return Attack(requester, scarab);
}

// --- 9. C'Thun ---
bool CthunP1SpreadAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool CthunP1SpreadAction::Execute(Event& event)
{
    Creature* eye = FindAQ40CreatureInCombat(ai, NPC_EYE_OF_CTHUN, 90.0f);
    if (!eye)
        return false;

    WorldPosition const eyePos(eye);
    WorldPosition const botPos(bot);

    // Deterministic angular slot around the outer ring so 40 bots spread >= 11y apart
    uint32 slotIdx = bot->GetGUIDLow() % 40u;
    if (Group const* group = bot->GetGroup())
    {
        uint32 idx = 0;
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            if (slot.guid == bot->GetObjectGuid())
            {
                slotIdx = idx;
                break;
            }
            ++idx;
        }
    }

    float const baseAngle = static_cast<float>(slotIdx) * (2.0f * M_PI_F / 40.0f);
    float const ringRadius = (!ai->IsRanged(bot) && !ai->IsHeal(bot)) ? 14.0f : ((slotIdx % 2 == 0) ? 26.0f : 34.0f);

    for (uint8 i = 0; i < 8; ++i)
    {
        float const angle = baseAngle + static_cast<float>(i) * (M_PI_F / 12.0f);
        WorldPosition cand = eyePos + WorldPosition(0, ringRadius * std::cos(angle), ringRadius * std::sin(angle), 1.0f);
        cand.setZ(cand.getHeight());
        if (botPos.canPathTo(cand, bot))
        {
            if (MoveTo(bot->GetMapId(), cand.getX(), cand.getY(), cand.getZ(), false, false, false, true))
            {
                WaitForReach(botPos.distance(cand));
                return true;
            }
        }
    }
    return false;
}

bool CthunTentacleFocusAction::Execute(Event& event)
{
    Creature* eyeTentacle = FindNearestAliveAQ40Creature(bot, NPC_EYE_TENTACLE, 85.0f);
    Creature* clawTentacle = FindNearestAliveAQ40Creature(bot, NPC_CLAW_TENTACLE, 85.0f);
    Creature* target = eyeTentacle ? eyeTentacle : clawTentacle;
    if (!target)
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    return Attack(requester, target);
}

bool CthunInterruptAction::Execute(Event& event)
{
    for (uint32 entry : { NPC_GIANT_EYE_TENTACLE, NPC_EYE_TENTACLE })
    {
        std::list<Creature*> eyes = FindAliveAQ40Creatures(bot, entry, 40.0f);
        for (Creature* e : eyes)
        {
            if (IsBossCastingAny(e, SPELL_CTHUN_EYE_BEAM, SPELL_CTHUN_MIND_FLAY))
            {
                uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
                if (TryInterruptUnit(ai, bot, e, spellDuration))
                {
                    SetDuration(spellDuration);
                    return true;
                }
            }
        }
    }
    return false;
}

bool CthunDarkGlareRotateAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool CthunDarkGlareRotateAction::Execute(Event& event)
{
    Creature* eye = FindAQ40CreatureInCombat(ai, NPC_EYE_OF_CTHUN, 90.0f);
    if (!eye)
        return false;

    WorldPosition const eyePos(eye);
    WorldPosition const botPos(bot);
    float const dist = std::clamp(eyePos.distance(botPos), 18.0f, 34.0f);
    float const dir = eye->HasAura(SPELL_CTHUN_ROTATE_RIGHT) ? -1.0f : 1.0f;
    float const targetAngle = eye->GetOrientation() + dir * (M_PI_F * 0.75f);

    WorldPosition safePos = eyePos + WorldPosition(0, dist * std::cos(targetAngle), dist * std::sin(targetAngle), 1.0f);
    safePos.setZ(safePos.getHeight());
    if (botPos.canPathTo(safePos, bot))
    {
        if (MoveTo(bot->GetMapId(), safePos.getX(), safePos.getY(), safePos.getZ(), false, IsReaction(), false, true))
        {
            if (!IsReaction())
                SetDuration(std::min<uint32>(GetDuration(), 1000u));
            return true;
        }
    }
    return false;
}

bool CthunP2OutsideFocusAction::Execute(Event& event)
{
    Creature* giantEye = FindNearestAliveAQ40Creature(bot, NPC_GIANT_EYE_TENTACLE, 90.0f);
    Creature* eyeTentacle = FindNearestAliveAQ40Creature(bot, NPC_EYE_TENTACLE, 90.0f);
    Creature* giantClaw = FindNearestAliveAQ40Creature(bot, NPC_GIANT_CLAW_TENTACLE, 90.0f);
    Creature* clawTentacle = FindNearestAliveAQ40Creature(bot, NPC_CLAW_TENTACLE, 90.0f);

    Creature* priority = nullptr;
    if (ai->IsTank(bot))
        priority = giantClaw ? giantClaw : (giantEye ? giantEye : (eyeTentacle ? eyeTentacle : clawTentacle));
    else
        priority = giantEye ? giantEye : (eyeTentacle ? eyeTentacle : (giantClaw ? giantClaw : clawTentacle));

    if (!priority)
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    bool acted = Attack(requester, priority);
    if (ai->IsTank(bot) && priority->GetEntry() == NPC_GIANT_CLAW_TENTACLE && priority->GetVictim() != bot)
        TryAQ40TankTaunt(ai, bot, priority);
    return acted;
}

bool CthunStomachExitAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool CthunStomachExitAction::Execute(Event& event)
{
    if (bot->GetPositionZ() >= CTHUN_STOMACH_Z_THRESHOLD)
        return false;

    if (MoveTo(bot->GetMapId(), CTHUN_STOMACH_EXIT_X, CTHUN_STOMACH_EXIT_Y, CTHUN_STOMACH_EXIT_Z, false, IsReaction(), false, true))
    {
        if (!IsReaction())
            SetDuration(std::min<uint32>(GetDuration(), 1000u));
        return true;
    }
    return false;
}

bool CthunFleshTentacleFocusAction::Execute(Event& event)
{
    if (bot->GetPositionZ() >= CTHUN_STOMACH_Z_THRESHOLD)
        return false;

    Creature* flesh = FindNearestAliveAQ40Creature(bot, NPC_FLESH_TENTACLE, 90.0f);
    if (!flesh)
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    return Attack(requester, flesh);
}

bool CthunWeakenedBurnAction::Execute(Event& event)
{
    Creature* cthun = FindAQ40CreatureInCombat(ai, NPC_CTHUN, 100.0f);
    if (!cthun || cthun->HasAura(SPELL_CARAPACE_CTHUN) || !cthun->HasAura(SPELL_CTHUN_VULNERABLE))
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    return Attack(requester, cthun);
}

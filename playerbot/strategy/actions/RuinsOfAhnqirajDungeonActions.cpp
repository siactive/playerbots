#include "playerbot/playerbot.h"
#include "RuinsOfAhnqirajDungeonActions.h"
#include "Entities/GossipDef.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "Spells/SpellAuras.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "playerbot/strategy/values/HazardsValue.h"
#include "playerbot/strategy/values/PositionValue.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace ai;

namespace
{
    constexpr uint32 AQ20_ACT_ENC_NOT_STARTED = 0;
    constexpr uint32 AQ20_ACT_ENC_IN_PROGRESS = 1;
    constexpr uint32 AQ20_ACT_ENC_FAIL        = 2;
    constexpr uint32 AQ20_ACT_ENC_DONE        = 3;

    float ResolveGroundZ(Player* bot, float x, float y, float refZ)
    {
        float z = refZ;
        if (bot)
            bot->UpdateGroundPositionZ(x, y, z);

        if (!std::isfinite(z) || std::fabs(z - refZ) > 15.0f)
            return refZ;

        return z;
    }

    void FaceTargetImmediately(Player* bot, Unit* target)
    {
        if (!bot || !target || target == bot)
            return;

        if (!sServerFacade.IsInFront(bot, target, sPlayerbotAIConfig.sightDistance, CAST_ANGLE_IN_FRONT))
            sServerFacade.SetFacingTo(bot, target);
    }

    bool TryTankTauntOrSnap(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target || target->GetVictim() == bot)
            return false;

        FaceTargetImmediately(bot, target);

        switch (bot->getClass())
        {
            case CLASS_WARRIOR:
            {
                if (bot->GetShapeshiftForm() != FORM_DEFENSIVESTANCE && bot->HasSpell(71) && ai->CanCastSpell(71, bot, 0))
                    ai->CastSpell(71, bot);
                if (ai->CanCastSpell(355, target, 0))
                    return ai->CastSpell(355, target);
                if (ai->CanCastSpell(694, target, 0))
                    return ai->CastSpell(694, target);
                if (ai->CanCastSpell(1161, bot, 0) && bot->IsWithinDistInMap(target, 10.0f))
                    return ai->CastSpell(1161, bot);
                break;
            }
            case CLASS_DRUID:
            {
                if (bot->GetShapeshiftForm() != FORM_DIREBEAR && bot->GetShapeshiftForm() != FORM_BEAR)
                {
                    if (bot->HasSpell(9634) && ai->CanCastSpell(9634, bot, 0))
                        ai->CastSpell(9634, bot);
                    else if (bot->HasSpell(5487) && ai->CanCastSpell(5487, bot, 0))
                        ai->CastSpell(5487, bot);
                }
                if (ai->CanCastSpell(6795, target, 0))
                    return ai->CastSpell(6795, target);
                if (ai->CanCastSpell(5209, bot, 0) && bot->IsWithinDistInMap(target, 10.0f))
                    return ai->CastSpell(5209, bot);
                break;
            }
            case CLASS_PALADIN:
            {
                if (!bot->HasAura(25780) && bot->HasSpell(25780) && ai->CanCastSpell(25780, bot, 0))
                    ai->CastSpell(25780, bot);
                if (ai->CanCastSpell(20271, target, 0))
                    return ai->CastSpell(20271, target);
                if (ai->CanCastSpell(853, target, 0))
                    return ai->CastSpell(853, target);
                break;
            }
            default:
                break;
        }

        return false;
    }

    bool FindSafeAwayPoint(Player* bot, std::vector<WorldPosition> const& threats, float minThreatDist,
                           float maxAnchorDist, WorldPosition const& anchor, WorldPosition& outPos)
    {
        if (!bot || threats.empty())
            return false;

        double avgX = 0.0;
        double avgY = 0.0;
        for (WorldPosition const& t : threats)
        {
            avgX += t.getX();
            avgY += t.getY();
        }
        avgX /= static_cast<double>(threats.size());
        avgY /= static_cast<double>(threats.size());
        WorldPosition const cluster(bot->GetMapId(), static_cast<float>(avgX), static_cast<float>(avgY), bot->GetPositionZ());

        WorldPosition const botPos(bot);
        float baseAngle = cluster.getAngleTo(botPos);
        if (botPos.distance(cluster) < 0.5f)
            baseAngle = bot->GetOrientation();

        constexpr uint8 kAngleSteps = 16;
        float const distances[] = { minThreatDist + 2.0f, minThreatDist + 5.0f, minThreatDist + 8.0f, minThreatDist };

        float bestScore = -1.0f;
        for (float dist : distances)
        {
            for (uint8 i = 0; i < kAngleSteps; ++i)
            {
                float const offset = (i % 2 == 0 ? 1.0f : -1.0f) * static_cast<float>((i + 1) / 2) * (M_PI_F / (kAngleSteps * 0.5f));
                float const angle = baseAngle + offset;

                float const candX = cluster.getX() + dist * std::cos(angle);
                float const candY = cluster.getY() + dist * std::sin(angle);
                float const candZ = ResolveGroundZ(bot, candX, candY, bot->GetPositionZ());
                WorldPosition candidate(bot->GetMapId(), candX, candY, candZ);

                if (maxAnchorDist > 0.0f && candidate.distance(anchor) > maxAnchorDist)
                    continue;

                if (!bot->IsWithinLOS(candX, candY, candZ + bot->GetCollisionHeight()) ||
                    !botPos.canPathTo(candidate, bot))
                {
                    continue;
                }

                float minDist = FLT_MAX;
                for (WorldPosition const& t : threats)
                    minDist = std::min(minDist, candidate.distance(t));

                if (minDist >= minThreatDist)
                {
                    outPos = candidate;
                    return true;
                }

                if (minDist > bestScore)
                {
                    bestScore = minDist;
                    outPos = candidate;
                }
            }
        }

        return bestScore > 0.0f;
    }
}

// --- Trash & Event Actions ---

bool Aq20AndorovStartAction::Execute(Event& event)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() ||
        bot->GetMapId() != RuinsOfAhnqiraj::MAP_RUINS_OF_AHNQIRAJ || !sServerFacade.IsAlive(bot) || bot->IsInCombat())
    {
        return false;
    }

    Map* map = bot->GetMap();
    InstanceData const* inst = map ? map->GetInstanceData() : nullptr;
    if (!inst || inst->GetData(RuinsOfAhnqiraj::TYPE_KURINNAXX) != AQ20_ACT_ENC_DONE)
        return false;

    uint32 const rajaxxState = inst->GetData(RuinsOfAhnqiraj::TYPE_RAJAXX);
    if (rajaxxState != AQ20_ACT_ENC_NOT_STARTED && rajaxxState != AQ20_ACT_ENC_FAIL)
        return false;

    std::list<Creature*> andorovs = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_GENERAL_ANDOROV, 55.0f);
    Creature* andorov = nullptr;
    for (Creature* c : andorovs)
    {
        if (!sServerFacade.IsHostileTo(bot, c) && c->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP))
        {
            andorov = c;
            break;
        }
    }

    if (!andorov)
        return false;

    if (!bot->IsWithinDistInMap(andorov, INTERACTION_DISTANCE))
    {
        if (!ai->CanMove())
            return false;

        if (!MoveNear(andorov, std::max(2.0f, INTERACTION_DISTANCE - 1.5f)))
            return MoveTo(andorov->GetMapId(), andorov->GetPositionX(), andorov->GetPositionY(), andorov->GetPositionZ());
        return true;
    }

    sServerFacade.SetFacingTo(bot, andorov);
    ObjectGuid const guid = andorov->GetObjectGuid();

    WorldPacket pHello(CMSG_GOSSIP_HELLO);
    pHello << guid;
    bot->GetSession()->HandleGossipHelloOpcode(pHello);

    if (bot->GetPlayerMenu() && bot->GetPlayerMenu()->GetGossipMenu().MenuItemCount() > 0)
    {
        uint32 selectedIndex = 0;
        GossipMenu& menu = bot->GetPlayerMenu()->GetGossipMenu();
        for (uint32 i = 0; i < menu.MenuItemCount(); ++i)
        {
            if (menu.GetItem(i).m_gOptionId == GOSSIP_OPTION_GOSSIP)
            {
                selectedIndex = i;
                break;
            }
        }

        WorldPacket pSelect(CMSG_GOSSIP_SELECT_OPTION);
        pSelect << guid;
#ifdef MANGOSBOT_ZERO
        pSelect << selectedIndex;
#else
        pSelect << menu.GetMenuId() << selectedIndex;
#endif
        pSelect << std::string();
        bot->GetSession()->HandleGossipSelectOptionOpcode(pSelect);
        bot->GetPlayerMenu()->CloseGossip();
    }

    bot->TalkedToCreature(andorov->GetEntry(), guid);
    SetDuration(1000);
    return true;
}

bool Aq20AnubisathExplodeEvacuateAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool Aq20AnubisathExplodeEvacuateAction::Execute(Event& event)
{
    std::list<Creature*> guardians = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_ANUBISATH_GUARDIAN, 30.0f);
    std::vector<WorldPosition> threats;
    for (Creature* g : guardians)
    {
        if (g->IsInCombat() && (g->GetHealthPercent() <= 12.0f || g->HasAura(RuinsOfAhnqiraj::SPELL_EXPLODE)))
            threats.emplace_back(g);
    }

    if (threats.empty())
        return false;

    WorldPosition safePos;
    if (!FindSafeAwayPoint(bot, threats, 23.0f, 0.0f, WorldPosition(bot), safePos))
        return false;

    if (MoveTo(bot->GetMapId(), safePos.getX(), safePos.getY(), safePos.getZ(), false, IsReaction(), false, true))
    {
        if (!IsReaction())
            WaitForReach(WorldPosition(bot).distance(safePos));
        return true;
    }

    return false;
}

bool Aq20AnubisathPlagueRunOutAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove() && bot->HasAura(RuinsOfAhnqiraj::SPELL_PLAGUE);
}

bool Aq20AnubisathPlagueRunOutAction::Execute(Event& event)
{
    if (!bot->HasAura(RuinsOfAhnqiraj::SPELL_PLAGUE))
        return false;

    std::vector<WorldPosition> allies;
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (bot->IsWithinDistInMap(member, 30.0f))
                allies.emplace_back(member);
        }
    }

    if (allies.empty())
        return false;

    WorldPosition anchor(bot);
    if (Creature* g = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_ANUBISATH_GUARDIAN, 60.0f))
        anchor = WorldPosition(g);

    WorldPosition safePos;
    if (!FindSafeAwayPoint(bot, allies, 12.5f, 40.0f, anchor, safePos))
        return false;

    if (MoveTo(bot->GetMapId(), safePos.getX(), safePos.getY(), safePos.getZ(), false, IsReaction(), false, true))
    {
        if (!IsReaction())
            WaitForReach(WorldPosition(bot).distance(safePos));
        return true;
    }

    return false;
}

bool Aq20AnubisathMeteorStackAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool Aq20AnubisathMeteorStackAction::Execute(Event& event)
{
    Creature* guardian = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_ANUBISATH_GUARDIAN, 60.0f);
    if (!guardian || !guardian->IsInCombat())
        return false;

    float const backAngle = guardian->GetOrientation() + M_PI_F;
    float const stackDist = std::clamp(guardian->GetCombatReach() + 4.5f, 5.0f, 8.0f);
    static constexpr float kOffsets[] = { 0.0f, 0.45f, -0.45f, 0.9f, -0.9f };
    WorldPosition const botPos(bot);

    for (float off : kOffsets)
    {
        float const angle = backAngle + off;
        float const candX = guardian->GetPositionX() + std::cos(angle) * stackDist;
        float const candY = guardian->GetPositionY() + std::sin(angle) * stackDist;
        float const candZ = ResolveGroundZ(bot, candX, candY, guardian->GetPositionZ());
        WorldPosition cand(bot->GetMapId(), candX, candY, candZ);

        if (bot->IsWithinLOS(candX, candY, candZ + bot->GetCollisionHeight()) && botPos.canPathTo(cand, bot))
        {
            if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, false, false, true))
            {
                SetDuration(std::min<uint32>(GetDuration(), 800u));
                return true;
            }
        }
    }

    return false;
}

// --- Kurinnaxx Actions ---

bool KurinnaxxDodgeSandTrapAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool KurinnaxxDodgeSandTrapAction::Execute(Event& event)
{
    std::list<GameObject*> traps = RuinsOfAhnqiraj::FindAq20GameObjects(bot, RuinsOfAhnqiraj::GO_SAND_TRAP, 30.0f);
    if (traps.empty())
        return false;

    std::vector<WorldPosition> threats;
    for (GameObject* trap : traps)
        threats.emplace_back(trap);

    WorldPosition anchor(bot);
    float maxAnchorDist = 45.0f;
    if (Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_KURINNAXX, 70.0f))
    {
        anchor = WorldPosition(boss);
        maxAnchorDist = 36.0f;
    }

    WorldPosition safePos;
    if (!FindSafeAwayPoint(bot, threats, 18.0f, maxAnchorDist, anchor, safePos))
    {
        if (!FindSafeAwayPoint(bot, threats, 18.0f, 0.0f, WorldPosition(bot), safePos))
            return false;
    }

    if (MoveTo(bot->GetMapId(), safePos.getX(), safePos.getY(), safePos.getZ(), false, IsReaction(), false, true))
    {
        if (!IsReaction())
            WaitForReach(WorldPosition(bot).distance(safePos));
        return true;
    }

    return false;
}

bool KurinnaxxTankSwapAction::isPossible()
{
    return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST) && ai->IsTank(bot);
}

bool KurinnaxxTankSwapAction::Execute(Event& event)
{
    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_KURINNAXX, 70.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    ObjectGuid const bossGuid = boss->GetObjectGuid();
    bot->SetSelectionGuid(bossGuid);
    SET_AI_VALUE(ObjectGuid, "current target", bossGuid);
    SET_AI_VALUE(ObjectGuid, "attack target", bossGuid);

    if (!boss->CanReachWithMeleeAttack(bot))
    {
        if (ai->CanMove())
            return MoveNear(boss, std::max(3.0f, boss->GetCombinedCombatReach(bot, true) - 1.5f));
        return false;
    }

    return TryTankTauntOrSnap(ai, bot, boss);
}

bool KurinnaxxFlankPositionAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool KurinnaxxFlankPositionAction::Execute(Event& event)
{
    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_KURINNAXX, 60.0f);
    if (!boss || !boss->IsInCombat() || boss->GetVictim() == bot)
        return false;

    std::list<GameObject*> traps = RuinsOfAhnqiraj::FindAq20GameObjects(bot, RuinsOfAhnqiraj::GO_SAND_TRAP, 30.0f);

    bool const meleeOrOt = (!ai->IsRanged(bot) && !ai->IsHeal(bot)) || ai->IsTank(bot);
    float const dist = meleeOrOt ? std::clamp(boss->GetCombatReach() + bot->GetCombatReach() + 1.5f, 6.0f, 11.0f) : 21.0f;
    float const side = (bot->GetGUIDLow() & 1) ? 1.0f : -1.0f;
    float const angles[] = {
        boss->GetOrientation() + side * (M_PI_F * 0.5f),
        boss->GetOrientation() - side * (M_PI_F * 0.5f),
        boss->GetOrientation() + side * (M_PI_F * 0.7f),
        boss->GetOrientation() - side * (M_PI_F * 0.7f)
    };

    WorldPosition const botPos(bot);
    for (float angle : angles)
    {
        float const candX = boss->GetPositionX() + std::cos(angle) * dist;
        float const candY = boss->GetPositionY() + std::sin(angle) * dist;
        float const candZ = ResolveGroundZ(bot, candX, candY, boss->GetPositionZ());
        WorldPosition cand(bot->GetMapId(), candX, candY, candZ);

        bool nearTrap = false;
        for (GameObject* trap : traps)
        {
            if (cand.distance(WorldPosition(trap)) < 17.0f)
            {
                nearTrap = true;
                break;
            }
        }
        if (nearTrap)
            continue;

        if (bot->IsWithinLOS(candX, candY, candZ + bot->GetCollisionHeight()) && botPos.canPathTo(cand, bot))
        {
            if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, false, false, true))
            {
                SetDuration(std::min<uint32>(GetDuration(), 800u));
                return true;
            }
        }
    }

    return false;
}

// --- Rajaxx Actions ---

bool RajaxxHealAndorovAction::isPossible()
{
    return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST) && ai->IsHeal(bot);
}

bool RajaxxHealAndorovAction::Execute(Event& event)
{
    std::list<Creature*> andorovs = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_GENERAL_ANDOROV, 50.0f);
    Creature* andorov = nullptr;
    for (Creature* c : andorovs)
    {
        if (!sServerFacade.IsHostileTo(bot, c) && c->GetHealthPercent() < 85.0f)
        {
            andorov = c;
            break;
        }
    }

    if (!andorov)
        return false;

    if (!bot->IsWithinDistInMap(andorov, 36.0f))
    {
        if (ai->CanMove())
            return MoveNear(andorov, 30.0f);
        return false;
    }

    FaceTargetImmediately(bot, andorov);
    static char const* const kHealSpells[] = {
        "flash heal", "greater heal", "heal", "power word: shield", "renew",
        "flash of light", "holy light",
        "lesser healing wave", "healing wave",
        "regrowth", "healing touch", "rejuvenation"
    };

    for (char const* spellName : kHealSpells)
    {
        if (!ai->HasSpell(spellName))
            continue;
        if (std::string(spellName) == "renew" && andorov->HasAura(139))
            continue;
        if (std::string(spellName) == "rejuvenation" && andorov->HasAura(774))
            continue;
        if (ai->CanCastSpell(spellName, andorov, 0))
        {
            uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
            if (ai->CastSpell(spellName, andorov, nullptr, false, &spellDuration))
            {
                SetDuration(spellDuration);
                return true;
            }
        }
    }

    return false;
}

bool RajaxxTargetPriorityAction::Execute(Event& event)
{
    Unit* bestOfficer = nullptr;
    float bestOfficerDist = FLT_MAX;
    Unit* rajaxx = nullptr;
    Unit* bestAdd = nullptr;
    float bestAddDist = FLT_MAX;

    std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (ObjectGuid const& guid : attackers)
    {
        Unit* u = ai->GetUnit(guid);
        if (!u || !sServerFacade.IsAlive(u) || u->HasAura(RuinsOfAhnqiraj::SPELL_SHIELD_OF_RAJAXX))
            continue;

        float const d = sServerFacade.GetDistance2d(bot, u);
        if (RuinsOfAhnqiraj::IsRajaxxOfficerEntry(u->GetEntry()))
        {
            if (d < bestOfficerDist)
            {
                bestOfficerDist = d;
                bestOfficer = u;
            }
        }
        else if (u->GetEntry() == RuinsOfAhnqiraj::NPC_RAJAXX)
        {
            rajaxx = u;
        }
        else
        {
            if (d < bestAddDist)
            {
                bestAddDist = d;
                bestAdd = u;
            }
        }
    }

    Unit* chosen = bestOfficer ? bestOfficer : (rajaxx ? rajaxx : bestAdd);
    if (!chosen)
        return false;

    ObjectGuid const chosenGuid = chosen->GetObjectGuid();
    bot->SetSelectionGuid(chosenGuid);
    SET_AI_VALUE(ObjectGuid, "current target", chosenGuid);
    SET_AI_VALUE(ObjectGuid, "attack target", chosenGuid);
    FaceTargetImmediately(bot, chosen);
    return Attack(bot, chosen);
}

bool RajaxxPurgeEnlargeAction::isPossible()
{
    return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST);
}

bool RajaxxPurgeEnlargeAction::Execute(Event& event)
{
    char const* dispelSpell = nullptr;
    if (bot->getClass() == CLASS_SHAMAN && ai->HasSpell("purge"))
        dispelSpell = "purge";
    else if (bot->getClass() == CLASS_PRIEST && ai->HasSpell("dispel magic"))
        dispelSpell = "dispel magic";

    if (!dispelSpell)
        return false;

    Unit* target = nullptr;
    std::list<Creature*> zerrans = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_COLONEL_ZERRAN, 40.0f);
    for (Creature* z : zerrans)
    {
        if (z->HasAura(RuinsOfAhnqiraj::SPELL_ENLARGE))
        {
            target = z;
            break;
        }
    }

    if (!target)
    {
        std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& guid : attackers)
        {
            Unit* u = ai->GetUnit(guid);
            if (u && sServerFacade.IsAlive(u) && u->HasAura(RuinsOfAhnqiraj::SPELL_ENLARGE))
            {
                target = u;
                break;
            }
        }
    }

    if (!target)
        return false;

    if (!bot->IsWithinDistInMap(target, 30.0f))
    {
        if (ai->CanMove())
            return MoveNear(target, 26.0f);
        return false;
    }

    FaceTargetImmediately(bot, target);
    if (ai->CanCastSpell(dispelSpell, target, 0))
    {
        uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
        if (ai->CastSpell(dispelSpell, target, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }

    return false;
}

bool RajaxxDodgeLightningCloudAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool RajaxxDodgeLightningCloudAction::Execute(Event& event)
{
    std::list<DynamicObject*> clouds = RuinsOfAhnqiraj::FindAq20DynamicObjects(bot, RuinsOfAhnqiraj::SPELL_LIGHTNING_CLOUD, 25.0f);
    if (clouds.empty())
        return false;

    std::vector<WorldPosition> threats;
    for (DynamicObject* c : clouds)
        threats.emplace_back(c);

    WorldPosition safePos;
    if (!FindSafeAwayPoint(bot, threats, 13.0f, 0.0f, WorldPosition(bot), safePos))
        return false;

    if (MoveTo(bot->GetMapId(), safePos.getX(), safePos.getY(), safePos.getZ(), false, IsReaction(), false, true))
    {
        if (!IsReaction())
            WaitForReach(WorldPosition(bot).distance(safePos));
        return true;
    }

    return false;
}

bool RajaxxWallTankAction::isPossible()
{
    return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST) && ai->IsTank(bot);
}

bool RajaxxWallTankAction::Execute(Event& event)
{
    Creature* rajaxx = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_RAJAXX, 80.0f);
    if (!rajaxx || !rajaxx->IsInCombat())
        return false;

    ObjectGuid const rajaxxGuid = rajaxx->GetObjectGuid();
    bot->SetSelectionGuid(rajaxxGuid);
    SET_AI_VALUE(ObjectGuid, "current target", rajaxxGuid);
    SET_AI_VALUE(ObjectGuid, "attack target", rajaxxGuid);

    if (rajaxx->GetVictim() != bot && RuinsOfAhnqiraj::IsPrimaryAq20Tank(ai, bot, rajaxx))
    {
        if (TryTankTauntOrSnap(ai, bot, rajaxx))
            return true;
    }

    if (!rajaxx->CanReachWithMeleeAttack(bot) || sServerFacade.GetDistance2d(bot, rajaxx) > 8.5f)
    {
        if (bot->getClass() == CLASS_WARRIOR && sServerFacade.GetDistance2d(bot, rajaxx) >= 8.0f &&
            ai->CanCastSpell(20252, rajaxx, 0))
        {
            return ai->CastSpell(20252, rajaxx);
        }
        if (bot->getClass() == CLASS_DRUID && sServerFacade.GetDistance2d(bot, rajaxx) >= 8.0f &&
            ai->CanCastSpell(16979, rajaxx, 0))
        {
            return ai->CastSpell(16979, rajaxx);
        }
        if (ai->CanMove())
            return MoveNear(rajaxx, std::max(3.0f, rajaxx->GetCombinedCombatReach(bot, true) - 1.5f));
        return false;
    }

    // Back tank against nearest ruin wall/pillar to absorb 25599 Thundercrash knockback
    if (rajaxx->GetVictim() == bot && ai->CanMove())
    {
        WorldPosition const botPos(bot);
        float const baseAngle = std::atan2(bot->GetPositionY() - rajaxx->GetPositionY(),
                                           bot->GetPositionX() - rajaxx->GetPositionX());
        if (bot->IsWithinLOS(bot->GetPositionX() + std::cos(baseAngle) * 6.0f,
                             bot->GetPositionY() + std::sin(baseAngle) * 6.0f,
                             bot->GetPositionZ() + 1.5f))
        {
            static constexpr float kDirs[] = { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.57f, -1.57f };
            for (float dAngle : kDirs)
            {
                float const angle = baseAngle + dAngle;
                float const checkWallX = bot->GetPositionX() + std::cos(angle) * 14.0f;
                float const checkWallY = bot->GetPositionY() + std::sin(angle) * 14.0f;
                if (!bot->IsWithinLOS(checkWallX, checkWallY, bot->GetPositionZ() + 1.5f))
                {
                    float const stepX = bot->GetPositionX() + std::cos(angle) * 5.0f;
                    float const stepY = bot->GetPositionY() + std::sin(angle) * 5.0f;
                    float const stepZ = ResolveGroundZ(bot, stepX, stepY, bot->GetPositionZ());
                    WorldPosition stepPos(bot->GetMapId(), stepX, stepY, stepZ);
                    if (botPos.canPathTo(stepPos, bot) &&
                        MoveTo(bot->GetMapId(), stepX, stepY, stepZ, false, false, false, true))
                    {
                        SetDuration(800u);
                        return true;
                    }
                }
            }
        }
    }

    return false;
}

// --- Moam Actions ---

bool MoamManaDrainAction::isPossible()
{
    return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST);
}

bool MoamManaDrainAction::Execute(Event& event)
{
    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_MOAM, 60.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    char const* drainSpell = nullptr;
    if (bot->getClass() == CLASS_PRIEST && ai->HasSpell("mana burn"))
        drainSpell = "mana burn";
    else if (bot->getClass() == CLASS_WARLOCK && ai->HasSpell("drain mana"))
        drainSpell = "drain mana";
    else if (bot->getClass() == CLASS_HUNTER && ai->HasSpell("viper sting"))
        drainSpell = "viper sting";

    if (!drainSpell)
        return false;

    ObjectGuid const bossGuid = boss->GetObjectGuid();
    bot->SetSelectionGuid(bossGuid);
    SET_AI_VALUE(ObjectGuid, "current target", bossGuid);

    if (!bot->IsWithinDistInMap(boss, 30.0f))
    {
        if (ai->CanMove())
            return MoveNear(boss, 26.0f);
        return false;
    }

    FaceTargetImmediately(bot, boss);
    if (ai->CanCastSpell(drainSpell, boss, 0))
    {
        uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
        if (ai->CastSpell(drainSpell, boss, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }

    return false;
}

bool MoamManaFiendsAction::Execute(Event& event)
{
    std::list<Creature*> fiends = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_MANA_FIEND, 75.0f);
    std::vector<Creature*> unbanished;
    for (Creature* f : fiends)
    {
        if (!RuinsOfAhnqiraj::IsUnitBanished(f))
            unbanished.push_back(f);
    }

    if (unbanished.empty())
        return false;

    std::sort(unbanished.begin(), unbanished.end(), [](Creature const* a, Creature const* b)
    {
        if (std::fabs(a->GetHealthPercent() - b->GetHealthPercent()) > 1.0f)
            return a->GetHealthPercent() < b->GetHealthPercent();
        return a->GetObjectGuid() < b->GetObjectGuid();
    });

    // Warlocks Banish secondary Mana Fiends when >= 2 unbanished fiends are active
    if (bot->getClass() == CLASS_WARLOCK && unbanished.size() >= 2 && ai->HasSpell("banish"))
    {
        Creature* banishTarget = unbanished.back();
        if (bot->IsWithinDistInMap(banishTarget, 30.0f) && ai->CanCastSpell("banish", banishTarget, 0))
        {
            FaceTargetImmediately(bot, banishTarget);
            uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
            if (ai->CastSpell("banish", banishTarget, nullptr, false, &spellDuration))
            {
                SetDuration(spellDuration);
                return true;
            }
        }
    }

    Creature* focus = unbanished.front();
    ObjectGuid const focusGuid = focus->GetObjectGuid();
    bot->SetSelectionGuid(focusGuid);
    SET_AI_VALUE(ObjectGuid, "current target", focusGuid);
    SET_AI_VALUE(ObjectGuid, "attack target", focusGuid);
    FaceTargetImmediately(bot, focus);
    return Attack(bot, focus);
}

// --- Buru Actions ---

bool BuruFixateKiteAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool BuruFixateKiteAction::Execute(Event& event)
{
    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_BURU, 100.0f);
    if (!boss || !boss->IsInCombat() || boss->GetVictim() != bot)
        return false;

    std::list<Creature*> eggs = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_BURU_EGG, 85.0f);
    if (eggs.empty())
    {
        std::vector<WorldPosition> threats;
        threats.emplace_back(boss);
        WorldPosition safePos;
        if (FindSafeAwayPoint(bot, threats, 16.0f, 0.0f, WorldPosition(bot), safePos))
            return MoveTo(bot->GetMapId(), safePos.getX(), safePos.getY(), safePos.getZ(), false, IsReaction(), false, true);
        return false;
    }

    // Prefer a pre-damaged egg (<= 30% HP), otherwise pick the closest egg
    Creature* bestEgg = nullptr;
    float bestScore = FLT_MAX;
    for (Creature* egg : eggs)
    {
        float score = sServerFacade.GetDistance2d(bot, egg);
        if (egg->GetHealthPercent() <= 30.0f)
            score -= 25.0f;
        if (score < bestScore)
        {
            bestScore = score;
            bestEgg = egg;
        }
    }

    if (!bestEgg)
        return false;

    // Position on the far side of the egg from Buru so Buru walks over the egg (<= 10y)
    float const bossToEggAngle = std::atan2(bestEgg->GetPositionY() - boss->GetPositionY(),
                                            bestEgg->GetPositionX() - boss->GetPositionX());
    float const orbitAngles[] = {
        bossToEggAngle,
        bossToEggAngle + 0.55f,
        bossToEggAngle - 0.55f,
        bossToEggAngle + 1.1f,
        bossToEggAngle - 1.1f
    };

    float const eggStandOff = (sServerFacade.GetDistance2d(bot, boss) < 12.0f) ? 10.0f : 6.0f;
    WorldPosition const botPos(bot);

    for (float angle : orbitAngles)
    {
        float const candX = bestEgg->GetPositionX() + std::cos(angle) * eggStandOff;
        float const candY = bestEgg->GetPositionY() + std::sin(angle) * eggStandOff;
        float const candZ = ResolveGroundZ(bot, candX, candY, bestEgg->GetPositionZ());
        WorldPosition cand(bot->GetMapId(), candX, candY, candZ);

        if (cand.distance(WorldPosition(boss)) < 9.0f && sServerFacade.GetDistance2d(bot, boss) < 12.0f)
            continue;

        if (botPos.canPathTo(cand, bot))
        {
            if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, IsReaction(), false, true))
            {
                SetDuration(700u);
                return true;
            }
        }
    }

    return false;
}

bool BuruTargetPriorityAction::Execute(Event& event)
{
    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_BURU, 100.0f);
    if (!boss)
        return false;

    auto recallPetOffPhase1 = [&]()
    {
        if (Pet* pet = bot->GetPet())
        {
            if (pet->IsInWorld() && sServerFacade.IsAlive(pet))
            {
                pet->AttackStop(true, true);
                if (pet->AI())
                    pet->AI()->SetReactState(REACT_PASSIVE);
                if (CharmInfo* charmInfo = pet->GetCharmInfo())
                {
                    charmInfo->SetIsRetreating(true);
                    charmInfo->SetCommandState(COMMAND_FOLLOW);
                }
                pet->GetMotionMaster()->Clear(false, true);
                pet->GetMotionMaster()->MoveFollow(bot, PET_FOLLOW_DIST, PET_FOLLOW_ANGLE);
            }
        }
    };

    auto restorePetForCombat = [&]()
    {
        if (Pet* pet = bot->GetPet())
        {
            if (pet->IsInWorld() && sServerFacade.IsAlive(pet))
            {
                if (pet->AI() && pet->AI()->HasReactState(REACT_PASSIVE))
                    pet->AI()->SetReactState(REACT_DEFENSIVE);
                if (CharmInfo* charmInfo = pet->GetCharmInfo())
                    charmInfo->SetIsRetreating(false);
            }
        }
    };

    // 1. Kill spawned Hive'Zara Hatchlings (15521) immediately
    std::list<Creature*> hatchlings = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_BURU_HATCHLING, 70.0f);
    if (!hatchlings.empty())
    {
        Creature* closest = nullptr;
        float bestDist = FLT_MAX;
        for (Creature* h : hatchlings)
        {
            float const d = sServerFacade.GetDistance2d(bot, h);
            if (d < bestDist)
            {
                bestDist = d;
                closest = h;
            }
        }
        if (closest)
        {
            restorePetForCombat();
            ObjectGuid const guid = closest->GetObjectGuid();
            bot->SetSelectionGuid(guid);
            SET_AI_VALUE(ObjectGuid, "current target", guid);
            SET_AI_VALUE(ObjectGuid, "attack target", guid);
            return Attack(bot, closest);
        }
    }

    // 2. Phase 1: never auto-attack Buru; select Buru Egg nearest Buru (detonate <= 12y, or hold <= 10% until Buru <= 12y)
    bool const phase1 = boss->GetHealthPercent() >= 20.0f && !boss->HasAura(RuinsOfAhnqiraj::SPELL_BURU_TRANSFORM);
    if (phase1)
    {
        if (bot->GetVictim() && bot->GetVictim()->GetEntry() == RuinsOfAhnqiraj::NPC_BURU)
        {
            bot->AttackStop();
            bot->InterruptSpell(CURRENT_AUTOREPEAT_SPELL);
        }

        if (Pet* pet = bot->GetPet())
        {
            if (pet->IsInWorld() && sServerFacade.IsAlive(pet) && pet->GetVictim() &&
                pet->GetVictim()->GetEntry() == RuinsOfAhnqiraj::NPC_BURU)
            {
                recallPetOffPhase1();
            }
        }

        std::list<Creature*> eggs = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_BURU_EGG, 80.0f);
        Creature* bestEgg = nullptr;
        float bestScore = FLT_MAX;

        for (Creature* egg : eggs)
        {
            float const distToBoss = boss->GetDistance(egg);
            // Ready-to-detonate egg with Buru in blast radius gets highest priority
            if (distToBoss <= 12.0f)
            {
                bestEgg = egg;
                break;
            }

            // Otherwise prefer eggs > 10% HP closest to Buru
            float score = distToBoss;
            if (egg->GetHealthPercent() <= 10.0f)
                score += 100.0f;
            if (score < bestScore)
            {
                bestScore = score;
                bestEgg = egg;
            }
        }

        if (bestEgg)
        {
            // Hold <= 10% HP egg until Buru arrives within <= 12y: stop auto-attack and pull pets off
            if (bestEgg->GetHealthPercent() <= 10.0f && boss->GetDistance(bestEgg) > 12.0f)
            {
                bot->AttackStop();
                bot->InterruptSpell(CURRENT_AUTOREPEAT_SPELL);
                recallPetOffPhase1();
                ObjectGuid const guid = bestEgg->GetObjectGuid();
                bot->SetSelectionGuid(guid);
                SET_AI_VALUE(ObjectGuid, "current target", guid);
                SET_AI_VALUE(ObjectGuid, "attack target", ObjectGuid());
                SetDuration(500u);
                return true;
            }

            restorePetForCombat();
            ObjectGuid const guid = bestEgg->GetObjectGuid();
            bot->SetSelectionGuid(guid);
            SET_AI_VALUE(ObjectGuid, "current target", guid);
            SET_AI_VALUE(ObjectGuid, "attack target", guid);
            return Attack(bot, bestEgg);
        }
        return false;
    }

    // 3. Phase 2: full burn on Buru
    restorePetForCombat();
    ObjectGuid const bossGuid = boss->GetObjectGuid();
    bot->SetSelectionGuid(bossGuid);
    SET_AI_VALUE(ObjectGuid, "current target", bossGuid);
    SET_AI_VALUE(ObjectGuid, "attack target", bossGuid);
    return Attack(bot, boss);
}

bool BuruCreepingPlagueSpreadAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool BuruCreepingPlagueSpreadAction::Execute(Event& event)
{
    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_BURU, 60.0f);
    if (!boss || boss->GetVictim() == bot)
        return false;

    std::vector<WorldPosition> threats;
    threats.emplace_back(boss);
    WorldPosition safePos;
    if (!FindSafeAwayPoint(bot, threats, 16.0f, 34.0f, WorldPosition(boss), safePos))
        return false;

    return MoveTo(bot->GetMapId(), safePos.getX(), safePos.getY(), safePos.getZ(), false, false, false, true);
}

// --- Ayamiss Actions ---

bool AyamissLarvaFocusAction::Execute(Event& event)
{
    std::list<Creature*> larvae = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_LARVA, 100.0f);
    if (larvae.empty())
        return false;

    Creature* target = larvae.front();
    float bestDist = sServerFacade.GetDistance2d(bot, target);
    for (Creature* l : larvae)
    {
        float const d = sServerFacade.GetDistance2d(bot, l);
        if (d < bestDist)
        {
            bestDist = d;
            target = l;
        }
    }

    ObjectGuid const guid = target->GetObjectGuid();
    bot->SetSelectionGuid(guid);
    SET_AI_VALUE(ObjectGuid, "current target", guid);
    SET_AI_VALUE(ObjectGuid, "attack target", guid);
    FaceTargetImmediately(bot, target);

    // Apply immediate CC/snare if ready to stop Larva reaching paralyzed altar player (25721 Feed)
    static char const* const kSnareSpells[] = {
        "hammer of justice", "kidney shot", "cheap shot", "concussive shot",
        "frostbolt", "frost shock", "earthbind totem", "hamstring", "wing clip", "mind flay"
    };
    for (char const* spellName : kSnareSpells)
    {
        if (ai->HasSpell(spellName) && ai->CanCastSpell(spellName, target, 0))
        {
            ai->CastSpell(spellName, target);
            break;
        }
    }

    return Attack(bot, target);
}

bool AyamissNrTankSoakAction::isPossible()
{
    return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST) && ai->IsTank(bot);
}

bool AyamissNrTankSoakAction::Execute(Event& event)
{
    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_AYAMISS, 90.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    ObjectGuid const bossGuid = boss->GetObjectGuid();
    bot->SetSelectionGuid(bossGuid);
    SET_AI_VALUE(ObjectGuid, "current target", bossGuid);
    SET_AI_VALUE(ObjectGuid, "attack target", bossGuid);

    if (sServerFacade.GetDistance2d(bot, boss) > 26.0f && ai->CanMove())
        return MoveNear(boss, 20.0f);

    FaceTargetImmediately(bot, boss);
    static char const* const kRangedThreat[] = {
        "faerie fire (feral)", "moonfire", "judgement", "exorcism"
    };
    for (char const* spellName : kRangedThreat)
    {
        if (ai->HasSpell(spellName) && ai->CanCastSpell(spellName, boss, 0))
        {
            uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
            if (ai->CastSpell(spellName, boss, nullptr, false, &spellDuration))
            {
                SetDuration(spellDuration);
                return true;
            }
        }
    }

    if (Item const* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED))
    {
        if (ItemPrototype const* proto = ranged->GetProto())
        {
            char const* shootSpell = nullptr;
            switch (proto->SubClass)
            {
                case ITEM_SUBCLASS_WEAPON_BOW:      shootSpell = "shoot bow"; break;
                case ITEM_SUBCLASS_WEAPON_GUN:      shootSpell = "shoot gun"; break;
                case ITEM_SUBCLASS_WEAPON_CROSSBOW: shootSpell = "shoot crossbow"; break;
                case ITEM_SUBCLASS_WEAPON_THROWN:   shootSpell = "throw"; break;
                case ITEM_SUBCLASS_WEAPON_WAND:     shootSpell = "shoot"; break;
                default: break;
            }
            if (shootSpell && ai->CanCastSpell(shootSpell, boss, 0))
            {
                uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
                if (ai->CastSpell(shootSpell, boss, nullptr, false, &spellDuration))
                {
                    SetDuration(spellDuration);
                    return true;
                }
            }
        }
    }

    return ai->DoSpecificAction("shoot", event, true);
}

bool AyamissSwarmerAoeAction::Execute(Event& event)
{
    std::list<Creature*> hornets = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_HORNET, 60.0f);
    Creature* chosen = nullptr;
    for (Creature* h : hornets)
    {
        if (h->IsInCombat())
        {
            chosen = h;
            break;
        }
    }

    if (!chosen)
    {
        std::list<Creature*> swarmers = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_SWARMER, 60.0f);
        float bestDist = FLT_MAX;
        for (Creature* s : swarmers)
        {
            if (!s->IsInCombat())
                continue;
            float const d = sServerFacade.GetDistance2d(bot, s);
            if (d < bestDist)
            {
                bestDist = d;
                chosen = s;
            }
        }
    }

    if (!chosen)
        return false;

    ObjectGuid const guid = chosen->GetObjectGuid();
    bot->SetSelectionGuid(guid);
    SET_AI_VALUE(ObjectGuid, "current target", guid);
    SET_AI_VALUE(ObjectGuid, "attack target", guid);
    return Attack(bot, chosen);
}

// --- Ossirian Actions ---

bool OssirianDodgeVortexAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool OssirianDodgeVortexAction::Execute(Event& event)
{
    std::list<Creature*> vortices = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_SAND_VORTEX, 20.0f);
    if (vortices.empty())
        return false;

    std::vector<WorldPosition> threats;
    for (Creature* v : vortices)
        threats.emplace_back(v);

    WorldPosition safePos;
    if (!FindSafeAwayPoint(bot, threats, 14.0f, 0.0f, WorldPosition(bot), safePos))
        return false;

    if (MoveTo(bot->GetMapId(), safePos.getX(), safePos.getY(), safePos.getZ(), false, IsReaction(), false, true))
    {
        if (!IsReaction())
            WaitForReach(WorldPosition(bot).distance(safePos));
        return true;
    }

    return false;
}

bool OssirianClickCrystalAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool OssirianClickCrystalAction::Execute(Event& event)
{
    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_OSSIRIAN, 100.0f);
    if (!boss || !boss->IsInCombat() || !boss->HasAura(RuinsOfAhnqiraj::SPELL_SUPREME))
        return false;

    std::list<GameObject*> crystals = RuinsOfAhnqiraj::FindAq20GameObjects(bot, RuinsOfAhnqiraj::GO_OSSIRIAN_CRYSTAL, 50.0f);
    GameObject* targetCrystal = nullptr;
    float bestDist = FLT_MAX;

    for (GameObject* crystal : crystals)
    {
        if (crystal->GetGoState() != GO_STATE_READY)
            continue;

        // Strict <= 22.0f yard check before moving/clicking
        if (!boss->IsWithinDistInMap(crystal, 22.0f))
            continue;

        float const d = sServerFacade.GetDistance2d(bot, crystal);
        if (d < bestDist)
        {
            bestDist = d;
            targetCrystal = crystal;
        }
    }

    if (!targetCrystal)
        return false;

    if (!bot->IsWithinDistInMap(targetCrystal, INTERACTION_DISTANCE))
    {
        return MoveNear(targetCrystal, std::max(2.0f, INTERACTION_DISTANCE - 1.5f));
    }

    // Final safety check before consuming the crystal
    if (!boss->HasAura(RuinsOfAhnqiraj::SPELL_SUPREME) || !boss->IsWithinDistInMap(targetCrystal, 22.0f))
        return false;

    sServerFacade.SetFacingTo(bot, targetCrystal);
    std::unique_ptr<WorldPacket> packet(new WorldPacket(CMSG_GAMEOBJ_USE));
    *packet << targetCrystal->GetObjectGuid();
    bot->GetSession()->QueuePacket(std::move(packet));
    SetDuration(sPlayerbotAIConfig.globalCoolDown);
    return true;
}

bool OssirianKiteCrystalAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove() && ai->IsTank(bot);
}

bool OssirianKiteCrystalAction::Execute(Event& event)
{
    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_OSSIRIAN, 90.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    std::list<GameObject*> crystals = RuinsOfAhnqiraj::FindAq20GameObjects(bot, RuinsOfAhnqiraj::GO_OSSIRIAN_CRYSTAL, 120.0f);
    GameObject* nearestCrystal = nullptr;
    float bestDist = FLT_MAX;

    for (GameObject* crystal : crystals)
    {
        if (crystal->GetGoState() != GO_STATE_READY)
            continue;

        float const d = boss->GetDistance(crystal);
        if (d < bestDist)
        {
            bestDist = d;
            nearestCrystal = crystal;
        }
    }

    if (!nearestCrystal)
        return false;

    // Position tank slightly beyond crystal relative to Ossirian so boss walks within <= 18y of crystal
    float const angle = std::atan2(nearestCrystal->GetPositionY() - boss->GetPositionY(),
                                   nearestCrystal->GetPositionX() - boss->GetPositionX());
    float const targetX = nearestCrystal->GetPositionX() + std::cos(angle) * 8.0f;
    float const targetY = nearestCrystal->GetPositionY() + std::sin(angle) * 8.0f;
    float const targetZ = ResolveGroundZ(bot, targetX, targetY, nearestCrystal->GetPositionZ());
    WorldPosition const targetPos(bot->GetMapId(), targetX, targetY, targetZ);

    if (WorldPosition(bot).canPathTo(targetPos, bot) &&
        MoveTo(bot->GetMapId(), targetX, targetY, targetZ, false, false, false, true))
    {
        SetDuration(800u);
        return true;
    }

    return MoveNear(nearestCrystal, 6.0f);
}

bool OssirianOtPickupAction::isPossible()
{
    return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST) && ai->IsTank(bot);
}

bool OssirianOtPickupAction::Execute(Event& event)
{
    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_OSSIRIAN, 80.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    ObjectGuid const bossGuid = boss->GetObjectGuid();
    bot->SetSelectionGuid(bossGuid);
    SET_AI_VALUE(ObjectGuid, "current target", bossGuid);
    SET_AI_VALUE(ObjectGuid, "attack target", bossGuid);

    if (!boss->CanReachWithMeleeAttack(bot))
    {
        if (ai->CanMove())
            return MoveNear(boss, std::max(3.0f, boss->GetCombinedCombatReach(bot, true) - 1.5f));
        return false;
    }

    return TryTankTauntOrSnap(ai, bot, boss);
}

bool OssirianDecurseAction::isPossible()
{
    return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST);
}

bool OssirianDecurseAction::Execute(Event& event)
{
    char const* decurseSpell = nullptr;
    float maxRange = 30.0f;
    if (bot->getClass() == CLASS_MAGE && ai->HasSpell("remove lesser curse"))
        decurseSpell = "remove lesser curse";
    else if (bot->getClass() == CLASS_DRUID && ai->HasSpell("remove curse"))
    {
        decurseSpell = "remove curse";
        maxRange = 40.0f;
    }

    if (!decurseSpell)
        return false;

    Player* bestTarget = nullptr;
    int bestScore = -1;

    auto consider = [&](Player* candidate)
    {
        if (!candidate || !candidate->IsInWorld() || candidate->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(candidate))
            return;
        if (!candidate->HasAura(RuinsOfAhnqiraj::SPELL_CURSE_OF_TONGUES))
            return;
        if (!bot->IsWithinDistInMap(candidate, maxRange + 10.0f))
            return;

        int score = 10;
        if (PlayerbotAI::IsHeal(candidate))
            score += 100;
        else if (candidate->getClass() == CLASS_MAGE || candidate->getClass() == CLASS_WARLOCK ||
                 candidate->getClass() == CLASS_PRIEST || candidate->getClass() == CLASS_DRUID ||
                 candidate->getClass() == CLASS_SHAMAN)
            score += 50;

        if (candidate == bot)
            score += 15;
        if (bot->IsWithinDistInMap(candidate, maxRange))
            score += 20;

        if (score > bestScore)
        {
            bestScore = score;
            bestTarget = candidate;
        }
    };

    consider(bot);
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            consider(ref->getSource());
    }

    if (!bestTarget)
        return false;

    if (!bot->IsWithinDistInMap(bestTarget, maxRange))
    {
        if (ai->CanMove())
            return MoveNear(bestTarget, maxRange - 4.0f);
        return false;
    }

    FaceTargetImmediately(bot, bestTarget);
    if (ai->CanCastSpell(decurseSpell, bestTarget, 0))
    {
        uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
        if (ai->CastSpell(decurseSpell, bestTarget, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }

    return false;
}

bool OssirianWeaknessCastAction::isPossible()
{
    return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST);
}

bool OssirianWeaknessCastAction::Execute(Event& event)
{
    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_OSSIRIAN, 50.0f);
    if (!boss || !boss->IsInCombat() || boss->HasAura(RuinsOfAhnqiraj::SPELL_SUPREME))
        return false;

    uint32 const weaknessMask = RuinsOfAhnqiraj::GetOssirianWeaknessSchoolMask(boss);
    if (!weaknessMask)
        return false;

    ObjectGuid const bossGuid = boss->GetObjectGuid();
    bot->SetSelectionGuid(bossGuid);
    SET_AI_VALUE(ObjectGuid, "current target", bossGuid);

    if (!bot->IsWithinDistInMap(boss, 30.0f))
    {
        if (ai->CanMove())
            return MoveNear(boss, 26.0f);
        return false;
    }

    FaceTargetImmediately(bot, boss);

    auto tryCast = [&](char const* spellName) -> bool
    {
        if (!ai->HasSpell(spellName) || !ai->CanCastSpell(spellName, boss, 0))
            return false;

        uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
        if (ai->CastSpell(spellName, boss, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
        return false;
    };

    if (weaknessMask & SPELL_SCHOOL_MASK_FIRE)
    {
        if (tryCast("fire blast") || tryCast("scorch") || tryCast("fireball") ||
            tryCast("searing pain") || tryCast("immolate") || tryCast("flame shock"))
            return true;
    }
    if (weaknessMask & SPELL_SCHOOL_MASK_FROST)
    {
        if (tryCast("frostbolt") || tryCast("cone of cold") || tryCast("frost shock"))
            return true;
    }
    if (weaknessMask & SPELL_SCHOOL_MASK_NATURE)
    {
        if (tryCast("chain lightning") || tryCast("lightning bolt") || tryCast("earth shock") ||
            tryCast("wrath") || tryCast("insect swarm") || tryCast("moonfire"))
            return true;
    }
    if (weaknessMask & SPELL_SCHOOL_MASK_ARCANE)
    {
        if (tryCast("arcane missiles") || tryCast("starfire") || tryCast("moonfire"))
            return true;
    }
    if (weaknessMask & SPELL_SCHOOL_MASK_SHADOW)
    {
        if (tryCast("mind blast") || tryCast("mind flay") || tryCast("shadow word: pain") ||
            tryCast("shadow bolt") || tryCast("corruption"))
            return true;
    }

    return false;
}

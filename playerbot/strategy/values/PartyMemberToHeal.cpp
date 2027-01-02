
#include "playerbot/playerbot.h"
#include "PartyMemberToHeal.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/LootObjectStack.h"
#include "Maps/BotSenseState.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"
#include "BattleGround/BattleGround.h"
#include "BattleGround/BattleGroundAV.h"
#include <algorithm>
#include <cmath>

using namespace ai;

class IsTargetOfHealingSpell : public SpellEntryPredicate
{
public:
    virtual bool Check(SpellEntry const* spell) 
    {
        return PlayerbotAI::IsHealSpell(spell);
    }
};

uint32 getIncomingdamage(Unit const* pTarget)
{
    uint32 damage = 0;
    for (auto const& pAttacker : pTarget->getAttackers())
        if (pAttacker->CanReachWithMeleeAttack(pTarget))
            damage += uint32((pAttacker->GetFloatValue(UNIT_FIELD_MINDAMAGE) + pAttacker->GetFloatValue(UNIT_FIELD_MAXDAMAGE)) / 2);

    return damage;
}

bool compareByHealth(const Unit *u1, const Unit *u2)
{
    return u1->GetHealthPercent() < u2->GetHealthPercent();
}

bool compareByHealthPct(const Unit* u1, const Unit* u2, bool incomingDamage = false)
{
    float max1 = u1->GetMaxHealth() ? float(u1->GetMaxHealth()) : 1.0f;
    float max2 = u2->GetMaxHealth() ? float(u2->GetMaxHealth()) : 1.0f;
    float cur1 = float(u1->GetHealth());
    float cur2 = float(u2->GetHealth());
    if (incomingDamage)
    {
        uint32 inc1 = getIncomingdamage(u1);
        uint32 inc2 = getIncomingdamage(u2);
        cur1 = cur1 > inc1 ? (cur1 - inc1) : 0.0f;
        cur2 = cur2 > inc2 ? (cur2 - inc2) : 0.0f;
    }
    return (cur1 / max1) < (cur2 / max2);
}

bool compareByMissingHealth(const Unit* u1, const Unit* u2, bool incomingDamage = false)
{
    uint32 hp1 = u1->GetHealth() - (incomingDamage ? getIncomingdamage(u1) : 0);
    uint32 hpmax1 = u1->GetMaxHealth();
    uint32 hp2 = u2->GetHealth() - (incomingDamage ? getIncomingdamage(u2) : 0);
    uint32 hpmax2 = u2->GetMaxHealth();
    return (hpmax1 - hp1) > (hpmax2 - hp2);
}

ObjectGuid PartyMemberToHeal::Calculate()
{
    std::vector<Unit*> needHeals;
    std::vector<Unit*> tankTargets;
    if (bot->GetSelectionGuid())
    {
        Unit* target = ai->GetUnit(bot->GetSelectionGuid());
        if (target &&
            target->GetObjectGuid() != bot->GetObjectGuid() && 
            sServerFacade.IsFriendlyTo(bot, target) &&
            target->GetHealthPercent() < 100 && 
            Check(target))
        {
            needHeals.push_back(target);
        }
    }

    if (GuidPosition rpgTarget = AI_VALUE(GuidPosition, "rpg target"))
    {
        Unit* target = rpgTarget.GetCreature(bot->GetInstanceId());
        if (target && sServerFacade.IsFriendlyTo(bot, target) && target->GetHealthPercent() < 100)
        {
            LootObject loot = AI_VALUE(LootObject, "loot target");

            if (!loot.IsLootPossible(bot))
            {

                needHeals.push_back(target);
            }
        }
    }

    // Epic AV Phase 2: Allow bot healers in AV to heal friendly Elemental Lords (Ivus/Lokholar)
    // and Elemental Summoners (Renferal/Thurloga during escort/ritual) when below 85% HP.
    if (bot->InBattleGround() && sPlayerbotAIConfig.avEpicTactics)
    {
        BattleGround* bg = bot->GetBattleGround();
        if (bg && bg->GetStatus() == STATUS_IN_PROGRESS && bg->GetTypeId() == BATTLEGROUND_AV)
        {
            BattleGroundAV const* avBg = static_cast<BattleGroundAV const*>(bg);
            PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
            AVElementalState const elemState = avBg->GetElementalState(teamIdx);

            auto tryAddAvElementalAlly = [&](ObjectGuid const& guid, uint32 expectedEntryA, uint32 expectedEntryH)
            {
                if (guid.IsEmpty())
                    return;

                Creature* npc = bot->GetMap()->GetCreature(guid);
                if (!npc || !npc->IsInWorld() || !sServerFacade.IsAlive(npc))
                    return;

                uint32 const entry = npc->GetEntry();
                if (entry != expectedEntryA && entry != expectedEntryH)
                    return;

                if (!sServerFacade.IsFriendlyTo(bot, npc))
                    return;

                if (npc->GetHealthPercent() >= 85.0f)
                    return;

                if (npc->GetMaxNegativeAuraModifier(SPELL_AURA_MOD_HEALING_PCT) <= -100)
                    return;

                float const maxHealDist = std::max(45.0f, ai->GetRange("heal") * 0.5f);
                if (!bot->IsWithinCombatDistInMap(npc, maxHealDist))
                    return;

                if (!sServerFacade.IsWithinLOSInMap(bot, npc))
                    return;

                if (std::find(needHeals.begin(), needHeals.end(), static_cast<Unit*>(npc)) == needHeals.end())
                    needHeals.push_back(npc);
            };

            if (elemState == ELEM_SUMMONED_STAGING || elemState == ELEM_MARCHING)
            {
                tryAddAvElementalAlly(avBg->GetElementalBossGuid(teamIdx), BG_AV_NPC_IVUS_FOREST_LORD, BG_AV_NPC_LOKHOLAR_ICE_LORD);
            }
            else if (elemState == ELEM_ESCORTING || elemState == ELEM_RITUAL_READY)
            {
                tryAddAvElementalAlly(avBg->GetElementalSummonerGuid(teamIdx), BG_AV_NPC_ARCH_DRUID_RENFERAL, BG_AV_NPC_PRIMALIST_THURLOGA);
            }

            // Epic AV Phase 3: Allow bot healers to heal escaping friendly Wing Commanders during WC_ESCORTING
            static uint32 const allyWcEntries[3]  = { BG_AV_NPC_WC_SLIDORE, BG_AV_NPC_WC_VIPORE, BG_AV_NPC_WC_ICHMAN };
            static uint32 const hordeWcEntries[3] = { BG_AV_NPC_WC_GUSE, BG_AV_NPC_WC_JEZTOR, BG_AV_NPC_WC_MULVERICK };
            for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
            {
                if (avBg->GetWingCommanderState(teamIdx, wcIdx) == WC_ESCORTING)
                    tryAddAvElementalAlly(avBg->GetWingCommanderGuid(teamIdx, wcIdx), allyWcEntries[wcIdx], hordeWcEntries[wcIdx]);
            }
        }
    }

    const std::vector<Player*> partyMembers = GetPartyMembers();
    if (partyMembers.empty() && needHeals.empty())
    {
        return ObjectGuid();
    }

    SquadBlackboard* squad = ai->GetSquadBlackboard();
    bool const preHealing = ai->HasStrategy("preheal", BotState::BOT_STATE_COMBAT);

    if (!partyMembers.empty() || !needHeals.empty())
    {
        IsTargetOfHealingSpell predicate;
        for (Player* player : partyMembers)
        {
            if (!Check(player) || !sServerFacade.IsAlive(player))
            {
                continue;
            }

            bool isTank = (squad && squad->GetTankSlotIndex(player->GetObjectGuid()) >= 0) || ai->IsTank(player);

            // do not heal dueling members
            if (player->duel && player->duel->opponent)
            {
                continue;
            }

            // do not heal if they will not receive healing due to debuff
            if (player->GetMaxNegativeAuraModifier(SPELL_AURA_MOD_HEALING_PCT) <= -100)
                continue;

            uint32 incomingDamage = 0;
            if (preHealing)
                incomingDamage = getIncomingdamage(player);

            uint32 const maxHp = std::max(1u, player->GetMaxHealth());
            uint32 effHealth = player->GetHealth() > incomingDamage ? (player->GetHealth() - incomingDamage) : 0;
            uint8 health = uint8((effHealth * 100.0f) / maxHp);
            bool const isBgFlagCarrier = player->HasAura(23333) || player->HasAura(23335) || player->HasAura(34976);
            bool shouldAdd = false;
            if (isBgFlagCarrier && health < 100)
            {
                shouldAdd = true;
            }
            else if (health < sPlayerbotAIConfig.almostFullHealth)
            {
                if (squad)
                {
                    uint32 const incHeal = squad->GetIncomingHealAmount(player->GetObjectGuid(), bot->GetObjectGuid());
                    uint64 const projectedHp = uint64(effHealth) + uint64(incHeal);
                    float const effPctWithInc = std::min(100.0f, (float(projectedHp) * 100.0f) / float(maxHp));
                    shouldAdd = isTank || effPctWithInc < 95.0f || health < sPlayerbotAIConfig.criticalHealth;
                }
                else
                {
                    shouldAdd = isTank || !IsTargetOfSpellCast(player, predicate) || health < sPlayerbotAIConfig.criticalHealth;
                }
            }
            if (shouldAdd)
            {
                needHeals.push_back(player);
            }

            Pet* pet = player->GetPet();
            // Pets go through the same range and line of sight check as their owners.
            if (pet && CanHealPet(pet) && Check(pet))
            {
                uint8 petHealth = pet->GetHealthPercent();
                if (petHealth < sPlayerbotAIConfig.almostFullHealth && (!IsTargetOfSpellCast(pet, predicate) || petHealth < sPlayerbotAIConfig.criticalHealth))
                {
                    needHeals.push_back(pet);
                }
            }

            if (sPlayerbotAIConfig.classicRaidMechanics)
            {
                if (Unit* charm = player->GetCharm())
                {
                    if (charm->IsAlive() && !sServerFacade.IsHostileTo(bot, charm) && Check(charm))
                    {
                        uint8 const charmHealth = charm->GetHealthPercent();
                        if (charmHealth < sPlayerbotAIConfig.almostFullHealth &&
                            (!IsTargetOfSpellCast(charm, predicate) || charmHealth < sPlayerbotAIConfig.criticalHealth))
                        {
                            needHeals.push_back(charm);
                        }

                        uint32 const charmEntry = charm->GetEntry();
                        if ((charmEntry == 16803 || charmEntry == 12435) && bot->IsInGroup(player))
                        {
                            tankTargets.push_back(charm);
                        }
                    }
                }
            }

            if (isTank && bot->IsInGroup(player))
            {
                tankTargets.push_back(player);
            }
        }
    }

    if (sPlayerbotAIConfig.classicRaidMechanics && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 509)
    {
        IsTargetOfHealingSpell andorovPred;
        std::list<Unit*> andorovList;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, 15471, sPlayerbotAIConfig.sightDistance);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(andorovList, u_check);
        Cell::VisitAllObjects(bot, searcher, sPlayerbotAIConfig.sightDistance, ai::IsInParallelBotSense());
        for (Unit* u : andorovList)
        {
            if (u && u->IsAlive() && u->IsInCombat() && !sServerFacade.IsHostileTo(bot, u) && Check(u))
            {
                uint8 const hPct = u->GetHealthPercent();
                if (hPct < sPlayerbotAIConfig.almostFullHealth &&
                    (!IsTargetOfSpellCast(u, andorovPred) || hPct < sPlayerbotAIConfig.criticalHealth))
                {
                    needHeals.push_back(u);
                }
            }
        }
    }

    if (needHeals.empty() && tankTargets.empty())
    {
        return ObjectGuid();
    }

    bool const usingTankFallback = needHeals.empty() && !tankTargets.empty();
    if (usingTankFallback)
    {
        needHeals = tankTargets;
    }

    auto isFlagCarrier = [](Unit const* u) -> bool
    {
        return u && (u->HasAura(23333) || u->HasAura(23335) || u->HasAura(34976));
    };

    if (squad)
    {
        struct HealCandidate
        {
            Unit* unit = nullptr;
            uint8 bucket = 255;
            float curHpPct = 100.0f;
            float effHpPct = 100.0f;
            uint8 incHealers = 0;
            int8 tankSlot = -1;
            bool isTank = false;
            bool isFlagCarrier = false;
        };

        SquadHealerRole const myRole = squad->GetHealerRole(bot->GetObjectGuid());
        bool const inRaid = bot->GetGroup() && bot->GetGroup()->IsRaidGroup();
        float const tankDutyThreshold = inRaid ? 92.0f : 85.0f;

        auto buildCandidate = [&](Unit* u) -> HealCandidate
        {
            HealCandidate c;
            c.unit = u;
            uint32 const maxHp = std::max(1u, u->GetMaxHealth());
            uint32 const curHp = u->GetHealth();
            uint32 const incDmg = preHealing ? getIncomingdamage(u) : 0u;
            uint32 const incHeal = squad->GetIncomingHealAmount(u->GetObjectGuid(), bot->GetObjectGuid());
            c.incHealers = squad->GetIncomingHealerCount(u->GetObjectGuid(), bot->GetObjectGuid());
            uint64 const projectedHp = (uint64(curHp) + uint64(incHeal) > uint64(incDmg))
                ? (uint64(curHp) + uint64(incHeal) - uint64(incDmg))
                : 0ull;
            c.curHpPct = std::min(100.0f, (float(curHp) * 100.0f) / float(maxHp));
            c.effHpPct = std::min(100.0f, (float(projectedHp) * 100.0f) / float(maxHp));
            c.isFlagCarrier = isFlagCarrier(u);
            if (u->IsPlayer())
            {
                c.tankSlot = squad->GetTankSlotIndex(u->GetObjectGuid());
                c.isTank = (c.tankSlot >= 0) || ai->IsTank(static_cast<Player*>(u));
            }
            else if (u->GetEntry() == 16803 || u->GetEntry() == 12435)
            {
                c.isTank = true;
            }
            return c;
        };

        if (usingTankFallback)
        {
            HealCandidate best;
            for (Unit* u : needHeals)
            {
                if (!u)
                    continue;
                HealCandidate c = buildCandidate(u);
                if (!best.unit ||
                    (c.effHpPct + 1.0f < best.effHpPct) ||
                    (std::abs(c.effHpPct - best.effHpPct) <= 1.0f && c.tankSlot == 0 && best.tankSlot != 0))
                {
                    best = c;
                }
            }
            return best.unit ? best.unit->GetObjectGuid() : ObjectGuid();
        }

        // BG flag carriers below almostFullHealth always take top priority.
        HealCandidate bestFc;
        for (Unit* u : needHeals)
        {
            if (u && isFlagCarrier(u) && u->GetHealthPercent() < sPlayerbotAIConfig.almostFullHealth)
            {
                HealCandidate c = buildCandidate(u);
                if (!bestFc.unit || c.effHpPct < bestFc.effHpPct)
                    bestFc = c;
            }
        }
        if (bestFc.unit)
            return bestFc.unit->GetObjectGuid();

        HealCandidate best;
        for (Unit* u : needHeals)
        {
            if (!u)
                continue;

            HealCandidate c = buildCandidate(u);

            // Skip non-tank targets already topped off by incoming heals.
            if (!c.isTank && c.effHpPct >= 95.0f && c.curHpPct >= float(sPlayerbotAIConfig.criticalHealth))
                continue;

            // Deprioritize/skip tanks already topped off unless critically low or prehealing.
            if (c.isTank && c.curHpPct >= 45.0f && c.effHpPct >= 95.0f && !preHealing)
                continue;

            if (myRole == SquadHealerRole::TankHealer)
            {
                if (c.isTank && (c.curHpPct < 45.0f || c.effHpPct < 70.0f))
                    c.bucket = 0;
                else if (c.isTank && c.effHpPct < tankDutyThreshold)
                    c.bucket = 1;
                else if (!c.isTank && c.effHpPct < 40.0f)
                    c.bucket = 2;
                else if (!c.isTank && c.effHpPct < 95.0f)
                    c.bucket = 3;
                else if (c.isTank)
                    c.bucket = 4;
                else
                    continue;
            }
            else if (myRole == SquadHealerRole::RaidHealer)
            {
                if (c.isTank && c.effHpPct < 35.0f)
                    c.bucket = 0;
                else if (!c.isTank && (c.incHealers == 0 || c.effHpPct < 50.0f))
                    c.bucket = 1;
                else if (!c.isTank)
                    c.bucket = 2;
                else if (c.isTank && c.effHpPct < 80.0f)
                    c.bucket = 3;
                else if (c.isTank)
                    c.bucket = 4;
                else
                    continue;
            }
            else // SquadHealerRole::Any
            {
                if ((c.isTank && (c.curHpPct < 45.0f || c.effHpPct < 60.0f)) || (!c.isTank && c.effHpPct < 35.0f))
                    c.bucket = 0;
                else if (c.isTank && c.effHpPct < 80.0f)
                    c.bucket = 1;
                else if (!c.isTank && (c.incHealers == 0 || c.effHpPct < 50.0f))
                    c.bucket = 2;
                else if (!c.isTank)
                    c.bucket = 3;
                else
                    c.bucket = 4;
            }

            if (!best.unit)
            {
                best = c;
                continue;
            }

            if (c.bucket != best.bucket)
            {
                if (c.bucket < best.bucket)
                    best = c;
                continue;
            }

            // Within the same priority bucket, score by effective HP% with mild preference for uncovered targets
            // (and MT slot 0 on close tank ties).
            float cScore = c.effHpPct + (c.incHealers > 0 && c.effHpPct >= 50.0f ? 6.0f * float(c.incHealers) : 0.0f);
            float bScore = best.effHpPct + (best.incHealers > 0 && best.effHpPct >= 50.0f ? 6.0f * float(best.incHealers) : 0.0f);
            if (c.isTank && c.tankSlot == 0)
                cScore -= 2.0f;
            if (best.isTank && best.tankSlot == 0)
                bScore -= 2.0f;

            if (cScore < bScore || (std::abs(cScore - bScore) < 0.01f && c.curHpPct < best.curHpPct))
                best = c;
        }

        if (best.unit)
            return best.unit->GetObjectGuid();

        if (preHealing && !tankTargets.empty() && myRole != SquadHealerRole::RaidHealer)
        {
            for (Unit* t : tankTargets)
            {
                if (t && squad->GetTankSlotIndex(t->GetObjectGuid()) == 0)
                    return t->GetObjectGuid();
            }
            return tankTargets[0] ? tankTargets[0]->GetObjectGuid() : ObjectGuid();
        }

        return ObjectGuid();
    }

    sort(needHeals.begin(), needHeals.end(), [preHealing, &isFlagCarrier](const Unit* u1, const Unit* u2)
    {
        bool const fc1 = isFlagCarrier(u1) && u1->GetHealthPercent() < sPlayerbotAIConfig.almostFullHealth;
        bool const fc2 = isFlagCarrier(u2) && u2->GetHealthPercent() < sPlayerbotAIConfig.almostFullHealth;
        if (fc1 != fc2)
            return fc1;
        return compareByHealthPct(u1, u2, preHealing);
    });

    if (isFlagCarrier(needHeals[0]) && needHeals[0]->GetHealthPercent() < sPlayerbotAIConfig.almostFullHealth)
        return needHeals[0]->GetObjectGuid();

    int healerIndex = 0;
    if (!partyMembers.empty())
    {
        for (Player* player : partyMembers)
        {
            if (!ai->IsSafe(player))
            {
                continue;
            }
            else if (player == bot)
            {
                break;
            }
            else if (ai->IsHeal(player) && player->GetPlayerbotAI())
            {
                float percent = (float)player->GetPower(POWER_MANA) / (float)player->GetMaxPower(POWER_MANA) * 100.0;
                if (percent > sPlayerbotAIConfig.lowMana)
                {
                    healerIndex++;
                }
            }
        }
    }
    else
    {
        healerIndex = 1;
    }

    healerIndex = healerIndex % needHeals.size();
    Unit* unit = needHeals[healerIndex];
    return unit ? unit->GetObjectGuid() : ObjectGuid();
}

bool PartyMemberToHeal::CanHealPet(Pet* pet)
{
    return MINI_PET != pet->getPetType();
}

bool PartyMemberToHeal::Check(Unit* player)
{
    bool isBg = bot->InBattleGround();

    float maxDist = ai->GetRange("heal");
    if (isBg)
    {
        maxDist *= 0.5f;
    }

    if (!player)
        return false;

    if (player->GetObjectGuid() == bot->GetObjectGuid())
        return false;

    if (player->GetMapId() != bot->GetMapId())
        return false;

    if (!player->IsInWorld())
        return false;
                                                     
    if (sServerFacade.GetDistance2d(bot, player) > maxDist)
        return false;

    if (!sServerFacade.IsWithinLOSInMap(bot, player))
        return false;

    return true;
}

std::vector<Player*> PartyMemberToHeal::GetPartyMembers()
{
    std::vector<Player*> partyMembers;
    if (ai->HasStrategy("focus heal targets", BotState::BOT_STATE_COMBAT))
    {
        Unit* player = nullptr;
        const std::list<ObjectGuid> focusHealTargets = AI_VALUE(std::list<ObjectGuid>, "focus heal targets");
        for(const ObjectGuid& focusHealTarget : focusHealTargets)
        {
            Player* player = (Player*)ai->GetUnit(focusHealTarget);
            if (player && player->IsInGroup(bot) && ai->IsSafe(player))
            {
                partyMembers.push_back(player);
            }
        }
    }
    else
    {
        Group* group = bot->GetGroup();
        if (group)
        {
            for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
            {
                Player* player = gref->getSource();
                if (player && ai->IsSafe(player))
                {
                    partyMembers.push_back(player);
                }
            }
        }
    }

    return partyMembers;
}

ObjectGuid PartyMemberToProtect::Calculate()
{
    Group* group = bot->GetGroup();
    if (!group)
        return ObjectGuid();

    std::vector<Unit*> needProtect;

    std::list<ObjectGuid> attackers = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("possible attack targets")->Get();
    for (std::list<ObjectGuid>::iterator i = attackers.begin(); i != attackers.end(); ++i)
    {
        Unit* unit = ai->GetUnit(*i);
        if (!unit)
            continue;

        bool isRanged = false;
        if (unit->AI())
        {
            if (unit->AI()->IsRangedUnit())
                isRanged = true;
        }

        Unit* pVictim = unit->GetVictim();
        if (!pVictim || !pVictim->IsPlayer())
            continue;

        if (pVictim == bot)
            continue;

        if (sServerFacade.GetDistance2d(pVictim, bot) > 30.0f)
            continue;

        float attackDistance = isRanged ? 30.0f : 10.0f;
        if (sServerFacade.GetDistance2d(pVictim, unit) > attackDistance)
            continue;

        // Classic Paladins only have Blessing of Protection, which drops aggro and rejects tanks in isUseful().
        if (bot->getClass() == CLASS_PALADIN && ai->IsTank((Player*)pVictim))
            continue;
        if (ai->IsTank((Player*)pVictim) && pVictim->GetHealthPercent() > 25)
            continue;
        else if (ai->IsMelee((Player*)pVictim) && pVictim->GetHealthPercent() > 50)
            continue;
        else if (!ai->IsMelee((Player*)pVictim) && pVictim->GetHealthPercent() > 80)
            continue;

        if (find(needProtect.begin(), needProtect.end(), pVictim) == needProtect.end())
            needProtect.push_back(pVictim);
    }

    if (needProtect.empty())
        return ObjectGuid();

    sort(needProtect.begin(), needProtect.end(), compareByHealth);

    Unit* unit = needProtect[0];
    return unit ? unit->GetObjectGuid() : ObjectGuid();
}

ObjectGuid PartyMemberToRemoveRoots::Calculate()
{
    Unit* target = nullptr;
    Group* group = bot->GetGroup();
    if (group)
    {
        for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
        {
            Player* player = gref->getSource();
            if (!player || !player->IsInWorld() || !sServerFacade.IsAlive(player))
                continue;

            if (player->GetMapId() != bot->GetMapId())
                continue;

            if (player->duel && player->duel->opponent)
                continue;

            if (!bot->IsWithinDistInMap(player, 30.0f))
                continue;

            if (!sServerFacade.IsWithinLOSInMap(bot, player))
                continue;

            if (player->HasAuraType(SPELL_AURA_MOD_ROOT) || player->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED))
            {
                if (!ai->HasAura("stealth", player) && !ai->HasAura("prowl", player) && !ai->HasAura("tree of life", player))
                {
                    if (player->HasAura(23333) || player->HasAura(23335) || player->HasAura(34976))
                        return player->GetObjectGuid();

                    if (!target)
                        target = player;
                }
            }
        }
    }

    return target ? target->GetObjectGuid() : ObjectGuid();
}

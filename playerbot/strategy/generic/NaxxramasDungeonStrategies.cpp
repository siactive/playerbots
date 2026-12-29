#include "playerbot/playerbot.h"
#include "NaxxramasDungeonStrategies.h"
#include "DungeonMultipliers.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "Spells/SpellMgr.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "playerbot/strategy/actions/GenericSpellActions.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"

#include <algorithm>
#include <ctime>
#include <vector>

using namespace ai;

namespace
{
    constexpr uint32 NAXX_MAP_ID = 533;
    constexpr uint32 NAXX_ENC_DONE = 3;
    constexpr uint32 NAXX_ENC_SPECIAL = 4;

    Creature* FindBossForStrat(PlayerbotAI* ai, uint32 entry)
    {
        if (!ai)
            return nullptr;
        auto checkUnit = [ai, entry](ObjectGuid const& guid) -> Creature*
        {
            if (!guid)
                return nullptr;
            Creature* c = ai->GetCreature(guid);
            if (c && c->GetEntry() == entry && c->IsAlive() && c->IsInWorld())
                return c;
            return nullptr;
        };
        AiObjectContext* context = ai->GetAiObjectContext();
        if (Creature* c = checkUnit(AI_VALUE(ObjectGuid, "current target")))
            return c;
        if (Creature* c = checkUnit(AI_VALUE(ObjectGuid, "tank target")))
            return c;
        std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& guid : attackers)
        {
            if (Creature* c = checkUnit(guid))
                return c;
        }
        return nullptr;
    }

    Creature* FindNearestAliveForStrat(Player* bot, uint32 entry, float maxRange)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;
        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, maxRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());
        Creature* best = nullptr;
        float bestDist = maxRange + 100.0f;
        for (Unit* u : units)
        {
            Creature* c = dynamic_cast<Creature*>(u);
            if (!c || !c->IsAlive() || !c->IsInWorld())
                continue;
            float const d = bot->GetDistance(c);
            if (d < bestDist)
            {
                bestDist = d;
                best = c;
            }
        }
        return best;
    }

    bool IsOffensiveBossAction(ai::Action* action)
    {
        if (!action)
            return false;

        if (dynamic_cast<CastHealingSpellAction*>(action) ||
            dynamic_cast<CastCureSpellAction*>(action) ||
            dynamic_cast<CurePartyMemberAction*>(action) ||
            dynamic_cast<CastBuffSpellAction*>(action) ||
            dynamic_cast<CastPetSpellAction*>(action))
        {
            return false;
        }

        std::string const& name = action->getName();
        if (name == "melee" || name == "attack" || name == "reach melee" || name == "reach spell" ||
            name == "set behind" || name == "shoot" || name == "auto shot" ||
            name == "shoot bow" || name == "shoot gun" || name == "shoot crossbow" ||
            name == "throw" || name == "dps aoe" || name == "attack anything" ||
            name == "attack rti target" || name == "attack least hp target")
        {
            return true;
        }

        if (action->getThreatType() == ActionThreatType::ACTION_THREAT_NONE)
            return false;

        if (CastSpellAction* spellAction = dynamic_cast<CastSpellAction*>(action))
        {
            uint32 const spellId = spellAction->GetSpellID();
            if (spellId)
            {
                SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellId);
                if (spellInfo && IsPositiveSpell(spellInfo))
                    return false;
            }
            return true;
        }

        return true;
    }

    class AnubRekhanCombatMultiplier : public Multiplier
    {
    public:
        AnubRekhanCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "anubrekhan combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            std::string const& name = action->getName();
            if (name != "reach melee" && name != "melee" && name != "attack" && name != "set behind" && !IsOffensiveBossAction(action))
                return 1.0f;

            Creature* boss = FindBossForStrat(ai, 15956);
            if (!boss || !boss->HasAura(28785))
                return 1.0f;

            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (cur && cur->GetEntry() != 15956)
                return 1.0f;

            if (!ai->IsTank(bot) || boss->GetVictim() != bot)
            {
                if (name == "reach melee" || name == "melee" || name == "attack" || name == "set behind" || bot->GetDistance(boss) < 33.0f)
                    return 0.0f;
            }

            return 1.0f;
        }
    };

    class FaerlinaCombatMultiplier : public Multiplier
    {
    public:
        FaerlinaCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "faerlina combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (!cur || cur->GetEntry() != 16506) // Hold DPS on Naxxramas Worshippers
                return 1.0f;

            if (action->getName() == "mind control")
                return 1.0f;

            if (IsOffensiveBossAction(action))
                return 0.0f;

            return 1.0f;
        }
    };

    class NothCombatMultiplier : public Multiplier
    {
    public:
        NothCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "noth combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            if (!IsOffensiveBossAction(action))
                return 1.0f;

            Creature* boss = FindBossForStrat(ai, 15954);
            if (!boss)
                return 1.0f;

            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (cur && cur->GetEntry() != 15954)
                return 1.0f;

            if (boss->HasAura(29230) || boss->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE))
                return 0.0f;

            if (!ai->IsTank(bot) && !ai->IsHeal(bot))
            {
                Unit* victim = boss->GetVictim();
                bool const noTank = !victim || !victim->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(victim));
                if (noTank)
                {
                    time_t const now = time(nullptr);
                    if (!m_blinkHoldStart)
                        m_blinkHoldStart = now;
                    if ((now - m_blinkHoldStart) < 2)
                        return 0.0f;
                }
                else
                {
                    m_blinkHoldStart = 0;
                }
            }

            return 1.0f;
        }

    private:
        time_t m_blinkHoldStart = 0;
    };

    class HeiganCombatMultiplier : public Multiplier
    {
    public:
        HeiganCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "heigan combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            std::string const& name = action->getName();
            if (name != "reach melee" && name != "melee" && name != "attack" && name != "set behind")
                return 1.0f;

            Creature* boss = FindBossForStrat(ai, 15936);
            if (!boss)
                return 1.0f;

            if (boss->HasAura(29350) || (boss->GetPositionZ() > 275.5f && !boss->CanReachWithMeleeAttack(bot)))
                return 0.0f;

            return 1.0f;
        }
    };

    class LoathebCombatMultiplier : public Multiplier
    {
    public:
        LoathebCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "loatheb combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            if (!ai->IsHeal(bot))
                return 1.0f;

            std::string const& name = action->getName();
            bool const isHealAction = name == "renew" || name == "rejuvenation" || name == "flash heal" ||
                                      name == "flash of light" || name == "lesser healing wave" ||
                                      name == "regrowth" || name == "prayer of healing" || name == "chain heal" ||
                                      name == "greater heal" || name == "healing touch" ||
                                      name == "holy light" || name == "healing wave";
            if (!isHealAction)
                return 1.0f;

            // Block generic heal engine during Loatheb so healers only fire via loatheb heal chain
            if (bot->HasAura(29185) || bot->HasAura(29194) || bot->HasAura(29196) || bot->HasAura(29198))
                return 0.0f;

            if (name == "renew" || name == "rejuvenation" || name == "flash heal" ||
                name == "flash of light" || name == "lesser healing wave")
                return 0.0f;

            return 1.0f;
        }
    };

    class RazuviousCombatMultiplier : public Multiplier
    {
    public:
        RazuviousCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "razuvious combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            if (!IsOffensiveBossAction(action))
                return 1.0f;

            Creature* boss = FindBossForStrat(ai, 16061);
            if (!boss)
                return 1.0f;

            std::string const& name = action->getName();
            if (!bot->GetCharm() && bot->HasMana() && !ai->IsTank(bot) && (ai->IsRanged(bot) || ai->IsHeal(bot)))
            {
                if (name == "reach melee" || name == "reach spell")
                {
                    if (bot->GetDistance(boss) <= 46.0f)
                        return 0.0f;
                }
            }

            if (!ai->IsRanged(bot) && !ai->IsTank(bot) && !ai->IsHeal(bot))
            {
                Unit* victim = boss->GetVictim();
                if (!victim || victim->GetEntry() != 16803 || !victim->HasAura(29061))
                {
                    return 0.0f;
                }
            }

            return 1.0f;
        }
    };

    class GothikCombatMultiplier : public Multiplier
    {
    public:
        GothikCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "gothik combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            if (!IsOffensiveBossAction(action))
                return 1.0f;

            bool gateOpen = false;
            if (Map* map = bot->GetMap())
            {
                if (InstanceData const* inst = map->GetInstanceData())
                {
                    uint32 const d = inst->GetData(7); // TYPE_GOTHIK
                    gateOpen = (d == NAXX_ENC_SPECIAL || d == NAXX_ENC_DONE);
                }
            }

            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (!cur)
                return 1.0f;

            if (cur->GetEntry() == 16060 && cur->HasAura(29230))
                return 0.0f;

            if (!gateOpen)
            {
                bool const botLive = (bot->GetPositionY() <= -3360.78f);
                bool const curLive = (cur->GetPositionY() <= -3360.78f);
                if (botLive != curLive)
                    return 0.0f;

                if (botLive && !ai->IsTank(bot) && !ai->IsHeal(bot))
                {
                    uint32 undeadCount = 0;
                    for (uint32 entry : { 16127u, 16148u, 16149u, 16150u })
                    {
                        std::list<Unit*> units;
                        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, 120.0f);
                        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
                        Cell::VisitAllObjects(bot, searcher, 120.0f, ai::IsInParallelBotSense());
                        for (Unit* u : units)
                        {
                            if (u && u->IsAlive())
                                ++undeadCount;
                        }
                    }
                    if (undeadCount >= 6)
                        return 0.0f;
                }
            }

            return 1.0f;
        }
    };

    class FourHorsemanCombatMultiplier : public Multiplier
    {
    public:
        FourHorsemanCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "four horseman combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            if (!IsOffensiveBossAction(action))
                return 1.0f;

            for (uint32 id : { 28832u, 28833u, 28834u, 28835u })
            {
                if (SpellAuraHolder const* h = bot->GetSpellAuraHolder(id))
                {
                    if (h->GetStackAmount() >= 3)
                        return 0.0f;
                }
            }

            return 1.0f;
        }
    };

    class PatchwerkCombatMultiplier : public Multiplier
    {
    public:
        PatchwerkCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "patchwerk combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            if (ai->IsTank(bot) || ai->IsHeal(bot) || ai->IsRanged(bot))
                return 1.0f;

            if (!IsOffensiveBossAction(action))
                return 1.0f;

            Creature* boss = FindBossForStrat(ai, 16028);
            if (!boss || !boss->CanReachWithMeleeAttack(bot))
                return 1.0f;

            auto const& threatList = boss->getThreatManager().getThreatList();
            uint32 rank = 0;
            for (auto itr = threatList.begin(); itr != threatList.end() && rank < 4; ++itr, ++rank)
            {
                if ((*itr)->getTarget() == bot)
                    return 0.0f;
            }
            return 1.0f;
        }
    };

    class GrobbulusCombatMultiplier : public Multiplier
    {
    public:
        GrobbulusCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "grobbulus combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            std::string const& name = action->getName();
            if (name != "disease cleansing totem" && name != "disease cleansing totem on party" &&
                name != "abolish disease" && name != "abolish disease on party")
            {
                return 1.0f;
            }

            Creature* grobbulus = FindBossForStrat(ai, 15931);
            if (!grobbulus)
                grobbulus = FindNearestAliveForStrat(bot, 15931, 80.0f);

            auto hasUnsafeInjection = [&](Player* p) -> bool
            {
                if (!p || !p->IsInWorld() || p->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(p))
                    return false;
                if (!p->HasAura(28169))
                    return false;
                if (grobbulus && p->GetDistance(grobbulus) < 22.0f)
                    return true;
                if (Group* group = bot->GetGroup())
                {
                    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                    {
                        Player* ally = ref->getSource();
                        if (!ally || ally == p || !ally->IsInWorld() || ally->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(ally))
                            continue;
                        if (PlayerbotAI::IsTank(ally))
                            continue;
                        if (p->GetDistance(ally) < 12.0f)
                            return true;
                    }
                }
                return false;
            };

            if (hasUnsafeInjection(bot))
                return 0.0f;

            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* m = ref->getSource();
                    if (m && bot->IsWithinDistInMap(m, 45.0f) && hasUnsafeInjection(m))
                        return 0.0f;
                }
            }

            return 1.0f;
        }
    };

    class ThaddiusCombatMultiplier : public Multiplier
    {
    public:
        ThaddiusCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "thaddius combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            std::string const& name = action->getName();
            if (!IsOffensiveBossAction(action))
                return 1.0f;

            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (!cur)
                return 1.0f;

            if (cur->GetEntry() == 15928)
            {
                if (cur->HasAura(28160) || cur->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE))
                    return 0.0f;

                if (name == "reach melee" || name == "set behind")
                {
                    if (Spell const* s = cur->GetCurrentSpell(CURRENT_GENERIC_SPELL))
                    {
                        if (s->m_spellInfo && s->m_spellInfo->Id == 28089)
                            return 0.0f;
                    }

                    bool const hasPos = bot->HasAura(28059);
                    bool const hasNeg = bot->HasAura(28084);
                    if (hasPos && sServerFacade.GetDistance2d(bot, 3498.0f, -2922.0f) > 2.5f)
                        return 0.0f;
                    if (hasNeg && sServerFacade.GetDistance2d(bot, 3506.0f, -2940.0f) > 2.5f)
                        return 0.0f;

                    if (hasPos || hasNeg)
                    {
                        uint32 const oppositeAura = hasPos ? 28084 : 28059;
                        if (Group* group = bot->GetGroup())
                        {
                            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                            {
                                Player* m = ref->getSource();
                                if (!m || m == bot || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                                    continue;
                                if (m->HasAura(oppositeAura) && sServerFacade.GetDistance2d(bot, m) < 14.0f)
                                    return 0.0f;
                            }
                        }
                    }
                }
                return 1.0f;
            }

            if ((cur->GetEntry() == 15929 || cur->GetEntry() == 15930) && !ai->IsTank(bot))
            {
                Creature* stalagg = FindNearestAliveForStrat(bot, 15929, 140.0f);
                Creature* feugen = FindNearestAliveForStrat(bot, 15930, 140.0f);
                if (stalagg && feugen &&
                    !stalagg->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE) &&
                    !feugen->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE) &&
                    stalagg->GetHealthPercent() > 2.0f && feugen->GetHealthPercent() > 2.0f)
                {
                    float const otherHp = (cur->GetEntry() == 15929) ? feugen->GetHealthPercent() : stalagg->GetHealthPercent();
                    if (cur->GetHealthPercent() + 5.0f < otherHp)
                        return 0.0f;
                }
            }

            return 1.0f;
        }
    };

    class SapphironCombatMultiplier : public Multiplier
    {
    public:
        SapphironCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "sapphiron combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            std::string const& name = action->getName();
            if (name != "reach melee" && name != "melee" && name != "attack" && name != "set behind")
                return 1.0f;

            Creature* boss = FindBossForStrat(ai, 15989);
            if (!boss)
                return 1.0f;

            if (boss->HasAura(18430) || boss->IsHovering())
                return 0.0f;

            return 1.0f;
        }
    };

    class KelThuzadCombatMultiplier : public Multiplier
    {
    public:
        KelThuzadCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "kelthuzad combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics || !bot->IsInWorld() || bot->GetMapId() != NAXX_MAP_ID)
                return 1.0f;

            std::string const& name = action->getName();
            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (!cur)
                return 1.0f;

            if (cur->GetEntry() == 15990 && (cur->HasAura(29423) || cur->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE)))
            {
                if (IsOffensiveBossAction(action))
                    return 0.0f;
            }

            if (cur->GetEntry() == 16441)
            {
                if (name == "shackle undead" || name == "hammer of justice" || name == "bash" ||
                    name == "cheap shot" || name == "kidney shot" || name == "gouge" || name == "concussion blow")
                {
                    std::list<Unit*> units;
                    MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, 16441, 90.0f);
                    MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
                    Cell::VisitAllObjects(bot, searcher, 90.0f, ai::IsInParallelBotSense());

                    std::vector<ObjectGuid> inFlight;
                    if (Group* group = bot->GetGroup())
                    {
                        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                        {
                            Player* m = ref->getSource();
                            if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                                continue;
                            if (Spell const* s = m->GetCurrentSpell(CURRENT_GENERIC_SPELL))
                            {
                                if (s->m_spellInfo &&
                                    (s->m_spellInfo->Id == 9484 || s->m_spellInfo->Id == 9485 || s->m_spellInfo->Id == 10955) &&
                                    s->getState() != SPELL_STATE_FINISHED)
                                {
                                    ObjectGuid const tgt = s->m_targets.getUnitTargetGuid();
                                    if (tgt)
                                        inFlight.push_back(tgt);
                                }
                            }
                        }
                    }

                    uint32 shackled = 0;
                    for (Unit* u : units)
                    {
                        if (!u || !u->IsAlive())
                            continue;
                        if (u->HasAuraType(SPELL_AURA_MOD_STUN) ||
                            std::find(inFlight.begin(), inFlight.end(), u->GetObjectGuid()) != inFlight.end())
                            ++shackled;
                    }
                    if (shackled >= 3)
                        return 0.0f;
                }
            }

            return 1.0f;
        }
    };
}

void NaxxramasDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "start four horseman fight",
        NextAction::array(0, new NextAction("enable four horseman fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "naxx frost protection potion ready",
        NextAction::array(0, new NextAction("frost protection potion", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "naxx shadow protection potion ready",
        NextAction::array(0, new NextAction("shadow protection potion", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "naxx nature protection potion ready",
        NextAction::array(0, new NextAction("nature protection potion", 95.0f), NULL)));

    if (!sPlayerbotAIConfig.classicRaidMechanics)
        return;

    triggers.push_back(new TriggerNode(
        "naxx living poison too close",
        NextAction::array(0, new NextAction("move away from naxx living poison", 105.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start anubrekhan fight",
        NextAction::array(0, new NextAction("enable anubrekhan fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start faerlina fight",
        NextAction::array(0, new NextAction("enable faerlina fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start maexxna fight",
        NextAction::array(0, new NextAction("enable maexxna fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start noth fight",
        NextAction::array(0, new NextAction("enable noth fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start heigan fight",
        NextAction::array(0, new NextAction("enable heigan fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start loatheb fight",
        NextAction::array(0, new NextAction("enable loatheb fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start razuvious fight",
        NextAction::array(0, new NextAction("enable razuvious fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start gothik fight",
        NextAction::array(0, new NextAction("enable gothik fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start patchwerk fight",
        NextAction::array(0, new NextAction("enable patchwerk fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start grobbulus fight",
        NextAction::array(0, new NextAction("enable grobbulus fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start gluth fight",
        NextAction::array(0, new NextAction("enable gluth fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start thaddius fight",
        NextAction::array(0, new NextAction("enable thaddius fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start sapphiron fight",
        NextAction::array(0, new NextAction("enable sapphiron fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start kelthuzad fight",
        NextAction::array(0, new NextAction("enable kelthuzad fight strategy", 100.0f), NULL)));
}

void NaxxramasDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "naxx frost protection potion ready",
        NextAction::array(0, new NextAction("frost protection potion", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "naxx shadow protection potion ready",
        NextAction::array(0, new NextAction("shadow protection potion", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "naxx nature protection potion ready",
        NextAction::array(0, new NextAction("nature protection potion", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "raid resistance gear ready",
        NextAction::array(0, new NextAction("equip upgrades", 90.0f), NULL)));

    if (!sPlayerbotAIConfig.classicRaidMechanics)
        return;

    triggers.push_back(new TriggerNode(
        "naxx living poison too close",
        NextAction::array(0, new NextAction("move away from naxx living poison", 105.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start gothik fight",
        NextAction::array(0, new NextAction("enable gothik fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start kelthuzad fight",
        NextAction::array(0, new NextAction("enable kelthuzad fight strategy", 100.0f), NULL)));
}

void NaxxramasDungeonStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics)
        return;

    triggers.push_back(new TriggerNode(
        "naxx living poison too close",
        NextAction::array(0, new NextAction("move away from naxx living poison", 105.0f), NULL)));
}

void NaxxramasDungeonStrategy::OnStrategyAdded(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid enter"), true);
    }
}

void NaxxramasDungeonStrategy::OnStrategyRemoved(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid leave"), true);
    }
}

// 1. Anub'Rekhan
void AnubRekhanFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "anubrekhan locust swarm",
        NextAction::array(0, new NextAction("anubrekhan locust swarm", 99.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "anubrekhan add control",
        NextAction::array(0, new NextAction("anubrekhan add control", 95.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "anubrekhan impale spread",
        NextAction::array(0, new NextAction("anubrekhan impale spread", 88.0f), NULL)));
}
void AnubRekhanFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end anubrekhan fight",
        NextAction::array(0, new NextAction("disable anubrekhan fight strategy", 100.0f), NULL)));
}
void AnubRekhanFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end anubrekhan fight",
        NextAction::array(0, new NextAction("disable anubrekhan fight strategy", 100.0f), NULL)));
}
void AnubRekhanFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "anubrekhan locust swarm",
        NextAction::array(0, new NextAction("anubrekhan locust swarm", 99.0f), NULL)));
}
void AnubRekhanFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new AnubRekhanCombatMultiplier(ai));
}

// 2. Grand Widow Faerlina
void FaerlinaFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "faerlina rain of fire",
        NextAction::array(0, new NextAction("faerlina rain of fire", 99.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "faerlina worshipper control",
        NextAction::array(0, new NextAction("faerlina worshipper control", 98.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "faerlina follower focus",
        NextAction::array(0, new NextAction("faerlina follower focus", 93.0f), NULL)));
}
void FaerlinaFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end faerlina fight",
        NextAction::array(0, new NextAction("disable faerlina fight strategy", 100.0f), NULL)));
}
void FaerlinaFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end faerlina fight",
        NextAction::array(0, new NextAction("disable faerlina fight strategy", 100.0f), NULL)));
}
void FaerlinaFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "faerlina rain of fire",
        NextAction::array(0, new NextAction("faerlina rain of fire", 99.0f), NULL)));
}
void FaerlinaFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new FaerlinaCombatMultiplier(ai));
}

// 3. Maexxna
void MaexxnaFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "maexxna web spray prep",
        NextAction::array(0, new NextAction("maexxna web spray prep", 98.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "maexxna web wrap focus",
        NextAction::array(0, new NextAction("maexxna web wrap focus", 96.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "maexxna spiderlings",
        NextAction::array(0, new NextAction("maexxna spiderlings", 93.0f), NULL)));
}
void MaexxnaFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end maexxna fight",
        NextAction::array(0, new NextAction("disable maexxna fight strategy", 100.0f), NULL)));
}
void MaexxnaFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end maexxna fight",
        NextAction::array(0, new NextAction("disable maexxna fight strategy", 100.0f), NULL)));
}

// 4. Noth the Plaguebringer
void NothFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "noth decurse",
        NextAction::array(0, new NextAction("noth decurse", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "noth blink threat hold",
        NextAction::array(0, new NextAction("noth blink threat hold", 98.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "noth cripple dispel",
        NextAction::array(0, new NextAction("noth cripple dispel", 96.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "noth add focus",
        NextAction::array(0, new NextAction("noth add focus", 95.0f), NULL)));
}
void NothFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end noth fight",
        NextAction::array(0, new NextAction("disable noth fight strategy", 100.0f), NULL)));
}
void NothFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end noth fight",
        NextAction::array(0, new NextAction("disable noth fight strategy", 100.0f), NULL)));
}
void NothFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "noth blink threat hold",
        NextAction::array(0, new NextAction("noth blink threat hold", 98.0f), NULL)));
}
void NothFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new NothCombatMultiplier(ai));
}

// 5. Heigan the Unclean
void HeiganFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "heigan dance",
        NextAction::array(0, new NextAction("heigan dance", 99.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "heigan decrepit fever cleanse",
        NextAction::array(0, new NextAction("heigan decrepit fever cleanse", 96.0f), NULL)));
}
void HeiganFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end heigan fight",
        NextAction::array(0, new NextAction("disable heigan fight strategy", 100.0f), NULL)));
}
void HeiganFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end heigan fight",
        NextAction::array(0, new NextAction("disable heigan fight strategy", 100.0f), NULL)));
}
void HeiganFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "heigan dance",
        NextAction::array(0, new NextAction("heigan dance", 99.0f), NULL)));
}
void HeiganFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new HeiganCombatMultiplier(ai));
}

// 6. Loatheb
void LoathebFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "loatheb doom survival",
        NextAction::array(0, new NextAction("loatheb doom survival", 99.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "loatheb heal chain",
        NextAction::array(0, new NextAction("loatheb heal chain", 97.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "loatheb spore rotation",
        NextAction::array(0, new NextAction("loatheb spore rotation", 94.0f), NULL)));
}
void LoathebFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end loatheb fight",
        NextAction::array(0, new NextAction("disable loatheb fight strategy", 100.0f), NULL)));
}
void LoathebFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end loatheb fight",
        NextAction::array(0, new NextAction("disable loatheb fight strategy", 100.0f), NULL)));
}
void LoathebFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new LoathebCombatMultiplier(ai));
}

// 7. Instructor Razuvious
void RazuviousFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "razuvious understudy control",
        NextAction::array(0, new NextAction("razuvious understudy control", 99.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "razuvious shout range",
        NextAction::array(0, new NextAction("razuvious shout range", 95.0f), NULL)));
}
void RazuviousFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end razuvious fight",
        NextAction::array(0, new NextAction("disable razuvious fight strategy", 100.0f), NULL)));
}
void RazuviousFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end razuvious fight",
        NextAction::array(0, new NextAction("disable razuvious fight strategy", 100.0f), NULL)));
}
void RazuviousFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "razuvious shout range",
        NextAction::array(0, new NextAction("razuvious shout range", 95.0f), NULL)));
}
void RazuviousFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new RazuviousCombatMultiplier(ai));
}

// 8. Gothik the Harvester
void GothikFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "gothik side position",
        NextAction::array(0, new NextAction("gothik side position", 97.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "gothik target select",
        NextAction::array(0, new NextAction("gothik target select", 95.0f), NULL)));
}
void GothikFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "gothik side position",
        NextAction::array(0, new NextAction("gothik side position", 97.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "end gothik fight",
        NextAction::array(0, new NextAction("disable gothik fight strategy", 100.0f), NULL)));
}
void GothikFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end gothik fight",
        NextAction::array(0, new NextAction("disable gothik fight strategy", 100.0f), NULL)));
}
void GothikFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new GothikCombatMultiplier(ai));
}

// 9. Four Horsemen
void FourHorsemanFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "void zone too close",
        NextAction::array(0, new NextAction("move away from void zone", 100.0f), NULL)));

    if (!sPlayerbotAIConfig.classicRaidMechanics)
        return;

    triggers.push_back(new TriggerNode(
        "four horseman position",
        NextAction::array(0, new NextAction("four horseman position", 97.0f), NULL)));
}
void FourHorsemanFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end four horseman fight",
        NextAction::array(0, new NextAction("disable four horseman fight strategy", 100.0f), NULL)));
}
void FourHorsemanFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end four horseman fight",
        NextAction::array(0, new NextAction("disable four horseman fight strategy", 100.0f), NULL)));
}
void FourHorsemanFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics)
        return;

    triggers.push_back(new TriggerNode(
        "void zone too close",
        NextAction::array(0, new NextAction("move away from void zone", 100.0f), NULL)));
}
void FourHorsemanFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics)
        return;

    multipliers.push_back(new FourHorsemanCombatMultiplier(ai));
}

// 10. Patchwerk
void PatchwerkFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "patchwerk hateful soak",
        NextAction::array(0, new NextAction("patchwerk hateful soak", 98.0f), NULL)));
}
void PatchwerkFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end patchwerk fight",
        NextAction::array(0, new NextAction("disable patchwerk fight strategy", 100.0f), NULL)));
}
void PatchwerkFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end patchwerk fight",
        NextAction::array(0, new NextAction("disable patchwerk fight strategy", 100.0f), NULL)));
}
void PatchwerkFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new PatchwerkCombatMultiplier(ai));
}

// 11. Grobbulus
void GrobbulusFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "grobbulus injection runout",
        NextAction::array(0, new NextAction("grobbulus injection runout", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "grobbulus wall kite",
        NextAction::array(0, new NextAction("grobbulus wall kite", 96.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "grobbulus raid behind",
        NextAction::array(0, new NextAction("grobbulus raid behind", 94.0f), NULL)));
}
void GrobbulusFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end grobbulus fight",
        NextAction::array(0, new NextAction("disable grobbulus fight strategy", 100.0f), NULL)));
}
void GrobbulusFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end grobbulus fight",
        NextAction::array(0, new NextAction("disable grobbulus fight strategy", 100.0f), NULL)));
}
void GrobbulusFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "grobbulus injection runout",
        NextAction::array(0, new NextAction("grobbulus injection runout", 100.0f), NULL)));
}
void GrobbulusFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new GrobbulusCombatMultiplier(ai));
}

// 12. Gluth
void GluthFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "gluth frenzy tranq",
        NextAction::array(0, new NextAction("gluth frenzy tranq", 99.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "gluth mortal wound swap",
        NextAction::array(0, new NextAction("gluth mortal wound swap", 98.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "gluth decimate chow",
        NextAction::array(0, new NextAction("gluth decimate chow", 97.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "gluth chow kite",
        NextAction::array(0, new NextAction("gluth chow kite", 94.0f), NULL)));
}
void GluthFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end gluth fight",
        NextAction::array(0, new NextAction("disable gluth fight strategy", 100.0f), NULL)));
}
void GluthFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end gluth fight",
        NextAction::array(0, new NextAction("disable gluth fight strategy", 100.0f), NULL)));
}

// 13. Thaddius
void ThaddiusFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "thaddius polarity position",
        NextAction::array(0, new NextAction("thaddius polarity position", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "thaddius ledge jump",
        NextAction::array(0, new NextAction("thaddius ledge jump", 98.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "thaddius phase1 split",
        NextAction::array(0, new NextAction("thaddius phase1 split", 95.0f), NULL)));
}
void ThaddiusFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "thaddius ledge jump",
        NextAction::array(0, new NextAction("thaddius ledge jump", 98.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "end thaddius fight",
        NextAction::array(0, new NextAction("disable thaddius fight strategy", 100.0f), NULL)));
}
void ThaddiusFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end thaddius fight",
        NextAction::array(0, new NextAction("disable thaddius fight strategy", 100.0f), NULL)));
}
void ThaddiusFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "thaddius polarity position",
        NextAction::array(0, new NextAction("thaddius polarity position", 100.0f), NULL)));
}
void ThaddiusFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new ThaddiusCombatMultiplier(ai));
}

// 14. Sapphiron
void SapphironFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "sapphiron air iceblock los",
        NextAction::array(0, new NextAction("sapphiron air iceblock los", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "sapphiron decurse",
        NextAction::array(0, new NextAction("sapphiron decurse", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "sapphiron blizzard dodge",
        NextAction::array(0, new NextAction("sapphiron blizzard dodge", 98.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "sapphiron spread",
        NextAction::array(0, new NextAction("sapphiron spread", 90.0f), NULL)));
}
void SapphironFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end sapphiron fight",
        NextAction::array(0, new NextAction("disable sapphiron fight strategy", 100.0f), NULL)));
}
void SapphironFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end sapphiron fight",
        NextAction::array(0, new NextAction("disable sapphiron fight strategy", 100.0f), NULL)));
}
void SapphironFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "sapphiron air iceblock los",
        NextAction::array(0, new NextAction("sapphiron air iceblock los", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "sapphiron blizzard dodge",
        NextAction::array(0, new NextAction("sapphiron blizzard dodge", 98.0f), NULL)));
}
void SapphironFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new SapphironCombatMultiplier(ai));
}

// 15. Kel'Thuzad
void KelThuzadFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "kelthuzad shadow fissure dodge",
        NextAction::array(0, new NextAction("kelthuzad shadow fissure dodge", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "kelthuzad frostbolt kick",
        NextAction::array(0, new NextAction("kelthuzad frostbolt kick", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "kelthuzad frost blast heal",
        NextAction::array(0, new NextAction("kelthuzad frost blast heal", 99.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "kelthuzad mind control cc",
        NextAction::array(0, new NextAction("kelthuzad mind control cc", 98.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "kelthuzad guardian shackle",
        NextAction::array(0, new NextAction("kelthuzad guardian shackle", 97.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "kelthuzad phase1 position",
        NextAction::array(0, new NextAction("kelthuzad phase1 position", 96.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "kelthuzad spread",
        NextAction::array(0, new NextAction("kelthuzad spread", 91.0f), NULL)));
}
void KelThuzadFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "kelthuzad phase1 position",
        NextAction::array(0, new NextAction("kelthuzad phase1 position", 96.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "end kelthuzad fight",
        NextAction::array(0, new NextAction("disable kelthuzad fight strategy", 100.0f), NULL)));
}
void KelThuzadFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end kelthuzad fight",
        NextAction::array(0, new NextAction("disable kelthuzad fight strategy", 100.0f), NULL)));
}
void KelThuzadFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "kelthuzad shadow fissure dodge",
        NextAction::array(0, new NextAction("kelthuzad shadow fissure dodge", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "kelthuzad frostbolt kick",
        NextAction::array(0, new NextAction("kelthuzad frostbolt kick", 100.0f), NULL)));
}
void KelThuzadFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new KelThuzadCombatMultiplier(ai));
}

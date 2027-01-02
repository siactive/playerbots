
#include "playerbot/playerbot.h"
#include "AoeValues.h"

#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "PossibleAttackTargetsValue.h"
#include "RtiTargetValue.h"
#include "Entities/DynamicObject.h"
#include <algorithm>
#include <cmath>
using namespace ai;

bool AoeCountValue::HasBreakableCCOrCcMarkNearby(PlayerbotAI* ai, Unit* center, float radius)
{
    if (!ai || !center)
        return false;

    Player* bot = ai->GetBot();
    if (!bot || !bot->IsInWorld() || !center->IsInWorld() || bot->GetMapId() != center->GetMapId())
        return false;

    SquadBlackboard* squad = ai->GetSquadBlackboard();
    auto isProtected = [&](Unit* ccUnit) -> bool
    {
        if (!ccUnit || !ccUnit->IsInWorld() || ccUnit->GetMapId() != center->GetMapId())
            return false;

        if (!sServerFacade.IsAlive(ccUnit) || sServerFacade.IsFriendlyTo(ccUnit, bot))
            return false;

        if (std::fabs(ccUnit->GetPositionZ() - center->GetPositionZ()) > 8.0f)
            return false;

        if (!sServerFacade.IsDistanceLessOrEqualThan(sServerFacade.GetDistance2d(center, ccUnit), radius))
            return false;

        return ccUnit->HasBreakableByDamageCrowdControlAura() ||
            PossibleAttackTargetsValue::HasBreakableCC(ccUnit, bot) ||
            RtiTargetValue::IsCcTarget(bot, ccUnit) ||
            (squad && squad->IsMobCcClaimed(ccUnit->GetObjectGuid()));
    };

    AiObjectContext* context = ai->GetAiObjectContext();
    std::list<ObjectGuid> const attackers = *context->GetValue<std::list<ObjectGuid>>("attackers");
    for (ObjectGuid const& ccGuid : attackers)
    {
        if (isProtected(ai->GetUnit(ccGuid)))
            return true;
    }

    std::list<ObjectGuid> const possible = *context->GetValue<std::list<ObjectGuid>>("possible targets no los");
    for (ObjectGuid const& ccGuid : possible)
    {
        if (isProtected(ai->GetUnit(ccGuid)))
            return true;
    }

    return false;
}

std::list<ObjectGuid> AoeCountValue::FindMaxDensity(Player* bot, float range)
{
    int maxCount = 0;
    ObjectGuid maxGroup;
    std::map<ObjectGuid, std::list<ObjectGuid> > groups;
    if (bot)
    {
        AiObjectContext* context = bot->GetPlayerbotAI()->GetAiObjectContext();
        SquadBlackboard* squad = bot->GetPlayerbotAI()->GetSquadBlackboard();
        std::list<ObjectGuid> units = *context->GetValue<std::list<ObjectGuid>>("possible attack targets");

        for (std::list<ObjectGuid>::iterator i = units.begin(); i != units.end(); ++i)
        {
            Unit* unit = bot->GetPlayerbotAI()->GetUnit(*i);
            if (unit)
            {
                float distanceToPlayer = sServerFacade.GetDistance2d(unit, bot);
                if (sServerFacade.IsDistanceLessOrEqualThan(distanceToPlayer, range))
                {
                    if (HasBreakableCCOrCcMarkNearby(bot->GetPlayerbotAI(), unit, sPlayerbotAIConfig.aoeRadius * 2.0f))
                        continue;

                    bool hasBreakableCC = false;
                    for (std::list<ObjectGuid>::iterator j = units.begin(); j != units.end(); ++j)
                    {
                        Unit* other = bot->GetPlayerbotAI()->GetUnit(*j);
                        if (other)
                        {
                            float d = sServerFacade.GetDistance2d(unit, other);
                            if (sServerFacade.IsDistanceLessOrEqualThan(d, sPlayerbotAIConfig.aoeRadius * 2.0f))
                            {
                                if (other->HasBreakableByDamageCrowdControlAura() ||
                                    PossibleAttackTargetsValue::HasBreakableCC(other, bot) ||
                                    RtiTargetValue::IsCcTarget(bot, other) ||
                                    (squad && squad->IsMobCcClaimed(other->GetObjectGuid())))
                                {
                                    hasBreakableCC = true;
                                    break;
                                }
                                groups[*i].push_back(*j);
                            }
                        }
                    }

                    if (hasBreakableCC)
                    {
                        groups.erase(*i);
                        continue;
                    }

                    if (maxCount < static_cast<int>(groups[*i].size()))
                    {
                        maxCount = static_cast<int>(groups[*i].size());
                        maxGroup = *i;
                    }
                }
            }
        }
    }

    if (!maxCount)
    {
        return std::list<ObjectGuid>();
    }

    return groups[maxGroup];
}

WorldLocation AoePositionValue::Calculate()
{
    std::list<ObjectGuid> group = AoeCountValue::FindMaxDensity(bot);
    if (group.empty())
        return WorldLocation();

    bool first = true;
    float x1 = 0.0f, y1 = 0.0f, x2 = 0.0f, y2 = 0.0f;
    float zSum = 0.0f;
    uint32 zCnt = 0;
    for (std::list<ObjectGuid>::iterator i = group.begin(); i != group.end(); ++i)
    {
        Unit* unit = bot->GetPlayerbotAI()->GetUnit(*i);
        if (!unit)
            continue;

        if (first)
        {
            x1 = x2 = unit->GetPositionX();
            y1 = y2 = unit->GetPositionY();
            first = false;
        }
        else
        {
            if (x1 > unit->GetPositionX())
                x1 = unit->GetPositionX();
            if (x2 < unit->GetPositionX())
                x2 = unit->GetPositionX();
            if (y1 > unit->GetPositionY())
                y1 = unit->GetPositionY();
            if (y2 < unit->GetPositionY())
                y2 = unit->GetPositionY();
        }
        zSum += unit->GetPositionZ();
        ++zCnt;
    }

    if (first || !zCnt)
        return WorldLocation();

    float x = (x1 + x2) / 2.0f;
    float y = (y1 + y2) / 2.0f;
    float z = (zSum / zCnt) + CONTACT_DISTANCE;
    bot->UpdateAllowedPositionZ(x, y, z);
    return WorldLocation(bot->GetMapId(), x, y, z, 0);
}

uint8 AoeCountValue::Calculate()
{
    return FindMaxDensity(bot).size();
}

void HasAreaDebuffValue::CollectHostileDynamicAoes(PlayerbotAI* ai, std::vector<HostileDynamicAoe>& outAoes)
{
    outAoes.clear();
    if (!ai)
        return;

    Player* bot = ai->GetBot();
    if (!bot || !bot->IsInWorld())
        return;

    Map* map = bot->GetMap();
    AiObjectContext* ctx = ai->GetAiObjectContext();
    if (!map || !ctx)
        return;

    std::list<ObjectGuid> const nearestDynObjects = *ctx->GetValue<std::list<ObjectGuid>>("nearest dynamic objects no los");
    if (nearestDynObjects.empty())
        return;

    static constexpr size_t kMaxDynamicAoes = 32;
    for (ObjectGuid const& guid : nearestDynObjects)
    {
        if (outAoes.size() >= kMaxDynamicAoes)
            break;

        DynamicObject* dyn = map->GetDynamicObject(guid);
        if (!dyn || !dyn->IsInWorld() || dyn->GetType() != DYNAMIC_OBJECT_AREA_SPELL)
            continue;

        float const rawRadius = dyn->GetRadius();
        if (rawRadius <= 0.1f)
            continue;

        SpellEntry const* spellProto = sSpellTemplate.LookupEntry<SpellEntry>(dyn->GetSpellId());
        if (!spellProto || IsPositiveEffect(spellProto, dyn->GetEffIndex()))
            continue;

        Unit* caster = dyn->GetCaster();
        bool const isHostile = caster
            ? (caster != bot && !sServerFacade.IsFriendlyTo(caster, bot))
            : (dyn->IsEnemy(bot) || dyn->IsAffecting(bot));
        if (!isHostile)
            continue;

        HostileDynamicAoe entry;
        entry.x            = dyn->GetPositionX();
        entry.y            = dyn->GetPositionY();
        entry.z            = dyn->GetPositionZ();
        entry.radius       = std::clamp(rawRadius, 2.0f, 35.0f);
        entry.affectingBot = dyn->IsAffecting(bot);
        outAoes.push_back(entry);
    }
}

bool HasAreaDebuffValue::IsPointInHostileDynamicAoe(const std::vector<HostileDynamicAoe>& aoes, float x, float y, float z, float extraMargin)
{
    for (HostileDynamicAoe const& aoe : aoes)
    {
        if (std::fabs(z - aoe.z) > 8.0f)
            continue;

        float const dx = x - aoe.x;
        float const dy = y - aoe.y;
        float const r  = aoe.radius + extraMargin;
        if (dx * dx + dy * dy <= r * r)
            return true;
    }

    return false;
}

bool HasAreaDebuffValue::Calculate()
{
    Unit* checkTarget = GetTarget();
    if (!checkTarget || !checkTarget->IsInWorld())
        return false;

    Map* map = checkTarget->GetMap();
    if (!map)
        return false;

    std::list<ObjectGuid> nearestDynObjects = *context->GetValue<std::list<ObjectGuid> >("nearest dynamic objects no los");
    if (nearestDynObjects.empty())
        return false;

    for (std::list<ObjectGuid>::iterator i = nearestDynObjects.begin(); i != nearestDynObjects.end(); ++i)
    {
        DynamicObject* go = map->GetDynamicObject(*i);
        if (!go)
            continue;

        SpellEntry const* spellProto = sSpellTemplate.LookupEntry<SpellEntry>(go->GetSpellId());
        if (!spellProto)
            continue;

        if (IsPositiveEffect(spellProto, go->GetEffIndex()))
            continue;

        if (go->IsAffecting(checkTarget))
            return true;
    }

    return false;
}

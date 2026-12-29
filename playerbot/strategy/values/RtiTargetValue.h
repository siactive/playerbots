#pragma once
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/Value.h"
#include "Groups/Group.h"
#include "TargetValue.h"

namespace ai
{
    class RtiTargetValue : public TargetValue
    {
    public:
        RtiTargetValue(PlayerbotAI* ai, std::string type = "rti", std::string name = "rti target") : type(type), TargetValue(ai,name)
        {}

    public:
        static int GetRtiIndex(std::string rti)
        {
            int index = -1;
            if(rti == "star") index = 0;
            else if(rti == "circle") index = 1;
            else if(rti == "diamond") index = 2;
            else if(rti == "triangle") index = 3;
            else if(rti == "moon") index = 4;
            else if(rti == "square") index = 5;
            else if(rti == "cross") index = 6;
            else if(rti == "skull") index = 7;
            return index;
        }

        static std::string GetDefaultCcIconForBot(Player const* bot)
        {
            if (!bot)
                return "none";

            switch (bot->getClass())
            {
                case CLASS_MAGE:    return "moon";
                case CLASS_HUNTER:  return "square";
                case CLASS_ROGUE:   return "star";
                case CLASS_WARLOCK: return "diamond";
                case CLASS_DRUID:   return "triangle";
                case CLASS_PRIEST:  return "circle";
                default:            return "none";
            }
        }

        static bool IsTarget(Player* player, Unit* target)
        {
            if (!player || !target || !player->GetPlayerbotAI())
                return false;

            Group* group = player->GetGroup();
            if (!group)
                return false;

            ObjectGuid const guid = target->GetObjectGuid();
            bool hasAnyIcon = false;
            for (uint8 icon = 0; icon < TARGET_ICON_COUNT; ++icon)
            {
                if (group->GetTargetIcon(icon) == guid)
                {
                    hasAnyIcon = true;
                    break;
                }
            }
            if (!hasAnyIcon)
                return false;

            PlayerbotAI* playerAi = player->GetPlayerbotAI();
            if (ai::IsInParallelBotSense() && ai::g_parallelSenseOwner && playerAi != ai::g_parallelSenseOwner)
                return group->GetTargetIcon(7) == guid || (sPlayerbotAIConfig.smartRtiAndCc && group->GetTargetIcon(6) == guid);

            return PAI_VALUE(ObjectGuid, "rti target") == guid;
        }

        static bool IsCcTarget(Player* player, Unit* target)
        {
            if (!player || !target)
                return false;

            Group* group = player->GetGroup();
            if (!group)
                return false;

            if (IsTarget(player, target))
                return false;

            ObjectGuid const guid = target->GetObjectGuid();
            if (sPlayerbotAIConfig.smartRtiAndCc)
            {
                // Icons 0..5 (star, circle, diamond, triangle, moon, square) are CC marks.
                for (uint8 icon = 0; icon < 6; ++icon)
                {
                    if (group->GetTargetIcon(icon) == guid)
                        return true;
                }
            }

            PlayerbotAI* playerAi = player->GetPlayerbotAI();
            if (!playerAi)
                return false;

            // Never read another bot's AiObjectContext under parallel sense.
            if (ai::IsInParallelBotSense() && ai::g_parallelSenseOwner && playerAi != ai::g_parallelSenseOwner)
                return false;

            if (PAI_VALUE(ObjectGuid, "rti cc target") == guid)
                return true;

            std::string rti = PAI_VALUE(std::string, "rti cc");
            int index = GetRtiIndex(rti);
            if (index != -1 && group->GetTargetIcon(index) == guid)
                return true;

            return false;
        }

        static bool IsCcSpellValidForTarget(PlayerbotAI* ai, Unit* target, std::string const& spellName, bool checkCanCast = true);

        Unit* ResolveRtiUnit(Group* group, int index, std::list<ObjectGuid> const& attackers)
        {
            if (index < 0 || index >= TARGET_ICON_COUNT)
                return nullptr;

            ObjectGuid guid = group->GetTargetIcon(index);
            if (!guid)
                return nullptr;

            if (std::find(attackers.begin(), attackers.end(), guid) == attackers.end())
                return nullptr;

            Unit* unit = ai->GetUnit(guid);
            if (!unit || sServerFacade.UnitIsDead(unit) ||
                !bot->IsWithinDistInMap(unit, sPlayerbotAIConfig.sightDistance, false))
                return nullptr;

            return unit;
        }

        ObjectGuid Calculate() override
        {
            Group *group = bot->GetGroup();
            if(!group)
                return ObjectGuid();

            std::string rti = AI_VALUE(std::string, type);
            if (type == "rti cc" && rti == "none" && sPlayerbotAIConfig.smartRtiAndCc)
                rti = GetDefaultCcIconForBot(bot);

            int index = GetRtiIndex(rti);
            if (index == -1)
                return ObjectGuid();

            std::list<ObjectGuid> attackers = context->GetValue<std::list<ObjectGuid>>("possible targets no los")->Get();
            if (Unit* unit = ResolveRtiUnit(group, index, attackers))
                return unit->GetObjectGuid();

            if (type == "rti" && index == 7 && sPlayerbotAIConfig.smartRtiAndCc)
            {
                if (Unit* crossUnit = ResolveRtiUnit(group, 6, attackers))
                    return crossUnit->GetObjectGuid();
            }

            return ObjectGuid();
        }

    private:
    std::string type;
    };

    class RtiCcTargetValue : public RtiTargetValue
    {
    public:
        RtiCcTargetValue(PlayerbotAI* ai, std::string name = "rti cc target") : RtiTargetValue(ai, "rti cc", name) {}
    };
}

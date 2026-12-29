#pragma once
#include "DungeonTriggers.h"
#include "GenericTriggers.h"

namespace ai
{
    class NaxxramasEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        NaxxramasEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter naxxramas", "naxxramas", 533) {}
    };

    class NaxxramasLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        NaxxramasLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave naxxramas", "naxxramas", 533) {}
    };

    class FourHorsemanStartFightTrigger : public StartBossFightTrigger
    {
    public:
        FourHorsemanStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start four horseman fight", "four horseman", 16062) {}
    };

    class FourHorsemanEndFightTrigger : public EndBossFightTrigger
    {
    public:
        FourHorsemanEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end four horseman fight", "four horseman", 16062) {}
    };

    class NaxxFrostProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        NaxxFrostProtectionPotionReadyTrigger(PlayerbotAI* ai) : ItemBuffReadyTrigger(ai, "naxx frost protection potion ready", 13456, 17544) {}

        bool IsActive() override
        {
            if (!sPlayerbotAIConfig.endgameEconomyAndResistance || bot->GetMapId() != 533 || !ItemBuffReadyTrigger::IsActive())
                return false;

            auto isFrostBoss = [](Unit* u) -> bool
            {
                if (!u || !u->IsAlive())
                    return false;
                uint32 const entry = u->GetEntry();
                return entry == 15989 || entry == 15990; // Sapphiron, Kel'Thuzad
            };

            return isFrostBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "current target"))) ||
                   isFrostBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "tank target")));
        }
    };

    class NaxxShadowProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        NaxxShadowProtectionPotionReadyTrigger(PlayerbotAI* ai) : ItemBuffReadyTrigger(ai, "naxx shadow protection potion ready", 13459, 17548) {}

        bool IsActive() override
        {
            if (!sPlayerbotAIConfig.endgameEconomyAndResistance || bot->GetMapId() != 533 || !ItemBuffReadyTrigger::IsActive())
                return false;

            auto isShadowBoss = [](Unit* u) -> bool
            {
                if (!u || !u->IsAlive())
                    return false;
                uint32 const entry = u->GetEntry();
                return entry == 16011 || entry == 15954 || entry == 16060 ||
                       (entry >= 16062 && entry <= 16065); // Loatheb, Noth, Gothik, Four Horsemen
            };

            return isShadowBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "current target"))) ||
                   isShadowBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "tank target")));
        }
    };

    class NaxxNatureProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        NaxxNatureProtectionPotionReadyTrigger(PlayerbotAI* ai) : ItemBuffReadyTrigger(ai, "naxx nature protection potion ready", 13458, 17546) {}

        bool IsActive() override
        {
            if (!sPlayerbotAIConfig.endgameEconomyAndResistance || bot->GetMapId() != 533 || !ItemBuffReadyTrigger::IsActive())
                return false;

            auto isNatureBoss = [](Unit* u) -> bool
            {
                if (!u || !u->IsAlive())
                    return false;
                uint32 const entry = u->GetEntry();
                return entry == 15952 || entry == 15931 || entry == 15936; // Maexxna, Grobbulus, Heigan
            };

            return isNatureBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "current target"))) ||
                   isNatureBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "tank target")));
        }
    };
}
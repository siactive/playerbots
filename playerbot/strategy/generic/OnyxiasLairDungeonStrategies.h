#pragma once
#include "playerbot/strategy/Strategy.h"
#include "playerbot/strategy/Multiplier.h"

namespace ai
{
    namespace OnyxiasLair
    {
        constexpr uint32 NPC_ONYXIA = 10184;
        constexpr uint32 NPC_ONYXIA_WHELP = 11262;
        constexpr uint32 NPC_ONYXIA_TRIGGER = 12758;

        constexpr uint32 GO_WHELP_SPAWNER = 176510;
        constexpr uint32 GO_ONYXIA_EGG = 176511;

        constexpr uint32 SPELL_DRAGON_HOVER = 18430;
        constexpr uint32 SPELL_PACIFY_SELF = 19951;
        constexpr uint32 SPELL_FLAME_BREATH = 18435;
        constexpr uint32 SPELL_CLEAVE = 19983;
        constexpr uint32 SPELL_TAIL_SWEEP = 15847;
        constexpr uint32 SPELL_FIREBALL = 18392;
        constexpr uint32 SPELL_BELLOWING_ROAR = 18431;
        constexpr uint32 SPELL_HEATED_GROUND = 22191;

        constexpr uint32 SPELL_FEAR_WARD = 6346;
        constexpr uint32 SPELL_TREMOR_TOTEM = 8143;
        constexpr uint32 SPELL_BERSERKER_RAGE = 18499;

        constexpr float CENTER_X = -27.05f;
        constexpr float CENTER_Y = -219.10f;
        constexpr float CENTER_Z = -89.29f;

        constexpr float SAFE_MIN_X = -63.0f;
        constexpr float SAFE_MAX_X = 18.0f;
        constexpr float SAFE_MIN_Y = -242.0f;
        constexpr float SAFE_MAX_Y = -190.0f;
        constexpr float TUNNEL_HEATED_GROUND_X = -66.0f;

        constexpr float TANK_NORTH_MIN_X = 2.0f;
        constexpr float TANK_NORTH_TARGET_X = 14.0f;
        constexpr float TANK_NORTH_TARGET_Y = -216.0f;

        Creature* FindOnyxia(PlayerbotAI* ai);
        Creature* FindNearestWhelp(PlayerbotAI* ai, float maxRange = 70.0f);
        bool IsOnyxiaAirborne(Unit const* boss);
        bool IsOnyxiaPhase2(Unit const* boss);
        bool IsMainTankForOnyxia(PlayerbotAI* ai, Player const* bot, Unit const* boss);
        bool IsDeepBreathSpell(uint32 spellId);
        uint32 GetActiveDeepBreathSpellId(Unit const* boss);
        bool IsCastingBellowingRoar(Unit const* boss);
        void GetBreathLinePoints(PlayerbotAI* ai, Unit const* boss, float& ax, float& ay, float& bx, float& by);
        float GetPerpendicularDistToLine(float px, float py, float ax, float ay, float bx, float by, float fallbackOrient);
        bool IsInHeatedGroundTunnel(float x);
        bool IsNearWhelpPit(Player const* bot, float x, float y);
        float GetAngleDiff(float a, float b);
        bool IsInOnyxiaFrontCone(Unit const* boss, float x, float y);
        bool IsInOnyxiaRearCone(Unit const* boss, float x, float y);
    }

    class OnyxiasLairDungeonStrategy : public Strategy
    {
    public:
        OnyxiasLairDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "onyxias lair"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyAdded(BotState state) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class OnyxiaCombatMultiplier : public Multiplier
    {
    public:
        OnyxiaCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "onyxia combat") {}
        float GetValue(Action* action) override;
    };

    class OnyxiaFightStrategy : public Strategy
    {
    public:
        OnyxiaFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "onyxia"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };
}

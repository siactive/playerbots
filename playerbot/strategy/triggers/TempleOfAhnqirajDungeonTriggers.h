#pragma once
#include "DungeonTriggers.h"
#include "GenericTriggers.h"
#include "playerbot/strategy/generic/TempleOfAhnqirajDungeonStrategies.h"

namespace ai
{
    class TempleOfAhnqirajEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        TempleOfAhnqirajEnterDungeonTrigger(PlayerbotAI* ai)
            : EnterDungeonTrigger(ai, "enter temple of ahnqiraj", "temple of ahnqiraj", TempleOfAhnqiraj::MAP_TEMPLE_OF_AHNQIRAJ) {}

        bool IsActive() override
        {
            if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() ||
                bot->GetMapId() != TempleOfAhnqiraj::MAP_TEMPLE_OF_AHNQIRAJ)
                return false;
            return EnterDungeonTrigger::IsActive();
        }
    };

    class TempleOfAhnqirajLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        TempleOfAhnqirajLeaveDungeonTrigger(PlayerbotAI* ai)
            : LeaveDungeonTrigger(ai, "leave temple of ahnqiraj", "temple of ahnqiraj", TempleOfAhnqiraj::MAP_TEMPLE_OF_AHNQIRAJ) {}

        bool IsActive() override
        {
            if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported())
                return false;
            if (!sPlayerbotAIConfig.classicRaidMechanics)
                return ai->HasStrategy("temple of ahnqiraj", BotState::BOT_STATE_COMBAT);
            return LeaveDungeonTrigger::IsActive();
        }
    };

    class AQ40BossStartFightTrigger : public StartBossFightTrigger
    {
    public:
        AQ40BossStartFightTrigger(PlayerbotAI* ai, std::string name, std::string bossStrategy, uint64 bossID)
            : StartBossFightTrigger(ai, std::move(name), std::move(bossStrategy), bossID) {}

        bool IsActive() override
        {
            if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() ||
                bot->GetMapId() != TempleOfAhnqiraj::MAP_TEMPLE_OF_AHNQIRAJ)
                return false;
            return StartBossFightTrigger::IsActive();
        }
    };

    class AQ40MultiBossStartFightTrigger : public Trigger
    {
    public:
        AQ40MultiBossStartFightTrigger(PlayerbotAI* ai, std::string name, std::string bossStrategy,
            uint32 entry1, uint32 entry2, uint32 entry3 = 0)
            : Trigger(ai, std::move(name), 1)
            , bossStrategy(std::move(bossStrategy))
            , entry1(entry1), entry2(entry2), entry3(entry3) {}

        bool IsActive() override;

    private:
        std::string bossStrategy;
        uint32 entry1;
        uint32 entry2;
        uint32 entry3;
    };

    // Dungeon-wide AQ40 triggers
    class AQ40NatureProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        AQ40NatureProtectionPotionReadyTrigger(PlayerbotAI* ai)
            : ItemBuffReadyTrigger(ai, "aq40 nature protection potion ready", TempleOfAhnqiraj::ITEM_GNPP, TempleOfAhnqiraj::SPELL_GNPP_BUFF) {}

        bool IsActive() override;
    };

    class AQ40AndorgosShortcutReadyTrigger : public Trigger
    {
    public:
        AQ40AndorgosShortcutReadyTrigger(PlayerbotAI* ai) : Trigger(ai, "aq40 andorgos shortcut ready", 3) {}
        bool IsActive() override;
    };

    class AQ40OuroSpawnerReadyTrigger : public Trigger
    {
    public:
        AQ40OuroSpawnerReadyTrigger(PlayerbotAI* ai) : Trigger(ai, "aq40 ouro spawner ready", 2) {}
        bool IsActive() override;
    };

    class AQ40SentinelFocusTrigger : public Trigger
    {
    public:
        AQ40SentinelFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "aq40 sentinel focus", 1) {}
        bool IsActive() override;
    };

    class AQ40ReflectStopCastTrigger : public Trigger
    {
    public:
        AQ40ReflectStopCastTrigger(PlayerbotAI* ai) : Trigger(ai, "aq40 reflect stop cast", 1) {}
        bool IsActive() override;
    };

    class AQ40DefenderRunOutTrigger : public Trigger
    {
    public:
        AQ40DefenderRunOutTrigger(PlayerbotAI* ai) : Trigger(ai, "aq40 defender run out", 1) {}
        bool IsActive() override;
    };

    class AQ40ObsidianManaDrainTrigger : public Trigger
    {
    public:
        AQ40ObsidianManaDrainTrigger(PlayerbotAI* ai) : Trigger(ai, "aq40 obsidian mana drain", 1) {}
        bool IsActive() override;
    };

    class AQ40CcMindControlledTrigger : public Trigger
    {
    public:
        AQ40CcMindControlledTrigger(PlayerbotAI* ai) : Trigger(ai, "aq40 cc mind controlled", 1) {}
        bool IsActive() override;
    };

    // 1. Prophet Skeram (15263)
    class SkeramStartFightTrigger : public AQ40BossStartFightTrigger
    {
    public:
        SkeramStartFightTrigger(PlayerbotAI* ai)
            : AQ40BossStartFightTrigger(ai, "start skeram fight", "skeram", TempleOfAhnqiraj::NPC_SKERAM) {}
    };

    class SkeramEndFightTrigger : public EndBossFightTrigger
    {
    public:
        SkeramEndFightTrigger(PlayerbotAI* ai)
            : EndBossFightTrigger(ai, "end skeram fight", "skeram", TempleOfAhnqiraj::NPC_SKERAM) {}
    };

    class SkeramImageFocusTrigger : public Trigger
    {
    public:
        SkeramImageFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "skeram image focus", 1) {}
        bool IsActive() override;
    };

    class SkeramInterruptTrigger : public Trigger
    {
    public:
        SkeramInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "skeram interrupt", 1) {}
        bool IsActive() override;
    };

    class SkeramTankPositionTrigger : public Trigger
    {
    public:
        SkeramTankPositionTrigger(PlayerbotAI* ai) : Trigger(ai, "skeram tank position", 1) {}
        bool IsActive() override;
    };

    // 2. Bug Trio (15511 / 15543 / 15544)
    class BugTrioStartFightTrigger : public AQ40MultiBossStartFightTrigger
    {
    public:
        BugTrioStartFightTrigger(PlayerbotAI* ai)
            : AQ40MultiBossStartFightTrigger(ai, "start bug trio fight", "bug trio",
                TempleOfAhnqiraj::NPC_KRI, TempleOfAhnqiraj::NPC_YAUJ, TempleOfAhnqiraj::NPC_VEM) {}
    };

    class BugTrioEndFightTrigger : public EndBossFightTrigger
    {
    public:
        BugTrioEndFightTrigger(PlayerbotAI* ai)
            : EndBossFightTrigger(ai, "end bug trio fight", "bug trio", TempleOfAhnqiraj::NPC_KRI) {}
    };

    class BugTrioKillPriorityTrigger : public Trigger
    {
    public:
        BugTrioKillPriorityTrigger(PlayerbotAI* ai) : Trigger(ai, "bug trio kill priority", 1) {}
        bool IsActive() override;
    };

    class BugTrioTankSplitTrigger : public Trigger
    {
    public:
        BugTrioTankSplitTrigger(PlayerbotAI* ai) : Trigger(ai, "bug trio tank split", 1) {}
        bool IsActive() override;
    };

    class BugTrioInterruptHealTrigger : public Trigger
    {
    public:
        BugTrioInterruptHealTrigger(PlayerbotAI* ai) : Trigger(ai, "bug trio interrupt heal", 1) {}
        bool IsActive() override;
    };

    class BugTrioPoisonCloudTrigger : public CloseToCreatureHazardTrigger
    {
    public:
        BugTrioPoisonCloudTrigger(PlayerbotAI* ai)
            : CloseToCreatureHazardTrigger(ai, "bug trio poison cloud", TempleOfAhnqiraj::NPC_POISON_CLOUD, 8.0f, 30) {}

    private:
        std::list<ObjectGuid> GetPossibleHazards() override;
    };

    class BugTrioFearCounterTrigger : public Trigger
    {
    public:
        BugTrioFearCounterTrigger(PlayerbotAI* ai) : Trigger(ai, "bug trio fear counter", 1) {}
        bool IsActive() override;
    };

    // 3. Battleguard Sartura (15516)
    class SarturaStartFightTrigger : public AQ40BossStartFightTrigger
    {
    public:
        SarturaStartFightTrigger(PlayerbotAI* ai)
            : AQ40BossStartFightTrigger(ai, "start sartura fight", "sartura", TempleOfAhnqiraj::NPC_SARTURA) {}
    };

    class SarturaEndFightTrigger : public EndBossFightTrigger
    {
    public:
        SarturaEndFightTrigger(PlayerbotAI* ai)
            : EndBossFightTrigger(ai, "end sartura fight", "sartura", TempleOfAhnqiraj::NPC_SARTURA) {}
    };

    class SarturaGuardFocusTrigger : public Trigger
    {
    public:
        SarturaGuardFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "sartura guard focus", 1) {}
        bool IsActive() override;
    };

    class SarturaStunTrigger : public Trigger
    {
    public:
        SarturaStunTrigger(PlayerbotAI* ai) : Trigger(ai, "sartura stun", 1) {}
        bool IsActive() override;
    };

    class SarturaWhirlwindRunOutTrigger : public Trigger
    {
    public:
        SarturaWhirlwindRunOutTrigger(PlayerbotAI* ai) : Trigger(ai, "sartura whirlwind run out", 1) {}
        bool IsActive() override;
    };

    // 4. Fankriss the Unyielding (15510)
    class FankrissStartFightTrigger : public AQ40BossStartFightTrigger
    {
    public:
        FankrissStartFightTrigger(PlayerbotAI* ai)
            : AQ40BossStartFightTrigger(ai, "start fankriss fight", "fankriss", TempleOfAhnqiraj::NPC_FANKRISS) {}
    };

    class FankrissEndFightTrigger : public EndBossFightTrigger
    {
    public:
        FankrissEndFightTrigger(PlayerbotAI* ai)
            : EndBossFightTrigger(ai, "end fankriss fight", "fankriss", TempleOfAhnqiraj::NPC_FANKRISS) {}
    };

    class FankrissWormFocusTrigger : public Trigger
    {
    public:
        FankrissWormFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "fankriss worm focus", 1) {}
        bool IsActive() override;
    };

    class FankrissHatchlingFocusTrigger : public Trigger
    {
    public:
        FankrissHatchlingFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "fankriss hatchling focus", 1) {}
        bool IsActive() override;
    };

    class FankrissTankSwapTrigger : public Trigger
    {
    public:
        FankrissTankSwapTrigger(PlayerbotAI* ai) : Trigger(ai, "fankriss tank swap", 1) {}
        bool IsActive() override;
    };

    // 5. Viscidus (15299)
    class ViscidusStartFightTrigger : public AQ40BossStartFightTrigger
    {
    public:
        ViscidusStartFightTrigger(PlayerbotAI* ai)
            : AQ40BossStartFightTrigger(ai, "start viscidus fight", "viscidus", TempleOfAhnqiraj::NPC_VISCIDUS) {}
    };

    class ViscidusEndFightTrigger : public EndBossFightTrigger
    {
    public:
        ViscidusEndFightTrigger(PlayerbotAI* ai)
            : EndBossFightTrigger(ai, "end viscidus fight", "viscidus", TempleOfAhnqiraj::NPC_VISCIDUS) {}
    };

    class ViscidusToxinCloudTrigger : public CloseToCreatureHazardTrigger
    {
    public:
        ViscidusToxinCloudTrigger(PlayerbotAI* ai)
            : CloseToCreatureHazardTrigger(ai, "viscidus toxin cloud", TempleOfAhnqiraj::NPC_TOXIC_SLIME, 7.5f, 30) {}

    private:
        std::list<ObjectGuid> GetPossibleHazards() override;
    };

    class ViscidusEquipFrostWandTrigger : public Trigger
    {
    public:
        ViscidusEquipFrostWandTrigger(PlayerbotAI* ai) : Trigger(ai, "viscidus equip frost wand", 2) {}
        bool IsActive() override;
    };

    class ViscidusFrostPhaseTrigger : public Trigger
    {
    public:
        ViscidusFrostPhaseTrigger(PlayerbotAI* ai) : Trigger(ai, "viscidus frost phase", 1) {}
        bool IsActive() override;
    };

    class ViscidusFrozenShatterTrigger : public Trigger
    {
    public:
        ViscidusFrozenShatterTrigger(PlayerbotAI* ai) : Trigger(ai, "viscidus frozen shatter", 1) {}
        bool IsActive() override;
    };

    class ViscidusGlobFocusTrigger : public Trigger
    {
    public:
        ViscidusGlobFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "viscidus glob focus", 1) {}
        bool IsActive() override;
    };

    // 6. Princess Huhuran (15509)
    class HuhuranStartFightTrigger : public AQ40BossStartFightTrigger
    {
    public:
        HuhuranStartFightTrigger(PlayerbotAI* ai)
            : AQ40BossStartFightTrigger(ai, "start huhuran fight", "huhuran", TempleOfAhnqiraj::NPC_HUHURAN) {}
    };

    class HuhuranEndFightTrigger : public EndBossFightTrigger
    {
    public:
        HuhuranEndFightTrigger(PlayerbotAI* ai)
            : EndBossFightTrigger(ai, "end huhuran fight", "huhuran", TempleOfAhnqiraj::NPC_HUHURAN) {}
    };

    class HuhuranFrenzyTrigger : public Trigger
    {
    public:
        HuhuranFrenzyTrigger(PlayerbotAI* ai) : Trigger(ai, "huhuran frenzy", 1) {}
        bool IsActive() override;
    };

    class HuhuranWyvernTankDispelTrigger : public Trigger
    {
    public:
        HuhuranWyvernTankDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "huhuran wyvern tank dispel", 1) {}
        bool IsActive() override;
    };

    class HuhuranRangedSpreadTrigger : public Trigger
    {
    public:
        HuhuranRangedSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "huhuran ranged spread", 1) {}
        bool IsActive() override;
    };

    class HuhuranBerserkSoakTrigger : public Trigger
    {
    public:
        HuhuranBerserkSoakTrigger(PlayerbotAI* ai) : Trigger(ai, "huhuran berserk soak", 1) {}
        bool IsActive() override;
    };

    // 7. Twin Emperors (15275 / 15276)
    class TwinEmperorsStartFightTrigger : public AQ40MultiBossStartFightTrigger
    {
    public:
        TwinEmperorsStartFightTrigger(PlayerbotAI* ai)
            : AQ40MultiBossStartFightTrigger(ai, "start twin emperors fight", "twin emperors",
                TempleOfAhnqiraj::NPC_VEKNILASH, TempleOfAhnqiraj::NPC_VEKLOR) {}
    };

    class TwinEmperorsEndFightTrigger : public EndBossFightTrigger
    {
    public:
        TwinEmperorsEndFightTrigger(PlayerbotAI* ai)
            : EndBossFightTrigger(ai, "end twin emperors fight", "twin emperors", TempleOfAhnqiraj::NPC_VEKNILASH) {}
    };

    class TwinEmperorsPositionAndTauntTrigger : public Trigger
    {
    public:
        TwinEmperorsPositionAndTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "twin emperors position and taunt", 1) {}
        bool IsActive() override;
    };

    class TwinEmperorsHazardDodgeTrigger : public Trigger
    {
    public:
        TwinEmperorsHazardDodgeTrigger(PlayerbotAI* ai) : Trigger(ai, "twin emperors hazard dodge", 1) {}
        bool IsActive() override;
    };

    class TwinEmperorsBugFocusTrigger : public Trigger
    {
    public:
        TwinEmperorsBugFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "twin emperors bug focus", 1) {}
        bool IsActive() override;
    };

    // 8. Ouro (15517)
    class OuroStartFightTrigger : public AQ40BossStartFightTrigger
    {
    public:
        OuroStartFightTrigger(PlayerbotAI* ai)
            : AQ40BossStartFightTrigger(ai, "start ouro fight", "ouro", TempleOfAhnqiraj::NPC_OURO) {}
    };

    class OuroEndFightTrigger : public EndBossFightTrigger
    {
    public:
        OuroEndFightTrigger(PlayerbotAI* ai)
            : EndBossFightTrigger(ai, "end ouro fight", "ouro", TempleOfAhnqiraj::NPC_OURO) {}
    };

    class OuroTankSwapTrigger : public Trigger
    {
    public:
        OuroTankSwapTrigger(PlayerbotAI* ai) : Trigger(ai, "ouro tank swap", 1) {}
        bool IsActive() override;
    };

    class OuroDirtMoundKiteTrigger : public Trigger
    {
    public:
        OuroDirtMoundKiteTrigger(PlayerbotAI* ai) : Trigger(ai, "ouro dirt mound kite", 1) {}
        bool IsActive() override;
    };

    class OuroScarabFocusTrigger : public Trigger
    {
    public:
        OuroScarabFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "ouro scarab focus", 1) {}
        bool IsActive() override;
    };

    // 9. C'Thun (15589 / 15727)
    class CthunStartFightTrigger : public AQ40MultiBossStartFightTrigger
    {
    public:
        CthunStartFightTrigger(PlayerbotAI* ai)
            : AQ40MultiBossStartFightTrigger(ai, "start cthun fight", "cthun",
                TempleOfAhnqiraj::NPC_EYE_OF_CTHUN, TempleOfAhnqiraj::NPC_CTHUN) {}
    };

    class CthunEndFightTrigger : public EndBossFightTrigger
    {
    public:
        CthunEndFightTrigger(PlayerbotAI* ai)
            : EndBossFightTrigger(ai, "end cthun fight", "cthun", TempleOfAhnqiraj::NPC_CTHUN) {}
    };

    class CthunP1SpreadTrigger : public Trigger
    {
    public:
        CthunP1SpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "cthun p1 spread", 1) {}
        bool IsActive() override;
    };

    class CthunTentacleFocusTrigger : public Trigger
    {
    public:
        CthunTentacleFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "cthun tentacle focus", 1) {}
        bool IsActive() override;
    };

    class CthunInterruptTrigger : public Trigger
    {
    public:
        CthunInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "cthun interrupt", 1) {}
        bool IsActive() override;
    };

    class CthunDarkGlareRotateTrigger : public Trigger
    {
    public:
        CthunDarkGlareRotateTrigger(PlayerbotAI* ai) : Trigger(ai, "cthun dark glare rotate", 1) {}
        bool IsActive() override;
    };

    class CthunP2OutsideFocusTrigger : public Trigger
    {
    public:
        CthunP2OutsideFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "cthun p2 outside focus", 1) {}
        bool IsActive() override;
    };

    class CthunStomachExitTrigger : public Trigger
    {
    public:
        CthunStomachExitTrigger(PlayerbotAI* ai) : Trigger(ai, "cthun stomach exit", 1) {}
        bool IsActive() override;
    };

    class CthunFleshTentacleFocusTrigger : public Trigger
    {
    public:
        CthunFleshTentacleFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "cthun flesh tentacle focus", 1) {}
        bool IsActive() override;
    };

    class CthunWeakenedBurnTrigger : public Trigger
    {
    public:
        CthunWeakenedBurnTrigger(PlayerbotAI* ai) : Trigger(ai, "cthun weakened burn", 1) {}
        bool IsActive() override;
    };
}

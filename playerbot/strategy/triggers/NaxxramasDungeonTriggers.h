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

    class NaxxLivingPoisonTooCloseTrigger : public Trigger
    {
    public:
        NaxxLivingPoisonTooCloseTrigger(PlayerbotAI* ai) : Trigger(ai, "naxx living poison too close", 1) {}
        bool IsActive() override;
    };

    class NaxxFrostProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        NaxxFrostProtectionPotionReadyTrigger(PlayerbotAI* ai) : ItemBuffReadyTrigger(ai, "naxx frost protection potion ready", 13456, 17544) {}
        bool IsActive() override;
    };

    class NaxxShadowProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        NaxxShadowProtectionPotionReadyTrigger(PlayerbotAI* ai) : ItemBuffReadyTrigger(ai, "naxx shadow protection potion ready", 13459, 17548) {}
        bool IsActive() override;

    private:
        time_t m_loathebCombatStart = 0;
    };

    class NaxxNatureProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        NaxxNatureProtectionPotionReadyTrigger(PlayerbotAI* ai) : ItemBuffReadyTrigger(ai, "naxx nature protection potion ready", 13458, 17546) {}
        bool IsActive() override;
    };

    // --- Boss start / end triggers ---
    class AnubRekhanStartFightTrigger : public StartBossFightTrigger
    {
    public:
        AnubRekhanStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start anubrekhan fight", "anubrekhan", 15956) {}
        bool IsActive() override;
    };

    class AnubRekhanEndFightTrigger : public EndBossFightTrigger
    {
    public:
        AnubRekhanEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end anubrekhan fight", "anubrekhan", 15956) {}
    };

    class FaerlinaStartFightTrigger : public StartBossFightTrigger
    {
    public:
        FaerlinaStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start faerlina fight", "faerlina", 15953) {}
        bool IsActive() override;
    };

    class FaerlinaEndFightTrigger : public EndBossFightTrigger
    {
    public:
        FaerlinaEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end faerlina fight", "faerlina", 15953) {}
    };

    class MaexxnaStartFightTrigger : public StartBossFightTrigger
    {
    public:
        MaexxnaStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start maexxna fight", "maexxna", 15952) {}
        bool IsActive() override;
    };

    class MaexxnaEndFightTrigger : public EndBossFightTrigger
    {
    public:
        MaexxnaEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end maexxna fight", "maexxna", 15952) {}
    };

    class NothStartFightTrigger : public StartBossFightTrigger
    {
    public:
        NothStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start noth fight", "noth", 15954) {}
        bool IsActive() override;
    };

    class NothEndFightTrigger : public EndBossFightTrigger
    {
    public:
        NothEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end noth fight", "noth", 15954) {}
    };

    class HeiganStartFightTrigger : public StartBossFightTrigger
    {
    public:
        HeiganStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start heigan fight", "heigan", 15936) {}
        bool IsActive() override;
    };

    class HeiganEndFightTrigger : public EndBossFightTrigger
    {
    public:
        HeiganEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end heigan fight", "heigan", 15936) {}
    };

    class LoathebStartFightTrigger : public StartBossFightTrigger
    {
    public:
        LoathebStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start loatheb fight", "loatheb", 16011) {}
        bool IsActive() override;
    };

    class LoathebEndFightTrigger : public EndBossFightTrigger
    {
    public:
        LoathebEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end loatheb fight", "loatheb", 16011) {}
    };

    class RazuviousStartFightTrigger : public StartBossFightTrigger
    {
    public:
        RazuviousStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start razuvious fight", "razuvious", 16061) {}
        bool IsActive() override;
    };

    class RazuviousEndFightTrigger : public EndBossFightTrigger
    {
    public:
        RazuviousEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end razuvious fight", "razuvious", 16061) {}
    };

    class GothikStartFightTrigger : public StartBossFightTrigger
    {
    public:
        GothikStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start gothik fight", "gothik", 16060) {}
        bool IsActive() override;
    };

    class GothikEndFightTrigger : public EndBossFightTrigger
    {
    public:
        GothikEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end gothik fight", "gothik", 16060) {}
        bool IsActive() override;
    };

    class FourHorsemanStartFightTrigger : public StartBossFightTrigger
    {
    public:
        FourHorsemanStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start four horseman fight", "four horseman", 16062) {}
        bool IsActive() override;
    };

    class FourHorsemanEndFightTrigger : public EndBossFightTrigger
    {
    public:
        FourHorsemanEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end four horseman fight", "four horseman", 16062) {}
    };

    class PatchwerkStartFightTrigger : public StartBossFightTrigger
    {
    public:
        PatchwerkStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start patchwerk fight", "patchwerk", 16028) {}
        bool IsActive() override;
    };

    class PatchwerkEndFightTrigger : public EndBossFightTrigger
    {
    public:
        PatchwerkEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end patchwerk fight", "patchwerk", 16028) {}
    };

    class GrobbulusStartFightTrigger : public StartBossFightTrigger
    {
    public:
        GrobbulusStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start grobbulus fight", "grobbulus", 15931) {}
        bool IsActive() override;
    };

    class GrobbulusEndFightTrigger : public EndBossFightTrigger
    {
    public:
        GrobbulusEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end grobbulus fight", "grobbulus", 15931) {}
    };

    class GluthStartFightTrigger : public StartBossFightTrigger
    {
    public:
        GluthStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start gluth fight", "gluth", 15932) {}
        bool IsActive() override;
    };

    class GluthEndFightTrigger : public EndBossFightTrigger
    {
    public:
        GluthEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end gluth fight", "gluth", 15932) {}
    };

    class ThaddiusStartFightTrigger : public StartBossFightTrigger
    {
    public:
        ThaddiusStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start thaddius fight", "thaddius", 15928) {}
        bool IsActive() override;
    };

    class ThaddiusEndFightTrigger : public EndBossFightTrigger
    {
    public:
        ThaddiusEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end thaddius fight", "thaddius", 15928) {}
        bool IsActive() override;
    };

    class SapphironStartFightTrigger : public StartBossFightTrigger
    {
    public:
        SapphironStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start sapphiron fight", "sapphiron", 15989) {}
        bool IsActive() override;
    };

    class SapphironEndFightTrigger : public EndBossFightTrigger
    {
    public:
        SapphironEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end sapphiron fight", "sapphiron", 15989) {}
    };

    class KelThuzadStartFightTrigger : public StartBossFightTrigger
    {
    public:
        KelThuzadStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start kelthuzad fight", "kelthuzad", 15990) {}
        bool IsActive() override;
    };

    class KelThuzadEndFightTrigger : public EndBossFightTrigger
    {
    public:
        KelThuzadEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end kelthuzad fight", "kelthuzad", 15990) {}
        bool IsActive() override;
    };

    // --- Boss mechanic triggers ---
    class AnubRekhanLocustSwarmTrigger : public Trigger
    {
    public:
        AnubRekhanLocustSwarmTrigger(PlayerbotAI* ai) : Trigger(ai, "anubrekhan locust swarm", 1) {}
        bool IsActive() override;
    };

    class AnubRekhanAddControlTrigger : public Trigger
    {
    public:
        AnubRekhanAddControlTrigger(PlayerbotAI* ai) : Trigger(ai, "anubrekhan add control", 1) {}
        bool IsActive() override;
    };

    class AnubRekhanImpaleSpreadTrigger : public Trigger
    {
    public:
        AnubRekhanImpaleSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "anubrekhan impale spread", 1) {}
        bool IsActive() override;
    };

    class FaerlinaRainOfFireTrigger : public Trigger
    {
    public:
        FaerlinaRainOfFireTrigger(PlayerbotAI* ai) : Trigger(ai, "faerlina rain of fire", 1) {}
        bool IsActive() override;
    };

    class FaerlinaWorshipperControlTrigger : public Trigger
    {
    public:
        FaerlinaWorshipperControlTrigger(PlayerbotAI* ai) : Trigger(ai, "faerlina worshipper control", 1) {}
        bool IsActive() override;
    };

    class FaerlinaFollowerFocusTrigger : public Trigger
    {
    public:
        FaerlinaFollowerFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "faerlina follower focus", 1) {}
        bool IsActive() override;
    };

    class MaexxnaWebSprayPrepTrigger : public Trigger
    {
    public:
        MaexxnaWebSprayPrepTrigger(PlayerbotAI* ai) : Trigger(ai, "maexxna web spray prep", 1) {}
        bool IsActive() override;

    private:
        time_t m_combatStart = 0;
    };

    class MaexxnaWebWrapFocusTrigger : public Trigger
    {
    public:
        MaexxnaWebWrapFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "maexxna web wrap focus", 1) {}
        bool IsActive() override;
    };

    class MaexxnaSpiderlingsTrigger : public Trigger
    {
    public:
        MaexxnaSpiderlingsTrigger(PlayerbotAI* ai) : Trigger(ai, "maexxna spiderlings", 1) {}
        bool IsActive() override;
    };

    class NothDecurseTrigger : public Trigger
    {
    public:
        NothDecurseTrigger(PlayerbotAI* ai) : Trigger(ai, "noth decurse", 1) {}
        bool IsActive() override;
    };

    class NothCrippleDispelTrigger : public Trigger
    {
    public:
        NothCrippleDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "noth cripple dispel", 1) {}
        bool IsActive() override;
    };

    class NothBlinkThreatHoldTrigger : public Trigger
    {
    public:
        NothBlinkThreatHoldTrigger(PlayerbotAI* ai) : Trigger(ai, "noth blink threat hold", 1) {}
        bool IsActive() override;
    };

    class NothAddFocusTrigger : public Trigger
    {
    public:
        NothAddFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "noth add focus", 1) {}
        bool IsActive() override;
    };

    class HeiganDanceTrigger : public Trigger
    {
    public:
        HeiganDanceTrigger(PlayerbotAI* ai) : Trigger(ai, "heigan dance", 1) {}
        bool IsActive() override;
    };

    class HeiganDecrepitFeverCleanseTrigger : public Trigger
    {
    public:
        HeiganDecrepitFeverCleanseTrigger(PlayerbotAI* ai) : Trigger(ai, "heigan decrepit fever cleanse", 1) {}
        bool IsActive() override;
    };

    class LoathebDoomSurvivalTrigger : public Trigger
    {
    public:
        LoathebDoomSurvivalTrigger(PlayerbotAI* ai) : Trigger(ai, "loatheb doom survival", 1) {}
        bool IsActive() override;

    private:
        time_t m_combatStart = 0;
    };

    class LoathebHealChainTrigger : public Trigger
    {
    public:
        LoathebHealChainTrigger(PlayerbotAI* ai) : Trigger(ai, "loatheb heal chain", 1) {}
        bool IsActive() override;

    private:
        time_t m_combatStart = 0;
    };

    class LoathebSporeRotationTrigger : public Trigger
    {
    public:
        LoathebSporeRotationTrigger(PlayerbotAI* ai) : Trigger(ai, "loatheb spore rotation", 1) {}
        bool IsActive() override;
    };

    class RazuviousUnderstudyControlTrigger : public Trigger
    {
    public:
        RazuviousUnderstudyControlTrigger(PlayerbotAI* ai) : Trigger(ai, "razuvious understudy control", 1) {}
        bool IsActive() override;
    };

    class RazuviousShoutRangeTrigger : public Trigger
    {
    public:
        RazuviousShoutRangeTrigger(PlayerbotAI* ai) : Trigger(ai, "razuvious shout range", 1) {}
        bool IsActive() override;
    };

    class GothikSidePositionTrigger : public Trigger
    {
    public:
        GothikSidePositionTrigger(PlayerbotAI* ai) : Trigger(ai, "gothik side position", 1) {}
        bool IsActive() override;
    };

    class GothikTargetSelectTrigger : public Trigger
    {
    public:
        GothikTargetSelectTrigger(PlayerbotAI* ai) : Trigger(ai, "gothik target select", 1) {}
        bool IsActive() override;
    };

    class FourHorsemanPositionTrigger : public Trigger
    {
    public:
        FourHorsemanPositionTrigger(PlayerbotAI* ai) : Trigger(ai, "four horseman position", 1) {}
        bool IsActive() override;
    };

    class PatchwerkHatefulSoakTrigger : public Trigger
    {
    public:
        PatchwerkHatefulSoakTrigger(PlayerbotAI* ai) : Trigger(ai, "patchwerk hateful soak", 1) {}
        bool IsActive() override;
    };

    class GrobbulusInjectionRunoutTrigger : public Trigger
    {
    public:
        GrobbulusInjectionRunoutTrigger(PlayerbotAI* ai) : Trigger(ai, "grobbulus injection runout", 1) {}
        bool IsActive() override;
    };

    class GrobbulusWallKiteTrigger : public Trigger
    {
    public:
        GrobbulusWallKiteTrigger(PlayerbotAI* ai) : Trigger(ai, "grobbulus wall kite", 1) {}
        bool IsActive() override;
    };

    class GrobbulusRaidBehindTrigger : public Trigger
    {
    public:
        GrobbulusRaidBehindTrigger(PlayerbotAI* ai) : Trigger(ai, "grobbulus raid behind", 1) {}
        bool IsActive() override;
    };

    class GluthFrenzyTranqTrigger : public Trigger
    {
    public:
        GluthFrenzyTranqTrigger(PlayerbotAI* ai) : Trigger(ai, "gluth frenzy tranq", 1) {}
        bool IsActive() override;
    };

    class GluthMortalWoundSwapTrigger : public Trigger
    {
    public:
        GluthMortalWoundSwapTrigger(PlayerbotAI* ai) : Trigger(ai, "gluth mortal wound swap", 1) {}
        bool IsActive() override;
    };

    class GluthDecimateChowTrigger : public Trigger
    {
    public:
        GluthDecimateChowTrigger(PlayerbotAI* ai) : Trigger(ai, "gluth decimate chow", 1) {}
        bool IsActive() override;
    };

    class GluthChowKiteTrigger : public Trigger
    {
    public:
        GluthChowKiteTrigger(PlayerbotAI* ai) : Trigger(ai, "gluth chow kite", 1) {}
        bool IsActive() override;
    };

    class ThaddiusPolarityPositionTrigger : public Trigger
    {
    public:
        ThaddiusPolarityPositionTrigger(PlayerbotAI* ai) : Trigger(ai, "thaddius polarity position", 1) {}
        bool IsActive() override;
    };

    class ThaddiusLedgeJumpTrigger : public Trigger
    {
    public:
        ThaddiusLedgeJumpTrigger(PlayerbotAI* ai) : Trigger(ai, "thaddius ledge jump", 1) {}
        bool IsActive() override;
    };

    class ThaddiusPhase1SplitTrigger : public Trigger
    {
    public:
        ThaddiusPhase1SplitTrigger(PlayerbotAI* ai) : Trigger(ai, "thaddius phase1 split", 1) {}
        bool IsActive() override;
    };

    class SapphironAirIceblockLosTrigger : public Trigger
    {
    public:
        SapphironAirIceblockLosTrigger(PlayerbotAI* ai) : Trigger(ai, "sapphiron air iceblock los", 1) {}
        bool IsActive() override;
    };

    class SapphironDecurseTrigger : public Trigger
    {
    public:
        SapphironDecurseTrigger(PlayerbotAI* ai) : Trigger(ai, "sapphiron decurse", 1) {}
        bool IsActive() override;
    };

    class SapphironBlizzardDodgeTrigger : public Trigger
    {
    public:
        SapphironBlizzardDodgeTrigger(PlayerbotAI* ai) : Trigger(ai, "sapphiron blizzard dodge", 1) {}
        bool IsActive() override;
    };

    class SapphironSpreadTrigger : public Trigger
    {
    public:
        SapphironSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "sapphiron spread", 1) {}
        bool IsActive() override;
    };

    class KelThuzadShadowFissureDodgeTrigger : public Trigger
    {
    public:
        KelThuzadShadowFissureDodgeTrigger(PlayerbotAI* ai) : Trigger(ai, "kelthuzad shadow fissure dodge", 1) {}
        bool IsActive() override;
    };

    class KelThuzadFrostboltKickTrigger : public Trigger
    {
    public:
        KelThuzadFrostboltKickTrigger(PlayerbotAI* ai) : Trigger(ai, "kelthuzad frostbolt kick", 1) {}
        bool IsActive() override;
    };

    class KelThuzadFrostBlastHealTrigger : public Trigger
    {
    public:
        KelThuzadFrostBlastHealTrigger(PlayerbotAI* ai) : Trigger(ai, "kelthuzad frost blast heal", 1) {}
        bool IsActive() override;
    };

    class KelThuzadMindControlCcTrigger : public Trigger
    {
    public:
        KelThuzadMindControlCcTrigger(PlayerbotAI* ai) : Trigger(ai, "kelthuzad mind control cc", 1) {}
        bool IsActive() override;
    };

    class KelThuzadGuardianShackleTrigger : public Trigger
    {
    public:
        KelThuzadGuardianShackleTrigger(PlayerbotAI* ai) : Trigger(ai, "kelthuzad guardian shackle", 1) {}
        bool IsActive() override;
    };

    class KelThuzadPhase1PositionTrigger : public Trigger
    {
    public:
        KelThuzadPhase1PositionTrigger(PlayerbotAI* ai) : Trigger(ai, "kelthuzad phase1 position", 1) {}
        bool IsActive() override;
    };

    class KelThuzadSpreadTrigger : public Trigger
    {
    public:
        KelThuzadSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "kelthuzad spread", 1) {}
        bool IsActive() override;
    };
}

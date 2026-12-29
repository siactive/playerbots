#pragma once
#include "DungeonActions.h"
#include "ChangeStrategyAction.h"
#include "UseItemAction.h"

namespace ai
{
    class MoltenCoreEnableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MoltenCoreEnableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable molten core strategy", "+molten core") {}
    };

    class MoltenCoreDisableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MoltenCoreDisableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable molten core strategy", "-molten core") {}
    };

    class McRaidMovementAction : public MovementAction
    {
    public:
        McRaidMovementAction(PlayerbotAI* ai, std::string name) : MovementAction(ai, name) {}
        using MovementAction::MoveNear;
        using MovementAction::MoveTo;
        using MovementAction::WaitForReach;
        using Action::SetDuration;
    };

    // 1. Lucifron (12118 + 12119)
    class LucifronEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        LucifronEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable lucifron fight strategy", "+lucifron") {}
    };
    class LucifronDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        LucifronDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable lucifron fight strategy", "-lucifron") {}
    };
    class LucifronMindControlAction : public McRaidMovementAction
    {
    public:
        LucifronMindControlAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "lucifron mind control") {}
        bool isPossible() override { return true; }
        bool ShouldReactionInterruptCast() const override { return true; }
        bool Execute(Event& event) override;
    };
    class LucifronProtectorFocusAction : public McRaidMovementAction
    {
    public:
        LucifronProtectorFocusAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "lucifron protector focus") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };
    class LucifronCleanseAction : public McRaidMovementAction
    {
    public:
        LucifronCleanseAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "lucifron cleanse") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    // 3. Gehennas (12259 + 11661)
    class GehennasEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GehennasEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable gehennas fight strategy", "+gehennas") {}
    };
    class GehennasDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GehennasDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable gehennas fight strategy", "-gehennas") {}
    };
    class GehennasDecurseAction : public McRaidMovementAction
    {
    public:
        GehennasDecurseAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "gehennas decurse") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };
    class GehennasRainOfFireAction : public McRaidMovementAction
    {
    public:
        GehennasRainOfFireAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "gehennas rain of fire") {}
        bool ShouldReactionInterruptCast() const override { return true; }
        bool Execute(Event& event) override;
    };
    class GehennasAddFocusAction : public McRaidMovementAction
    {
    public:
        GehennasAddFocusAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "gehennas add focus") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    // 4. Garr (12057 + 12099)
    class GarrEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GarrEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable garr fight strategy", "+garr") {}
    };
    class GarrDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GarrDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable garr fight strategy", "-garr") {}
    };
    class GarrBanishFireswornAction : public McRaidMovementAction
    {
    public:
        GarrBanishFireswornAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "garr banish firesworn") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };
    class GarrFireswornControlAction : public McRaidMovementAction
    {
    public:
        GarrFireswornControlAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "garr firesworn control") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };
    class GarrDispelAction : public McRaidMovementAction
    {
    public:
        GarrDispelAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "garr dispel") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    // 5. Shazzrah (12264)
    class ShazzrahEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        ShazzrahEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable shazzrah fight strategy", "+shazzrah") {}
    };
    class ShazzrahDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        ShazzrahDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable shazzrah fight strategy", "-shazzrah") {}
    };
    class ShazzrahBlinkSnapbackAction : public McRaidMovementAction
    {
    public:
        ShazzrahBlinkSnapbackAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "shazzrah blink snapback") {}
        bool isPossible() override { return true; }
        bool ShouldReactionInterruptCast() const override { return true; }
        bool Execute(Event& event) override;
    };
    class ShazzrahPurgeAction : public McRaidMovementAction
    {
    public:
        ShazzrahPurgeAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "shazzrah purge") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };
    class ShazzrahDecurseAction : public McRaidMovementAction
    {
    public:
        ShazzrahDecurseAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "shazzrah decurse") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };
    class ShazzrahMeleeEvadeAction : public McRaidMovementAction
    {
    public:
        ShazzrahMeleeEvadeAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "shazzrah melee evade") {}
        bool Execute(Event& event) override;
    };

    // 7. Sulfuron Harbinger (12098 + 11662)
    class SulfuronEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        SulfuronEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sulfuron fight strategy", "+sulfuron") {}
    };
    class SulfuronDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        SulfuronDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sulfuron fight strategy", "-sulfuron") {}
    };
    class SulfuronInterruptHealAction : public McRaidMovementAction
    {
    public:
        SulfuronInterruptHealAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "sulfuron interrupt heal") {}
        bool isPossible() override { return true; }
        bool ShouldReactionInterruptCast() const override { return true; }
        bool Execute(Event& event) override;
    };
    class SulfuronPriestFocusAction : public McRaidMovementAction
    {
    public:
        SulfuronPriestFocusAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "sulfuron priest focus") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };
    class SulfuronDispelAction : public McRaidMovementAction
    {
    public:
        SulfuronDispelAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "sulfuron dispel") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    // 8. Golemagg the Incinerator (11988 + 11672)
    class GolemaggEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GolemaggEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable golemagg fight strategy", "+golemagg") {}
    };
    class GolemaggDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GolemaggDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable golemagg fight strategy", "-golemagg") {}
    };
    class GolemaggBossFocusAction : public Action
    {
    public:
        GolemaggBossFocusAction(PlayerbotAI* ai) : Action(ai, "golemagg boss focus") {}
        bool Execute(Event& event) override;
    };
    class GolemaggRagerOfftankAction : public McRaidMovementAction
    {
    public:
        GolemaggRagerOfftankAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "golemagg rager offtank") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };
    class GolemaggTankAndMeleeAction : public McRaidMovementAction
    {
    public:
        GolemaggTankAndMeleeAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "golemagg tank and melee") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    // 9. Majordomo Executus (12018 + 11663 + 11664)
    class MajordomoEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MajordomoEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable majordomo fight strategy", "+majordomo") {}
    };
    class MajordomoDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MajordomoDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable majordomo fight strategy", "-majordomo") {}
    };
    class MajordomoReflectStopCastAction : public Action
    {
    public:
        MajordomoReflectStopCastAction(PlayerbotAI* ai) : Action(ai, "majordomo reflect stop cast") {}
        bool ShouldReactionInterruptCast() const override { return true; }
        bool Execute(Event& event) override;
    };
    class MajordomoPolymorphHealerAction : public McRaidMovementAction
    {
    public:
        MajordomoPolymorphHealerAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "majordomo polymorph healer") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };
    class MajordomoTargetPriorityAction : public McRaidMovementAction
    {
    public:
        MajordomoTargetPriorityAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "majordomo target priority") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };
    class MajordomoTankControlAction : public McRaidMovementAction
    {
    public:
        MajordomoTankControlAction(PlayerbotAI* ai) : McRaidMovementAction(ai, "majordomo tank control") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class MagmadarEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MagmadarEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable magmadar fight strategy", "+magmadar") {}
    };

    class MagmadarDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MagmadarDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable magmadar fight strategy", "-magmadar") {}
    };

    class MagmadarMoveAwayFromLavaBombAction : public MoveAwayFromHazard
    {
    public:
        MagmadarMoveAwayFromLavaBombAction(PlayerbotAI* ai) : MoveAwayFromHazard(ai, "move away from magmadar lava bomb") {}
    };

    class MagmadarMoveAwayAction : public MoveAwayFromCreature
    {
    public:
        MagmadarMoveAwayAction(PlayerbotAI* ai) : MoveAwayFromCreature(ai, "move away from magmadar", 11982, 31.0f) {}
    };

    class MagmadarTranquilizingShotAction : public Action
    {
    public:
        MagmadarTranquilizingShotAction(PlayerbotAI* ai) : Action(ai, "magmadar tranquilizing shot") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class MagmadarPanicCounterAction : public Action
    {
    public:
        MagmadarPanicCounterAction(PlayerbotAI* ai) : Action(ai, "magmadar panic counter") {}
        bool isUsefulWhenStunned() override { return true; }
        bool Execute(Event& event) override;
    };

    class GeddonEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GeddonEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable geddon fight strategy", "+geddon") {}
    };

    class GeddonDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GeddonDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable geddon fight strategy", "-geddon") {}
    };

    class GeddonLivingBombAction : public MovementAction
    {
    public:
        GeddonLivingBombAction(PlayerbotAI* ai) : MovementAction(ai, "geddon living bomb") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class GeddonInfernoMoveAwayAction : public MoveAwayFromCreature
    {
    public:
        GeddonInfernoMoveAwayAction(PlayerbotAI* ai) : MoveAwayFromCreature(ai, "move away from geddon inferno", 12056, 20.0f) {}
    };

    class GeddonIgniteManaDispelAction : public MovementAction
    {
    public:
        GeddonIgniteManaDispelAction(PlayerbotAI* ai) : MovementAction(ai, "geddon ignite mana dispel") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class GeddonArmageddonAction : public Action
    {
    public:
        GeddonArmageddonAction(PlayerbotAI* ai) : Action(ai, "geddon armageddon") {}
        bool isUsefulWhenStunned() override { return true; }
        bool Execute(Event& event) override;
    };

    class MajordomoSummonAction : public MovementAction
    {
    public:
        MajordomoSummonAction(PlayerbotAI* ai) : MovementAction(ai, "majordomo summon") {}
        bool Execute(Event& event) override;
    };

    class RagnarosEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        RagnarosEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable ragnaros fight strategy", "+ragnaros") {}
    };

    class RagnarosDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        RagnarosDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable ragnaros fight strategy", "-ragnaros") {}
    };

    class RagnarosWrathSnapbackAction : public MovementAction
    {
    public:
        RagnarosWrathSnapbackAction(PlayerbotAI* ai) : MovementAction(ai, "ragnaros wrath snapback") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class RagnarosOffTankStaggerAction : public MovementAction
    {
    public:
        RagnarosOffTankStaggerAction(PlayerbotAI* ai) : MovementAction(ai, "ragnaros off tank stagger") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class RagnarosFlameSpreadAction : public MoveAwayFromCreature
    {
    public:
        RagnarosFlameSpreadAction(PlayerbotAI* ai) : MoveAwayFromCreature(ai, "move away from ragnaros flame", 13148, 11.0f, true) {}
    };

    class RagnarosSonsOfFlameAction : public MovementAction
    {
    public:
        RagnarosSonsOfFlameAction(PlayerbotAI* ai) : MovementAction(ai, "ragnaros focus sons of flame") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class MoveToMCRuneAction : public MoveToAction
    {
    public:
        MoveToMCRuneAction(PlayerbotAI* ai) : MoveToAction(ai, "move to mc rune") { qualifier = "entry filter::{gos in sight,mc runes}"; }
    };

    class DouseMCRuneActionAqual : public UseItemIdAction
    {
    public:
        DouseMCRuneActionAqual(PlayerbotAI* ai) : UseItemIdAction(ai, "douse mc rune aqual") { qualifier = "{17333,entry filter::{gos close,mc runes}}"; }
    };

    class DouseMCRuneActionEternal : public UseItemIdAction
    {
    public:
        DouseMCRuneActionEternal(PlayerbotAI* ai) : UseItemIdAction(ai, "douse mc rune eternal") { qualifier = "{22754,entry filter::{gos close,mc runes}}"; }
    };
}

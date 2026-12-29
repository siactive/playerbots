#pragma once
#include "DungeonActions.h"
#include "ChangeStrategyAction.h"
#include "MovementActions.h"

namespace ai
{
    // Per-Dungeon Enable/Disable Actions (5 Classic Low-Tier Dungeons)
    class RfcEnableDungeonAction : public ChangeAllStrategyAction { public: RfcEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable ragefire chasm strategy", "+ragefire chasm") {} };
    class RfcDisableDungeonAction : public ChangeAllStrategyAction { public: RfcDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable ragefire chasm strategy", "-ragefire chasm") {} };
    class DeadmEnableDungeonAction : public ChangeAllStrategyAction { public: DeadmEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable deadmines strategy", "+deadmines") {} };
    class DeadmDisableDungeonAction : public ChangeAllStrategyAction { public: DeadmDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable deadmines strategy", "-deadmines") {} };
    class WcEnableDungeonAction : public ChangeAllStrategyAction { public: WcEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable wailing caverns strategy", "+wailing caverns") {} };
    class WcDisableDungeonAction : public ChangeAllStrategyAction { public: WcDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable wailing caverns strategy", "-wailing caverns") {} };
    class StockEnableDungeonAction : public ChangeAllStrategyAction { public: StockEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable stockade strategy", "+stockade") {} };
    class StockDisableDungeonAction : public ChangeAllStrategyAction { public: StockDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable stockade strategy", "-stockade") {} };
    class RfkEnableDungeonAction : public ChangeAllStrategyAction { public: RfkEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable razorfen kraul strategy", "+razorfen kraul") {} };
    class RfkDisableDungeonAction : public ChangeAllStrategyAction { public: RfkDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable razorfen kraul strategy", "-razorfen kraul") {} };

    // 1. Ragefire Chasm Enable/Disable & Mechanics
    class RfcEnableTaragamanAction : public ChangeAllStrategyAction { public: RfcEnableTaragamanAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable rfc taragaman fight strategy", "+rfc taragaman") {} };
    class RfcDisableTaragamanAction : public ChangeAllStrategyAction { public: RfcDisableTaragamanAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable rfc taragaman fight strategy", "-rfc taragaman") {} };
    class RfcEnableJergoshAction : public ChangeAllStrategyAction { public: RfcEnableJergoshAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable rfc jergosh fight strategy", "+rfc jergosh") {} };
    class RfcDisableJergoshAction : public ChangeAllStrategyAction { public: RfcDisableJergoshAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable rfc jergosh fight strategy", "-rfc jergosh") {} };

    class RfcTaragamanTauntAction : public MovementAction { public: RfcTaragamanTauntAction(PlayerbotAI* ai) : MovementAction(ai, "rfc taragaman taunt") {} bool Execute(Event& event) override; };
    class RfcTaragamanPositionAction : public MovementAction { public: RfcTaragamanPositionAction(PlayerbotAI* ai) : MovementAction(ai, "rfc taragaman position") {} bool Execute(Event& event) override; };
    class RfcJergoshInterruptAction : public Action { public: RfcJergoshInterruptAction(PlayerbotAI* ai) : Action(ai, "rfc jergosh interrupt") {} bool Execute(Event& event) override; };
    class RfcJergoshCleanseAction : public Action { public: RfcJergoshCleanseAction(PlayerbotAI* ai) : Action(ai, "rfc jergosh cleanse") {} bool Execute(Event& event) override; };

    // 2. The Deadmines Enable/Disable & Mechanics (prefix Deadm / "deadm ...")
    class DeadmEnableRhahkzorAction : public ChangeAllStrategyAction { public: DeadmEnableRhahkzorAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable deadm rhahkzor fight strategy", "+deadm rhahkzor") {} };
    class DeadmDisableRhahkzorAction : public ChangeAllStrategyAction { public: DeadmDisableRhahkzorAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable deadm rhahkzor fight strategy", "-deadm rhahkzor") {} };
    class DeadmEnableSneedAction : public ChangeAllStrategyAction { public: DeadmEnableSneedAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable deadm sneed fight strategy", "+deadm sneed") {} };
    class DeadmDisableSneedAction : public ChangeAllStrategyAction { public: DeadmDisableSneedAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable deadm sneed fight strategy", "-deadm sneed") {} };
    class DeadmEnableSmiteAction : public ChangeAllStrategyAction { public: DeadmEnableSmiteAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable deadm smite fight strategy", "+deadm smite") {} };
    class DeadmDisableSmiteAction : public ChangeAllStrategyAction { public: DeadmDisableSmiteAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable deadm smite fight strategy", "-deadm smite") {} };
    class DeadmEnableGreenskinAction : public ChangeAllStrategyAction { public: DeadmEnableGreenskinAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable deadm greenskin fight strategy", "+deadm greenskin") {} };
    class DeadmDisableGreenskinAction : public ChangeAllStrategyAction { public: DeadmDisableGreenskinAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable deadm greenskin fight strategy", "-deadm greenskin") {} };
    class DeadmEnableVanCleefAction : public ChangeAllStrategyAction { public: DeadmEnableVanCleefAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable deadm vancleef fight strategy", "+deadm vancleef") {} };
    class DeadmDisableVanCleefAction : public ChangeAllStrategyAction { public: DeadmDisableVanCleefAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable deadm vancleef fight strategy", "-deadm vancleef") {} };

    class DeadmRhahkzorInterruptAction : public Action { public: DeadmRhahkzorInterruptAction(PlayerbotAI* ai) : Action(ai, "deadm rhahkzor interrupt") {} bool Execute(Event& event) override; };
    class DeadmRhahkzorTankAction : public Action { public: DeadmRhahkzorTankAction(PlayerbotAI* ai) : Action(ai, "deadm rhahkzor tank") {} bool Execute(Event& event) override; };
    class DeadmSneedFearDispelAction : public Action { public: DeadmSneedFearDispelAction(PlayerbotAI* ai) : Action(ai, "deadm sneed fear dispel") {} bool Execute(Event& event) override; };
    class DeadmSneedEjectAction : public Action { public: DeadmSneedEjectAction(PlayerbotAI* ai) : Action(ai, "deadm sneed eject") {} bool Execute(Event& event) override; };
    class DeadmSmiteReacquireAction : public MovementAction { public: DeadmSmiteReacquireAction(PlayerbotAI* ai) : MovementAction(ai, "deadm smite reacquire") {} bool Execute(Event& event) override; };
    class DeadmGreenskinInterruptAction : public Action { public: DeadmGreenskinInterruptAction(PlayerbotAI* ai) : Action(ai, "deadm greenskin interrupt") {} bool Execute(Event& event) override; };
    class DeadmGreenskinMechanicsAction : public MovementAction { public: DeadmGreenskinMechanicsAction(PlayerbotAI* ai) : MovementAction(ai, "deadm greenskin mechanics") {} bool Execute(Event& event) override; };
    class DeadmVanCleefAddsAction : public Action { public: DeadmVanCleefAddsAction(PlayerbotAI* ai) : Action(ai, "deadm vancleef adds") {} bool Execute(Event& event) override; };

    // 3. Wailing Caverns Enable/Disable & Mechanics
    class WcEnableFanglordsAction : public ChangeAllStrategyAction { public: WcEnableFanglordsAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable wc fanglords fight strategy", "+wc fanglords") {} };
    class WcDisableFanglordsAction : public ChangeAllStrategyAction { public: WcDisableFanglordsAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable wc fanglords fight strategy", "-wc fanglords") {} };
    class WcEnableVerdanAction : public ChangeAllStrategyAction { public: WcEnableVerdanAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable wc verdan fight strategy", "+wc verdan") {} };
    class WcDisableVerdanAction : public ChangeAllStrategyAction { public: WcDisableVerdanAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable wc verdan fight strategy", "-wc verdan") {} };
    class WcEnableMutanusAction : public ChangeAllStrategyAction { public: WcEnableMutanusAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable wc mutanus fight strategy", "+wc mutanus") {} };
    class WcDisableMutanusAction : public ChangeAllStrategyAction { public: WcDisableMutanusAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable wc mutanus fight strategy", "-wc mutanus") {} };

    class WcFanglordsInterruptAction : public Action { public: WcFanglordsInterruptAction(PlayerbotAI* ai) : Action(ai, "wc fanglords interrupt") {} bool Execute(Event& event) override; };
    class WcFanglordsDispelSnareAction : public Action { public: WcFanglordsDispelSnareAction(PlayerbotAI* ai) : Action(ai, "wc fanglords dispel snare") {} bool Execute(Event& event) override; };
    class WcVerdanInterruptAction : public Action { public: WcVerdanInterruptAction(PlayerbotAI* ai) : Action(ai, "wc verdan interrupt") {} bool Execute(Event& event) override; };
    class WcVerdanMechanicsAction : public Action { public: WcVerdanMechanicsAction(PlayerbotAI* ai) : Action(ai, "wc verdan mechanics") {} bool Execute(Event& event) override; };
    class WcMutanusInterruptAction : public Action { public: WcMutanusInterruptAction(PlayerbotAI* ai) : Action(ai, "wc mutanus interrupt") {} bool Execute(Event& event) override; };
    class WcMutanusDispelTauntAction : public Action { public: WcMutanusDispelTauntAction(PlayerbotAI* ai) : Action(ai, "wc mutanus dispel taunt") {} bool Execute(Event& event) override; };

    // 4. The Stockade Enable/Disable & Mechanics
    class StockEnableTargorrAction : public ChangeAllStrategyAction { public: StockEnableTargorrAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable stock targorr fight strategy", "+stock targorr") {} };
    class StockDisableTargorrAction : public ChangeAllStrategyAction { public: StockDisableTargorrAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable stock targorr fight strategy", "-stock targorr") {} };
    class StockEnableHamhockAction : public ChangeAllStrategyAction { public: StockEnableHamhockAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable stock hamhock fight strategy", "+stock hamhock") {} };
    class StockDisableHamhockAction : public ChangeAllStrategyAction { public: StockDisableHamhockAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable stock hamhock fight strategy", "-stock hamhock") {} };
    class StockEnableBazilAction : public ChangeAllStrategyAction { public: StockEnableBazilAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable stock bazil fight strategy", "+stock bazil") {} };
    class StockDisableBazilAction : public ChangeAllStrategyAction { public: StockDisableBazilAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable stock bazil fight strategy", "-stock bazil") {} };

    class StockTargorrMechanicsAction : public Action { public: StockTargorrMechanicsAction(PlayerbotAI* ai) : Action(ai, "stock targorr mechanics") {} bool Execute(Event& event) override; };
    class StockHamhockInterruptPurgeAction : public Action { public: StockHamhockInterruptPurgeAction(PlayerbotAI* ai) : Action(ai, "stock hamhock interrupt purge") {} bool Execute(Event& event) override; };
    class StockHamhockSpreadAction : public MovementAction { public: StockHamhockSpreadAction(PlayerbotAI* ai) : MovementAction(ai, "stock hamhock spread") {} bool Execute(Event& event) override; };
    class StockBazilDispelFearAction : public Action { public: StockBazilDispelFearAction(PlayerbotAI* ai) : Action(ai, "stock bazil dispel fear") {} bool Execute(Event& event) override; };
    class StockBazilSnareAction : public Action { public: StockBazilSnareAction(PlayerbotAI* ai) : Action(ai, "stock bazil snare") {} bool Execute(Event& event) override; };

    // 5. Razorfen Kraul Enable/Disable & Mechanics
    class RfkEnableHalmgarAction : public ChangeAllStrategyAction { public: RfkEnableHalmgarAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable rfk halmgar fight strategy", "+rfk halmgar") {} };
    class RfkDisableHalmgarAction : public ChangeAllStrategyAction { public: RfkDisableHalmgarAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable rfk halmgar fight strategy", "-rfk halmgar") {} };
    class RfkEnableJargbaAction : public ChangeAllStrategyAction { public: RfkEnableJargbaAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable rfk jargba fight strategy", "+rfk jargba") {} };
    class RfkDisableJargbaAction : public ChangeAllStrategyAction { public: RfkDisableJargbaAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable rfk jargba fight strategy", "-rfk jargba") {} };
    class RfkEnableRamtuskAction : public ChangeAllStrategyAction { public: RfkEnableRamtuskAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable rfk ramtusk fight strategy", "+rfk ramtusk") {} };
    class RfkDisableRamtuskAction : public ChangeAllStrategyAction { public: RfkDisableRamtuskAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable rfk ramtusk fight strategy", "-rfk ramtusk") {} };
    class RfkEnableCharlgaAction : public ChangeAllStrategyAction { public: RfkEnableCharlgaAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable rfk charlga fight strategy", "+rfk charlga") {} };
    class RfkDisableCharlgaAction : public ChangeAllStrategyAction { public: RfkDisableCharlgaAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable rfk charlga fight strategy", "-rfk charlga") {} };

    class RfkHalmgarInterruptAction : public Action { public: RfkHalmgarInterruptAction(PlayerbotAI* ai) : Action(ai, "rfk halmgar interrupt") {} bool Execute(Event& event) override; };
    class RfkHalmgarTotemsAddsAction : public MovementAction { public: RfkHalmgarTotemsAddsAction(PlayerbotAI* ai) : MovementAction(ai, "rfk halmgar totems adds") {} bool Execute(Event& event) override; };
    class RfkJargbaInterruptMcAction : public Action { public: RfkJargbaInterruptMcAction(PlayerbotAI* ai) : Action(ai, "rfk jargba interrupt mc") {} bool Execute(Event& event) override; };
    class RfkJargbaAddsAction : public Action { public: RfkJargbaAddsAction(PlayerbotAI* ai) : Action(ai, "rfk jargba adds") {} bool Execute(Event& event) override; };
    class RfkRamtuskSpearhideAction : public Action { public: RfkRamtuskSpearhideAction(PlayerbotAI* ai) : Action(ai, "rfk ramtusk spearhide") {} bool Execute(Event& event) override; };
    class RfkRamtuskDispelTankAction : public MovementAction { public: RfkRamtuskDispelTankAction(PlayerbotAI* ai) : MovementAction(ai, "rfk ramtusk dispel tank") {} bool Execute(Event& event) override; };
    class RfkCharlgaInterruptPurgeAction : public Action { public: RfkCharlgaInterruptPurgeAction(PlayerbotAI* ai) : Action(ai, "rfk charlga interrupt purge") {} bool Execute(Event& event) override; };
    class RfkCharlgaSpreadAction : public MovementAction { public: RfkCharlgaSpreadAction(PlayerbotAI* ai) : MovementAction(ai, "rfk charlga spread") {} bool Execute(Event& event) override; };
}

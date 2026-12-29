#pragma once
#include "DungeonActions.h"
#include "ChangeStrategyAction.h"
#include "MovementActions.h"

namespace ai
{
    // Per-Dungeon Enable/Disable Actions
    class SfkEnableDungeonAction : public ChangeAllStrategyAction { public: SfkEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable shadowfang keep strategy", "+shadowfang keep") {} };
    class SfkDisableDungeonAction : public ChangeAllStrategyAction { public: SfkDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable shadowfang keep strategy", "-shadowfang keep") {} };
    class BfdEnableDungeonAction : public ChangeAllStrategyAction { public: BfdEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable blackfathom deeps strategy", "+blackfathom deeps") {} };
    class BfdDisableDungeonAction : public ChangeAllStrategyAction { public: BfdDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable blackfathom deeps strategy", "-blackfathom deeps") {} };
    class GnomerEnableDungeonAction : public ChangeAllStrategyAction { public: GnomerEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable gnomeregan strategy", "+gnomeregan") {} };
    class GnomerDisableDungeonAction : public ChangeAllStrategyAction { public: GnomerDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable gnomeregan strategy", "-gnomeregan") {} };
    class RfdEnableDungeonAction : public ChangeAllStrategyAction { public: RfdEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable razorfen downs strategy", "+razorfen downs") {} };
    class RfdDisableDungeonAction : public ChangeAllStrategyAction { public: RfdDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable razorfen downs strategy", "-razorfen downs") {} };
    class UldEnableDungeonAction : public ChangeAllStrategyAction { public: UldEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable uldaman strategy", "+uldaman") {} };
    class UldDisableDungeonAction : public ChangeAllStrategyAction { public: UldDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable uldaman strategy", "-uldaman") {} };
    class ZfEnableDungeonAction : public ChangeAllStrategyAction { public: ZfEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable zulfarrak strategy", "+zulfarrak") {} };
    class ZfDisableDungeonAction : public ChangeAllStrategyAction { public: ZfDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable zulfarrak strategy", "-zulfarrak") {} };
    class MaraEnableDungeonAction : public ChangeAllStrategyAction { public: MaraEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable maraudon strategy", "+maraudon") {} };
    class MaraDisableDungeonAction : public ChangeAllStrategyAction { public: MaraDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable maraudon strategy", "-maraudon") {} };
    class StEnableDungeonAction : public ChangeAllStrategyAction { public: StEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sunken temple strategy", "+sunken temple") {} };
    class StDisableDungeonAction : public ChangeAllStrategyAction { public: StDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sunken temple strategy", "-sunken temple") {} };

    // 1. SFK Enable/Disable & Mechanics
    class SfkEnableArugalAction : public ChangeAllStrategyAction { public: SfkEnableArugalAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sfk arugal fight strategy", "+sfk arugal") {} };
    class SfkDisableArugalAction : public ChangeAllStrategyAction { public: SfkDisableArugalAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sfk arugal fight strategy", "-sfk arugal") {} };
    class SfkEnableNandosAction : public ChangeAllStrategyAction { public: SfkEnableNandosAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sfk nandos fight strategy", "+sfk nandos") {} };
    class SfkDisableNandosAction : public ChangeAllStrategyAction { public: SfkDisableNandosAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sfk nandos fight strategy", "-sfk nandos") {} };
    class SfkEnableOdoAction : public ChangeAllStrategyAction { public: SfkEnableOdoAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sfk odo fight strategy", "+sfk odo") {} };
    class SfkDisableOdoAction : public ChangeAllStrategyAction { public: SfkDisableOdoAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sfk odo fight strategy", "-sfk odo") {} };

    class SfkArugalDecurseAction : public Action { public: SfkArugalDecurseAction(PlayerbotAI* ai) : Action(ai, "sfk arugal decurse") {} bool Execute(Event& event) override; };
    class SfkArugalInterruptAction : public Action { public: SfkArugalInterruptAction(PlayerbotAI* ai) : Action(ai, "sfk arugal interrupt") {} bool Execute(Event& event) override; };
    class SfkArugalRepositionAction : public MovementAction { public: SfkArugalRepositionAction(PlayerbotAI* ai) : MovementAction(ai, "sfk arugal reposition") {} bool Execute(Event& event) override; };
    class SfkNandosWorgsAction : public Action { public: SfkNandosWorgsAction(PlayerbotAI* ai) : Action(ai, "sfk nandos worgs") {} bool Execute(Event& event) override; };
    class SfkOdoRageAction : public Action { public: SfkOdoRageAction(PlayerbotAI* ai) : Action(ai, "sfk odo rage") {} bool Execute(Event& event) override; };

    // 2. BFD Enable/Disable & Mechanics
    class BfdEnableKelrisAction : public ChangeAllStrategyAction { public: BfdEnableKelrisAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable bfd kelris fight strategy", "+bfd kelris") {} };
    class BfdDisableKelrisAction : public ChangeAllStrategyAction { public: BfdDisableKelrisAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable bfd kelris fight strategy", "-bfd kelris") {} };
    class BfdEnableAkumaiAction : public ChangeAllStrategyAction { public: BfdEnableAkumaiAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable bfd akumai fight strategy", "+bfd akumai") {} };
    class BfdDisableAkumaiAction : public ChangeAllStrategyAction { public: BfdDisableAkumaiAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable bfd akumai fight strategy", "-bfd akumai") {} };

    class BfdKelrisInterruptAction : public Action { public: BfdKelrisInterruptAction(PlayerbotAI* ai) : Action(ai, "bfd kelris interrupt") {} bool Execute(Event& event) override; };
    class BfdKelrisDispelAction : public Action { public: BfdKelrisDispelAction(PlayerbotAI* ai) : Action(ai, "bfd kelris dispel") {} bool Execute(Event& event) override; };
    class BfdAkumaiPoisonAction : public Action { public: BfdAkumaiPoisonAction(PlayerbotAI* ai) : Action(ai, "bfd akumai poison") {} bool Execute(Event& event) override; };
    class BfdAkumaiFlankAction : public MovementAction { public: BfdAkumaiFlankAction(PlayerbotAI* ai) : MovementAction(ai, "bfd akumai flank") {} bool Execute(Event& event) override; };

    // 3. Gnomeregan Enable/Disable & Mechanics
    class GnomerEnableElectrocutionerAction : public ChangeAllStrategyAction { public: GnomerEnableElectrocutionerAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable gnomer electrocutioner fight strategy", "+gnomer electrocutioner") {} };
    class GnomerDisableElectrocutionerAction : public ChangeAllStrategyAction { public: GnomerDisableElectrocutionerAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable gnomer electrocutioner fight strategy", "-gnomer electrocutioner") {} };
    class GnomerEnablePummelerAction : public ChangeAllStrategyAction { public: GnomerEnablePummelerAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable gnomer pummeler fight strategy", "+gnomer pummeler") {} };
    class GnomerDisablePummelerAction : public ChangeAllStrategyAction { public: GnomerDisablePummelerAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable gnomer pummeler fight strategy", "-gnomer pummeler") {} };
    class GnomerEnableThermapluggAction : public ChangeAllStrategyAction { public: GnomerEnableThermapluggAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable gnomer thermaplugg fight strategy", "+gnomer thermaplugg") {} };
    class GnomerDisableThermapluggAction : public ChangeAllStrategyAction { public: GnomerDisableThermapluggAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable gnomer thermaplugg fight strategy", "-gnomer thermaplugg") {} };

    class GnomerElectrocutionerInterruptAction : public Action { public: GnomerElectrocutionerInterruptAction(PlayerbotAI* ai) : Action(ai, "gnomer electrocutioner interrupt") {} bool Execute(Event& event) override; };
    class GnomerElectrocutionerSpreadAction : public MovementAction { public: GnomerElectrocutionerSpreadAction(PlayerbotAI* ai) : MovementAction(ai, "gnomer electrocutioner spread") {} bool Execute(Event& event) override; };
    class GnomerPummelerFlankAction : public MovementAction { public: GnomerPummelerFlankAction(PlayerbotAI* ai) : MovementAction(ai, "gnomer pummeler flank") {} bool Execute(Event& event) override; };
    class GnomerThermapluggBombEvadeAction : public MovementAction { public: GnomerThermapluggBombEvadeAction(PlayerbotAI* ai) : MovementAction(ai, "gnomer thermaplugg bomb evade") {} bool Execute(Event& event) override; bool ShouldReactionInterruptCast() const override { return true; } };
    class GnomerThermapluggBombFocusAction : public Action { public: GnomerThermapluggBombFocusAction(PlayerbotAI* ai) : Action(ai, "gnomer thermaplugg bomb focus") {} bool Execute(Event& event) override; };
    class GnomerThermapluggTauntAction : public Action { public: GnomerThermapluggTauntAction(PlayerbotAI* ai) : Action(ai, "gnomer thermaplugg taunt") {} bool Execute(Event& event) override; };

    // 4. RFD Enable/Disable & Mechanics
    class RfdEnableAmnennarAction : public ChangeAllStrategyAction { public: RfdEnableAmnennarAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable rfd amnennar fight strategy", "+rfd amnennar") {} };
    class RfdDisableAmnennarAction : public ChangeAllStrategyAction { public: RfdDisableAmnennarAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable rfd amnennar fight strategy", "-rfd amnennar") {} };
    class RfdEnablePlaguemawAction : public ChangeAllStrategyAction { public: RfdEnablePlaguemawAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable rfd plaguemaw fight strategy", "+rfd plaguemaw") {} };
    class RfdDisablePlaguemawAction : public ChangeAllStrategyAction { public: RfdDisablePlaguemawAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable rfd plaguemaw fight strategy", "-rfd plaguemaw") {} };
    class RfdEnableMordreshAction : public ChangeAllStrategyAction { public: RfdEnableMordreshAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable rfd mordresh fight strategy", "+rfd mordresh") {} };
    class RfdDisableMordreshAction : public ChangeAllStrategyAction { public: RfdDisableMordreshAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable rfd mordresh fight strategy", "-rfd mordresh") {} };

    class RfdAmnennarInterruptAction : public Action { public: RfdAmnennarInterruptAction(PlayerbotAI* ai) : Action(ai, "rfd amnennar interrupt") {} bool Execute(Event& event) override; };
    class RfdAmnennarSpectresAction : public Action { public: RfdAmnennarSpectresAction(PlayerbotAI* ai) : Action(ai, "rfd amnennar spectres") {} bool Execute(Event& event) override; };
    class RfdAmnennarDispelAction : public Action { public: RfdAmnennarDispelAction(PlayerbotAI* ai) : Action(ai, "rfd amnennar dispel") {} bool Execute(Event& event) override; };
    class RfdPlaguemawDiseaseAction : public Action { public: RfdPlaguemawDiseaseAction(PlayerbotAI* ai) : Action(ai, "rfd plaguemaw disease") {} bool Execute(Event& event) override; };
    class RfdMordreshInterruptAction : public Action { public: RfdMordreshInterruptAction(PlayerbotAI* ai) : Action(ai, "rfd mordresh interrupt") {} bool Execute(Event& event) override; };

    // 5. Uldaman Enable/Disable & Mechanics
    class UldEnableArchaedasAction : public ChangeAllStrategyAction { public: UldEnableArchaedasAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable uld archaedas fight strategy", "+uld archaedas") {} };
    class UldDisableArchaedasAction : public ChangeAllStrategyAction { public: UldDisableArchaedasAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable uld archaedas fight strategy", "-uld archaedas") {} };
    class UldEnableIronayaAction : public ChangeAllStrategyAction { public: UldEnableIronayaAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable uld ironaya fight strategy", "+uld ironaya") {} };
    class UldDisableIronayaAction : public ChangeAllStrategyAction { public: UldDisableIronayaAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable uld ironaya fight strategy", "-uld ironaya") {} };
    class UldEnableStoneKeeperAction : public ChangeAllStrategyAction { public: UldEnableStoneKeeperAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable uld stone keeper fight strategy", "+uld stone keeper") {} };
    class UldDisableStoneKeeperAction : public ChangeAllStrategyAction { public: UldDisableStoneKeeperAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable uld stone keeper fight strategy", "-uld stone keeper") {} };

    class UldArchaedasAddsAction : public Action { public: UldArchaedasAddsAction(PlayerbotAI* ai) : Action(ai, "uld archaedas adds") {} bool Execute(Event& event) override; };
    class UldIronayaFlankTauntAction : public MovementAction { public: UldIronayaFlankTauntAction(PlayerbotAI* ai) : MovementAction(ai, "uld ironaya flank taunt") {} bool Execute(Event& event) override; };
    class UldStoneKeeperEvadeAction : public MovementAction { public: UldStoneKeeperEvadeAction(PlayerbotAI* ai) : MovementAction(ai, "uld stone keeper evade") {} bool Execute(Event& event) override; bool ShouldReactionInterruptCast() const override { return true; } };

    // 6. Zul'Farrak Enable/Disable & Mechanics
    class ZfEnableZumrahAction : public ChangeAllStrategyAction { public: ZfEnableZumrahAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable zf zumrah fight strategy", "+zf zumrah") {} };
    class ZfDisableZumrahAction : public ChangeAllStrategyAction { public: ZfDisableZumrahAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable zf zumrah fight strategy", "-zf zumrah") {} };
    class ZfEnableGahzrillaAction : public ChangeAllStrategyAction { public: ZfEnableGahzrillaAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable zf gahzrilla fight strategy", "+zf gahzrilla") {} };
    class ZfDisableGahzrillaAction : public ChangeAllStrategyAction { public: ZfDisableGahzrillaAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable zf gahzrilla fight strategy", "-zf gahzrilla") {} };
    class ZfEnableAntusulAction : public ChangeAllStrategyAction { public: ZfEnableAntusulAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable zf antusul fight strategy", "+zf antusul") {} };
    class ZfDisableAntusulAction : public ChangeAllStrategyAction { public: ZfDisableAntusulAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable zf antusul fight strategy", "-zf antusul") {} };
    class ZfEnableUkorzAction : public ChangeAllStrategyAction { public: ZfEnableUkorzAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable zf ukorz fight strategy", "+zf ukorz") {} };
    class ZfDisableUkorzAction : public ChangeAllStrategyAction { public: ZfDisableUkorzAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable zf ukorz fight strategy", "-zf ukorz") {} };

    class ZfZumrahInterruptAction : public Action { public: ZfZumrahInterruptAction(PlayerbotAI* ai) : Action(ai, "zf zumrah interrupt") {} bool Execute(Event& event) override; };
    class ZfZumrahWardAddsAction : public Action { public: ZfZumrahWardAddsAction(PlayerbotAI* ai) : Action(ai, "zf zumrah ward adds") {} bool Execute(Event& event) override; };
    class ZfGahzrillaDispelAction : public Action { public: ZfGahzrillaDispelAction(PlayerbotAI* ai) : Action(ai, "zf gahzrilla dispel") {} bool Execute(Event& event) override; };
    class ZfGahzrillaTauntAction : public Action { public: ZfGahzrillaTauntAction(PlayerbotAI* ai) : Action(ai, "zf gahzrilla taunt") {} bool Execute(Event& event) override; };
    class ZfAntusulInterruptAction : public Action { public: ZfAntusulInterruptAction(PlayerbotAI* ai) : Action(ai, "zf antusul interrupt") {} bool Execute(Event& event) override; };
    class ZfAntusulTotemsAddsAction : public Action { public: ZfAntusulTotemsAddsAction(PlayerbotAI* ai) : Action(ai, "zf antusul totems adds") {} bool Execute(Event& event) override; };
    class ZfUkorzAddsFlankAction : public MovementAction { public: ZfUkorzAddsFlankAction(PlayerbotAI* ai) : MovementAction(ai, "zf ukorz adds flank") {} bool Execute(Event& event) override; };

    // 7. Maraudon Enable/Disable & Mechanics
    class MaraEnablePrincessAction : public ChangeAllStrategyAction { public: MaraEnablePrincessAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable mara princess fight strategy", "+mara princess") {} };
    class MaraDisablePrincessAction : public ChangeAllStrategyAction { public: MaraDisablePrincessAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable mara princess fight strategy", "-mara princess") {} };
    class MaraEnableNoxxionAction : public ChangeAllStrategyAction { public: MaraEnableNoxxionAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable mara noxxion fight strategy", "+mara noxxion") {} };
    class MaraDisableNoxxionAction : public ChangeAllStrategyAction { public: MaraDisableNoxxionAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable mara noxxion fight strategy", "-mara noxxion") {} };
    class MaraEnableCelebrasAction : public ChangeAllStrategyAction { public: MaraEnableCelebrasAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable mara celebras fight strategy", "+mara celebras") {} };
    class MaraDisableCelebrasAction : public ChangeAllStrategyAction { public: MaraDisableCelebrasAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable mara celebras fight strategy", "-mara celebras") {} };
    class MaraEnableGizlockAction : public ChangeAllStrategyAction { public: MaraEnableGizlockAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable mara gizlock fight strategy", "+mara gizlock") {} };
    class MaraDisableGizlockAction : public ChangeAllStrategyAction { public: MaraDisableGizlockAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable mara gizlock fight strategy", "-mara gizlock") {} };
    class MaraEnableLandslideAction : public ChangeAllStrategyAction { public: MaraEnableLandslideAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable mara landslide fight strategy", "+mara landslide") {} };
    class MaraDisableLandslideAction : public ChangeAllStrategyAction { public: MaraDisableLandslideAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable mara landslide fight strategy", "-mara landslide") {} };

    class MaraPrincessEvadeAction : public MovementAction { public: MaraPrincessEvadeAction(PlayerbotAI* ai) : MovementAction(ai, "mara princess evade") {} bool Execute(Event& event) override; bool ShouldReactionInterruptCast() const override { return true; } };
    class MaraPrincessFearAction : public Action { public: MaraPrincessFearAction(PlayerbotAI* ai) : Action(ai, "mara princess fear") {} bool Execute(Event& event) override; };
    class MaraPrincessTauntAction : public Action { public: MaraPrincessTauntAction(PlayerbotAI* ai) : Action(ai, "mara princess taunt") {} bool Execute(Event& event) override; };
    class MaraNoxxionSpawnsAction : public Action { public: MaraNoxxionSpawnsAction(PlayerbotAI* ai) : Action(ai, "mara noxxion spawns") {} bool Execute(Event& event) override; };
    class MaraNoxxionPoisonAction : public Action { public: MaraNoxxionPoisonAction(PlayerbotAI* ai) : Action(ai, "mara noxxion poison") {} bool Execute(Event& event) override; };
    class MaraCelebrasInterruptAction : public Action { public: MaraCelebrasInterruptAction(PlayerbotAI* ai) : Action(ai, "mara celebras interrupt") {} bool Execute(Event& event) override; };
    class MaraCelebrasAddsAction : public Action { public: MaraCelebrasAddsAction(PlayerbotAI* ai) : Action(ai, "mara celebras adds") {} bool Execute(Event& event) override; };
    class MaraCelebrasDispelAction : public Action { public: MaraCelebrasDispelAction(PlayerbotAI* ai) : Action(ai, "mara celebras dispel") {} bool Execute(Event& event) override; };
    class MaraGizlockFlankSpreadAction : public MovementAction { public: MaraGizlockFlankSpreadAction(PlayerbotAI* ai) : MovementAction(ai, "mara gizlock flank spread") {} bool Execute(Event& event) override; bool ShouldReactionInterruptCast() const override { return true; } };
    class MaraLandslideAddsTauntAction : public Action { public: MaraLandslideAddsTauntAction(PlayerbotAI* ai) : Action(ai, "mara landslide adds taunt") {} bool Execute(Event& event) override; };

    // 8. Sunken Temple Enable/Disable & Mechanics
    class StEnableEranikusAction : public ChangeAllStrategyAction { public: StEnableEranikusAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable st eranikus fight strategy", "+st eranikus") {} };
    class StDisableEranikusAction : public ChangeAllStrategyAction { public: StDisableEranikusAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable st eranikus fight strategy", "-st eranikus") {} };
    class StEnableJammalanAction : public ChangeAllStrategyAction { public: StEnableJammalanAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable st jammalan fight strategy", "+st jammalan") {} };
    class StDisableJammalanAction : public ChangeAllStrategyAction { public: StDisableJammalanAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable st jammalan fight strategy", "-st jammalan") {} };
    class StEnableDrakesAction : public ChangeAllStrategyAction { public: StEnableDrakesAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable st drakes fight strategy", "+st drakes") {} };
    class StDisableDrakesAction : public ChangeAllStrategyAction { public: StDisableDrakesAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable st drakes fight strategy", "-st drakes") {} };

    class StEranikusDispelAction : public Action { public: StEranikusDispelAction(PlayerbotAI* ai) : Action(ai, "st eranikus dispel") {} bool Execute(Event& event) override; };
    class StEranikusFlankTauntAction : public MovementAction { public: StEranikusFlankTauntAction(PlayerbotAI* ai) : MovementAction(ai, "st eranikus flank taunt") {} bool Execute(Event& event) override; };
    class StJammalanInterruptAction : public Action { public: StJammalanInterruptAction(PlayerbotAI* ai) : Action(ai, "st jammalan interrupt") {} bool Execute(Event& event) override; };
    class StJammalanTotemOgomAction : public Action { public: StJammalanTotemOgomAction(PlayerbotAI* ai) : Action(ai, "st jammalan totem ogom") {} bool Execute(Event& event) override; };
    class StJammalanDispelHexAction : public Action { public: StJammalanDispelHexAction(PlayerbotAI* ai) : Action(ai, "st jammalan dispel hex") {} bool Execute(Event& event) override; };
    class StDrakesFlankTauntAction : public MovementAction { public: StDrakesFlankTauntAction(PlayerbotAI* ai) : MovementAction(ai, "st drakes flank taunt") {} bool Execute(Event& event) override; };
}

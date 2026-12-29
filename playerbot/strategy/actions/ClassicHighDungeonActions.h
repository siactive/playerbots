#pragma once
#include "DungeonActions.h"
#include "ChangeStrategyAction.h"
#include "MovementActions.h"

namespace ai
{
    // 5 Per-Dungeon Enable/Disable Actions
    class BrdEnableDungeonAction : public ChangeAllStrategyAction { public: BrdEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable blackrock depths strategy", "+blackrock depths") {} };
    class BrdDisableDungeonAction : public ChangeAllStrategyAction { public: BrdDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable blackrock depths strategy", "-blackrock depths") {} };
    class BrsEnableDungeonAction : public ChangeAllStrategyAction { public: BrsEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable blackrock spire strategy", "+blackrock spire") {} };
    class BrsDisableDungeonAction : public ChangeAllStrategyAction { public: BrsDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable blackrock spire strategy", "-blackrock spire") {} };
    class DmEnableDungeonAction : public ChangeAllStrategyAction { public: DmEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dire maul strategy", "+dire maul") {} };
    class DmDisableDungeonAction : public ChangeAllStrategyAction { public: DmDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dire maul strategy", "-dire maul") {} };
    class ScholoEnableDungeonAction : public ChangeAllStrategyAction { public: ScholoEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable scholomance strategy", "+scholomance") {} };
    class ScholoDisableDungeonAction : public ChangeAllStrategyAction { public: ScholoDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable scholomance strategy", "-scholomance") {} };
    class StratEnableDungeonAction : public ChangeAllStrategyAction { public: StratEnableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable stratholme strategy", "+stratholme") {} };
    class StratDisableDungeonAction : public ChangeAllStrategyAction { public: StratDisableDungeonAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable stratholme strategy", "-stratholme") {} };

    // 1. Blackrock Depths (Map 230)
    class BrdEnableEmperorAction : public ChangeAllStrategyAction { public: BrdEnableEmperorAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brd emperor fight strategy", "+brd emperor") {} };
    class BrdDisableEmperorAction : public ChangeAllStrategyAction { public: BrdDisableEmperorAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brd emperor fight strategy", "-brd emperor") {} };
    class BrdEnableFlamelashAction : public ChangeAllStrategyAction { public: BrdEnableFlamelashAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brd flamelash fight strategy", "+brd flamelash") {} };
    class BrdDisableFlamelashAction : public ChangeAllStrategyAction { public: BrdDisableFlamelashAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brd flamelash fight strategy", "-brd flamelash") {} };
    class BrdEnableAngerforgeAction : public ChangeAllStrategyAction { public: BrdEnableAngerforgeAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brd angerforge fight strategy", "+brd angerforge") {} };
    class BrdDisableAngerforgeAction : public ChangeAllStrategyAction { public: BrdDisableAngerforgeAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brd angerforge fight strategy", "-brd angerforge") {} };
    class BrdEnableBaelgarAction : public ChangeAllStrategyAction { public: BrdEnableBaelgarAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brd baelgar fight strategy", "+brd baelgar") {} };
    class BrdDisableBaelgarAction : public ChangeAllStrategyAction { public: BrdDisableBaelgarAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brd baelgar fight strategy", "-brd baelgar") {} };
    class BrdEnableLoregrainAction : public ChangeAllStrategyAction { public: BrdEnableLoregrainAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brd loregrain fight strategy", "+brd loregrain") {} };
    class BrdDisableLoregrainAction : public ChangeAllStrategyAction { public: BrdDisableLoregrainAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brd loregrain fight strategy", "-brd loregrain") {} };
    class BrdEnableGerstahnAction : public ChangeAllStrategyAction { public: BrdEnableGerstahnAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brd gerstahn fight strategy", "+brd gerstahn") {} };
    class BrdDisableGerstahnAction : public ChangeAllStrategyAction { public: BrdDisableGerstahnAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brd gerstahn fight strategy", "-brd gerstahn") {} };
    class BrdEnableIncendiusAction : public ChangeAllStrategyAction { public: BrdEnableIncendiusAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brd incendius fight strategy", "+brd incendius") {} };
    class BrdDisableIncendiusAction : public ChangeAllStrategyAction { public: BrdDisableIncendiusAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brd incendius fight strategy", "-brd incendius") {} };
    class BrdEnableDarkvireMagmusAction : public ChangeAllStrategyAction { public: BrdEnableDarkvireMagmusAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brd darkvire magmus fight strategy", "+brd darkvire magmus") {} };
    class BrdDisableDarkvireMagmusAction : public ChangeAllStrategyAction { public: BrdDisableDarkvireMagmusAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brd darkvire magmus fight strategy", "-brd darkvire magmus") {} };

    class BrdEmperorInterruptPurgeAction : public Action { public: BrdEmperorInterruptPurgeAction(PlayerbotAI* ai) : Action(ai, "brd emperor interrupt purge") {} bool Execute(Event& event) override; };
    class BrdEmperorFocusAction : public Action { public: BrdEmperorFocusAction(PlayerbotAI* ai) : Action(ai, "brd emperor focus") {} bool Execute(Event& event) override; };
    class BrdFlamelashSpiritsAction : public Action { public: BrdFlamelashSpiritsAction(PlayerbotAI* ai) : Action(ai, "brd flamelash spirits") {} bool Execute(Event& event) override; };
    class BrdAngerforgeAddsAction : public Action { public: BrdAngerforgeAddsAction(PlayerbotAI* ai) : Action(ai, "brd angerforge adds") {} bool Execute(Event& event) override; };
    class BrdBaelgarAddsAction : public Action { public: BrdBaelgarAddsAction(PlayerbotAI* ai) : Action(ai, "brd baelgar adds") {} bool Execute(Event& event) override; };
    class BrdLoregrainMechanicsAction : public Action { public: BrdLoregrainMechanicsAction(PlayerbotAI* ai) : Action(ai, "brd loregrain mechanics") {} bool Execute(Event& event) override; };
    class BrdGerstahnMechanicsAction : public Action { public: BrdGerstahnMechanicsAction(PlayerbotAI* ai) : Action(ai, "brd gerstahn mechanics") {} bool Execute(Event& event) override; };
    class BrdIncendiusMechanicsAction : public Action { public: BrdIncendiusMechanicsAction(PlayerbotAI* ai) : Action(ai, "brd incendius mechanics") {} bool Execute(Event& event) override; };
    class BrdDarkvireMagmusMechanicsAction : public Action { public: BrdDarkvireMagmusMechanicsAction(PlayerbotAI* ai) : Action(ai, "brd darkvire magmus mechanics") {} bool Execute(Event& event) override; };

    // 2. Blackrock Spire (Map 229 - LBRS & UBRS)
    class BrsEnableDrakkisathAction : public ChangeAllStrategyAction { public: BrsEnableDrakkisathAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brs drakkisath fight strategy", "+brs drakkisath") {} };
    class BrsDisableDrakkisathAction : public ChangeAllStrategyAction { public: BrsDisableDrakkisathAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brs drakkisath fight strategy", "-brs drakkisath") {} };
    class BrsEnableRendGythAction : public ChangeAllStrategyAction { public: BrsEnableRendGythAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brs rend gyth fight strategy", "+brs rend gyth") {} };
    class BrsDisableRendGythAction : public ChangeAllStrategyAction { public: BrsDisableRendGythAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brs rend gyth fight strategy", "-brs rend gyth") {} };
    class BrsEnableBeastAction : public ChangeAllStrategyAction { public: BrsEnableBeastAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brs beast fight strategy", "+brs beast") {} };
    class BrsDisableBeastAction : public ChangeAllStrategyAction { public: BrsDisableBeastAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brs beast fight strategy", "-brs beast") {} };
    class BrsEnableEmberseerAction : public ChangeAllStrategyAction { public: BrsEnableEmberseerAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brs emberseer fight strategy", "+brs emberseer") {} };
    class BrsDisableEmberseerAction : public ChangeAllStrategyAction { public: BrsDisableEmberseerAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brs emberseer fight strategy", "-brs emberseer") {} };
    class BrsEnableWyrmthalakAction : public ChangeAllStrategyAction { public: BrsEnableWyrmthalakAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brs wyrmthalak fight strategy", "+brs wyrmthalak") {} };
    class BrsDisableWyrmthalakAction : public ChangeAllStrategyAction { public: BrsDisableWyrmthalakAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brs wyrmthalak fight strategy", "-brs wyrmthalak") {} };
    class BrsEnableSmolderwebAction : public ChangeAllStrategyAction { public: BrsEnableSmolderwebAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brs smolderweb fight strategy", "+brs smolderweb") {} };
    class BrsDisableSmolderwebAction : public ChangeAllStrategyAction { public: BrsDisableSmolderwebAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brs smolderweb fight strategy", "-brs smolderweb") {} };
    class BrsEnableVoshgajinAction : public ChangeAllStrategyAction { public: BrsEnableVoshgajinAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brs voshgajin fight strategy", "+brs voshgajin") {} };
    class BrsDisableVoshgajinAction : public ChangeAllStrategyAction { public: BrsDisableVoshgajinAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brs voshgajin fight strategy", "-brs voshgajin") {} };
    class BrsEnableVooneAction : public ChangeAllStrategyAction { public: BrsEnableVooneAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brs voone fight strategy", "+brs voone") {} };
    class BrsDisableVooneAction : public ChangeAllStrategyAction { public: BrsDisableVooneAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brs voone fight strategy", "-brs voone") {} };
    class BrsEnableOmokkAction : public ChangeAllStrategyAction { public: BrsEnableOmokkAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable brs omokk fight strategy", "+brs omokk") {} };
    class BrsDisableOmokkAction : public ChangeAllStrategyAction { public: BrsDisableOmokkAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable brs omokk fight strategy", "-brs omokk") {} };

    class BrsDrakkisathConflagTauntAction : public Action { public: BrsDrakkisathConflagTauntAction(PlayerbotAI* ai) : Action(ai, "brs drakkisath conflag taunt") {} bool Execute(Event& event) override; };
    class BrsDrakkisathGuardsAction : public Action { public: BrsDrakkisathGuardsAction(PlayerbotAI* ai) : Action(ai, "brs drakkisath guards") {} bool Execute(Event& event) override; };
    class BrsDrakkisathFlankAction : public MovementAction { public: BrsDrakkisathFlankAction(PlayerbotAI* ai) : MovementAction(ai, "brs drakkisath flank") {} bool Execute(Event& event) override; };
    class BrsRendEvadeAction : public MovementAction { public: BrsRendEvadeAction(PlayerbotAI* ai) : MovementAction(ai, "brs rend evade") {} bool Execute(Event& event) override; bool ShouldReactionInterruptCast() const override { return true; } };
    class BrsRendDispelFlankTauntAction : public MovementAction { public: BrsRendDispelFlankTauntAction(PlayerbotAI* ai) : MovementAction(ai, "brs rend dispel flank taunt") {} bool Execute(Event& event) override; };
    class BrsBeastFearDispelTauntAction : public Action { public: BrsBeastFearDispelTauntAction(PlayerbotAI* ai) : Action(ai, "brs beast fear dispel taunt") {} bool Execute(Event& event) override; };
    class BrsEmberseerMechanicsAction : public Action { public: BrsEmberseerMechanicsAction(PlayerbotAI* ai) : Action(ai, "brs emberseer mechanics") {} bool Execute(Event& event) override; };
    class BrsWyrmthalakAddsFlankTauntAction : public MovementAction { public: BrsWyrmthalakAddsFlankTauntAction(PlayerbotAI* ai) : MovementAction(ai, "brs wyrmthalak adds flank taunt") {} bool Execute(Event& event) override; };
    class BrsSmolderwebCleanseAction : public Action { public: BrsSmolderwebCleanseAction(PlayerbotAI* ai) : Action(ai, "brs smolderweb cleanse") {} bool Execute(Event& event) override; };
    class BrsVoshgajinDispelAction : public Action { public: BrsVoshgajinDispelAction(PlayerbotAI* ai) : Action(ai, "brs voshgajin dispel") {} bool Execute(Event& event) override; };
    class BrsVooneFlankTauntAction : public MovementAction { public: BrsVooneFlankTauntAction(PlayerbotAI* ai) : MovementAction(ai, "brs voone flank taunt") {} bool Execute(Event& event) override; };
    class BrsOmokkTauntFrenzyAction : public Action { public: BrsOmokkTauntFrenzyAction(PlayerbotAI* ai) : Action(ai, "brs omokk taunt frenzy") {} bool Execute(Event& event) override; };

    // 3. Dire Maul (Map 429 - East, West & North)
    class DmEnableAlzzinAction : public ChangeAllStrategyAction { public: DmEnableAlzzinAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dm alzzin fight strategy", "+dm alzzin") {} };
    class DmDisableAlzzinAction : public ChangeAllStrategyAction { public: DmDisableAlzzinAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dm alzzin fight strategy", "-dm alzzin") {} };
    class DmEnableHydrospawnAction : public ChangeAllStrategyAction { public: DmEnableHydrospawnAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dm hydrospawn fight strategy", "+dm hydrospawn") {} };
    class DmDisableHydrospawnAction : public ChangeAllStrategyAction { public: DmDisableHydrospawnAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dm hydrospawn fight strategy", "-dm hydrospawn") {} };
    class DmEnableZevrimAction : public ChangeAllStrategyAction { public: DmEnableZevrimAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dm zevrim fight strategy", "+dm zevrim") {} };
    class DmDisableZevrimAction : public ChangeAllStrategyAction { public: DmDisableZevrimAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dm zevrim fight strategy", "-dm zevrim") {} };
    class DmEnableLethtendrisAction : public ChangeAllStrategyAction { public: DmEnableLethtendrisAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dm lethtendris fight strategy", "+dm lethtendris") {} };
    class DmDisableLethtendrisAction : public ChangeAllStrategyAction { public: DmDisableLethtendrisAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dm lethtendris fight strategy", "-dm lethtendris") {} };
    class DmEnableTendrisAction : public ChangeAllStrategyAction { public: DmEnableTendrisAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dm tendris fight strategy", "+dm tendris") {} };
    class DmDisableTendrisAction : public ChangeAllStrategyAction { public: DmDisableTendrisAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dm tendris fight strategy", "-dm tendris") {} };
    class DmEnableImmoltharAction : public ChangeAllStrategyAction { public: DmEnableImmoltharAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dm immolthar fight strategy", "+dm immolthar") {} };
    class DmDisableImmoltharAction : public ChangeAllStrategyAction { public: DmDisableImmoltharAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dm immolthar fight strategy", "-dm immolthar") {} };
    class DmEnableTortheldrinAction : public ChangeAllStrategyAction { public: DmEnableTortheldrinAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dm tortheldrin fight strategy", "+dm tortheldrin") {} };
    class DmDisableTortheldrinAction : public ChangeAllStrategyAction { public: DmDisableTortheldrinAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dm tortheldrin fight strategy", "-dm tortheldrin") {} };
    class DmEnableKalendrisAction : public ChangeAllStrategyAction { public: DmEnableKalendrisAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dm kalendris fight strategy", "+dm kalendris") {} };
    class DmDisableKalendrisAction : public ChangeAllStrategyAction { public: DmDisableKalendrisAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dm kalendris fight strategy", "-dm kalendris") {} };
    class DmEnableGordokAction : public ChangeAllStrategyAction { public: DmEnableGordokAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dm gordok fight strategy", "+dm gordok") {} };
    class DmDisableGordokAction : public ChangeAllStrategyAction { public: DmDisableGordokAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dm gordok fight strategy", "-dm gordok") {} };
    class DmEnableKromcrushAction : public ChangeAllStrategyAction { public: DmEnableKromcrushAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dm kromcrush fight strategy", "+dm kromcrush") {} };
    class DmDisableKromcrushAction : public ChangeAllStrategyAction { public: DmDisableKromcrushAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dm kromcrush fight strategy", "-dm kromcrush") {} };
    class DmEnableGuardsAction : public ChangeAllStrategyAction { public: DmEnableGuardsAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable dm guards fight strategy", "+dm guards") {} };
    class DmDisableGuardsAction : public ChangeAllStrategyAction { public: DmDisableGuardsAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable dm guards fight strategy", "-dm guards") {} };

    class DmAlzzinInterruptPurgeAction : public Action { public: DmAlzzinInterruptPurgeAction(PlayerbotAI* ai) : Action(ai, "dm alzzin interrupt purge") {} bool Execute(Event& event) override; };
    class DmAlzzinMinionsTauntAction : public Action { public: DmAlzzinMinionsTauntAction(PlayerbotAI* ai) : Action(ai, "dm alzzin minions taunt") {} bool Execute(Event& event) override; };
    class DmHydrospawnAddsDispelTauntAction : public Action { public: DmHydrospawnAddsDispelTauntAction(PlayerbotAI* ai) : Action(ai, "dm hydrospawn adds dispel taunt") {} bool Execute(Event& event) override; };
    class DmZevrimMechanicsAction : public Action { public: DmZevrimMechanicsAction(PlayerbotAI* ai) : Action(ai, "dm zevrim mechanics") {} bool Execute(Event& event) override; };
    class DmLethtendrisMechanicsAction : public Action { public: DmLethtendrisMechanicsAction(PlayerbotAI* ai) : Action(ai, "dm lethtendris mechanics") {} bool Execute(Event& event) override; };
    class DmTendrisAddsTauntAction : public Action { public: DmTendrisAddsTauntAction(PlayerbotAI* ai) : Action(ai, "dm tendris adds taunt") {} bool Execute(Event& event) override; };
    class DmImmoltharEyeAction : public Action { public: DmImmoltharEyeAction(PlayerbotAI* ai) : Action(ai, "dm immolthar eye") {} bool Execute(Event& event) override; };
    class DmImmoltharDiseaseFrenzyAction : public Action { public: DmImmoltharDiseaseFrenzyAction(PlayerbotAI* ai) : Action(ai, "dm immolthar disease frenzy") {} bool Execute(Event& event) override; };
    class DmTortheldrinTauntAction : public Action { public: DmTortheldrinTauntAction(PlayerbotAI* ai) : Action(ai, "dm tortheldrin taunt") {} bool Execute(Event& event) override; };
    class DmKalendrisMechanicsAction : public Action { public: DmKalendrisMechanicsAction(PlayerbotAI* ai) : Action(ai, "dm kalendris mechanics") {} bool Execute(Event& event) override; };
    class DmGordokChorushAction : public Action { public: DmGordokChorushAction(PlayerbotAI* ai) : Action(ai, "dm gordok chorush") {} bool Execute(Event& event) override; };
    class DmGordokFlankTauntAction : public MovementAction { public: DmGordokFlankTauntAction(PlayerbotAI* ai) : MovementAction(ai, "dm gordok flank taunt") {} bool Execute(Event& event) override; };
    class DmKromcrushAddsFearFlankAction : public MovementAction { public: DmKromcrushAddsFearFlankAction(PlayerbotAI* ai) : MovementAction(ai, "dm kromcrush adds fear flank") {} bool Execute(Event& event) override; };
    class DmGuardsTauntFrenzyAction : public Action { public: DmGuardsTauntFrenzyAction(PlayerbotAI* ai) : Action(ai, "dm guards taunt frenzy") {} bool Execute(Event& event) override; };

    // 4. Scholomance (Map 289)
    class ScholoEnableJandiceAction : public ChangeAllStrategyAction { public: ScholoEnableJandiceAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable scholo jandice fight strategy", "+scholo jandice") {} };
    class ScholoDisableJandiceAction : public ChangeAllStrategyAction { public: ScholoDisableJandiceAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable scholo jandice fight strategy", "-scholo jandice") {} };
    class ScholoEnableRasAction : public ChangeAllStrategyAction { public: ScholoEnableRasAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable scholo ras fight strategy", "+scholo ras") {} };
    class ScholoDisableRasAction : public ChangeAllStrategyAction { public: ScholoDisableRasAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable scholo ras fight strategy", "-scholo ras") {} };
    class ScholoEnableRattlegoreAction : public ChangeAllStrategyAction { public: ScholoEnableRattlegoreAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable scholo rattlegore fight strategy", "+scholo rattlegore") {} };
    class ScholoDisableRattlegoreAction : public ChangeAllStrategyAction { public: ScholoDisableRattlegoreAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable scholo rattlegore fight strategy", "-scholo rattlegore") {} };
    class ScholoEnableKirtonosAction : public ChangeAllStrategyAction { public: ScholoEnableKirtonosAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable scholo kirtonos fight strategy", "+scholo kirtonos") {} };
    class ScholoDisableKirtonosAction : public ChangeAllStrategyAction { public: ScholoDisableKirtonosAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable scholo kirtonos fight strategy", "-scholo kirtonos") {} };
    class ScholoEnableVectusMardukAction : public ChangeAllStrategyAction { public: ScholoEnableVectusMardukAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable scholo vectus marduk fight strategy", "+scholo vectus marduk") {} };
    class ScholoDisableVectusMardukAction : public ChangeAllStrategyAction { public: ScholoDisableVectusMardukAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable scholo vectus marduk fight strategy", "-scholo vectus marduk") {} };
    class ScholoEnableMinibossesAction : public ChangeAllStrategyAction { public: ScholoEnableMinibossesAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable scholo minibosses fight strategy", "+scholo minibosses") {} };
    class ScholoDisableMinibossesAction : public ChangeAllStrategyAction { public: ScholoDisableMinibossesAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable scholo minibosses fight strategy", "-scholo minibosses") {} };
    class ScholoEnableGandlingAction : public ChangeAllStrategyAction { public: ScholoEnableGandlingAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable scholo gandling fight strategy", "+scholo gandling") {} };
    class ScholoDisableGandlingAction : public ChangeAllStrategyAction { public: ScholoDisableGandlingAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable scholo gandling fight strategy", "-scholo gandling") {} };

    class ScholoJandiceIllusionsAction : public Action { public: ScholoJandiceIllusionsAction(PlayerbotAI* ai) : Action(ai, "scholo jandice illusions") {} bool Execute(Event& event) override; };
    class ScholoRasInterruptPurgeDispelAction : public Action { public: ScholoRasInterruptPurgeDispelAction(PlayerbotAI* ai) : Action(ai, "scholo ras interrupt purge dispel") {} bool Execute(Event& event) override; };
    class ScholoRasTauntAction : public Action { public: ScholoRasTauntAction(PlayerbotAI* ai) : Action(ai, "scholo ras taunt") {} bool Execute(Event& event) override; };
    class ScholoRattlegoreTauntAction : public Action { public: ScholoRattlegoreTauntAction(PlayerbotAI* ai) : Action(ai, "scholo rattlegore taunt") {} bool Execute(Event& event) override; };
    class ScholoKirtonosMechanicsAction : public Action { public: ScholoKirtonosMechanicsAction(PlayerbotAI* ai) : Action(ai, "scholo kirtonos mechanics") {} bool Execute(Event& event) override; };
    class ScholoVectusMardukMechanicsAction : public MovementAction { public: ScholoVectusMardukMechanicsAction(PlayerbotAI* ai) : MovementAction(ai, "scholo vectus marduk mechanics") {} bool Execute(Event& event) override; };
    class ScholoMinibossesMechanicsAction : public Action { public: ScholoMinibossesMechanicsAction(PlayerbotAI* ai) : Action(ai, "scholo minibosses mechanics") {} bool Execute(Event& event) override; };
    class ScholoGandlingMechanicsAction : public Action { public: ScholoGandlingMechanicsAction(PlayerbotAI* ai) : Action(ai, "scholo gandling mechanics") {} bool Execute(Event& event) override; };

    // 5. Stratholme (Map 329 - Live & Undead)
    class StratEnableAnastariAction : public ChangeAllStrategyAction { public: StratEnableAnastariAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable strat anastari fight strategy", "+strat anastari") {} };
    class StratDisableAnastariAction : public ChangeAllStrategyAction { public: StratDisableAnastariAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable strat anastari fight strategy", "-strat anastari") {} };
    class StratEnableBalnazzarAction : public ChangeAllStrategyAction { public: StratEnableBalnazzarAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable strat balnazzar fight strategy", "+strat balnazzar") {} };
    class StratDisableBalnazzarAction : public ChangeAllStrategyAction { public: StratDisableBalnazzarAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable strat balnazzar fight strategy", "-strat balnazzar") {} };
    class StratEnableWilleyAction : public ChangeAllStrategyAction { public: StratEnableWilleyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable strat willey fight strategy", "+strat willey") {} };
    class StratDisableWilleyAction : public ChangeAllStrategyAction { public: StratDisableWilleyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable strat willey fight strategy", "-strat willey") {} };
    class StratEnableRamsteinAction : public ChangeAllStrategyAction { public: StratEnableRamsteinAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable strat ramstein fight strategy", "+strat ramstein") {} };
    class StratDisableRamsteinAction : public ChangeAllStrategyAction { public: StratDisableRamsteinAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable strat ramstein fight strategy", "-strat ramstein") {} };
    class StratEnableRivendareAction : public ChangeAllStrategyAction { public: StratEnableRivendareAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable strat rivendare fight strategy", "+strat rivendare") {} };
    class StratDisableRivendareAction : public ChangeAllStrategyAction { public: StratDisableRivendareAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable strat rivendare fight strategy", "-strat rivendare") {} };
    class StratEnableMalekiAction : public ChangeAllStrategyAction { public: StratEnableMalekiAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable strat maleki fight strategy", "+strat maleki") {} };
    class StratDisableMalekiAction : public ChangeAllStrategyAction { public: StratDisableMalekiAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable strat maleki fight strategy", "-strat maleki") {} };
    class StratEnableNerubenkanAction : public ChangeAllStrategyAction { public: StratEnableNerubenkanAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable strat nerubenkan fight strategy", "+strat nerubenkan") {} };
    class StratDisableNerubenkanAction : public ChangeAllStrategyAction { public: StratDisableNerubenkanAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable strat nerubenkan fight strategy", "-strat nerubenkan") {} };
    class StratEnableBarthilasAction : public ChangeAllStrategyAction { public: StratEnableBarthilasAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable strat barthilas fight strategy", "+strat barthilas") {} };
    class StratDisableBarthilasAction : public ChangeAllStrategyAction { public: StratDisableBarthilasAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable strat barthilas fight strategy", "-strat barthilas") {} };
    class StratEnableGalfordAction : public ChangeAllStrategyAction { public: StratEnableGalfordAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable strat galford fight strategy", "+strat galford") {} };
    class StratDisableGalfordAction : public ChangeAllStrategyAction { public: StratDisableGalfordAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable strat galford fight strategy", "-strat galford") {} };
    class StratEnableForrestenTimmyAction : public ChangeAllStrategyAction { public: StratEnableForrestenTimmyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable strat forresten timmy fight strategy", "+strat forresten timmy") {} };
    class StratDisableForrestenTimmyAction : public ChangeAllStrategyAction { public: StratDisableForrestenTimmyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable strat forresten timmy fight strategy", "-strat forresten timmy") {} };

    class StratAnastariPossessAction : public Action { public: StratAnastariPossessAction(PlayerbotAI* ai) : Action(ai, "strat anastari possess") {} bool Execute(Event& event) override; };
    class StratAnastariDispelInterruptAction : public Action { public: StratAnastariDispelInterruptAction(PlayerbotAI* ai) : Action(ai, "strat anastari dispel interrupt") {} bool Execute(Event& event) override; };
    class StratBalnazzarMechanicsAction : public Action { public: StratBalnazzarMechanicsAction(PlayerbotAI* ai) : Action(ai, "strat balnazzar mechanics") {} bool Execute(Event& event) override; };
    class StratWilleyRiflemenTauntAction : public Action { public: StratWilleyRiflemenTauntAction(PlayerbotAI* ai) : Action(ai, "strat willey riflemen taunt") {} bool Execute(Event& event) override; };
    class StratRamsteinTauntAction : public Action { public: StratRamsteinTauntAction(PlayerbotAI* ai) : Action(ai, "strat ramstein taunt") {} bool Execute(Event& event) override; };
    class StratRivendareSkeletonsAction : public Action { public: StratRivendareSkeletonsAction(PlayerbotAI* ai) : Action(ai, "strat rivendare skeletons") {} bool Execute(Event& event) override; };
    class StratRivendareFlankAction : public MovementAction { public: StratRivendareFlankAction(PlayerbotAI* ai) : MovementAction(ai, "strat rivendare flank") {} bool Execute(Event& event) override; };
    class StratMalekiInterruptTauntAction : public Action { public: StratMalekiInterruptTauntAction(PlayerbotAI* ai) : Action(ai, "strat maleki interrupt taunt") {} bool Execute(Event& event) override; };
    class StratNerubenkanScarabsAction : public Action { public: StratNerubenkanScarabsAction(PlayerbotAI* ai) : Action(ai, "strat nerubenkan scarabs") {} bool Execute(Event& event) override; };
    class StratBarthilasFlankTauntAction : public MovementAction { public: StratBarthilasFlankTauntAction(PlayerbotAI* ai) : MovementAction(ai, "strat barthilas flank taunt") {} bool Execute(Event& event) override; };
    class StratGalfordMechanicsAction : public Action { public: StratGalfordMechanicsAction(PlayerbotAI* ai) : Action(ai, "strat galford mechanics") {} bool Execute(Event& event) override; };
    class StratForrestenTimmyMechanicsAction : public Action { public: StratForrestenTimmyMechanicsAction(PlayerbotAI* ai) : Action(ai, "strat forresten timmy mechanics") {} bool Execute(Event& event) override; };
}

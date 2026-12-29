#pragma once
#include "DungeonTriggers.h"
#include "GenericTriggers.h"
#include <vector>

namespace ai
{
    // Enter / Leave Dungeon Triggers (5 endgame dungeons)
    class BlackrockDepthsEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        BlackrockDepthsEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter blackrock depths", "blackrock depths", 230) {}
    };
    class BlackrockDepthsLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        BlackrockDepthsLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave blackrock depths", "blackrock depths", 230) {}
    };

    class BlackrockSpireEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        BlackrockSpireEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter blackrock spire", "blackrock spire", 229) {}
    };
    class BlackrockSpireLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        BlackrockSpireLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave blackrock spire", "blackrock spire", 229) {}
    };

    class DireMaulEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        DireMaulEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter dire maul", "dire maul", 429) {}
    };
    class DireMaulLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        DireMaulLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave dire maul", "dire maul", 429) {}
    };

    class ScholomanceEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        ScholomanceEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter scholomance", "scholomance", 289) {}
    };
    class ScholomanceLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        ScholomanceLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave scholomance", "scholomance", 289) {}
    };

    class StratholmeEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        StratholmeEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter stratholme", "stratholme", 329) {}
    };
    class StratholmeLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        StratholmeLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave stratholme", "stratholme", 329) {}
    };

    // Map-gated single- and multi-entry StartBossFightTrigger helpers
    class HighStartBossTrigger : public StartBossFightTrigger
    {
    public:
        HighStartBossTrigger(PlayerbotAI* ai, std::string name, std::string bossStrat, uint64 bossEntry, uint32 mapId)
            : StartBossFightTrigger(ai, name, bossStrat, bossEntry), m_mapId(mapId) {}
        bool IsActive() override
        {
            return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == m_mapId && StartBossFightTrigger::IsActive();
        }
    private:
        uint32 m_mapId;
    };

    class HighStartMultiBossTrigger : public Trigger
    {
    public:
        HighStartMultiBossTrigger(PlayerbotAI* ai, std::string name, std::string bossStrat, std::vector<uint32> entries, uint32 mapId)
            : Trigger(ai, name, 1), m_bossStrat(std::move(bossStrat)), m_entries(std::move(entries)), m_mapId(mapId) {}
        bool IsActive() override;
    private:
        std::string m_bossStrat;
        std::vector<uint32> m_entries;
        uint32 m_mapId;
    };

    // 1. Blackrock Depths (Map 230)
    class BrdStartEmperorTrigger : public HighStartBossTrigger { public: BrdStartEmperorTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brd start emperor", "brd emperor", 9019, 230) {} };
    class BrdEndEmperorTrigger : public EndBossFightTrigger { public: BrdEndEmperorTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brd end emperor", "brd emperor", 9019) {} };
    class BrdStartFlamelashTrigger : public HighStartBossTrigger { public: BrdStartFlamelashTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brd start flamelash", "brd flamelash", 9156, 230) {} };
    class BrdEndFlamelashTrigger : public EndBossFightTrigger { public: BrdEndFlamelashTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brd end flamelash", "brd flamelash", 9156) {} };
    class BrdStartAngerforgeTrigger : public HighStartBossTrigger { public: BrdStartAngerforgeTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brd start angerforge", "brd angerforge", 9033, 230) {} };
    class BrdEndAngerforgeTrigger : public EndBossFightTrigger { public: BrdEndAngerforgeTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brd end angerforge", "brd angerforge", 9033) {} };
    class BrdStartBaelgarTrigger : public HighStartBossTrigger { public: BrdStartBaelgarTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brd start baelgar", "brd baelgar", 9016, 230) {} };
    class BrdEndBaelgarTrigger : public EndBossFightTrigger { public: BrdEndBaelgarTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brd end baelgar", "brd baelgar", 9016) {} };
    class BrdStartLoregrainTrigger : public HighStartBossTrigger { public: BrdStartLoregrainTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brd start loregrain", "brd loregrain", 9024, 230) {} };
    class BrdEndLoregrainTrigger : public EndBossFightTrigger { public: BrdEndLoregrainTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brd end loregrain", "brd loregrain", 9024) {} };
    class BrdStartGerstahnTrigger : public HighStartBossTrigger { public: BrdStartGerstahnTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brd start gerstahn", "brd gerstahn", 9018, 230) {} };
    class BrdEndGerstahnTrigger : public EndBossFightTrigger { public: BrdEndGerstahnTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brd end gerstahn", "brd gerstahn", 9018) {} };
    class BrdStartIncendiusTrigger : public HighStartBossTrigger { public: BrdStartIncendiusTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brd start incendius", "brd incendius", 9017, 230) {} };
    class BrdEndIncendiusTrigger : public EndBossFightTrigger { public: BrdEndIncendiusTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brd end incendius", "brd incendius", 9017) {} };
    class BrdStartDarkvireMagmusTrigger : public HighStartMultiBossTrigger { public: BrdStartDarkvireMagmusTrigger(PlayerbotAI* ai) : HighStartMultiBossTrigger(ai, "brd start darkvire magmus", "brd darkvire magmus", { 9056u, 9938u }, 230) {} };
    class BrdEndDarkvireMagmusTrigger : public EndBossFightTrigger { public: BrdEndDarkvireMagmusTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brd end darkvire magmus", "brd darkvire magmus", 9056) {} };

    class BrdEmperorInterruptPurgeTrigger : public Trigger { public: BrdEmperorInterruptPurgeTrigger(PlayerbotAI* ai) : Trigger(ai, "brd emperor interrupt purge", 1) {} bool IsActive() override; };
    class BrdEmperorFocusTrigger : public Trigger { public: BrdEmperorFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "brd emperor focus", 1) {} bool IsActive() override; };
    class BrdFlamelashSpiritsTrigger : public Trigger { public: BrdFlamelashSpiritsTrigger(PlayerbotAI* ai) : Trigger(ai, "brd flamelash spirits", 1) {} bool IsActive() override; };
    class BrdAngerforgeAddsTrigger : public Trigger { public: BrdAngerforgeAddsTrigger(PlayerbotAI* ai) : Trigger(ai, "brd angerforge adds", 1) {} bool IsActive() override; };
    class BrdBaelgarAddsTrigger : public Trigger { public: BrdBaelgarAddsTrigger(PlayerbotAI* ai) : Trigger(ai, "brd baelgar adds", 1) {} bool IsActive() override; };
    class BrdLoregrainMechanicsTrigger : public Trigger { public: BrdLoregrainMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "brd loregrain mechanics", 1) {} bool IsActive() override; };
    class BrdGerstahnMechanicsTrigger : public Trigger { public: BrdGerstahnMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "brd gerstahn mechanics", 1) {} bool IsActive() override; };
    class BrdIncendiusMechanicsTrigger : public Trigger { public: BrdIncendiusMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "brd incendius mechanics", 1) {} bool IsActive() override; };
    class BrdDarkvireMagmusMechanicsTrigger : public Trigger { public: BrdDarkvireMagmusMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "brd darkvire magmus mechanics", 1) {} bool IsActive() override; };

    // 2. Blackrock Spire (Map 229 - LBRS & UBRS)
    class BrsStartDrakkisathTrigger : public HighStartBossTrigger { public: BrsStartDrakkisathTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brs start drakkisath", "brs drakkisath", 10363, 229) {} };
    class BrsEndDrakkisathTrigger : public EndBossFightTrigger { public: BrsEndDrakkisathTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brs end drakkisath", "brs drakkisath", 10363) {} };
    class BrsStartRendGythTrigger : public HighStartMultiBossTrigger { public: BrsStartRendGythTrigger(PlayerbotAI* ai) : HighStartMultiBossTrigger(ai, "brs start rend gyth", "brs rend gyth", { 10339u, 10429u }, 229) {} };
    class BrsEndRendGythTrigger : public EndBossFightTrigger { public: BrsEndRendGythTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brs end rend gyth", "brs rend gyth", 10429) {} };
    class BrsStartBeastTrigger : public HighStartBossTrigger { public: BrsStartBeastTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brs start beast", "brs beast", 10430, 229) {} };
    class BrsEndBeastTrigger : public EndBossFightTrigger { public: BrsEndBeastTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brs end beast", "brs beast", 10430) {} };
    class BrsStartEmberseerTrigger : public HighStartBossTrigger { public: BrsStartEmberseerTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brs start emberseer", "brs emberseer", 9816, 229) {} };
    class BrsEndEmberseerTrigger : public EndBossFightTrigger { public: BrsEndEmberseerTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brs end emberseer", "brs emberseer", 9816) {} };
    class BrsStartWyrmthalakTrigger : public HighStartBossTrigger { public: BrsStartWyrmthalakTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brs start wyrmthalak", "brs wyrmthalak", 9568, 229) {} };
    class BrsEndWyrmthalakTrigger : public EndBossFightTrigger { public: BrsEndWyrmthalakTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brs end wyrmthalak", "brs wyrmthalak", 9568) {} };
    class BrsStartSmolderwebTrigger : public HighStartBossTrigger { public: BrsStartSmolderwebTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brs start smolderweb", "brs smolderweb", 10596, 229) {} };
    class BrsEndSmolderwebTrigger : public EndBossFightTrigger { public: BrsEndSmolderwebTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brs end smolderweb", "brs smolderweb", 10596) {} };
    class BrsStartVoshgajinTrigger : public HighStartBossTrigger { public: BrsStartVoshgajinTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brs start voshgajin", "brs voshgajin", 9236, 229) {} };
    class BrsEndVoshgajinTrigger : public EndBossFightTrigger { public: BrsEndVoshgajinTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brs end voshgajin", "brs voshgajin", 9236) {} };
    class BrsStartVooneTrigger : public HighStartBossTrigger { public: BrsStartVooneTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brs start voone", "brs voone", 9237, 229) {} };
    class BrsEndVooneTrigger : public EndBossFightTrigger { public: BrsEndVooneTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brs end voone", "brs voone", 9237) {} };
    class BrsStartOmokkTrigger : public HighStartBossTrigger { public: BrsStartOmokkTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "brs start omokk", "brs omokk", 9196, 229) {} };
    class BrsEndOmokkTrigger : public EndBossFightTrigger { public: BrsEndOmokkTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "brs end omokk", "brs omokk", 9196) {} };

    class BrsDrakkisathConflagTauntTrigger : public Trigger { public: BrsDrakkisathConflagTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "brs drakkisath conflag taunt", 1) {} bool IsActive() override; };
    class BrsDrakkisathGuardsTrigger : public Trigger { public: BrsDrakkisathGuardsTrigger(PlayerbotAI* ai) : Trigger(ai, "brs drakkisath guards", 1) {} bool IsActive() override; };
    class BrsDrakkisathFlankTrigger : public Trigger { public: BrsDrakkisathFlankTrigger(PlayerbotAI* ai) : Trigger(ai, "brs drakkisath flank", 1) {} bool IsActive() override; };
    class BrsRendEvadeTrigger : public Trigger { public: BrsRendEvadeTrigger(PlayerbotAI* ai) : Trigger(ai, "brs rend evade", 1) {} bool IsActive() override; };
    class BrsRendDispelFlankTauntTrigger : public Trigger { public: BrsRendDispelFlankTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "brs rend dispel flank taunt", 1) {} bool IsActive() override; };
    class BrsBeastFearDispelTauntTrigger : public Trigger { public: BrsBeastFearDispelTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "brs beast fear dispel taunt", 1) {} bool IsActive() override; };
    class BrsEmberseerMechanicsTrigger : public Trigger { public: BrsEmberseerMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "brs emberseer mechanics", 1) {} bool IsActive() override; };
    class BrsWyrmthalakAddsFlankTauntTrigger : public Trigger { public: BrsWyrmthalakAddsFlankTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "brs wyrmthalak adds flank taunt", 1) {} bool IsActive() override; };
    class BrsSmolderwebCleanseTrigger : public Trigger { public: BrsSmolderwebCleanseTrigger(PlayerbotAI* ai) : Trigger(ai, "brs smolderweb cleanse", 1) {} bool IsActive() override; };
    class BrsVoshgajinDispelTrigger : public Trigger { public: BrsVoshgajinDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "brs voshgajin dispel", 1) {} bool IsActive() override; };
    class BrsVooneFlankTauntTrigger : public Trigger { public: BrsVooneFlankTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "brs voone flank taunt", 1) {} bool IsActive() override; };
    class BrsOmokkTauntFrenzyTrigger : public Trigger { public: BrsOmokkTauntFrenzyTrigger(PlayerbotAI* ai) : Trigger(ai, "brs omokk taunt frenzy", 1) {} bool IsActive() override; };

    // 3. Dire Maul (Map 429 - East, West & North)
    class DmStartAlzzinTrigger : public HighStartBossTrigger { public: DmStartAlzzinTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "dm start alzzin", "dm alzzin", 11492, 429) {} };
    class DmEndAlzzinTrigger : public EndBossFightTrigger { public: DmEndAlzzinTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "dm end alzzin", "dm alzzin", 11492) {} };
    class DmStartHydrospawnTrigger : public HighStartBossTrigger { public: DmStartHydrospawnTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "dm start hydrospawn", "dm hydrospawn", 13280, 429) {} };
    class DmEndHydrospawnTrigger : public EndBossFightTrigger { public: DmEndHydrospawnTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "dm end hydrospawn", "dm hydrospawn", 13280) {} };
    class DmStartZevrimTrigger : public HighStartBossTrigger { public: DmStartZevrimTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "dm start zevrim", "dm zevrim", 11490, 429) {} };
    class DmEndZevrimTrigger : public EndBossFightTrigger { public: DmEndZevrimTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "dm end zevrim", "dm zevrim", 11490) {} };
    class DmStartLethtendrisTrigger : public HighStartBossTrigger { public: DmStartLethtendrisTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "dm start lethtendris", "dm lethtendris", 14327, 429) {} };
    class DmEndLethtendrisTrigger : public EndBossFightTrigger { public: DmEndLethtendrisTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "dm end lethtendris", "dm lethtendris", 14327) {} };
    class DmStartTendrisTrigger : public HighStartBossTrigger { public: DmStartTendrisTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "dm start tendris", "dm tendris", 11489, 429) {} };
    class DmEndTendrisTrigger : public EndBossFightTrigger { public: DmEndTendrisTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "dm end tendris", "dm tendris", 11489) {} };
    class DmStartImmoltharTrigger : public HighStartBossTrigger { public: DmStartImmoltharTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "dm start immolthar", "dm immolthar", 11496, 429) {} };
    class DmEndImmoltharTrigger : public EndBossFightTrigger { public: DmEndImmoltharTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "dm end immolthar", "dm immolthar", 11496) {} };
    class DmStartTortheldrinTrigger : public HighStartBossTrigger { public: DmStartTortheldrinTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "dm start tortheldrin", "dm tortheldrin", 11486, 429) {} };
    class DmEndTortheldrinTrigger : public EndBossFightTrigger { public: DmEndTortheldrinTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "dm end tortheldrin", "dm tortheldrin", 11486) {} };
    class DmStartKalendrisTrigger : public HighStartBossTrigger { public: DmStartKalendrisTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "dm start kalendris", "dm kalendris", 11487, 429) {} };
    class DmEndKalendrisTrigger : public EndBossFightTrigger { public: DmEndKalendrisTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "dm end kalendris", "dm kalendris", 11487) {} };
    class DmStartGordokTrigger : public HighStartMultiBossTrigger { public: DmStartGordokTrigger(PlayerbotAI* ai) : HighStartMultiBossTrigger(ai, "dm start gordok", "dm gordok", { 11501u, 14324u }, 429) {} };
    class DmEndGordokTrigger : public EndBossFightTrigger { public: DmEndGordokTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "dm end gordok", "dm gordok", 11501) {} };
    class DmStartKromcrushTrigger : public HighStartBossTrigger { public: DmStartKromcrushTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "dm start kromcrush", "dm kromcrush", 14325, 429) {} };
    class DmEndKromcrushTrigger : public EndBossFightTrigger { public: DmEndKromcrushTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "dm end kromcrush", "dm kromcrush", 14325) {} };
    class DmStartGuardsTrigger : public HighStartMultiBossTrigger { public: DmStartGuardsTrigger(PlayerbotAI* ai) : HighStartMultiBossTrigger(ai, "dm start guards", "dm guards", { 14326u, 14321u, 14323u }, 429) {} };
    class DmEndGuardsTrigger : public EndBossFightTrigger { public: DmEndGuardsTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "dm end guards", "dm guards", 14326) {} };

    class DmAlzzinInterruptPurgeTrigger : public Trigger { public: DmAlzzinInterruptPurgeTrigger(PlayerbotAI* ai) : Trigger(ai, "dm alzzin interrupt purge", 1) {} bool IsActive() override; };
    class DmAlzzinMinionsTauntTrigger : public Trigger { public: DmAlzzinMinionsTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "dm alzzin minions taunt", 1) {} bool IsActive() override; };
    class DmHydrospawnAddsDispelTauntTrigger : public Trigger { public: DmHydrospawnAddsDispelTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "dm hydrospawn adds dispel taunt", 1) {} bool IsActive() override; };
    class DmZevrimMechanicsTrigger : public Trigger { public: DmZevrimMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "dm zevrim mechanics", 1) {} bool IsActive() override; };
    class DmLethtendrisMechanicsTrigger : public Trigger { public: DmLethtendrisMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "dm lethtendris mechanics", 1) {} bool IsActive() override; };
    class DmTendrisAddsTauntTrigger : public Trigger { public: DmTendrisAddsTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "dm tendris adds taunt", 1) {} bool IsActive() override; };
    class DmImmoltharEyeTrigger : public Trigger { public: DmImmoltharEyeTrigger(PlayerbotAI* ai) : Trigger(ai, "dm immolthar eye", 1) {} bool IsActive() override; };
    class DmImmoltharDiseaseFrenzyTrigger : public Trigger { public: DmImmoltharDiseaseFrenzyTrigger(PlayerbotAI* ai) : Trigger(ai, "dm immolthar disease frenzy", 1) {} bool IsActive() override; };
    class DmTortheldrinTauntTrigger : public Trigger { public: DmTortheldrinTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "dm tortheldrin taunt", 1) {} bool IsActive() override; };
    class DmKalendrisMechanicsTrigger : public Trigger { public: DmKalendrisMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "dm kalendris mechanics", 1) {} bool IsActive() override; };
    class DmGordokChorushTrigger : public Trigger { public: DmGordokChorushTrigger(PlayerbotAI* ai) : Trigger(ai, "dm gordok chorush", 1) {} bool IsActive() override; };
    class DmGordokFlankTauntTrigger : public Trigger { public: DmGordokFlankTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "dm gordok flank taunt", 1) {} bool IsActive() override; };
    class DmKromcrushAddsFearFlankTrigger : public Trigger { public: DmKromcrushAddsFearFlankTrigger(PlayerbotAI* ai) : Trigger(ai, "dm kromcrush adds fear flank", 1) {} bool IsActive() override; };
    class DmGuardsTauntFrenzyTrigger : public Trigger { public: DmGuardsTauntFrenzyTrigger(PlayerbotAI* ai) : Trigger(ai, "dm guards taunt frenzy", 1) {} bool IsActive() override; };

    // 4. Scholomance (Map 289)
    class ScholoStartJandiceTrigger : public HighStartBossTrigger { public: ScholoStartJandiceTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "scholo start jandice", "scholo jandice", 10503, 289) {} };
    class ScholoEndJandiceTrigger : public EndBossFightTrigger { public: ScholoEndJandiceTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "scholo end jandice", "scholo jandice", 10503) {} };
    class ScholoStartRasTrigger : public HighStartBossTrigger { public: ScholoStartRasTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "scholo start ras", "scholo ras", 10508, 289) {} };
    class ScholoEndRasTrigger : public EndBossFightTrigger { public: ScholoEndRasTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "scholo end ras", "scholo ras", 10508) {} };
    class ScholoStartRattlegoreTrigger : public HighStartBossTrigger { public: ScholoStartRattlegoreTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "scholo start rattlegore", "scholo rattlegore", 11622, 289) {} };
    class ScholoEndRattlegoreTrigger : public EndBossFightTrigger { public: ScholoEndRattlegoreTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "scholo end rattlegore", "scholo rattlegore", 11622) {} };
    class ScholoStartKirtonosTrigger : public HighStartBossTrigger { public: ScholoStartKirtonosTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "scholo start kirtonos", "scholo kirtonos", 10506, 289) {} };
    class ScholoEndKirtonosTrigger : public EndBossFightTrigger { public: ScholoEndKirtonosTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "scholo end kirtonos", "scholo kirtonos", 10506) {} };
    class ScholoStartVectusMardukTrigger : public HighStartMultiBossTrigger { public: ScholoStartVectusMardukTrigger(PlayerbotAI* ai) : HighStartMultiBossTrigger(ai, "scholo start vectus marduk", "scholo vectus marduk", { 10432u, 10433u }, 289) {} };
    class ScholoEndVectusMardukTrigger : public EndBossFightTrigger { public: ScholoEndVectusMardukTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "scholo end vectus marduk", "scholo vectus marduk", 10432) {} };
    class ScholoStartMinibossesTrigger : public HighStartMultiBossTrigger { public: ScholoStartMinibossesTrigger(PlayerbotAI* ai) : HighStartMultiBossTrigger(ai, "scholo start minibosses", "scholo minibosses", { 10502u, 10504u, 10505u, 10901u, 11261u }, 289) {} };
    class ScholoEndMinibossesTrigger : public EndBossFightTrigger { public: ScholoEndMinibossesTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "scholo end minibosses", "scholo minibosses", 10502) {} };
    class ScholoStartGandlingTrigger : public HighStartBossTrigger { public: ScholoStartGandlingTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "scholo start gandling", "scholo gandling", 1853, 289) {} };
    class ScholoEndGandlingTrigger : public EndBossFightTrigger { public: ScholoEndGandlingTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "scholo end gandling", "scholo gandling", 1853) {} };

    class ScholoJandiceIllusionsTrigger : public Trigger { public: ScholoJandiceIllusionsTrigger(PlayerbotAI* ai) : Trigger(ai, "scholo jandice illusions", 1) {} bool IsActive() override; };
    class ScholoRasInterruptPurgeDispelTrigger : public Trigger { public: ScholoRasInterruptPurgeDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "scholo ras interrupt purge dispel", 1) {} bool IsActive() override; };
    class ScholoRasTauntTrigger : public Trigger { public: ScholoRasTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "scholo ras taunt", 1) {} bool IsActive() override; };
    class ScholoRattlegoreTauntTrigger : public Trigger { public: ScholoRattlegoreTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "scholo rattlegore taunt", 1) {} bool IsActive() override; };
    class ScholoKirtonosMechanicsTrigger : public Trigger { public: ScholoKirtonosMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "scholo kirtonos mechanics", 1) {} bool IsActive() override; };
    class ScholoVectusMardukMechanicsTrigger : public Trigger { public: ScholoVectusMardukMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "scholo vectus marduk mechanics", 1) {} bool IsActive() override; };
    class ScholoMinibossesMechanicsTrigger : public Trigger { public: ScholoMinibossesMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "scholo minibosses mechanics", 1) {} bool IsActive() override; };
    class ScholoGandlingMechanicsTrigger : public Trigger { public: ScholoGandlingMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "scholo gandling mechanics", 1) {} bool IsActive() override; };

    // 5. Stratholme (Map 329 - Live & Undead)
    class StratStartAnastariTrigger : public HighStartBossTrigger { public: StratStartAnastariTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "strat start anastari", "strat anastari", 10436, 329) {} };
    class StratEndAnastariTrigger : public EndBossFightTrigger { public: StratEndAnastariTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "strat end anastari", "strat anastari", 10436) {} };
    class StratStartBalnazzarTrigger : public HighStartMultiBossTrigger { public: StratStartBalnazzarTrigger(PlayerbotAI* ai) : HighStartMultiBossTrigger(ai, "strat start balnazzar", "strat balnazzar", { 10812u, 10813u }, 329) {} };
    class StratEndBalnazzarTrigger : public EndBossFightTrigger { public: StratEndBalnazzarTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "strat end balnazzar", "strat balnazzar", 10813) {} };
    class StratStartWilleyTrigger : public HighStartBossTrigger { public: StratStartWilleyTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "strat start willey", "strat willey", 10997, 329) {} };
    class StratEndWilleyTrigger : public EndBossFightTrigger { public: StratEndWilleyTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "strat end willey", "strat willey", 10997) {} };
    class StratStartRamsteinTrigger : public HighStartBossTrigger { public: StratStartRamsteinTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "strat start ramstein", "strat ramstein", 10439, 329) {} };
    class StratEndRamsteinTrigger : public EndBossFightTrigger { public: StratEndRamsteinTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "strat end ramstein", "strat ramstein", 10439) {} };
    class StratStartRivendareTrigger : public HighStartBossTrigger { public: StratStartRivendareTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "strat start rivendare", "strat rivendare", 10440, 329) {} };
    class StratEndRivendareTrigger : public EndBossFightTrigger { public: StratEndRivendareTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "strat end rivendare", "strat rivendare", 10440) {} };
    class StratStartMalekiTrigger : public HighStartBossTrigger { public: StratStartMalekiTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "strat start maleki", "strat maleki", 10438, 329) {} };
    class StratEndMalekiTrigger : public EndBossFightTrigger { public: StratEndMalekiTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "strat end maleki", "strat maleki", 10438) {} };
    class StratStartNerubenkanTrigger : public HighStartBossTrigger { public: StratStartNerubenkanTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "strat start nerubenkan", "strat nerubenkan", 10437, 329) {} };
    class StratEndNerubenkanTrigger : public EndBossFightTrigger { public: StratEndNerubenkanTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "strat end nerubenkan", "strat nerubenkan", 10437) {} };
    class StratStartBarthilasTrigger : public HighStartBossTrigger { public: StratStartBarthilasTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "strat start barthilas", "strat barthilas", 10435, 329) {} };
    class StratEndBarthilasTrigger : public EndBossFightTrigger { public: StratEndBarthilasTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "strat end barthilas", "strat barthilas", 10435) {} };
    class StratStartGalfordTrigger : public HighStartBossTrigger { public: StratStartGalfordTrigger(PlayerbotAI* ai) : HighStartBossTrigger(ai, "strat start galford", "strat galford", 10811, 329) {} };
    class StratEndGalfordTrigger : public EndBossFightTrigger { public: StratEndGalfordTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "strat end galford", "strat galford", 10811) {} };
    class StratStartForrestenTimmyTrigger : public HighStartMultiBossTrigger { public: StratStartForrestenTimmyTrigger(PlayerbotAI* ai) : HighStartMultiBossTrigger(ai, "strat start forresten timmy", "strat forresten timmy", { 10558u, 10808u }, 329) {} };
    class StratEndForrestenTimmyTrigger : public EndBossFightTrigger { public: StratEndForrestenTimmyTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "strat end forresten timmy", "strat forresten timmy", 10558) {} };

    class StratAnastariPossessTrigger : public Trigger { public: StratAnastariPossessTrigger(PlayerbotAI* ai) : Trigger(ai, "strat anastari possess", 1) {} bool IsActive() override; };
    class StratAnastariDispelInterruptTrigger : public Trigger { public: StratAnastariDispelInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "strat anastari dispel interrupt", 1) {} bool IsActive() override; };
    class StratBalnazzarMechanicsTrigger : public Trigger { public: StratBalnazzarMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "strat balnazzar mechanics", 1) {} bool IsActive() override; };
    class StratWilleyRiflemenTauntTrigger : public Trigger { public: StratWilleyRiflemenTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "strat willey riflemen taunt", 1) {} bool IsActive() override; };
    class StratRamsteinTauntTrigger : public Trigger { public: StratRamsteinTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "strat ramstein taunt", 1) {} bool IsActive() override; };
    class StratRivendareSkeletonsTrigger : public Trigger { public: StratRivendareSkeletonsTrigger(PlayerbotAI* ai) : Trigger(ai, "strat rivendare skeletons", 1) {} bool IsActive() override; };
    class StratRivendareFlankTrigger : public Trigger { public: StratRivendareFlankTrigger(PlayerbotAI* ai) : Trigger(ai, "strat rivendare flank", 1) {} bool IsActive() override; };
    class StratMalekiInterruptTauntTrigger : public Trigger { public: StratMalekiInterruptTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "strat maleki interrupt taunt", 1) {} bool IsActive() override; };
    class StratNerubenkanScarabsTrigger : public Trigger { public: StratNerubenkanScarabsTrigger(PlayerbotAI* ai) : Trigger(ai, "strat nerubenkan scarabs", 1) {} bool IsActive() override; };
    class StratBarthilasFlankTauntTrigger : public Trigger { public: StratBarthilasFlankTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "strat barthilas flank taunt", 1) {} bool IsActive() override; };
    class StratGalfordMechanicsTrigger : public Trigger { public: StratGalfordMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "strat galford mechanics", 1) {} bool IsActive() override; };
    class StratForrestenTimmyMechanicsTrigger : public Trigger { public: StratForrestenTimmyMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "strat forresten timmy mechanics", 1) {} bool IsActive() override; };
}

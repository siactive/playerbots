#pragma once
#include "DungeonTriggers.h"
#include "GenericTriggers.h"

namespace ai
{
    // Enter / Leave Dungeon Triggers (8 dungeons)
    class ShadowfangKeepEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        ShadowfangKeepEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter shadowfang keep", "shadowfang keep", 33) {}
    };
    class ShadowfangKeepLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        ShadowfangKeepLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave shadowfang keep", "shadowfang keep", 33) {}
    };

    class BlackfathomDeepsEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        BlackfathomDeepsEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter blackfathom deeps", "blackfathom deeps", 48) {}
    };
    class BlackfathomDeepsLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        BlackfathomDeepsLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave blackfathom deeps", "blackfathom deeps", 48) {}
    };

    class GnomereganEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        GnomereganEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter gnomeregan", "gnomeregan", 90) {}
    };
    class GnomereganLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        GnomereganLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave gnomeregan", "gnomeregan", 90) {}
    };

    class RazorfenDownsEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        RazorfenDownsEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter razorfen downs", "razorfen downs", 129) {}
    };
    class RazorfenDownsLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        RazorfenDownsLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave razorfen downs", "razorfen downs", 129) {}
    };

    class UldamanEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        UldamanEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter uldaman", "uldaman", 70) {}
    };
    class UldamanLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        UldamanLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave uldaman", "uldaman", 70) {}
    };

    class ZulFarrakEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        ZulFarrakEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter zulfarrak", "zulfarrak", 209) {}
    };
    class ZulFarrakLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        ZulFarrakLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave zulfarrak", "zulfarrak", 209) {}
    };

    class MaraudonEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        MaraudonEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter maraudon", "maraudon", 349) {}
    };
    class MaraudonLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        MaraudonLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave maraudon", "maraudon", 349) {}
    };

    class SunkenTempleEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        SunkenTempleEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter sunken temple", "sunken temple", 109) {}
    };
    class SunkenTempleLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        SunkenTempleLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave sunken temple", "sunken temple", 109) {}
    };

    // Helper base for map-gated StartBossFightTrigger
    class MidStartBossTrigger : public StartBossFightTrigger
    {
    public:
        MidStartBossTrigger(PlayerbotAI* ai, std::string name, std::string bossStrat, uint64 bossEntry, uint32 mapId)
            : StartBossFightTrigger(ai, name, bossStrat, bossEntry), m_mapId(mapId) {}
        bool IsActive() override
        {
            return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == m_mapId && StartBossFightTrigger::IsActive();
        }
    private:
        uint32 m_mapId;
    };

    // 1. Shadowfang Keep (Map 33)
    class SfkStartArugalTrigger : public MidStartBossTrigger { public: SfkStartArugalTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "sfk start arugal", "sfk arugal", 4275, 33) {} };
    class SfkEndArugalTrigger : public EndBossFightTrigger { public: SfkEndArugalTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "sfk end arugal", "sfk arugal", 4275) {} };
    class SfkStartNandosTrigger : public MidStartBossTrigger { public: SfkStartNandosTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "sfk start nandos", "sfk nandos", 3927, 33) {} };
    class SfkEndNandosTrigger : public EndBossFightTrigger { public: SfkEndNandosTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "sfk end nandos", "sfk nandos", 3927) {} };
    class SfkStartOdoTrigger : public MidStartBossTrigger { public: SfkStartOdoTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "sfk start odo", "sfk odo", 4279, 33) {} };
    class SfkEndOdoTrigger : public EndBossFightTrigger { public: SfkEndOdoTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "sfk end odo", "sfk odo", 4279) {} };

    class SfkArugalDecurseTrigger : public Trigger { public: SfkArugalDecurseTrigger(PlayerbotAI* ai) : Trigger(ai, "sfk arugal decurse", 1) {} bool IsActive() override; };
    class SfkArugalInterruptTrigger : public Trigger { public: SfkArugalInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "sfk arugal interrupt", 1) {} bool IsActive() override; };
    class SfkArugalRepositionTrigger : public Trigger { public: SfkArugalRepositionTrigger(PlayerbotAI* ai) : Trigger(ai, "sfk arugal reposition", 1) {} bool IsActive() override; };
    class SfkNandosWorgsTrigger : public Trigger { public: SfkNandosWorgsTrigger(PlayerbotAI* ai) : Trigger(ai, "sfk nandos worgs", 1) {} bool IsActive() override; };
    class SfkOdoRageTrigger : public Trigger { public: SfkOdoRageTrigger(PlayerbotAI* ai) : Trigger(ai, "sfk odo rage", 1) {} bool IsActive() override; };

    // 2. Blackfathom Deeps (Map 48)
    class BfdStartKelrisTrigger : public MidStartBossTrigger { public: BfdStartKelrisTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "bfd start kelris", "bfd kelris", 4832, 48) {} };
    class BfdEndKelrisTrigger : public EndBossFightTrigger { public: BfdEndKelrisTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "bfd end kelris", "bfd kelris", 4832) {} };
    class BfdStartAkumaiTrigger : public MidStartBossTrigger { public: BfdStartAkumaiTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "bfd start akumai", "bfd akumai", 4829, 48) {} };
    class BfdEndAkumaiTrigger : public EndBossFightTrigger { public: BfdEndAkumaiTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "bfd end akumai", "bfd akumai", 4829) {} };

    class BfdKelrisInterruptTrigger : public Trigger { public: BfdKelrisInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "bfd kelris interrupt", 1) {} bool IsActive() override; };
    class BfdKelrisDispelTrigger : public Trigger { public: BfdKelrisDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "bfd kelris dispel", 1) {} bool IsActive() override; };
    class BfdAkumaiPoisonTrigger : public Trigger { public: BfdAkumaiPoisonTrigger(PlayerbotAI* ai) : Trigger(ai, "bfd akumai poison", 1) {} bool IsActive() override; };
    class BfdAkumaiFlankTrigger : public Trigger { public: BfdAkumaiFlankTrigger(PlayerbotAI* ai) : Trigger(ai, "bfd akumai flank", 1) {} bool IsActive() override; };

    // 3. Gnomeregan (Map 90)
    class GnomerStartElectrocutionerTrigger : public MidStartBossTrigger { public: GnomerStartElectrocutionerTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "gnomer start electrocutioner", "gnomer electrocutioner", 6235, 90) {} };
    class GnomerEndElectrocutionerTrigger : public EndBossFightTrigger { public: GnomerEndElectrocutionerTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "gnomer end electrocutioner", "gnomer electrocutioner", 6235) {} };
    class GnomerStartPummelerTrigger : public MidStartBossTrigger { public: GnomerStartPummelerTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "gnomer start pummeler", "gnomer pummeler", 6229, 90) {} };
    class GnomerEndPummelerTrigger : public EndBossFightTrigger { public: GnomerEndPummelerTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "gnomer end pummeler", "gnomer pummeler", 6229) {} };
    class GnomerStartThermapluggTrigger : public MidStartBossTrigger { public: GnomerStartThermapluggTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "gnomer start thermaplugg", "gnomer thermaplugg", 7800, 90) {} };
    class GnomerEndThermapluggTrigger : public EndBossFightTrigger { public: GnomerEndThermapluggTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "gnomer end thermaplugg", "gnomer thermaplugg", 7800) {} };

    class GnomerElectrocutionerInterruptTrigger : public Trigger { public: GnomerElectrocutionerInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "gnomer electrocutioner interrupt", 1) {} bool IsActive() override; };
    class GnomerElectrocutionerSpreadTrigger : public Trigger { public: GnomerElectrocutionerSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "gnomer electrocutioner spread", 1) {} bool IsActive() override; };
    class GnomerPummelerFlankTrigger : public Trigger { public: GnomerPummelerFlankTrigger(PlayerbotAI* ai) : Trigger(ai, "gnomer pummeler flank", 1) {} bool IsActive() override; };
    class GnomerThermapluggBombEvadeTrigger : public Trigger { public: GnomerThermapluggBombEvadeTrigger(PlayerbotAI* ai) : Trigger(ai, "gnomer thermaplugg bomb evade", 1) {} bool IsActive() override; };
    class GnomerThermapluggBombFocusTrigger : public Trigger { public: GnomerThermapluggBombFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "gnomer thermaplugg bomb focus", 1) {} bool IsActive() override; };
    class GnomerThermapluggTauntTrigger : public Trigger { public: GnomerThermapluggTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "gnomer thermaplugg taunt", 1) {} bool IsActive() override; };

    // 4. Razorfen Downs (Map 129)
    class RfdStartAmnennarTrigger : public MidStartBossTrigger { public: RfdStartAmnennarTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "rfd start amnennar", "rfd amnennar", 7358, 129) {} };
    class RfdEndAmnennarTrigger : public EndBossFightTrigger { public: RfdEndAmnennarTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "rfd end amnennar", "rfd amnennar", 7358) {} };
    class RfdStartPlaguemawTrigger : public MidStartBossTrigger { public: RfdStartPlaguemawTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "rfd start plaguemaw", "rfd plaguemaw", 7356, 129) {} };
    class RfdEndPlaguemawTrigger : public EndBossFightTrigger { public: RfdEndPlaguemawTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "rfd end plaguemaw", "rfd plaguemaw", 7356) {} };
    class RfdStartMordreshTrigger : public MidStartBossTrigger { public: RfdStartMordreshTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "rfd start mordresh", "rfd mordresh", 7357, 129) {} };
    class RfdEndMordreshTrigger : public EndBossFightTrigger { public: RfdEndMordreshTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "rfd end mordresh", "rfd mordresh", 7357) {} };

    class RfdAmnennarInterruptTrigger : public Trigger { public: RfdAmnennarInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "rfd amnennar interrupt", 1) {} bool IsActive() override; };
    class RfdAmnennarSpectresTrigger : public Trigger { public: RfdAmnennarSpectresTrigger(PlayerbotAI* ai) : Trigger(ai, "rfd amnennar spectres", 1) {} bool IsActive() override; };
    class RfdAmnennarDispelTrigger : public Trigger { public: RfdAmnennarDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "rfd amnennar dispel", 1) {} bool IsActive() override; };
    class RfdPlaguemawDiseaseTrigger : public Trigger { public: RfdPlaguemawDiseaseTrigger(PlayerbotAI* ai) : Trigger(ai, "rfd plaguemaw disease", 1) {} bool IsActive() override; };
    class RfdMordreshInterruptTrigger : public Trigger { public: RfdMordreshInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "rfd mordresh interrupt", 1) {} bool IsActive() override; };

    // 5. Uldaman (Map 70)
    class UldStartArchaedasTrigger : public MidStartBossTrigger { public: UldStartArchaedasTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "uld start archaedas", "uld archaedas", 2748, 70) {} };
    class UldEndArchaedasTrigger : public EndBossFightTrigger { public: UldEndArchaedasTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "uld end archaedas", "uld archaedas", 2748) {} };
    class UldStartIronayaTrigger : public MidStartBossTrigger { public: UldStartIronayaTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "uld start ironaya", "uld ironaya", 7228, 70) {} };
    class UldEndIronayaTrigger : public EndBossFightTrigger { public: UldEndIronayaTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "uld end ironaya", "uld ironaya", 7228) {} };
    class UldStartStoneKeeperTrigger : public MidStartBossTrigger { public: UldStartStoneKeeperTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "uld start stone keeper", "uld stone keeper", 7206, 70) {} };
    class UldEndStoneKeeperTrigger : public EndBossFightTrigger { public: UldEndStoneKeeperTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "uld end stone keeper", "uld stone keeper", 7206) {} };

    class UldArchaedasAddsTrigger : public Trigger { public: UldArchaedasAddsTrigger(PlayerbotAI* ai) : Trigger(ai, "uld archaedas adds", 1) {} bool IsActive() override; };
    class UldIronayaFlankTauntTrigger : public Trigger { public: UldIronayaFlankTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "uld ironaya flank taunt", 1) {} bool IsActive() override; };
    class UldStoneKeeperEvadeTrigger : public Trigger { public: UldStoneKeeperEvadeTrigger(PlayerbotAI* ai) : Trigger(ai, "uld stone keeper evade", 1) {} bool IsActive() override; };

    // 6. Zul'Farrak (Map 209)
    class ZfStartZumrahTrigger : public MidStartBossTrigger { public: ZfStartZumrahTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "zf start zumrah", "zf zumrah", 7271, 209) {} };
    class ZfEndZumrahTrigger : public EndBossFightTrigger { public: ZfEndZumrahTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zf end zumrah", "zf zumrah", 7271) {} };
    class ZfStartGahzrillaTrigger : public MidStartBossTrigger { public: ZfStartGahzrillaTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "zf start gahzrilla", "zf gahzrilla", 7273, 209) {} };
    class ZfEndGahzrillaTrigger : public EndBossFightTrigger { public: ZfEndGahzrillaTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zf end gahzrilla", "zf gahzrilla", 7273) {} };
    class ZfStartAntusulTrigger : public MidStartBossTrigger { public: ZfStartAntusulTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "zf start antusul", "zf antusul", 8127, 209) {} };
    class ZfEndAntusulTrigger : public EndBossFightTrigger { public: ZfEndAntusulTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zf end antusul", "zf antusul", 8127) {} };
    class ZfStartUkorzTrigger : public MidStartBossTrigger { public: ZfStartUkorzTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "zf start ukorz", "zf ukorz", 7267, 209) {} };
    class ZfEndUkorzTrigger : public EndBossFightTrigger { public: ZfEndUkorzTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zf end ukorz", "zf ukorz", 7267) {} };

    class ZfZumrahInterruptTrigger : public Trigger { public: ZfZumrahInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "zf zumrah interrupt", 1) {} bool IsActive() override; };
    class ZfZumrahWardAddsTrigger : public Trigger { public: ZfZumrahWardAddsTrigger(PlayerbotAI* ai) : Trigger(ai, "zf zumrah ward adds", 1) {} bool IsActive() override; };
    class ZfGahzrillaDispelTrigger : public Trigger { public: ZfGahzrillaDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "zf gahzrilla dispel", 1) {} bool IsActive() override; };
    class ZfGahzrillaTauntTrigger : public Trigger { public: ZfGahzrillaTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "zf gahzrilla taunt", 1) {} bool IsActive() override; };
    class ZfAntusulInterruptTrigger : public Trigger { public: ZfAntusulInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "zf antusul interrupt", 1) {} bool IsActive() override; };
    class ZfAntusulTotemsAddsTrigger : public Trigger { public: ZfAntusulTotemsAddsTrigger(PlayerbotAI* ai) : Trigger(ai, "zf antusul totems adds", 1) {} bool IsActive() override; };
    class ZfUkorzAddsFlankTrigger : public Trigger { public: ZfUkorzAddsFlankTrigger(PlayerbotAI* ai) : Trigger(ai, "zf ukorz adds flank", 1) {} bool IsActive() override; };

    // 7. Maraudon (Map 349)
    class MaraStartPrincessTrigger : public MidStartBossTrigger { public: MaraStartPrincessTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "mara start princess", "mara princess", 12201, 349) {} };
    class MaraEndPrincessTrigger : public EndBossFightTrigger { public: MaraEndPrincessTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "mara end princess", "mara princess", 12201) {} };
    class MaraStartNoxxionTrigger : public MidStartBossTrigger { public: MaraStartNoxxionTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "mara start noxxion", "mara noxxion", 13282, 349) {} };
    class MaraEndNoxxionTrigger : public EndBossFightTrigger { public: MaraEndNoxxionTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "mara end noxxion", "mara noxxion", 13282) {} };
    class MaraStartCelebrasTrigger : public MidStartBossTrigger { public: MaraStartCelebrasTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "mara start celebras", "mara celebras", 12225, 349) {} };
    class MaraEndCelebrasTrigger : public EndBossFightTrigger { public: MaraEndCelebrasTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "mara end celebras", "mara celebras", 12225) {} };
    class MaraStartGizlockTrigger : public MidStartBossTrigger { public: MaraStartGizlockTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "mara start gizlock", "mara gizlock", 13601, 349) {} };
    class MaraEndGizlockTrigger : public EndBossFightTrigger { public: MaraEndGizlockTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "mara end gizlock", "mara gizlock", 13601) {} };
    class MaraStartLandslideTrigger : public MidStartBossTrigger { public: MaraStartLandslideTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "mara start landslide", "mara landslide", 12203, 349) {} };
    class MaraEndLandslideTrigger : public EndBossFightTrigger { public: MaraEndLandslideTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "mara end landslide", "mara landslide", 12203) {} };

    class MaraPrincessEvadeTrigger : public Trigger { public: MaraPrincessEvadeTrigger(PlayerbotAI* ai) : Trigger(ai, "mara princess evade", 1) {} bool IsActive() override; };
    class MaraPrincessFearTrigger : public Trigger { public: MaraPrincessFearTrigger(PlayerbotAI* ai) : Trigger(ai, "mara princess fear", 1) {} bool IsActive() override; };
    class MaraPrincessTauntTrigger : public Trigger { public: MaraPrincessTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "mara princess taunt", 1) {} bool IsActive() override; };
    class MaraNoxxionSpawnsTrigger : public Trigger { public: MaraNoxxionSpawnsTrigger(PlayerbotAI* ai) : Trigger(ai, "mara noxxion spawns", 1) {} bool IsActive() override; };
    class MaraNoxxionPoisonTrigger : public Trigger { public: MaraNoxxionPoisonTrigger(PlayerbotAI* ai) : Trigger(ai, "mara noxxion poison", 1) {} bool IsActive() override; };
    class MaraCelebrasInterruptTrigger : public Trigger { public: MaraCelebrasInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "mara celebras interrupt", 1) {} bool IsActive() override; };
    class MaraCelebrasAddsTrigger : public Trigger { public: MaraCelebrasAddsTrigger(PlayerbotAI* ai) : Trigger(ai, "mara celebras adds", 1) {} bool IsActive() override; };
    class MaraCelebrasDispelTrigger : public Trigger { public: MaraCelebrasDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "mara celebras dispel", 1) {} bool IsActive() override; };
    class MaraGizlockFlankSpreadTrigger : public Trigger { public: MaraGizlockFlankSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "mara gizlock flank spread", 1) {} bool IsActive() override; };
    class MaraLandslideAddsTauntTrigger : public Trigger { public: MaraLandslideAddsTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "mara landslide adds taunt", 1) {} bool IsActive() override; };

    // 8. Sunken Temple (Map 109)
    class StStartEranikusTrigger : public MidStartBossTrigger { public: StStartEranikusTrigger(PlayerbotAI* ai) : MidStartBossTrigger(ai, "st start eranikus", "st eranikus", 5709, 109) {} };
    class StEndEranikusTrigger : public EndBossFightTrigger { public: StEndEranikusTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "st end eranikus", "st eranikus", 5709) {} };
    class StStartJammalanTrigger : public Trigger { public: StStartJammalanTrigger(PlayerbotAI* ai) : Trigger(ai, "st start jammalan", 1) {} bool IsActive() override; };
    class StEndJammalanTrigger : public EndBossFightTrigger { public: StEndJammalanTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "st end jammalan", "st jammalan", 5710) {} };
    class StStartDrakesTrigger : public Trigger { public: StStartDrakesTrigger(PlayerbotAI* ai) : Trigger(ai, "st start drakes", 1) {} bool IsActive() override; };
    class StEndDrakesTrigger : public EndBossFightTrigger { public: StEndDrakesTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "st end drakes", "st drakes", 5719) {} };

    class StEranikusDispelTrigger : public Trigger { public: StEranikusDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "st eranikus dispel", 1) {} bool IsActive() override; };
    class StEranikusFlankTauntTrigger : public Trigger { public: StEranikusFlankTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "st eranikus flank taunt", 1) {} bool IsActive() override; };
    class StJammalanInterruptTrigger : public Trigger { public: StJammalanInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "st jammalan interrupt", 1) {} bool IsActive() override; };
    class StJammalanTotemOgomTrigger : public Trigger { public: StJammalanTotemOgomTrigger(PlayerbotAI* ai) : Trigger(ai, "st jammalan totem ogom", 1) {} bool IsActive() override; };
    class StJammalanDispelHexTrigger : public Trigger { public: StJammalanDispelHexTrigger(PlayerbotAI* ai) : Trigger(ai, "st jammalan dispel hex", 1) {} bool IsActive() override; };
    class StDrakesFlankTauntTrigger : public Trigger { public: StDrakesFlankTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "st drakes flank taunt", 1) {} bool IsActive() override; };
}

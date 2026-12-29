#pragma once
#include "DungeonTriggers.h"
#include "GenericTriggers.h"
#include <initializer_list>
#include <vector>

namespace ai
{
    // Enter / Leave Dungeon Triggers (5 Classic Low-Tier Dungeons)
    class RagefireChasmEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        RagefireChasmEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter ragefire chasm", "ragefire chasm", 389) {}
    };
    class RagefireChasmLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        RagefireChasmLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave ragefire chasm", "ragefire chasm", 389) {}
    };

    class DeadminesEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        DeadminesEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter deadmines", "deadmines", 36) {}
    };
    class DeadminesLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        DeadminesLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave deadmines", "deadmines", 36) {}
    };

    class WailingCavernsEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        WailingCavernsEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter wailing caverns", "wailing caverns", 43) {}
    };
    class WailingCavernsLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        WailingCavernsLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave wailing caverns", "wailing caverns", 43) {}
    };

    class StockadeEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        StockadeEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter stockade", "stockade", 34) {}
    };
    class StockadeLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        StockadeLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave stockade", "stockade", 34) {}
    };

    class RazorfenKraulEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        RazorfenKraulEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter razorfen kraul", "razorfen kraul", 47) {}
    };
    class RazorfenKraulLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        RazorfenKraulLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave razorfen kraul", "razorfen kraul", 47) {}
    };

    // Multi-entry map-gated Start/End Boss Fight Trigger helpers
    class LowStartBossTrigger : public Trigger
    {
    public:
        LowStartBossTrigger(PlayerbotAI* ai, std::string name, std::string bossStrat, uint32 mapId, std::initializer_list<uint32> entries)
            : Trigger(ai, name, 1), m_bossStrat(std::move(bossStrat)), m_mapId(mapId), m_entries(entries) {}
        bool IsActive() override;
    private:
        std::string m_bossStrat;
        uint32 m_mapId;
        std::vector<uint32> m_entries;
    };

    class LowEndBossTrigger : public EndBossFightTrigger
    {
    public:
        LowEndBossTrigger(PlayerbotAI* ai, std::string name, std::string bossStrat, uint32 mapId, uint64 primaryBossId = 0)
            : EndBossFightTrigger(ai, name, bossStrat, primaryBossId), m_mapId(mapId) {}
        bool IsActive() override
        {
            return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == m_mapId && EndBossFightTrigger::IsActive();
        }
    private:
        uint32 m_mapId;
    };

    // 1. Ragefire Chasm (Map 389)
    class RfcStartTaragamanTrigger : public LowStartBossTrigger { public: RfcStartTaragamanTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "rfc start taragaman", "rfc taragaman", 389, { 11520u, 11517u }) {} };
    class RfcEndTaragamanTrigger : public LowEndBossTrigger { public: RfcEndTaragamanTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "rfc end taragaman", "rfc taragaman", 389, 11520) {} };
    class RfcStartJergoshTrigger : public LowStartBossTrigger { public: RfcStartJergoshTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "rfc start jergosh", "rfc jergosh", 389, { 11518u, 11519u }) {} };
    class RfcEndJergoshTrigger : public LowEndBossTrigger { public: RfcEndJergoshTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "rfc end jergosh", "rfc jergosh", 389, 11518) {} };

    class RfcTaragamanTauntTrigger : public Trigger { public: RfcTaragamanTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "rfc taragaman taunt", 1) {} bool IsActive() override; };
    class RfcTaragamanPositionTrigger : public Trigger { public: RfcTaragamanPositionTrigger(PlayerbotAI* ai) : Trigger(ai, "rfc taragaman position", 1) {} bool IsActive() override; };
    class RfcJergoshInterruptTrigger : public Trigger { public: RfcJergoshInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "rfc jergosh interrupt", 1) {} bool IsActive() override; };
    class RfcJergoshCleanseTrigger : public Trigger { public: RfcJergoshCleanseTrigger(PlayerbotAI* ai) : Trigger(ai, "rfc jergosh cleanse", 1) {} bool IsActive() override; };

    // 2. The Deadmines (Map 36)
    class DeadmStartRhahkzorTrigger : public LowStartBossTrigger { public: DeadmStartRhahkzorTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "deadm start rhahkzor", "deadm rhahkzor", 36, { 644u, 1763u }) {} };
    class DeadmEndRhahkzorTrigger : public LowEndBossTrigger { public: DeadmEndRhahkzorTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "deadm end rhahkzor", "deadm rhahkzor", 36, 644) {} };
    class DeadmStartSneedTrigger : public LowStartBossTrigger { public: DeadmStartSneedTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "deadm start sneed", "deadm sneed", 36, { 642u, 643u }) {} };
    class DeadmEndSneedTrigger : public LowEndBossTrigger { public: DeadmEndSneedTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "deadm end sneed", "deadm sneed", 36, 643) {} };
    class DeadmStartSmiteTrigger : public LowStartBossTrigger { public: DeadmStartSmiteTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "deadm start smite", "deadm smite", 36, { 646u }) {} };
    class DeadmEndSmiteTrigger : public LowEndBossTrigger { public: DeadmEndSmiteTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "deadm end smite", "deadm smite", 36, 646) {} };
    class DeadmStartGreenskinTrigger : public LowStartBossTrigger { public: DeadmStartGreenskinTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "deadm start greenskin", "deadm greenskin", 36, { 647u, 645u }) {} };
    class DeadmEndGreenskinTrigger : public LowEndBossTrigger { public: DeadmEndGreenskinTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "deadm end greenskin", "deadm greenskin", 36, 647) {} };
    class DeadmStartVanCleefTrigger : public LowStartBossTrigger { public: DeadmStartVanCleefTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "deadm start vancleef", "deadm vancleef", 36, { 639u }) {} };
    class DeadmEndVanCleefTrigger : public LowEndBossTrigger { public: DeadmEndVanCleefTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "deadm end vancleef", "deadm vancleef", 36, 639) {} };

    class DeadmRhahkzorInterruptTrigger : public Trigger { public: DeadmRhahkzorInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "deadm rhahkzor interrupt", 1) {} bool IsActive() override; };
    class DeadmRhahkzorTankTrigger : public Trigger { public: DeadmRhahkzorTankTrigger(PlayerbotAI* ai) : Trigger(ai, "deadm rhahkzor tank", 1) {} bool IsActive() override; };
    class DeadmSneedFearDispelTrigger : public Trigger { public: DeadmSneedFearDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "deadm sneed fear dispel", 1) {} bool IsActive() override; };
    class DeadmSneedEjectTrigger : public Trigger { public: DeadmSneedEjectTrigger(PlayerbotAI* ai) : Trigger(ai, "deadm sneed eject", 1) {} bool IsActive() override; };
    class DeadmSmiteReacquireTrigger : public Trigger { public: DeadmSmiteReacquireTrigger(PlayerbotAI* ai) : Trigger(ai, "deadm smite reacquire", 1) {} bool IsActive() override; };
    class DeadmGreenskinInterruptTrigger : public Trigger { public: DeadmGreenskinInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "deadm greenskin interrupt", 1) {} bool IsActive() override; };
    class DeadmGreenskinMechanicsTrigger : public Trigger { public: DeadmGreenskinMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "deadm greenskin mechanics", 1) {} bool IsActive() override; };
    class DeadmVanCleefAddsTrigger : public Trigger { public: DeadmVanCleefAddsTrigger(PlayerbotAI* ai) : Trigger(ai, "deadm vancleef adds", 1) {} bool IsActive() override; };

    // 3. Wailing Caverns (Map 43)
    class WcStartFanglordsTrigger : public LowStartBossTrigger { public: WcStartFanglordsTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "wc start fanglords", "wc fanglords", 43, { 3671u, 3669u, 3670u, 3673u }) {} };
    class WcEndFanglordsTrigger : public LowEndBossTrigger { public: WcEndFanglordsTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "wc end fanglords", "wc fanglords", 43, 3671) {} };
    class WcStartVerdanTrigger : public LowStartBossTrigger { public: WcStartVerdanTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "wc start verdan", "wc verdan", 43, { 5775u, 3674u, 3653u }) {} };
    class WcEndVerdanTrigger : public LowEndBossTrigger { public: WcEndVerdanTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "wc end verdan", "wc verdan", 43, 5775) {} };
    class WcStartMutanusTrigger : public LowStartBossTrigger { public: WcStartMutanusTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "wc start mutanus", "wc mutanus", 43, { 3654u }) {} };
    class WcEndMutanusTrigger : public LowEndBossTrigger { public: WcEndMutanusTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "wc end mutanus", "wc mutanus", 43, 3654) {} };

    class WcFanglordsInterruptTrigger : public Trigger { public: WcFanglordsInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "wc fanglords interrupt", 1) {} bool IsActive() override; };
    class WcFanglordsDispelSnareTrigger : public Trigger { public: WcFanglordsDispelSnareTrigger(PlayerbotAI* ai) : Trigger(ai, "wc fanglords dispel snare", 1) {} bool IsActive() override; };
    class WcVerdanInterruptTrigger : public Trigger { public: WcVerdanInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "wc verdan interrupt", 1) {} bool IsActive() override; };
    class WcVerdanMechanicsTrigger : public Trigger { public: WcVerdanMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "wc verdan mechanics", 1) {} bool IsActive() override; };
    class WcMutanusInterruptTrigger : public Trigger { public: WcMutanusInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "wc mutanus interrupt", 1) {} bool IsActive() override; };
    class WcMutanusDispelTauntTrigger : public Trigger { public: WcMutanusDispelTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "wc mutanus dispel taunt", 1) {} bool IsActive() override; };

    // 4. The Stockade (Map 34)
    class StockStartTargorrTrigger : public LowStartBossTrigger { public: StockStartTargorrTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "stock start targorr", "stock targorr", 34, { 1696u, 1666u, 1720u }) {} };
    class StockEndTargorrTrigger : public LowEndBossTrigger { public: StockEndTargorrTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "stock end targorr", "stock targorr", 34, 1696) {} };
    class StockStartHamhockTrigger : public LowStartBossTrigger { public: StockStartHamhockTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "stock start hamhock", "stock hamhock", 34, { 1717u }) {} };
    class StockEndHamhockTrigger : public LowEndBossTrigger { public: StockEndHamhockTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "stock end hamhock", "stock hamhock", 34, 1717) {} };
    class StockStartBazilTrigger : public LowStartBossTrigger { public: StockStartBazilTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "stock start bazil", "stock bazil", 34, { 1716u, 1663u }) {} };
    class StockEndBazilTrigger : public LowEndBossTrigger { public: StockEndBazilTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "stock end bazil", "stock bazil", 34, 1716) {} };

    class StockTargorrMechanicsTrigger : public Trigger { public: StockTargorrMechanicsTrigger(PlayerbotAI* ai) : Trigger(ai, "stock targorr mechanics", 1) {} bool IsActive() override; };
    class StockHamhockInterruptPurgeTrigger : public Trigger { public: StockHamhockInterruptPurgeTrigger(PlayerbotAI* ai) : Trigger(ai, "stock hamhock interrupt purge", 1) {} bool IsActive() override; };
    class StockHamhockSpreadTrigger : public Trigger { public: StockHamhockSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "stock hamhock spread", 1) {} bool IsActive() override; };
    class StockBazilDispelFearTrigger : public Trigger { public: StockBazilDispelFearTrigger(PlayerbotAI* ai) : Trigger(ai, "stock bazil dispel fear", 1) {} bool IsActive() override; };
    class StockBazilSnareTrigger : public Trigger { public: StockBazilSnareTrigger(PlayerbotAI* ai) : Trigger(ai, "stock bazil snare", 1) {} bool IsActive() override; };

    // 5. Razorfen Kraul (Map 47)
    class RfkStartHalmgarTrigger : public LowStartBossTrigger { public: RfkStartHalmgarTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "rfk start halmgar", "rfk halmgar", 47, { 6168u, 4842u }) {} };
    class RfkEndHalmgarTrigger : public LowEndBossTrigger { public: RfkEndHalmgarTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "rfk end halmgar", "rfk halmgar", 47, 4842) {} };
    class RfkStartJargbaTrigger : public LowStartBossTrigger { public: RfkStartJargbaTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "rfk start jargba", "rfk jargba", 47, { 4424u, 4428u }) {} };
    class RfkEndJargbaTrigger : public LowEndBossTrigger { public: RfkEndJargbaTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "rfk end jargba", "rfk jargba", 47, 4428) {} };
    class RfkStartRamtuskTrigger : public LowStartBossTrigger { public: RfkStartRamtuskTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "rfk start ramtusk", "rfk ramtusk", 47, { 4420u, 4422u, 4425u }) {} };
    class RfkEndRamtuskTrigger : public LowEndBossTrigger { public: RfkEndRamtuskTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "rfk end ramtusk", "rfk ramtusk", 47, 4420) {} };
    class RfkStartCharlgaTrigger : public LowStartBossTrigger { public: RfkStartCharlgaTrigger(PlayerbotAI* ai) : LowStartBossTrigger(ai, "rfk start charlga", "rfk charlga", 47, { 4421u }) {} };
    class RfkEndCharlgaTrigger : public LowEndBossTrigger { public: RfkEndCharlgaTrigger(PlayerbotAI* ai) : LowEndBossTrigger(ai, "rfk end charlga", "rfk charlga", 47, 4421) {} };

    class RfkHalmgarInterruptTrigger : public Trigger { public: RfkHalmgarInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "rfk halmgar interrupt", 1) {} bool IsActive() override; };
    class RfkHalmgarTotemsAddsTrigger : public Trigger { public: RfkHalmgarTotemsAddsTrigger(PlayerbotAI* ai) : Trigger(ai, "rfk halmgar totems adds", 1) {} bool IsActive() override; };
    class RfkJargbaInterruptMcTrigger : public Trigger { public: RfkJargbaInterruptMcTrigger(PlayerbotAI* ai) : Trigger(ai, "rfk jargba interrupt mc", 1) {} bool IsActive() override; };
    class RfkJargbaAddsTrigger : public Trigger { public: RfkJargbaAddsTrigger(PlayerbotAI* ai) : Trigger(ai, "rfk jargba adds", 1) {} bool IsActive() override; };
    class RfkRamtuskSpearhideTrigger : public Trigger { public: RfkRamtuskSpearhideTrigger(PlayerbotAI* ai) : Trigger(ai, "rfk ramtusk spearhide", 1) {} bool IsActive() override; };
    class RfkRamtuskDispelTankTrigger : public Trigger { public: RfkRamtuskDispelTankTrigger(PlayerbotAI* ai) : Trigger(ai, "rfk ramtusk dispel tank", 1) {} bool IsActive() override; };
    class RfkCharlgaInterruptPurgeTrigger : public Trigger { public: RfkCharlgaInterruptPurgeTrigger(PlayerbotAI* ai) : Trigger(ai, "rfk charlga interrupt purge", 1) {} bool IsActive() override; };
    class RfkCharlgaSpreadTrigger : public Trigger { public: RfkCharlgaSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "rfk charlga spread", 1) {} bool IsActive() override; };
}

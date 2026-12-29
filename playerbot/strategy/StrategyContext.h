#pragma once

#include "CustomStrategy.h"
#include "generic/NonCombatStrategy.h"
#include "generic/RacialsStrategy.h"
#include "generic/ChatCommandHandlerStrategy.h"
#include "generic/WorldPacketHandlerStrategy.h"
#include "generic/DeadStrategy.h"
#include "generic/QuestStrategies.h"
#include "generic/LootNonCombatStrategy.h"
#include "generic/DuelStrategy.h"
#include "generic/KiteStrategy.h"
#include "generic/FleeStrategy.h"
#include "generic/FollowMasterStrategy.h"
#include "generic/RunawayStrategy.h"
#include "generic/StayStrategy.h"
#include "generic/UseFoodStrategy.h"
#include "generic/ConserveManaStrategy.h"
#include "generic/EmoteStrategy.h"
#include "generic/TankAssistStrategy.h"
#include "generic/DpsAssistStrategy.h"
#include "generic/PassiveStrategy.h"
#include "generic/GrindingStrategy.h"
#include "generic/UsePotionsStrategy.h"
#include "generic/GuardStrategy.h"
#include "generic/CastTimeStrategy.h"
#include "generic/ThreatStrategy.h"
#include "generic/TellTargetStrategy.h"
#include "generic/AttackEnemyPlayersStrategy.h"
#include "generic/MarkRtiStrategy.h"
#include "generic/MeleeCombatStrategy.h"
#include "generic/PullStrategy.h"
#include "generic/RangedCombatStrategy.h"
#include "generic/ReturnStrategy.h"
#include "generic/RpgStrategy.h"
#include "generic/TravelStrategy.h"
#include "generic/RTSCStrategy.h"
#include "generic/DebugStrategy.h"
#include "generic/BattlegroundStrategy.h"
#include "generic/LfgStrategy.h"
#include "generic/MaintenanceStrategy.h"
#include "generic/GroupStrategy.h"
#include "generic/GuildStrategy.h"
#include "generic/FocusTargetStrategy.h"
#include "generic/AvoidMobsStrategy.h"
#include "generic/WanderStrategy.h"
#include "generic/ConsumableStrategy.h"
#include "generic/WorldBuffTravelStrategy.h"
#ifdef GenerateBotTests
#include "tests/TestStrategy.h"
#endif

#include "generic/DungeonStrategy.h"
#include "generic/ScarletMonasteryDungeonStrategies.h"
#include "generic/ClassicLowDungeonStrategies.h"
#include "generic/ClassicMidDungeonStrategies.h"
#include "generic/ClassicHighDungeonStrategies.h"
#include "generic/WorldBossStrategies.h"
#include "generic/OnyxiasLairDungeonStrategies.h"
#include "generic/MoltenCoreDungeonStrategies.h"
#include "generic/BlackwingLairDungeonStrategies.h"
#include "generic/ZulGurubDungeonStrategies.h"
#include "generic/RuinsOfAhnqirajDungeonStrategies.h"
#include "generic/TempleOfAhnqirajDungeonStrategies.h"
#include "generic/KarazhanDungeonStrategies.h"
#include "generic/NaxxramasDungeonStrategies.h"
#include "generic/MechanarDungeonStrategies.h"

namespace ai
{
    class StrategyContext : public NamedObjectContext<Strategy>
    {
    public:
        StrategyContext()
        {
            creators["racials"] = [](PlayerbotAI* ai) { return new RacialsStrategy(ai); };
            creators["loot"] = [](PlayerbotAI* ai) { return new LootNonCombatStrategy(ai); };
            creators["gather"] = [](PlayerbotAI* ai) { return new GatherStrategy(ai); };
            creators["fetch"] = [](PlayerbotAI* ai) { return new FetchStrategy(ai); };
            creators["roll"] = [](PlayerbotAI* ai) { return new RollStrategy(ai); };
            creators["delayed roll"] = [](PlayerbotAI* ai) { return new DelayedRollStrategy(ai); };
            creators["emote"] = [](PlayerbotAI* ai) { return new EmoteStrategy(ai); };
            creators["passive"] = [](PlayerbotAI* ai) { return new PassiveStrategy(ai); };
            creators["conserve mana"] = [](PlayerbotAI* ai) { return new ConserveManaStrategy(ai); };
            creators["food"] = [](PlayerbotAI* ai) { return new UseFoodStrategy(ai); };
            creators["consumables"] = [](PlayerbotAI* ai) { return new ConsumableStrategy(ai); };
            creators["chat"] = [](PlayerbotAI* ai) { return new ChatCommandHandlerStrategy(ai); };
            creators["default"] = [](PlayerbotAI* ai) { return new WorldPacketHandlerStrategy(ai); };
            creators["ready check"] = [](PlayerbotAI* ai) { return new ReadyCheckStrategy(ai); };
            creators["dead"] = [](PlayerbotAI* ai) { return new DeadStrategy(ai); };
            creators["flee"] = [](PlayerbotAI* ai) { return new FleeStrategy(ai); };
            creators["avoid mobs"] = [](PlayerbotAI* ai) { return new AvoidMobsStrategy(ai); };
            creators["duel"] = [](PlayerbotAI* ai) { return new DuelStrategy(ai); };
            creators["start duel"] = [](PlayerbotAI* ai) { return new StartDuelStrategy(ai); };
            creators["kite"] = [](PlayerbotAI* ai) { return new KiteStrategy(ai); };
            creators["potions"] = [](PlayerbotAI* ai) { return new UsePotionsStrategy(ai); };
            creators["cast time"] = [](PlayerbotAI* ai) { return new CastTimeStrategy(ai); };
            creators["threat"] = [](PlayerbotAI* ai) { return new ThreatStrategy(ai); };
            creators["tell target"] = [](PlayerbotAI* ai) { return new TellTargetStrategy(ai); };
            creators["pvp"] = [](PlayerbotAI* ai) { return new AttackEnemyPlayersStrategy(ai); };
            creators["return"] = [](PlayerbotAI* ai) { return new ReturnStrategy(ai); };
            creators["lfg"] = [](PlayerbotAI* ai) { return new LfgStrategy(ai); };
            creators["custom"] = [](PlayerbotAI* ai) { return new CustomStrategy(ai); };
            creators["reveal"] = [](PlayerbotAI* ai) { return new RevealStrategy(ai); };
            creators["collision"] = [](PlayerbotAI* ai) { return new CollisionStrategy(ai); };
            creators["rpg"] = [](PlayerbotAI* ai) { return new RpgStrategy(ai); };
            creators["rpg quest"] = [](PlayerbotAI* ai) { return new RpgQuestStrategy(ai); };
            creators["rpg vendor"] = [](PlayerbotAI* ai) { return new RpgVendorStrategy(ai); };
            creators["rpg explore"] = [](PlayerbotAI* ai) { return new RpgExploreStrategy(ai); };
            creators["rpg maintenance"] = [](PlayerbotAI* ai) { return new RpgMaintenanceStrategy(ai); };
            creators["rpg guild"] = [](PlayerbotAI* ai) { return new RpgGuildStrategy(ai); };
            creators["rpg bank"] = [](PlayerbotAI* ai) { return new RpgBankStrategy(ai); };
            creators["rpg bg"] = [](PlayerbotAI* ai) { return new RpgBgStrategy(ai); };
            creators["rpg player"] = [](PlayerbotAI* ai) { return new RpgPlayerStrategy(ai); };
            creators["rpg craft"] = [](PlayerbotAI* ai) { return new RpgCraftStrategy(ai); };
            creators["rpg jump"] = [](PlayerbotAI* ai) { return new RpgJumpStrategy(ai); };
            creators["follow jump"] = [](PlayerbotAI* ai) { return new FollowJumpStrategy(ai); };
            creators["chase jump"] = [](PlayerbotAI* ai) { return new ChaseJumpStrategy(ai); };
			creators["travel"] = [](PlayerbotAI* ai) { return new TravelStrategy(ai); };
            creators["travel once"] = [](PlayerbotAI* ai) { return new TravelOnceStrategy(ai); };
            creators["explore"] = [](PlayerbotAI* ai) { return new ExploreStrategy(ai); };
            creators["map"] = [](PlayerbotAI* ai) { return new MapStrategy(ai); };
            creators["map full"] = [](PlayerbotAI* ai) { return new MapFullStrategy(ai); };
            creators["sit"] = [](PlayerbotAI* ai) { return new SitStrategy(ai); };
            creators["mark rti"] = [](PlayerbotAI* ai) { return new MarkRtiStrategy(ai); };
            creators["ads"] = [](PlayerbotAI* ai) { return new PossibleAddsStrategy(ai); };
            creators["close"] = [](PlayerbotAI* ai) { return new MeleeCombatStrategy(ai); };
            creators["ranged"] = [](PlayerbotAI* ai) { return new RangedCombatStrategy(ai); };
            creators["behind"] = [](PlayerbotAI* ai) { return new SetBehindCombatStrategy(ai); };
            creators["bg"] = [](PlayerbotAI* ai) { return new BGStrategy(ai); };
            creators["battleground"] = [](PlayerbotAI* ai) { return new BattlegroundStrategy(ai); };
            creators["warsong"] = [](PlayerbotAI* ai) { return new WarsongStrategy(ai); };
            creators["alterac"] = [](PlayerbotAI* ai) { return new AlteracStrategy(ai); };
            creators["arathi"] = [](PlayerbotAI* ai) { return new ArathiStrategy(ai); };
            creators["eye"] = [](PlayerbotAI* ai) { return new EyeStrategy(ai); };
            creators["isle"] = [](PlayerbotAI* ai) { return new IsleStrategy(ai); };
            creators["arena"] = [](PlayerbotAI* ai) { return new ArenaStrategy(ai); };
            creators["mount"] = [](PlayerbotAI* ai) { return new MountStrategy(ai); };
            creators["attack tagged"] = [](PlayerbotAI* ai) { return new AttackTaggedStrategy(ai); };
            creators["debug"] = [](PlayerbotAI* ai) { return new DebugStrategy(ai); };
            creators["debug action"] = [](PlayerbotAI* ai) { return new DebugActionStrategy(ai); };
            creators["debug move"] = [](PlayerbotAI* ai) { return new DebugMoveStrategy(ai); };
            creators["debug rpg"] = [](PlayerbotAI* ai) { return new DebugRpgStrategy(ai); };
            creators["debug spell"] = [](PlayerbotAI* ai) { return new DebugSpellStrategy(ai); };
            creators["debug travel"] = [](PlayerbotAI* ai) { return new DebugTravelStrategy(ai); };
            creators["debug threat"] = [](PlayerbotAI* ai) { return new DebugThreatStrategy(ai); };
            creators["debug mount"] = [](PlayerbotAI* ai) { return new DebugMountStrategy(ai); };
            creators["debug grind"] = [](PlayerbotAI* ai) { return new DebugGrindStrategy(ai); };
            creators["debug loot"] = [](PlayerbotAI* ai) { return new DebugLootStrategy(ai); };
            creators["debug log"] = [](PlayerbotAI* ai) { return new DebugLogStrategy(ai); };
            creators["debug llm"] = [](PlayerbotAI* ai) { return new DebugLLMStrategy(ai); };
            creators["debug stuck"] = [](PlayerbotAI* ai) { return new DebugStuckStrategy(ai); };
            creators["debug xp"] = [](PlayerbotAI* ai) { return new DebugXpStrategy(ai); };
            creators["debug equip"] = [](PlayerbotAI* ai) { return new DebugEquipStrategy(ai); };
            creators["debug logname"] = [](PlayerbotAI* ai) { return new DebugLogNameStrategy(ai); };
            creators["debug heartbeat"] = [](PlayerbotAI* ai) { return new DebugHeartbeatStrategy(ai); };
            creators["debug reactions"] = [](PlayerbotAI* ai) { return new DebugReactionsStrategy(ai); };
            creators["rtsc"] = [](PlayerbotAI* ai) { return new RTSCStrategy(ai); };
            creators["rtsc jump"] = [](PlayerbotAI* ai) { return new RTSCSJumptrategy(ai); };
            creators["maintenance"] = [](PlayerbotAI* ai) { return new MaintenanceStrategy(ai); };
            creators["group"] = [](PlayerbotAI* ai) { return new GroupStrategy(ai); };
            creators["guild"] = [](PlayerbotAI* ai) { return new GuildStrategy(ai); };
            creators["grind"] = [](PlayerbotAI* ai) { return new GrindingStrategy(ai); };
            creators["avoid aoe"] = [](PlayerbotAI* ai) { return new AvoidAoeStrategy(ai); };
            creators["avoid specific creatures"] = [](PlayerbotAI* ai) { return new AvoidSpecificCreaturesStrategy(ai); };
            creators["wait for attack"] = [](PlayerbotAI* ai) { return new WaitForAttackStrategy(ai); };
            creators["pull back"] = [](PlayerbotAI* ai) { return new PullBackStrategy(ai); };
            creators["focus heal targets"] = [](PlayerbotAI* ai) { return new FocusHealTargetsStrategy(ai); };
            creators["focus rti targets"] = [](PlayerbotAI* ai) { return new FocusRtiTargetsStrategy(ai); };
            creators["heal interrupt"] = [](PlayerbotAI* ai) { return new HealInterruptStrategy(ai); };
            creators["preheal"] = [](PlayerbotAI* ai) { return new PreHealStrategy(ai); };
            creators["wbuff"] = [](PlayerbotAI* ai) { return new WorldBuffStrategy(ai); };
            creators["wbuff travel"] = [](PlayerbotAI* ai) { return new WorldBuffTravelStrategy(ai); };
            creators["silent"] = [](PlayerbotAI* ai) { return new SilentStrategy(ai); };
            creators["nowar"] = [](PlayerbotAI* ai) { return new NoWarStrategy(ai); };
            creators["glyph"] = [](PlayerbotAI* ai) { return new GlyphStrategy(ai); };
            creators["ai chat"] = [](PlayerbotAI* ai) { return new AIChatStrategy(ai); };

            // Dungeon Strategies
            creators["dungeon"] = [](PlayerbotAI* ai) { return new DungeonStrategy(ai); };
            creators["scarlet monastery"] = [](PlayerbotAI* ai) { return new ScarletMonasteryDungeonStrategy(ai); };
            creators["sm thalnos"] = [](PlayerbotAI* ai) { return new ThalnosFightStrategy(ai); };
            creators["sm loksey"] = [](PlayerbotAI* ai) { return new LokseyFightStrategy(ai); };
            creators["sm doan"] = [](PlayerbotAI* ai) { return new DoanFightStrategy(ai); };
            creators["sm herod"] = [](PlayerbotAI* ai) { return new HerodFightStrategy(ai); };
            creators["sm fairbanks"] = [](PlayerbotAI* ai) { return new FairbanksFightStrategy(ai); };
            creators["sm cathedral"] = [](PlayerbotAI* ai) { return new MograineWhitemaneFightStrategy(ai); };
            creators["shadowfang keep"] = [](PlayerbotAI* ai) { return new ShadowfangKeepDungeonStrategy(ai); };
            creators["blackfathom deeps"] = [](PlayerbotAI* ai) { return new BlackfathomDeepsDungeonStrategy(ai); };
            creators["gnomeregan"] = [](PlayerbotAI* ai) { return new GnomereganDungeonStrategy(ai); };
            creators["razorfen downs"] = [](PlayerbotAI* ai) { return new RazorfenDownsDungeonStrategy(ai); };
            creators["uldaman"] = [](PlayerbotAI* ai) { return new UldamanDungeonStrategy(ai); };
            creators["zulfarrak"] = [](PlayerbotAI* ai) { return new ZulFarrakDungeonStrategy(ai); };
            creators["maraudon"] = [](PlayerbotAI* ai) { return new MaraudonDungeonStrategy(ai); };
            creators["sunken temple"] = [](PlayerbotAI* ai) { return new SunkenTempleDungeonStrategy(ai); };
            creators["sfk arugal"] = [](PlayerbotAI* ai) { return new SfkArugalFightStrategy(ai); };
            creators["sfk nandos"] = [](PlayerbotAI* ai) { return new SfkNandosFightStrategy(ai); };
            creators["sfk odo"] = [](PlayerbotAI* ai) { return new SfkOdoFightStrategy(ai); };
            creators["bfd kelris"] = [](PlayerbotAI* ai) { return new BfdKelrisFightStrategy(ai); };
            creators["bfd akumai"] = [](PlayerbotAI* ai) { return new BfdAkumaiFightStrategy(ai); };
            creators["gnomer electrocutioner"] = [](PlayerbotAI* ai) { return new GnomerElectrocutionerFightStrategy(ai); };
            creators["gnomer pummeler"] = [](PlayerbotAI* ai) { return new GnomerPummelerFightStrategy(ai); };
            creators["gnomer thermaplugg"] = [](PlayerbotAI* ai) { return new GnomerThermapluggFightStrategy(ai); };
            creators["rfd amnennar"] = [](PlayerbotAI* ai) { return new RfdAmnennarFightStrategy(ai); };
            creators["rfd plaguemaw"] = [](PlayerbotAI* ai) { return new RfdPlaguemawFightStrategy(ai); };
            creators["rfd mordresh"] = [](PlayerbotAI* ai) { return new RfdMordreshFightStrategy(ai); };
            creators["uld archaedas"] = [](PlayerbotAI* ai) { return new UldArchaedasFightStrategy(ai); };
            creators["uld ironaya"] = [](PlayerbotAI* ai) { return new UldIronayaFightStrategy(ai); };
            creators["uld stone keeper"] = [](PlayerbotAI* ai) { return new UldStoneKeeperFightStrategy(ai); };
            creators["zf zumrah"] = [](PlayerbotAI* ai) { return new ZfZumrahFightStrategy(ai); };
            creators["zf gahzrilla"] = [](PlayerbotAI* ai) { return new ZfGahzrillaFightStrategy(ai); };
            creators["zf antusul"] = [](PlayerbotAI* ai) { return new ZfAntusulFightStrategy(ai); };
            creators["zf ukorz"] = [](PlayerbotAI* ai) { return new ZfUkorzFightStrategy(ai); };
            creators["mara princess"] = [](PlayerbotAI* ai) { return new MaraPrincessFightStrategy(ai); };
            creators["mara noxxion"] = [](PlayerbotAI* ai) { return new MaraNoxxionFightStrategy(ai); };
            creators["mara celebras"] = [](PlayerbotAI* ai) { return new MaraCelebrasFightStrategy(ai); };
            creators["mara gizlock"] = [](PlayerbotAI* ai) { return new MaraGizlockFightStrategy(ai); };
            creators["mara landslide"] = [](PlayerbotAI* ai) { return new MaraLandslideFightStrategy(ai); };
            creators["st eranikus"] = [](PlayerbotAI* ai) { return new StEranikusFightStrategy(ai); };
            creators["st jammalan"] = [](PlayerbotAI* ai) { return new StJammalanFightStrategy(ai); };
            creators["st drakes"] = [](PlayerbotAI* ai) { return new StDrakesFightStrategy(ai); };

            // Classic High-Tier Endgame Dungeon Strategies (5 dungeons, 45 boss strategies)
            creators["blackrock depths"] = [](PlayerbotAI* ai) { return new BlackrockDepthsDungeonStrategy(ai); };
            creators["blackrock spire"] = [](PlayerbotAI* ai) { return new BlackrockSpireDungeonStrategy(ai); };
            creators["dire maul"] = [](PlayerbotAI* ai) { return new DireMaulDungeonStrategy(ai); };
            creators["scholomance"] = [](PlayerbotAI* ai) { return new ScholomanceDungeonStrategy(ai); };
            creators["stratholme"] = [](PlayerbotAI* ai) { return new StratholmeDungeonStrategy(ai); };

            creators["brd emperor"] = [](PlayerbotAI* ai) { return new BrdEmperorFightStrategy(ai); };
            creators["brd flamelash"] = [](PlayerbotAI* ai) { return new BrdFlamelashFightStrategy(ai); };
            creators["brd angerforge"] = [](PlayerbotAI* ai) { return new BrdAngerforgeFightStrategy(ai); };
            creators["brd baelgar"] = [](PlayerbotAI* ai) { return new BrdBaelgarFightStrategy(ai); };
            creators["brd loregrain"] = [](PlayerbotAI* ai) { return new BrdLoregrainFightStrategy(ai); };
            creators["brd gerstahn"] = [](PlayerbotAI* ai) { return new BrdGerstahnFightStrategy(ai); };
            creators["brd incendius"] = [](PlayerbotAI* ai) { return new BrdIncendiusFightStrategy(ai); };
            creators["brd darkvire magmus"] = [](PlayerbotAI* ai) { return new BrdDarkvireMagmusFightStrategy(ai); };

            creators["brs drakkisath"] = [](PlayerbotAI* ai) { return new BrsDrakkisathFightStrategy(ai); };
            creators["brs rend gyth"] = [](PlayerbotAI* ai) { return new BrsRendGythFightStrategy(ai); };
            creators["brs beast"] = [](PlayerbotAI* ai) { return new BrsBeastFightStrategy(ai); };
            creators["brs emberseer"] = [](PlayerbotAI* ai) { return new BrsEmberseerFightStrategy(ai); };
            creators["brs wyrmthalak"] = [](PlayerbotAI* ai) { return new BrsWyrmthalakFightStrategy(ai); };
            creators["brs smolderweb"] = [](PlayerbotAI* ai) { return new BrsSmolderwebFightStrategy(ai); };
            creators["brs voshgajin"] = [](PlayerbotAI* ai) { return new BrsVoshgajinFightStrategy(ai); };
            creators["brs voone"] = [](PlayerbotAI* ai) { return new BrsVooneFightStrategy(ai); };
            creators["brs omokk"] = [](PlayerbotAI* ai) { return new BrsOmokkFightStrategy(ai); };

            creators["dm alzzin"] = [](PlayerbotAI* ai) { return new DmAlzzinFightStrategy(ai); };
            creators["dm hydrospawn"] = [](PlayerbotAI* ai) { return new DmHydrospawnFightStrategy(ai); };
            creators["dm zevrim"] = [](PlayerbotAI* ai) { return new DmZevrimFightStrategy(ai); };
            creators["dm lethtendris"] = [](PlayerbotAI* ai) { return new DmLethtendrisFightStrategy(ai); };
            creators["dm tendris"] = [](PlayerbotAI* ai) { return new DmTendrisFightStrategy(ai); };
            creators["dm immolthar"] = [](PlayerbotAI* ai) { return new DmImmoltharFightStrategy(ai); };
            creators["dm tortheldrin"] = [](PlayerbotAI* ai) { return new DmTortheldrinFightStrategy(ai); };
            creators["dm kalendris"] = [](PlayerbotAI* ai) { return new DmKalendrisFightStrategy(ai); };
            creators["dm gordok"] = [](PlayerbotAI* ai) { return new DmGordokFightStrategy(ai); };
            creators["dm kromcrush"] = [](PlayerbotAI* ai) { return new DmKromcrushFightStrategy(ai); };
            creators["dm guards"] = [](PlayerbotAI* ai) { return new DmGuardsFightStrategy(ai); };

            creators["scholo jandice"] = [](PlayerbotAI* ai) { return new ScholoJandiceFightStrategy(ai); };
            creators["scholo ras"] = [](PlayerbotAI* ai) { return new ScholoRasFightStrategy(ai); };
            creators["scholo rattlegore"] = [](PlayerbotAI* ai) { return new ScholoRattlegoreFightStrategy(ai); };
            creators["scholo kirtonos"] = [](PlayerbotAI* ai) { return new ScholoKirtonosFightStrategy(ai); };
            creators["scholo vectus marduk"] = [](PlayerbotAI* ai) { return new ScholoVectusMardukFightStrategy(ai); };
            creators["scholo minibosses"] = [](PlayerbotAI* ai) { return new ScholoMinibossesFightStrategy(ai); };
            creators["scholo gandling"] = [](PlayerbotAI* ai) { return new ScholoGandlingFightStrategy(ai); };

            creators["strat anastari"] = [](PlayerbotAI* ai) { return new StratAnastariFightStrategy(ai); };
            creators["strat balnazzar"] = [](PlayerbotAI* ai) { return new StratBalnazzarFightStrategy(ai); };
            creators["strat willey"] = [](PlayerbotAI* ai) { return new StratWilleyFightStrategy(ai); };
            creators["strat ramstein"] = [](PlayerbotAI* ai) { return new StratRamsteinFightStrategy(ai); };
            creators["strat rivendare"] = [](PlayerbotAI* ai) { return new StratRivendareFightStrategy(ai); };
            creators["strat maleki"] = [](PlayerbotAI* ai) { return new StratMalekiFightStrategy(ai); };
            creators["strat nerubenkan"] = [](PlayerbotAI* ai) { return new StratNerubenkanFightStrategy(ai); };
            creators["strat barthilas"] = [](PlayerbotAI* ai) { return new StratBarthilasFightStrategy(ai); };
            creators["strat galford"] = [](PlayerbotAI* ai) { return new StratGalfordFightStrategy(ai); };
            creators["strat forresten timmy"] = [](PlayerbotAI* ai) { return new StratForrestenTimmyFightStrategy(ai); };
            creators["world boss"] = [](PlayerbotAI* ai) { return new WorldBossStrategy(ai); };
            creators["onyxias lair"] = [](PlayerbotAI* ai) { return new OnyxiasLairDungeonStrategy(ai); };
            creators["molten core"] = [](PlayerbotAI* ai) { return new MoltenCoreDungeonStrategy(ai); };
            creators["blackwing lair"] = [](PlayerbotAI* ai) { return new BlackwingLairDungeonStrategy(ai); };
            creators["zulgurub"] = [](PlayerbotAI* ai) { return new ZulGurubDungeonStrategy(ai); };
            creators["ruins of ahnqiraj"] = [](PlayerbotAI* ai) { return new RuinsOfAhnqirajDungeonStrategy(ai); };
            creators["temple of ahnqiraj"] = [](PlayerbotAI* ai) { return new TempleOfAhnqirajDungeonStrategy(ai); };
            creators["karazhan"] = [](PlayerbotAI* ai) { return new KarazhanDungeonStrategy(ai); };
            creators["naxxramas"] = [](PlayerbotAI* ai) { return new NaxxramasDungeonStrategy(ai); };
            creators["mechanar"] = [](PlayerbotAI* ai) { return new MechanarDungeonStrategy(ai); };

            // Dungeon Boss Strategies
            creators["onyxia"] = [](PlayerbotAI* ai) { return new OnyxiaFightStrategy(ai); };
            creators["lucifron"] = [](PlayerbotAI* ai) { return new LucifronFightStrategy(ai); };
            creators["magmadar"] = [](PlayerbotAI* ai) { return new MagmadarFightStrategy(ai); };
            creators["gehennas"] = [](PlayerbotAI* ai) { return new GehennasFightStrategy(ai); };
            creators["garr"] = [](PlayerbotAI* ai) { return new GarrFightStrategy(ai); };
            creators["shazzrah"] = [](PlayerbotAI* ai) { return new ShazzrahFightStrategy(ai); };
            creators["geddon"] = [](PlayerbotAI* ai) { return new GeddonFightStrategy(ai); };
            creators["sulfuron"] = [](PlayerbotAI* ai) { return new SulfuronFightStrategy(ai); };
            creators["golemagg"] = [](PlayerbotAI* ai) { return new GolemaggFightStrategy(ai); };
            creators["majordomo"] = [](PlayerbotAI* ai) { return new MajordomoFightStrategy(ai); };
            creators["ragnaros"] = [](PlayerbotAI* ai) { return new RagnarosFightStrategy(ai); };

            // Classic Low-Tier 5-Man Dungeon Strategies (5 dungeons, 17 boss strategies)
            creators["ragefire chasm"] = [](PlayerbotAI* ai) { return new RagefireChasmDungeonStrategy(ai); };
            creators["deadmines"] = [](PlayerbotAI* ai) { return new DeadminesDungeonStrategy(ai); };
            creators["wailing caverns"] = [](PlayerbotAI* ai) { return new WailingCavernsDungeonStrategy(ai); };
            creators["stockade"] = [](PlayerbotAI* ai) { return new StockadeDungeonStrategy(ai); };
            creators["razorfen kraul"] = [](PlayerbotAI* ai) { return new RazorfenKraulDungeonStrategy(ai); };

            creators["rfc taragaman"] = [](PlayerbotAI* ai) { return new RfcTaragamanOggleflintFightStrategy(ai); };
            creators["rfc jergosh"] = [](PlayerbotAI* ai) { return new RfcJergoshBazzalanFightStrategy(ai); };

            creators["deadm rhahkzor"] = [](PlayerbotAI* ai) { return new DeadmRhahkzorGilnidFightStrategy(ai); };
            creators["deadm sneed"] = [](PlayerbotAI* ai) { return new DeadmSneedFightStrategy(ai); };
            creators["deadm smite"] = [](PlayerbotAI* ai) { return new DeadmSmiteFightStrategy(ai); };
            creators["deadm greenskin"] = [](PlayerbotAI* ai) { return new DeadmGreenskinCookieFightStrategy(ai); };
            creators["deadm vancleef"] = [](PlayerbotAI* ai) { return new DeadmVanCleefFightStrategy(ai); };

            creators["wc fanglords"] = [](PlayerbotAI* ai) { return new WcFanglordsFightStrategy(ai); };
            creators["wc verdan"] = [](PlayerbotAI* ai) { return new WcVerdanSkumKreshFightStrategy(ai); };
            creators["wc mutanus"] = [](PlayerbotAI* ai) { return new WcMutanusFightStrategy(ai); };

            creators["stock targorr"] = [](PlayerbotAI* ai) { return new StockTargorrKamBruegalFightStrategy(ai); };
            creators["stock hamhock"] = [](PlayerbotAI* ai) { return new StockHamhockFightStrategy(ai); };
            creators["stock bazil"] = [](PlayerbotAI* ai) { return new StockBazilDextrenFightStrategy(ai); };

            creators["rfk halmgar"] = [](PlayerbotAI* ai) { return new RfkRoogugHalmgarFightStrategy(ai); };
            creators["rfk jargba"] = [](PlayerbotAI* ai) { return new RfkAggemJargbaFightStrategy(ai); };
            creators["rfk ramtusk"] = [](PlayerbotAI* ai) { return new RfkRamtuskAgathelosHunterFightStrategy(ai); };
            creators["rfk charlga"] = [](PlayerbotAI* ai) { return new RfkCharlgaFightStrategy(ai); };
            creators["suppression room"] = [](PlayerbotAI* ai) { return new SuppressionRoomStrategy(ai); };
            creators["razorgore"] = [](PlayerbotAI* ai) { return new RazorgoreFightStrategy(ai); };
            creators["vaelastrasz"] = [](PlayerbotAI* ai) { return new VaelastraszFightStrategy(ai); };
            creators["broodlord"] = [](PlayerbotAI* ai) { return new BroodlordFightStrategy(ai); };
            creators["firemaw"] = [](PlayerbotAI* ai) { return new FiremawFightStrategy(ai); };
            creators["ebonroc"] = [](PlayerbotAI* ai) { return new EbonrocFightStrategy(ai); };
            creators["flamegor"] = [](PlayerbotAI* ai) { return new FlamegorFightStrategy(ai); };
            creators["chromaggus"] = [](PlayerbotAI* ai) { return new ChromaggusFightStrategy(ai); };
            creators["nefarian"] = [](PlayerbotAI* ai) { return new NefarianFightStrategy(ai); };
            creators["jeklik"] = [](PlayerbotAI* ai) { return new JeklikFightStrategy(ai); };
            creators["venoxis"] = [](PlayerbotAI* ai) { return new VenoxisFightStrategy(ai); };
            creators["marli"] = [](PlayerbotAI* ai) { return new MarliFightStrategy(ai); };
            creators["mandokir"] = [](PlayerbotAI* ai) { return new MandokirFightStrategy(ai); };
            creators["thekal"] = [](PlayerbotAI* ai) { return new ThekalFightStrategy(ai); };
            creators["arlokk"] = [](PlayerbotAI* ai) { return new ArlokkFightStrategy(ai); };
            creators["jindo"] = [](PlayerbotAI* ai) { return new JindoFightStrategy(ai); };
            creators["hakkar"] = [](PlayerbotAI* ai) { return new HakkarFightStrategy(ai); };
            creators["edge of madness"] = [](PlayerbotAI* ai) { return new EdgeOfMadnessFightStrategy(ai); };
            creators["gahzranka"] = [](PlayerbotAI* ai) { return new GahzrankaFightStrategy(ai); };
            creators["kurinnaxx"] = [](PlayerbotAI* ai) { return new KurinnaxxFightStrategy(ai); };
            creators["rajaxx"] = [](PlayerbotAI* ai) { return new RajaxxFightStrategy(ai); };
            creators["moam"] = [](PlayerbotAI* ai) { return new MoamFightStrategy(ai); };
            creators["buru"] = [](PlayerbotAI* ai) { return new BuruFightStrategy(ai); };
            creators["ayamiss"] = [](PlayerbotAI* ai) { return new AyamissFightStrategy(ai); };
            creators["ossirian"] = [](PlayerbotAI* ai) { return new OssirianFightStrategy(ai); };
            creators["skeram"] = [](PlayerbotAI* ai) { return new SkeramFightStrategy(ai); };
            creators["bug trio"] = [](PlayerbotAI* ai) { return new BugTrioFightStrategy(ai); };
            creators["sartura"] = [](PlayerbotAI* ai) { return new SarturaFightStrategy(ai); };
            creators["fankriss"] = [](PlayerbotAI* ai) { return new FankrissFightStrategy(ai); };
            creators["viscidus"] = [](PlayerbotAI* ai) { return new ViscidusFightStrategy(ai); };
            creators["huhuran"] = [](PlayerbotAI* ai) { return new HuhuranFightStrategy(ai); };
            creators["twin emperors"] = [](PlayerbotAI* ai) { return new TwinEmperorsFightStrategy(ai); };
            creators["ouro"] = [](PlayerbotAI* ai) { return new OuroFightStrategy(ai); };
            creators["cthun"] = [](PlayerbotAI* ai) { return new CthunFightStrategy(ai); };
            creators["netherspite"] = [](PlayerbotAI* ai) { return new NetherspiteFightStrategy(ai); };
            creators["shade of aran"] = [](PlayerbotAI* ai) { return new ShadeOfAranFightStrategy(ai); };
            creators["big bad wolf"] = [](PlayerbotAI* ai) { return new BigBadWolfFightStrategy(ai); };
            creators["prince malchezaar"] = [](PlayerbotAI* ai) { return new PrinceMalchezaarFightStrategy(ai); };
            creators["anubrekhan"] = [](PlayerbotAI* ai) { return new AnubRekhanFightStrategy(ai); };
            creators["faerlina"] = [](PlayerbotAI* ai) { return new FaerlinaFightStrategy(ai); };
            creators["maexxna"] = [](PlayerbotAI* ai) { return new MaexxnaFightStrategy(ai); };
            creators["noth"] = [](PlayerbotAI* ai) { return new NothFightStrategy(ai); };
            creators["heigan"] = [](PlayerbotAI* ai) { return new HeiganFightStrategy(ai); };
            creators["loatheb"] = [](PlayerbotAI* ai) { return new LoathebFightStrategy(ai); };
            creators["razuvious"] = [](PlayerbotAI* ai) { return new RazuviousFightStrategy(ai); };
            creators["gothik"] = [](PlayerbotAI* ai) { return new GothikFightStrategy(ai); };
            creators["four horseman"] = [](PlayerbotAI* ai) { return new FourHorsemanFightStrategy(ai); };
            creators["patchwerk"] = [](PlayerbotAI* ai) { return new PatchwerkFightStrategy(ai); };
            creators["grobbulus"] = [](PlayerbotAI* ai) { return new GrobbulusFightStrategy(ai); };
            creators["gluth"] = [](PlayerbotAI* ai) { return new GluthFightStrategy(ai); };
            creators["thaddius"] = [](PlayerbotAI* ai) { return new ThaddiusFightStrategy(ai); };
            creators["sapphiron"] = [](PlayerbotAI* ai) { return new SapphironFightStrategy(ai); };
            creators["kelthuzad"] = [](PlayerbotAI* ai) { return new KelThuzadFightStrategy(ai); };
            creators["nethermancer sepethrea"] = [](PlayerbotAI* ai) { return new NethermancerSepethreaFightStrategy(ai); };

#ifdef GenerateBotTests
            creators["test"] = [](PlayerbotAI* ai) { return new TestStrategy(ai); };
#endif
        }
    };

    class MovementStrategyContext : public NamedObjectContext<Strategy>
    {
    public:
        MovementStrategyContext() : NamedObjectContext<Strategy>(false, true)
        {
            creators["follow"] = [](PlayerbotAI* ai) { return new FollowMasterStrategy(ai); };
            creators["stay"] = [](PlayerbotAI* ai) { return new StayStrategy(ai); };
            creators["runaway"] = [](PlayerbotAI* ai) { return new RunawayStrategy(ai); };
            creators["flee from adds"] = [](PlayerbotAI* ai) { return new FleeFromAddsStrategy(ai); };
            creators["guard"] = [](PlayerbotAI* ai) { return new GuardStrategy(ai); };
            creators["free"] = [](PlayerbotAI* ai) { return new FreeStrategy(ai); };
            creators["wander"] = [](PlayerbotAI* ai) { return new WanderStrategy(ai); };
        }
    };

    class AssistStrategyContext : public NamedObjectContext<Strategy>
    {
    public:
        AssistStrategyContext() : NamedObjectContext<Strategy>(false, true)
        {
            creators["dps assist"] = [](PlayerbotAI* ai) { return new DpsAssistStrategy(ai); };
            creators["dps aoe"] = [](PlayerbotAI* ai) { return new DpsAoeStrategy(ai); };
            creators["tank assist"] = [](PlayerbotAI* ai) { return new TankAssistStrategy(ai); };
        }
    };

    class QuestStrategyContext : public NamedObjectContext<Strategy>
    {
    public:
        QuestStrategyContext() : NamedObjectContext<Strategy>(false, true)
        {
            creators["quest"] = [](PlayerbotAI* ai) { return new DefaultQuestStrategy(ai); };
            creators["accept all quests"] = [](PlayerbotAI* ai) { return new AcceptAllQuestsStrategy(ai); };
        }
    };

    class FishStrategyContext : public NamedObjectContext<Strategy>
    {
    public:
        FishStrategyContext() : NamedObjectContext<Strategy>(false, true)
        {
            creators["fish"] = [](PlayerbotAI* ai) { return new FishStrategy(ai); };
            creators["tfish"] = [](PlayerbotAI* ai) { return new TFishStrategy(ai); };
        }   
    };
};

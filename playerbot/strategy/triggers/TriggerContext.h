#pragma once

#include "HealthTriggers.h"
#include "GenericTriggers.h"
#include "LootTriggers.h"
#include "GenericTriggers.h"
#include "LfgTriggers.h"
#include "PvpTriggers.h"
#include "RpgTriggers.h"
#include "TravelTriggers.h"
#include "RtiTriggers.h"
#include "CureTriggers.h"
#include "GuildTriggers.h"
#include "StuckTriggers.h"
#include "BotStateTriggers.h"
#include "PullTriggers.h"
#include "WorldBossTriggers.h"
#include "ScarletMonasteryDungeonTriggers.h"
#include "ClassicLowDungeonTriggers.h"
#include "ClassicMidDungeonTriggers.h"
#include "ClassicHighDungeonTriggers.h"
#include "OnyxiasLairDungeonTriggers.h"
#include "MoltenCoreDungeonTriggers.h"
#include "BlackwingLairDungeonTriggers.h"
#include "ZulGurubDungeonTriggers.h"
#include "RuinsOfAhnqirajDungeonTriggers.h"
#include "TempleOfAhnqirajDungeonTriggers.h"
#include "KarazhanDungeonTriggers.h"
#include "NaxxramasDungeonTriggers.h"
#include "MechanarDungeonTriggers.h"
#include "GlyphTriggers.h"
#include "WorldBuffTravelTriggers.h"
#include "NewPetTrigger.h"
#include "playerbot/strategy/generic/DungeonStrategy.h"

#ifdef GenerateBotTests
#include "../tests/TestTriggers.h"
#endif

namespace ai
{
    class TriggerContext : public NamedObjectFactory<Trigger>
    {
    public:
        TriggerContext()
        {
            creators["return"] = [](PlayerbotAI* ai) { return new ReturnTrigger(ai); };
            creators["sit"] = [](PlayerbotAI* ai) { return new SitTrigger(ai); };
            creators["return to stay position"] = [](PlayerbotAI* ai) { return new ReturnToStayPositionTrigger(ai); };
            creators["return to pull position"] = [](PlayerbotAI* ai) { return new ReturnToPullPositionTrigger(ai); };
            creators["collision"] = [](PlayerbotAI* ai) { return new CollisionTrigger(ai); };

            creators["timer"] = [](PlayerbotAI* ai) { return new TimerTrigger(ai); };
            creators["random"] = [](PlayerbotAI* ai) { return new RandomTrigger(ai, "random", 20); };
            creators["seldom"] = [](PlayerbotAI* ai) { return new RandomTrigger(ai, "seldom", 300); };
            creators["often"] = [](PlayerbotAI* ai) { return new RandomTrigger(ai, "often", 5); };
            creators["very often"] = [](PlayerbotAI* ai) { return new TimeTrigger(ai, "very often", 5); };

            creators["target critical health"] = [](PlayerbotAI* ai) { return new TargetCriticalHealthTrigger(ai); };

            creators["critical health"] = [](PlayerbotAI* ai) { return new CriticalHealthTrigger(ai); };
            creators["low health"] = [](PlayerbotAI* ai) { return new LowHealthTrigger(ai); };
            creators["medium health"] = [](PlayerbotAI* ai) { return new MediumHealthTrigger(ai); };
            creators["almost full health"] = [](PlayerbotAI* ai) { return new AlmostFullHealthTrigger(ai); };

            creators["no mana"] = [](PlayerbotAI* ai) { return new NoManaTrigger(ai); };
            creators["low mana"] = [](PlayerbotAI* ai) { return new LowManaTrigger(ai); };
            creators["medium mana"] = [](PlayerbotAI* ai) { return new MediumManaTrigger(ai); };
            creators["high mana"] = [](PlayerbotAI* ai) { return new HighManaTrigger(ai); };
            creators["almost full mana"] = [](PlayerbotAI* ai) { return new AlmostFullManaTrigger(ai); };

            creators["party member critical health"] = [](PlayerbotAI* ai) { return new PartyMemberCriticalHealthTrigger(ai); };
            creators["party member low health"] = [](PlayerbotAI* ai) { return new PartyMemberLowHealthTrigger(ai); };
            creators["party member medium health"] = [](PlayerbotAI* ai) { return new PartyMemberMediumHealthTrigger(ai); };
            creators["party member almost full health"] = [](PlayerbotAI* ai) { return new PartyMemberAlmostFullHealthTrigger(ai); };

            creators["protect party member"] = [](PlayerbotAI* ai) { return new ProtectPartyMemberTrigger(ai); };

            creators["light rage available"] = [](PlayerbotAI* ai) { return new LightRageAvailableTrigger(ai); };
            creators["medium rage available"] = [](PlayerbotAI* ai) { return new MediumRageAvailableTrigger(ai); };
            creators["high rage available"] = [](PlayerbotAI* ai) { return new HighRageAvailableTrigger(ai); };

            creators["no energy available"] = [](PlayerbotAI* ai) { return new NoEnergyAvailableTrigger(ai); };
            creators["light energy available"] = [](PlayerbotAI* ai) { return new LightEnergyAvailableTrigger(ai); };
            creators["medium energy available"] = [](PlayerbotAI* ai) { return new MediumEnergyAvailableTrigger(ai); };
            creators["high energy available"] = [](PlayerbotAI* ai) { return new HighEnergyAvailableTrigger(ai); };

            creators["loot available"] = [](PlayerbotAI* ai) { return new LootAvailableTrigger(ai); };
            creators["no attackers"] = [](PlayerbotAI* ai) { return new NoAttackersTrigger(ai); };
            creators["no target"] = [](PlayerbotAI* ai) { return new NoTargetTrigger(ai); };
            creators["target in sight"] = [](PlayerbotAI* ai) { return new TargetInSightTrigger(ai); };
            creators["not dps target active"] = [](PlayerbotAI* ai) { return new NotDpsTargetActiveTrigger(ai); };
            creators["not dps aoe target active"] = [](PlayerbotAI* ai) { return new NotDpsAoeTargetActiveTrigger(ai); };
            creators["has nearest adds"] = [](PlayerbotAI* ai) { return new HasNearestAddsTrigger(ai); };
            creators["enemy player near"] = [](PlayerbotAI* ai) { return new EnemyPlayerNear(ai); };

            creators["combat start"] = [](PlayerbotAI* ai) { return new CombatStartTrigger(ai); };
            creators["combat end"] = [](PlayerbotAI* ai) { return new CombatEndTrigger(ai); };
            creators["death"] = [](PlayerbotAI* ai) { return new DeathTrigger(ai); };
            creators["resurrect"] = [](PlayerbotAI* ai) { return new ResurrectTrigger(ai); };

            creators["pull start"] = [](PlayerbotAI* ai) { return new PullStartTrigger(ai); };
            creators["pull end"] = [](PlayerbotAI* ai) { return new PullEndTrigger(ai); };
            creators["dps assist"] = [](PlayerbotAI* ai) { return new DpsAssistTrigger(ai); };
            creators["tank assist"] = [](PlayerbotAI* ai) { return new TankAssistTrigger(ai); };
            creators["lose aggro"] = [](PlayerbotAI* ai) { return new LoseAggroTrigger(ai); };
            creators["has aggro"] = [](PlayerbotAI* ai) { return new HasAggroTrigger(ai); };

            creators["ranged light aoe"] = [](PlayerbotAI* ai) { return new RangedLightAoeTrigger(ai); };
            creators["ranged medium aoe"] = [](PlayerbotAI* ai) { return new RangedMediumAoeTrigger(ai); };
            creators["ranged high aoe"] = [](PlayerbotAI* ai) { return new RangedHighAoeTrigger(ai); };
            creators["ranged very high aoe"] = [](PlayerbotAI* ai) { return new RangedVeryHighAoeTrigger(ai); };
            creators["melee light aoe"] = [](PlayerbotAI* ai) { return new MeleeLightAoeTrigger(ai); };
            creators["melee medium aoe"] = [](PlayerbotAI* ai) { return new MeleeMediumAoeTrigger(ai); };
            creators["melee high aoe"] = [](PlayerbotAI* ai) { return new MeleeHighAoeTrigger(ai); };
            creators["melee very high aoe"] = [](PlayerbotAI* ai) { return new MeleeVeryHighAoeTrigger(ai); };
            // Tank AI refinement: shared tank AoE gates (excess-rage AoE dumps / AoE taunts only on real peels)
            creators["melee light aoe and medium rage"] = [](PlayerbotAI* ai) { return new TwoTriggers(ai, "melee light aoe", "medium rage available"); };
            creators["melee medium aoe and lose aggro"] = [](PlayerbotAI* ai) { return new TwoTriggers(ai, "melee medium aoe", "lose aggro"); };

            creators["has area debuff"] = [](PlayerbotAI* ai) { return new HasAreaDebuffTrigger(ai); };
            creators["has aura"] = [](PlayerbotAI* ai) { return new HasAuraTrigger(ai); };

            creators["potion cooldown"] = [](PlayerbotAI* ai) { return new PotionCooldownTrigger(ai); };

            creators["enemy out of melee"] = [](PlayerbotAI* ai) { return new EnemyOutOfMeleeTrigger(ai); };
            creators["enemy out of spell"] = [](PlayerbotAI* ai) { return new EnemyOutOfSpellRangeTrigger(ai); };
            creators["enemy too close for spell"] = [](PlayerbotAI* ai) { return new EnemyTooCloseForSpellTrigger(ai); };
            creators["enemy too close for shoot"] = [](PlayerbotAI* ai) { return new EnemyTooCloseForShootTrigger(ai); };
            creators["enemy too close for melee"] = [](PlayerbotAI* ai) { return new EnemyTooCloseForMeleeTrigger(ai); };
            creators["enemy is close"] = [](PlayerbotAI* ai) { return new EnemyIsCloseTrigger(ai); };
            creators["party member to heal out of spell range"] = [](PlayerbotAI* ai) { return new PartyMemberToHealOutOfSpellRangeTrigger(ai); };
            creators["enemy fifteen yards"] = [](PlayerbotAI* ai) { return new EnemyInRangeTrigger(ai, "enemy fifteen yards", 15.0f); };
            creators["enemy ten yards"] = [](PlayerbotAI* ai) { return new EnemyInRangeTrigger(ai, "enemy ten yards", 10.0f); };
            creators["enemy five yards"] = [](PlayerbotAI* ai) { return new EnemyInRangeTrigger(ai, "enemy five yards", 5.0f); };
            creators["wait for attack safe distance"] = [](PlayerbotAI* ai) { return new WaitForAttackSafeDistanceTrigger(ai); };
            creators["enemy player ten yards"] = [](PlayerbotAI* ai) { return new EnemyInRangeTrigger(ai, "enemy player ten yards", 10.0f, true); };
            creators["combo points available"] = [](PlayerbotAI* ai) { return new ComboPointsAvailableTrigger(ai); };
            creators["multiple attackers"] = [](PlayerbotAI* ai) { return new MultipleAttackersTrigger(ai); };
            creators["high threat"] = [](PlayerbotAI* ai) { return new HighThreatTrigger(ai); };
            creators["medium threat"] = [](PlayerbotAI* ai) { return new MediumThreatTrigger(ai); };
            creators["some threat"] = [](PlayerbotAI* ai) { return new SomeThreatTrigger(ai); };
            creators["no threat"] = [](PlayerbotAI* ai) { return new NoThreatTrigger(ai); };
            creators["dead"] = [](PlayerbotAI* ai) { return new DeadTrigger(ai); };
            creators["corpse near"] = [](PlayerbotAI* ai) { return new CorpseNearTrigger(ai); };
            creators["party member dead"] = [](PlayerbotAI* ai) { return new PartyMemberDeadTrigger(ai); };
            creators["no pet"] = [](PlayerbotAI* ai) { return new NoPetTrigger(ai); };
            creators["new pet"] = [](PlayerbotAI* ai) { return new NewPetTrigger(ai); };
            creators["has attackers"] = [](PlayerbotAI* ai) { return new HasAttackersTrigger(ai); };
            creators["no possible targets"] = [](PlayerbotAI* ai) { return new NoPossibleTargetsTrigger(ai); };
            creators["possible adds"] = [](PlayerbotAI* ai) { return new PossibleAddsTrigger(ai); };
            creators["panic"] = [](PlayerbotAI* ai) { return new PanicTrigger(ai); };
            creators["outnumbered"] = [](PlayerbotAI* ai) { return new OutNumberedTrigger(ai); };
            creators["behind target"] = [](PlayerbotAI* ai) { return new IsBehindTargetTrigger(ai); };
            creators["not behind target"] = [](PlayerbotAI* ai) { return new IsNotBehindTargetTrigger(ai); };
            creators["not facing target"] = [](PlayerbotAI* ai) { return new IsNotFacingTargetTrigger(ai); };
            creators["far from master"] = [](PlayerbotAI* ai) { return new FarFromMasterTrigger(ai); };
            creators["not near master"] = [](PlayerbotAI* ai) { return new NotNearMasterTrigger(ai); };
            creators["out of react range"] = [](PlayerbotAI* ai) { return new OutOfReactRangeTrigger(ai); };
            creators["out of free move range"] = [](PlayerbotAI* ai) { return new OutOfFreeMoveRangeTrigger(ai); };
            creators["update follow"] = [](PlayerbotAI* ai) { return new UpdateFollowTrigger(ai); };
            creators["stop follow"] = [](PlayerbotAI* ai) { return new StopFollowTrigger(ai); };

            // Register freefollow triggers
            creators["wander far"] = [](PlayerbotAI* ai) { return new WanderFarTrigger(ai); };
            creators["wander medium"] = [](PlayerbotAI* ai) { return new WanderMediumTrigger(ai); };
            creators["wander near"] = [](PlayerbotAI* ai) { return new WanderNearTrigger(ai); };

            creators["far from loot target"] = [](PlayerbotAI* ai) { return new FarFromCurrentLootTrigger(ai); };
            creators["can loot"] = [](PlayerbotAI* ai) { return new CanLootTrigger(ai); };
            creators["swimming"] = [](PlayerbotAI* ai) { return new IsSwimmingTrigger(ai); };
            creators["target changed"] = [](PlayerbotAI* ai) { return new TargetChangedTrigger(ai); };

            creators["critical aoe heal"] = [](PlayerbotAI* ai) { return new AoeHealTrigger(ai, "critical aoe heal", "critical", 2); };
            creators["low aoe heal"] = [](PlayerbotAI* ai) { return new AoeHealTrigger(ai, "low aoe heal", "low", 2); };
            creators["medium aoe heal"] = [](PlayerbotAI* ai) { return new AoeHealTrigger(ai, "medium aoe heal", "medium", 2); };
            creators["invalid target"] = [](PlayerbotAI* ai) { return new InvalidTargetTrigger(ai); };
            creators["lfg proposal active"] = [](PlayerbotAI* ai) { return new LfgProposalActiveTrigger(ai); };

            creators["unknown dungeon"] = [](PlayerbotAI* ai) { return new UnknownDungeonTrigger(ai); };

            creators["random bot update"] = [](PlayerbotAI* ai) { return new RandomBotUpdateTrigger(ai); };
            creators["no non bot players around"] = [](PlayerbotAI* ai) { return new NoNonBotPlayersAroundTrigger(ai); };
            creators["new player nearby"] = [](PlayerbotAI* ai) { return new NewPlayerNearbyTrigger(ai); };
            creators["no rpg target"] = [](PlayerbotAI* ai) { return new NoRpgTargetTrigger(ai); };
            creators["has rpg target"] = [](PlayerbotAI* ai) { return new HasRpgTargetTrigger(ai); };
            creators["far from rpg target"] = [](PlayerbotAI* ai) { return new FarFromRpgTargetTrigger(ai); };
            creators["near rpg target"] = [](PlayerbotAI* ai) { return new NearRpgTargetTrigger(ai); };
            creators["no rti target"] = [](PlayerbotAI* ai) { return new NoRtiTrigger(ai); };
            creators["no rti cc target"] = [](PlayerbotAI* ai) { return new NoRtiCCTrigger(ai); };

            creators["give food"] = [](PlayerbotAI* ai) { return new GiveFoodTrigger(ai); };
            creators["give water"] = [](PlayerbotAI* ai) { return new GiveWaterTrigger(ai); };

            creators["bg waiting"] = [](PlayerbotAI* ai) { return new BgWaitingTrigger(ai); };
            creators["bg active"] = [](PlayerbotAI* ai) { return new BgActiveTrigger(ai); };
            creators["bg ended"] = [](PlayerbotAI* ai) { return new BgEndedTrigger(ai); };
            creators["bg invite active"] = [](PlayerbotAI* ai) { return new BgInviteActiveTrigger(ai); };
            creators["av loot insignia"] = [](PlayerbotAI* ai) { return new AvLootInsigniaTrigger(ai); };
            creators["av loot mine"] = [](PlayerbotAI* ai) { return new AvLootMineCrateTrigger(ai); };
            creators["av turnin"] = [](PlayerbotAI* ai) { return new AvTurnInTrigger(ai); };
            creators["av recall trinket"] = [](PlayerbotAI* ai) { return new AvRecallTrinketTrigger(ai); };
            creators["av elemental ritual hold"] = [](PlayerbotAI* ai) { return new AvElementalRitualHoldTrigger(ai); };
            creators["av elemental ritual"] = [](PlayerbotAI* ai) { return new AvElementalRitualTrigger(ai); };
            creators["av elemental engage"] = [](PlayerbotAI* ai) { return new AvElementalEngageTrigger(ai); };
            creators["av beacon"] = [](PlayerbotAI* ai) { return new AvBeaconTrigger(ai); };
            creators["av wc rescue"] = [](PlayerbotAI* ai) { return new AvWcRescueTrigger(ai); };
            creators["av cavalry tame"] = [](PlayerbotAI* ai) { return new AvCavalryTameTrigger(ai); };
            creators["player has no flag"] = [](PlayerbotAI* ai) { return new PlayerHasNoFlag(ai); };
            creators["player has flag"] = [](PlayerbotAI* ai) { return new PlayerHasFlag(ai); };
            creators["team has flag"] = [](PlayerbotAI* ai) { return new TeamHasFlag(ai); };
            creators["enemy team has flag"] = [](PlayerbotAI* ai) { return new EnemyTeamHasFlag(ai); };
            creators["enemy flagcarrier near"] = [](PlayerbotAI* ai) { return new EnemyFlagCarrierNear(ai); };
            creators["in battleground"] = [](PlayerbotAI* ai) { return new PlayerIsInBattleground(ai); };
            creators["in battleground without flag"] = [](PlayerbotAI* ai) { return new PlayerIsInBattlegroundWithoutFlag(ai); };
            creators["wants in bg"] = [](PlayerbotAI* ai) { return new PlayerWantsInBattlegroundTrigger(ai); };
            creators["use trinket"] = [](PlayerbotAI* ai) { return new UseTrinketTrigger(ai); };
            creators["pvp insignia"] = [](PlayerbotAI* ai) { return new PvpInsigniaTrigger(ai); };
            creators["has blessing of salvation"] = [](PlayerbotAI* ai) { return new HasBlessingOfSalvationTrigger(ai); };
            creators["has greater blessing of salvation"] = [](PlayerbotAI* ai) { return new HasGreaterBlessingOfSalvationTrigger(ai); };
            creators["target of attacker"] = [](PlayerbotAI* ai) { return new TargetOfAttacker(ai); };
            creators["target of attacker close"] = [](PlayerbotAI* ai) { return new TargetOfAttackerClose(ai); };
            creators["target of fear cast"] = [](PlayerbotAI* ai) { return new TargetOfFearCastTrigger(ai); };
            creators["heal target full health"] = [](PlayerbotAI* ai) { return new HealTargetFullHealthTrigger(ai); };
            creators["dispel enrage"] = [](PlayerbotAI* ai) { return new DispelEnrageOnTargetTrigger(ai); };
            creators["has poison debuff"] = [](PlayerbotAI* ai) { return new HasPoisonDebuffTrigger(ai); };
            creators["at war"] = [](PlayerbotAI* ai) { return new AtWarTrigger(ai); };

            creators["mounted"] = [](PlayerbotAI* ai) { return new IsMountedTrigger(ai); };
            creators["rooted"] = [](PlayerbotAI* ai) { return new RootedTrigger(ai); };
            creators["party member rooted"] = [](PlayerbotAI* ai) { return new PartyMemberRootedTrigger(ai); };
            creators["feared"] = [](PlayerbotAI* ai) { return new FearedTrigger(ai); };
            creators["charmed"] = [](PlayerbotAI* ai) { return new CharmedTrigger(ai); };
            creators["stunned"] = [](PlayerbotAI* ai) { return new StunnedTrigger(ai); };

            // move to/enter dark portal if near
            creators["near dark portal"] = [](PlayerbotAI* ai) { return new NearDarkPortalTrigger(ai); };
            creators["at dark portal azeroth"] = [](PlayerbotAI* ai) { return new AtDarkPortalAzerothTrigger(ai); };
            creators["at dark portal outland"] = [](PlayerbotAI* ai) { return new AtDarkPortalOutlandTrigger(ai); };

            creators["vehicle near"] = [](PlayerbotAI* ai) { return new VehicleNearTrigger(ai); };
            creators["in vehicle"] = [](PlayerbotAI* ai) { return new InVehicleTrigger(ai); };

            creators["need world buff"] = [](PlayerbotAI* ai) { return new NeedWorldBuffTrigger(ai); };

            // World Buff Travel triggers
            creators["world buff travel zone reached"] = [](PlayerbotAI* ai) { return new WorldBuffTravelZoneReachedTrigger(ai); };
            creators["world buff travel need move"] = [](PlayerbotAI* ai) { return new WorldBuffTravelNeedMoveTrigger(ai); };
            creators["world buff travel portal step"] = [](PlayerbotAI* ai) { return new WorldBuffTravelPortalStepTrigger(ai); };
            creators["world buff travel use portal"] = [](PlayerbotAI* ai) { return new WorldBuffTravelUsePortalTrigger(ai); };
            creators["world buff travel done"] = [](PlayerbotAI* ai) { return new WorldBuffTravelDoneTrigger(ai); };
            creators["world buff travel dm buffed"] = [](PlayerbotAI* ai) { return new WorldBuffTravelDMBuffedTrigger(ai); };
            creators["world buff travel dm exited"] = [](PlayerbotAI* ai) { return new WorldBuffTravelDMExitedTrigger(ai); };
            creators["world buff travel dm portal cast"] = [](PlayerbotAI* ai) { return new WorldBuffTravelDMPortalCastTrigger(ai); };
            creators["world buff travel dm portal use"] = [](PlayerbotAI* ai) { return new WorldBuffTravelDMPortalUseTrigger(ai); };

            creators["falling"] = [](PlayerbotAI* ai) { return new IsFallingTrigger(ai); };
            creators["falling far"] = [](PlayerbotAI* ai) { return new IsFallingFarTrigger(ai); };
            creators["move stuck"] = [](PlayerbotAI* ai) { return new MoveStuckTrigger(ai); };
            creators["move long stuck"] = [](PlayerbotAI* ai) { return new MoveLongStuckTrigger(ai); };
            creators["combat stuck"] = [](PlayerbotAI* ai) { return new CombatStuckTrigger(ai); };
            creators["combat standoff"] = [](PlayerbotAI* ai) { return new CombatStandoffTrigger(ai); };
            creators["movement loop stuck"] = [](PlayerbotAI* ai) { return new MovementLoopStuckTrigger(ai); };
            creators["combat long stuck"] = [](PlayerbotAI* ai) { return new CombatLongStuckTrigger(ai); };
            creators["leader is afk"] = [](PlayerbotAI* ai) { return new LeaderIsAfkTrigger(ai); };

            creators["petition signed"] = [](PlayerbotAI* ai) { return new PetitionTurnInTrigger(ai); };
            creators["buy tabard"] = [](PlayerbotAI* ai) { return new BuyTabardTrigger(ai); };
            creators["leave large guild"] = [](PlayerbotAI* ai) { return new LeaveLargeGuildTrigger(ai); };
            creators["in pvp"] = [](PlayerbotAI* ai) { return new InPvpTrigger(ai); };
            creators["in pve"] = [](PlayerbotAI* ai) { return new InPveTrigger(ai); };
            creators["in raid fight"] = [](PlayerbotAI* ai) { return new InRaidFightTrigger(ai); };

            creators["val"] = [](PlayerbotAI* ai) { return new ValueTrigger(ai); };

            creators["rpg"] = [](PlayerbotAI* ai) { return new RpgTrigger(ai); };
            creators["rpg wander"] = [](PlayerbotAI* ai) { return new RpgWanderTrigger(ai); };
            creators["rpg taxi"] = [](PlayerbotAI* ai) { return new RpgTaxiTrigger(ai); };
            creators["rpg discover"] = [](PlayerbotAI* ai) { return new RpgDiscoverTrigger(ai); };
            creators["rpg start quest"] = [](PlayerbotAI* ai) { return new RpgStartQuestTrigger(ai); };
            creators["rpg end quest"] = [](PlayerbotAI* ai) { return new RpgEndQuestTrigger(ai); };
            creators["rpg repeat quest"] = [](PlayerbotAI* ai) { return new RpgRepeatQuestTrigger(ai); };
            creators["rpg buy"] = [](PlayerbotAI* ai) { return new RpgBuyTrigger(ai); };
            creators["rpg sell"] = [](PlayerbotAI* ai) { return new RpgSellTrigger(ai); };
            creators["rpg ah sell"] = [](PlayerbotAI* ai) { return new RpgAHSellTrigger(ai); };
            creators["rpg ah buy"] = [](PlayerbotAI* ai) { return new RpgAHBuyTrigger(ai); };
            creators["rpg get mail"] = [](PlayerbotAI* ai) { return new RpgGetMailTrigger(ai); };
            creators["rpg repair"] = [](PlayerbotAI* ai) { return new RpgRepairTrigger(ai); };
            creators["rpg train"] = [](PlayerbotAI* ai) { return new RpgTrainTrigger(ai); };
            creators["rpg heal"] = [](PlayerbotAI* ai) { return new RpgHealTrigger(ai); };
            creators["rpg home bind"] = [](PlayerbotAI* ai) { return new RpgHomeBindTrigger(ai); };
            creators["rpg queue bg"] = [](PlayerbotAI* ai) { return new RpgQueueBGTrigger(ai); };
            creators["rpg buy petition"] = [](PlayerbotAI* ai) { return new RpgBuyPetitionTrigger(ai); };
            creators["rpg use"] = [](PlayerbotAI* ai) { return new RpgUseTrigger(ai); };
            creators["rpg quest use"] = [](PlayerbotAI* ai) { return new RpgQuestUseTrigger(ai); };
            creators["quest item ready"] = [](PlayerbotAI* ai) { return new QuestItemReadyTrigger(ai); };
            creators["rpg ai chat"] = [](PlayerbotAI* ai) { return new RpgAIChatTrigger(ai); };
            creators["rpg spell"] = [](PlayerbotAI* ai) { return new RpgSpellTrigger(ai); };
            creators["rpg spell click"] = [](PlayerbotAI* ai) { return new RpgSpellClickTrigger(ai); };
            creators["rpg craft"] = [](PlayerbotAI* ai) { return new RpgCraftTrigger(ai); };
            creators["rpg trade useful"] = [](PlayerbotAI* ai) { return new RpgTradeUsefulTrigger(ai); };
            creators["rpg enchant"] = [](PlayerbotAI* ai) { return new RpgEnchantTrigger(ai); };
            creators["rpg duel"] = [](PlayerbotAI* ai) { return new RpgDuelTrigger(ai); };
            creators["rpg item"] = [](PlayerbotAI* ai) { return new RpgItemTrigger(ai); };
            creators["rpg gossip talk"] = [](PlayerbotAI* ai) { return new RpgGossipTalkTrigger(ai); };
            creators["rpg bank deposit"] = [](PlayerbotAI* ai) { return new RpgBankDepositTrigger(ai); };
            creators["rpg bank withdraw"] = [](PlayerbotAI* ai) { return new RpgBankWithdrawTrigger(ai); };
#ifndef MANGOSBOT_ZERO
            creators["rpg guild bank deposit"] = [](PlayerbotAI* ai) { return new RpgGuildBankDepositTrigger(ai); };
            creators["rpg guild bank withdraw"] = [](PlayerbotAI* ai) { return new RpgGuildBankWithdrawTrigger(ai); };
#endif

            creators["random jump"] = [](PlayerbotAI* ai) { return new RandomJumpTrigger(ai); };
            creators["rtsc jump active"] = [](PlayerbotAI* ai) { return new RtscJumpTrigger(ai); };

            creators["apply glyphs"] = [](PlayerbotAI* ai) { return new ApplyGlyphTrigger(ai); };

            // racials
            creators["berserking"] = [](PlayerbotAI* ai) { return new BerserkingTrigger(ai); };
            creators["blood fury"] = [](PlayerbotAI* ai) { return new BloodFuryTrigger(ai); };
            creators["cannibalize"] = [](PlayerbotAI* ai) { return new CannibalizeTrigger(ai); };
            creators["will of the forsaken"] = [](PlayerbotAI* ai) { return new WOtFTrigger(ai); };
            creators["stoneform"] = [](PlayerbotAI* ai) { return new StoneformTrigger(ai); };
            creators["shadowmeld"] = [](PlayerbotAI* ai) { return new ShadowmeldTrigger(ai); };
            creators["mana tap"] = [](PlayerbotAI* ai) { return new ManaTapTrigger(ai); };
            creators["arcane torrent"] = [](PlayerbotAI* ai) { return new ArcanetorrentTrigger(ai); };
            creators["war stomp"] = [](PlayerbotAI* ai) { return new WarStompTrigger(ai); };
            creators["perception"] = [](PlayerbotAI* ai) { return new PerceptionTrigger(ai); };

            // World Boss Triggers
            creators["kazzak mark of kazzak"] = [](PlayerbotAI* ai) { return new KazzakMarkCurseTrigger(ai); };
            creators["kazzak twisted reflection"] = [](PlayerbotAI* ai) { return new KazzakTwistedReflectionTrigger(ai); };
            creators["kazzak recall pet"] = [](PlayerbotAI* ai) { return new KazzakPetRecallTrigger(ai); };
            creators["azuregos spell reflect"] = [](PlayerbotAI* ai) { return new AzuregosReflectTrigger(ai); };
            creators["azuregos arcane vacuum"] = [](PlayerbotAI* ai) { return new AzuregosVacuumReengageTrigger(ai); };
            creators["dream fog too close"] = [](PlayerbotAI* ai) { return new EmeraldDragonDreamFogTrigger(ai); };
            creators["emerald dragon tail sweep"] = [](PlayerbotAI* ai) { return new EmeraldDragonTailSweepTrigger(ai); };

            // Dungeon Triggers
            creators["sync dungeon strategy"] = [](PlayerbotAI* ai) { return new SyncDungeonStrategyTrigger(ai); };
            creators["enter onyxias lair"] = [](PlayerbotAI* ai) { return new OnyxiasLairEnterDungeonTrigger(ai); };
            creators["leave onyxias lair"] = [](PlayerbotAI* ai) { return new OnyxiasLairLeaveDungeonTrigger(ai); };
            creators["enter molten core"] = [](PlayerbotAI* ai) { return new MoltenCoreEnterDungeonTrigger(ai); };
            creators["leave molten core"] = [](PlayerbotAI* ai) { return new MoltenCoreLeaveDungeonTrigger(ai); };
            creators["enter karazhan"] = [](PlayerbotAI* ai) { return new KarazhanEnterDungeonTrigger(ai); };
            creators["leave karazhan"] = [](PlayerbotAI* ai) { return new KarazhanLeaveDungeonTrigger(ai); };
            creators["enter naxxramas"] = [](PlayerbotAI* ai) { return new NaxxramasEnterDungeonTrigger(ai); };
            creators["leave naxxramas"] = [](PlayerbotAI* ai) { return new NaxxramasLeaveDungeonTrigger(ai); };
            creators["enter blackwing lair"] = [](PlayerbotAI* ai) { return new BlackwingLairEnterDungeonTrigger(ai); };
            creators["leave blackwing lair"] = [](PlayerbotAI* ai) { return new BlackwingLairLeaveDungeonTrigger(ai); };
            creators["enter zulgurub"] = [](PlayerbotAI* ai) { return new ZulGurubEnterDungeonTrigger(ai); };
            creators["leave zulgurub"] = [](PlayerbotAI* ai) { return new ZulGurubLeaveDungeonTrigger(ai); };
            creators["enter mechanar"] = [](PlayerbotAI* ai) { return new MechanarEnterDungeonTrigger(ai); };
            creators["leave mechanar"] = [](PlayerbotAI* ai) { return new MechanarLeaveDungeonTrigger(ai); };

            // Dungeon Boss Triggers
            creators["start onyxia fight"] = [](PlayerbotAI* ai) { return new OnyxiaStartFightTrigger(ai); };
            creators["end onyxia fight"] = [](PlayerbotAI* ai) { return new OnyxiaEndFightTrigger(ai); };
            creators["onyxia phase 1 tank position"] = [](PlayerbotAI* ai) { return new OnyxiaPhase1TankPositionTrigger(ai); };
            creators["onyxia flank position"] = [](PlayerbotAI* ai) { return new OnyxiaFlankPositionTrigger(ai); };
            creators["onyxia whelp focus"] = [](PlayerbotAI* ai) { return new OnyxiaWhelpFocusTrigger(ai); };
            creators["onyxia fireball spread"] = [](PlayerbotAI* ai) { return new OnyxiaFireballSpreadTrigger(ai); };
            creators["onyxia deep breath"] = [](PlayerbotAI* ai) { return new OnyxiaDeepBreathTrigger(ai); };
            creators["onyxia fear counter"] = [](PlayerbotAI* ai) { return new OnyxiaFearCounterTrigger(ai); };
            creators["onyxia phase 3 taunt"] = [](PlayerbotAI* ai) { return new OnyxiaPhase3TauntTrigger(ai); };

            creators["start lucifron fight"] = [](PlayerbotAI* ai) { return new LucifronStartFightTrigger(ai); };
            creators["end lucifron fight"] = [](PlayerbotAI* ai) { return new LucifronEndFightTrigger(ai); };
            creators["lucifron mind control"] = [](PlayerbotAI* ai) { return new LucifronMindControlTrigger(ai); };
            creators["lucifron protector focus"] = [](PlayerbotAI* ai) { return new LucifronProtectorFocusTrigger(ai); };
            creators["lucifron cleanse"] = [](PlayerbotAI* ai) { return new LucifronCleanseTrigger(ai); };

            creators["start magmadar fight"] = [](PlayerbotAI* ai) { return new MagmadarStartFightTrigger(ai); };
            creators["end magmadar fight"] = [](PlayerbotAI* ai) { return new MagmadarEndFightTrigger(ai); };
            creators["magmadar lava bomb"] = [](PlayerbotAI* ai) { return new MagmadarLavaBombTrigger(ai); };
            creators["magmadar too close"] = [](PlayerbotAI* ai) { return new MagmadarTooCloseTrigger(ai); };
            creators["magmadar frenzy"] = [](PlayerbotAI* ai) { return new MagmadarFrenzyTrigger(ai); };
            creators["magmadar panic counter"] = [](PlayerbotAI* ai) { return new MagmadarPanicCounterTrigger(ai); };

            creators["start gehennas fight"] = [](PlayerbotAI* ai) { return new GehennasStartFightTrigger(ai); };
            creators["end gehennas fight"] = [](PlayerbotAI* ai) { return new GehennasEndFightTrigger(ai); };
            creators["gehennas decurse"] = [](PlayerbotAI* ai) { return new GehennasDecurseTrigger(ai); };
            creators["gehennas rain of fire"] = [](PlayerbotAI* ai) { return new GehennasRainOfFireTrigger(ai); };
            creators["gehennas add focus"] = [](PlayerbotAI* ai) { return new GehennasAddFocusTrigger(ai); };

            creators["start garr fight"] = [](PlayerbotAI* ai) { return new GarrStartFightTrigger(ai); };
            creators["end garr fight"] = [](PlayerbotAI* ai) { return new GarrEndFightTrigger(ai); };
            creators["garr banish firesworn"] = [](PlayerbotAI* ai) { return new GarrBanishFireswornTrigger(ai); };
            creators["garr firesworn control"] = [](PlayerbotAI* ai) { return new GarrFireswornControlTrigger(ai); };
            creators["garr dispel"] = [](PlayerbotAI* ai) { return new GarrDispelTrigger(ai); };

            creators["start shazzrah fight"] = [](PlayerbotAI* ai) { return new ShazzrahStartFightTrigger(ai); };
            creators["end shazzrah fight"] = [](PlayerbotAI* ai) { return new ShazzrahEndFightTrigger(ai); };
            creators["shazzrah blink snapback"] = [](PlayerbotAI* ai) { return new ShazzrahBlinkSnapbackTrigger(ai); };
            creators["shazzrah purge"] = [](PlayerbotAI* ai) { return new ShazzrahPurgeTrigger(ai); };
            creators["shazzrah decurse"] = [](PlayerbotAI* ai) { return new ShazzrahDecurseTrigger(ai); };
            creators["shazzrah melee evade"] = [](PlayerbotAI* ai) { return new ShazzrahMeleeEvadeTrigger(ai); };

            creators["start geddon fight"] = [](PlayerbotAI* ai) { return new GeddonStartFightTrigger(ai); };
            creators["end geddon fight"] = [](PlayerbotAI* ai) { return new GeddonEndFightTrigger(ai); };
            creators["geddon living bomb"] = [](PlayerbotAI* ai) { return new GeddonLivingBombTrigger(ai); };
            creators["geddon inferno"] = [](PlayerbotAI* ai) { return new GeddonInfernoTrigger(ai); };
            creators["geddon ignite mana"] = [](PlayerbotAI* ai) { return new GeddonIgniteManaTrigger(ai); };
            creators["geddon armageddon"] = [](PlayerbotAI* ai) { return new GeddonArmageddonTrigger(ai); };

            creators["start sulfuron fight"] = [](PlayerbotAI* ai) { return new SulfuronStartFightTrigger(ai); };
            creators["end sulfuron fight"] = [](PlayerbotAI* ai) { return new SulfuronEndFightTrigger(ai); };
            creators["sulfuron interrupt heal"] = [](PlayerbotAI* ai) { return new SulfuronInterruptHealTrigger(ai); };
            creators["sulfuron priest focus"] = [](PlayerbotAI* ai) { return new SulfuronPriestFocusTrigger(ai); };
            creators["sulfuron dispel"] = [](PlayerbotAI* ai) { return new SulfuronDispelTrigger(ai); };

            creators["start golemagg fight"] = [](PlayerbotAI* ai) { return new GolemaggStartFightTrigger(ai); };
            creators["end golemagg fight"] = [](PlayerbotAI* ai) { return new GolemaggEndFightTrigger(ai); };
            creators["golemagg boss focus"] = [](PlayerbotAI* ai) { return new GolemaggBossFocusTrigger(ai); };
            creators["golemagg rager offtank"] = [](PlayerbotAI* ai) { return new GolemaggRagerOfftankTrigger(ai); };
            creators["golemagg tank and melee"] = [](PlayerbotAI* ai) { return new GolemaggTankAndMeleeTrigger(ai); };

            creators["start majordomo fight"] = [](PlayerbotAI* ai) { return new MajordomoStartFightTrigger(ai); };
            creators["end majordomo fight"] = [](PlayerbotAI* ai) { return new MajordomoEndFightTrigger(ai); };
            creators["majordomo reflect stop cast"] = [](PlayerbotAI* ai) { return new MajordomoReflectStopCastTrigger(ai); };
            creators["majordomo polymorph healer"] = [](PlayerbotAI* ai) { return new MajordomoPolymorphHealerTrigger(ai); };
            creators["majordomo target priority"] = [](PlayerbotAI* ai) { return new MajordomoTargetPriorityTrigger(ai); };
            creators["majordomo tank control"] = [](PlayerbotAI* ai) { return new MajordomoTankControlTrigger(ai); };
            creators["majordomo summon ready"] = [](PlayerbotAI* ai) { return new MajordomoSummonReadyTrigger(ai); };

            creators["start ragnaros fight"] = [](PlayerbotAI* ai) { return new RagnarosStartFightTrigger(ai); };
            creators["end ragnaros fight"] = [](PlayerbotAI* ai) { return new RagnarosEndFightTrigger(ai); };
            creators["ragnaros wrath snapback"] = [](PlayerbotAI* ai) { return new RagnarosWrathSnapbackTrigger(ai); };
            creators["ragnaros off tank stagger"] = [](PlayerbotAI* ai) { return new RagnarosOffTankStaggerTrigger(ai); };
            creators["ragnaros flame too close"] = [](PlayerbotAI* ai) { return new RagnarosFlameSpreadTrigger(ai); };
            creators["ragnaros sons of flame"] = [](PlayerbotAI* ai) { return new RagnarosSonsOfFlameTrigger(ai); };

            creators["fire protection potion ready"] = [](PlayerbotAI* ai) { return new FireProtectionPotionReadyTrigger(ai); };
            creators["nature protection potion ready"] = [](PlayerbotAI* ai) { return new NatureProtectionPotionReadyTrigger(ai); };
            creators["frost protection potion ready"] = [](PlayerbotAI* ai) { return new FrostProtectionPotionReadyTrigger(ai); };
            creators["shadow protection potion ready"] = [](PlayerbotAI* ai) { return new ShadowProtectionPotionReadyTrigger(ai); };
            creators["raid resistance gear ready"] = [](PlayerbotAI* ai) { return new RaidResistanceGearReadyTrigger(ai); };

            creators["mc rune in sight"] = [](PlayerbotAI* ai) { return new MCRuneInSightTrigger(ai); };
            creators["mc rune close"] = [](PlayerbotAI* ai) { return new MCRuneCloseTrigger(ai); };

            creators["suppression device need stealth"] = [](PlayerbotAI* ai) { return new SuppressionDeviceNeedStealthTrigger(ai); };
            creators["suppression device in sight"] = [](PlayerbotAI* ai) { return new SuppressionDeviceInSightTrigger(ai); };
            creators["suppression device close"] = [](PlayerbotAI* ai) { return new SuppressionDeviceCloseTrigger(ai); };
            creators["bwl shadow protection potion ready"] = [](PlayerbotAI* ai) { return new BwlShadowProtectionPotionReadyTrigger(ai); };

            creators["bwl enter suppression room"] = [](PlayerbotAI* ai) { return new BwlSuppressionRoomEnterTrigger(ai); };
            creators["bwl leave suppression room"] = [](PlayerbotAI* ai) { return new BwlSuppressionRoomLeaveTrigger(ai); };
            creators["bwl taskmaster healing circle"] = [](PlayerbotAI* ai) { return new BwlTaskmasterHealingCircleTrigger(ai); };
            creators["bwl need onyxia cloak"] = [](PlayerbotAI* ai) { return new BwlOnyxiaCloakTrigger(ai); };
            creators["bwl start razorgore"] = [](PlayerbotAI* ai) { return new BwlStartRazorgoreTrigger(ai); };
            creators["bwl end razorgore"] = [](PlayerbotAI* ai) { return new BwlEndRazorgoreTrigger(ai); };
            creators["bwl start vaelastrasz"] = [](PlayerbotAI* ai) { return new BwlStartVaelastraszTrigger(ai); };
            creators["bwl end vaelastrasz"] = [](PlayerbotAI* ai) { return new BwlEndVaelastraszTrigger(ai); };
            creators["bwl start broodlord"] = [](PlayerbotAI* ai) { return new BwlStartBroodlordTrigger(ai); };
            creators["bwl end broodlord"] = [](PlayerbotAI* ai) { return new BwlEndBroodlordTrigger(ai); };
            creators["bwl start firemaw"] = [](PlayerbotAI* ai) { return new BwlStartFiremawTrigger(ai); };
            creators["bwl end firemaw"] = [](PlayerbotAI* ai) { return new BwlEndFiremawTrigger(ai); };
            creators["bwl start ebonroc"] = [](PlayerbotAI* ai) { return new BwlStartEbonrocTrigger(ai); };
            creators["bwl end ebonroc"] = [](PlayerbotAI* ai) { return new BwlEndEbonrocTrigger(ai); };
            creators["bwl start flamegor"] = [](PlayerbotAI* ai) { return new BwlStartFlamegorTrigger(ai); };
            creators["bwl end flamegor"] = [](PlayerbotAI* ai) { return new BwlEndFlamegorTrigger(ai); };
            creators["bwl start chromaggus"] = [](PlayerbotAI* ai) { return new BwlStartChromaggusTrigger(ai); };
            creators["bwl end chromaggus"] = [](PlayerbotAI* ai) { return new BwlEndChromaggusTrigger(ai); };
            creators["bwl start nefarian"] = [](PlayerbotAI* ai) { return new BwlStartNefarianTrigger(ai); };
            creators["bwl end nefarian"] = [](PlayerbotAI* ai) { return new BwlEndNefarianTrigger(ai); };
            creators["bwl razorgore control orb"] = [](PlayerbotAI* ai) { return new BwlRazorgoreControlOrbTrigger(ai); };
            creators["bwl razorgore drive charm"] = [](PlayerbotAI* ai) { return new BwlRazorgoreDriveCharmTrigger(ai); };
            creators["bwl razorgore add target"] = [](PlayerbotAI* ai) { return new BwlRazorgoreAddTargetTrigger(ai); };
            creators["bwl razorgore conflag swap"] = [](PlayerbotAI* ai) { return new BwlRazorgoreConflagSwapTrigger(ai); };
            creators["bwl vael flank"] = [](PlayerbotAI* ai) { return new BwlVaelFlankTrigger(ai); };
            creators["bwl vael burning adrenaline"] = [](PlayerbotAI* ai) { return new BwlVaelBurningAdrenalineTrigger(ai); };
            creators["bwl vael ot taunt"] = [](PlayerbotAI* ai) { return new BwlVaelOtTauntTrigger(ai); };
            creators["bwl broodlord wall tank"] = [](PlayerbotAI* ai) { return new BwlBroodlordWallTankTrigger(ai); };
            creators["bwl broodlord range"] = [](PlayerbotAI* ai) { return new BwlBroodlordBlastWaveRangeTrigger(ai); };
            creators["bwl broodlord ms heal"] = [](PlayerbotAI* ai) { return new BwlBroodlordMsHealTrigger(ai); };
            creators["bwl firemaw ot taunt"] = [](PlayerbotAI* ai) { return new BwlFiremawOtTauntTrigger(ai); };
            creators["bwl firemaw los drop"] = [](PlayerbotAI* ai) { return new BwlFiremawLosDropTrigger(ai); };
            creators["bwl ebonroc swap"] = [](PlayerbotAI* ai) { return new BwlEbonrocSwapTrigger(ai); };
            creators["bwl flamegor tranq"] = [](PlayerbotAI* ai) { return new BwlFlamegorTranqTrigger(ai); };
            creators["bwl chromaggus cleanse"] = [](PlayerbotAI* ai) { return new BwlChromaggusCleanseTrigger(ai); };
            creators["bwl chromaggus sand"] = [](PlayerbotAI* ai) { return new BwlChromaggusSandTrigger(ai); };
            creators["bwl chromaggus breath los"] = [](PlayerbotAI* ai) { return new BwlChromaggusBreathLosTrigger(ai); };
            creators["bwl chromaggus tranq"] = [](PlayerbotAI* ai) { return new BwlChromaggusTranqTrigger(ai); };
            creators["bwl nefarian p1"] = [](PlayerbotAI* ai) { return new BwlNefarianP1Trigger(ai); };
            creators["bwl nefarian fear counter"] = [](PlayerbotAI* ai) { return new BwlNefarianFearCounterTrigger(ai); };
            creators["bwl nefarian decurse"] = [](PlayerbotAI* ai) { return new BwlNefarianDecurseTrigger(ai); };
            creators["bwl nefarian class call"] = [](PlayerbotAI* ai) { return new BwlNefarianClassCallTrigger(ai); };
            creators["bwl nefarian constructs"] = [](PlayerbotAI* ai) { return new BwlNefarianConstructTrigger(ai); };

            creators["zg start jeklik"] = [](PlayerbotAI* ai) { return new ZgStartJeklikTrigger(ai); };
            creators["zg end jeklik"] = [](PlayerbotAI* ai) { return new ZgEndJeklikTrigger(ai); };
            creators["zg start venoxis"] = [](PlayerbotAI* ai) { return new ZgStartVenoxisTrigger(ai); };
            creators["zg end venoxis"] = [](PlayerbotAI* ai) { return new ZgEndVenoxisTrigger(ai); };
            creators["zg start marli"] = [](PlayerbotAI* ai) { return new ZgStartMarliTrigger(ai); };
            creators["zg end marli"] = [](PlayerbotAI* ai) { return new ZgEndMarliTrigger(ai); };
            creators["zg start mandokir"] = [](PlayerbotAI* ai) { return new ZgStartMandokirTrigger(ai); };
            creators["zg end mandokir"] = [](PlayerbotAI* ai) { return new ZgEndMandokirTrigger(ai); };
            creators["zg start thekal"] = [](PlayerbotAI* ai) { return new ZgStartThekalTrigger(ai); };
            creators["zg end thekal"] = [](PlayerbotAI* ai) { return new ZgEndThekalTrigger(ai); };
            creators["zg start arlokk"] = [](PlayerbotAI* ai) { return new ZgStartArlokkTrigger(ai); };
            creators["zg end arlokk"] = [](PlayerbotAI* ai) { return new ZgEndArlokkTrigger(ai); };
            creators["zg start jindo"] = [](PlayerbotAI* ai) { return new ZgStartJindoTrigger(ai); };
            creators["zg end jindo"] = [](PlayerbotAI* ai) { return new ZgEndJindoTrigger(ai); };
            creators["zg start hakkar"] = [](PlayerbotAI* ai) { return new ZgStartHakkarTrigger(ai); };
            creators["zg end hakkar"] = [](PlayerbotAI* ai) { return new ZgEndHakkarTrigger(ai); };
            creators["zg start edge of madness"] = [](PlayerbotAI* ai) { return new ZgStartEdgeOfMadnessTrigger(ai); };
            creators["zg end edge of madness"] = [](PlayerbotAI* ai) { return new ZgEndEdgeOfMadnessTrigger(ai); };
            creators["zg start gahzranka"] = [](PlayerbotAI* ai) { return new ZgStartGahzrankaTrigger(ai); };
            creators["zg end gahzranka"] = [](PlayerbotAI* ai) { return new ZgEndGahzrankaTrigger(ai); };
            creators["zg jeklik interrupt heal"] = [](PlayerbotAI* ai) { return new ZgJeklikInterruptHealTrigger(ai); };
            creators["zg jeklik bats"] = [](PlayerbotAI* ai) { return new ZgJeklikBatsTrigger(ai); };
            creators["zg jeklik range"] = [](PlayerbotAI* ai) { return new ZgJeklikRangeTrigger(ai); };
            creators["zg jeklik fire bomb"] = [](PlayerbotAI* ai) { return new ZgJeklikFireBombHazardTrigger(ai); };
            creators["zg venoxis cobras"] = [](PlayerbotAI* ai) { return new ZgVenoxisCobrasTrigger(ai); };
            creators["zg venoxis purge"] = [](PlayerbotAI* ai) { return new ZgVenoxisPurgeTrigger(ai); };
            creators["zg venoxis spread"] = [](PlayerbotAI* ai) { return new ZgVenoxisSpreadRangeTrigger(ai); };
            creators["zg venoxis poison"] = [](PlayerbotAI* ai) { return new ZgVenoxisPoisonDodgeTrigger(ai); };
            creators["zg marli spiders"] = [](PlayerbotAI* ai) { return new ZgMarliSpidersTrigger(ai); };
            creators["zg marli drain life"] = [](PlayerbotAI* ai) { return new ZgMarliDrainLifeTrigger(ai); };
            creators["zg marli cleanse"] = [](PlayerbotAI* ai) { return new ZgMarliCleanseTrigger(ai); };
            creators["zg marli freedom taunt"] = [](PlayerbotAI* ai) { return new ZgMarliFreedomTauntTrigger(ai); };
            creators["zg mandokir gaze freeze"] = [](PlayerbotAI* ai) { return new ZgMandokirGazeFreezeTrigger(ai); };
            creators["zg mandokir ohgan"] = [](PlayerbotAI* ai) { return new ZgMandokirOhganTrigger(ai); };
            creators["zg mandokir taunt"] = [](PlayerbotAI* ai) { return new ZgMandokirTauntTrigger(ai); };
            creators["zg mandokir whirlwind"] = [](PlayerbotAI* ai) { return new ZgMandokirWhirlwindTrigger(ai); };
            creators["zg thekal balance"] = [](PlayerbotAI* ai) { return new ZgThekalBalanceTrigger(ai); };
            creators["zg thekal interrupt purge"] = [](PlayerbotAI* ai) { return new ZgThekalInterruptPurgeTrigger(ai); };
            creators["zg thekal tranq"] = [](PlayerbotAI* ai) { return new ZgThekalTranqTrigger(ai); };
            creators["zg thekal wall tank"] = [](PlayerbotAI* ai) { return new ZgThekalWallTankTrigger(ai); };
            creators["zg arlokk mark"] = [](PlayerbotAI* ai) { return new ZgArlokkMarkTrigger(ai); };
            creators["zg arlokk prowlers"] = [](PlayerbotAI* ai) { return new ZgArlokkProwlersTrigger(ai); };
            creators["zg arlokk taunt whirlwind"] = [](PlayerbotAI* ai) { return new ZgArlokkTauntWhirlwindTrigger(ai); };
            creators["zg jindo priority"] = [](PlayerbotAI* ai) { return new ZgJindoPriorityTrigger(ai); };
            creators["zg jindo dispel"] = [](PlayerbotAI* ai) { return new ZgJindoDispelTrigger(ai); };
            creators["zg jindo skeletons"] = [](PlayerbotAI* ai) { return new ZgJindoSkeletonsTrigger(ai); };
            creators["zg hakkar spread"] = [](PlayerbotAI* ai) { return new ZgHakkarSpreadTrigger(ai); };
            creators["zg hakkar mc cc"] = [](PlayerbotAI* ai) { return new ZgHakkarMcCcTrigger(ai); };
            creators["zg hakkar son soak"] = [](PlayerbotAI* ai) { return new ZgHakkarSonSoakTrigger(ai); };
            creators["zg edge of madness"] = [](PlayerbotAI* ai) { return new ZgEdgeOfMadnessTrigger(ai); };
            creators["zg gahzranka"] = [](PlayerbotAI* ai) { return new ZgGahzrankaTrigger(ai); };

            // Ruins of Ahn'Qiraj (Map 509) Triggers
            creators["enter ruins of ahnqiraj"] = [](PlayerbotAI* ai) { return new RuinsOfAhnqirajEnterDungeonTrigger(ai); };
            creators["leave ruins of ahnqiraj"] = [](PlayerbotAI* ai) { return new RuinsOfAhnqirajLeaveDungeonTrigger(ai); };
            creators["aq20 andorov start"] = [](PlayerbotAI* ai) { return new Aq20AndorovStartTrigger(ai); };
            creators["aq20 anubisath explode"] = [](PlayerbotAI* ai) { return new Aq20AnubisathExplodeTrigger(ai); };
            creators["aq20 anubisath plague"] = [](PlayerbotAI* ai) { return new Aq20AnubisathPlagueTrigger(ai); };
            creators["aq20 anubisath meteor"] = [](PlayerbotAI* ai) { return new Aq20AnubisathMeteorTrigger(ai); };
            creators["start kurinnaxx fight"] = [](PlayerbotAI* ai) { return new KurinnaxxStartFightTrigger(ai); };
            creators["end kurinnaxx fight"] = [](PlayerbotAI* ai) { return new KurinnaxxEndFightTrigger(ai); };
            creators["kurinnaxx sand trap"] = [](PlayerbotAI* ai) { return new KurinnaxxSandTrapTrigger(ai); };
            creators["kurinnaxx tank swap"] = [](PlayerbotAI* ai) { return new KurinnaxxTankSwapTrigger(ai); };
            creators["kurinnaxx flank position"] = [](PlayerbotAI* ai) { return new KurinnaxxFlankPositionTrigger(ai); };
            creators["start rajaxx fight"] = [](PlayerbotAI* ai) { return new RajaxxStartFightTrigger(ai); };
            creators["end rajaxx fight"] = [](PlayerbotAI* ai) { return new RajaxxEndFightTrigger(ai); };
            creators["rajaxx heal andorov"] = [](PlayerbotAI* ai) { return new RajaxxHealAndorovTrigger(ai); };
            creators["rajaxx target priority"] = [](PlayerbotAI* ai) { return new RajaxxTargetPriorityTrigger(ai); };
            creators["rajaxx purge enlarge"] = [](PlayerbotAI* ai) { return new RajaxxPurgeEnlargeTrigger(ai); };
            creators["rajaxx dodge lightning cloud"] = [](PlayerbotAI* ai) { return new RajaxxDodgeLightningCloudTrigger(ai); };
            creators["rajaxx wall tank"] = [](PlayerbotAI* ai) { return new RajaxxWallTankTrigger(ai); };
            creators["start moam fight"] = [](PlayerbotAI* ai) { return new MoamStartFightTrigger(ai); };
            creators["end moam fight"] = [](PlayerbotAI* ai) { return new MoamEndFightTrigger(ai); };
            creators["moam mana drain"] = [](PlayerbotAI* ai) { return new MoamManaDrainTrigger(ai); };
            creators["moam mana fiends"] = [](PlayerbotAI* ai) { return new MoamManaFiendsTrigger(ai); };
            creators["start buru fight"] = [](PlayerbotAI* ai) { return new BuruStartFightTrigger(ai); };
            creators["end buru fight"] = [](PlayerbotAI* ai) { return new BuruEndFightTrigger(ai); };
            creators["buru fixate kite"] = [](PlayerbotAI* ai) { return new BuruFixateKiteTrigger(ai); };
            creators["buru target priority"] = [](PlayerbotAI* ai) { return new BuruTargetPriorityTrigger(ai); };
            creators["buru creeping plague spread"] = [](PlayerbotAI* ai) { return new BuruCreepingPlagueSpreadTrigger(ai); };
            creators["start ayamiss fight"] = [](PlayerbotAI* ai) { return new AyamissStartFightTrigger(ai); };
            creators["end ayamiss fight"] = [](PlayerbotAI* ai) { return new AyamissEndFightTrigger(ai); };
            creators["ayamiss larva focus"] = [](PlayerbotAI* ai) { return new AyamissLarvaFocusTrigger(ai); };
            creators["ayamiss nr tank soak"] = [](PlayerbotAI* ai) { return new AyamissNrTankSoakTrigger(ai); };
            creators["ayamiss swarmer aoe"] = [](PlayerbotAI* ai) { return new AyamissSwarmerAoeTrigger(ai); };
            creators["start ossirian fight"] = [](PlayerbotAI* ai) { return new OssirianStartFightTrigger(ai); };
            creators["end ossirian fight"] = [](PlayerbotAI* ai) { return new OssirianEndFightTrigger(ai); };
            creators["ossirian sand vortex"] = [](PlayerbotAI* ai) { return new OssirianSandVortexTrigger(ai); };
            creators["ossirian click crystal"] = [](PlayerbotAI* ai) { return new OssirianClickCrystalTrigger(ai); };
            creators["ossirian kite crystal"] = [](PlayerbotAI* ai) { return new OssirianKiteCrystalTrigger(ai); };
            creators["ossirian ot pickup"] = [](PlayerbotAI* ai) { return new OssirianOtPickupTrigger(ai); };
            creators["ossirian decurse"] = [](PlayerbotAI* ai) { return new OssirianDecurseTrigger(ai); };
            creators["ossirian weakness cast"] = [](PlayerbotAI* ai) { return new OssirianWeaknessCastTrigger(ai); };

            // Temple of Ahn'Qiraj (Map 531) Triggers
            creators["enter temple of ahnqiraj"] = [](PlayerbotAI* ai) { return new TempleOfAhnqirajEnterDungeonTrigger(ai); };
            creators["leave temple of ahnqiraj"] = [](PlayerbotAI* ai) { return new TempleOfAhnqirajLeaveDungeonTrigger(ai); };
            creators["aq40 nature protection potion ready"] = [](PlayerbotAI* ai) { return new AQ40NatureProtectionPotionReadyTrigger(ai); };
            creators["aq40 andorgos shortcut ready"] = [](PlayerbotAI* ai) { return new AQ40AndorgosShortcutReadyTrigger(ai); };
            creators["aq40 ouro spawner ready"] = [](PlayerbotAI* ai) { return new AQ40OuroSpawnerReadyTrigger(ai); };
            creators["aq40 sentinel focus"] = [](PlayerbotAI* ai) { return new AQ40SentinelFocusTrigger(ai); };
            creators["aq40 reflect stop cast"] = [](PlayerbotAI* ai) { return new AQ40ReflectStopCastTrigger(ai); };
            creators["aq40 defender run out"] = [](PlayerbotAI* ai) { return new AQ40DefenderRunOutTrigger(ai); };
            creators["aq40 obsidian mana drain"] = [](PlayerbotAI* ai) { return new AQ40ObsidianManaDrainTrigger(ai); };
            creators["aq40 cc mind controlled"] = [](PlayerbotAI* ai) { return new AQ40CcMindControlledTrigger(ai); };
            creators["start skeram fight"] = [](PlayerbotAI* ai) { return new SkeramStartFightTrigger(ai); };
            creators["end skeram fight"] = [](PlayerbotAI* ai) { return new SkeramEndFightTrigger(ai); };
            creators["skeram image focus"] = [](PlayerbotAI* ai) { return new SkeramImageFocusTrigger(ai); };
            creators["skeram interrupt"] = [](PlayerbotAI* ai) { return new SkeramInterruptTrigger(ai); };
            creators["skeram tank position"] = [](PlayerbotAI* ai) { return new SkeramTankPositionTrigger(ai); };
            creators["start bug trio fight"] = [](PlayerbotAI* ai) { return new BugTrioStartFightTrigger(ai); };
            creators["end bug trio fight"] = [](PlayerbotAI* ai) { return new BugTrioEndFightTrigger(ai); };
            creators["bug trio kill priority"] = [](PlayerbotAI* ai) { return new BugTrioKillPriorityTrigger(ai); };
            creators["bug trio tank split"] = [](PlayerbotAI* ai) { return new BugTrioTankSplitTrigger(ai); };
            creators["bug trio interrupt heal"] = [](PlayerbotAI* ai) { return new BugTrioInterruptHealTrigger(ai); };
            creators["bug trio poison cloud"] = [](PlayerbotAI* ai) { return new BugTrioPoisonCloudTrigger(ai); };
            creators["bug trio fear counter"] = [](PlayerbotAI* ai) { return new BugTrioFearCounterTrigger(ai); };
            creators["start sartura fight"] = [](PlayerbotAI* ai) { return new SarturaStartFightTrigger(ai); };
            creators["end sartura fight"] = [](PlayerbotAI* ai) { return new SarturaEndFightTrigger(ai); };
            creators["sartura guard focus"] = [](PlayerbotAI* ai) { return new SarturaGuardFocusTrigger(ai); };
            creators["sartura stun"] = [](PlayerbotAI* ai) { return new SarturaStunTrigger(ai); };
            creators["sartura whirlwind run out"] = [](PlayerbotAI* ai) { return new SarturaWhirlwindRunOutTrigger(ai); };
            creators["start fankriss fight"] = [](PlayerbotAI* ai) { return new FankrissStartFightTrigger(ai); };
            creators["end fankriss fight"] = [](PlayerbotAI* ai) { return new FankrissEndFightTrigger(ai); };
            creators["fankriss worm focus"] = [](PlayerbotAI* ai) { return new FankrissWormFocusTrigger(ai); };
            creators["fankriss hatchling focus"] = [](PlayerbotAI* ai) { return new FankrissHatchlingFocusTrigger(ai); };
            creators["fankriss tank swap"] = [](PlayerbotAI* ai) { return new FankrissTankSwapTrigger(ai); };
            creators["start viscidus fight"] = [](PlayerbotAI* ai) { return new ViscidusStartFightTrigger(ai); };
            creators["end viscidus fight"] = [](PlayerbotAI* ai) { return new ViscidusEndFightTrigger(ai); };
            creators["viscidus toxin cloud"] = [](PlayerbotAI* ai) { return new ViscidusToxinCloudTrigger(ai); };
            creators["viscidus equip frost wand"] = [](PlayerbotAI* ai) { return new ViscidusEquipFrostWandTrigger(ai); };
            creators["viscidus frost phase"] = [](PlayerbotAI* ai) { return new ViscidusFrostPhaseTrigger(ai); };
            creators["viscidus frozen shatter"] = [](PlayerbotAI* ai) { return new ViscidusFrozenShatterTrigger(ai); };
            creators["viscidus glob focus"] = [](PlayerbotAI* ai) { return new ViscidusGlobFocusTrigger(ai); };
            creators["start huhuran fight"] = [](PlayerbotAI* ai) { return new HuhuranStartFightTrigger(ai); };
            creators["end huhuran fight"] = [](PlayerbotAI* ai) { return new HuhuranEndFightTrigger(ai); };
            creators["huhuran frenzy"] = [](PlayerbotAI* ai) { return new HuhuranFrenzyTrigger(ai); };
            creators["huhuran wyvern tank dispel"] = [](PlayerbotAI* ai) { return new HuhuranWyvernTankDispelTrigger(ai); };
            creators["huhuran ranged spread"] = [](PlayerbotAI* ai) { return new HuhuranRangedSpreadTrigger(ai); };
            creators["huhuran berserk soak"] = [](PlayerbotAI* ai) { return new HuhuranBerserkSoakTrigger(ai); };
            creators["start twin emperors fight"] = [](PlayerbotAI* ai) { return new TwinEmperorsStartFightTrigger(ai); };
            creators["end twin emperors fight"] = [](PlayerbotAI* ai) { return new TwinEmperorsEndFightTrigger(ai); };
            creators["twin emperors position and taunt"] = [](PlayerbotAI* ai) { return new TwinEmperorsPositionAndTauntTrigger(ai); };
            creators["twin emperors hazard dodge"] = [](PlayerbotAI* ai) { return new TwinEmperorsHazardDodgeTrigger(ai); };
            creators["twin emperors bug focus"] = [](PlayerbotAI* ai) { return new TwinEmperorsBugFocusTrigger(ai); };
            creators["start ouro fight"] = [](PlayerbotAI* ai) { return new OuroStartFightTrigger(ai); };
            creators["end ouro fight"] = [](PlayerbotAI* ai) { return new OuroEndFightTrigger(ai); };
            creators["ouro tank swap"] = [](PlayerbotAI* ai) { return new OuroTankSwapTrigger(ai); };
            creators["ouro dirt mound kite"] = [](PlayerbotAI* ai) { return new OuroDirtMoundKiteTrigger(ai); };
            creators["ouro scarab focus"] = [](PlayerbotAI* ai) { return new OuroScarabFocusTrigger(ai); };
            creators["start cthun fight"] = [](PlayerbotAI* ai) { return new CthunStartFightTrigger(ai); };
            creators["end cthun fight"] = [](PlayerbotAI* ai) { return new CthunEndFightTrigger(ai); };
            creators["cthun p1 spread"] = [](PlayerbotAI* ai) { return new CthunP1SpreadTrigger(ai); };
            creators["cthun tentacle focus"] = [](PlayerbotAI* ai) { return new CthunTentacleFocusTrigger(ai); };
            creators["cthun interrupt"] = [](PlayerbotAI* ai) { return new CthunInterruptTrigger(ai); };
            creators["cthun dark glare rotate"] = [](PlayerbotAI* ai) { return new CthunDarkGlareRotateTrigger(ai); };
            creators["cthun p2 outside focus"] = [](PlayerbotAI* ai) { return new CthunP2OutsideFocusTrigger(ai); };
            creators["cthun stomach exit"] = [](PlayerbotAI* ai) { return new CthunStomachExitTrigger(ai); };
            creators["cthun flesh tentacle focus"] = [](PlayerbotAI* ai) { return new CthunFleshTentacleFocusTrigger(ai); };
            creators["cthun weakened burn"] = [](PlayerbotAI* ai) { return new CthunWeakenedBurnTrigger(ai); };

            creators["start netherspite fight"] = [](PlayerbotAI* ai) { return new NetherspiteStartFightTrigger(ai); };
            creators["end netherspite fight"] = [](PlayerbotAI* ai) { return new NetherspiteEndFightTrigger(ai); };
            creators["void zone too close"] = [](PlayerbotAI* ai) { return new VoidZoneTooCloseTrigger(ai); };
            creators["add nether portal - perseverence for tank"] = [](PlayerbotAI* ai) { return new NetherspiteBeamsPlayerCheatNeedRefreshTrigger(ai, 2); };
            creators["remove nether portal buffs from netherspite"] = [](PlayerbotAI* ai) { return new NetherspiteBeamsCheatNeedRefreshTrigger(ai); };
            creators["remove nether portal - dominance"] = [](PlayerbotAI* ai) { return new RemoveNetherPortalDominanceTrigger(ai); };
            creators["remove nether portal - perseverence"] = [](PlayerbotAI* ai) { return new RemoveNetherPortalPerseverenceTrigger(ai); };
            creators["remove nether portal - serenity"] = [](PlayerbotAI* ai) { return new RemoveNetherPortalSerenityTrigger(ai); };

            creators["start shade of aran fight"] = [](PlayerbotAI* ai) { return new ShadeOfAranStartFightTrigger(ai); };
            creators["end shade of aran fight"] = [](PlayerbotAI* ai) { return new ShadeOfAranEndFightTrigger(ai); };
            creators["shade of aran casting arcane explosion"] = [](PlayerbotAI* ai) { return new ShadeOfAranCastingArcaneExplosionTrigger(ai); };
            creators["shade of aran done casting arcane explosion"] = [](PlayerbotAI* ai) { return new ShadeOfAranDoneCastingArcaneExplosionTrigger(ai); };
            creators["shade of aran casting flame wreath"] = [](PlayerbotAI* ai) { return new ShadeOfAranCastingFlameWreathTrigger(ai); };
            creators["shade of aran casting blizzard"] = [](PlayerbotAI* ai) { return new ShadeOfAranCastingBlizzardTrigger(ai); };
            creators["shade of aran elementals out"] = [](PlayerbotAI* ai) { return new ShadeOfAranElementalsTrigger(ai); };
            creators["start big bad wolf fight"] = [](PlayerbotAI* ai) { return new BigBadWolfStartFightTrigger(ai); };
            creators["end big bad wolf fight"] = [](PlayerbotAI* ai) { return new BigBadWolfEndFightTrigger(ai); };
            creators["big bad wolf too close"] = [](PlayerbotAI* ai) { return new BigBadWolfTooCloseTrigger(ai); };

            creators["start prince malchezaar fight"] = [](PlayerbotAI* ai) { return new PrinceMalchezaarStartFightTrigger(ai); };
            creators["end prince malchezaar fight"] = [](PlayerbotAI* ai) { return new PrinceMalchezaarEndFightTrigger(ai); };
            creators["netherspite infernal too close"] = [](PlayerbotAI* ai) { return new NetherspiteInfernalTooCloseTrigger(ai); };
            creators["prince malchezaar too close"] = [](PlayerbotAI* ai) { return new PrinceMalchezaarTooCloseTrigger(ai); };

            creators["start four horseman fight"] = [](PlayerbotAI* ai) { return new FourHorsemanStartFightTrigger(ai); };
            creators["end four horseman fight"] = [](PlayerbotAI* ai) { return new FourHorsemanEndFightTrigger(ai); };
            creators["naxx frost protection potion ready"] = [](PlayerbotAI* ai) { return new NaxxFrostProtectionPotionReadyTrigger(ai); };
            creators["naxx shadow protection potion ready"] = [](PlayerbotAI* ai) { return new NaxxShadowProtectionPotionReadyTrigger(ai); };
            creators["naxx nature protection potion ready"] = [](PlayerbotAI* ai) { return new NaxxNatureProtectionPotionReadyTrigger(ai); };
            creators["naxx living poison too close"] = [](PlayerbotAI* ai) { return new NaxxLivingPoisonTooCloseTrigger(ai); };
            creators["start anubrekhan fight"] = [](PlayerbotAI* ai) { return new AnubRekhanStartFightTrigger(ai); };
            creators["end anubrekhan fight"] = [](PlayerbotAI* ai) { return new AnubRekhanEndFightTrigger(ai); };
            creators["start faerlina fight"] = [](PlayerbotAI* ai) { return new FaerlinaStartFightTrigger(ai); };
            creators["end faerlina fight"] = [](PlayerbotAI* ai) { return new FaerlinaEndFightTrigger(ai); };
            creators["start maexxna fight"] = [](PlayerbotAI* ai) { return new MaexxnaStartFightTrigger(ai); };
            creators["end maexxna fight"] = [](PlayerbotAI* ai) { return new MaexxnaEndFightTrigger(ai); };
            creators["start noth fight"] = [](PlayerbotAI* ai) { return new NothStartFightTrigger(ai); };
            creators["end noth fight"] = [](PlayerbotAI* ai) { return new NothEndFightTrigger(ai); };
            creators["start heigan fight"] = [](PlayerbotAI* ai) { return new HeiganStartFightTrigger(ai); };
            creators["end heigan fight"] = [](PlayerbotAI* ai) { return new HeiganEndFightTrigger(ai); };
            creators["start loatheb fight"] = [](PlayerbotAI* ai) { return new LoathebStartFightTrigger(ai); };
            creators["end loatheb fight"] = [](PlayerbotAI* ai) { return new LoathebEndFightTrigger(ai); };
            creators["start razuvious fight"] = [](PlayerbotAI* ai) { return new RazuviousStartFightTrigger(ai); };
            creators["end razuvious fight"] = [](PlayerbotAI* ai) { return new RazuviousEndFightTrigger(ai); };
            creators["start gothik fight"] = [](PlayerbotAI* ai) { return new GothikStartFightTrigger(ai); };
            creators["end gothik fight"] = [](PlayerbotAI* ai) { return new GothikEndFightTrigger(ai); };
            creators["start patchwerk fight"] = [](PlayerbotAI* ai) { return new PatchwerkStartFightTrigger(ai); };
            creators["end patchwerk fight"] = [](PlayerbotAI* ai) { return new PatchwerkEndFightTrigger(ai); };
            creators["start grobbulus fight"] = [](PlayerbotAI* ai) { return new GrobbulusStartFightTrigger(ai); };
            creators["end grobbulus fight"] = [](PlayerbotAI* ai) { return new GrobbulusEndFightTrigger(ai); };
            creators["start gluth fight"] = [](PlayerbotAI* ai) { return new GluthStartFightTrigger(ai); };
            creators["end gluth fight"] = [](PlayerbotAI* ai) { return new GluthEndFightTrigger(ai); };
            creators["start thaddius fight"] = [](PlayerbotAI* ai) { return new ThaddiusStartFightTrigger(ai); };
            creators["end thaddius fight"] = [](PlayerbotAI* ai) { return new ThaddiusEndFightTrigger(ai); };
            creators["start sapphiron fight"] = [](PlayerbotAI* ai) { return new SapphironStartFightTrigger(ai); };
            creators["end sapphiron fight"] = [](PlayerbotAI* ai) { return new SapphironEndFightTrigger(ai); };
            creators["start kelthuzad fight"] = [](PlayerbotAI* ai) { return new KelThuzadStartFightTrigger(ai); };
            creators["end kelthuzad fight"] = [](PlayerbotAI* ai) { return new KelThuzadEndFightTrigger(ai); };
            creators["anubrekhan locust swarm"] = [](PlayerbotAI* ai) { return new AnubRekhanLocustSwarmTrigger(ai); };
            creators["anubrekhan add control"] = [](PlayerbotAI* ai) { return new AnubRekhanAddControlTrigger(ai); };
            creators["anubrekhan impale spread"] = [](PlayerbotAI* ai) { return new AnubRekhanImpaleSpreadTrigger(ai); };
            creators["faerlina rain of fire"] = [](PlayerbotAI* ai) { return new FaerlinaRainOfFireTrigger(ai); };
            creators["faerlina worshipper control"] = [](PlayerbotAI* ai) { return new FaerlinaWorshipperControlTrigger(ai); };
            creators["faerlina follower focus"] = [](PlayerbotAI* ai) { return new FaerlinaFollowerFocusTrigger(ai); };
            creators["maexxna web spray prep"] = [](PlayerbotAI* ai) { return new MaexxnaWebSprayPrepTrigger(ai); };
            creators["maexxna web wrap focus"] = [](PlayerbotAI* ai) { return new MaexxnaWebWrapFocusTrigger(ai); };
            creators["maexxna spiderlings"] = [](PlayerbotAI* ai) { return new MaexxnaSpiderlingsTrigger(ai); };
            creators["noth decurse"] = [](PlayerbotAI* ai) { return new NothDecurseTrigger(ai); };
            creators["noth cripple dispel"] = [](PlayerbotAI* ai) { return new NothCrippleDispelTrigger(ai); };
            creators["noth blink threat hold"] = [](PlayerbotAI* ai) { return new NothBlinkThreatHoldTrigger(ai); };
            creators["noth add focus"] = [](PlayerbotAI* ai) { return new NothAddFocusTrigger(ai); };
            creators["heigan dance"] = [](PlayerbotAI* ai) { return new HeiganDanceTrigger(ai); };
            creators["heigan decrepit fever cleanse"] = [](PlayerbotAI* ai) { return new HeiganDecrepitFeverCleanseTrigger(ai); };
            creators["loatheb doom survival"] = [](PlayerbotAI* ai) { return new LoathebDoomSurvivalTrigger(ai); };
            creators["loatheb heal chain"] = [](PlayerbotAI* ai) { return new LoathebHealChainTrigger(ai); };
            creators["loatheb spore rotation"] = [](PlayerbotAI* ai) { return new LoathebSporeRotationTrigger(ai); };
            creators["razuvious understudy control"] = [](PlayerbotAI* ai) { return new RazuviousUnderstudyControlTrigger(ai); };
            creators["razuvious shout range"] = [](PlayerbotAI* ai) { return new RazuviousShoutRangeTrigger(ai); };
            creators["gothik side position"] = [](PlayerbotAI* ai) { return new GothikSidePositionTrigger(ai); };
            creators["gothik target select"] = [](PlayerbotAI* ai) { return new GothikTargetSelectTrigger(ai); };
            creators["four horseman position"] = [](PlayerbotAI* ai) { return new FourHorsemanPositionTrigger(ai); };
            creators["patchwerk hateful soak"] = [](PlayerbotAI* ai) { return new PatchwerkHatefulSoakTrigger(ai); };
            creators["grobbulus injection runout"] = [](PlayerbotAI* ai) { return new GrobbulusInjectionRunoutTrigger(ai); };
            creators["grobbulus wall kite"] = [](PlayerbotAI* ai) { return new GrobbulusWallKiteTrigger(ai); };
            creators["grobbulus raid behind"] = [](PlayerbotAI* ai) { return new GrobbulusRaidBehindTrigger(ai); };
            creators["gluth frenzy tranq"] = [](PlayerbotAI* ai) { return new GluthFrenzyTranqTrigger(ai); };
            creators["gluth mortal wound swap"] = [](PlayerbotAI* ai) { return new GluthMortalWoundSwapTrigger(ai); };
            creators["gluth decimate chow"] = [](PlayerbotAI* ai) { return new GluthDecimateChowTrigger(ai); };
            creators["gluth chow kite"] = [](PlayerbotAI* ai) { return new GluthChowKiteTrigger(ai); };
            creators["thaddius polarity position"] = [](PlayerbotAI* ai) { return new ThaddiusPolarityPositionTrigger(ai); };
            creators["thaddius ledge jump"] = [](PlayerbotAI* ai) { return new ThaddiusLedgeJumpTrigger(ai); };
            creators["thaddius phase1 split"] = [](PlayerbotAI* ai) { return new ThaddiusPhase1SplitTrigger(ai); };
            creators["sapphiron air iceblock los"] = [](PlayerbotAI* ai) { return new SapphironAirIceblockLosTrigger(ai); };
            creators["sapphiron decurse"] = [](PlayerbotAI* ai) { return new SapphironDecurseTrigger(ai); };
            creators["sapphiron blizzard dodge"] = [](PlayerbotAI* ai) { return new SapphironBlizzardDodgeTrigger(ai); };
            creators["sapphiron spread"] = [](PlayerbotAI* ai) { return new SapphironSpreadTrigger(ai); };
            creators["kelthuzad shadow fissure dodge"] = [](PlayerbotAI* ai) { return new KelThuzadShadowFissureDodgeTrigger(ai); };
            creators["kelthuzad frostbolt kick"] = [](PlayerbotAI* ai) { return new KelThuzadFrostboltKickTrigger(ai); };
            creators["kelthuzad frost blast heal"] = [](PlayerbotAI* ai) { return new KelThuzadFrostBlastHealTrigger(ai); };
            creators["kelthuzad mind control cc"] = [](PlayerbotAI* ai) { return new KelThuzadMindControlCcTrigger(ai); };
            creators["kelthuzad guardian shackle"] = [](PlayerbotAI* ai) { return new KelThuzadGuardianShackleTrigger(ai); };
            creators["kelthuzad phase1 position"] = [](PlayerbotAI* ai) { return new KelThuzadPhase1PositionTrigger(ai); };
            creators["kelthuzad spread"] = [](PlayerbotAI* ai) { return new KelThuzadSpreadTrigger(ai); };

            creators["start nethermancer sepethrea fight"] = [](PlayerbotAI* ai) { return new NethermancerSepethreaStartFightTrigger(ai); };
            creators["end nethermancer sepethrea fight"] = [](PlayerbotAI* ai) { return new NethermancerSepethreaEndFightTrigger(ai); };
            creators["raging flames too close"] = [](PlayerbotAI* ai) { return new RagingFlamesTooCloseTrigger(ai); };

            creators["specific creature too close"] = [](PlayerbotAI* ai) { return new CloseToSpecificCreaturesTrigger(ai, "specific creature too close", true); };
            creators["classic dungeon progress"] = [](PlayerbotAI* ai) { return new ClassicDungeonProgressTrigger(ai); };
            creators["classic dungeon combat"] = [](PlayerbotAI* ai) { return new ClassicDungeonCombatTrigger(ai); };

            // Scarlet Monastery triggers
            creators["enter scarlet monastery"] = [](PlayerbotAI* ai) { return new ScarletMonasteryEnterDungeonTrigger(ai); };
            creators["leave scarlet monastery"] = [](PlayerbotAI* ai) { return new ScarletMonasteryLeaveDungeonTrigger(ai); };
            creators["sm start thalnos"] = [](PlayerbotAI* ai) { return new SmStartThalnosTrigger(ai); };
            creators["sm end thalnos"] = [](PlayerbotAI* ai) { return new SmEndThalnosTrigger(ai); };
            creators["sm start loksey"] = [](PlayerbotAI* ai) { return new SmStartLokseyTrigger(ai); };
            creators["sm end loksey"] = [](PlayerbotAI* ai) { return new SmEndLokseyTrigger(ai); };
            creators["sm start doan"] = [](PlayerbotAI* ai) { return new SmStartDoanTrigger(ai); };
            creators["sm end doan"] = [](PlayerbotAI* ai) { return new SmEndDoanTrigger(ai); };
            creators["sm start herod"] = [](PlayerbotAI* ai) { return new SmStartHerodTrigger(ai); };
            creators["sm end herod"] = [](PlayerbotAI* ai) { return new SmEndHerodTrigger(ai); };
            creators["sm start fairbanks"] = [](PlayerbotAI* ai) { return new SmStartFairbanksTrigger(ai); };
            creators["sm end fairbanks"] = [](PlayerbotAI* ai) { return new SmEndFairbanksTrigger(ai); };
            creators["sm start cathedral"] = [](PlayerbotAI* ai) { return new SmStartCathedralTrigger(ai); };
            creators["sm end cathedral"] = [](PlayerbotAI* ai) { return new SmEndCathedralTrigger(ai); };
            creators["sm doan evade"] = [](PlayerbotAI* ai) { return new SmDoanEvadeTrigger(ai); };
            creators["sm doan restore pet"] = [](PlayerbotAI* ai) { return new SmDoanRestorePetTrigger(ai); };
            creators["sm doan dispel"] = [](PlayerbotAI* ai) { return new SmDoanDispelTrigger(ai); };
            creators["sm herod evade"] = [](PlayerbotAI* ai) { return new SmHerodEvadeTrigger(ai); };
            creators["sm herod restore pet"] = [](PlayerbotAI* ai) { return new SmHerodRestorePetTrigger(ai); };
            creators["sm fairbanks interrupt"] = [](PlayerbotAI* ai) { return new SmFairbanksInterruptTrigger(ai); };
            creators["sm fairbanks purge"] = [](PlayerbotAI* ai) { return new SmFairbanksPurgeTrigger(ai); };
            creators["sm fairbanks decurse"] = [](PlayerbotAI* ai) { return new SmFairbanksDecurseTrigger(ai); };
            creators["sm fairbanks dispel"] = [](PlayerbotAI* ai) { return new SmFairbanksDispelTrigger(ai); };
            creators["sm cathedral interrupt"] = [](PlayerbotAI* ai) { return new SmCathedralInterruptTrigger(ai); };
            creators["sm cathedral switch whitemane"] = [](PlayerbotAI* ai) { return new SmCathedralSwitchWhitemaneTrigger(ai); };
            creators["sm cathedral tank both"] = [](PlayerbotAI* ai) { return new SmCathedralTankBothTrigger(ai); };
            creators["sm cathedral purge"] = [](PlayerbotAI* ai) { return new SmCathedralPurgeTrigger(ai); };
            creators["sm cathedral dispel mc"] = [](PlayerbotAI* ai) { return new SmCathedralDispelMcTrigger(ai); };

            // Classic Mid-Tier Dungeon triggers (8 dungeons, 24 bosses)
            creators["enter shadowfang keep"] = [](PlayerbotAI* ai) { return new ShadowfangKeepEnterDungeonTrigger(ai); };
            creators["leave shadowfang keep"] = [](PlayerbotAI* ai) { return new ShadowfangKeepLeaveDungeonTrigger(ai); };
            creators["enter blackfathom deeps"] = [](PlayerbotAI* ai) { return new BlackfathomDeepsEnterDungeonTrigger(ai); };
            creators["leave blackfathom deeps"] = [](PlayerbotAI* ai) { return new BlackfathomDeepsLeaveDungeonTrigger(ai); };
            creators["enter gnomeregan"] = [](PlayerbotAI* ai) { return new GnomereganEnterDungeonTrigger(ai); };
            creators["leave gnomeregan"] = [](PlayerbotAI* ai) { return new GnomereganLeaveDungeonTrigger(ai); };
            creators["enter razorfen downs"] = [](PlayerbotAI* ai) { return new RazorfenDownsEnterDungeonTrigger(ai); };
            creators["leave razorfen downs"] = [](PlayerbotAI* ai) { return new RazorfenDownsLeaveDungeonTrigger(ai); };
            creators["enter uldaman"] = [](PlayerbotAI* ai) { return new UldamanEnterDungeonTrigger(ai); };
            creators["leave uldaman"] = [](PlayerbotAI* ai) { return new UldamanLeaveDungeonTrigger(ai); };
            creators["enter zulfarrak"] = [](PlayerbotAI* ai) { return new ZulFarrakEnterDungeonTrigger(ai); };
            creators["leave zulfarrak"] = [](PlayerbotAI* ai) { return new ZulFarrakLeaveDungeonTrigger(ai); };
            creators["enter maraudon"] = [](PlayerbotAI* ai) { return new MaraudonEnterDungeonTrigger(ai); };
            creators["leave maraudon"] = [](PlayerbotAI* ai) { return new MaraudonLeaveDungeonTrigger(ai); };
            creators["enter sunken temple"] = [](PlayerbotAI* ai) { return new SunkenTempleEnterDungeonTrigger(ai); };
            creators["leave sunken temple"] = [](PlayerbotAI* ai) { return new SunkenTempleLeaveDungeonTrigger(ai); };

            creators["sfk start arugal"] = [](PlayerbotAI* ai) { return new SfkStartArugalTrigger(ai); };
            creators["sfk end arugal"] = [](PlayerbotAI* ai) { return new SfkEndArugalTrigger(ai); };
            creators["sfk start nandos"] = [](PlayerbotAI* ai) { return new SfkStartNandosTrigger(ai); };
            creators["sfk end nandos"] = [](PlayerbotAI* ai) { return new SfkEndNandosTrigger(ai); };
            creators["sfk start odo"] = [](PlayerbotAI* ai) { return new SfkStartOdoTrigger(ai); };
            creators["sfk end odo"] = [](PlayerbotAI* ai) { return new SfkEndOdoTrigger(ai); };
            creators["sfk arugal decurse"] = [](PlayerbotAI* ai) { return new SfkArugalDecurseTrigger(ai); };
            creators["sfk arugal interrupt"] = [](PlayerbotAI* ai) { return new SfkArugalInterruptTrigger(ai); };
            creators["sfk arugal reposition"] = [](PlayerbotAI* ai) { return new SfkArugalRepositionTrigger(ai); };
            creators["sfk nandos worgs"] = [](PlayerbotAI* ai) { return new SfkNandosWorgsTrigger(ai); };
            creators["sfk odo rage"] = [](PlayerbotAI* ai) { return new SfkOdoRageTrigger(ai); };

            creators["bfd start kelris"] = [](PlayerbotAI* ai) { return new BfdStartKelrisTrigger(ai); };
            creators["bfd end kelris"] = [](PlayerbotAI* ai) { return new BfdEndKelrisTrigger(ai); };
            creators["bfd start akumai"] = [](PlayerbotAI* ai) { return new BfdStartAkumaiTrigger(ai); };
            creators["bfd end akumai"] = [](PlayerbotAI* ai) { return new BfdEndAkumaiTrigger(ai); };
            creators["bfd kelris interrupt"] = [](PlayerbotAI* ai) { return new BfdKelrisInterruptTrigger(ai); };
            creators["bfd kelris dispel"] = [](PlayerbotAI* ai) { return new BfdKelrisDispelTrigger(ai); };
            creators["bfd akumai poison"] = [](PlayerbotAI* ai) { return new BfdAkumaiPoisonTrigger(ai); };
            creators["bfd akumai flank"] = [](PlayerbotAI* ai) { return new BfdAkumaiFlankTrigger(ai); };

            creators["gnomer start electrocutioner"] = [](PlayerbotAI* ai) { return new GnomerStartElectrocutionerTrigger(ai); };
            creators["gnomer end electrocutioner"] = [](PlayerbotAI* ai) { return new GnomerEndElectrocutionerTrigger(ai); };
            creators["gnomer start pummeler"] = [](PlayerbotAI* ai) { return new GnomerStartPummelerTrigger(ai); };
            creators["gnomer end pummeler"] = [](PlayerbotAI* ai) { return new GnomerEndPummelerTrigger(ai); };
            creators["gnomer start thermaplugg"] = [](PlayerbotAI* ai) { return new GnomerStartThermapluggTrigger(ai); };
            creators["gnomer end thermaplugg"] = [](PlayerbotAI* ai) { return new GnomerEndThermapluggTrigger(ai); };
            creators["gnomer electrocutioner interrupt"] = [](PlayerbotAI* ai) { return new GnomerElectrocutionerInterruptTrigger(ai); };
            creators["gnomer electrocutioner spread"] = [](PlayerbotAI* ai) { return new GnomerElectrocutionerSpreadTrigger(ai); };
            creators["gnomer pummeler flank"] = [](PlayerbotAI* ai) { return new GnomerPummelerFlankTrigger(ai); };
            creators["gnomer thermaplugg bomb evade"] = [](PlayerbotAI* ai) { return new GnomerThermapluggBombEvadeTrigger(ai); };
            creators["gnomer thermaplugg bomb focus"] = [](PlayerbotAI* ai) { return new GnomerThermapluggBombFocusTrigger(ai); };
            creators["gnomer thermaplugg taunt"] = [](PlayerbotAI* ai) { return new GnomerThermapluggTauntTrigger(ai); };

            creators["rfd start amnennar"] = [](PlayerbotAI* ai) { return new RfdStartAmnennarTrigger(ai); };
            creators["rfd end amnennar"] = [](PlayerbotAI* ai) { return new RfdEndAmnennarTrigger(ai); };
            creators["rfd start plaguemaw"] = [](PlayerbotAI* ai) { return new RfdStartPlaguemawTrigger(ai); };
            creators["rfd end plaguemaw"] = [](PlayerbotAI* ai) { return new RfdEndPlaguemawTrigger(ai); };
            creators["rfd start mordresh"] = [](PlayerbotAI* ai) { return new RfdStartMordreshTrigger(ai); };
            creators["rfd end mordresh"] = [](PlayerbotAI* ai) { return new RfdEndMordreshTrigger(ai); };
            creators["rfd amnennar interrupt"] = [](PlayerbotAI* ai) { return new RfdAmnennarInterruptTrigger(ai); };
            creators["rfd amnennar spectres"] = [](PlayerbotAI* ai) { return new RfdAmnennarSpectresTrigger(ai); };
            creators["rfd amnennar dispel"] = [](PlayerbotAI* ai) { return new RfdAmnennarDispelTrigger(ai); };
            creators["rfd plaguemaw disease"] = [](PlayerbotAI* ai) { return new RfdPlaguemawDiseaseTrigger(ai); };
            creators["rfd mordresh interrupt"] = [](PlayerbotAI* ai) { return new RfdMordreshInterruptTrigger(ai); };

            creators["uld start archaedas"] = [](PlayerbotAI* ai) { return new UldStartArchaedasTrigger(ai); };
            creators["uld end archaedas"] = [](PlayerbotAI* ai) { return new UldEndArchaedasTrigger(ai); };
            creators["uld start ironaya"] = [](PlayerbotAI* ai) { return new UldStartIronayaTrigger(ai); };
            creators["uld end ironaya"] = [](PlayerbotAI* ai) { return new UldEndIronayaTrigger(ai); };
            creators["uld start stone keeper"] = [](PlayerbotAI* ai) { return new UldStartStoneKeeperTrigger(ai); };
            creators["uld end stone keeper"] = [](PlayerbotAI* ai) { return new UldEndStoneKeeperTrigger(ai); };
            creators["uld archaedas adds"] = [](PlayerbotAI* ai) { return new UldArchaedasAddsTrigger(ai); };
            creators["uld ironaya flank taunt"] = [](PlayerbotAI* ai) { return new UldIronayaFlankTauntTrigger(ai); };
            creators["uld stone keeper evade"] = [](PlayerbotAI* ai) { return new UldStoneKeeperEvadeTrigger(ai); };

            creators["zf start zumrah"] = [](PlayerbotAI* ai) { return new ZfStartZumrahTrigger(ai); };
            creators["zf end zumrah"] = [](PlayerbotAI* ai) { return new ZfEndZumrahTrigger(ai); };
            creators["zf start gahzrilla"] = [](PlayerbotAI* ai) { return new ZfStartGahzrillaTrigger(ai); };
            creators["zf end gahzrilla"] = [](PlayerbotAI* ai) { return new ZfEndGahzrillaTrigger(ai); };
            creators["zf start antusul"] = [](PlayerbotAI* ai) { return new ZfStartAntusulTrigger(ai); };
            creators["zf end antusul"] = [](PlayerbotAI* ai) { return new ZfEndAntusulTrigger(ai); };
            creators["zf start ukorz"] = [](PlayerbotAI* ai) { return new ZfStartUkorzTrigger(ai); };
            creators["zf end ukorz"] = [](PlayerbotAI* ai) { return new ZfEndUkorzTrigger(ai); };
            creators["zf zumrah interrupt"] = [](PlayerbotAI* ai) { return new ZfZumrahInterruptTrigger(ai); };
            creators["zf zumrah ward adds"] = [](PlayerbotAI* ai) { return new ZfZumrahWardAddsTrigger(ai); };
            creators["zf gahzrilla dispel"] = [](PlayerbotAI* ai) { return new ZfGahzrillaDispelTrigger(ai); };
            creators["zf gahzrilla taunt"] = [](PlayerbotAI* ai) { return new ZfGahzrillaTauntTrigger(ai); };
            creators["zf antusul interrupt"] = [](PlayerbotAI* ai) { return new ZfAntusulInterruptTrigger(ai); };
            creators["zf antusul totems adds"] = [](PlayerbotAI* ai) { return new ZfAntusulTotemsAddsTrigger(ai); };
            creators["zf ukorz adds flank"] = [](PlayerbotAI* ai) { return new ZfUkorzAddsFlankTrigger(ai); };

            creators["mara start princess"] = [](PlayerbotAI* ai) { return new MaraStartPrincessTrigger(ai); };
            creators["mara end princess"] = [](PlayerbotAI* ai) { return new MaraEndPrincessTrigger(ai); };
            creators["mara start noxxion"] = [](PlayerbotAI* ai) { return new MaraStartNoxxionTrigger(ai); };
            creators["mara end noxxion"] = [](PlayerbotAI* ai) { return new MaraEndNoxxionTrigger(ai); };
            creators["mara start celebras"] = [](PlayerbotAI* ai) { return new MaraStartCelebrasTrigger(ai); };
            creators["mara end celebras"] = [](PlayerbotAI* ai) { return new MaraEndCelebrasTrigger(ai); };
            creators["mara start gizlock"] = [](PlayerbotAI* ai) { return new MaraStartGizlockTrigger(ai); };
            creators["mara end gizlock"] = [](PlayerbotAI* ai) { return new MaraEndGizlockTrigger(ai); };
            creators["mara start landslide"] = [](PlayerbotAI* ai) { return new MaraStartLandslideTrigger(ai); };
            creators["mara end landslide"] = [](PlayerbotAI* ai) { return new MaraEndLandslideTrigger(ai); };
            creators["mara princess evade"] = [](PlayerbotAI* ai) { return new MaraPrincessEvadeTrigger(ai); };
            creators["mara princess fear"] = [](PlayerbotAI* ai) { return new MaraPrincessFearTrigger(ai); };
            creators["mara princess taunt"] = [](PlayerbotAI* ai) { return new MaraPrincessTauntTrigger(ai); };
            creators["mara noxxion spawns"] = [](PlayerbotAI* ai) { return new MaraNoxxionSpawnsTrigger(ai); };
            creators["mara noxxion poison"] = [](PlayerbotAI* ai) { return new MaraNoxxionPoisonTrigger(ai); };
            creators["mara celebras interrupt"] = [](PlayerbotAI* ai) { return new MaraCelebrasInterruptTrigger(ai); };
            creators["mara celebras adds"] = [](PlayerbotAI* ai) { return new MaraCelebrasAddsTrigger(ai); };
            creators["mara celebras dispel"] = [](PlayerbotAI* ai) { return new MaraCelebrasDispelTrigger(ai); };
            creators["mara gizlock flank spread"] = [](PlayerbotAI* ai) { return new MaraGizlockFlankSpreadTrigger(ai); };
            creators["mara landslide adds taunt"] = [](PlayerbotAI* ai) { return new MaraLandslideAddsTauntTrigger(ai); };

            creators["st start eranikus"] = [](PlayerbotAI* ai) { return new StStartEranikusTrigger(ai); };
            creators["st end eranikus"] = [](PlayerbotAI* ai) { return new StEndEranikusTrigger(ai); };
            creators["st start jammalan"] = [](PlayerbotAI* ai) { return new StStartJammalanTrigger(ai); };
            creators["st end jammalan"] = [](PlayerbotAI* ai) { return new StEndJammalanTrigger(ai); };
            creators["st start drakes"] = [](PlayerbotAI* ai) { return new StStartDrakesTrigger(ai); };
            creators["st end drakes"] = [](PlayerbotAI* ai) { return new StEndDrakesTrigger(ai); };
            creators["st eranikus dispel"] = [](PlayerbotAI* ai) { return new StEranikusDispelTrigger(ai); };
            creators["st eranikus flank taunt"] = [](PlayerbotAI* ai) { return new StEranikusFlankTauntTrigger(ai); };
            creators["st jammalan interrupt"] = [](PlayerbotAI* ai) { return new StJammalanInterruptTrigger(ai); };
            creators["st jammalan totem ogom"] = [](PlayerbotAI* ai) { return new StJammalanTotemOgomTrigger(ai); };
            creators["st jammalan dispel hex"] = [](PlayerbotAI* ai) { return new StJammalanDispelHexTrigger(ai); };
            creators["st drakes flank taunt"] = [](PlayerbotAI* ai) { return new StDrakesFlankTauntTrigger(ai); };

            // Classic High-Tier Endgame Dungeon triggers (5 dungeons, 45 boss strategies)
            creators["enter blackrock depths"] = [](PlayerbotAI* ai) { return new BlackrockDepthsEnterDungeonTrigger(ai); };
            creators["leave blackrock depths"] = [](PlayerbotAI* ai) { return new BlackrockDepthsLeaveDungeonTrigger(ai); };
            creators["enter blackrock spire"] = [](PlayerbotAI* ai) { return new BlackrockSpireEnterDungeonTrigger(ai); };
            creators["leave blackrock spire"] = [](PlayerbotAI* ai) { return new BlackrockSpireLeaveDungeonTrigger(ai); };
            creators["enter dire maul"] = [](PlayerbotAI* ai) { return new DireMaulEnterDungeonTrigger(ai); };
            creators["leave dire maul"] = [](PlayerbotAI* ai) { return new DireMaulLeaveDungeonTrigger(ai); };
            creators["enter scholomance"] = [](PlayerbotAI* ai) { return new ScholomanceEnterDungeonTrigger(ai); };
            creators["leave scholomance"] = [](PlayerbotAI* ai) { return new ScholomanceLeaveDungeonTrigger(ai); };
            creators["enter stratholme"] = [](PlayerbotAI* ai) { return new StratholmeEnterDungeonTrigger(ai); };
            creators["leave stratholme"] = [](PlayerbotAI* ai) { return new StratholmeLeaveDungeonTrigger(ai); };

            creators["brd start emperor"] = [](PlayerbotAI* ai) { return new BrdStartEmperorTrigger(ai); };
            creators["brd end emperor"] = [](PlayerbotAI* ai) { return new BrdEndEmperorTrigger(ai); };
            creators["brd start flamelash"] = [](PlayerbotAI* ai) { return new BrdStartFlamelashTrigger(ai); };
            creators["brd end flamelash"] = [](PlayerbotAI* ai) { return new BrdEndFlamelashTrigger(ai); };
            creators["brd start angerforge"] = [](PlayerbotAI* ai) { return new BrdStartAngerforgeTrigger(ai); };
            creators["brd end angerforge"] = [](PlayerbotAI* ai) { return new BrdEndAngerforgeTrigger(ai); };
            creators["brd start baelgar"] = [](PlayerbotAI* ai) { return new BrdStartBaelgarTrigger(ai); };
            creators["brd end baelgar"] = [](PlayerbotAI* ai) { return new BrdEndBaelgarTrigger(ai); };
            creators["brd start loregrain"] = [](PlayerbotAI* ai) { return new BrdStartLoregrainTrigger(ai); };
            creators["brd end loregrain"] = [](PlayerbotAI* ai) { return new BrdEndLoregrainTrigger(ai); };
            creators["brd start gerstahn"] = [](PlayerbotAI* ai) { return new BrdStartGerstahnTrigger(ai); };
            creators["brd end gerstahn"] = [](PlayerbotAI* ai) { return new BrdEndGerstahnTrigger(ai); };
            creators["brd start incendius"] = [](PlayerbotAI* ai) { return new BrdStartIncendiusTrigger(ai); };
            creators["brd end incendius"] = [](PlayerbotAI* ai) { return new BrdEndIncendiusTrigger(ai); };
            creators["brd start darkvire magmus"] = [](PlayerbotAI* ai) { return new BrdStartDarkvireMagmusTrigger(ai); };
            creators["brd end darkvire magmus"] = [](PlayerbotAI* ai) { return new BrdEndDarkvireMagmusTrigger(ai); };
            creators["brd emperor interrupt purge"] = [](PlayerbotAI* ai) { return new BrdEmperorInterruptPurgeTrigger(ai); };
            creators["brd emperor focus"] = [](PlayerbotAI* ai) { return new BrdEmperorFocusTrigger(ai); };
            creators["brd flamelash spirits"] = [](PlayerbotAI* ai) { return new BrdFlamelashSpiritsTrigger(ai); };
            creators["brd angerforge adds"] = [](PlayerbotAI* ai) { return new BrdAngerforgeAddsTrigger(ai); };
            creators["brd baelgar adds"] = [](PlayerbotAI* ai) { return new BrdBaelgarAddsTrigger(ai); };
            creators["brd loregrain mechanics"] = [](PlayerbotAI* ai) { return new BrdLoregrainMechanicsTrigger(ai); };
            creators["brd gerstahn mechanics"] = [](PlayerbotAI* ai) { return new BrdGerstahnMechanicsTrigger(ai); };
            creators["brd incendius mechanics"] = [](PlayerbotAI* ai) { return new BrdIncendiusMechanicsTrigger(ai); };
            creators["brd darkvire magmus mechanics"] = [](PlayerbotAI* ai) { return new BrdDarkvireMagmusMechanicsTrigger(ai); };

            creators["brs start drakkisath"] = [](PlayerbotAI* ai) { return new BrsStartDrakkisathTrigger(ai); };
            creators["brs end drakkisath"] = [](PlayerbotAI* ai) { return new BrsEndDrakkisathTrigger(ai); };
            creators["brs start rend gyth"] = [](PlayerbotAI* ai) { return new BrsStartRendGythTrigger(ai); };
            creators["brs end rend gyth"] = [](PlayerbotAI* ai) { return new BrsEndRendGythTrigger(ai); };
            creators["brs start beast"] = [](PlayerbotAI* ai) { return new BrsStartBeastTrigger(ai); };
            creators["brs end beast"] = [](PlayerbotAI* ai) { return new BrsEndBeastTrigger(ai); };
            creators["brs start emberseer"] = [](PlayerbotAI* ai) { return new BrsStartEmberseerTrigger(ai); };
            creators["brs end emberseer"] = [](PlayerbotAI* ai) { return new BrsEndEmberseerTrigger(ai); };
            creators["brs start wyrmthalak"] = [](PlayerbotAI* ai) { return new BrsStartWyrmthalakTrigger(ai); };
            creators["brs end wyrmthalak"] = [](PlayerbotAI* ai) { return new BrsEndWyrmthalakTrigger(ai); };
            creators["brs start smolderweb"] = [](PlayerbotAI* ai) { return new BrsStartSmolderwebTrigger(ai); };
            creators["brs end smolderweb"] = [](PlayerbotAI* ai) { return new BrsEndSmolderwebTrigger(ai); };
            creators["brs start voshgajin"] = [](PlayerbotAI* ai) { return new BrsStartVoshgajinTrigger(ai); };
            creators["brs end voshgajin"] = [](PlayerbotAI* ai) { return new BrsEndVoshgajinTrigger(ai); };
            creators["brs start voone"] = [](PlayerbotAI* ai) { return new BrsStartVooneTrigger(ai); };
            creators["brs end voone"] = [](PlayerbotAI* ai) { return new BrsEndVooneTrigger(ai); };
            creators["brs start omokk"] = [](PlayerbotAI* ai) { return new BrsStartOmokkTrigger(ai); };
            creators["brs end omokk"] = [](PlayerbotAI* ai) { return new BrsEndOmokkTrigger(ai); };
            creators["brs drakkisath conflag taunt"] = [](PlayerbotAI* ai) { return new BrsDrakkisathConflagTauntTrigger(ai); };
            creators["brs drakkisath guards"] = [](PlayerbotAI* ai) { return new BrsDrakkisathGuardsTrigger(ai); };
            creators["brs drakkisath flank"] = [](PlayerbotAI* ai) { return new BrsDrakkisathFlankTrigger(ai); };
            creators["brs rend evade"] = [](PlayerbotAI* ai) { return new BrsRendEvadeTrigger(ai); };
            creators["brs rend dispel flank taunt"] = [](PlayerbotAI* ai) { return new BrsRendDispelFlankTauntTrigger(ai); };
            creators["brs beast fear dispel taunt"] = [](PlayerbotAI* ai) { return new BrsBeastFearDispelTauntTrigger(ai); };
            creators["brs emberseer mechanics"] = [](PlayerbotAI* ai) { return new BrsEmberseerMechanicsTrigger(ai); };
            creators["brs wyrmthalak adds flank taunt"] = [](PlayerbotAI* ai) { return new BrsWyrmthalakAddsFlankTauntTrigger(ai); };
            creators["brs smolderweb cleanse"] = [](PlayerbotAI* ai) { return new BrsSmolderwebCleanseTrigger(ai); };
            creators["brs voshgajin dispel"] = [](PlayerbotAI* ai) { return new BrsVoshgajinDispelTrigger(ai); };
            creators["brs voone flank taunt"] = [](PlayerbotAI* ai) { return new BrsVooneFlankTauntTrigger(ai); };
            creators["brs omokk taunt frenzy"] = [](PlayerbotAI* ai) { return new BrsOmokkTauntFrenzyTrigger(ai); };

            creators["dm start alzzin"] = [](PlayerbotAI* ai) { return new DmStartAlzzinTrigger(ai); };
            creators["dm end alzzin"] = [](PlayerbotAI* ai) { return new DmEndAlzzinTrigger(ai); };
            creators["dm start hydrospawn"] = [](PlayerbotAI* ai) { return new DmStartHydrospawnTrigger(ai); };
            creators["dm end hydrospawn"] = [](PlayerbotAI* ai) { return new DmEndHydrospawnTrigger(ai); };
            creators["dm start zevrim"] = [](PlayerbotAI* ai) { return new DmStartZevrimTrigger(ai); };
            creators["dm end zevrim"] = [](PlayerbotAI* ai) { return new DmEndZevrimTrigger(ai); };
            creators["dm start lethtendris"] = [](PlayerbotAI* ai) { return new DmStartLethtendrisTrigger(ai); };
            creators["dm end lethtendris"] = [](PlayerbotAI* ai) { return new DmEndLethtendrisTrigger(ai); };
            creators["dm start tendris"] = [](PlayerbotAI* ai) { return new DmStartTendrisTrigger(ai); };
            creators["dm end tendris"] = [](PlayerbotAI* ai) { return new DmEndTendrisTrigger(ai); };
            creators["dm start immolthar"] = [](PlayerbotAI* ai) { return new DmStartImmoltharTrigger(ai); };
            creators["dm end immolthar"] = [](PlayerbotAI* ai) { return new DmEndImmoltharTrigger(ai); };
            creators["dm start tortheldrin"] = [](PlayerbotAI* ai) { return new DmStartTortheldrinTrigger(ai); };
            creators["dm end tortheldrin"] = [](PlayerbotAI* ai) { return new DmEndTortheldrinTrigger(ai); };
            creators["dm start kalendris"] = [](PlayerbotAI* ai) { return new DmStartKalendrisTrigger(ai); };
            creators["dm end kalendris"] = [](PlayerbotAI* ai) { return new DmEndKalendrisTrigger(ai); };
            creators["dm start gordok"] = [](PlayerbotAI* ai) { return new DmStartGordokTrigger(ai); };
            creators["dm end gordok"] = [](PlayerbotAI* ai) { return new DmEndGordokTrigger(ai); };
            creators["dm start kromcrush"] = [](PlayerbotAI* ai) { return new DmStartKromcrushTrigger(ai); };
            creators["dm end kromcrush"] = [](PlayerbotAI* ai) { return new DmEndKromcrushTrigger(ai); };
            creators["dm start guards"] = [](PlayerbotAI* ai) { return new DmStartGuardsTrigger(ai); };
            creators["dm end guards"] = [](PlayerbotAI* ai) { return new DmEndGuardsTrigger(ai); };
            creators["dm alzzin interrupt purge"] = [](PlayerbotAI* ai) { return new DmAlzzinInterruptPurgeTrigger(ai); };
            creators["dm alzzin minions taunt"] = [](PlayerbotAI* ai) { return new DmAlzzinMinionsTauntTrigger(ai); };
            creators["dm hydrospawn adds dispel taunt"] = [](PlayerbotAI* ai) { return new DmHydrospawnAddsDispelTauntTrigger(ai); };
            creators["dm zevrim mechanics"] = [](PlayerbotAI* ai) { return new DmZevrimMechanicsTrigger(ai); };
            creators["dm lethtendris mechanics"] = [](PlayerbotAI* ai) { return new DmLethtendrisMechanicsTrigger(ai); };
            creators["dm tendris adds taunt"] = [](PlayerbotAI* ai) { return new DmTendrisAddsTauntTrigger(ai); };
            creators["dm immolthar eye"] = [](PlayerbotAI* ai) { return new DmImmoltharEyeTrigger(ai); };
            creators["dm immolthar disease frenzy"] = [](PlayerbotAI* ai) { return new DmImmoltharDiseaseFrenzyTrigger(ai); };
            creators["dm tortheldrin taunt"] = [](PlayerbotAI* ai) { return new DmTortheldrinTauntTrigger(ai); };
            creators["dm kalendris mechanics"] = [](PlayerbotAI* ai) { return new DmKalendrisMechanicsTrigger(ai); };
            creators["dm gordok chorush"] = [](PlayerbotAI* ai) { return new DmGordokChorushTrigger(ai); };
            creators["dm gordok flank taunt"] = [](PlayerbotAI* ai) { return new DmGordokFlankTauntTrigger(ai); };
            creators["dm kromcrush adds fear flank"] = [](PlayerbotAI* ai) { return new DmKromcrushAddsFearFlankTrigger(ai); };
            creators["dm guards taunt frenzy"] = [](PlayerbotAI* ai) { return new DmGuardsTauntFrenzyTrigger(ai); };

            creators["scholo start jandice"] = [](PlayerbotAI* ai) { return new ScholoStartJandiceTrigger(ai); };
            creators["scholo end jandice"] = [](PlayerbotAI* ai) { return new ScholoEndJandiceTrigger(ai); };
            creators["scholo start ras"] = [](PlayerbotAI* ai) { return new ScholoStartRasTrigger(ai); };
            creators["scholo end ras"] = [](PlayerbotAI* ai) { return new ScholoEndRasTrigger(ai); };
            creators["scholo start rattlegore"] = [](PlayerbotAI* ai) { return new ScholoStartRattlegoreTrigger(ai); };
            creators["scholo end rattlegore"] = [](PlayerbotAI* ai) { return new ScholoEndRattlegoreTrigger(ai); };
            creators["scholo start kirtonos"] = [](PlayerbotAI* ai) { return new ScholoStartKirtonosTrigger(ai); };
            creators["scholo end kirtonos"] = [](PlayerbotAI* ai) { return new ScholoEndKirtonosTrigger(ai); };
            creators["scholo start vectus marduk"] = [](PlayerbotAI* ai) { return new ScholoStartVectusMardukTrigger(ai); };
            creators["scholo end vectus marduk"] = [](PlayerbotAI* ai) { return new ScholoEndVectusMardukTrigger(ai); };
            creators["scholo start minibosses"] = [](PlayerbotAI* ai) { return new ScholoStartMinibossesTrigger(ai); };
            creators["scholo end minibosses"] = [](PlayerbotAI* ai) { return new ScholoEndMinibossesTrigger(ai); };
            creators["scholo start gandling"] = [](PlayerbotAI* ai) { return new ScholoStartGandlingTrigger(ai); };
            creators["scholo end gandling"] = [](PlayerbotAI* ai) { return new ScholoEndGandlingTrigger(ai); };
            creators["scholo jandice illusions"] = [](PlayerbotAI* ai) { return new ScholoJandiceIllusionsTrigger(ai); };
            creators["scholo ras interrupt purge dispel"] = [](PlayerbotAI* ai) { return new ScholoRasInterruptPurgeDispelTrigger(ai); };
            creators["scholo ras taunt"] = [](PlayerbotAI* ai) { return new ScholoRasTauntTrigger(ai); };
            creators["scholo rattlegore taunt"] = [](PlayerbotAI* ai) { return new ScholoRattlegoreTauntTrigger(ai); };
            creators["scholo kirtonos mechanics"] = [](PlayerbotAI* ai) { return new ScholoKirtonosMechanicsTrigger(ai); };
            creators["scholo vectus marduk mechanics"] = [](PlayerbotAI* ai) { return new ScholoVectusMardukMechanicsTrigger(ai); };
            creators["scholo minibosses mechanics"] = [](PlayerbotAI* ai) { return new ScholoMinibossesMechanicsTrigger(ai); };
            creators["scholo gandling mechanics"] = [](PlayerbotAI* ai) { return new ScholoGandlingMechanicsTrigger(ai); };

            creators["strat start anastari"] = [](PlayerbotAI* ai) { return new StratStartAnastariTrigger(ai); };
            creators["strat end anastari"] = [](PlayerbotAI* ai) { return new StratEndAnastariTrigger(ai); };
            creators["strat start balnazzar"] = [](PlayerbotAI* ai) { return new StratStartBalnazzarTrigger(ai); };
            creators["strat end balnazzar"] = [](PlayerbotAI* ai) { return new StratEndBalnazzarTrigger(ai); };
            creators["strat start willey"] = [](PlayerbotAI* ai) { return new StratStartWilleyTrigger(ai); };
            creators["strat end willey"] = [](PlayerbotAI* ai) { return new StratEndWilleyTrigger(ai); };
            creators["strat start ramstein"] = [](PlayerbotAI* ai) { return new StratStartRamsteinTrigger(ai); };
            creators["strat end ramstein"] = [](PlayerbotAI* ai) { return new StratEndRamsteinTrigger(ai); };
            creators["strat start rivendare"] = [](PlayerbotAI* ai) { return new StratStartRivendareTrigger(ai); };
            creators["strat end rivendare"] = [](PlayerbotAI* ai) { return new StratEndRivendareTrigger(ai); };
            creators["strat start maleki"] = [](PlayerbotAI* ai) { return new StratStartMalekiTrigger(ai); };
            creators["strat end maleki"] = [](PlayerbotAI* ai) { return new StratEndMalekiTrigger(ai); };
            creators["strat start nerubenkan"] = [](PlayerbotAI* ai) { return new StratStartNerubenkanTrigger(ai); };
            creators["strat end nerubenkan"] = [](PlayerbotAI* ai) { return new StratEndNerubenkanTrigger(ai); };
            creators["strat start barthilas"] = [](PlayerbotAI* ai) { return new StratStartBarthilasTrigger(ai); };
            creators["strat end barthilas"] = [](PlayerbotAI* ai) { return new StratEndBarthilasTrigger(ai); };
            creators["strat start galford"] = [](PlayerbotAI* ai) { return new StratStartGalfordTrigger(ai); };
            creators["strat end galford"] = [](PlayerbotAI* ai) { return new StratEndGalfordTrigger(ai); };
            creators["strat start forresten timmy"] = [](PlayerbotAI* ai) { return new StratStartForrestenTimmyTrigger(ai); };
            creators["strat end forresten timmy"] = [](PlayerbotAI* ai) { return new StratEndForrestenTimmyTrigger(ai); };
            creators["strat anastari possess"] = [](PlayerbotAI* ai) { return new StratAnastariPossessTrigger(ai); };
            creators["strat anastari dispel interrupt"] = [](PlayerbotAI* ai) { return new StratAnastariDispelInterruptTrigger(ai); };
            creators["strat balnazzar mechanics"] = [](PlayerbotAI* ai) { return new StratBalnazzarMechanicsTrigger(ai); };
            creators["strat willey riflemen taunt"] = [](PlayerbotAI* ai) { return new StratWilleyRiflemenTauntTrigger(ai); };
            creators["strat ramstein taunt"] = [](PlayerbotAI* ai) { return new StratRamsteinTauntTrigger(ai); };
            creators["strat rivendare skeletons"] = [](PlayerbotAI* ai) { return new StratRivendareSkeletonsTrigger(ai); };
            creators["strat rivendare flank"] = [](PlayerbotAI* ai) { return new StratRivendareFlankTrigger(ai); };
            creators["strat maleki interrupt taunt"] = [](PlayerbotAI* ai) { return new StratMalekiInterruptTauntTrigger(ai); };
            creators["strat nerubenkan scarabs"] = [](PlayerbotAI* ai) { return new StratNerubenkanScarabsTrigger(ai); };
            creators["strat barthilas flank taunt"] = [](PlayerbotAI* ai) { return new StratBarthilasFlankTauntTrigger(ai); };
            creators["strat galford mechanics"] = [](PlayerbotAI* ai) { return new StratGalfordMechanicsTrigger(ai); };
            creators["strat forresten timmy mechanics"] = [](PlayerbotAI* ai) { return new StratForrestenTimmyMechanicsTrigger(ai); };

            // Classic Low-Tier 5-Man Dungeon Triggers
            creators["enter ragefire chasm"] = [](PlayerbotAI* ai) { return new RagefireChasmEnterDungeonTrigger(ai); };
            creators["leave ragefire chasm"] = [](PlayerbotAI* ai) { return new RagefireChasmLeaveDungeonTrigger(ai); };
            creators["enter deadmines"] = [](PlayerbotAI* ai) { return new DeadminesEnterDungeonTrigger(ai); };
            creators["leave deadmines"] = [](PlayerbotAI* ai) { return new DeadminesLeaveDungeonTrigger(ai); };
            creators["enter wailing caverns"] = [](PlayerbotAI* ai) { return new WailingCavernsEnterDungeonTrigger(ai); };
            creators["leave wailing caverns"] = [](PlayerbotAI* ai) { return new WailingCavernsLeaveDungeonTrigger(ai); };
            creators["enter stockade"] = [](PlayerbotAI* ai) { return new StockadeEnterDungeonTrigger(ai); };
            creators["leave stockade"] = [](PlayerbotAI* ai) { return new StockadeLeaveDungeonTrigger(ai); };
            creators["enter razorfen kraul"] = [](PlayerbotAI* ai) { return new RazorfenKraulEnterDungeonTrigger(ai); };
            creators["leave razorfen kraul"] = [](PlayerbotAI* ai) { return new RazorfenKraulLeaveDungeonTrigger(ai); };

            // 1. Ragefire Chasm
            creators["rfc start taragaman"] = [](PlayerbotAI* ai) { return new RfcStartTaragamanTrigger(ai); };
            creators["rfc end taragaman"] = [](PlayerbotAI* ai) { return new RfcEndTaragamanTrigger(ai); };
            creators["rfc start jergosh"] = [](PlayerbotAI* ai) { return new RfcStartJergoshTrigger(ai); };
            creators["rfc end jergosh"] = [](PlayerbotAI* ai) { return new RfcEndJergoshTrigger(ai); };
            creators["rfc taragaman taunt"] = [](PlayerbotAI* ai) { return new RfcTaragamanTauntTrigger(ai); };
            creators["rfc taragaman position"] = [](PlayerbotAI* ai) { return new RfcTaragamanPositionTrigger(ai); };
            creators["rfc jergosh interrupt"] = [](PlayerbotAI* ai) { return new RfcJergoshInterruptTrigger(ai); };
            creators["rfc jergosh cleanse"] = [](PlayerbotAI* ai) { return new RfcJergoshCleanseTrigger(ai); };

            // 2. The Deadmines
            creators["deadm start rhahkzor"] = [](PlayerbotAI* ai) { return new DeadmStartRhahkzorTrigger(ai); };
            creators["deadm end rhahkzor"] = [](PlayerbotAI* ai) { return new DeadmEndRhahkzorTrigger(ai); };
            creators["deadm start sneed"] = [](PlayerbotAI* ai) { return new DeadmStartSneedTrigger(ai); };
            creators["deadm end sneed"] = [](PlayerbotAI* ai) { return new DeadmEndSneedTrigger(ai); };
            creators["deadm start smite"] = [](PlayerbotAI* ai) { return new DeadmStartSmiteTrigger(ai); };
            creators["deadm end smite"] = [](PlayerbotAI* ai) { return new DeadmEndSmiteTrigger(ai); };
            creators["deadm start greenskin"] = [](PlayerbotAI* ai) { return new DeadmStartGreenskinTrigger(ai); };
            creators["deadm end greenskin"] = [](PlayerbotAI* ai) { return new DeadmEndGreenskinTrigger(ai); };
            creators["deadm start vancleef"] = [](PlayerbotAI* ai) { return new DeadmStartVanCleefTrigger(ai); };
            creators["deadm end vancleef"] = [](PlayerbotAI* ai) { return new DeadmEndVanCleefTrigger(ai); };
            creators["deadm rhahkzor interrupt"] = [](PlayerbotAI* ai) { return new DeadmRhahkzorInterruptTrigger(ai); };
            creators["deadm rhahkzor tank"] = [](PlayerbotAI* ai) { return new DeadmRhahkzorTankTrigger(ai); };
            creators["deadm sneed fear dispel"] = [](PlayerbotAI* ai) { return new DeadmSneedFearDispelTrigger(ai); };
            creators["deadm sneed eject"] = [](PlayerbotAI* ai) { return new DeadmSneedEjectTrigger(ai); };
            creators["deadm smite reacquire"] = [](PlayerbotAI* ai) { return new DeadmSmiteReacquireTrigger(ai); };
            creators["deadm greenskin interrupt"] = [](PlayerbotAI* ai) { return new DeadmGreenskinInterruptTrigger(ai); };
            creators["deadm greenskin mechanics"] = [](PlayerbotAI* ai) { return new DeadmGreenskinMechanicsTrigger(ai); };
            creators["deadm vancleef adds"] = [](PlayerbotAI* ai) { return new DeadmVanCleefAddsTrigger(ai); };

            // 3. Wailing Caverns
            creators["wc start fanglords"] = [](PlayerbotAI* ai) { return new WcStartFanglordsTrigger(ai); };
            creators["wc end fanglords"] = [](PlayerbotAI* ai) { return new WcEndFanglordsTrigger(ai); };
            creators["wc start verdan"] = [](PlayerbotAI* ai) { return new WcStartVerdanTrigger(ai); };
            creators["wc end verdan"] = [](PlayerbotAI* ai) { return new WcEndVerdanTrigger(ai); };
            creators["wc start mutanus"] = [](PlayerbotAI* ai) { return new WcStartMutanusTrigger(ai); };
            creators["wc end mutanus"] = [](PlayerbotAI* ai) { return new WcEndMutanusTrigger(ai); };
            creators["wc fanglords interrupt"] = [](PlayerbotAI* ai) { return new WcFanglordsInterruptTrigger(ai); };
            creators["wc fanglords dispel snare"] = [](PlayerbotAI* ai) { return new WcFanglordsDispelSnareTrigger(ai); };
            creators["wc verdan interrupt"] = [](PlayerbotAI* ai) { return new WcVerdanInterruptTrigger(ai); };
            creators["wc verdan mechanics"] = [](PlayerbotAI* ai) { return new WcVerdanMechanicsTrigger(ai); };
            creators["wc mutanus interrupt"] = [](PlayerbotAI* ai) { return new WcMutanusInterruptTrigger(ai); };
            creators["wc mutanus dispel taunt"] = [](PlayerbotAI* ai) { return new WcMutanusDispelTauntTrigger(ai); };

            // 4. The Stockade
            creators["stock start targorr"] = [](PlayerbotAI* ai) { return new StockStartTargorrTrigger(ai); };
            creators["stock end targorr"] = [](PlayerbotAI* ai) { return new StockEndTargorrTrigger(ai); };
            creators["stock start hamhock"] = [](PlayerbotAI* ai) { return new StockStartHamhockTrigger(ai); };
            creators["stock end hamhock"] = [](PlayerbotAI* ai) { return new StockEndHamhockTrigger(ai); };
            creators["stock start bazil"] = [](PlayerbotAI* ai) { return new StockStartBazilTrigger(ai); };
            creators["stock end bazil"] = [](PlayerbotAI* ai) { return new StockEndBazilTrigger(ai); };
            creators["stock targorr mechanics"] = [](PlayerbotAI* ai) { return new StockTargorrMechanicsTrigger(ai); };
            creators["stock hamhock interrupt purge"] = [](PlayerbotAI* ai) { return new StockHamhockInterruptPurgeTrigger(ai); };
            creators["stock hamhock spread"] = [](PlayerbotAI* ai) { return new StockHamhockSpreadTrigger(ai); };
            creators["stock bazil dispel fear"] = [](PlayerbotAI* ai) { return new StockBazilDispelFearTrigger(ai); };
            creators["stock bazil snare"] = [](PlayerbotAI* ai) { return new StockBazilSnareTrigger(ai); };

            // 5. Razorfen Kraul
            creators["rfk start halmgar"] = [](PlayerbotAI* ai) { return new RfkStartHalmgarTrigger(ai); };
            creators["rfk end halmgar"] = [](PlayerbotAI* ai) { return new RfkEndHalmgarTrigger(ai); };
            creators["rfk start jargba"] = [](PlayerbotAI* ai) { return new RfkStartJargbaTrigger(ai); };
            creators["rfk end jargba"] = [](PlayerbotAI* ai) { return new RfkEndJargbaTrigger(ai); };
            creators["rfk start ramtusk"] = [](PlayerbotAI* ai) { return new RfkStartRamtuskTrigger(ai); };
            creators["rfk end ramtusk"] = [](PlayerbotAI* ai) { return new RfkEndRamtuskTrigger(ai); };
            creators["rfk start charlga"] = [](PlayerbotAI* ai) { return new RfkStartCharlgaTrigger(ai); };
            creators["rfk end charlga"] = [](PlayerbotAI* ai) { return new RfkEndCharlgaTrigger(ai); };
            creators["rfk halmgar interrupt"] = [](PlayerbotAI* ai) { return new RfkHalmgarInterruptTrigger(ai); };
            creators["rfk halmgar totems adds"] = [](PlayerbotAI* ai) { return new RfkHalmgarTotemsAddsTrigger(ai); };
            creators["rfk jargba interrupt mc"] = [](PlayerbotAI* ai) { return new RfkJargbaInterruptMcTrigger(ai); };
            creators["rfk jargba adds"] = [](PlayerbotAI* ai) { return new RfkJargbaAddsTrigger(ai); };
            creators["rfk ramtusk spearhide"] = [](PlayerbotAI* ai) { return new RfkRamtuskSpearhideTrigger(ai); };
            creators["rfk ramtusk dispel tank"] = [](PlayerbotAI* ai) { return new RfkRamtuskDispelTankTrigger(ai); };
            creators["rfk charlga interrupt purge"] = [](PlayerbotAI* ai) { return new RfkCharlgaInterruptPurgeTrigger(ai); };
            creators["rfk charlga spread"] = [](PlayerbotAI* ai) { return new RfkCharlgaSpreadTrigger(ai); };

            // Test framework triggers
#ifdef GenerateBotTests
            creators["test ready"] = [](PlayerbotAI* ai) { return new TestReadyTrigger(ai); };
#endif
        }
    };
};

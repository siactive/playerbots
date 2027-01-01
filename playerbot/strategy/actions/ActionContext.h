#pragma once

#include "GenericActions.h"
#include "EmoteAction.h"
#include "AddLootAction.h"
#include "LootAction.h"
#include "AddLootAction.h"
#include "LootRollAction.h"
#include "StayActions.h"
#include "FollowActions.h"
#include "ChangeStrategyAction.h"
#include "ChooseTargetActions.h"
#include "SuggestWhatToDoAction.h"
#include "PositionAction.h"
#include "AttackAction.h"
#include "CheckMailAction.h"
#include "PetAutocastAction.h"
#include "CheckValuesAction.h"
#include "ChooseRpgTargetAction.h"
#include "ChooseTravelTargetAction.h"
#include "DelayAction.h"
#include "GiveItemAction.h"
#include "GreetAction.h"
#include "ImbueAction.h"
#include "MovementActions.h"
#include "MoveToRpgTargetAction.h"
#include "MoveToTravelTargetAction.h"
#include "OutfitAction.h"
#include "RevealGatheringItemAction.h"
#include "SayAction.h"
#include "OutfitAction.h"
#include "RandomBotUpdateAction.h"
#include "RemoveAuraAction.h"
#include "RpgAction.h"
#include "TravelAction.h"
#include "RtiAction.h"
#include "BattleGroundTactics.h"
#include "CheckMountStateAction.h"
#include "ChangeTalentsAction.h"
#include "AutoLearnSpellAction.h"
#include "XpGainAction.h"
#include "HonorGainAction.h"
#include "InviteToGroupAction.h"
#include "LeaveGroupAction.h"
#include "ReleaseSpiritAction.h"
#include "CombatActions.h"
#include "WorldBuffAction.h"
#include "CastCustomSpellAction.h"
#include "BattleGroundJoinAction.h"
#include "DestroyItemAction.h"
#include "ResetInstancesAction.h"
#include "BuyAction.h"
#include "GuildCreateActions.h"
#include "BuyGuildBankTabAction.h"
#include "GuildManagementActions.h"
#include "GuildAcceptAction.h"
#include "GuildAcceptQuestOrderAction.h"
#include "GuildShareItemAction.h"
#include "GuildShareAhBuyAction.h"
#include "RpgSubActions.h"
#include "VehicleActions.h"
#include "UseTrinketAction.h"
#include "BotStateActions.h"
#include "WaitForAttackAction.h"
#include "PullActions.h"
#include "ResetAiAction.h"
#include "ShareQuestAction.h"
#include "UpdateGearAction.h"
#include "SetAvoidAreaAction.h"
#include "GlyphAction.h"
#include "FishAction.h"
#include "AutoCompleteQuestAction.h"
#include "UnstuckAction.h"
#include "RangeAction.h"
#include "UseConsumableAction.h"
#include "WorldBuffTravelActions.h"

#include "WorldBossActions.h"
#include "ScarletMonasteryDungeonActions.h"
#include "ClassicLowDungeonActions.h"
#include "ClassicMidDungeonActions.h"
#include "ClassicHighDungeonActions.h"
#include "OnyxiasLairDungeonActions.h"
#include "MoltenCoreDungeonActions.h"
#include "BlackwingLairDungeonActions.h"
#include "ZulGurubDungeonActions.h"
#include "RuinsOfAhnqirajDungeonActions.h"
#include "TempleOfAhnqirajDungeonActions.h"
#include "KarazhanDungeonActions.h"
#include "NaxxramasDungeonActions.h"
#include "MechanarDungeonActions.h"
#include "playerbot/strategy/generic/DungeonStrategy.h"

#ifdef GenerateBotTests
#include "../tests/TestAction.h"
#endif

namespace ai
{
    class ActionContext : public NamedObjectFactory<Action>
    {
    public:
        ActionContext()
        {
            creators["mark rti"] = [](PlayerbotAI* ai) { return new MarkRtiAction(ai); };
            creators["set return position"] = [](PlayerbotAI* ai) { return new SetReturnPositionAction(ai); };
            creators["rpg"] = [](PlayerbotAI* ai) { return new RpgAction(ai); };
            creators["crpg"] = [](PlayerbotAI* ai) { return new CRpgAction(ai); };
            creators["choose rpg target"] = [](PlayerbotAI* ai) { return new ChooseRpgTargetAction(ai); };
            creators["move to rpg target"] = [](PlayerbotAI* ai) { return new MoveToRpgTargetAction(ai); };
			creators["travel"] = [](PlayerbotAI* ai) { return new TravelAction(ai); };
			creators["choose travel target"] = [](PlayerbotAI* ai) { return new ChooseTravelTargetAction(ai); };
            creators["choose group travel target"] = [](PlayerbotAI* ai) { return new ChooseGroupTravelTargetAction(ai); };
            creators["refresh travel target"] = [](PlayerbotAI* ai) { return new RefreshTravelTargetAction(ai); };
            creators["request travel target"] = [](PlayerbotAI* ai) { return new RequestTravelTargetAction(ai); };
            creators["request named travel target"] = [](PlayerbotAI* ai) { return new RequestNamedTravelTargetAction(ai); };
            creators["request quest travel target"] = [](PlayerbotAI* ai) { return new RequestQuestTravelTargetAction(ai); };
            creators["reset travel target"] = [](PlayerbotAI* ai) { return new ResetTargetAction(ai); };
            creators["move to travel target"] = [](PlayerbotAI* ai) { return new MoveToTravelTargetAction(ai); };
            creators["move out of collision"] = [](PlayerbotAI* ai) { return new MoveOutOfCollisionAction(ai); };
            creators["move random"] = [](PlayerbotAI* ai) { return new MoveRandomAction(ai); };
            creators["attack"] = [](PlayerbotAI* ai) { return new MeleeAction(ai); };
            creators["melee"] = [](PlayerbotAI* ai) { return new MeleeAction(ai); };
            creators["switch to melee"] = [](PlayerbotAI* ai) { return new SwitchToMeleeAction(ai); };
            creators["switch to ranged"] = [](PlayerbotAI* ai) { return new SwitchToRangedAction(ai); };
            creators["reach spell"] = [](PlayerbotAI* ai) { return new ReachSpellAction(ai); };
            creators["reach melee"] = [](PlayerbotAI* ai) { return new ReachMeleeAction(ai); };
            creators["reach pull"] = [](PlayerbotAI* ai) { return new ReachPullAction(ai); };
            creators["reach party member to heal"] = [](PlayerbotAI* ai) { return new ReachPartyMemberToHealAction(ai); };
            creators["reach party member for totem"] = [](PlayerbotAI* ai) { return new ReachPartyMemberForTotemAction(ai); };
            creators["flee"] = [](PlayerbotAI* ai) { return new FleeAction(ai); };
            creators["flee with pet"] = [](PlayerbotAI* ai) { return new FleeWithPetAction(ai); };
            creators["wait for attack keep safe distance"] = [](PlayerbotAI* ai) { return new WaitForAttackKeepSafeDistanceAction(ai); };
            creators["shoot"] = [](PlayerbotAI* ai) { return new CastShootAction(ai); };
            creators["whipper root tuber"] = [](PlayerbotAI* ai) { return new UseWhipperRootTuberAction(ai); };
            creators["healthstone"] = [](PlayerbotAI* ai) { return new UseHealthstoneAction(ai); };
            creators["healing potion"] = [](PlayerbotAI* ai) { return new UseHealingPotionAction(ai); };
            creators["mana potion"] = [](PlayerbotAI* ai) { return new UseManaPotionAction(ai); };
            creators["food"] = [](PlayerbotAI* ai) { return new EatAction(ai); };
            creators["drink"] = [](PlayerbotAI* ai) { return new DrinkAction(ai); };
            creators["tank assist"] = [](PlayerbotAI* ai) { return new TankAssistAction(ai); };
            creators["dps assist"] = [](PlayerbotAI* ai) { return new DpsAssistAction(ai); };
            creators["dps aoe"] = [](PlayerbotAI* ai) { return new DpsAoeAction(ai); };
            creators["attack rti target"] = [](PlayerbotAI* ai) { return new AttackRTITargetAction(ai); };
            creators["loot"] = [](PlayerbotAI* ai) { return new LootAction(ai); };
            creators["add loot"] = [](PlayerbotAI* ai) { return new AddLootAction(ai); };
            creators["add gathering loot"] = [](PlayerbotAI* ai) { return new AddGatheringLootAction(ai); };
            creators["add all loot"] = [](PlayerbotAI* ai) { return new AddAllLootAction(ai); };
            creators["release loot"] = [](PlayerbotAI* ai) { return new ReleaseLootAction(ai); };
            creators["auto loot roll"] = [](PlayerbotAI* ai) { return new AutoLootRollAction(ai); };
            creators["follow"] = [](PlayerbotAI* ai) { return new FollowAction(ai); };
            creators["stop follow"] = [](PlayerbotAI* ai) { return new StopFollowAction(ai); };
            creators["flee to master"] = [](PlayerbotAI* ai) { return new FleeToMasterAction(ai); };
            creators["runaway"] = [](PlayerbotAI* ai) { return new RunAwayAction(ai); };
            creators["stay"] = [](PlayerbotAI* ai) { return new StayAction(ai); };
            creators["sit"] = [](PlayerbotAI* ai) { return new SitAction(ai); };
            creators["attack anything"] = [](PlayerbotAI* ai) { return new AttackAnythingAction(ai); };
            creators["attack least hp target"] = [](PlayerbotAI* ai) { return new AttackLeastHpTargetAction(ai); };
            creators["attack enemy player"] = [](PlayerbotAI* ai) { return new AttackEnemyPlayerAction(ai); };
            creators["pull my target"] = [](PlayerbotAI* ai) { return new PullMyTargetAction(ai); };
            creators["pull rti target"] = [](PlayerbotAI* ai) { return new PullRTITargetAction(ai); };
            creators["pull start"] = [](PlayerbotAI* ai) { return new PullStartAction(ai); };
            creators["pull action"] = [](PlayerbotAI* ai) { return new PullAction(ai); };
            creators["return to pull position"] = [](PlayerbotAI* ai) { return new ReturnToPullPositionAction(ai); };
            creators["pull end"] = [](PlayerbotAI* ai) { return new PullEndAction(ai); };
            creators["emote"] = [](PlayerbotAI* ai) { return new EmoteAction(ai); };
            creators["talk"] = [](PlayerbotAI* ai) { return new TalkAction(ai); };
            creators["mount anim"] = [](PlayerbotAI* ai) { return new MountAnimAction(ai); };
            creators["suggest what to do"] = [](PlayerbotAI* ai) { return new SuggestWhatToDoAction(ai); };
            creators["suggest trade"] = [](PlayerbotAI* ai) { return new SuggestTradeAction(ai); };
            creators["return"] = [](PlayerbotAI* ai) { return new ReturnAction(ai); };
            creators["move to loot"] = [](PlayerbotAI* ai) { return new MoveToLootAction(ai); };
            creators["open loot"] = [](PlayerbotAI* ai) { return new OpenLootAction(ai); };
            creators["fetch object"] = [](PlayerbotAI* ai) { return new FetchObjectAction(ai); };
            creators["guard"] = [](PlayerbotAI* ai) { return new GuardAction(ai); };
            creators["return to stay position"] = [](PlayerbotAI* ai) { return new ReturnToStayPositionAction(ai); };
            creators["move out of enemy contact"] = [](PlayerbotAI* ai) { return new MoveOutOfEnemyContactAction(ai); };
            creators["set facing"] = [](PlayerbotAI* ai) { return new SetFacingTargetAction(ai); };
            creators["set behind"] = [](PlayerbotAI* ai) { return new SetBehindTargetAction(ai); };
            creators["attack duel opponent"] = [](PlayerbotAI* ai) { return new AttackDuelOpponentAction(ai); };
            creators["select new target"] = [](PlayerbotAI* ai) { return new SelectNewTargetAction(ai); };
            creators["check mail"] = [](PlayerbotAI* ai) { return new CheckMailAction(ai); };
            creators["pet autocast"] = [](PlayerbotAI* ai) { return new PetAutocastAction(ai); };
            creators["say"] = [](PlayerbotAI* ai) { return new SayAction(ai); };
            creators["reveal gathering item"] = [](PlayerbotAI* ai) { return new RevealGatheringItemAction(ai); };
            creators["outfit"] = [](PlayerbotAI* ai) { return new OutfitAction(ai); };
            creators["random bot update"] = [](PlayerbotAI* ai) { return new RandomBotUpdateAction(ai); };
            creators["delay"] = [](PlayerbotAI* ai) { return new DelayAction(ai); };
            creators["greet"] = [](PlayerbotAI* ai) { return new GreetAction(ai); };
            creators["check values"] = [](PlayerbotAI* ai) { return new CheckValuesAction(ai); };
            creators["set avoid area"] = [](PlayerbotAI* ai) { return new SetAvoidAreaAction(ai); };
            creators["ra"] = [](PlayerbotAI* ai) { return new RemoveAuraAction(ai); };
            creators["remove blessing of salvation"] = [](PlayerbotAI* ai) { return new RemoveBlessingOfSalvationAction(ai); };
            creators["remove greater blessing of salvation"] = [](PlayerbotAI* ai) { return new RemoveGreaterBlessingOfSalvationAction(ai); };
            creators["apply stone"] = [](PlayerbotAI* ai) { return new ImbueWithStoneAction(ai); };
            creators["apply oil"] = [](PlayerbotAI* ai) { return new ImbueWithOilAction(ai); };
            creators["try emergency"] = [](PlayerbotAI* ai) { return new TryEmergencyAction(ai); };
            creators["give food"] = [](PlayerbotAI* ai) { return new GiveFoodAction(ai); };
            creators["give water"] = [](PlayerbotAI* ai) { return new GiveWaterAction(ai); };
            creators["mount"] = [](PlayerbotAI* ai) { return new CastSpellAction(ai, "mount"); };
            creators["auto talents"] = [](PlayerbotAI* ai) { return new AutoSetTalentsAction(ai); };
			creators["auto learn spell"] = [](PlayerbotAI* ai) { return new AutoLearnSpellAction(ai); };
            creators["auto share quest"] = [](PlayerbotAI* ai) { return new AutoShareQuestAction(ai); };
            creators["xp gain"] = [](PlayerbotAI* ai) { return new XpGainAction(ai); };
            creators["honor gain"] = [](PlayerbotAI* ai) { return new HonorGainAction(ai); };
            creators["invite nearby"] = [](PlayerbotAI* ai) { return new InviteNearbyToGroupAction(ai); };
            creators["invite guild"] = [](PlayerbotAI* ai) { return new InviteGuildToGroupAction(ai); };
            creators["leave far away"] = [](PlayerbotAI* ai) { return new LeaveFarAwayAction(ai); };
            creators["move to dark portal"] = [](PlayerbotAI* ai) { return new MoveToDarkPortalAction(ai); };
            creators["move from dark portal"] = [](PlayerbotAI* ai) { return new MoveFromDarkPortalAction(ai); };
            creators["use dark portal azeroth"] = [](PlayerbotAI* ai) { return new DarkPortalAzerothAction(ai); };
            creators["world buff"] = [](PlayerbotAI* ai) { return new WorldBuffAction(ai); };
            creators["world buff travel apply"] = [](PlayerbotAI* ai) { return new WorldBuffTravelApplyAction(ai); };
            creators["world buff travel cast portal"] = [](PlayerbotAI* ai) { return new WorldBuffTravelCastPortalAction(ai); };
            creators["world buff travel take portal"] = [](PlayerbotAI* ai) { return new WorldBuffTravelTakePortalAction(ai); };
            creators["world buff travel finish"] = [](PlayerbotAI* ai) { return new WorldBuffTravelFinishAction(ai); };
            creators["world buff travel set target"] = [](PlayerbotAI* ai) { return new WorldBuffTravelSetTargetAction(ai); };
            creators["world buff travel dm buffed"] = [](PlayerbotAI* ai) { return new WorldBuffTravelDMBuffedAction(ai); };
            creators["world buff travel dm exited"] = [](PlayerbotAI* ai) { return new WorldBuffTravelDMExitedAction(ai); };
            creators["world buff travel dm cast portal"] = [](PlayerbotAI* ai) { return new WorldBuffTravelDMCastPortalAction(ai); };
            creators["world buff travel dm take portal"] = [](PlayerbotAI* ai) { return new WorldBuffTravelDMTakePortalAction(ai); };
            creators["hearthstone"] = [](PlayerbotAI* ai) { return new UseHearthStoneAction(ai); };
            creators["cast random spell"] = [](PlayerbotAI* ai) { return new CastRandomSpellAction(ai); };
            creators["free bg join"] = [](PlayerbotAI* ai) { return new FreeBGJoinAction(ai); };
            creators["use random recipe"] = [](PlayerbotAI* ai) { return new UseRandomRecipeAction(ai); };
            creators["open random item"] = [](PlayerbotAI* ai) { return new OpenRandomItemAction(ai); };
            creators["use random quest item"] = [](PlayerbotAI* ai) { return new UseRandomQuestItemAction(ai); };
            creators["craft random item"] = [](PlayerbotAI* ai) { return new CraftRandomItemAction(ai); };
            creators["smart destroy item"] = [](PlayerbotAI* ai) { return new SmartDestroyItemAction(ai); };
            creators["disenchant random item"] = [](PlayerbotAI* ai) { return new DisenchantRandomItemAction(ai); };
            creators["enchant random item"] = [](PlayerbotAI* ai) { return new EnchantRandomItemAction(ai); };
            creators["reset instances"] = [](PlayerbotAI* ai) { return new ResetInstancesAction(ai); };
            creators["reset raids"] = [](PlayerbotAI* ai) { return new ResetRaidsAction(ai); };
            creators["update gear"] = [](PlayerbotAI* ai) { return new UpdateGearAction(ai); };
            creators["buy petition"] = [](PlayerbotAI* ai) { return new BuyPetitionAction(ai); };
            creators["offer petition"] = [](PlayerbotAI* ai) { return new PetitionOfferAction(ai); };
            creators["offer petition nearby"] = [](PlayerbotAI* ai) { return new PetitionOfferNearbyAction(ai); };
            creators["turn in petition"] = [](PlayerbotAI* ai) { return new PetitionTurnInAction(ai); };
            creators["buy tabard"] = [](PlayerbotAI* ai) { return new BuyTabardAction(ai); };
#ifndef MANGOSBOT_ZERO
            creators["buy guild bank tab"] = [](PlayerbotAI* ai) { return new BuyGuildBankTabAction(ai); };
#endif
            creators["guild manage nearby"] = [](PlayerbotAI* ai) { return new GuildManageNearbyAction(ai); };
            creators["guild share item"] = [](PlayerbotAI* ai) { return new GuildShareItemAction(ai); };
            creators["guild ah buy"] = [](PlayerbotAI* ai) { return new GuildShareAhBuyAction(ai); };
            creators["guild accept quest order"] = [](PlayerbotAI* ai) { return new GuildAcceptQuestOrderAction(ai); };
            creators["use trinket"] = [](PlayerbotAI* ai) { return new UseTrinketAction(ai); };
            creators["pvp insignia"] = [](PlayerbotAI* ai) { return new UsePvpInsigniaAction(ai); };
            creators["unstuck"] = [](PlayerbotAI* ai) { return new UnstuckAction(ai); };
            creators["drop standoff"] = [](PlayerbotAI* ai) { return new DropStandoffAction(ai); };
            creators["release stuck movement"] = [](PlayerbotAI* ai) { return new ReleaseStuckMovementAction(ai); };
            creators["reset"] = [](PlayerbotAI* ai) { return new ResetAction(ai); };
            creators["interrupt current spell"] = [](PlayerbotAI* ai) { return new InterruptCurrentSpellAction(ai); };
            creators["initialize pet"] = [](PlayerbotAI* ai) { return new InitializePetAction(ai); };

            // item helpers
            creators["goblin sapper"] = [](PlayerbotAI* ai) { return new UseGoblinSapperChargeAction(ai); };
            creators["oil of immolation"] = [](PlayerbotAI* ai) { return new UseOilOfImmolationAction(ai); };
            creators["stoneshield potion"] = [](PlayerbotAI* ai) { return new UseStoneshieldPotionAction(ai); };
            creators["dark rune"] = [](PlayerbotAI* ai) { return new UseDarkRuneAction(ai); };
            creators["throw grenade"] = [](PlayerbotAI* ai) { return new ThrowGrenadeAction(ai); };
            creators["bg banner"] = [](PlayerbotAI* ai) { return new UseBgBannerAction(ai); };
            creators["use bandage"] = [](PlayerbotAI* ai) { return new UseBandageAction(ai); };
            creators["rocket boots"] = [](PlayerbotAI* ai) { return new UseRocketBootsAction(ai); };
            creators["fire protection potion"] = [](PlayerbotAI* ai) { return new UseFireProtectionPotionAction(ai); };
            creators["nature protection potion"] = [](PlayerbotAI* ai) { return new UseNatureProtectionPotionAction(ai); };
            creators["frost protection potion"] = [](PlayerbotAI* ai) { return new UseFrostProtectionPotionAction(ai); };
            creators["shadow protection potion"] = [](PlayerbotAI* ai) { return new UseShadowProtectionPotionAction(ai); };
            creators["free action potion"] = [](PlayerbotAI* ai) { return new UseFreeActionPotionAction(ai); };
            creators["use consumable"] = [](PlayerbotAI* ai) { return new UseConsumableAction(ai); };
            creators["anti-venom"] = [](PlayerbotAI* ai) { return new UseAntiVenomAction(ai); };

            // BG Tactics
            creators["bg tactics"] = [](PlayerbotAI* ai) { return new BGTactics(ai); };
            creators["bg move to start"] = [](PlayerbotAI* ai) { return new BGTactics(ai, "move to start"); };
            creators["bg move to objective"] = [](PlayerbotAI* ai) { return new BGTactics(ai, "move to objective"); };
            creators["bg select objective"] = [](PlayerbotAI* ai) { return new BGTactics(ai, "select objective"); };
            creators["bg check objective"] = [](PlayerbotAI* ai) { return new BGTactics(ai, "check objective"); };
            creators["bg attack fc"] = [](PlayerbotAI* ai) { return new BGTactics(ai, "attack fc"); };
            creators["bg protect fc"] = [](PlayerbotAI* ai) { return new BGTactics(ai, "protect fc"); };
            creators["bg use buff"] = [](PlayerbotAI* ai) { return new BGTactics(ai, "use buff"); };
            creators["attack enemy flag carrier"] = [](PlayerbotAI* ai) { return new AttackEnemyFlagCarrierAction(ai); };
            creators["bg check flag"] = [](PlayerbotAI* ai) { return new BGTactics(ai, "check flag"); };
            creators["av loot insignia"] = [](PlayerbotAI* ai) { return new AvLootInsigniaAction(ai); };
            creators["av loot mine"] = [](PlayerbotAI* ai) { return new AvLootMineCrateAction(ai); };
            creators["av turnin"] = [](PlayerbotAI* ai) { return new AvTurnInAction(ai); };
            creators["av recall trinket"] = [](PlayerbotAI* ai) { return new AvRecallTrinketAction(ai); };
            creators["av elemental ritual hold"] = [](PlayerbotAI* ai) { return new AvElementalRitualHoldAction(ai); };
            creators["av elemental ritual"] = [](PlayerbotAI* ai) { return new AvElementalRitualAction(ai); };
            creators["av elemental engage"] = [](PlayerbotAI* ai) { return new AvElementalEngageAction(ai); };
            creators["av beacon"] = [](PlayerbotAI* ai) { return new AvBeaconAction(ai); };
            creators["av wc rescue"] = [](PlayerbotAI* ai) { return new AvWcRescueAction(ai); };
            creators["av cavalry tame"] = [](PlayerbotAI* ai) { return new AvCavalryTameAction(ai); };

            // lightwell
            creators["use lightwell"] = [](PlayerbotAI* ai) { return new UseLightwellAction(ai); };

            // Vehicles
            creators["enter vehicle"] = [](PlayerbotAI* ai) { return new EnterVehicleAction(ai); };
            creators["leave vehicle"] = [](PlayerbotAI* ai) { return new LeaveVehicleAction(ai); };
            creators["hurl boulder"] = [](PlayerbotAI* ai) { return new CastHurlBoulderAction(ai); };
            creators["ram"] = [](PlayerbotAI* ai) { return new CastRamAction(ai); };
            creators["steam rush"] = [](PlayerbotAI* ai) { return new CastSteamRushAction(ai); };
            creators["steam blast"] = [](PlayerbotAI* ai) { return new CastSteamBlastAction(ai); };
            creators["napalm"] = [](PlayerbotAI* ai) { return new CastNapalmAction(ai); };
            creators["fire cannon"] = [](PlayerbotAI* ai) { return new CastFireCannonAction(ai); };
            creators["incendiary rocket"] = [](PlayerbotAI* ai) { return new CastIncendiaryRocketAction(ai); };
            creators["rocket blast"] = [](PlayerbotAI* ai) { return new CastRocketBlastAction(ai); };
            creators["blade salvo"] = [](PlayerbotAI* ai) { return new CastBladeSalvoAction(ai); };
            creators["glaive throw"] = [](PlayerbotAI* ai) { return new CastGlaiveThrowAction(ai); };

            // Quest vehicles
            creators["deliver stolen horse"] = [](PlayerbotAI* ai) { return new CastDeliverStolenHorseAction(ai); };
            creators["horsemans call"] = [](PlayerbotAI* ai) { return new CastHorsemansCallAction(ai); };

            creators["scarlet cannon"] = [](PlayerbotAI* ai) { return new CastScarletCannonAction(ai); };
            creators["electro - magnetic pulse"] = [](PlayerbotAI* ai) { return new CastElectroMagneticPulseAction(ai); };            
            creators["skeletal gryphon escape"] = [](PlayerbotAI* ai) { return new CastSkeletalGryphonEscapeAction(ai); };
            
            creators["frozen deathbolt"] = [](PlayerbotAI* ai) { return new CastFrozenDeathboltAction(ai); };
            creators["devour humanoid"] = [](PlayerbotAI* ai) { return new CastDevourHumanoidAction(ai); };            
            

            //Rpg
            creators["rpg stay"] = [](PlayerbotAI* ai) { return new RpgStayAction(ai); };
            creators["rpg work"] = [](PlayerbotAI* ai) { return new RpgWorkAction(ai); };
            creators["rpg emote"] = [](PlayerbotAI* ai) { return new RpgEmoteAction(ai); };
            creators["rpg cancel"] = [](PlayerbotAI* ai) { return new RpgCancelAction(ai); };
            creators["rpg taxi"] = [](PlayerbotAI* ai) { return new RpgTaxiAction(ai); };
            creators["rpg discover"] = [](PlayerbotAI* ai) { return new RpgDiscoverAction(ai); };
            creators["rpg start quest"] = [](PlayerbotAI* ai) { return new RpgStartQuestAction(ai); };
            creators["rpg end quest"] = [](PlayerbotAI* ai) { return new RpgEndQuestAction(ai); };
            creators["rpg buy"] = [](PlayerbotAI* ai) { return new RpgBuyAction(ai); };
            creators["rpg sell"] = [](PlayerbotAI* ai) { return new RpgSellAction(ai); };
            creators["rpg ah sell"] = [](PlayerbotAI* ai) { return new RpgAHSellAction(ai); };
            creators["rpg ah buy"] = [](PlayerbotAI* ai) { return new RpgAHBuyAction(ai); };
            creators["rpg get mail"] = [](PlayerbotAI* ai) { return new RpgGetMailAction(ai); };
            creators["rpg repair"] = [](PlayerbotAI* ai) { return new RpgRepairAction(ai); };
            creators["rpg train"] = [](PlayerbotAI* ai) { return new RpgTrainAction(ai); };
            creators["rpg heal"] = [](PlayerbotAI* ai) { return new RpgHealAction(ai); };
            creators["rpg home bind"] = [](PlayerbotAI* ai) { return new RpgHomeBindAction(ai); };
            creators["rpg queue bg"] = [](PlayerbotAI* ai) { return new RpgQueueBgAction(ai); };
            creators["rpg buy petition"] = [](PlayerbotAI* ai) { return new RpgBuyPetitionAction(ai); };
            creators["rpg use"] = [](PlayerbotAI* ai) { return new RpgUseAction(ai); };
            creators["rpg ai chat"] = [](PlayerbotAI* ai) { return new RpgAIChatAction(ai); };
            creators["rpg spell"] = [](PlayerbotAI* ai) { return new RpgSpellAction(ai); };
            creators["rpg spell click"] = [](PlayerbotAI* ai) { return new RpgSpellClickAction(ai); };
            creators["rpg craft"] = [](PlayerbotAI* ai) { return new RpgCraftAction(ai); };
            creators["rpg trade useful"] = [](PlayerbotAI* ai) { return new RpgTradeUsefulAction(ai); };
            creators["rpg enchant"] = [](PlayerbotAI* ai) { return new RpgEnchantAction(ai); };
            creators["rpg duel"] = [](PlayerbotAI* ai) { return new RpgDuelAction(ai); };
            creators["rpg item"] = [](PlayerbotAI* ai) { return new RpgItemAction(ai); };
            creators["rpg gossip talk"] = [](PlayerbotAI* ai) { return new RpgGossipTalkAction(ai); };
            creators["rpg bank deposit"] = [](PlayerbotAI* ai) { return new RpgBankDepositAction(ai); };
            creators["rpg bank withdraw"] = [](PlayerbotAI* ai) { return new RpgBankWithdrawAction(ai); };
#ifndef MANGOSBOT_ZERO
            creators["rpg guild bank deposit"] = [](PlayerbotAI* ai) { return new RpgGuildBankDepositAction(ai); };
            creators["rpg guild bank withdraw"] = [](PlayerbotAI* ai) { return new RpgGuildBankWithdrawAction(ai); };
#endif

            creators["auto set glyph"] = [](PlayerbotAI* ai) { return new AutoSetGlyphAction(ai); };
            creators["auto complete quest"] = [](PlayerbotAI* ai) { return new AutoCompleteQuestAction(ai); };

            creators["move to fish"] = [](PlayerbotAI* ai) { return new MoveToFishAction(ai); };
            creators["fish"] = [](PlayerbotAI* ai) { return new FishAction(ai); };
            creators["use fishing bobber"] = [](PlayerbotAI* ai) { return new UseFishingBobberAction(ai); };

            // Bot States
            creators["set combat state"] = [](PlayerbotAI* ai) { return new SetCombatStateAction(ai); };
            creators["set non combat state"] = [](PlayerbotAI* ai) { return new SetNonCombatStateAction(ai); };
            creators["set dead state"] = [](PlayerbotAI* ai) { return new SetDeadStateAction(ai); };

            //racials
            creators["war stomp"] = [](PlayerbotAI* ai) { return new CastWarStompAction(ai); };
            creators["berserking"] = [](PlayerbotAI* ai) { return new CastBerserkingAction(ai); };
            creators["blood fury"] = [](PlayerbotAI* ai) { return new CastBloodFuryAction(ai); };
            creators["cannibalize"] = [](PlayerbotAI* ai) { return new CastCannibalizeAction(ai); };
            creators["escape artist"] = [](PlayerbotAI* ai) { return new CastEscapeArtistAction(ai); };
            creators["shadowmeld"] = [](PlayerbotAI* ai) { return new CastShadowmeldAction(ai); };
            creators["stoneform"] = [](PlayerbotAI* ai) { return new CastStoneformAction(ai); };
            creators["perception"] = [](PlayerbotAI* ai) { return new CastPerceptionAction(ai); };
            creators["will of the forsaken"] = [](PlayerbotAI* ai) { return new CastWillOfTheForsakenAction(ai); };
#ifndef MANGOSBOT_ZERO
            creators["mana tap"] = [](PlayerbotAI* ai) { return new CastManaTapAction(ai); };
            creators["arcane torrent"] = [](PlayerbotAI* ai) { return new CastArcaneTorrentAction(ai); };
            creators["gift of the naaru"] = [](PlayerbotAI* ai) { return new CastGiftOfTheNaaruAction(ai); };
#endif
#ifdef MANGOSBOT_TWO
            creators["every_man_for_himself"] = [](PlayerbotAI* ai) { return new CastEveryManforHimselfAction(ai); };
#endif

            creators["use id"] = [](PlayerbotAI* ai) { return new UseItemIdAction(ai); };
            creators["use quest item"] = [](PlayerbotAI* ai) { return new UseQuestItemAction(ai); };
            creators["move to"] = [](PlayerbotAI* ai) { return new MoveToAction(ai); };

            // World Boss Actions
            creators["kazzak decurse"] = [](PlayerbotAI* ai) { return new KazzakMarkDecurseAction(ai); };
            creators["kazzak dispel twisted reflection"] = [](PlayerbotAI* ai) { return new KazzakTwistedReflectionDispelAction(ai); };
            creators["kazzak recall pet"] = [](PlayerbotAI* ai) { return new KazzakPetRecallAction(ai); };
            creators["azuregos reflect shoot"] = [](PlayerbotAI* ai) { return new AzuregosReflectShootAction(ai); };
            creators["azuregos tank reengage"] = [](PlayerbotAI* ai) { return new AzuregosTankReengageAction(ai); };
            creators["emerald dragon flank"] = [](PlayerbotAI* ai) { return new EmeraldDragonFlankAction(ai); };

            // Dungeon Actions
            creators["sync dungeon strategy"] = [](PlayerbotAI* ai) { return new SyncDungeonStrategyAction(ai); };
            creators["enable onyxias lair strategy"] = [](PlayerbotAI* ai) { return new OnyxiasLairEnableDungeonStrategyAction(ai); };
            creators["disable onyxias lair strategy"] = [](PlayerbotAI* ai) { return new OnyxiasLairDisableDungeonStrategyAction(ai); };
            creators["enable molten core strategy"] = [](PlayerbotAI* ai) { return new MoltenCoreEnableDungeonStrategyAction(ai); };
            creators["disable molten core strategy"] = [](PlayerbotAI* ai) { return new MoltenCoreDisableDungeonStrategyAction(ai); };
            creators["enable blackwing lair strategy"] = [](PlayerbotAI* ai) { return new BlackwingLairEnableDungeonStrategyAction(ai); };
            creators["disable blackwing lair strategy"] = [](PlayerbotAI* ai) { return new BlackwingLairDisableDungeonStrategyAction(ai); };
            creators["enable zulgurub strategy"] = [](PlayerbotAI* ai) { return new ZulGurubEnableDungeonStrategyAction(ai); };
            creators["disable zulgurub strategy"] = [](PlayerbotAI* ai) { return new ZulGurubDisableDungeonStrategyAction(ai); };
            creators["enable karazhan strategy"] = [](PlayerbotAI* ai) { return new KarazhanEnableDungeonStrategyAction(ai); };
            creators["disable karazhan strategy"] = [](PlayerbotAI* ai) { return new KarazhanDisableDungeonStrategyAction(ai); };
            creators["enable naxxramas strategy"] = [](PlayerbotAI* ai) { return new NaxxramasEnableDungeonStrategyAction(ai); };
            creators["disable naxxramas strategy"] = [](PlayerbotAI* ai) { return new NaxxramasDisableDungeonStrategyAction(ai); };
            creators["enable mechanar strategy"] = [](PlayerbotAI* ai) { return new MechanarEnableDungeonStrategyAction(ai); };
            creators["disable mechanar strategy"] = [](PlayerbotAI* ai) { return new MechanarDisableDungeonStrategyAction(ai); };

            // Dungeon Boss Actions
            creators["enable onyxia fight strategy"] = [](PlayerbotAI* ai) { return new OnyxiaEnableFightStrategyAction(ai); };
            creators["disable onyxia fight strategy"] = [](PlayerbotAI* ai) { return new OnyxiaDisableFightStrategyAction(ai); };
            creators["onyxia phase 1 tank position"] = [](PlayerbotAI* ai) { return new OnyxiaPhase1TankPositionAction(ai); };
            creators["onyxia flank position"] = [](PlayerbotAI* ai) { return new OnyxiaFlankPositionAction(ai); };
            creators["onyxia whelp focus"] = [](PlayerbotAI* ai) { return new OnyxiaWhelpFocusAction(ai); };
            creators["onyxia fireball spread"] = [](PlayerbotAI* ai) { return new OnyxiaFireballSpreadAction(ai); };
            creators["onyxia dodge deep breath"] = [](PlayerbotAI* ai) { return new OnyxiaDodgeDeepBreathAction(ai); };
            creators["onyxia fear counter"] = [](PlayerbotAI* ai) { return new OnyxiaFearCounterAction(ai); };
            creators["onyxia phase 3 taunt"] = [](PlayerbotAI* ai) { return new OnyxiaPhase3TauntAction(ai); };

            creators["enable lucifron fight strategy"] = [](PlayerbotAI* ai) { return new LucifronEnableFightStrategyAction(ai); };
            creators["disable lucifron fight strategy"] = [](PlayerbotAI* ai) { return new LucifronDisableFightStrategyAction(ai); };
            creators["lucifron mind control"] = [](PlayerbotAI* ai) { return new LucifronMindControlAction(ai); };
            creators["lucifron protector focus"] = [](PlayerbotAI* ai) { return new LucifronProtectorFocusAction(ai); };
            creators["lucifron cleanse"] = [](PlayerbotAI* ai) { return new LucifronCleanseAction(ai); };

            creators["enable magmadar fight strategy"] = [](PlayerbotAI* ai) { return new MagmadarEnableFightStrategyAction(ai); };
            creators["disable magmadar fight strategy"] = [](PlayerbotAI* ai) { return new MagmadarDisableFightStrategyAction(ai); };
            creators["move away from magmadar"] = [](PlayerbotAI* ai) { return new MagmadarMoveAwayAction(ai); };
            creators["magmadar tranquilizing shot"] = [](PlayerbotAI* ai) { return new MagmadarTranquilizingShotAction(ai); };
            creators["magmadar panic counter"] = [](PlayerbotAI* ai) { return new MagmadarPanicCounterAction(ai); };

            creators["enable gehennas fight strategy"] = [](PlayerbotAI* ai) { return new GehennasEnableFightStrategyAction(ai); };
            creators["disable gehennas fight strategy"] = [](PlayerbotAI* ai) { return new GehennasDisableFightStrategyAction(ai); };
            creators["gehennas decurse"] = [](PlayerbotAI* ai) { return new GehennasDecurseAction(ai); };
            creators["gehennas rain of fire"] = [](PlayerbotAI* ai) { return new GehennasRainOfFireAction(ai); };
            creators["gehennas add focus"] = [](PlayerbotAI* ai) { return new GehennasAddFocusAction(ai); };

            creators["enable garr fight strategy"] = [](PlayerbotAI* ai) { return new GarrEnableFightStrategyAction(ai); };
            creators["disable garr fight strategy"] = [](PlayerbotAI* ai) { return new GarrDisableFightStrategyAction(ai); };
            creators["garr banish firesworn"] = [](PlayerbotAI* ai) { return new GarrBanishFireswornAction(ai); };
            creators["garr firesworn control"] = [](PlayerbotAI* ai) { return new GarrFireswornControlAction(ai); };
            creators["garr dispel"] = [](PlayerbotAI* ai) { return new GarrDispelAction(ai); };

            creators["enable shazzrah fight strategy"] = [](PlayerbotAI* ai) { return new ShazzrahEnableFightStrategyAction(ai); };
            creators["disable shazzrah fight strategy"] = [](PlayerbotAI* ai) { return new ShazzrahDisableFightStrategyAction(ai); };
            creators["shazzrah blink snapback"] = [](PlayerbotAI* ai) { return new ShazzrahBlinkSnapbackAction(ai); };
            creators["shazzrah purge"] = [](PlayerbotAI* ai) { return new ShazzrahPurgeAction(ai); };
            creators["shazzrah decurse"] = [](PlayerbotAI* ai) { return new ShazzrahDecurseAction(ai); };
            creators["shazzrah melee evade"] = [](PlayerbotAI* ai) { return new ShazzrahMeleeEvadeAction(ai); };

            creators["enable geddon fight strategy"] = [](PlayerbotAI* ai) { return new GeddonEnableFightStrategyAction(ai); };
            creators["disable geddon fight strategy"] = [](PlayerbotAI* ai) { return new GeddonDisableFightStrategyAction(ai); };
            creators["geddon living bomb"] = [](PlayerbotAI* ai) { return new GeddonLivingBombAction(ai); };
            creators["move away from geddon inferno"] = [](PlayerbotAI* ai) { return new GeddonInfernoMoveAwayAction(ai); };
            creators["geddon ignite mana dispel"] = [](PlayerbotAI* ai) { return new GeddonIgniteManaDispelAction(ai); };
            creators["geddon armageddon"] = [](PlayerbotAI* ai) { return new GeddonArmageddonAction(ai); };

            creators["enable sulfuron fight strategy"] = [](PlayerbotAI* ai) { return new SulfuronEnableFightStrategyAction(ai); };
            creators["disable sulfuron fight strategy"] = [](PlayerbotAI* ai) { return new SulfuronDisableFightStrategyAction(ai); };
            creators["sulfuron interrupt heal"] = [](PlayerbotAI* ai) { return new SulfuronInterruptHealAction(ai); };
            creators["sulfuron priest focus"] = [](PlayerbotAI* ai) { return new SulfuronPriestFocusAction(ai); };
            creators["sulfuron dispel"] = [](PlayerbotAI* ai) { return new SulfuronDispelAction(ai); };

            creators["enable golemagg fight strategy"] = [](PlayerbotAI* ai) { return new GolemaggEnableFightStrategyAction(ai); };
            creators["disable golemagg fight strategy"] = [](PlayerbotAI* ai) { return new GolemaggDisableFightStrategyAction(ai); };
            creators["golemagg boss focus"] = [](PlayerbotAI* ai) { return new GolemaggBossFocusAction(ai); };
            creators["golemagg rager offtank"] = [](PlayerbotAI* ai) { return new GolemaggRagerOfftankAction(ai); };
            creators["golemagg tank and melee"] = [](PlayerbotAI* ai) { return new GolemaggTankAndMeleeAction(ai); };

            creators["enable majordomo fight strategy"] = [](PlayerbotAI* ai) { return new MajordomoEnableFightStrategyAction(ai); };
            creators["disable majordomo fight strategy"] = [](PlayerbotAI* ai) { return new MajordomoDisableFightStrategyAction(ai); };
            creators["majordomo reflect stop cast"] = [](PlayerbotAI* ai) { return new MajordomoReflectStopCastAction(ai); };
            creators["majordomo polymorph healer"] = [](PlayerbotAI* ai) { return new MajordomoPolymorphHealerAction(ai); };
            creators["majordomo target priority"] = [](PlayerbotAI* ai) { return new MajordomoTargetPriorityAction(ai); };
            creators["majordomo tank control"] = [](PlayerbotAI* ai) { return new MajordomoTankControlAction(ai); };
            creators["majordomo summon"] = [](PlayerbotAI* ai) { return new MajordomoSummonAction(ai); };

            creators["enable ragnaros fight strategy"] = [](PlayerbotAI* ai) { return new RagnarosEnableFightStrategyAction(ai); };
            creators["disable ragnaros fight strategy"] = [](PlayerbotAI* ai) { return new RagnarosDisableFightStrategyAction(ai); };
            creators["ragnaros wrath snapback"] = [](PlayerbotAI* ai) { return new RagnarosWrathSnapbackAction(ai); };
            creators["ragnaros off tank stagger"] = [](PlayerbotAI* ai) { return new RagnarosOffTankStaggerAction(ai); };
            creators["move away from ragnaros flame"] = [](PlayerbotAI* ai) { return new RagnarosFlameSpreadAction(ai); };
            creators["ragnaros focus sons of flame"] = [](PlayerbotAI* ai) { return new RagnarosSonsOfFlameAction(ai); };

            creators["move away from hazard"] = [](PlayerbotAI* ai) { return new MoveAwayFromHazard(ai); };
            creators["move to mc rune"] = [](PlayerbotAI* ai) { return new MoveToMCRuneAction(ai); };
            creators["douse mc rune aqual"] = [](PlayerbotAI* ai) { return new DouseMCRuneActionAqual(ai); };
            creators["douse mc rune eternal"] = [](PlayerbotAI* ai) { return new DouseMCRuneActionEternal(ai); };

            creators["move to suppression device"] = [](PlayerbotAI* ai) { return new MoveToSuppressionDeviceAction(ai); };
            creators["stealth for suppression device"] = [](PlayerbotAI* ai) { return new StealthForSuppressionDeviceAction(ai); };
            creators["deactivate suppression device"] = [](PlayerbotAI* ai) { return new DeactivateSuppressionDeviceAction(ai); };
            creators["disarm suppression device"] = [](PlayerbotAI* ai) { return new DisarmSuppressionDeviceAction(ai); };

            creators["bwl enable suppression room"] = [](PlayerbotAI* ai) { return new BwlEnableSuppressionRoomAction(ai); };
            creators["bwl disable suppression room"] = [](PlayerbotAI* ai) { return new BwlDisableSuppressionRoomAction(ai); };
            creators["enable razorgore fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable razorgore fight strategy", "+razorgore"); };
            creators["disable razorgore fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable razorgore fight strategy", "-razorgore"); };
            creators["enable vaelastrasz fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable vaelastrasz fight strategy", "+vaelastrasz"); };
            creators["disable vaelastrasz fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable vaelastrasz fight strategy", "-vaelastrasz"); };
            creators["enable broodlord fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable broodlord fight strategy", "+broodlord"); };
            creators["disable broodlord fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable broodlord fight strategy", "-broodlord"); };
            creators["enable firemaw fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable firemaw fight strategy", "+firemaw"); };
            creators["disable firemaw fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable firemaw fight strategy", "-firemaw"); };
            creators["enable ebonroc fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable ebonroc fight strategy", "+ebonroc"); };
            creators["disable ebonroc fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable ebonroc fight strategy", "-ebonroc"); };
            creators["enable flamegor fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable flamegor fight strategy", "+flamegor"); };
            creators["disable flamegor fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable flamegor fight strategy", "-flamegor"); };
            creators["enable chromaggus fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable chromaggus fight strategy", "+chromaggus"); };
            creators["disable chromaggus fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable chromaggus fight strategy", "-chromaggus"); };
            creators["enable nefarian fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable nefarian fight strategy", "+nefarian"); };
            creators["disable nefarian fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable nefarian fight strategy", "-nefarian"); };
            creators["bwl interrupt taskmaster"] = [](PlayerbotAI* ai) { return new BwlInterruptTaskmasterAction(ai); };
            creators["bwl equip onyxia cloak"] = [](PlayerbotAI* ai) { return new BwlEquipOnyxiaCloakAction(ai); };
            creators["bwl razorgore control orb"] = [](PlayerbotAI* ai) { return new BwlRazorgoreControlOrbAction(ai); };
            creators["bwl razorgore drive charm"] = [](PlayerbotAI* ai) { return new BwlRazorgoreDriveCharmAction(ai); };
            creators["bwl razorgore add target"] = [](PlayerbotAI* ai) { return new BwlRazorgoreAddTargetAction(ai); };
            creators["bwl taunt boss"] = [](PlayerbotAI* ai) { return new BwlTauntBossAction(ai); };
            creators["bwl vael flank"] = [](PlayerbotAI* ai) { return new BwlVaelFlankAction(ai); };
            creators["bwl vael burning adrenaline"] = [](PlayerbotAI* ai) { return new BwlVaelBurningAdrenalineAction(ai); };
            creators["bwl broodlord wall tank"] = [](PlayerbotAI* ai) { return new BwlBroodlordWallTankAction(ai); };
            creators["bwl broodlord range"] = [](PlayerbotAI* ai) { return new BwlBroodlordRangeAction(ai); };
            creators["bwl broodlord ms heal"] = [](PlayerbotAI* ai) { return new BwlBroodlordMsHealAction(ai); };
            creators["bwl firemaw los drop"] = [](PlayerbotAI* ai) { return new BwlFiremawLosDropAction(ai); };
            creators["bwl tranq boss"] = [](PlayerbotAI* ai) { return new BwlTranqBossAction(ai); };
            creators["bwl chromaggus cleanse"] = [](PlayerbotAI* ai) { return new BwlChromaggusCleanseAction(ai); };
            creators["bwl chromaggus sand"] = [](PlayerbotAI* ai) { return new BwlChromaggusSandAction(ai); };
            creators["bwl chromaggus breath los"] = [](PlayerbotAI* ai) { return new BwlChromaggusBreathLosAction(ai); };
            creators["bwl nefarian p1"] = [](PlayerbotAI* ai) { return new BwlNefarianP1Action(ai); };
            creators["bwl nefarian fear counter"] = [](PlayerbotAI* ai) { return new BwlNefarianFearCounterAction(ai); };
            creators["bwl nefarian decurse"] = [](PlayerbotAI* ai) { return new BwlNefarianDecurseAction(ai); };
            creators["bwl nefarian class call"] = [](PlayerbotAI* ai) { return new BwlNefarianClassCallAction(ai); };
            creators["bwl nefarian constructs"] = [](PlayerbotAI* ai) { return new BwlNefarianConstructAction(ai); };

            creators["enable jeklik fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable jeklik fight strategy", "+jeklik"); };
            creators["disable jeklik fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable jeklik fight strategy", "-jeklik"); };
            creators["enable venoxis fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable venoxis fight strategy", "+venoxis"); };
            creators["disable venoxis fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable venoxis fight strategy", "-venoxis"); };
            creators["enable marli fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable marli fight strategy", "+marli"); };
            creators["disable marli fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable marli fight strategy", "-marli"); };
            creators["enable mandokir fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable mandokir fight strategy", "+mandokir"); };
            creators["disable mandokir fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable mandokir fight strategy", "-mandokir"); };
            creators["enable thekal fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable thekal fight strategy", "+thekal"); };
            creators["disable thekal fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable thekal fight strategy", "-thekal"); };
            creators["enable arlokk fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable arlokk fight strategy", "+arlokk"); };
            creators["disable arlokk fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable arlokk fight strategy", "-arlokk"); };
            creators["enable jindo fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable jindo fight strategy", "+jindo"); };
            creators["disable jindo fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable jindo fight strategy", "-jindo"); };
            creators["enable hakkar fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable hakkar fight strategy", "+hakkar"); };
            creators["disable hakkar fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable hakkar fight strategy", "-hakkar"); };
            creators["enable edge of madness fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable edge of madness fight strategy", "+edge of madness"); };
            creators["disable edge of madness fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable edge of madness fight strategy", "-edge of madness"); };
            creators["enable gahzranka fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "enable gahzranka fight strategy", "+gahzranka"); };
            creators["disable gahzranka fight strategy"] = [](PlayerbotAI* ai) { return new ChangeAllStrategyAction(ai, "disable gahzranka fight strategy", "-gahzranka"); };
            creators["zg jeklik interrupt heal"] = [](PlayerbotAI* ai) { return new ZgJeklikInterruptHealAction(ai); };
            creators["zg jeklik bats"] = [](PlayerbotAI* ai) { return new ZgJeklikBatsAction(ai); };
            creators["zg jeklik range"] = [](PlayerbotAI* ai) { return new ZgJeklikRangeAction(ai); };
            creators["zg venoxis cobras"] = [](PlayerbotAI* ai) { return new ZgVenoxisCobrasAction(ai); };
            creators["zg venoxis purge"] = [](PlayerbotAI* ai) { return new ZgVenoxisPurgeAction(ai); };
            creators["zg venoxis spread"] = [](PlayerbotAI* ai) { return new ZgVenoxisSpreadRangeAction(ai); };
            creators["zg venoxis poison"] = [](PlayerbotAI* ai) { return new ZgVenoxisPoisonDodgeAction(ai); };
            creators["zg marli spiders"] = [](PlayerbotAI* ai) { return new ZgMarliSpidersAction(ai); };
            creators["zg marli drain life"] = [](PlayerbotAI* ai) { return new ZgMarliDrainLifeAction(ai); };
            creators["zg marli cleanse"] = [](PlayerbotAI* ai) { return new ZgMarliCleanseAction(ai); };
            creators["zg marli freedom taunt"] = [](PlayerbotAI* ai) { return new ZgMarliFreedomTauntAction(ai); };
            creators["zg mandokir gaze freeze"] = [](PlayerbotAI* ai) { return new ZgMandokirGazeFreezeAction(ai); };
            creators["zg mandokir ohgan"] = [](PlayerbotAI* ai) { return new ZgMandokirOhganAction(ai); };
            creators["zg mandokir taunt"] = [](PlayerbotAI* ai) { return new ZgMandokirTauntAction(ai); };
            creators["zg mandokir whirlwind"] = [](PlayerbotAI* ai) { return new ZgMandokirWhirlwindAction(ai); };
            creators["zg thekal balance"] = [](PlayerbotAI* ai) { return new ZgThekalBalanceAction(ai); };
            creators["zg thekal interrupt purge"] = [](PlayerbotAI* ai) { return new ZgThekalInterruptPurgeAction(ai); };
            creators["zg thekal tranq"] = [](PlayerbotAI* ai) { return new ZgThekalTranqAction(ai); };
            creators["zg thekal wall tank"] = [](PlayerbotAI* ai) { return new ZgThekalWallTankAction(ai); };
            creators["zg arlokk mark"] = [](PlayerbotAI* ai) { return new ZgArlokkMarkAction(ai); };
            creators["zg arlokk prowlers"] = [](PlayerbotAI* ai) { return new ZgArlokkProwlersAction(ai); };
            creators["zg arlokk taunt whirlwind"] = [](PlayerbotAI* ai) { return new ZgArlokkTauntWhirlwindAction(ai); };
            creators["zg jindo priority"] = [](PlayerbotAI* ai) { return new ZgJindoPriorityAction(ai); };
            creators["zg jindo dispel"] = [](PlayerbotAI* ai) { return new ZgJindoDispelAction(ai); };
            creators["zg jindo skeletons"] = [](PlayerbotAI* ai) { return new ZgJindoSkeletonsAction(ai); };
            creators["zg hakkar spread"] = [](PlayerbotAI* ai) { return new ZgHakkarSpreadAction(ai); };
            creators["zg hakkar mc cc"] = [](PlayerbotAI* ai) { return new ZgHakkarMcCcAction(ai); };
            creators["zg hakkar son soak"] = [](PlayerbotAI* ai) { return new ZgHakkarSonSoakAction(ai); };
            creators["zg edge of madness"] = [](PlayerbotAI* ai) { return new ZgEdgeOfMadnessAction(ai); };
            creators["zg gahzranka"] = [](PlayerbotAI* ai) { return new ZgGahzrankaAction(ai); };

            // Ruins of Ahn'Qiraj (Map 509) Actions
            creators["enable ruins of ahnqiraj strategy"] = [](PlayerbotAI* ai) { return new RuinsOfAhnqirajEnableDungeonStrategyAction(ai); };
            creators["disable ruins of ahnqiraj strategy"] = [](PlayerbotAI* ai) { return new RuinsOfAhnqirajDisableDungeonStrategyAction(ai); };
            creators["enable kurinnaxx fight strategy"] = [](PlayerbotAI* ai) { return new KurinnaxxEnableFightStrategyAction(ai); };
            creators["disable kurinnaxx fight strategy"] = [](PlayerbotAI* ai) { return new KurinnaxxDisableFightStrategyAction(ai); };
            creators["enable rajaxx fight strategy"] = [](PlayerbotAI* ai) { return new RajaxxEnableFightStrategyAction(ai); };
            creators["disable rajaxx fight strategy"] = [](PlayerbotAI* ai) { return new RajaxxDisableFightStrategyAction(ai); };
            creators["enable moam fight strategy"] = [](PlayerbotAI* ai) { return new MoamEnableFightStrategyAction(ai); };
            creators["disable moam fight strategy"] = [](PlayerbotAI* ai) { return new MoamDisableFightStrategyAction(ai); };
            creators["enable buru fight strategy"] = [](PlayerbotAI* ai) { return new BuruEnableFightStrategyAction(ai); };
            creators["disable buru fight strategy"] = [](PlayerbotAI* ai) { return new BuruDisableFightStrategyAction(ai); };
            creators["enable ayamiss fight strategy"] = [](PlayerbotAI* ai) { return new AyamissEnableFightStrategyAction(ai); };
            creators["disable ayamiss fight strategy"] = [](PlayerbotAI* ai) { return new AyamissDisableFightStrategyAction(ai); };
            creators["enable ossirian fight strategy"] = [](PlayerbotAI* ai) { return new OssirianEnableFightStrategyAction(ai); };
            creators["disable ossirian fight strategy"] = [](PlayerbotAI* ai) { return new OssirianDisableFightStrategyAction(ai); };
            creators["aq20 andorov start"] = [](PlayerbotAI* ai) { return new Aq20AndorovStartAction(ai); };
            creators["aq20 anubisath explode evacuate"] = [](PlayerbotAI* ai) { return new Aq20AnubisathExplodeEvacuateAction(ai); };
            creators["aq20 anubisath plague run out"] = [](PlayerbotAI* ai) { return new Aq20AnubisathPlagueRunOutAction(ai); };
            creators["aq20 anubisath meteor stack"] = [](PlayerbotAI* ai) { return new Aq20AnubisathMeteorStackAction(ai); };
            creators["kurinnaxx dodge sand trap"] = [](PlayerbotAI* ai) { return new KurinnaxxDodgeSandTrapAction(ai); };
            creators["kurinnaxx tank swap"] = [](PlayerbotAI* ai) { return new KurinnaxxTankSwapAction(ai); };
            creators["kurinnaxx flank position"] = [](PlayerbotAI* ai) { return new KurinnaxxFlankPositionAction(ai); };
            creators["rajaxx heal andorov"] = [](PlayerbotAI* ai) { return new RajaxxHealAndorovAction(ai); };
            creators["rajaxx target priority"] = [](PlayerbotAI* ai) { return new RajaxxTargetPriorityAction(ai); };
            creators["rajaxx purge enlarge"] = [](PlayerbotAI* ai) { return new RajaxxPurgeEnlargeAction(ai); };
            creators["rajaxx dodge lightning cloud"] = [](PlayerbotAI* ai) { return new RajaxxDodgeLightningCloudAction(ai); };
            creators["rajaxx wall tank"] = [](PlayerbotAI* ai) { return new RajaxxWallTankAction(ai); };
            creators["moam mana drain"] = [](PlayerbotAI* ai) { return new MoamManaDrainAction(ai); };
            creators["moam mana fiends"] = [](PlayerbotAI* ai) { return new MoamManaFiendsAction(ai); };
            creators["buru fixate kite"] = [](PlayerbotAI* ai) { return new BuruFixateKiteAction(ai); };
            creators["buru target priority"] = [](PlayerbotAI* ai) { return new BuruTargetPriorityAction(ai); };
            creators["buru creeping plague spread"] = [](PlayerbotAI* ai) { return new BuruCreepingPlagueSpreadAction(ai); };
            creators["ayamiss larva focus"] = [](PlayerbotAI* ai) { return new AyamissLarvaFocusAction(ai); };
            creators["ayamiss nr tank soak"] = [](PlayerbotAI* ai) { return new AyamissNrTankSoakAction(ai); };
            creators["ayamiss swarmer aoe"] = [](PlayerbotAI* ai) { return new AyamissSwarmerAoeAction(ai); };
            creators["ossirian dodge vortex"] = [](PlayerbotAI* ai) { return new OssirianDodgeVortexAction(ai); };
            creators["ossirian click crystal"] = [](PlayerbotAI* ai) { return new OssirianClickCrystalAction(ai); };
            creators["ossirian kite crystal"] = [](PlayerbotAI* ai) { return new OssirianKiteCrystalAction(ai); };
            creators["ossirian ot pickup"] = [](PlayerbotAI* ai) { return new OssirianOtPickupAction(ai); };
            creators["ossirian decurse"] = [](PlayerbotAI* ai) { return new OssirianDecurseAction(ai); };
            creators["ossirian weakness cast"] = [](PlayerbotAI* ai) { return new OssirianWeaknessCastAction(ai); };

            // Temple of Ahn'Qiraj (Map 531) Actions
            creators["enable temple of ahnqiraj strategy"] = [](PlayerbotAI* ai) { return new TempleOfAhnqirajEnableDungeonStrategyAction(ai); };
            creators["disable temple of ahnqiraj strategy"] = [](PlayerbotAI* ai) { return new TempleOfAhnqirajDisableDungeonStrategyAction(ai); };
            creators["enable skeram fight strategy"] = [](PlayerbotAI* ai) { return new SkeramEnableFightStrategyAction(ai); };
            creators["disable skeram fight strategy"] = [](PlayerbotAI* ai) { return new SkeramDisableFightStrategyAction(ai); };
            creators["enable bug trio fight strategy"] = [](PlayerbotAI* ai) { return new BugTrioEnableFightStrategyAction(ai); };
            creators["disable bug trio fight strategy"] = [](PlayerbotAI* ai) { return new BugTrioDisableFightStrategyAction(ai); };
            creators["enable sartura fight strategy"] = [](PlayerbotAI* ai) { return new SarturaEnableFightStrategyAction(ai); };
            creators["disable sartura fight strategy"] = [](PlayerbotAI* ai) { return new SarturaDisableFightStrategyAction(ai); };
            creators["enable fankriss fight strategy"] = [](PlayerbotAI* ai) { return new FankrissEnableFightStrategyAction(ai); };
            creators["disable fankriss fight strategy"] = [](PlayerbotAI* ai) { return new FankrissDisableFightStrategyAction(ai); };
            creators["enable viscidus fight strategy"] = [](PlayerbotAI* ai) { return new ViscidusEnableFightStrategyAction(ai); };
            creators["disable viscidus fight strategy"] = [](PlayerbotAI* ai) { return new ViscidusDisableFightStrategyAction(ai); };
            creators["enable huhuran fight strategy"] = [](PlayerbotAI* ai) { return new HuhuranEnableFightStrategyAction(ai); };
            creators["disable huhuran fight strategy"] = [](PlayerbotAI* ai) { return new HuhuranDisableFightStrategyAction(ai); };
            creators["enable twin emperors fight strategy"] = [](PlayerbotAI* ai) { return new TwinEmperorsEnableFightStrategyAction(ai); };
            creators["disable twin emperors fight strategy"] = [](PlayerbotAI* ai) { return new TwinEmperorsDisableFightStrategyAction(ai); };
            creators["enable ouro fight strategy"] = [](PlayerbotAI* ai) { return new OuroEnableFightStrategyAction(ai); };
            creators["disable ouro fight strategy"] = [](PlayerbotAI* ai) { return new OuroDisableFightStrategyAction(ai); };
            creators["enable cthun fight strategy"] = [](PlayerbotAI* ai) { return new CthunEnableFightStrategyAction(ai); };
            creators["disable cthun fight strategy"] = [](PlayerbotAI* ai) { return new CthunDisableFightStrategyAction(ai); };
            creators["aq40 andorgos shortcut"] = [](PlayerbotAI* ai) { return new AQ40AndorgosShortcutAction(ai); };
            creators["aq40 walk into ouro spawner"] = [](PlayerbotAI* ai) { return new AQ40WalkIntoOuroSpawnerAction(ai); };
            creators["aq40 sentinel focus"] = [](PlayerbotAI* ai) { return new AQ40SentinelFocusAction(ai); };
            creators["aq40 reflect stop cast"] = [](PlayerbotAI* ai) { return new AQ40ReflectStopCastAction(ai); };
            creators["aq40 defender run out"] = [](PlayerbotAI* ai) { return new AQ40DefenderRunOutAction(ai); };
            creators["aq40 obsidian mana drain"] = [](PlayerbotAI* ai) { return new AQ40ObsidianManaDrainAction(ai); };
            creators["aq40 cc mind controlled"] = [](PlayerbotAI* ai) { return new AQ40CcMindControlledAction(ai); };
            creators["skeram image focus"] = [](PlayerbotAI* ai) { return new SkeramImageFocusAction(ai); };
            creators["skeram interrupt"] = [](PlayerbotAI* ai) { return new SkeramInterruptAction(ai); };
            creators["skeram tank position"] = [](PlayerbotAI* ai) { return new SkeramTankPositionAction(ai); };
            creators["bug trio kill priority"] = [](PlayerbotAI* ai) { return new BugTrioKillPriorityAction(ai); };
            creators["bug trio tank split"] = [](PlayerbotAI* ai) { return new BugTrioTankSplitAction(ai); };
            creators["bug trio interrupt heal"] = [](PlayerbotAI* ai) { return new BugTrioInterruptHealAction(ai); };
            creators["bug trio fear counter"] = [](PlayerbotAI* ai) { return new BugTrioFearCounterAction(ai); };
            creators["sartura guard focus"] = [](PlayerbotAI* ai) { return new SarturaGuardFocusAction(ai); };
            creators["sartura stun"] = [](PlayerbotAI* ai) { return new SarturaStunAction(ai); };
            creators["sartura whirlwind run out"] = [](PlayerbotAI* ai) { return new SarturaWhirlwindRunOutAction(ai); };
            creators["fankriss worm focus"] = [](PlayerbotAI* ai) { return new FankrissWormFocusAction(ai); };
            creators["fankriss hatchling focus"] = [](PlayerbotAI* ai) { return new FankrissHatchlingFocusAction(ai); };
            creators["fankriss tank swap"] = [](PlayerbotAI* ai) { return new FankrissTankSwapAction(ai); };
            creators["viscidus equip frost wand"] = [](PlayerbotAI* ai) { return new ViscidusEquipFrostWandAction(ai); };
            creators["viscidus frost phase"] = [](PlayerbotAI* ai) { return new ViscidusFrostPhaseAction(ai); };
            creators["viscidus frozen shatter"] = [](PlayerbotAI* ai) { return new ViscidusFrozenShatterAction(ai); };
            creators["viscidus glob focus"] = [](PlayerbotAI* ai) { return new ViscidusGlobFocusAction(ai); };
            creators["huhuran frenzy"] = [](PlayerbotAI* ai) { return new HuhuranFrenzyAction(ai); };
            creators["huhuran wyvern tank dispel"] = [](PlayerbotAI* ai) { return new HuhuranWyvernTankDispelAction(ai); };
            creators["huhuran ranged spread"] = [](PlayerbotAI* ai) { return new HuhuranRangedSpreadAction(ai); };
            creators["huhuran berserk soak"] = [](PlayerbotAI* ai) { return new HuhuranBerserkSoakAction(ai); };
            creators["twin emperors position and taunt"] = [](PlayerbotAI* ai) { return new TwinEmperorsPositionAndTauntAction(ai); };
            creators["twin emperors hazard dodge"] = [](PlayerbotAI* ai) { return new TwinEmperorsHazardDodgeAction(ai); };
            creators["twin emperors bug focus"] = [](PlayerbotAI* ai) { return new TwinEmperorsBugFocusAction(ai); };
            creators["ouro tank swap"] = [](PlayerbotAI* ai) { return new OuroTankSwapAction(ai); };
            creators["ouro dirt mound kite"] = [](PlayerbotAI* ai) { return new OuroDirtMoundKiteAction(ai); };
            creators["ouro scarab focus"] = [](PlayerbotAI* ai) { return new OuroScarabFocusAction(ai); };
            creators["cthun p1 spread"] = [](PlayerbotAI* ai) { return new CthunP1SpreadAction(ai); };
            creators["cthun tentacle focus"] = [](PlayerbotAI* ai) { return new CthunTentacleFocusAction(ai); };
            creators["cthun interrupt"] = [](PlayerbotAI* ai) { return new CthunInterruptAction(ai); };
            creators["cthun dark glare rotate"] = [](PlayerbotAI* ai) { return new CthunDarkGlareRotateAction(ai); };
            creators["cthun p2 outside focus"] = [](PlayerbotAI* ai) { return new CthunP2OutsideFocusAction(ai); };
            creators["cthun stomach exit"] = [](PlayerbotAI* ai) { return new CthunStomachExitAction(ai); };
            creators["cthun flesh tentacle focus"] = [](PlayerbotAI* ai) { return new CthunFleshTentacleFocusAction(ai); };
            creators["cthun weakened burn"] = [](PlayerbotAI* ai) { return new CthunWeakenedBurnAction(ai); };

            creators["enable netherspite fight strategy"] = [](PlayerbotAI* ai) { return new NetherspiteEnableFightStrategyAction(ai); };
            creators["disable netherspite fight strategy"] = [](PlayerbotAI* ai) { return new NetherspiteDisableFightStrategyAction(ai); };
            creators["move away from void zone"] = [](PlayerbotAI* ai) { return new VoidZoneMoveAwayAction(ai); };
            creators["add nether portal - perseverence for tank"] = [](PlayerbotAI* ai) { return new AddNetherPortalPerseverenceForTankAction(ai); };
            creators["remove nether portal buffs from netherspite"] = [](PlayerbotAI* ai) { return new RemoveNetherPortalBuffsFromNetherspiteAction(ai); };
            creators["remove nether portal - perseverence"] = [](PlayerbotAI* ai) { return new RemoveNetherPortalPerseverenceAction(ai); };
            creators["remove nether portal - serenity"] = [](PlayerbotAI* ai) { return new RemoveNetherPortalSerenityAction(ai); };
            creators["remove nether portal - dominance"] = [](PlayerbotAI* ai) { return new RemoveNetherPortalDominanceAction(ai); };

            creators["enable shade of aran fight strategy"] = [](PlayerbotAI* ai) { return new ShadeOfAranEnableFightStrategyAction(ai); };
            creators["disable shade of aran fight strategy"] = [](PlayerbotAI* ai) { return new ShadeOfAranDisableFightStrategyAction(ai); };
            creators["start aran fire phase"] = [](PlayerbotAI* ai) { return new ShadeOfAranFirePhaseStartedAction(ai); };
            creators["start aran frost phase"] = [](PlayerbotAI* ai) { return new ShadeOfAranFrostPhaseStartedAction(ai); };
            creators["start aran arcane phase"] = [](PlayerbotAI* ai) { return new ShadeOfAranArcanePhaseStartedAction(ai); };
            creators["end aran arcane phase"] = [](PlayerbotAI* ai) { return new ShadeOfAranArcanePhaseEndedAction(ai); };
            creators["start aran elementals"] = [](PlayerbotAI* ai) { return new ShadeOfAranElementalsAction(ai); };
            creators["move away from shade of aran"] = [](PlayerbotAI* ai) { return new ShadeOfAranMoveAwayAction(ai); };
            creators["enable big bad wolf fight strategy"] = [](PlayerbotAI* ai) { return new BigBadWolfEnableFightStrategyAction(ai); };
            creators["disable big bad wolf fight strategy"] = [](PlayerbotAI* ai) { return new BigBadWolfDisableFightStrategyAction(ai); };
            creators["move away from big bad wolf"] = [](PlayerbotAI* ai) { return new BigBadWolfMoveAwayAction(ai); };

            creators["enable prince malchezaar fight strategy"] = [](PlayerbotAI* ai) { return new PrinceMalchezaarEnableFightStrategyAction(ai); };
            creators["disable prince malchezaar fight strategy"] = [](PlayerbotAI* ai) { return new PrinceMalchezaarDisableFightStrategyAction(ai); };
            creators["move away from netherspite infernal"] = [](PlayerbotAI* ai) { return new NetherspiteInfernalMoveAwayAction(ai); };
            creators["move away from prince malchezaar"] = [](PlayerbotAI* ai) { return new PrinceMalchezaarMoveAwayAction(ai); };

            creators["enable four horseman fight strategy"] = [](PlayerbotAI* ai) { return new FourHorsemanEnableFightStrategyAction(ai); };
            creators["disable four horseman fight strategy"] = [](PlayerbotAI* ai) { return new FourHorsemanDisableFightStrategyAction(ai); };
            creators["move away from naxx living poison"] = [](PlayerbotAI* ai) { return new MoveAwayFromNaxxLivingPoisonAction(ai); };
            creators["enable anubrekhan fight strategy"] = [](PlayerbotAI* ai) { return new AnubRekhanEnableFightStrategyAction(ai); };
            creators["disable anubrekhan fight strategy"] = [](PlayerbotAI* ai) { return new AnubRekhanDisableFightStrategyAction(ai); };
            creators["enable faerlina fight strategy"] = [](PlayerbotAI* ai) { return new FaerlinaEnableFightStrategyAction(ai); };
            creators["disable faerlina fight strategy"] = [](PlayerbotAI* ai) { return new FaerlinaDisableFightStrategyAction(ai); };
            creators["enable maexxna fight strategy"] = [](PlayerbotAI* ai) { return new MaexxnaEnableFightStrategyAction(ai); };
            creators["disable maexxna fight strategy"] = [](PlayerbotAI* ai) { return new MaexxnaDisableFightStrategyAction(ai); };
            creators["enable noth fight strategy"] = [](PlayerbotAI* ai) { return new NothEnableFightStrategyAction(ai); };
            creators["disable noth fight strategy"] = [](PlayerbotAI* ai) { return new NothDisableFightStrategyAction(ai); };
            creators["enable heigan fight strategy"] = [](PlayerbotAI* ai) { return new HeiganEnableFightStrategyAction(ai); };
            creators["disable heigan fight strategy"] = [](PlayerbotAI* ai) { return new HeiganDisableFightStrategyAction(ai); };
            creators["enable loatheb fight strategy"] = [](PlayerbotAI* ai) { return new LoathebEnableFightStrategyAction(ai); };
            creators["disable loatheb fight strategy"] = [](PlayerbotAI* ai) { return new LoathebDisableFightStrategyAction(ai); };
            creators["enable razuvious fight strategy"] = [](PlayerbotAI* ai) { return new RazuviousEnableFightStrategyAction(ai); };
            creators["disable razuvious fight strategy"] = [](PlayerbotAI* ai) { return new RazuviousDisableFightStrategyAction(ai); };
            creators["enable gothik fight strategy"] = [](PlayerbotAI* ai) { return new GothikEnableFightStrategyAction(ai); };
            creators["disable gothik fight strategy"] = [](PlayerbotAI* ai) { return new GothikDisableFightStrategyAction(ai); };
            creators["enable patchwerk fight strategy"] = [](PlayerbotAI* ai) { return new PatchwerkEnableFightStrategyAction(ai); };
            creators["disable patchwerk fight strategy"] = [](PlayerbotAI* ai) { return new PatchwerkDisableFightStrategyAction(ai); };
            creators["enable grobbulus fight strategy"] = [](PlayerbotAI* ai) { return new GrobbulusEnableFightStrategyAction(ai); };
            creators["disable grobbulus fight strategy"] = [](PlayerbotAI* ai) { return new GrobbulusDisableFightStrategyAction(ai); };
            creators["enable gluth fight strategy"] = [](PlayerbotAI* ai) { return new GluthEnableFightStrategyAction(ai); };
            creators["disable gluth fight strategy"] = [](PlayerbotAI* ai) { return new GluthDisableFightStrategyAction(ai); };
            creators["enable thaddius fight strategy"] = [](PlayerbotAI* ai) { return new ThaddiusEnableFightStrategyAction(ai); };
            creators["disable thaddius fight strategy"] = [](PlayerbotAI* ai) { return new ThaddiusDisableFightStrategyAction(ai); };
            creators["enable sapphiron fight strategy"] = [](PlayerbotAI* ai) { return new SapphironEnableFightStrategyAction(ai); };
            creators["disable sapphiron fight strategy"] = [](PlayerbotAI* ai) { return new SapphironDisableFightStrategyAction(ai); };
            creators["enable kelthuzad fight strategy"] = [](PlayerbotAI* ai) { return new KelThuzadEnableFightStrategyAction(ai); };
            creators["disable kelthuzad fight strategy"] = [](PlayerbotAI* ai) { return new KelThuzadDisableFightStrategyAction(ai); };
            creators["anubrekhan locust swarm"] = [](PlayerbotAI* ai) { return new AnubRekhanLocustSwarmAction(ai); };
            creators["anubrekhan add control"] = [](PlayerbotAI* ai) { return new AnubRekhanAddControlAction(ai); };
            creators["anubrekhan impale spread"] = [](PlayerbotAI* ai) { return new AnubRekhanImpaleSpreadAction(ai); };
            creators["faerlina rain of fire"] = [](PlayerbotAI* ai) { return new FaerlinaRainOfFireAction(ai); };
            creators["faerlina worshipper control"] = [](PlayerbotAI* ai) { return new FaerlinaWorshipperControlAction(ai); };
            creators["faerlina follower focus"] = [](PlayerbotAI* ai) { return new FaerlinaFollowerFocusAction(ai); };
            creators["maexxna web spray prep"] = [](PlayerbotAI* ai) { return new MaexxnaWebSprayPrepAction(ai); };
            creators["maexxna web wrap focus"] = [](PlayerbotAI* ai) { return new MaexxnaWebWrapFocusAction(ai); };
            creators["maexxna spiderlings"] = [](PlayerbotAI* ai) { return new MaexxnaSpiderlingsAction(ai); };
            creators["noth decurse"] = [](PlayerbotAI* ai) { return new NothDecurseAction(ai); };
            creators["noth cripple dispel"] = [](PlayerbotAI* ai) { return new NothCrippleDispelAction(ai); };
            creators["noth blink threat hold"] = [](PlayerbotAI* ai) { return new NothBlinkThreatHoldAction(ai); };
            creators["noth add focus"] = [](PlayerbotAI* ai) { return new NothAddFocusAction(ai); };
            creators["heigan dance"] = [](PlayerbotAI* ai) { return new HeiganDanceAction(ai); };
            creators["heigan decrepit fever cleanse"] = [](PlayerbotAI* ai) { return new HeiganDecrepitFeverCleanseAction(ai); };
            creators["loatheb doom survival"] = [](PlayerbotAI* ai) { return new LoathebDoomSurvivalAction(ai); };
            creators["loatheb heal chain"] = [](PlayerbotAI* ai) { return new LoathebHealChainAction(ai); };
            creators["loatheb spore rotation"] = [](PlayerbotAI* ai) { return new LoathebSporeRotationAction(ai); };
            creators["razuvious understudy control"] = [](PlayerbotAI* ai) { return new RazuviousUnderstudyControlAction(ai); };
            creators["razuvious shout range"] = [](PlayerbotAI* ai) { return new RazuviousShoutRangeAction(ai); };
            creators["gothik side position"] = [](PlayerbotAI* ai) { return new GothikSidePositionAction(ai); };
            creators["gothik target select"] = [](PlayerbotAI* ai) { return new GothikTargetSelectAction(ai); };
            creators["four horseman position"] = [](PlayerbotAI* ai) { return new FourHorsemanPositionAction(ai); };
            creators["patchwerk hateful soak"] = [](PlayerbotAI* ai) { return new PatchwerkHatefulSoakAction(ai); };
            creators["grobbulus injection runout"] = [](PlayerbotAI* ai) { return new GrobbulusInjectionRunoutAction(ai); };
            creators["grobbulus wall kite"] = [](PlayerbotAI* ai) { return new GrobbulusWallKiteAction(ai); };
            creators["grobbulus raid behind"] = [](PlayerbotAI* ai) { return new GrobbulusRaidBehindAction(ai); };
            creators["gluth frenzy tranq"] = [](PlayerbotAI* ai) { return new GluthFrenzyTranqAction(ai); };
            creators["gluth mortal wound swap"] = [](PlayerbotAI* ai) { return new GluthMortalWoundSwapAction(ai); };
            creators["gluth decimate chow"] = [](PlayerbotAI* ai) { return new GluthDecimateChowAction(ai); };
            creators["gluth chow kite"] = [](PlayerbotAI* ai) { return new GluthChowKiteAction(ai); };
            creators["thaddius polarity position"] = [](PlayerbotAI* ai) { return new ThaddiusPolarityPositionAction(ai); };
            creators["thaddius ledge jump"] = [](PlayerbotAI* ai) { return new ThaddiusLedgeJumpAction(ai); };
            creators["thaddius phase1 split"] = [](PlayerbotAI* ai) { return new ThaddiusPhase1SplitAction(ai); };
            creators["sapphiron air iceblock los"] = [](PlayerbotAI* ai) { return new SapphironAirIceblockLosAction(ai); };
            creators["sapphiron decurse"] = [](PlayerbotAI* ai) { return new SapphironDecurseAction(ai); };
            creators["sapphiron blizzard dodge"] = [](PlayerbotAI* ai) { return new SapphironBlizzardDodgeAction(ai); };
            creators["sapphiron spread"] = [](PlayerbotAI* ai) { return new SapphironSpreadAction(ai); };
            creators["kelthuzad shadow fissure dodge"] = [](PlayerbotAI* ai) { return new KelThuzadShadowFissureDodgeAction(ai); };
            creators["kelthuzad frostbolt kick"] = [](PlayerbotAI* ai) { return new KelThuzadFrostboltKickAction(ai); };
            creators["kelthuzad frost blast heal"] = [](PlayerbotAI* ai) { return new KelThuzadFrostBlastHealAction(ai); };
            creators["kelthuzad mind control cc"] = [](PlayerbotAI* ai) { return new KelThuzadMindControlCcAction(ai); };
            creators["kelthuzad guardian shackle"] = [](PlayerbotAI* ai) { return new KelThuzadGuardianShackleAction(ai); };
            creators["kelthuzad phase1 position"] = [](PlayerbotAI* ai) { return new KelThuzadPhase1PositionAction(ai); };
            creators["kelthuzad spread"] = [](PlayerbotAI* ai) { return new KelThuzadSpreadAction(ai); };

            creators["enable nethermancer sepethrea fight strategy"] = [](PlayerbotAI* ai) { return new NethermancerSepethreaEnableFightStrategyAction(ai); };
            creators["disable nethermancer sepethrea fight strategy"] = [](PlayerbotAI* ai) { return new NethermancerSepethreaDisableFightStrategyAction(ai); };
            creators["move away from raging flames"] = [](PlayerbotAI* ai) { return new RagingFlamesMoveAwayAction(ai); };

            creators["move away from specific creatures"] = [](PlayerbotAI* ai) { return new MoveAwayFromSpecificCreatures(ai); };
            creators["classic dungeon progress"] = [](PlayerbotAI* ai) { return new ClassicDungeonProgressAction(ai); };
            creators["classic dungeon combat"] = [](PlayerbotAI* ai) { return new ClassicDungeonCombatAction(ai); };

            // Scarlet Monastery actions
            creators["enable scarlet monastery strategy"] = [](PlayerbotAI* ai) { return new SmEnableDungeonStrategyAction(ai); };
            creators["disable scarlet monastery strategy"] = [](PlayerbotAI* ai) { return new SmDisableDungeonStrategyAction(ai); };
            creators["enable sm thalnos fight strategy"] = [](PlayerbotAI* ai) { return new SmEnableThalnosAction(ai); };
            creators["disable sm thalnos fight strategy"] = [](PlayerbotAI* ai) { return new SmDisableThalnosAction(ai); };
            creators["enable sm loksey fight strategy"] = [](PlayerbotAI* ai) { return new SmEnableLokseyAction(ai); };
            creators["disable sm loksey fight strategy"] = [](PlayerbotAI* ai) { return new SmDisableLokseyAction(ai); };
            creators["enable sm doan fight strategy"] = [](PlayerbotAI* ai) { return new SmEnableDoanAction(ai); };
            creators["disable sm doan fight strategy"] = [](PlayerbotAI* ai) { return new SmDisableDoanAction(ai); };
            creators["enable sm herod fight strategy"] = [](PlayerbotAI* ai) { return new SmEnableHerodAction(ai); };
            creators["disable sm herod fight strategy"] = [](PlayerbotAI* ai) { return new SmDisableHerodAction(ai); };
            creators["enable sm fairbanks fight strategy"] = [](PlayerbotAI* ai) { return new SmEnableFairbanksAction(ai); };
            creators["disable sm fairbanks fight strategy"] = [](PlayerbotAI* ai) { return new SmDisableFairbanksAction(ai); };
            creators["enable sm cathedral fight strategy"] = [](PlayerbotAI* ai) { return new SmEnableCathedralAction(ai); };
            creators["disable sm cathedral fight strategy"] = [](PlayerbotAI* ai) { return new SmDisableCathedralAction(ai); };
            creators["sm doan evade"] = [](PlayerbotAI* ai) { return new SmDoanEvadeAction(ai); };
            creators["sm doan restore pet"] = [](PlayerbotAI* ai) { return new SmDoanRestorePetAction(ai); };
            creators["sm doan dispel"] = [](PlayerbotAI* ai) { return new SmDoanDispelAction(ai); };
            creators["sm herod evade"] = [](PlayerbotAI* ai) { return new SmHerodEvadeAction(ai); };
            creators["sm herod restore pet"] = [](PlayerbotAI* ai) { return new SmHerodRestorePetAction(ai); };
            creators["sm fairbanks interrupt"] = [](PlayerbotAI* ai) { return new SmFairbanksInterruptAction(ai); };
            creators["sm fairbanks purge"] = [](PlayerbotAI* ai) { return new SmFairbanksPurgeAction(ai); };
            creators["sm fairbanks decurse"] = [](PlayerbotAI* ai) { return new SmFairbanksDecurseAction(ai); };
            creators["sm fairbanks dispel"] = [](PlayerbotAI* ai) { return new SmFairbanksDispelAction(ai); };
            creators["sm cathedral interrupt"] = [](PlayerbotAI* ai) { return new SmCathedralInterruptAction(ai); };
            creators["sm cathedral switch whitemane"] = [](PlayerbotAI* ai) { return new SmCathedralSwitchWhitemaneAction(ai); };
            creators["sm cathedral tank both"] = [](PlayerbotAI* ai) { return new SmCathedralTankBothAction(ai); };
            creators["sm cathedral purge"] = [](PlayerbotAI* ai) { return new SmCathedralPurgeAction(ai); };
            creators["sm cathedral dispel mc"] = [](PlayerbotAI* ai) { return new SmCathedralDispelMcAction(ai); };

            // Classic Mid-Tier Dungeon actions (8 dungeons, 24 bosses)
            creators["enable shadowfang keep strategy"] = [](PlayerbotAI* ai) { return new SfkEnableDungeonAction(ai); };
            creators["disable shadowfang keep strategy"] = [](PlayerbotAI* ai) { return new SfkDisableDungeonAction(ai); };
            creators["enable blackfathom deeps strategy"] = [](PlayerbotAI* ai) { return new BfdEnableDungeonAction(ai); };
            creators["disable blackfathom deeps strategy"] = [](PlayerbotAI* ai) { return new BfdDisableDungeonAction(ai); };
            creators["enable gnomeregan strategy"] = [](PlayerbotAI* ai) { return new GnomerEnableDungeonAction(ai); };
            creators["disable gnomeregan strategy"] = [](PlayerbotAI* ai) { return new GnomerDisableDungeonAction(ai); };
            creators["enable razorfen downs strategy"] = [](PlayerbotAI* ai) { return new RfdEnableDungeonAction(ai); };
            creators["disable razorfen downs strategy"] = [](PlayerbotAI* ai) { return new RfdDisableDungeonAction(ai); };
            creators["enable uldaman strategy"] = [](PlayerbotAI* ai) { return new UldEnableDungeonAction(ai); };
            creators["disable uldaman strategy"] = [](PlayerbotAI* ai) { return new UldDisableDungeonAction(ai); };
            creators["enable zulfarrak strategy"] = [](PlayerbotAI* ai) { return new ZfEnableDungeonAction(ai); };
            creators["disable zulfarrak strategy"] = [](PlayerbotAI* ai) { return new ZfDisableDungeonAction(ai); };
            creators["enable maraudon strategy"] = [](PlayerbotAI* ai) { return new MaraEnableDungeonAction(ai); };
            creators["disable maraudon strategy"] = [](PlayerbotAI* ai) { return new MaraDisableDungeonAction(ai); };
            creators["enable sunken temple strategy"] = [](PlayerbotAI* ai) { return new StEnableDungeonAction(ai); };
            creators["disable sunken temple strategy"] = [](PlayerbotAI* ai) { return new StDisableDungeonAction(ai); };

            creators["enable sfk arugal fight strategy"] = [](PlayerbotAI* ai) { return new SfkEnableArugalAction(ai); };
            creators["disable sfk arugal fight strategy"] = [](PlayerbotAI* ai) { return new SfkDisableArugalAction(ai); };
            creators["enable sfk nandos fight strategy"] = [](PlayerbotAI* ai) { return new SfkEnableNandosAction(ai); };
            creators["disable sfk nandos fight strategy"] = [](PlayerbotAI* ai) { return new SfkDisableNandosAction(ai); };
            creators["enable sfk odo fight strategy"] = [](PlayerbotAI* ai) { return new SfkEnableOdoAction(ai); };
            creators["disable sfk odo fight strategy"] = [](PlayerbotAI* ai) { return new SfkDisableOdoAction(ai); };
            creators["sfk arugal decurse"] = [](PlayerbotAI* ai) { return new SfkArugalDecurseAction(ai); };
            creators["sfk arugal interrupt"] = [](PlayerbotAI* ai) { return new SfkArugalInterruptAction(ai); };
            creators["sfk arugal reposition"] = [](PlayerbotAI* ai) { return new SfkArugalRepositionAction(ai); };
            creators["sfk nandos worgs"] = [](PlayerbotAI* ai) { return new SfkNandosWorgsAction(ai); };
            creators["sfk odo rage"] = [](PlayerbotAI* ai) { return new SfkOdoRageAction(ai); };

            creators["enable bfd kelris fight strategy"] = [](PlayerbotAI* ai) { return new BfdEnableKelrisAction(ai); };
            creators["disable bfd kelris fight strategy"] = [](PlayerbotAI* ai) { return new BfdDisableKelrisAction(ai); };
            creators["enable bfd akumai fight strategy"] = [](PlayerbotAI* ai) { return new BfdEnableAkumaiAction(ai); };
            creators["disable bfd akumai fight strategy"] = [](PlayerbotAI* ai) { return new BfdDisableAkumaiAction(ai); };
            creators["bfd kelris interrupt"] = [](PlayerbotAI* ai) { return new BfdKelrisInterruptAction(ai); };
            creators["bfd kelris dispel"] = [](PlayerbotAI* ai) { return new BfdKelrisDispelAction(ai); };
            creators["bfd akumai poison"] = [](PlayerbotAI* ai) { return new BfdAkumaiPoisonAction(ai); };
            creators["bfd akumai flank"] = [](PlayerbotAI* ai) { return new BfdAkumaiFlankAction(ai); };

            creators["enable gnomer electrocutioner fight strategy"] = [](PlayerbotAI* ai) { return new GnomerEnableElectrocutionerAction(ai); };
            creators["disable gnomer electrocutioner fight strategy"] = [](PlayerbotAI* ai) { return new GnomerDisableElectrocutionerAction(ai); };
            creators["enable gnomer pummeler fight strategy"] = [](PlayerbotAI* ai) { return new GnomerEnablePummelerAction(ai); };
            creators["disable gnomer pummeler fight strategy"] = [](PlayerbotAI* ai) { return new GnomerDisablePummelerAction(ai); };
            creators["enable gnomer thermaplugg fight strategy"] = [](PlayerbotAI* ai) { return new GnomerEnableThermapluggAction(ai); };
            creators["disable gnomer thermaplugg fight strategy"] = [](PlayerbotAI* ai) { return new GnomerDisableThermapluggAction(ai); };
            creators["gnomer electrocutioner interrupt"] = [](PlayerbotAI* ai) { return new GnomerElectrocutionerInterruptAction(ai); };
            creators["gnomer electrocutioner spread"] = [](PlayerbotAI* ai) { return new GnomerElectrocutionerSpreadAction(ai); };
            creators["gnomer pummeler flank"] = [](PlayerbotAI* ai) { return new GnomerPummelerFlankAction(ai); };
            creators["gnomer thermaplugg bomb evade"] = [](PlayerbotAI* ai) { return new GnomerThermapluggBombEvadeAction(ai); };
            creators["gnomer thermaplugg bomb focus"] = [](PlayerbotAI* ai) { return new GnomerThermapluggBombFocusAction(ai); };
            creators["gnomer thermaplugg taunt"] = [](PlayerbotAI* ai) { return new GnomerThermapluggTauntAction(ai); };

            creators["enable rfd amnennar fight strategy"] = [](PlayerbotAI* ai) { return new RfdEnableAmnennarAction(ai); };
            creators["disable rfd amnennar fight strategy"] = [](PlayerbotAI* ai) { return new RfdDisableAmnennarAction(ai); };
            creators["enable rfd plaguemaw fight strategy"] = [](PlayerbotAI* ai) { return new RfdEnablePlaguemawAction(ai); };
            creators["disable rfd plaguemaw fight strategy"] = [](PlayerbotAI* ai) { return new RfdDisablePlaguemawAction(ai); };
            creators["enable rfd mordresh fight strategy"] = [](PlayerbotAI* ai) { return new RfdEnableMordreshAction(ai); };
            creators["disable rfd mordresh fight strategy"] = [](PlayerbotAI* ai) { return new RfdDisableMordreshAction(ai); };
            creators["rfd amnennar interrupt"] = [](PlayerbotAI* ai) { return new RfdAmnennarInterruptAction(ai); };
            creators["rfd amnennar spectres"] = [](PlayerbotAI* ai) { return new RfdAmnennarSpectresAction(ai); };
            creators["rfd amnennar dispel"] = [](PlayerbotAI* ai) { return new RfdAmnennarDispelAction(ai); };
            creators["rfd plaguemaw disease"] = [](PlayerbotAI* ai) { return new RfdPlaguemawDiseaseAction(ai); };
            creators["rfd mordresh interrupt"] = [](PlayerbotAI* ai) { return new RfdMordreshInterruptAction(ai); };

            creators["enable uld archaedas fight strategy"] = [](PlayerbotAI* ai) { return new UldEnableArchaedasAction(ai); };
            creators["disable uld archaedas fight strategy"] = [](PlayerbotAI* ai) { return new UldDisableArchaedasAction(ai); };
            creators["enable uld ironaya fight strategy"] = [](PlayerbotAI* ai) { return new UldEnableIronayaAction(ai); };
            creators["disable uld ironaya fight strategy"] = [](PlayerbotAI* ai) { return new UldDisableIronayaAction(ai); };
            creators["enable uld stone keeper fight strategy"] = [](PlayerbotAI* ai) { return new UldEnableStoneKeeperAction(ai); };
            creators["disable uld stone keeper fight strategy"] = [](PlayerbotAI* ai) { return new UldDisableStoneKeeperAction(ai); };
            creators["uld archaedas adds"] = [](PlayerbotAI* ai) { return new UldArchaedasAddsAction(ai); };
            creators["uld ironaya flank taunt"] = [](PlayerbotAI* ai) { return new UldIronayaFlankTauntAction(ai); };
            creators["uld stone keeper evade"] = [](PlayerbotAI* ai) { return new UldStoneKeeperEvadeAction(ai); };

            creators["enable zf zumrah fight strategy"] = [](PlayerbotAI* ai) { return new ZfEnableZumrahAction(ai); };
            creators["disable zf zumrah fight strategy"] = [](PlayerbotAI* ai) { return new ZfDisableZumrahAction(ai); };
            creators["enable zf gahzrilla fight strategy"] = [](PlayerbotAI* ai) { return new ZfEnableGahzrillaAction(ai); };
            creators["disable zf gahzrilla fight strategy"] = [](PlayerbotAI* ai) { return new ZfDisableGahzrillaAction(ai); };
            creators["enable zf antusul fight strategy"] = [](PlayerbotAI* ai) { return new ZfEnableAntusulAction(ai); };
            creators["disable zf antusul fight strategy"] = [](PlayerbotAI* ai) { return new ZfDisableAntusulAction(ai); };
            creators["enable zf ukorz fight strategy"] = [](PlayerbotAI* ai) { return new ZfEnableUkorzAction(ai); };
            creators["disable zf ukorz fight strategy"] = [](PlayerbotAI* ai) { return new ZfDisableUkorzAction(ai); };
            creators["zf zumrah interrupt"] = [](PlayerbotAI* ai) { return new ZfZumrahInterruptAction(ai); };
            creators["zf zumrah ward adds"] = [](PlayerbotAI* ai) { return new ZfZumrahWardAddsAction(ai); };
            creators["zf gahzrilla dispel"] = [](PlayerbotAI* ai) { return new ZfGahzrillaDispelAction(ai); };
            creators["zf gahzrilla taunt"] = [](PlayerbotAI* ai) { return new ZfGahzrillaTauntAction(ai); };
            creators["zf antusul interrupt"] = [](PlayerbotAI* ai) { return new ZfAntusulInterruptAction(ai); };
            creators["zf antusul totems adds"] = [](PlayerbotAI* ai) { return new ZfAntusulTotemsAddsAction(ai); };
            creators["zf ukorz adds flank"] = [](PlayerbotAI* ai) { return new ZfUkorzAddsFlankAction(ai); };

            creators["enable mara princess fight strategy"] = [](PlayerbotAI* ai) { return new MaraEnablePrincessAction(ai); };
            creators["disable mara princess fight strategy"] = [](PlayerbotAI* ai) { return new MaraDisablePrincessAction(ai); };
            creators["enable mara noxxion fight strategy"] = [](PlayerbotAI* ai) { return new MaraEnableNoxxionAction(ai); };
            creators["disable mara noxxion fight strategy"] = [](PlayerbotAI* ai) { return new MaraDisableNoxxionAction(ai); };
            creators["enable mara celebras fight strategy"] = [](PlayerbotAI* ai) { return new MaraEnableCelebrasAction(ai); };
            creators["disable mara celebras fight strategy"] = [](PlayerbotAI* ai) { return new MaraDisableCelebrasAction(ai); };
            creators["enable mara gizlock fight strategy"] = [](PlayerbotAI* ai) { return new MaraEnableGizlockAction(ai); };
            creators["disable mara gizlock fight strategy"] = [](PlayerbotAI* ai) { return new MaraDisableGizlockAction(ai); };
            creators["enable mara landslide fight strategy"] = [](PlayerbotAI* ai) { return new MaraEnableLandslideAction(ai); };
            creators["disable mara landslide fight strategy"] = [](PlayerbotAI* ai) { return new MaraDisableLandslideAction(ai); };
            creators["mara princess evade"] = [](PlayerbotAI* ai) { return new MaraPrincessEvadeAction(ai); };
            creators["mara princess fear"] = [](PlayerbotAI* ai) { return new MaraPrincessFearAction(ai); };
            creators["mara princess taunt"] = [](PlayerbotAI* ai) { return new MaraPrincessTauntAction(ai); };
            creators["mara noxxion spawns"] = [](PlayerbotAI* ai) { return new MaraNoxxionSpawnsAction(ai); };
            creators["mara noxxion poison"] = [](PlayerbotAI* ai) { return new MaraNoxxionPoisonAction(ai); };
            creators["mara celebras interrupt"] = [](PlayerbotAI* ai) { return new MaraCelebrasInterruptAction(ai); };
            creators["mara celebras adds"] = [](PlayerbotAI* ai) { return new MaraCelebrasAddsAction(ai); };
            creators["mara celebras dispel"] = [](PlayerbotAI* ai) { return new MaraCelebrasDispelAction(ai); };
            creators["mara gizlock flank spread"] = [](PlayerbotAI* ai) { return new MaraGizlockFlankSpreadAction(ai); };
            creators["mara landslide adds taunt"] = [](PlayerbotAI* ai) { return new MaraLandslideAddsTauntAction(ai); };

            creators["enable st eranikus fight strategy"] = [](PlayerbotAI* ai) { return new StEnableEranikusAction(ai); };
            creators["disable st eranikus fight strategy"] = [](PlayerbotAI* ai) { return new StDisableEranikusAction(ai); };
            creators["enable st jammalan fight strategy"] = [](PlayerbotAI* ai) { return new StEnableJammalanAction(ai); };
            creators["disable st jammalan fight strategy"] = [](PlayerbotAI* ai) { return new StDisableJammalanAction(ai); };
            creators["enable st drakes fight strategy"] = [](PlayerbotAI* ai) { return new StEnableDrakesAction(ai); };
            creators["disable st drakes fight strategy"] = [](PlayerbotAI* ai) { return new StDisableDrakesAction(ai); };
            creators["st eranikus dispel"] = [](PlayerbotAI* ai) { return new StEranikusDispelAction(ai); };
            creators["st eranikus flank taunt"] = [](PlayerbotAI* ai) { return new StEranikusFlankTauntAction(ai); };
            creators["st jammalan interrupt"] = [](PlayerbotAI* ai) { return new StJammalanInterruptAction(ai); };
            creators["st jammalan totem ogom"] = [](PlayerbotAI* ai) { return new StJammalanTotemOgomAction(ai); };
            creators["st jammalan dispel hex"] = [](PlayerbotAI* ai) { return new StJammalanDispelHexAction(ai); };
            creators["st drakes flank taunt"] = [](PlayerbotAI* ai) { return new StDrakesFlankTauntAction(ai); };

            // Classic High-Tier Endgame Dungeon actions (5 dungeons, 45 boss strategies)
            creators["enable blackrock depths strategy"] = [](PlayerbotAI* ai) { return new BrdEnableDungeonAction(ai); };
            creators["disable blackrock depths strategy"] = [](PlayerbotAI* ai) { return new BrdDisableDungeonAction(ai); };
            creators["enable blackrock spire strategy"] = [](PlayerbotAI* ai) { return new BrsEnableDungeonAction(ai); };
            creators["disable blackrock spire strategy"] = [](PlayerbotAI* ai) { return new BrsDisableDungeonAction(ai); };
            creators["enable dire maul strategy"] = [](PlayerbotAI* ai) { return new DmEnableDungeonAction(ai); };
            creators["disable dire maul strategy"] = [](PlayerbotAI* ai) { return new DmDisableDungeonAction(ai); };
            creators["enable scholomance strategy"] = [](PlayerbotAI* ai) { return new ScholoEnableDungeonAction(ai); };
            creators["disable scholomance strategy"] = [](PlayerbotAI* ai) { return new ScholoDisableDungeonAction(ai); };
            creators["enable stratholme strategy"] = [](PlayerbotAI* ai) { return new StratEnableDungeonAction(ai); };
            creators["disable stratholme strategy"] = [](PlayerbotAI* ai) { return new StratDisableDungeonAction(ai); };

            creators["enable brd emperor fight strategy"] = [](PlayerbotAI* ai) { return new BrdEnableEmperorAction(ai); };
            creators["disable brd emperor fight strategy"] = [](PlayerbotAI* ai) { return new BrdDisableEmperorAction(ai); };
            creators["enable brd flamelash fight strategy"] = [](PlayerbotAI* ai) { return new BrdEnableFlamelashAction(ai); };
            creators["disable brd flamelash fight strategy"] = [](PlayerbotAI* ai) { return new BrdDisableFlamelashAction(ai); };
            creators["enable brd angerforge fight strategy"] = [](PlayerbotAI* ai) { return new BrdEnableAngerforgeAction(ai); };
            creators["disable brd angerforge fight strategy"] = [](PlayerbotAI* ai) { return new BrdDisableAngerforgeAction(ai); };
            creators["enable brd baelgar fight strategy"] = [](PlayerbotAI* ai) { return new BrdEnableBaelgarAction(ai); };
            creators["disable brd baelgar fight strategy"] = [](PlayerbotAI* ai) { return new BrdDisableBaelgarAction(ai); };
            creators["enable brd loregrain fight strategy"] = [](PlayerbotAI* ai) { return new BrdEnableLoregrainAction(ai); };
            creators["disable brd loregrain fight strategy"] = [](PlayerbotAI* ai) { return new BrdDisableLoregrainAction(ai); };
            creators["enable brd gerstahn fight strategy"] = [](PlayerbotAI* ai) { return new BrdEnableGerstahnAction(ai); };
            creators["disable brd gerstahn fight strategy"] = [](PlayerbotAI* ai) { return new BrdDisableGerstahnAction(ai); };
            creators["enable brd incendius fight strategy"] = [](PlayerbotAI* ai) { return new BrdEnableIncendiusAction(ai); };
            creators["disable brd incendius fight strategy"] = [](PlayerbotAI* ai) { return new BrdDisableIncendiusAction(ai); };
            creators["enable brd darkvire magmus fight strategy"] = [](PlayerbotAI* ai) { return new BrdEnableDarkvireMagmusAction(ai); };
            creators["disable brd darkvire magmus fight strategy"] = [](PlayerbotAI* ai) { return new BrdDisableDarkvireMagmusAction(ai); };
            creators["brd emperor interrupt purge"] = [](PlayerbotAI* ai) { return new BrdEmperorInterruptPurgeAction(ai); };
            creators["brd emperor focus"] = [](PlayerbotAI* ai) { return new BrdEmperorFocusAction(ai); };
            creators["brd flamelash spirits"] = [](PlayerbotAI* ai) { return new BrdFlamelashSpiritsAction(ai); };
            creators["brd angerforge adds"] = [](PlayerbotAI* ai) { return new BrdAngerforgeAddsAction(ai); };
            creators["brd baelgar adds"] = [](PlayerbotAI* ai) { return new BrdBaelgarAddsAction(ai); };
            creators["brd loregrain mechanics"] = [](PlayerbotAI* ai) { return new BrdLoregrainMechanicsAction(ai); };
            creators["brd gerstahn mechanics"] = [](PlayerbotAI* ai) { return new BrdGerstahnMechanicsAction(ai); };
            creators["brd incendius mechanics"] = [](PlayerbotAI* ai) { return new BrdIncendiusMechanicsAction(ai); };
            creators["brd darkvire magmus mechanics"] = [](PlayerbotAI* ai) { return new BrdDarkvireMagmusMechanicsAction(ai); };

            creators["enable brs drakkisath fight strategy"] = [](PlayerbotAI* ai) { return new BrsEnableDrakkisathAction(ai); };
            creators["disable brs drakkisath fight strategy"] = [](PlayerbotAI* ai) { return new BrsDisableDrakkisathAction(ai); };
            creators["enable brs rend gyth fight strategy"] = [](PlayerbotAI* ai) { return new BrsEnableRendGythAction(ai); };
            creators["disable brs rend gyth fight strategy"] = [](PlayerbotAI* ai) { return new BrsDisableRendGythAction(ai); };
            creators["enable brs beast fight strategy"] = [](PlayerbotAI* ai) { return new BrsEnableBeastAction(ai); };
            creators["disable brs beast fight strategy"] = [](PlayerbotAI* ai) { return new BrsDisableBeastAction(ai); };
            creators["enable brs emberseer fight strategy"] = [](PlayerbotAI* ai) { return new BrsEnableEmberseerAction(ai); };
            creators["disable brs emberseer fight strategy"] = [](PlayerbotAI* ai) { return new BrsDisableEmberseerAction(ai); };
            creators["enable brs wyrmthalak fight strategy"] = [](PlayerbotAI* ai) { return new BrsEnableWyrmthalakAction(ai); };
            creators["disable brs wyrmthalak fight strategy"] = [](PlayerbotAI* ai) { return new BrsDisableWyrmthalakAction(ai); };
            creators["enable brs smolderweb fight strategy"] = [](PlayerbotAI* ai) { return new BrsEnableSmolderwebAction(ai); };
            creators["disable brs smolderweb fight strategy"] = [](PlayerbotAI* ai) { return new BrsDisableSmolderwebAction(ai); };
            creators["enable brs voshgajin fight strategy"] = [](PlayerbotAI* ai) { return new BrsEnableVoshgajinAction(ai); };
            creators["disable brs voshgajin fight strategy"] = [](PlayerbotAI* ai) { return new BrsDisableVoshgajinAction(ai); };
            creators["enable brs voone fight strategy"] = [](PlayerbotAI* ai) { return new BrsEnableVooneAction(ai); };
            creators["disable brs voone fight strategy"] = [](PlayerbotAI* ai) { return new BrsDisableVooneAction(ai); };
            creators["enable brs omokk fight strategy"] = [](PlayerbotAI* ai) { return new BrsEnableOmokkAction(ai); };
            creators["disable brs omokk fight strategy"] = [](PlayerbotAI* ai) { return new BrsDisableOmokkAction(ai); };
            creators["brs drakkisath conflag taunt"] = [](PlayerbotAI* ai) { return new BrsDrakkisathConflagTauntAction(ai); };
            creators["brs drakkisath guards"] = [](PlayerbotAI* ai) { return new BrsDrakkisathGuardsAction(ai); };
            creators["brs drakkisath flank"] = [](PlayerbotAI* ai) { return new BrsDrakkisathFlankAction(ai); };
            creators["brs rend evade"] = [](PlayerbotAI* ai) { return new BrsRendEvadeAction(ai); };
            creators["brs rend dispel flank taunt"] = [](PlayerbotAI* ai) { return new BrsRendDispelFlankTauntAction(ai); };
            creators["brs beast fear dispel taunt"] = [](PlayerbotAI* ai) { return new BrsBeastFearDispelTauntAction(ai); };
            creators["brs emberseer mechanics"] = [](PlayerbotAI* ai) { return new BrsEmberseerMechanicsAction(ai); };
            creators["brs wyrmthalak adds flank taunt"] = [](PlayerbotAI* ai) { return new BrsWyrmthalakAddsFlankTauntAction(ai); };
            creators["brs smolderweb cleanse"] = [](PlayerbotAI* ai) { return new BrsSmolderwebCleanseAction(ai); };
            creators["brs voshgajin dispel"] = [](PlayerbotAI* ai) { return new BrsVoshgajinDispelAction(ai); };
            creators["brs voone flank taunt"] = [](PlayerbotAI* ai) { return new BrsVooneFlankTauntAction(ai); };
            creators["brs omokk taunt frenzy"] = [](PlayerbotAI* ai) { return new BrsOmokkTauntFrenzyAction(ai); };

            creators["enable dm alzzin fight strategy"] = [](PlayerbotAI* ai) { return new DmEnableAlzzinAction(ai); };
            creators["disable dm alzzin fight strategy"] = [](PlayerbotAI* ai) { return new DmDisableAlzzinAction(ai); };
            creators["enable dm hydrospawn fight strategy"] = [](PlayerbotAI* ai) { return new DmEnableHydrospawnAction(ai); };
            creators["disable dm hydrospawn fight strategy"] = [](PlayerbotAI* ai) { return new DmDisableHydrospawnAction(ai); };
            creators["enable dm zevrim fight strategy"] = [](PlayerbotAI* ai) { return new DmEnableZevrimAction(ai); };
            creators["disable dm zevrim fight strategy"] = [](PlayerbotAI* ai) { return new DmDisableZevrimAction(ai); };
            creators["enable dm lethtendris fight strategy"] = [](PlayerbotAI* ai) { return new DmEnableLethtendrisAction(ai); };
            creators["disable dm lethtendris fight strategy"] = [](PlayerbotAI* ai) { return new DmDisableLethtendrisAction(ai); };
            creators["enable dm tendris fight strategy"] = [](PlayerbotAI* ai) { return new DmEnableTendrisAction(ai); };
            creators["disable dm tendris fight strategy"] = [](PlayerbotAI* ai) { return new DmDisableTendrisAction(ai); };
            creators["enable dm immolthar fight strategy"] = [](PlayerbotAI* ai) { return new DmEnableImmoltharAction(ai); };
            creators["disable dm immolthar fight strategy"] = [](PlayerbotAI* ai) { return new DmDisableImmoltharAction(ai); };
            creators["enable dm tortheldrin fight strategy"] = [](PlayerbotAI* ai) { return new DmEnableTortheldrinAction(ai); };
            creators["disable dm tortheldrin fight strategy"] = [](PlayerbotAI* ai) { return new DmDisableTortheldrinAction(ai); };
            creators["enable dm kalendris fight strategy"] = [](PlayerbotAI* ai) { return new DmEnableKalendrisAction(ai); };
            creators["disable dm kalendris fight strategy"] = [](PlayerbotAI* ai) { return new DmDisableKalendrisAction(ai); };
            creators["enable dm gordok fight strategy"] = [](PlayerbotAI* ai) { return new DmEnableGordokAction(ai); };
            creators["disable dm gordok fight strategy"] = [](PlayerbotAI* ai) { return new DmDisableGordokAction(ai); };
            creators["enable dm kromcrush fight strategy"] = [](PlayerbotAI* ai) { return new DmEnableKromcrushAction(ai); };
            creators["disable dm kromcrush fight strategy"] = [](PlayerbotAI* ai) { return new DmDisableKromcrushAction(ai); };
            creators["enable dm guards fight strategy"] = [](PlayerbotAI* ai) { return new DmEnableGuardsAction(ai); };
            creators["disable dm guards fight strategy"] = [](PlayerbotAI* ai) { return new DmDisableGuardsAction(ai); };
            creators["dm alzzin interrupt purge"] = [](PlayerbotAI* ai) { return new DmAlzzinInterruptPurgeAction(ai); };
            creators["dm alzzin minions taunt"] = [](PlayerbotAI* ai) { return new DmAlzzinMinionsTauntAction(ai); };
            creators["dm hydrospawn adds dispel taunt"] = [](PlayerbotAI* ai) { return new DmHydrospawnAddsDispelTauntAction(ai); };
            creators["dm zevrim mechanics"] = [](PlayerbotAI* ai) { return new DmZevrimMechanicsAction(ai); };
            creators["dm lethtendris mechanics"] = [](PlayerbotAI* ai) { return new DmLethtendrisMechanicsAction(ai); };
            creators["dm tendris adds taunt"] = [](PlayerbotAI* ai) { return new DmTendrisAddsTauntAction(ai); };
            creators["dm immolthar eye"] = [](PlayerbotAI* ai) { return new DmImmoltharEyeAction(ai); };
            creators["dm immolthar disease frenzy"] = [](PlayerbotAI* ai) { return new DmImmoltharDiseaseFrenzyAction(ai); };
            creators["dm tortheldrin taunt"] = [](PlayerbotAI* ai) { return new DmTortheldrinTauntAction(ai); };
            creators["dm kalendris mechanics"] = [](PlayerbotAI* ai) { return new DmKalendrisMechanicsAction(ai); };
            creators["dm gordok chorush"] = [](PlayerbotAI* ai) { return new DmGordokChorushAction(ai); };
            creators["dm gordok flank taunt"] = [](PlayerbotAI* ai) { return new DmGordokFlankTauntAction(ai); };
            creators["dm kromcrush adds fear flank"] = [](PlayerbotAI* ai) { return new DmKromcrushAddsFearFlankAction(ai); };
            creators["dm guards taunt frenzy"] = [](PlayerbotAI* ai) { return new DmGuardsTauntFrenzyAction(ai); };

            creators["enable scholo jandice fight strategy"] = [](PlayerbotAI* ai) { return new ScholoEnableJandiceAction(ai); };
            creators["disable scholo jandice fight strategy"] = [](PlayerbotAI* ai) { return new ScholoDisableJandiceAction(ai); };
            creators["enable scholo ras fight strategy"] = [](PlayerbotAI* ai) { return new ScholoEnableRasAction(ai); };
            creators["disable scholo ras fight strategy"] = [](PlayerbotAI* ai) { return new ScholoDisableRasAction(ai); };
            creators["enable scholo rattlegore fight strategy"] = [](PlayerbotAI* ai) { return new ScholoEnableRattlegoreAction(ai); };
            creators["disable scholo rattlegore fight strategy"] = [](PlayerbotAI* ai) { return new ScholoDisableRattlegoreAction(ai); };
            creators["enable scholo kirtonos fight strategy"] = [](PlayerbotAI* ai) { return new ScholoEnableKirtonosAction(ai); };
            creators["disable scholo kirtonos fight strategy"] = [](PlayerbotAI* ai) { return new ScholoDisableKirtonosAction(ai); };
            creators["enable scholo vectus marduk fight strategy"] = [](PlayerbotAI* ai) { return new ScholoEnableVectusMardukAction(ai); };
            creators["disable scholo vectus marduk fight strategy"] = [](PlayerbotAI* ai) { return new ScholoDisableVectusMardukAction(ai); };
            creators["enable scholo minibosses fight strategy"] = [](PlayerbotAI* ai) { return new ScholoEnableMinibossesAction(ai); };
            creators["disable scholo minibosses fight strategy"] = [](PlayerbotAI* ai) { return new ScholoDisableMinibossesAction(ai); };
            creators["enable scholo gandling fight strategy"] = [](PlayerbotAI* ai) { return new ScholoEnableGandlingAction(ai); };
            creators["disable scholo gandling fight strategy"] = [](PlayerbotAI* ai) { return new ScholoDisableGandlingAction(ai); };
            creators["scholo jandice illusions"] = [](PlayerbotAI* ai) { return new ScholoJandiceIllusionsAction(ai); };
            creators["scholo ras interrupt purge dispel"] = [](PlayerbotAI* ai) { return new ScholoRasInterruptPurgeDispelAction(ai); };
            creators["scholo ras taunt"] = [](PlayerbotAI* ai) { return new ScholoRasTauntAction(ai); };
            creators["scholo rattlegore taunt"] = [](PlayerbotAI* ai) { return new ScholoRattlegoreTauntAction(ai); };
            creators["scholo kirtonos mechanics"] = [](PlayerbotAI* ai) { return new ScholoKirtonosMechanicsAction(ai); };
            creators["scholo vectus marduk mechanics"] = [](PlayerbotAI* ai) { return new ScholoVectusMardukMechanicsAction(ai); };
            creators["scholo minibosses mechanics"] = [](PlayerbotAI* ai) { return new ScholoMinibossesMechanicsAction(ai); };
            creators["scholo gandling mechanics"] = [](PlayerbotAI* ai) { return new ScholoGandlingMechanicsAction(ai); };

            creators["enable strat anastari fight strategy"] = [](PlayerbotAI* ai) { return new StratEnableAnastariAction(ai); };
            creators["disable strat anastari fight strategy"] = [](PlayerbotAI* ai) { return new StratDisableAnastariAction(ai); };
            creators["enable strat balnazzar fight strategy"] = [](PlayerbotAI* ai) { return new StratEnableBalnazzarAction(ai); };
            creators["disable strat balnazzar fight strategy"] = [](PlayerbotAI* ai) { return new StratDisableBalnazzarAction(ai); };
            creators["enable strat willey fight strategy"] = [](PlayerbotAI* ai) { return new StratEnableWilleyAction(ai); };
            creators["disable strat willey fight strategy"] = [](PlayerbotAI* ai) { return new StratDisableWilleyAction(ai); };
            creators["enable strat ramstein fight strategy"] = [](PlayerbotAI* ai) { return new StratEnableRamsteinAction(ai); };
            creators["disable strat ramstein fight strategy"] = [](PlayerbotAI* ai) { return new StratDisableRamsteinAction(ai); };
            creators["enable strat rivendare fight strategy"] = [](PlayerbotAI* ai) { return new StratEnableRivendareAction(ai); };
            creators["disable strat rivendare fight strategy"] = [](PlayerbotAI* ai) { return new StratDisableRivendareAction(ai); };
            creators["enable strat maleki fight strategy"] = [](PlayerbotAI* ai) { return new StratEnableMalekiAction(ai); };
            creators["disable strat maleki fight strategy"] = [](PlayerbotAI* ai) { return new StratDisableMalekiAction(ai); };
            creators["enable strat nerubenkan fight strategy"] = [](PlayerbotAI* ai) { return new StratEnableNerubenkanAction(ai); };
            creators["disable strat nerubenkan fight strategy"] = [](PlayerbotAI* ai) { return new StratDisableNerubenkanAction(ai); };
            creators["enable strat barthilas fight strategy"] = [](PlayerbotAI* ai) { return new StratEnableBarthilasAction(ai); };
            creators["disable strat barthilas fight strategy"] = [](PlayerbotAI* ai) { return new StratDisableBarthilasAction(ai); };
            creators["enable strat galford fight strategy"] = [](PlayerbotAI* ai) { return new StratEnableGalfordAction(ai); };
            creators["disable strat galford fight strategy"] = [](PlayerbotAI* ai) { return new StratDisableGalfordAction(ai); };
            creators["enable strat forresten timmy fight strategy"] = [](PlayerbotAI* ai) { return new StratEnableForrestenTimmyAction(ai); };
            creators["disable strat forresten timmy fight strategy"] = [](PlayerbotAI* ai) { return new StratDisableForrestenTimmyAction(ai); };
            creators["strat anastari possess"] = [](PlayerbotAI* ai) { return new StratAnastariPossessAction(ai); };
            creators["strat anastari dispel interrupt"] = [](PlayerbotAI* ai) { return new StratAnastariDispelInterruptAction(ai); };
            creators["strat balnazzar mechanics"] = [](PlayerbotAI* ai) { return new StratBalnazzarMechanicsAction(ai); };
            creators["strat willey riflemen taunt"] = [](PlayerbotAI* ai) { return new StratWilleyRiflemenTauntAction(ai); };
            creators["strat ramstein taunt"] = [](PlayerbotAI* ai) { return new StratRamsteinTauntAction(ai); };
            creators["strat rivendare skeletons"] = [](PlayerbotAI* ai) { return new StratRivendareSkeletonsAction(ai); };
            creators["strat rivendare flank"] = [](PlayerbotAI* ai) { return new StratRivendareFlankAction(ai); };
            creators["strat maleki interrupt taunt"] = [](PlayerbotAI* ai) { return new StratMalekiInterruptTauntAction(ai); };
            creators["strat nerubenkan scarabs"] = [](PlayerbotAI* ai) { return new StratNerubenkanScarabsAction(ai); };
            creators["strat barthilas flank taunt"] = [](PlayerbotAI* ai) { return new StratBarthilasFlankTauntAction(ai); };
            creators["strat galford mechanics"] = [](PlayerbotAI* ai) { return new StratGalfordMechanicsAction(ai); };
            creators["strat forresten timmy mechanics"] = [](PlayerbotAI* ai) { return new StratForrestenTimmyMechanicsAction(ai); };

            // Classic Low-Tier 5-Man Dungeon Actions
            creators["enable ragefire chasm strategy"] = [](PlayerbotAI* ai) { return new RfcEnableDungeonAction(ai); };
            creators["disable ragefire chasm strategy"] = [](PlayerbotAI* ai) { return new RfcDisableDungeonAction(ai); };
            creators["enable deadmines strategy"] = [](PlayerbotAI* ai) { return new DeadmEnableDungeonAction(ai); };
            creators["disable deadmines strategy"] = [](PlayerbotAI* ai) { return new DeadmDisableDungeonAction(ai); };
            creators["enable wailing caverns strategy"] = [](PlayerbotAI* ai) { return new WcEnableDungeonAction(ai); };
            creators["disable wailing caverns strategy"] = [](PlayerbotAI* ai) { return new WcDisableDungeonAction(ai); };
            creators["enable stockade strategy"] = [](PlayerbotAI* ai) { return new StockEnableDungeonAction(ai); };
            creators["disable stockade strategy"] = [](PlayerbotAI* ai) { return new StockDisableDungeonAction(ai); };
            creators["enable razorfen kraul strategy"] = [](PlayerbotAI* ai) { return new RfkEnableDungeonAction(ai); };
            creators["disable razorfen kraul strategy"] = [](PlayerbotAI* ai) { return new RfkDisableDungeonAction(ai); };

            // 1. Ragefire Chasm
            creators["enable rfc taragaman fight strategy"] = [](PlayerbotAI* ai) { return new RfcEnableTaragamanAction(ai); };
            creators["disable rfc taragaman fight strategy"] = [](PlayerbotAI* ai) { return new RfcDisableTaragamanAction(ai); };
            creators["enable rfc jergosh fight strategy"] = [](PlayerbotAI* ai) { return new RfcEnableJergoshAction(ai); };
            creators["disable rfc jergosh fight strategy"] = [](PlayerbotAI* ai) { return new RfcDisableJergoshAction(ai); };
            creators["rfc taragaman taunt"] = [](PlayerbotAI* ai) { return new RfcTaragamanTauntAction(ai); };
            creators["rfc taragaman position"] = [](PlayerbotAI* ai) { return new RfcTaragamanPositionAction(ai); };
            creators["rfc jergosh interrupt"] = [](PlayerbotAI* ai) { return new RfcJergoshInterruptAction(ai); };
            creators["rfc jergosh cleanse"] = [](PlayerbotAI* ai) { return new RfcJergoshCleanseAction(ai); };

            // 2. The Deadmines
            creators["enable deadm rhahkzor fight strategy"] = [](PlayerbotAI* ai) { return new DeadmEnableRhahkzorAction(ai); };
            creators["disable deadm rhahkzor fight strategy"] = [](PlayerbotAI* ai) { return new DeadmDisableRhahkzorAction(ai); };
            creators["enable deadm sneed fight strategy"] = [](PlayerbotAI* ai) { return new DeadmEnableSneedAction(ai); };
            creators["disable deadm sneed fight strategy"] = [](PlayerbotAI* ai) { return new DeadmDisableSneedAction(ai); };
            creators["enable deadm smite fight strategy"] = [](PlayerbotAI* ai) { return new DeadmEnableSmiteAction(ai); };
            creators["disable deadm smite fight strategy"] = [](PlayerbotAI* ai) { return new DeadmDisableSmiteAction(ai); };
            creators["enable deadm greenskin fight strategy"] = [](PlayerbotAI* ai) { return new DeadmEnableGreenskinAction(ai); };
            creators["disable deadm greenskin fight strategy"] = [](PlayerbotAI* ai) { return new DeadmDisableGreenskinAction(ai); };
            creators["enable deadm vancleef fight strategy"] = [](PlayerbotAI* ai) { return new DeadmEnableVanCleefAction(ai); };
            creators["disable deadm vancleef fight strategy"] = [](PlayerbotAI* ai) { return new DeadmDisableVanCleefAction(ai); };
            creators["deadm rhahkzor interrupt"] = [](PlayerbotAI* ai) { return new DeadmRhahkzorInterruptAction(ai); };
            creators["deadm rhahkzor tank"] = [](PlayerbotAI* ai) { return new DeadmRhahkzorTankAction(ai); };
            creators["deadm sneed fear dispel"] = [](PlayerbotAI* ai) { return new DeadmSneedFearDispelAction(ai); };
            creators["deadm sneed eject"] = [](PlayerbotAI* ai) { return new DeadmSneedEjectAction(ai); };
            creators["deadm smite reacquire"] = [](PlayerbotAI* ai) { return new DeadmSmiteReacquireAction(ai); };
            creators["deadm greenskin interrupt"] = [](PlayerbotAI* ai) { return new DeadmGreenskinInterruptAction(ai); };
            creators["deadm greenskin mechanics"] = [](PlayerbotAI* ai) { return new DeadmGreenskinMechanicsAction(ai); };
            creators["deadm vancleef adds"] = [](PlayerbotAI* ai) { return new DeadmVanCleefAddsAction(ai); };

            // 3. Wailing Caverns
            creators["enable wc fanglords fight strategy"] = [](PlayerbotAI* ai) { return new WcEnableFanglordsAction(ai); };
            creators["disable wc fanglords fight strategy"] = [](PlayerbotAI* ai) { return new WcDisableFanglordsAction(ai); };
            creators["enable wc verdan fight strategy"] = [](PlayerbotAI* ai) { return new WcEnableVerdanAction(ai); };
            creators["disable wc verdan fight strategy"] = [](PlayerbotAI* ai) { return new WcDisableVerdanAction(ai); };
            creators["enable wc mutanus fight strategy"] = [](PlayerbotAI* ai) { return new WcEnableMutanusAction(ai); };
            creators["disable wc mutanus fight strategy"] = [](PlayerbotAI* ai) { return new WcDisableMutanusAction(ai); };
            creators["wc fanglords interrupt"] = [](PlayerbotAI* ai) { return new WcFanglordsInterruptAction(ai); };
            creators["wc fanglords dispel snare"] = [](PlayerbotAI* ai) { return new WcFanglordsDispelSnareAction(ai); };
            creators["wc verdan interrupt"] = [](PlayerbotAI* ai) { return new WcVerdanInterruptAction(ai); };
            creators["wc verdan mechanics"] = [](PlayerbotAI* ai) { return new WcVerdanMechanicsAction(ai); };
            creators["wc mutanus interrupt"] = [](PlayerbotAI* ai) { return new WcMutanusInterruptAction(ai); };
            creators["wc mutanus dispel taunt"] = [](PlayerbotAI* ai) { return new WcMutanusDispelTauntAction(ai); };

            // 4. The Stockade
            creators["enable stock targorr fight strategy"] = [](PlayerbotAI* ai) { return new StockEnableTargorrAction(ai); };
            creators["disable stock targorr fight strategy"] = [](PlayerbotAI* ai) { return new StockDisableTargorrAction(ai); };
            creators["enable stock hamhock fight strategy"] = [](PlayerbotAI* ai) { return new StockEnableHamhockAction(ai); };
            creators["disable stock hamhock fight strategy"] = [](PlayerbotAI* ai) { return new StockDisableHamhockAction(ai); };
            creators["enable stock bazil fight strategy"] = [](PlayerbotAI* ai) { return new StockEnableBazilAction(ai); };
            creators["disable stock bazil fight strategy"] = [](PlayerbotAI* ai) { return new StockDisableBazilAction(ai); };
            creators["stock targorr mechanics"] = [](PlayerbotAI* ai) { return new StockTargorrMechanicsAction(ai); };
            creators["stock hamhock interrupt purge"] = [](PlayerbotAI* ai) { return new StockHamhockInterruptPurgeAction(ai); };
            creators["stock hamhock spread"] = [](PlayerbotAI* ai) { return new StockHamhockSpreadAction(ai); };
            creators["stock bazil dispel fear"] = [](PlayerbotAI* ai) { return new StockBazilDispelFearAction(ai); };
            creators["stock bazil snare"] = [](PlayerbotAI* ai) { return new StockBazilSnareAction(ai); };

            // 5. Razorfen Kraul
            creators["enable rfk halmgar fight strategy"] = [](PlayerbotAI* ai) { return new RfkEnableHalmgarAction(ai); };
            creators["disable rfk halmgar fight strategy"] = [](PlayerbotAI* ai) { return new RfkDisableHalmgarAction(ai); };
            creators["enable rfk jargba fight strategy"] = [](PlayerbotAI* ai) { return new RfkEnableJargbaAction(ai); };
            creators["disable rfk jargba fight strategy"] = [](PlayerbotAI* ai) { return new RfkDisableJargbaAction(ai); };
            creators["enable rfk ramtusk fight strategy"] = [](PlayerbotAI* ai) { return new RfkEnableRamtuskAction(ai); };
            creators["disable rfk ramtusk fight strategy"] = [](PlayerbotAI* ai) { return new RfkDisableRamtuskAction(ai); };
            creators["enable rfk charlga fight strategy"] = [](PlayerbotAI* ai) { return new RfkEnableCharlgaAction(ai); };
            creators["disable rfk charlga fight strategy"] = [](PlayerbotAI* ai) { return new RfkDisableCharlgaAction(ai); };
            creators["rfk halmgar interrupt"] = [](PlayerbotAI* ai) { return new RfkHalmgarInterruptAction(ai); };
            creators["rfk halmgar totems adds"] = [](PlayerbotAI* ai) { return new RfkHalmgarTotemsAddsAction(ai); };
            creators["rfk jargba interrupt mc"] = [](PlayerbotAI* ai) { return new RfkJargbaInterruptMcAction(ai); };
            creators["rfk jargba adds"] = [](PlayerbotAI* ai) { return new RfkJargbaAddsAction(ai); };
            creators["rfk ramtusk spearhide"] = [](PlayerbotAI* ai) { return new RfkRamtuskSpearhideAction(ai); };
            creators["rfk ramtusk dispel tank"] = [](PlayerbotAI* ai) { return new RfkRamtuskDispelTankAction(ai); };
            creators["rfk charlga interrupt purge"] = [](PlayerbotAI* ai) { return new RfkCharlgaInterruptPurgeAction(ai); };
            creators["rfk charlga spread"] = [](PlayerbotAI* ai) { return new RfkCharlgaSpreadAction(ai); };

#ifdef GenerateBotTests
            creators["test"] = [](PlayerbotAI* ai) { return new TestAction(ai); };
#endif
        }    
    };
};

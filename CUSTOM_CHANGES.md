# Custom Changes (`siactive/playerbots`)

Based on [`cmangos/playerbots`](https://github.com/cmangos/playerbots) (`a65fd59c`), built to run **paired** with [`siactive/mangos-classic`](https://github.com/siactive/mangos-classic) (`local-custom` branch) for high-population Vanilla 1.12.1 + PlayerBots servers (1,500–2,000+ concurrent bots).

All new `aiplayerbot.conf` settings default to **upstream-compatible behavior** (`0` / off, or `CheatFree* = 1`) unless explicitly enabled in your server config.

---

## 1. Multithreading & Profiling (Phase 1+2 + Option 1B)

- **Async Pathfinding & Flee (`BotAsyncTaskPool`):**
  - `AiPlayerbot.AsyncPathThreads` (recommended `6`) offloads expensive `TravelNodeMap::getFullPath` and `FleeManager` Detour navigation queries off continent map update threads without dropping jobs under load.
- **Parallel Read-Only Bot Sense/Think (`BotSenseTaskPool`):**
  - `AiPlayerbot.SenseThreads` (recommended `8`, **requires `mmap.preload = 1`** in `mangosd.conf`) parallelizes bot trigger evaluation and action scoring on continent maps using an `Engine` / `ReactionEngine` / `PlayerbotAI` three-stage split (**PreSense** → **Parallel Sense/Think** → **Serial Apply/Execute**).
  - Includes `AiObjectContext` cross-bot `SenseDeferredException` tripwires (deferring non-colocated cross-bot mutations back to the map thread safely) plus thread-safety guards across `RandomItemMgr`, `RandomPlayerbotMgr`, `WorldPosition`, `GuidPosition`, `AttackersValue`, `GuildValues`, `TradeValues`, `StatsValues`, `GenericActions`, `LfgActions`, and `HunterTriggers`.
- **Interval Scan Throttling:**
  - `AiPlayerbot.RandomBotsPerInterval` (recommended `100`) throttles 1 Hz `ProcessBot` scans in `RandomPlayerbotMgr`.
- **Tick & AI Profiler (`MapTickProfiler.h`):**
  - Prints 60-second `[MapProf]` and `[AIProf]` continent breakdowns showing `sense[pre, wall, apply, jobs]`, `plrAI`, trigger/scoring/exec timings.

---

## 2. Travel Pathfinding & High-Bot-Count Optimizations

- **Travel Probe Cap & Negative Path Cache (`TravelNode`):**
  - `AiPlayerbot.TravelDirectPathMaxAttempts` (recommended `5`) and `AiPlayerbot.TravelDirectPathMaxDist` (recommended `1000`) cap upfront direct Detour walk probes so cross-zone travel hands off to TravelNodes (flight paths, trams, boats, safe routes), with automatic 40-step fallback if no node route exists.
  - Added a 60-second per-bot 4-yd cell `FailedPathCache` and `[TravelPath]` diagnostic telemetry (`AiPlayerbot.TravelPathDiagInterval`).
- **Per-Tick Optimization & Safety Hardening:**
  - `AiPlayerbot.ActiveZonePlayerRange` (recommended `220`) scopes forced 10 Hz active-zone AI ticks on continents to bots near real players while grouped, raid, BG, and combat bots always update at full rate.
  - Lock-free `PacketHandlingHelper::handlerMask` bitset, idle full-HP overworld `ReactionEngine` de-polling, `perfMonEnabled` string-allocation guards, 10-second `RandomPlayerbotMgr::MirrorAh` throttle, `IsInWorld`/`IsBeingTeleported` `GetMap` safety guards, joinable `AhBot` shutdown worker, and `PerformanceMonitor` mutexes.

---

## 3. Economy, World PvP & LLM Chat

- **Real Potion & Crafting Economy:**
  - `AiPlayerbot.CheatFreePotions = 0` and `AiPlayerbot.CheatFreeCrafting = 0` disable free potions and free crafting/enchanting reagents so bots consume real mats/tools and generate real Auction House demand while keeping QoL cheats for Hunter ammo, food/water, soul shards, and class spell reagents.
  - Enabled `rpg craft` sub-strategy in `RpgStrategy` (`RpgStrategy.cpp`) so bots actively craft during RPG sessions.
  - Guarded `GatherMining` (`2901` Mining Pick) and `GatherSkinning` (`7005` Skinning Knife) travel in `NeedTravelPurposeValue` (`TravelValues.cpp`) without affecting `GatherFishing`, and extended `NeedsProfessionReagentsValue` (`GuildValues.h`/`GuildValues.cpp`) and `BuyAction` (`BuyAction.cpp`) so bots missing vendor tools (`2901`, `7005`, `5956` Blacksmith Hammer) travel to reagent vendors and buy them when `can buy` and `NeedMoneyFor::tradeskill` budget allow.
  - **Profession Progression & Raw-Materials AH Fixes (`80357c36`, `AiPlayerbot.ProfessionProgressionFixes = 1`, C++ default `0`):**
    - Fixed 9× Vanilla AH deposit overestimate in `ItemUsageValue::GetAhDepositCost` and `BudgetValues.cpp` (`MANGOSBOT_ZERO` uses `AuctionHouse.dbc` faction `5%` per 2h = `20%` for 8h instead of `180%`), added `BuyPrice / 4` fallback in `GetItemBaseValue` for `SellPrice == 0` Classic Enchanting dusts/essences/shards, and relaxed the `0.2%` gold markup floor for `ITEM_CLASS_TRADE_GOODS` stacks `>= 3` so gatherers list herbs/ore/bars/dust on AH instead of vendoring them.
    - Fixed the `bag space > 50%` multi-reagent chicken-and-egg deadlock (`ItemUsageValue.cpp` threshold raised `50 → 80`), relaxed low-skill BoE Uncommon DE budget gating (`skill < 75` or `< 5` Strange Dust), and added `6217` (*Copper Rod*), `3371` (*Empty Vial*), `2880` (*Weak Flux*), and `2320` (*Coarse Thread*) to `NeedsProfessionReagentsValue` + `VendorHasUsefulItemValue` + capped `BuyAction` stack buys.
    - Added `SenseThreads`-safe self-enchanting (`CraftSpellsValue::FindSelfEnchantCandidate` + `RpgCraftTrigger` + `CraftRandomItemAction` direct `Item*` cast), prioritized crafting missing Runed Rods (`6218..16207`) and `Arclight Spanner` (`6219`), verified rod `Totem` requirements in `TradeValues` / `RpgEnchantAction`, and extended `15y` close-node LOS grace in `AddLootAction.cpp` to `SKILL_HERBALISM`.
    - Added deterministic class- and synergy-aware initial primary profession filtering (`TrainerAction::IsAllowedInitialPrimaryProfession` in `TrainerAction` & `RpgTrainTrigger`, plus paired class defaults in `PlayerbotFactory.cpp`) so random bots pick synergistic pairs instead of starter-town Blacksmithing on every class.
  - Respects `AllowTwoSide.Interaction.Auction = 0` to keep bots off Neutral Goblin AHs.
- **Symmetric World PvP Town Raids & Guard Defense (`AiPlayerbot.WorldPvp.*` & `WorldPvp.Defense.*`):**
  - **Rotating Symmetric Town Raids (`AiPlayerbot.WorldPvp.*`):** Replaces upstream's old hard-coded rotation with 5 balanced, faction-mirrored Vanilla contested hubs synced by the higher `area_level` and rotating evenly every 200 minutes by exact `AreaTable` ID:
    - `22–60`: Southshore ↔ Tarren Mill
    - `25–29`: Astranaar ↔ Splintertree Post
    - `30–39`: Refuge Pointe ↔ Hammerfall
    - `35–39`: Rebel Camp ↔ Grom'gol Base Camp
    - `40–60`: Darkshire ↔ The Crossroads
  - Enforces per-bot raid windows (`WindowMinutes`), `MinLevel`, `Chance`, `RollChance`, and `IgnoreQuestObjectives`; grouped (including dungeon/raid) or BG bots never start or keep forced PvP travel.
  - **Town Guard & Civilian Defense (`AiPlayerbot.WorldPvp.Defense.*`):** When a faction town guard or civilian is attacked or killed by an enemy player, up to `Defense.MaxResponders` closest eligible same-continent bots (within `Defense.MaxDistance` to reach capital flight hubs, within `±Defense.LevelRange` of the attacker, and meeting `area_level`) rally to defend for `Defense.Duration` with per-town `Defense.Cooldown`. Strictly excludes neutral/contested towns, capitals, PvP-prohibited zones, non-explorable subzones, and any grouped, BG, in-combat, sleeping, under-leveled, or on-taxi bots.
- **Epic 2005 Alterac Valley Bot AI (`av-epic` Phase 1 `f8e602af`, synced with `local-custom` `80357c36`/`a5b3b279` at `0002eb9d`; Phase 2 `4781b11f`):**
  - **Config Options (`PlayerbotAIConfig.{h,cpp}`, `aiplayerbot.conf.dist.in`):** Added `AiPlayerbot.AvEpicTactics`, `AiPlayerbot.AvPvpRangeNoDecay`, `AiPlayerbot.AvAllowTrinketRecall`, and `AiPlayerbot.AvBotBypassRepGates` (all default to `false` / `0` in C++ and dist to reproduce upstream behavior).
  - **No 20-Minute PvP Range Decay (`EnemyPlayerValue.cpp`):** Keeps full `40.0f` AV PvP engagement range for the entire match when `AvPvpRangeNoDecay || AvEpicTactics` is enabled (removing the upstream 20-minute `40y → 10y` collapse).
  - **Insignia Looting & War-Chest Protection (`LootAction.cpp`, `LootValues.cpp`, `ItemUsageValue.{h,cpp}`, `DestroyItemAction.cpp`, `ItemCountValue.cpp`):** Exempted `LOOT_INSIGNIA` in `StoreLootAction::Execute` and `LootValues.cpp`, allowed AV war-chest items (`17422, 17423, 17306, 17326..17328, 17502..17504, 17522, 17542, 17642, 17643`) in `StoreLootAction::IsLootAllowed` while `InBattleGround()`, protected AV war-chest items and Stormpike/Frostwolf Insignia recall trinkets (`17690, 17691, 17900..17909`) from `SmartDestroyItemAction` / vendor / disenchant, and excluded AV recall trinkets from combat `EquipedUsableTrinketValue`.
  - **Tug-of-War Tactics, Defense & Waypoints (`BattleGroundTactics.{h,cpp}`, `BattleGroundTacticsAV.cpp`, `BattleGroundJoinAction.cpp`):**
    - Added missing Base & Forward GYs (`BG_AV_NODES_FIRSTAID_STATION`, `BG_AV_NODES_STONEHEART_GRAVE`, `BG_AV_NODES_FROSTWOLF_HUT`, `BG_AV_NODES_ICEBLOOD_GRAVE`) to `AV_*DefendObjectives`; under `AvEpicTactics`, scaled responding defenders (`6` for Base GY & Base Towers with `350y` emergency radius, `4` for Forward GY/Towers with `175y` radius, `3` for Snowfall GY with `150y` radius).
    - Uncommented `&vPath_AV_TowerPoint_Bottom_to_Tower_Point_Flag`, cleaned up `"-alterac"` combat/non-combat strategy on `TIME_TO_AUTOREMOVE`, and removed the inverted own-faction close-mine path skip (`vPaths_AllyMine`/`vPaths_HordeMine`) when `AvEpicTactics` is enabled.
    - Structured 10-bucket (`0..9`) roles under `AvEpicTactics`: `0–1` Fortress & Choke Defenders, `2–3` Own-Mine capture/supply-crate & Snowfall GY specialists, and `4–9` strict Tier 1 → Tier 2 → Tier 3 → Tier 4 front-to-back assault wave (`>= 10`-bot Captain staging, Base GY secured & `>= 3` enemy towers burned General gate, and heavy war-chest base returns).
  - **`SenseThreads = 8`-Safe OOC `AlteracStrategy` Actions & Triggers (`BattlegroundStrategy.cpp`, `PvpTriggers.h`, `TriggerContext.h`, `ActionContext.h`, `BattleGroundTacticsAV.cpp`):**
    - `av recall trinket` (priority `68.0`, gated by `AvEpicTactics && AvAllowTrinketRecall`, `> 250y` from home base): emergency Base GY defense (`< 6` nearby defenders, capped at `<= 8` concurrent recallers) and war-chest delivery (`>= 40` Armor Scraps or `>= 15` Crystals/Blood), auto-equipping bag insignias when needed.
    - `av turnin` (priority `64.0`, `260y` base transit radius covering Aid Station, Relief Hut, and Frostwolf GY, exact DB Quartermaster Z coords `37.5f`/`72.4f`): turns in Scraps (`7223/6781`, `7224/6741`), Crystals/Blood (`7386/6881`, `7385/6801`), Wing Commander Flesh/Medals (`6941..6943`, `6825..6827`), Mine Supplies (`5892/6982`, `5893/6985`), and Cavalry Hides (`7026/7002`), handling both `Method = 0` auto-complete and `Method = 2` accept+complete+reward quests in batches of up to 5 with per-bot cooldowns.
    - `av loot mine` (priority `63.0`): harvests nearby `178785`/`178784` mine supply crates via lock-spell or `CMSG_GAMEOBJ_USE` while own team owns the mine and `GetGroundAssaultState == GA_COLLECTING`.
    - `av loot insignia` (priority `62.0`, 3s cooldown): scans `18y` OOC for dead enemy `UNIT_FLAG_SKINNABLE` players and `CORPSE_FLAG_LOOTABLE` corpses with a 30s per-target ignore cooldown and casts `22027` (*Remove Insignia*) via `SpellStart`.
    - All 4 triggers strictly read `BattleGroundAV const*` POD getters, `AI_VALUE2_EXISTS`, and read-only map player lists; all packets, movement, spell casts, grid searches, and cooldown writes run exclusively inside `Action::Execute()`.
  - **Phase 2 Elemental Escort, 10-Bot Summoning Ritual, Friendly Boss Healing & Push/Counter (`4781b11f` — `BattleGroundTacticsAV.cpp`, `BattleGroundTactics.h`, `ActionContext.h`, `PvpTriggers.{h,cpp}`, `TriggerContext.h`, `BattlegroundStrategy.cpp`, `PartyMemberToHeal.cpp`; all gated on `AvEpicTactics` + `MANGOSBOT_ZERO && CMANGOS`):**
    - **`ELEM_ESCORT_READY` Launch Gossip & Base-Transit Crystal/Blood Drain (`AvTurnInAction`, `FindAvTurnInCandidate`):** Clicking Renferal (`13442`) / Thurloga (`13236`) gossip option `0` (`CMSG_GOSSIP_HELLO` + `CMSG_GOSSIP_SELECT_OPTION`) launches the escort immediately after turning in the final Crystal/Blood, plus up to `2` closest base-area OOC bots automatically pick up `ELEM_ESCORT_READY`. Base-proximity turn-ins now allow `count >= 1` (`6881`/`6801`) whenever `requireBaseProximity == true` (still preferring `5x` `7386`/`7385` when `count >= 5` and requiring `count >= 15` to return from afar).
    - **6-Bot Escort Rally (`ELEM_ESCORTING`):** `IsBotAssignedToAvElementalEscort` rallies up to `6` closest alive friendly bots within `900y` of `GetElementalSummonerPos(team)` (up to `2` healers first, then roles `2–3` specialists, then closest) to escort Renferal/Thurloga dynamically via `SelectAvElementalObjective` (refreshed on `bg check objective`).
    - **14-Bot / 10-Clicker Summoning Ritual Coordination (`ELEM_RITUAL_READY`):** `EvaluateAvSummoningRitualRole` (adapted from `DungeonStrategy`'s summoning pattern without modifying dungeon code) counts same-team players/bots channeling `178670`/`178465` within `altarGo->GetInteractionDistance() + 5.0f` and rallies the `14` closest alive teammates within `1500y` of `GetElementalRitualPos(team)`:
      - Deterministic clicker selection fills `10 - alreadyChanneling` OOC slots (prioritizing teammates already `< 100y` from the Altar so nearby clickers never wait on lower-GUID teammates riding from afar, then non-healers, then `ObjectGuid` order, expanding within `1500y` if combat shrinks the OOC pool).
      - `av elemental ritual` (`75.0f`, `checkInterval = 1`) takes direct control within `65y`, moves `<= 4.5y`, stops moving, unmounts, drops Druid/Shaman shapeshift (`RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT)`), validates GO flags/`CanUseNow`, and sends `CMSG_GAMEOBJ_USE` (`HandleGameObjectUseOpcode`).
      - `av elemental ritual hold` (`85.0f`, `checkInterval = 1`) holds active channelers undisturbed while `IsNonMeleeSpellCasted(true)`.
      - Remaining `4` rallied bots (preferring healers) screen the `10y` perimeter around the summoning circle.
    - **12-Bot Friendly Boss Vanguard & Friendly Elemental Healing (`ELEM_SUMMONED_STAGING` / `ELEM_MARCHING`):** `IsBotAssignedToAvElementalVanguard` rallies `12` closest friendly bots within `1200y` of `GetElementalBossPos(team)` (up to `4` healers, guaranteeing `>= 3` healers). `PartyMemberToHeal::Calculate()` injects friendly `13419` (Ivus) / `13256` (Lokholar) during staging/marching and `13442` (Renferal) / `13236` (Thurloga) during escort/ritual when `< 85%` HP, within combat-reach heal range & LOS (works both grouped and ungrouped).
    - **Enemy Boss Counter, Escort/Ritual Disruption & Combat Focus:** `IsBotAssignedToCounterEnemyElemental` pulls `10` (staging, `900y`) / `12` (marching, `1200y`) defenders/frontliners against enemy Ivus/Lokholar, while `IsBotAssignedToDisruptEnemyElemental` biases up to `8` attackers within `120y` to disrupt enemy escorts/rituals. `av elemental engage` (`66.0f`, `checkInterval = 2`) lets OOC non-healers within `35y` initiate combat against hostile enemy Elemental Bosses/Summoners, and `EnemyPlayerNear::IsActive()` keeps bots targeting hostile `13419`/`13256` within `45y` focused on the boss.
    - **Strict `SenseThreads = 8` Safety:** All Phase 2 triggers, `PartyMemberToHeal`, and `EvaluateAvRecallReason` guards strictly read `BattleGroundAV const*` POD/Guid/position getters (`GetElementalRitualPos`/`GetElementalSummonerPos`/`GetElementalBossPos`), `PlayerbotAI::IsHeal`, and read-only BG map player lists (zero cross-bot `AiObjectContext` access or world mutations); all gossips, movement, unmounts/unshifts, `CMSG_GAMEOBJ_USE`, and attacks execute strictly in `Action::Execute()`.
- **Local LLM Personas, Responder Caps & Ambient `/1` General Chat (`AiPlayerbot.LLM*`):**
  - Deterministic per-GUID SplitMix64 personas (`LLMPersonasEnabled`), per-channel/say/party responder caps, staggered 1–4 bot-to-bot reply waves with anti-ping-pong cooldown, realistic typing delays (`LLMTypingMsPerChar`), and zone-ambient `/1` General openers (`LLMAmbientGeneralMinSec`/`MaxSec`) in non-instance zones where a real player is present (without retro/nostalgia framing).

---

## 4. Classic Dungeon Readiness, Progression & Endgame Ecology

- **Zone-Wide Grouping, LFG & Raid Headcounts:** Role-aware `InviteNearby`/`InviteGuild`, pre-58 5-player raid caps, LFG priority/World-thread leave fixes, level 60 endgame `300/300` gathering (`>= 230` Mining/Herbalism, `>= 250` Skinning, `>= 200` Fishing), `52–59` farming targets, UBRS 10-man / 20-man / 40-man raid headcounts, and adjusted `LEADER_4/5` weighting when `RandomBotRaidNearby = 0`.
- **Dungeon Navigation, Corpse Runs & Progression Scripts (`ClassicDungeonProgress`):** 40-step instance travel fallback, `Boss` priority (`6.96f`), instance entrance corpse-run & `spirit healer` fallback, `ActiveRolls::CleanUp`, 15s unreachable-target stall guard, 3D/Z follow, immune-boss 10m cooldowns, cliff/adjacent-room safe `FleeManager`, and scripted progression for Deadmines Cannon, SFK Courtyard, WC Disciple, BFD Shrines/Fathom Stone, BRD Doom'rel/Lyceum, and key/lockpick `GO_FLAG_LOCKED` doors.
- **Combat & Class Hardening (Batch A):** `AutoReleaseSpiritAction` corpse-wait in dungeons/raids + smart `SelfResurrectAction` Soulstone/Ankh wipe guard, group-tank pet taunt suppression (`Growl`/`Torment`/`Suffering`), Druid Bear / Prot Warrior / Prot Paladin fixes, Safe Option B dungeon/raid DPS `+threat` gating with `[0, 255]` clamp & tank-target focus, Resto Druid `Healing Touch` fallbacks, HP% heal sorting, rez-exempt downranking, Paladin/Priest Classic buff/PW:S/PoH/FearWard fixes, and Rogue/Mage/Shaman/Hunter/DPS Warrior/Warlock fixes.
- **Consumables, Gear, Mounts, Economy, Unstuck, BGs & Progression (Batches B & C):** ClassicDB bandage/endgame potion fixes, Hunter first Quiver & safe bag swaps, Classic recipe scans & class/trinket/Plate/Shield bitmasks, `NeedMoneyFor::mount` (`80g` Classic) + vendor mount routing, recipient-scored `TARGET_FLAG_TRADE_ITEM` enchanting, Spell Focus (`Anvil`/`Forge`/`Cooking Fire`) discovery & Basic Campfire (`818`) + tools, full-bag gold mail payout & single-item `CanAHSell`, 24-slot bank capacity, closest graveyard/homebind `RepopAction` unstuck recovery, `MANGOSBOT_ZERO` BG invite/leave + AV/WSG fixes, quest log/repeatable loop fixes, trainer/talent preservation, and transport disembark fixes.
- **Full Classic Dungeon Progression & P2 Combat/BG/Economy Polish (Batch D):** Multi-member summoning rituals (`GAMEOBJECT_TYPE_SUMMONING_RITUAL`), non-leader key/item delegation, `CMSG_AREATRIGGER` dispatch, OOC progression across all 10 remaining Classic dungeons (Uldaman, RFD, BRD Grim Guzzler/Lyceum, Stratholme, Dire Maul, Zul'Farrak, Sunken Temple 6-statue puzzle, UBRS, Scholomance), in-combat boss mechanics (`ClassicDungeonCombat` for Gnomeregan Thermaplugg buttons, Sunken Temple Hakkar Eternal Flames, and Scholomance Gandling room recovery), Druid party-healer `Innervate` (Bear-tank safe & Classic `caster form`), BG 80% tank/healer drop & offline Deserter (`26013`) fixes, Warlock `Drain Soul` / Mage `Evocation` / Rogue combo & poison polish, live real-bag `ConsumableStrategy` (food buffs, elixirs, flasks, scrolls, sharpening stones, oils), Classic guilded bag-junk bloat fixes, and Rare+ BoE / Epic auto-disenchant caps.

---

## 5. Bug Fixes & Changelog Commits

| Issue | Commit | Summary |
|---|---|---|
| [`#1`](https://github.com/siactive/playerbots/issues/1) | `87c88728` | Re-add `+rpg craft` / `-rpg craft` in `RpgStrategy::OnStrategyAdded` / `OnStrategyRemoved` so autonomous bot crafting and smelting run by default. |
| [`#2`](https://github.com/siactive/playerbots/issues/2) | `87c88728` | Guard `GatherMining`/`GatherSkinning` travel on tool ownership (`2901`/`7005`) and extend `NeedsProfessionReagentsValue` + `BuyAction` so bots buy missing vendor tools (`2901`, `7005`, `5956`). |
| [`#3`](https://github.com/siactive/playerbots/issues/3) | `6ca61ac8` | Guard `PlayerbotAI::UpdateAI` `GetMap()` calls with `IsInWorld()` and `!IsBeingTeleported()`. |
| [`#4`](https://github.com/siactive/playerbots/issues/4) | `c6bed94b` | Synchronize `AhBot` shutdown worker exit and add mutex locking to `PerformanceMonitor`. |
| [`#5`](https://github.com/siactive/playerbots/issues/5) | `6cecb0de` | Fix positive-vs-negative GameObject entry comparisons in `GatherTravelDestination::IsActive`, `RpgTravelDestination::IsActive`, and `ChooseTravelTargetAction::setNewTarget` (including safe `std::set::erase` iteration). |
| — | `d5973375` | Remove retro 2005 and EverQuest nostalgia framing from LLM personas and system prompts. |
| — | `5a9be667` | Block unlimited vendor item AH flipping/listing while keeping limited vendor items/recipes eligible. |
| — | `fcba2a5a` | Fix fishing skill filtering, Fishing Pole (`6256`) buying/travel guards, bobber checks, and stuck exemptions. |
| — | `65a97e04` | Shrink gathering hostile radius (`30 -> 18` yd LoS), add Mining close-range fallback, retain multi-tap veins, and gate starter tool buying on raw gold. |
| — | `38e874d4` | Enable Classic `npc_vendor_template` PvP buying, Honor/Reputation/`ContentPhase` gating, and proactive PvP vendor travel. |
| — | `b179e560` | Fix `RpgTaxiAction` `+10g` gold leak by validating flightmaster first and restoring pre-flight money unconditionally. |
| — | `fc510d60` | Improve zone-wide role-aware grouping, LFG queue handling, dungeon travel/corpse runs, loot rolls, and unreachable melee-target stuck guards. |
| — | `3f6f54a8` | Add level 60 `300/300` gathering, `52–59` grinding, UBRS/raid headcount gates, and adjusted `LEADER_4/5` weighting. |
| — | `c9af4bbf` | Fix dungeon path clipping (`900.0f`), 3D/Z follow, immune-boss cooldown, `ClassicDungeonProgress` events, `GroupReadyValue` recovery, pull-first order, and instance `FleeManager` cliff/adjacent-room safety. |
| — | `5bc8d4b9` | **Batch A:** Dungeon corpse-wait release, smart Soulstone/Ankh wipe guard, group-tank pet taunt suppression, Bear/ProtWar/ProtPal tank fixes, `[0, 255]` threat clamp, tank-target DPS focus, Safe Option B `+threat`, Resto/dispel/downrank fixes, Paladin/Priest buffs, and Classic class combat fixes. |
| — | `7df45e6a` | **Batch B:** ClassicDB bandages, endgame potion ilvl, first Quiver & safe bag swaps, recipe scan & `UseAction` `find()`, class/trinket/Plate/Shield bitmasks, `80g` Classic mount budget/routing, recipient enchanting (`TARGET_FLAG_TRADE_ITEM`), Spell Foci/Basic Campfire (`818`)/tools, full-bag gold mail payout, single-item AH listing, 24-slot bank, and key-locked `GO_FLAG_LOCKED` doors/keys. |
| — | `85884dab` | **Batch C:** Graveyard/homebind `RepopAction` unstuck recovery, Classic `MANGOSBOT_ZERO` BG invite/leave, `AlteracStrategy` triggers + destroyed-tower boss gating + unloaded-grid fallbacks, WSG tunnel & Alliance jump fixes, `CleanQuestLogAction::HasProgress` & repeatable quest loop fix, `TrainerValues` & Talent spec preservation, boat/zeppelin disembark & wait budget, and `FocusTravelTargetAction` fix. |
| — | `791ce1a0` | **Batch D:** All 10 remaining Classic dungeon OOC scripts (multi-member rituals, non-leader key/item delegation, `CMSG_AREATRIGGER`, Uldaman, RFD, BRD, Stratholme, Dire Maul, ZF, Sunken Temple 6-statue order, UBRS, Scholo), in-combat `ClassicDungeonCombat` (Thermaplugg buttons, Hakkar Eternal Flames, Gandling room recovery), Druid party-healer `Innervate`, BG 80% tank/healer drop & offline Deserter (`26013`) fixes, Warlock `Drain Soul` / Mage `Evocation` / Rogue combo & poison polish, real-bag `ConsumableStrategy`, Classic guilded bag-junk cleanup, and Rare+ BoE / Epic auto-disenchant cap. |
| — | `5eb84ac1` | Fix `CraftRandomItemAction::Execute` (`CastCustomSpellAction.cpp`) null-deref crash (`GuidPosition(wot)` on `wot == nullptr`) caused by overwriting `wot` inside the craft-spell loop after a skipped non-focus spell (e.g., Basic Campfire / Enchanting before a Cooking Fire / Anvil craft). |
| — | `9b0bd883` | Add `AiPlayerbot.AvoidOppositeFactionHomeZones` (C++ default `0`): fix `WorldPosition::HasFaction` parent-zone lookup, filter opposite-faction overworld home territories in `TravelMgr::GetPartitions` for routine `Grind`/`Gather*`/`Explore`/`GenericRpg` (keeping contested zones, dungeons, quests, and lvl 22+ WPvP raids intact), fix `DeadValues::GetAnotherAppropriateClosestGraveyard` to skip enemy home zones & use `sTravelMgr.GetAreaLevel(zone)` instead of Classic DBC `area_level == 0`, and fall back to homebind in `RepopAction` when trapped in an enemy/high-level zone. |
| — | `80357c36` | Add `AiPlayerbot.ProfessionProgressionFixes` (C++ default `0`): fix Classic AH deposit math, enchanting dust valuation, `bag>50%` reagent deadlock, starter catalyst buying, self-enchanting, herb LOS grace, and class/synergy-aware primary profession training. |
| — | `f8e602af` | **Epic AV Phase 1 (`av-epic`):** Add `AvEpicTactics`/`AvPvpRangeNoDecay`/`AvAllowTrinketRecall`/`AvBotBypassRepGates`, remove 20m AV PvP range decay, exempt `LOOT_INSIGNIA` & protect AV war-chest items/recall trinkets, fix missing AV Base/Forward defend GYs, Tower Point WP, `-alterac` cleanup & mine path skips, implement 10-bucket roles + Tier 1–4 tug-of-war push, and add `SenseThreads`-safe `av loot insignia` (`22027`), `av loot mine`, `av turnin` (`Method=0/2`, `260y` radius, exact QM Z), and `av recall trinket`. |
| — | `0002eb9d` | Merge main `local-custom` (`80357c36` + `a5b3b279`) cleanly into `av-epic`. |
| — | `4781b11f` | **Epic AV Phase 2 (`av-epic`):** Add `ELEM_ESCORT_READY` gossip launch + base-transit `count>=1` Crystal/Blood turn-in, 6-bot `900y` escort rally, 14-bot/10-clicker `1500y` summoning ritual (`<100y` OOC clicker priority, unshift/dismount, `av elemental ritual` `75.0f` + `av elemental ritual hold` `85.0f` `checkInterval=1`, 4 perimeter screeners), 12-bot `1200y` friendly vanguard + `PartyMemberToHeal` healing for friendly Ivus/Lokholar/Renferal/Thurloga (`<85%` HP), 10–12 bot enemy boss counter & 8-bot `120y` disruption, `av elemental engage` (`66.0f`), and `EnemyPlayerNear` boss focus lock — verified `SenseThreads=8`-safe in live 40v40 AV soak (`18s` 10-bot Lokholar summon). |

---

## 5. Quick-Start `aiplayerbot.conf` Options

All options below are documented in `playerbot/aiplayerbot.conf.dist.in` with their upstream-compatible defaults.

| Key | C++ Default | Recommended (1,500+ Bots) | Purpose |
|---|---|---|---|
| `AiPlayerbot.AsyncPathThreads` | `0` | `6` | Async worker threads for TravelNode/Flee pathfinding |
| `AiPlayerbot.SenseThreads` | `0` | `8` | Parallel bot sense/think threads (requires `mmap.preload = 1`) |
| `AiPlayerbot.RandomBotsPerInterval` | `0` | `100` | Throttle 1 Hz `ProcessBot` scans |
| `AiPlayerbot.ActiveZonePlayerRange` | `0` | `220` | Active-zone AI update radius around real players (yd) |
| `AiPlayerbot.TravelDirectPathMaxAttempts` | `40` | `5` | Upfront direct Detour walk probe limit |
| `AiPlayerbot.TravelDirectPathMaxDist` | `0` | `1000` | Max distance (yd) for upfront direct walk probe |
| `AiPlayerbot.TravelPathDiagInterval` | `0` | `60`–`300` | `[TravelPath]` diagnostic log interval (sec) |
| `AiPlayerbot.CheatFreePotions` | `1` | `0` | Require looted/crafted/bought healing & mana potions |
| `AiPlayerbot.CheatFreeCrafting` | `1` | `0` | Require & consume real reagents/tools for tradeskills |
| `AiPlayerbot.AvoidOppositeFactionHomeZones` | `0` | `1` | Keep routine overworld Grind/Gather/Explore/Rpg travel & escape/repop graveyards out of enemy home zones |
| `AiPlayerbot.ProfessionProgressionFixes` | `0` | `1` | Fix Vanilla AH deposit math, enchanting dust base value, `bag>50%` reagent deadlock, starter catalysts, self-enchanting, herb LOS, and synergistic profession training |
| `AiPlayerbot.AvEpicTactics` | `0` | `1` | Enable Epic 2005 AV 10-bucket roles, Tier 1–4 tug-of-war, scaled defense, insignia looting, mine crates, base turn-ins, Elemental escort/10-bot summoning ritual, boss healing, and vanguard/counter AI |
| `AiPlayerbot.AvPvpRangeNoDecay` | `0` | `1` | Keep full `40y` AV PvP engagement range past 20 minutes |
| `AiPlayerbot.AvAllowTrinketRecall` | `0` | `1` | Allow Stormpike/Frostwolf Insignia recall for emergency Base GY defense (`<= 8` concurrent) and war-chest delivery |
| `AiPlayerbot.AvBotBypassRepGates` | `0` | `1` | Allow bots to trigger AV war-machine commands without reputation grind gates |
| `AiPlayerbot.WorldPvp.Enabled` | `1` | `1` | Enable World PvP town raids |
| `AiPlayerbot.WorldPvp.MinLevel` | `51` | `20` | Minimum bot level for World PvP raids |
| `AiPlayerbot.WorldPvp.Chance` | `11` | `30` | Percentage of eligible bots cycling into PvP |
| `AiPlayerbot.WorldPvp.WindowMinutes` | `16` | `30` | Per-bot raid window duration per hour (min) |
| `AiPlayerbot.WorldPvp.RollChance` | `20` | `100` | Roll chance (%) when cycling into PvP |
| `AiPlayerbot.WorldPvp.IgnoreQuestObjectives` | `0` | `1` | Allow active World PvP window to override quest travel |
| `AiPlayerbot.WorldPvp.Defense.Enabled` | `0` | `1` | Rally nearby eligible bots when town guards/civilians are attacked |
| `AiPlayerbot.WorldPvp.Defense.MaxResponders` | `10` | `15` | Max bots dispatched per town defense call |
| `AiPlayerbot.WorldPvp.Defense.LevelRange` | `10` | `10` | Allowed level delta (`±`) relative to attacker |
| `AiPlayerbot.WorldPvp.Defense.MaxDistance` | `2000` | `5000` | Max same-continent distance (yd) to pull defenders |
| `AiPlayerbot.WorldPvp.Defense.Cooldown` | `300` | `300` | Per-town defense trigger cooldown (sec) |
| `AiPlayerbot.WorldPvp.Defense.Duration` | `900` | `900` | Town defense assignment duration (sec) |
| `AiPlayerbot.LLMPersonasEnabled` | `0` | `1` | Deterministic bot chat personalities & typing styles |
| `AiPlayerbot.LLMMaxChannelResponders` | `0` | `3` | Max bot replies per channel message (plus `LLMMaxSayResponders`, `LLMMaxPartyResponders`) |
| `AiPlayerbot.LLMMinBotToBotResponders` / `Max` | `1` / `0` | `1` / `4` | Randomized bot-to-bot reply wave size (`LLMBotToBotCooldownSec`, `LLMTypingMsPerChar`) |
| `AiPlayerbot.LLMAmbientGeneralMinSec` / `Max` | `0` / `0` | `120` / `240` | Ambient `/1` General openers in real-player zones |

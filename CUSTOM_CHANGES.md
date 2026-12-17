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
  - **Living Economy Phase 2 (`2fc41230`, `AiPlayerbot.LivingEconomyOverhaul = 1`, C++ default `0`):**
    - Fixed `AhAction.cpp:298` auction priority sort bug (`i.second > j.second` instead of comparing `AuctionEntry*` heap pointers), added real `ITEM_CLASS_CONTAINER` bag upgrade power scoring (`max(1500, slots*250)`) and `ITEM_USAGE_USE` scoring (`400`), added a low-level `ITEM_USAGE_SKILL` AH reagent budget slice (`25%` above repair+ammo, capped by level), and raised per-visit AH postings to `12–15` stacks with faction-aware scarcity pricing (`1.5×–2.5×` when `< 5` lots) and `1–5%` competitive undercutting.
    - Made `AreCurrentAHListingsTooCheap` faction-aware (`houseId 1..3` vs `4..6`) with a tiered saturation cap (`45` lots per faction for `ITEM_CLASS_TRADE_GOODS` multi-page Classic depth; `12` lots for finished goods/gear/recipes) and real vendor-loss price floor (`max(SellPrice*1.25, BaseValue*0.65)`), and whitelisted crafted consumables (including `858` Lesser Healing & `3385` Lesser Mana Potions) for AH posting.
    - Added consumer AH demand & OOC usage for finished crafted goods: class-appropriate Elixirs, Sharpening/Weightstones, Wizard/Mana Oils, and Armor Kits (`2304/2313/4265/8173/15564` applied in `UseConsumableAction` strictly to unenchanted `PERM_ENCHANTMENT_SLOT == 0` Chest/Legs/Hands/Feet slots).
    - Added 4-tier market crafting priority (`CraftSpellsValue::GetCraftMarketTier` + `CraftRandomItemAction` `stable_sort`) and gray-skill profit arbitrage (`ShouldCraftSpellValue`: continues crafting profitable out-of-stock finished goods when `< 6` faction lots and `outputVal > reagentVal`).
    - Added Capital "Market Day" AH sell/shop visits (`ShouldAHSellValue` in capitals + `TravelDestinationPurpose::AH` 15-min shop cooldown), strategic Capital Banking (`TravelDestinationPurpose::Bank` + 2-stack cap on `IsItemUsefulForFutureCraft` + banking 1 copy of unlearned future recipes), unblocked buying while fresh mail sits in inbox (`!should get mail`), and cut AH item mail pickup delay to `3 min` (gold mail `15 min` in capitals) for all bots including unguilded characters.
  - **Living Economy Phase 3 (`65051d93`, gated behind `AiPlayerbot.LivingEconomyOverhaul = 1` / `ProfessionProgressionFixes = 1`, C++ defaults `0`):**
    - **Cloth Supply Chain & Bank Hoarding Unblock (`ItemUsageValue.cpp`, `CraftValues.cpp`):** Released surplus raw vanilla cloth (`2589/2592/4306/4338/14047/14256`) from First Aid guild-share and craft lockouts on healers and stocked non-Tailors (capped at `10` raw cloth / `15` held bandages; non-Tailor `ITEM_USAGE_SKILL` `< 0.25` stacks, `ITEM_USAGE_KEEP` `< 0.5` stacks), lowered `IsItemUsefulForFutureCraft` bank cap from `2` stacks to `1` stack, excluded gathering (`SKILL_MINING`/`HERBALISM`/`SKINNING`) and `SKILL_FIRST_AID` plus non-Leatherworker leather/hide hoarding from future-craft banking, added `SPELL_AURA_MOD_HEALTH_REGEN_IN_COMBAT`/`SPELL_AURA_PERIODIC_HEAL` in `IsUsefulElixirForBot` (recognizing Troll's Blood elixirs), and fixed 1c integer truncation in `GetAHFloorPricePerItem` (`SellPrice + max(2c, SellPrice / 4)`).
    - **75/150/225 Profession Cap Training (`TrainerValues.cpp`, `BudgetValues.cpp`, `TrainerAction.{h,cpp}`, `TravelValues.cpp`, `TravelStrategy.cpp`):** Filtered disallowed initial primary professions in `TrainableSpellsValue` (`ProfessionProgressionFixes`) and unaffordable tradeskill trainers in `AvailableTrainersValue`, reserved only `repair + ammo + spells` for `NeedMoneyFor::skilltraining` in `FreeMoneyForValue`, debited tradeskill/mount trainers against their matching `NeedMoneyFor` budget (with `"free money for"` cache invalidation), gated `"trainer trade"` travel on affording the cheapest trainable spell rather than all recipes at once, and raised `"trainer trade"` relevance from `6.51f` to `6.76f`.
    - **Enchanting Cold-Start & AH Price Ceilings (`AhAction.cpp`):** Tightened low-supply scarcity markup (`150–250%` → `125–175%`), capped `ITEM_QUALITY_NORMAL` consumable/trade-good AH prices at `max(SellPrice * 12, 250c)`, added price-capped green BoE `ITEM_USAGE_DISENCHANT` AH buying (`power = 550`, level cap `600/2000/5000c` and `max(SellPrice * 3, 500c)`) with the low-level craft budget slice for bootstrapping Enchanters (`skill < 75`, missing Runed Copper Rod `6218`, or `< 5` Strange Dust `10940`), and fixed the remaining raw-pointer sort bug (`i.second > j.second`).
    - **Faster Gold Mail & Gathering Z-Tolerance (`MaintenanceValues.cpp`, `AddLootAction.cpp`):** Collected capital AH gold mail after `10 min` and non-capital AH gold mail after `30 min` when a single mail carries `>= 1s` or total unclaimed AH gold reaches `>= 2s` (full pass over `m_mail`), and aligned `AddAllLootAction::AddLoot` Z tolerance to `6.0f` for `SKILL_HERBALISM`/`SKILL_MINING` under `ProfessionProgressionFixes`.
  - **Living Economy Phase 4 Polish (`2a63dfc5`, gated behind `AiPlayerbot.LivingEconomyOverhaul = 1`, C++ default `0`):**
    - **Multi-Reagent "Greedy Craft" Guard (`CraftValues.cpp`):** Prevented tier-4 white filler crafts (e.g., `Brown Linen Shirt`, `Linen Cloak`) from consuming non-vendor crafting intermediates (Cloth Bolts, Bars, Leather) in `ShouldCraftSpellValue::Calculate()` while `bag space <= 85` and the bot knows a tier-1/tier-2 craft (missing tool, Bag, Armor Kit, Green+ Gear, or skill-up finished good) that still needs more of that reagent (`reqCnt > heldCount && reqCnt <= max(12, maxStack)`), unblocking `Linen Bag` (`3` Bolts) and similar multi-reagent crafts without recursion.
    - **Low-Level Bag & Green-Gear AH Budget Slices, Low-Vendor Price Floor & Enchanter DE Cap (`AhAction.cpp`):** Extended `AhBidAction::getAhBuyBudget(usage, buyProto)` with safe AH slices above `repair + ammo` for Bags (`50%` spare, capped `10s` lvl `<20`, `50s` lvl `<40`, `2.5g` lvl `40+`, pausing at lvl `38+` while saving for a mount) and Green+ Gear upgrades (`35%` spare, capped `10s` lvl `<20`, `50s` lvl `<38`); lowered `saneWhiteCap` floor from `250c` → `20c` (`max(SellPrice * 12, 20c)`) so `5c` `Minor Healing Potions` cap at `60c` instead of `1s 85c` (leaving `SellPrice == 0` Enchanting mats untouched); and raised lvl `<20` Enchanter `ITEM_USAGE_DISENCHANT` cap & craft slice cap from `6s`/`5s` → `8.5s`.
    - **Zero-Loop Full-Bag Gold Mail Pickup (`MaintenanceValues.cpp`):** Allowed `CanGetMailValue::Calculate()` to pick up gold-only mail (`!has_items && money > 0`) even when `bag space > 80%` without raising remote `Mail` travel priority, draining unclaimed AH gold safely when bots pass a mailbox with zero capital-city ping-pong loops.
  - **Living Economy Phase 5 Maintenance Bundle (`af592ab5`, gated behind `AiPlayerbot.LivingEconomyOverhaul = 1`, C++ default `0`):**
    - **Zombie Mail Immunity & Safe Cleanup (`MaintenanceValues.cpp`, `MailAction.cpp`):** Replaced raw `mail->has_items` checks in `CanGetMailValue::Calculate()`, `ShouldGetMailValue::Calculate()`, and `TakeMailProcessor::Process()` with `bool const hasRealItems = !mail->items.empty()` so bots ignore stale `has_items = 1` flags on empty AH mails and queue `RemoveMail` for gold-only and phantom empty AH mails (`!hasRealItems && !money && sender < 10 && !HasActivePlayerMaster()`) without touching real player, item, or COD mails.
    - **Capital-Only Bank Travel Guard (`TravelStrategy.cpp`):** Routed `TravelDestinationPurpose::Bank` through `""` (`val::need travel purpose::Bank`, enforcing `AREA_FLAG_CAPITAL` + `free` strategy in `TravelValues.cpp`) when `livingEconomyOverhaul` is enabled, preserving upstream `or::{should bank deposit,should bank withdraw}` when disabled.
    - **50% Bootstrap Enchanter DE AH Budget Slice (`AhAction.cpp`):** Split the low-level craft slice in `AhBidAction::getAhBuyBudget()` into `useSkillSlice` (`spare / 4u`) and `useDeBootstrapSlice` (`ITEM_USAGE_DISENCHANT` for bootstrapping Enchanters with `skill < 75`, missing Runed Copper Rod `6218`, or `< 5` Strange Dust `10940` at `spare / 2u`), preserving the `repair + ammo` reserve and level caps (`8.5s / 25s / 1g`).
  - **Living Economy Phase 6 — Capital Service-Hub Unblock & AH/Mailbox Anti-Stall (`d243e4fd`, gated behind `AiPlayerbot.LivingEconomyOverhaul = 1`, C++ default `0`):**
    - **Service-Hub Crowd-Cap & Shuffle Exemption (`ChooseRpgTargetAction.cpp`):** Precomputed active `wantsMail`, `wantsAh`, and `wantsBank` flags before the RPG candidate loop; allowed only those needed Mailboxes, Auctioneers, and Bankers to bypass the `maxCheck = 50` shuffle cutoff, and exempted needed service hubs plus active `isTravelTarget` NPCs/objects from the `5–15` `HasSameTarget` crowd cap (leaving idle/emoting bots on the upstream `5–15` spread to prevent dogpiling).
    - **Auctioneer Anti-Hammer Cooldown & AH Early-Exit Guards (`RpgTriggers.cpp`, `AhAction.cpp`):** Added a 60-second autonomous cooldown on `RpgAHBuyTrigger::IsActive()` after `"last capital ah shop"` (preventing ~35× redundant post-scan `AhBidAction` retries and `m_ahActionMutex` contention), changed `AhAction::ExecuteCommand` unaffordable-deposit check from `return false` to `continue` so bots still post cheaper AH items matching `CanAHSellValue::GetAuctionDeposit()`, and stamped `"last capital ah shop"` on `AhBidAction::ExecuteCommand` `map.empty()` and `totalcount > 10` early exits.
  - **Living Economy Phase 7 — Open-World AH Haul Gate & Bag-Bloat Fixes (`95b6cf45`, gated behind `AiPlayerbot.LivingEconomyOverhaul = 1`, C++ default `0`):**
    - **Realistic Open-World AH Haul Gate (`MaintenanceValues.cpp`):** Kept in-capital Market-Day AH selling untouched, while requiring open-world bots with `bag space > 80%` to carry a genuine AH haul (`>= 4` `ITEM_USAGE_AH` stacks, `>= 1` Uncommon+ BoE, Recipe, Market Finished Good, or `>= 10`-count Trade Good stack — plus a `>= 95%` `!can sell` emergency lockup valve) before pulling them away from local quest-hub Vendors (`6.94f`) to Capital Auctioneers (`6.95f`).
    - **30-Min Capital AH Shopping Cooldown (`TravelValues.cpp`):** Extended `"last capital ah shop"` travel cooldown from `900s` (`15m`) to `1800s` (`30m`) to curb repeat Auctioneer detours within a single city stay.
    - **Rogue/Warrior Thrown-Weapon & Mage Conjure Bag-Bloat Fixes (`ItemUsageValue.cpp`, `CraftValues.cpp`):** Fixed `ItemUsageValue::Calculate()` reading `PLAYER_AMMO_ID` (`0` for Thrown weapons equipped in `EQUIPMENT_SLOT_RANGED`), stopping infinite `ITEM_USAGE_EQUIP` thrown-weapon vendor buys and capping thrown reserves to `1` bag stack (+ equipped stack); excluded `ITEM_FLAG_CONJURED` spells from `CraftSpellsValue::Calculate()` so `CraftRandomItemAction` no longer dispatches `castnc <ConjureFood/Water> 20` on 0-reagent Mage conjurations (which class triggers already handle cleanly).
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
| `AiPlayerbot.LivingEconomyOverhaul` | `0` | `1` | Faction-aware multi-page AH depth (45 Trade Goods / 12 finished), `125–175%` scarcity / `1–5%` undercut pricing & white-item ceilings (`max(SellPrice*12, 20c)`), bag/green-gear/consumable/armor-kit/Troll's Blood demand & AH budget slices, cloth/bank hoarding unblock, 75/150/225 skilltraining budget & travel, Enchanter green-BoE DE buying (`50%` bootstrap slice), tiered market crafting with multi-reagent filler reserve & profit arbitrage, open-world AH haul gate & 30m capital AH shop cooldown, thrown-weapon & conjured-food bag-bloat fixes, capital-only Bank & Market-Day AH visits with service-hub crowd-cap/anti-hammer fixes, and fast/full-bag-safe/zombie-immune AH item & gold mail pickup |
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

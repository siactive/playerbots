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
  - Deterministic per-GUID SplitMix64 personas (`LLMPersonasEnabled`), per-channel/say/party responder caps, staggered 1–4 bot-to-bot reply waves with anti-ping-pong cooldown, realistic typing delays (`LLMTypingMsPerChar`), and zone-ambient `/1` General openers (`LLMAmbientGeneralMinSec`/`MaxSec`) in non-instance zones where a real player is present.

---

## 4. Bug Fixes

| Issue | Commit | Summary |
|---|---|---|
| [`#1`](https://github.com/siactive/playerbots/issues/1) | `87c88728` | Re-add `+rpg craft` / `-rpg craft` in `RpgStrategy::OnStrategyAdded` / `OnStrategyRemoved` so autonomous bot crafting and smelting run by default. |
| [`#2`](https://github.com/siactive/playerbots/issues/2) | `87c88728` | Guard `GatherMining`/`GatherSkinning` travel on tool ownership (`2901`/`7005`) and extend `NeedsProfessionReagentsValue` + `BuyAction` so bots buy missing vendor tools (`2901`, `7005`, `5956`). |
| [`#3`](https://github.com/siactive/playerbots/issues/3) | `6ca61ac8` | Guard `PlayerbotAI::UpdateAI` `GetMap()` calls with `IsInWorld()` and `!IsBeingTeleported()`. |
| [`#4`](https://github.com/siactive/playerbots/issues/4) | `c6bed94b` | Synchronize `AhBot` shutdown worker exit and add mutex locking to `PerformanceMonitor`. |
| [`#5`](https://github.com/siactive/playerbots/issues/5) | `local-custom` | Fix positive-vs-negative GameObject entry comparisons in `GatherTravelDestination::IsActive`, `RpgTravelDestination::IsActive`, and `ChooseTravelTargetAction::setNewTarget` (including safe `std::set::erase` iteration). |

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

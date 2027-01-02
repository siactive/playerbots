# Living Azeroth — PlayerBots for CMaNGOS Classic 1.12.1 (`siactive/playerbots`)

> [!IMPORTANT]
> **Vanilla 1.12.1-Only Hard-Fork Compatibility Notice (`living-azeroth`):**
> - The **`living-azeroth`** branch (renamed from `local-custom`) is a permanent **CMaNGOS Classic (Vanilla 1.12.1)-only hard fork** requiring paired **`siactive/mangos-classic` (`living-azeroth`) + `siactive/playerbots` (`living-azeroth`)**.
> - All TBC (`MANGOSBOT_ONE`), WotLK (`MANGOSBOT_TWO`), Death Knight, bundled `ahbot`, and non-CMaNGOS (`MANGOS`) code has been permanently removed — this branch **will not compile** on TBC, WotLK, or stock upstream `cmangos/mangos-classic`.
> - Need the last pre-hard-fork multi-expansion-compatible snapshot? Check out branch **`archive/pre-vanilla-hardfork`** or tag **`v2-pre-vanilla-fork-baseline`**. The `master` branch remains untouched at the upstream `cmangos/playerbots` fork point.
> - **Phase 1 & Phase 2 Organic Living-World Architecture:** Phase 1 delivers owned `GoalLease` arbitration, bounded `TownErrandPlan` checklists, shared per-map `SquadBlackboard` coordination, `FactionMarketLedger` live faction AH valuation/scarcity tracking, `BotBudgetPlanner`, and organic consumable defaults (`CheatFreeAmmo = 0`, `CheatFreeFoodAndWater = 0`, `CheatFreePoisons = 0`; `CheatFreeClassReagents = 1`, `CheatFreeSoulShards = 1`, `taxi`, and `breath` remain QoL-exempt; `BUILD_PLAYERBOTS_TESTS = OFF`). Phase 2 adds persistent bot profiles, social graphs, episodic memories, and autonomous bot guild directors (`BotSocialMgr` / `AutonomousGuildMgr`, auto-creating 4 additive `classiccharacters` tables on boot while leaving human guilds strictly untouched), a pooled 2-thread HTTP Keep-Alive actionable Ollama LLM worker, scoped dual-channel combat + 1-tick `ReactionEngine` + 24-pt `SpatialUtilitySolver`, and a 139-spec data-driven `BossEncounterDriver` (`−8,623` net LOC, `−1.36 MB` binary shrink).

> **Make your solo Vanilla 1.12.1 realm feel like a thriving 2005 server.** This fork of [`cmangos/playerbots`](https://github.com/cmangos/playerbots) pairs with **[`siactive/mangos-classic`](https://github.com/siactive/mangos-classic)** (`living-azeroth` branch) to power **2,000–2,300+ autonomous bots** that level, craft, trade, form dungeon and raid groups, fight in epic Alterac Valley wars, defend towns, and chat like real guildmates. See **[CUSTOM_CHANGES.md](CUSTOM_CHANGES.md)** for the full plain-English feature guide, config table, and expandable commit log.

## What Makes This Fork Different

- **Persistent Identity, Social Memory & Autonomous Bot Guilds (`BotSocialMgr` & `AutonomousGuildMgr`):** Every bot carries a persistent, race/class/level-coherent profile, up to 24 social edges (`Friend`, `DungeonBuddy`, `GuildBuddy`, `PvpRival`, `TrustedCrafter`, `HumanPlayer`), and up to 8 episodic memories from real boss kills, wipes, loot wins, trades, duels, and PvP kills—persisted asynchronously across restarts. Bot-only guilds evolve authentic Vanilla identities, officer/crafter/lead roles, dynamic MOTDs, and scheduled guild events (while guilds with any real human player are 100% protected), and LFM/grouping naturally favors friends, dungeon buddies, and active guild events.
- **Pooled Actionable Local AI Chat (Ollama):** A dedicated 2-thread HTTP/1.1 Keep-Alive `LlmWorkerPool` drives coherent personas, shared channel history, episodic memory & relationship context, natural typing delays, event-aware `/1` General and `/g` Guild openers, party/raid banter, and validated actionable `[INTENT:...]` hooks (`INVITE_SPEAKER`, `OFFER_SERVICE`, `MEMORY`, `AFFINITY`) with immersion-breaking ELIZA/meme spam retired—burning zero threads and zero GPU when `LLMEnabled = 0` or nobody is around.
- **Real Player-Driven Economy & Professions (1–300):** Powered by **`FactionMarketLedger`** (live faction-scoped AH clearing prices, scarcity scoring, and O(1) indexed buying) and **`BotBudgetPlanner`**, bots gather scarce herbs/ore/leather, buy and craft real potions, elixirs, food/water/pet food, Engineering ammo, thrown weapons, and Rogue poisons (`CheatFreeAmmo = 0`, `CheatFreeFoodAndWater = 0`, `CheatFreePoisons = 0`; keeping `taxi`, `breath`, vendor class reagents, and Soul Shards QoL-exempt), craft at Forges/Anvils/Alchemy Labs/Moonwells, advance through 1–300 specializations, and save for authentic Patch 1.12.1 mounts.
- **Coordinated Squads, Dual-Channel Combat, 139-Spec `BossEncounterDriver` & All 19 Classic Dungeons:** Shared per-map **`SquadBlackboard`** coordinates MT/OT vs. Raid healer triage (with incoming-heal effective-HP tracking), interrupt claim rotations, shared CC/focus locks, pull-state holds, cleared-breadcrumb retreat paths, and sticky dungeon/raid roles. In high-fidelity combat (dungeons, raids, BGs, near humans), scoped dual-channel execution weaves cast-safe `Locomotion` + Vanilla DBC `OffGcd` + `PrimaryGcd` alongside 1-tick `ReactionEngine` and a compact 24-point **`SpatialUtilitySolver`** (dodging `DynamicObject` AoE + hazards while avoiding unpulled packs and favoring cleared breadcrumbs & healer LoS). All 19 Classic 5-man dungeons and world bosses run on a zero-reset declarative **`BossEncounterDriver`** (`139` specs across `21` maps) backed by 12 shared `EncounterPrimitives` also deduplicating all 7 Classic raid suites.
- **Endgame World Bosses & Full Classic Raid AI:** Autonomous 20- and 40-man raid recruiting, World Boss awareness & strategies (**Kazzak, Azuregos, Emerald Dragons**), boss-scoped resistance gear & protection potions (**Onyxia Scale Cloak**, FR/NR/FrR, Frost Wands, Tier Tokens), sticky raid assignments via `SquadBlackboard`, and dedicated boss-by-boss mechanics across **Onyxia, Molten Core, Blackwing Lair, Zul'Gurub, AQ20, AQ40, and Naxxramas**.
- **Epic Battlegrounds & World PvP:** True 2005 Alterac Valley tactics (Ivus/Lokholar 10-bot summons, Wing Commanders & Air Strikes, Cavalry & Ground Assaults, Korrak squads, Landmine skirting, Shredder runners, trinket recalls, multi-AV scaling, and responding to your `/bg` callouts), overhauled **Warsong Gulch** and **Arathi Basin** tactics, PvP Trinkets, balanced healer queues, and symmetric rotating World PvP town raids plus guard-attack town defense.
- **Owned Goal Arbitration, Smarter Classes & High-Population Performance:** **`GoalLease`**, bounded **`TownErrandPlan`** checklists, and `MoveChannel::Macro` vs. `Tactical` eliminate capital lingering and director conflicts; flyweight static factories, tick-phase value caching, async pathfinding, and parallel bot thinking keep 2,200+ active bots running smoothly (~31–35 ms continent ticks, ~2.6 MB/bot RAM). *(**Windows hybrid CPU tip:** On Intel 12th–14th gen / Core Ultra P+E CPUs, pin `mangosd.exe` to **P-cores only** (`No E-cores`) with `Ultimate Performance` active to avoid ~`1.7×` slower ticks from Windows Thread Director E-core shunting—see [CUSTOM_CHANGES.md](CUSTOM_CHANGES.md).)*

---

## Upstream Lineage & Install Notes

Originally derived from **ike3's** Bot AI Core and [`cmangos/playerbots`](https://github.com/cmangos/playerbots), now maintained on `living-azeroth` as a dedicated **CMaNGOS Classic (Vanilla 1.12.1)** fork.

This system brings the following features:
- Populate the open world with autonomous Vanilla 1.12.1 playerbots
- Populate Classic Battlegrounds (WSG, AB, Alterac Valley) with playerbots
- Use alt characters as playerbots
- Do any kind of Classic PvE content (dungeons, world bosses, and 20/40-man raids)
- Detailed configuration of playerbot behaviors (`aiplayerbot.conf`)
- Full player command set to direct party/raid bots and request trade/utility services

### Compiling Code
If you're new to building CMaNGOS, check the official guide:
https://github.com/cmangos/issues/wiki/Installation-Instructions

- Enable PlayerBots in CMake with `-DBUILD_PLAYERBOTS=ON` (unit tests are gated off by default via `-DBUILD_PLAYERBOTS_TESTS=OFF` for faster builds).
- Building [`siactive/mangos-classic`](https://github.com/siactive/mangos-classic) (`living-azeroth`) automatically fetches this repository on `living-azeroth`.
- After building, copy the generated `aiplayerbot.conf.dist` (from `playerbot/aiplayerbot.conf.dist.in`) beside `mangosd.conf` and `realmd.conf`, rename it to `aiplayerbot.conf`, and tune as desired.

### Apply DB Modifications
- Using `InstallFullDB.sh`:
  1. Execute the script once to generate `InstallFullDB.config`, then close it.
  2. Edit `InstallFullDB.config` and add `PLAYERBOTS_DB="YES"` at the end.
  3. Run `4) Full installation` (fresh install) or `5) Advanced DB management` → `8) Create and fill playerbots db`.
- Manually:
  1. Go to `src/modules/PlayerBots/sql`.
  2. Apply `.sql` files from `characters/` to your `classiccharacters` database.
  3. Apply `.sql` files from `world/classic/` to your `classicmangos` world database.

After completing the steps above, review `aiplayerbot.conf` and start your server. First launch will take extra time while initial bot characters and caches are generated. Have fun! 🥳

## How to Use
- [List of Commands](https://docs.google.com/document/d/1xIdu5l5lAKLSKhqZ2Hb6vaU8qJgbbLwCw4MxmhCW_gI/edit#heading=h.vsmxe9r82yc7)
- [Playerbots Behavior AddOn](https://github.com/celguar/mangosbot-addon)
- [Playerbot Inventory AddOn](https://github.com/davidonete/mangosbot-EngBags)
- [Playerbots Discord Channel](https://discord.gg/vmjZUnPUdr)

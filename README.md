# Living Azeroth — PlayerBots for CMaNGOS Classic 1.12.1 (`siactive/playerbots`)

> [!IMPORTANT]
> **Vanilla 1.12.1-Only Hard-Fork Compatibility Notice (`living-azeroth`):**
> - The **`living-azeroth`** branch (renamed from `local-custom`) is a permanent **CMaNGOS Classic (Vanilla 1.12.1)-only hard fork** requiring paired **`siactive/mangos-classic` (`living-azeroth`) + `siactive/playerbots` (`living-azeroth`)**.
> - All TBC (`MANGOSBOT_ONE`), WotLK (`MANGOSBOT_TWO`), Death Knight, bundled `ahbot`, and non-CMaNGOS (`MANGOS`) code has been permanently removed — this branch **will not compile** on TBC, WotLK, or stock upstream `cmangos/mangos-classic`.
> - Need the last pre-hard-fork multi-expansion-compatible snapshot? Check out branch **`archive/pre-vanilla-hardfork`** or tag **`v2-pre-vanilla-fork-baseline`**. The `master` branch remains untouched at the upstream `cmangos/playerbots` fork point.
> - **Phase 1 Organic Living-World Defaults:** Introduces owned `GoalLease` arbitration, bounded `TownErrandPlan` checklists, shared per-map `SquadBlackboard` coordination, `FactionMarketLedger` live faction AH valuation/scarcity tracking, `BotBudgetPlanner`, and organic consumable defaults (`CheatFreeAmmo = 0`, `CheatFreeFoodAndWater = 0`, `CheatFreePoisons = 0`), while `CheatFreeClassReagents = 1`, `CheatFreeSoulShards = 1`, `taxi`, and `breath` remain QoL-exempt by default (`BUILD_PLAYERBOTS_TESTS = OFF`).

> **Make your solo Vanilla 1.12.1 realm feel like a thriving 2005 server.** This fork of [`cmangos/playerbots`](https://github.com/cmangos/playerbots) pairs with **[`siactive/mangos-classic`](https://github.com/siactive/mangos-classic)** (`living-azeroth` branch) to power **2,000–2,300+ autonomous bots** that level, craft, trade, form dungeon and raid groups, fight in epic Alterac Valley wars, defend towns, and chat like real guildmates. See **[CUSTOM_CHANGES.md](CUSTOM_CHANGES.md)** for the full plain-English feature guide, config table, and expandable commit log.

## What Makes This Fork Different

- **A Living World Community:** Bots organize into proper guilds (and prefer grouping with guildmates), gather for **Darkmoon Faire**, the **STV Fishing Extravaganza**, **Gurubashi Arena**, and **Winter Veil**, duel outside capital gates with spectators cheering, hang out on docks and landmarks, and offer whisper/trade services (`water`, `food`, `portal`, `enchant`, `lockpick`, and `summon` with real party clickers).
- **Optional Local AI Chat (Ollama):** Give bots distinct personalities, natural typing delays, event-aware `/1` General and `/g` Guild openers, party/raid banter, reactive comments on boss kills, wipes, loot rolls, and level-ups, and live Alterac Valley callout flavor—all running locally with zero idle GPU usage when nobody is around.
- **Real Player-Driven Economy & Professions (1–300):** Powered by **`FactionMarketLedger`** (live faction-scoped AH clearing prices, scarcity scoring, and O(1) indexed buying) and **`BotBudgetPlanner`**, bots gather scarce herbs/ore/leather, buy and craft real potions, elixirs, food/water/pet food, Engineering ammo, thrown weapons, and Rogue poisons (`CheatFreeAmmo = 0`, `CheatFreeFoodAndWater = 0`, `CheatFreePoisons = 0`; keeping `taxi`, `breath`, vendor class reagents, and Soul Shards QoL-exempt), craft at Forges/Anvils/Alchemy Labs/Moonwells, advance through 1–300 specializations, and save for authentic Patch 1.12.1 mounts.
- **Coordinated Squads, All 19 Classic 5-Man Dungeons & Polite LFM:** Shared per-map **`SquadBlackboard`** coordinates MT/OT vs. Raid healer triage (with incoming-heal effective-HP tracking), interrupt claim rotations, shared CC/focus locks, pull-state holds, cleared-breadcrumb retreat paths, and sticky dungeon/raid roles. Bots form `1T/1H/3D` groups in capitals and leveling zones, advertise in LFG/Trade/General, politely whisper solo players (passing you lead on join), and execute dedicated boss-fight strategies across all 19 Classic dungeons (including Scarlet Monastery's 4 wings).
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

# PlayerBots — High-Population Living World Fork (`siactive/playerbots`)

> **Paired fork of [`cmangos/playerbots`](https://github.com/cmangos/playerbots)** engineered to run with **[`siactive/mangos-classic`](https://github.com/siactive/mangos-classic)** (`local-custom` branch) for **2,000–2,300+ concurrent Vanilla 1.12.1 bots**. All new `aiplayerbot.conf` toggles default to upstream-compatible behavior unless enabled. See **[CUSTOM_CHANGES.md](CUSTOM_CHANGES.md)** for full details, commit log, and `aiplayerbot.conf` option tables.

## Fork Highlights

- **Async Pathfinding & Parallel Bot Sense (`BotAsyncTaskPool` / `BotSenseTaskPool`):** Offloads Detour `TravelNode` and `FleeManager` queries to async worker threads (`0` drops under load), splits continent AI into parallel read-only sense + serial apply with cross-bot deferral tripwires, and adds `[MapProf]` / `[AIProf]` / `[TravelPath]` profiling.
- **Autonomous Classic Dungeon Clearing & Capital LFM (`CapitalDungeonLfm.*`):** Role-balanced (`1T/1H/3D`) capital-city dungeon recruiting (`LFG`/`Trade`/`General` ads + polite direct whispers to eligible real players with `lfm join`/`pass`/`list`/`stop` and automatic leader handoff), tank-led pack-by-pack clearing with leveling flex-tanks, kill-refreshed boss timers, dungeon corpse runs, and scripted OOC/in-combat mechanics across all 19 Classic 5-man dungeons.
- **Epic 2005 Alterac Valley Bot AI (`AiPlayerbot.Av*`):** Tug-of-war tower/GY defense and push tactics, Ivus/Lokholar 10-bot summoning rituals & escorts, Wing Commander rescues/beacons, Cavalry & Ground Assault turn-ins, Korrak strike squads, Landmine skirting, Shredder runners, trinket recall, multi-AV scaling, and real-player `/bg` tactical nudges + Ollama AV flavor.
- **Living Economy & Safe Leveling (`LivingEconomyOverhaul`, `ProfessionProgressionFixes`, `SafeTravelAndGraduation`):** Real consumable/reagent/tool demand (`CheatFreePotions=0`, `CheatFreeCrafting=0`), faction-linked multi-page AH pricing & scarcity depth, Anvil/Forge crafting stations, self- & recipient-enchanting, synergistic professions & 75/150/225 rank-ups, safe level-gated flight paths/taxis & Tier-2 zone graduation, opposite-faction home-zone avoidance, and elevator/transport & cross-map safety fixes.
- **Symmetric World PvP & Local LLM Chat (`WorldPvp.*`, `LLM*`):** 5 balanced rotating contested town raid hubs, automatic town guard/civilian defense rallies, deterministic SplitMix64 bot chat personas, responder caps, typing delays, and zone-ambient `/1` General openers.

---

## Upstream Playerbots README

Bot AI Core from ike3 for cmangos classic, tbc and wotlk

This system brings the following features:
- Populate the open world with playerbots
- Populate BGs and Arenas with playerbots
- Use alt characters as playerbots
- Do any kind of PvE content (with some guidance on complex mechanics)
- Very detailed configurations of playerbot behaviors (for the min-maxers out there :D)
- Multiple commands to request playerbots do what you require

# How to install
## Compiling Code
If you're new to building CMaNGOS, check the official guide
https://github.com/cmangos/issues/wiki/Installation-Instructions

Important: to enable the playerbots you need to check it in cmake ( `BUILD_PLAYERBOTS` ✅ )

After successful build get aiplayerbot.conf file from "src/modules/Bots/playerbot/aiplayerbot%expansion.conf.dist" (based on expansion you use) and put it to the same folder where mangosd.conf and realmd.conf are, and remove ".dist" from its name

## Apply DB modifications
- Using the `InstallFullDB.sh` script:
  1. Execute the script once to generate the `InstallFullDB.config` file, after that close the script
  2. Edit `InstallFullDB.config` and add `PLAYERBOTS_DB="YES"` at the end and save it
  3. Depending on if you have a previous installation or want to do a fresh installation:
     - For a fresh install pick the option `4) Full installation`
     - To install only the playerbots DB pick the option `5) Advanced DB management` and then `8) Create and fill playerbots db`

- Manually:
  1.  Go to "src/modules/Bots/sql"
  2.  Apply .sql files from "characters" folder to characters database
  3.  Apply .sql files from "world" folder to world database
  
  **IMPORTANT**: There are several .sql files that are in a `vanilla`, `tbc` or `wotlk` folder. You should only use the files in the folder for the core expansion you are currently using.

After you complete all steps above you can check bots config and start your server. It'll take some time for the first time, as gear/characters for bots will be generated at first launch. Have fun! 🥳

## How to Use
- [List of Commands](https://docs.google.com/document/d/1xIdu5l5lAKLSKhqZ2Hb6vaU8qJgbbLwCw4MxmhCW_gI/edit#heading=h.vsmxe9r82yc7)
- [Playerbots Behavior AddOn](https://github.com/celguar/mangosbot-addon)
- [Playerbot Inventory AddOn](https://github.com/davidonete/mangosbot-EngBags)
- [Playerbots Discord Channel](https://discord.gg/vmjZUnPUdr)

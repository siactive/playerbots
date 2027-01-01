# PlayerBots — High-Population Living World Fork (`siactive/playerbots`)

> **Make your solo Vanilla 1.12.1 realm feel like a thriving 2005 server.** This fork of [`cmangos/playerbots`](https://github.com/cmangos/playerbots) pairs with **[`siactive/mangos-classic`](https://github.com/siactive/mangos-classic)** (`local-custom` branch) to power **2,000–2,300+ autonomous bots** that level, craft, trade, form dungeon and raid groups, fight in epic Alterac Valley wars, defend towns, and chat like real guildmates. Every new `aiplayerbot.conf` setting defaults to stock upstream behavior until you turn it on. See **[CUSTOM_CHANGES.md](CUSTOM_CHANGES.md)** for the full plain-English feature guide, config table, and expandable commit log.

## What Makes This Fork Different

- **A Living World Community:** Bots organize into proper guilds (and prefer grouping with guildmates), gather for **Darkmoon Faire**, the **STV Fishing Extravaganza**, **Gurubashi Arena**, and **Winter Veil**, duel outside capital gates with spectators cheering, hang out on docks and landmarks, and offer whisper/trade services (`water`, `food`, `portal`, `enchant`, `lockpick`, and `summon` with real party clickers).
- **Optional Local AI Chat (Ollama):** Give bots distinct personalities, natural typing delays, event-aware `/1` General and `/g` Guild openers, party/raid banter, reactive comments on boss kills, wipes, loot rolls, and level-ups, and live Alterac Valley callout flavor—all running locally with zero idle GPU usage when nobody is around.
- **Real Player-Driven Economy & Professions (1–300):** With free potions and free crafting turned off, bots gather real herbs/ore/cloth, craft at actual Forges, Anvils, Alchemy Labs, and Moonwells, enchant and disenchant gear, pick synergistic professions, advance through Journeyman/Expert/Artisan/Specializations, and save for authentic Patch 1.12.1 mounts—feeding a lively, faction-linked Auction House with fair scarcity pricing and price caps.
- **All 19 Classic 5-Man Dungeons & Polite LFM:** Bots form real `1T/1H/3D` groups in capitals and leveling zones, advertise in LFG/Trade/General, and politely whisper solo players (automatically passing you party lead when you join). Inside, they clear pack-by-pack with tank-led pulls, patrol awareness, fear/flee protection, `{skull}`/`{cross}` focus marks, real CC, fair human-group loot etiquette, scripted doors/keys/levers/escorts/rituals, and **dedicated boss-fight strategies across Scarlet Monastery (4 wings), 8 mid-tier dungeons (SFK, BFD, Gnomeregan, RFD, Uldaman, Zul'Farrak, Maraudon, Sunken Temple), and all 5 endgame dungeons (+ UBRS: Blackrock Depths, LBRS/UBRS, Dire Maul, Scholomance, and Stratholme)**.
- **Endgame World Bosses & Full Classic Raid AI:** Autonomous 20- and 40-man raid recruiting, World Boss awareness & strategies (**Kazzak, Azuregos, Emerald Dragons**), boss-scoped resistance gear & protection potions (**Onyxia Scale Cloak**, FR/NR/FrR, Frost Wands, Tier Tokens), and dedicated boss-by-boss mechanics across **Onyxia, Molten Core, Blackwing Lair, Zul'Gurub, AQ20, AQ40, and Naxxramas**.
- **Epic Battlegrounds & World PvP:** True 2005 Alterac Valley tactics (Ivus/Lokholar 10-bot summons, Wing Commanders & Air Strikes, Cavalry & Ground Assaults, Korrak squads, Landmine skirting, Shredder runners, trinket recalls, multi-AV scaling, and responding to your `/bg` callouts), overhauled **Warsong Gulch** and **Arathi Basin** tactics, PvP Trinkets, balanced healer queues, and symmetric rotating World PvP town raids plus guard-attack town defense.
- **Smarter Classes, Gear & Leveling:** Overhauled stat weights for all **27 Classic specs**, smart healer downranking and overheal canceling, refined Classic tanking, all-9-class rotation & Hunter pet/Warlock stone fixes, smart quest rewards with natural leveling variance (converging on Pre-BiS at 55+), safe level-gated flight paths, opposite-faction home-zone avoidance, and no bot res-sickness loops.
- **Built for High-Population Performance:** Async pathfinding and parallel bot thinking keep 2,000–2,300+ active bots running smoothly with clean logs and fixed memory leaks. *(**Windows hybrid CPU tip:** On Intel 12th–14th gen / Core Ultra P+E CPUs, pin `mangosd.exe` to **P-cores only** (`No E-cores`) with `Ultimate Performance` active to avoid ~`1.7×` slower ticks from Windows Thread Director E-core shunting—see [CUSTOM_CHANGES.md](CUSTOM_CHANGES.md).)*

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

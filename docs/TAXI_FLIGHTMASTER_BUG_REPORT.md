# Taxi & Flight Master Investigation & Bug Report (Fork Record)

Paired fork commits on `local-custom`:
- **Core (`siactive/mangos-classic`):** `a49fa6ac5`
- **PlayerBots (`siactive/playerbots`):** `07fa6086`

---

## 1. Summary of Verified Bugs & Root Causes

### A. Core (`mangos-classic`) Bugs

1. **Fast Segment-0 Skip-Start (`Player::OnTaxiFlightUpdate`, `Player.cpp`) — HIGH (All 36/61 short-takeoff FMs, real players + bots)**
   - **Root Cause:** `Unit::UpdateSplineMovement(diff)` advances the taxi spline (`32 y/s`) *before* `i_motionMaster.UpdateMotion(diff)` invokes `Player::OnTaxiFlightUpdate`. Whenever `dist(player, wpt[1]) < 32 * diff / 1000` (measured directly in `TaxiPathNode.dbc`: **29 routes across 15 FMs** `< 3.2y / 100ms` and **85 routes across 36/61 FMs** `< 6.4y / 200ms`, worst: Thorium Point A `34ms`, Orgrimmar `6/8 < 100ms` / `8/8 < 200ms`, Camp Mojache `37ms`, Valormok `48ms`, Nethergarde `50ms`, Sentinel Hill, Ironforge `7/9 < 200ms`), Tick 2 sees `waypointIndex >= 1`. Because `start` required `!waypointIndex && !m_taxiTracker.GetCurrentWaypoint()`, `start` evaluated `false`, starting the loop at `next = 1` and skipping `next = 0` (`OnTaxiFlightRouteStart` → `ModifyMoney(-cost)`), granting free flights to real players, minting `100%` of fare under PlayerBots' old `UseTaxi` pre-add hack, and desyncing `m_locationIndex`.
   - **Fix (`a49fa6ac5`):** Changed `start = !m_taxiTracker.GetCurrentWaypoint()` with `if (waypointIndex > current || (start && waypointIndex >= current))` and `if (waypointIndex >= map.size()) return false;` so `next = current` (`0` on fresh flights, `R` on resumed flights) always executes without unsigned underflow or out-of-bounds access.

2. **Non-Commercial Taxi Cost Leak & `m_cost` Underflow (`Taxi::Tracker::AddRoute`/`UpdateRoute`, `Player::ActivateTaxiPathTo`) — HIGH**
   - **Root Cause:** `Taxi::Tracker::AddRoute` initialized `uint32 cost = entry->price;` even when `!commercial` (`discountMulti <= 0.0f`), so `Route.cost` still charged on `LongFlightPathsPersistence = 0` and underflowed `m_cost -= route.cost` on route completion. In addition, `ActivateTaxiPathTo` had no `freeFlight` flag, forcing PlayerBots to hack `SetMoney` before/after takeoff around asynchronous Tick 2 fare deduction.
   - **Fix (`a49fa6ac5`):** Added optional `bool freeFlight = false` to both `ActivateTaxiPathTo` overloads (real players keep default `false`, 100% unchanged), initialized `cost = 0` for `!commercial` routes regardless of `LongFlightPathsPersistence`, guarded `ModifyMoney` on `cost > 0`, and clamped `m_cost` subtraction against underflow.

3. **Unvalidated Cross-Map / Instanceable / BG Destinations & Neutral FM Opposite-Faction Mounts (`Player::ActivateTaxiPathTo`, `Taxi::Tracker::AddRoute`) — CRITICAL**
   - **Root Cause:** `ActivateTaxiPathTo` only validated `nodes[0]`, allowing Alterac Valley (`map = 30`) routes `383` (`Undercity -> Frostwolf Keep`) and `314` (`Ironforge -> Dun Baldar`) to pass gate checks and fail mid-flight. Separately, `Taxi::Tracker::AddRoute` only checked `entry->from` via `ObjectMgr::GetTaxiMountDisplayId`, which falls back to the opposite faction's `MountCreatureID` when the player's team slot is `0` — permitting Neutral FMs (Ratchet, Marshal's Refuge) to accept opposite-faction destinations.
   - **Fix (`a49fa6ac5`):** Validated every destination `nodes[i]` (`i >= 1`) against missing/cross-map/instanceable NPC destinations and out-of-BG battleground maps (preserving scripted `SPELL_EFFECT_SEND_TAXI` and in-BG flights), and required explicit own-faction `MountCreatureID[teamIdx]` on both `from` and `to` nodes when `requireModel` is true.

4. **Cross-Map Resume Ordering Stranding `TRACKER_TRANSFER` (`PathMovementGenerator.cpp`, `Player::OnTaxiFlightSplineUpdate`) — CRITICAL**
   - **Root Cause:** `TaxiMovementGenerator::Resume` called `OnTaxiFlightSplineEnd()` (transitioning tracker state to `TRACKER_TRANSFER`) *before* `OnTaxiFlightSplineUpdate()`, causing the cross-map branch (`GetState() < TRACKER_TRANSFER`) to skip `TeleportTo` and expire mid-air while leaving `m_taxiTracker` permanently stuck in `TRACKER_TRANSFER` (persisting `taxi_path = '26#314'` on Alliance Ironforge → AV flights).
   - **Fix (`a49fa6ac5`):** Moved `if (GetMountID()) OnTaxiFlightSplineEnd()` into `OnTaxiFlightSplineUpdate`'s same-map branch, respected `IsBeingTeleportedFar()`, and called `OnTaxiFlightEject(true)` on failed `TeleportTo`, stuck `TRACKER_TRANSFER`, or failed `Move(unit)`.

---

### B. PlayerBots (`playerbots`) Bugs

1. **Counterfeit Gold Printing (`MovementActions.cpp::UseTaxi`) & Gold Wiping (`RpgSubActions.cpp`, `WorldBuffTravelActions.cpp`) — CRITICAL**
   - **Root Cause:** Because `ActivateTaxiPathTo` deducts fare asynchronously on Tick 2+:
     - `MovementAction::UseTaxi` added `+tEntry->price` via `SetMoney` and only restored on `!goTaxi`. Combined with AV Path `383` (`Undercity -> AV`, 0 map-0 waypoints, instant Tick 1 BG teleport reject → 3–4s retry loop), fast segment-0 skip-start, reputation/PvP discounts (`+10–20%`), and cross-bot emote ejects, bots printed unbounded gold (e.g., `Kegalka` 458× ≈ `46.72g`, `Gemogri` 61× ≈ `6.22g` in 3.5h logs).
     - Conversely, `RpgTaxiAction::Execute` and `WorldBuffTravelApplyAction::TakeFlightFromMaster` added `+100000` and immediately restored `SetMoney` *before* Tick 2 deduction, draining/wiping real bot gold even with `BotCheatMask::taxi`/`gold`.
   - **Fix (`07fa6086`):** Removed all 3 `SetMoney` taxi hacks completely; passed `freeFlight` (`gold || taxi` cheat for `UseTaxi`/`RpgTaxiAction`/`TaxiAction`, `true` for `WorldBuffTravel`) with `spellid = 0` (`requireModel = true`), safe pre-takeoff `if (!IsTaxiFlying()) OnTaxiFlightEject(true)` + `Unmount()` + `RemoveShapeshift()`, and clean `MinimalMove` failure/completion `lastPath` handling (`cutTo(cutIdx, false)` / `clear()`).

2. **Bogus Alterac Valley (`map = 30`) TravelNode Wormholes (`TravelNode.cpp`) — CRITICAL**
   - **Root Cause:** `TravelNodeMap::generateTaxiPaths()` linked DBC `TaxiNodes` `59` (Dun Baldar AV) and `60` (Frostwolf Keep AV) to AV Wing Commanders (`TN#1727` Slidore, `TN#1723` Guse), creating 4 cross-map `type = 4` links (`312`, `313`, `314`, `383`). Paired with one-way AV exit AreaTriggers (`AT 2606`/`2608`), paths `383` (`13.7s`) and `314` (`105.9s`) acted as A* shortcuts for 517 Horde and 228 Alliance Map-0 nodes, bypassing Phase 8 `endAreaLevel > botLevel + 5` because Map 30 had `endAreaLevel = 0`.
   - **Fix (`07fa6086`):** Blocked cross-map and `Instanceable()` flight paths (including per-waypoint `n->mapid != startTaxiNode->map_id`) across `generateTaxiPaths`, `loadNodeStore`, `getCost`, and `getCostSnapshot` (using read-only `sMapStore.LookupEntry`, 100% `SenseThreads`/`BotAsyncTaskPool`-safe).

3. **Neutral FM Cross-Faction Flights, `RpgTaxiTrigger` Desync & `TaxiAction` Indexing Bugs (`RpgSubActions.cpp`, `RpgTriggers.cpp`, `TaxiAction.cpp`) — HIGH**
   - **Root Cause:** `RpgTaxiTrigger`/`RpgTaxiAction`/`TaxiAction` lacked same-map, `!Instanceable()`, and `nodeTo->MountCreatureID[teamIdx] != 0` filters (allowing Horde/Alliance bots at Ratchet `80` and Marshal's Refuge `79` to take 7 opposite-faction routes when `isTaxiCheater` is true); `RpgTaxiTrigger` omitted `isTaxiCheater()` on source node and affordability checks; `TaxiAction` checked `TaxiMaskSize` against path ID `i` instead of destination node ID and indexed `nodes[selected - 1]` without bounds checking.
   - **Fix (`07fa6086`):** Synchronized all destination, map, `MountCreatureID[teamIdx]`, `TaxiMaskSize`, `isTaxiCheater()`, and non-cheat affordability checks across `RpgTaxiTrigger`, `RpgTaxiAction`, and `TaxiAction`, added `selected` bounds validation, and kept `IsSafeTaxiDestination` strictly `SenseThreads`-safe (zero `loadVMap()`).

4. **Cross-Bot Emote Mid-Air Eject (`EmoteAction.cpp`) — MEDIUM**
   - **Root Cause:** `EmoteActionBase::GetTarget()` and `SetFacingTo` did not filter `!IsTaxiFlying() && IsStopped()`, so an emoting bot could trigger a facing spline on a passing flying bot and eject it mid-air.
   - **Fix (`07fa6086`):** Guarded `GetTarget()`, `Emote()` (both `bot` and `player`), and `ReceiveEmote()` with `!IsTaxiFlying() && IsStopped()`.

5. **Swapped Feralas World-Buff TaxiNode IDs & Multi-Hop Ratchet Routing (`WorldBuffTravelStrategy.h`, `WorldBuffTravelActions.cpp`) — MEDIUM**
   - **Root Cause:** `WorldBuffTravelStrategy.h` had swapped IDs (`TAXI_NODE_THALANAAR = 42` [Camp Mojache], `FEATHERMOON = 31` [Thalanaar], `CAMP_MOJACHE = 44` [Valormok]), and Ratchet (`80`) has no direct `TaxiPath.dbc` edge to `31` or `42`.
   - **Fix (`07fa6086`):** Corrected IDs against `TaxiNodes.dbc` (`THALANAAR = 31`, `FEATHERMOON = 41`, `CAMP_MOJACHE = 42`) and added `BuildTaxiNodeRoute` BFS over `sTaxiPathSetBySource` enforcing same-map, `!Instanceable()`, and `MountCreatureID[mountIdx] != 0` per hop.

6. **`TrainerAction::Learn` Gold Deduction Ordering (`TrainerAction.cpp`) — MINOR**
   - **Root Cause:** Deducted `cost` via `ModifyMoney` before validating `tSpell` and `LookupSpellInfo(tSpell->spell)`.
   - **Fix (`07fa6086`):** Moved `if (!tSpell) return;` and `if (!proto) return;` above the budget check and `ModifyMoney`.

---

## 2. All-Faction 61-FM Audit Baseline & Offline DB Cleanup

All **61 overworld Flight Masters** (30 Alliance, 29 Horde, 2 Neutral) matched TravelNodes at `0.00y`, had valid gossip `option_id = 4` and `<= 7.05y` DBC offset, and all 266 overworld `TaxiPath.dbc` routes had `>= 2` same-map waypoints and valid own-faction mounts. One Alliance FM (`Cedrik Prose`, Refuge Pointe, `guid = 11263`, `id = 2835`) had `MovementType = 1, spawndist = 7` (risking wandering `> 5y` from its fixed TravelNode).

Offline transactional cleanup applied to local PROD databases (human accounts `< 10` untouched; rollback SQL archived):
- `classicmangos.ai_playerbot_travelnode_link`: deleted exact **4** AV map-30 links (`312`, `313`, `314`, `383`, pairs `478<->1727` and `1103<->1723`; `6,146 -> 6,142`).
- `classicmangos.ai_playerbot_travelnode_path`: deleted exact **87** waypoint rows for those 4 pairs (`414,557 -> 414,470`).
- `classicmangos.creature`: anchored `Cedrik Prose` (`guid = 11263, id = 2835`) to `MovementType = 0, spawndist = 0`.
- `classiccharacters.characters`: cleared `taxi_path = '26#314'` and relocated **3** stranded Alliance bots (`5124 Lamine`, `6096 Bethea`, `6218 Oswald`, `account >= 10`) safely to Ironforge FM (`map = 0, zone = 1537, -4821.13, -1152.40, 502.30`).

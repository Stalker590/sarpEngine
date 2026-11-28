# SARP ENGINE — Core Domain & Game Design Specification (`CONTEXT_OF_PROJECT.md`)

## 1. Purpose & Multi-Game Vision

**`sarpEngine`** is the game-agnostic C++20 and PostgreSQL 16 domain engine that powers the **San Andreas RP** universe across multiple game engines:
- **`sa_main` (`open.mp` v1.6.7+ / GTA San Andreas):** Text-first, command-first hardcore roleplay adapter in `~/IT/Projects/samp/Server`.
- **`gtav_main` (`FiveM / RAGE:MP / alt:V` / GTA V):** Modern HD realm sharing global `accounts` and RBAC `admin_roles`, while running its own isolated `realm_id` economy.
- **`gtavi_main` (Future GTA VI Realm):** Ready for next-generation adapters with zero schema or core business-logic rewrites.

## 2. Core Domain Pillars

1. **Integer Physics & Universal Polymorphic `Storage`:**
   - Every asset (114 items in `item_definitions`) is tracked in **grams (`g`)** and **milliliters (`mL`)** inside a unified `storages` table (`PLAYER_LAYER1`, `PLAYER_LAYER2`, `VEHICLE_GLOVEBOX`, `VEHICLE_TRUNK`, `PROPERTY_STASH`, `ORG_VAULT`, `ENTERPRISE_WAREHOUSE`, `NESTED_BAG`, `WORLD_DROP`, `CORPSE_LOOT`) with `MAX_NESTING_DEPTH = 2`.
   - **Layer 1** drops 100% into `CORPSE_LOOT` (`TTL = 20 min`) on Player Kill (`PK`). **Layer 2** preserves passports, bank cards, phones, keys, and equipped outfits (`GEAR_CLOTHING_OUTFIT`).

2. **25 Starting Roles & 41-Skill Matrix (`0..1000`):**
   - Characters spawn at `Level 1` ($\text{Age} = 17 + \text{Level} = 18$) choosing 1 of **25 archetypes** (`ROLE_GUTTER_RAT` through `ROLE_TRUST_FUND_KID`), each with distinct `CITIZEN` / `IMMIGRANT` status, starting cash/bank/debt, wanted level, carry weight bonus, skill caps, perk bitmask, and starting gear.
   - Maximum carry weight: $W_{\text{max}} = 25000 + (\text{MUSCLE} \times 35) + \Delta_{\text{role}}$.

3. **Decoupled Caliber Ammunition, Tactical Weapon Mods & Zonal Trauma (Phase 14):**
   - 10 physical caliber types (`AMMO_9X19_PARABELLUM` through `AMMO_NAPALM_FUEL_CAN`), `WEAPON_AK74`, `TOOL_WEAPON_OIL`, 6 detachable modifications (`MOD_SUPPRESSOR`, `MOD_OPTICAL_SCOPE_4X`, `MOD_TACTICAL_STOCK`, `MOD_VERTICAL_FOREGRIP`, `MOD_EXTENDED_MAG_45`, `MOD_TACTICAL_SLING`), 3 graded armor classes (`Class II`, `Class IIIA`, `Class IV`), and `GEAR_BALLISTIC_HELMET`.
   - Mass-scaled explosives compute lethal blast and shrapnel radii from explosive charge mass in grams ($400\text{ g} \rightarrow 9\text{ m} / 35\text{ m}$; $2\text{ kg}..50\text{ kg}+ \rightarrow$ up to $150\text{ m} / 300\text{ m}$).

4. **Zero-Faucet Economy, Dynamic Work-Node Yields, Ports (`90/5/5`) & Player Enterprises (Phase 15):**
   - **6-Factor Circumstance Yield (`CalculateDynamicNodeYield`):** Computes harvest output from base roll (`6..14`), character skill (`0..+40%`), tool durability (`+15%` / `-25%`, `-1.5%` wear per harvest), survival vitals (`+10%` / `-20%`), encumbrance (`-25%`), role/environment perks, and Rich Vein / Poor Seam crit rolls (`1.5x` / `0.7x`), capped by remaining `PLAYER_LAYER1` capacity.
   - **Player Enterprise Constructor (`/foundbiz`, `/editbiz`, `/raidbiz`):** Supports legal state-registered enterprises (`is_registered = true`, `$10,000 USD` fee to `ORG_GOVERNMENT`) and clandestine underground labs/plantations (`is_registered = false`, `$2,500 USD` + physical materials, subject to Law Enforcement `/raidbiz` seizures).
   - **Global Trade Ports:** Dynamic supply-and-demand quotes with a `12%` spread and automatic **`90 / 5 / 5`** export revenue split (`90%` enterprise reserve, `5%` trucker payout, `5%` State Government tariff).

5. **Banking, Money Laundering, 21 Permanent Factions, 100-Level Wanted & Telecom:**
   - Multi-currency cash bundles (`USD`, `EUR`, `CNY`), dirty cash laundering (`15–25%` tax + `3x` daily turnover FBI financial anomaly alert).
   - 21 permanent factions (`ORG_GOVERNMENT`, `ORG_LSPD`, `ORG_SFPD`, `ORG_LVPD`, `ORG_SASD`, `ORG_LSA`, `ORG_SFA`, `ORG_LVA`, `ORG_FBI`, `ORG_CIA`, `ORG_ICE`, `ORG_EMS`, `ORG_PMC`, `ORG_PORT`, `ORG_SAN_NEWS`, and 6 crime syndicates) with physical `ORG_VAULT` safes and Zero-Faucet `/armory` requisition.
   - 100-level wanted scale (`KPZ`, `STATE_PRISON`, `FEDERAL_SUPERMAX`) and non-AFK `Warrant Decay` (`3600s = -1`).

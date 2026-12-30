# SARP ENGINE — Master Engineering Roadmap (`ROADMAP.md`)

**Plan Version:** 1.2.0  
**Target Architecture:** Game-Agnostic Distributed C++20 + Drogon + PostgreSQL 16 + Nginx + Docker Core  

---

## Phase 1: Repository Initialization, Docker Infrastructure & PostgreSQL 16 Schema
- [x] **1.1. Standalone Git Repository & Multi-Stage Docker Stack (`Dockerfile`, `docker-compose.yml`, `nginx/nginx.conf`)**
  - Initialize standalone Git repository at `~/IT/Projects/sarpEngine` (`git init -b main`).
  - Configure `sarp-postgres` (`postgres:16-alpine`), `sarp-engine` (C++20 Drogon), and `sarp-nginx` (`nginx:1.27-alpine`) on shared bridge network `sarp_core_net`.
- [x] **1.2. Game-Agnostic PostgreSQL 16 Schema (`sql/001_init_postgres.sql`)**
  - Replace all GTA numeric IDs with string `code_name` identifiers and `meta JSONB` (GIN-indexed).
  - Add `realm_id VARCHAR(24) NOT NULL` isolation across all world-bound tables and range-partition `audit_logs` by `created_at`.
- [x] **1.3. Complete World Seed Data (`sql/002_seed_world.sql`)**
  - Seed `Root Administrator` role (`level = 100`, `is_root = TRUE`), all 114 item definitions, all 92 crafting recipes, 21 permanent factions, 105 ranks, 16 enterprises, 9 work nodes, and 69 port market quotes.

## Phase 2: Core C++20 Services & Row-Level Locked Persistence
- [x] **2.1. Core Security, Config, Argon2id/PBKDF2, JWT & `libpq` Pool (`src/core/`)**
  - Implement thread-safe `PgConnectionPool`, RAII `PgTransaction`, `WriteAuditLog`, `X-Bridge-Secret` & JWT HS256 authentication, and `SSN`/`VIN`/`IBAN`/`Serial` generators.
- [x] **2.2. Auth & Dynamic RBAC Admin Service (`src/services/auth_rbac_service.cpp`)**
  - Implement registration, login, IP/HWID ban enforcement, dynamic RBAC roles/permissions (`is_root` bypass & privilege escalation protection), punishments, and audit queries.
- [x] **2.3. Universal Polymorphic `Storage` Engine (`src/services/storage_service.cpp`)**
  - Implement recursive weight (`g`) and volume (`mL`) calculation (`MAX_NESTING_DEPTH = 2`), deadlock-free `SELECT ... FOR UPDATE` atomic transfers, `CORPSE_LOOT`, `WORLD_DROP`, `NESTED_BAG`, and wardrobe outfit toggling.
- [x] **2.4. Characters, 25 Starting Roles, 41 Skills, Trauma & Weapons (`src/services/character_service.cpp`)**
  - Implement atomic character creation (`Age = 17 + Level`), 25 role templates, 41 skills, survival & non-AFK `Warrant Decay` ticks, caliber ballistics against Class II/IIIA/IV armor & Ballistic Helmet, mass-scaled explosives, PK/CK, and firearm modification sub-menu actions.
- [x] **2.5. Zero-Faucet Economy, Dynamic Node Yields, Crafting, Ports & Enterprises (`src/services/economy_service.cpp`)**
  - Implement 6-factor `CalculateDynamicNodeYield`, `reserve_usd`-backed worker payouts, 92 crafting recipes, port quotes (`90/5/5` split), logistics contracts, `/foundbiz`, `/editbiz`, and `/raidbiz`.
- [x] **2.6. Banking, Laundering, 21+ Organizations, Justice, Properties, Vehicles & Telecom (`src/services/world_service.cpp`)**
  - Implement ATM operations, dirty-cash laundering + FBI anomaly alerts, `/orgsetpoint`, Zero-Faucet `/armory`, `/vaultbreak`, 100-level wanted & penal labor, property constructor, vehicles/keys/fuel/chop shops, SIMs/Burner phones/wiretaps, and forensics.

## Phase 3: Drogon REST/JSON Controllers & Multi-Game Bridge Contract
- [x] **3.1. Unified REST API Controllers (`src/controllers/api_controllers.cpp`)**
  - Expose all `/api/v1/...` endpoints with `X-Bridge-Secret`, `Authorization: Bearer <JWT>`, and `X-Realm-Id` isolation, compiling cleanly with `0 errors, 0 warnings`.
- [x] **3.2. Unbuffered Container Telemetry & Full Live Pawn Persistence Wiring (`src/main.cpp`, `include/drogon/drogon.h`, `src/core/db_pool.cpp`, `src/controllers/api_controllers.cpp`)**
  - Configure unbuffered `stdout`/`stderr` (`_IONBF` / `std::unitbuf`) for live startup diagnostics, PostgreSQL pool health, and HTTP access/error telemetry in `docker logs sarp-engine`.
  - Extend `/api/v1/*` persistence endpoints (`auth`, `admin`, `characters`, `storages`, `economy`, `ports`, `logistics`, `banking`, `organizations`, `justice`, `properties`, `vehicles`, `telecom`, `forensics`) for 100% live PostgreSQL-backed `open.mp` (`sa_main`) bridge execution.

## Phase 17: Cross-Realm Gameplay & World Fixes (`sa_main` Contract Sync)
- [x] **17.2. Core Gameplay & World Fixes — Arrest-to-KPZ & Judicial Sentencing, Inventory Clothing Outfit Issuance, and SF Port Terminal Relocation (`sql/001_init_postgres.sql`, `sql/011_fixes_kpz_sfport.sql`, `docker-compose.yml`, `src/services/world_service.cpp`, `src/services/character_service.cpp`, `src/services/economy_service.cpp`, `src/controllers/api_controllers.cpp`)**
  - Extend `characters` with `kpz_seconds_left`, `kpz_facility_id`, and `court_pending`, and add two-stage arrest-to-KPZ (`POST /api/v1/justice/kpz-arrest`, `ARREST_KPZ`) and judicial sentencing (`POST /api/v1/justice/sentence`, `COURT_SENTENCE`) into `STATE_PRISON` (`15..240` min) or `FEDERAL_SUPERMAX` (`60..480` min).
  - Add RBAC-protected inventory outfit grant endpoint (`POST /api/v1/admin/give-outfit-item`) issuing game-agnostic `GEAR_CLOTHING_OUTFIT` (`item_def_id = 91`, `3000 g` / `3000 mL`, `equipped = false`) under deterministic `FOR UPDATE` row locks without mutating `characters.outfit_code`, auditing `ADMIN_GIVE_OUTFIT_ITEM`.
  - Extend `port_market_quotes` with terminal anchor coordinates (`anchor_x`, `anchor_y`, `anchor_z`, `interior_code`, `dimension_id`) and relocate `sa_main` `port_id = 2` (San Fierro Port) from Easter Basin carrier fairway onto the solid dockside terminal apron (`-1704.5, 136.0, 3.55`, `EXT_WORLD`, `dimension_id = 0`).
- [x] **17.3. Remaining Gameplay, World & UX Fixes (Stages 2 & 3) — Standalone Garage Anchors, Full Interior Catalog, Owner ID `0` Assignment, and Localized Role Labels (`sql/001_init_postgres.sql`, `sql/012_fixes_stage2_3.sql`, `docker-compose.yml`, `src/domain/models.hpp`, `src/domain/role_registry.cpp`, `src/services/world_service.cpp`, `src/services/character_service.cpp`, `src/controllers/api_controllers.cpp`)**
  - Extend `properties` with standalone garage anchor columns (`garage_enabled`, `garage_x`, `garage_y`, `garage_z`, `garage_angle`, `garage_interior_code`, `garage_dimension_id`, `garage_capacity`, `garage_is_locked`, `garage_exit_x`, `garage_exit_y`, `garage_exit_z`) and expose `POST /api/v1/properties/garage` with `FOR UPDATE` locking and vehicle unbinding on delete.
  - Expand `GetInteriorPresets()` to the full categorized GTA SA / open.mp interior catalog (`RESIDENTIAL`, `COMMERCIAL`, `INDUSTRIAL`, `GARAGE`, `GOVERNMENT`, `SPECIAL`) and expose `GET /api/v1/properties/interiors`.
  - Add `PATCH /api/v1/properties/owner` accepting runtime player ID `0` (`owner_player_id >= 0`, reserving `-1` strictly as unowned sentinel) and auditing `PROP_SET_OWNER` / `PROP_OWNER_DENIED`.
  - Create `role_display_localization` and localize character role display names in `GET /api/v1/roles/templates` and character responses while preserving canonical English `code_name` values.

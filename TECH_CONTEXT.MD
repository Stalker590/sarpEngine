# SARP ENGINE — Technical Architecture & System Specification (`TECH_CONTEXT.MD`)

**Document Version:** 1.2.0  
**Core Stack:** C++20 (`g++` / `clang++`, `-Wall -Wextra -Werror`) + Drogon HTTP Framework + PostgreSQL 16 (`libpq`) + Nginx 1.27 + Docker Compose  
**Network Bridge:** External Docker Bridge Network `sarp_core_net` (`http://sarp-nginx:80/api/v1`)  
**Supported Game Realms:** `sa_main` (`open.mp` GTA SA), `gtav_main` (`FiveM / RAGE:MP / alt:V`), `gtavi_main` (Future GTA 6 Adapter)  
**Authentication:** `X-Bridge-Secret` (Game Server Adapters) + `Authorization: Bearer <JWT HS256>` (Web / Mobile Clients) + `X-Realm-Id`

---

## 1. Distributed System Topology (`sarpEngine` vs Thin Game Server Nodes)

```text
                       ┌───────────────────────────────────────────────┐
                       │          Docker Network: sarp_core_net        │
                       │                                               │
┌──────────────────┐   │   ┌──────────────────┐    ┌────────────────┐  │   ┌────────────────────┐
│  open.mp Server  │───┼──►│   sarp-nginx     │───►│  sarp-engine   │──┼──►│   sarp-postgres    │
│ (realm: sa_main) │   │   │  (:80 / :8088)   │    │ (C++20 Drogon) │  │   │  (PostgreSQL 16)   │
│ CP1251 <-> UTF-8 │   │   └──────────────────┘    └────────────────┘  │   │  FOR UPDATE / GIN  │
└──────────────────┘   │            ▲                                  │   └────────────────────┘
                       │            │                                  │
┌──────────────────┐   │            │                                  │
│ GTA V / VI Node  │───┼────────────┘                                  │
│(realm: gtav_main)│   │                                               │
└──────────────────┘   └───────────────────────────────────────────────┘
```

### 1.1. Container Naming and Network Contract
- **`sarp-postgres` (`postgres:16-alpine`):** Persistent volume `sarp_pg_data`, auto-initializes `sql/001_init_postgres.sql` and `sql/002_seed_world.sql`.
- **`sarp-engine` (`sarp-engine/core:1.2.0`):** Multi-Stage C++20 + Drogon binary listening on `0.0.0.0:8080` with a 16-connection thread-safe `libpq` pool.
- **`sarp-nginx` (`nginx:1.27-alpine`):** Reverse proxy and rate-limiting gateway exposing `http://sarp-nginx:80/api/v1` internally on `sarp_core_net` and `${NGINX_PORT:-8088}:80` on the host.

### 1.2. Repository Directory Structure (`~/IT/Projects/sarpEngine`)

```text
sarpEngine/
├── CMakeLists.txt              # C++20 CMake build (-Wall -Wextra -Werror, libpq, jsoncpp, OpenSSL, Argon2)
├── Dockerfile                  # Multi-Stage builder -> slim Debian Bookworm runtime (user: sarp)
├── docker-compose.yml          # sarp-postgres, sarp-engine, sarp-nginx on sarp_core_net
├── config.json                 # Listeners, thread count, PostgreSQL pool, custom realm config
├── .env.example                # Environment template for PostgreSQL, JWT, Bridge Secret & Argon2id
├── nginx/
│   └── nginx.conf              # Upstream keepalive pool & rate-limit zones
├── sql/
│   ├── 001_init_postgres.sql   # Full 26-table PostgreSQL 16 schema + range-partitioned audit_logs
│   └── 002_seed_world.sql      # 114 items, 92 craft recipes, Root RBAC role, 21 permanent factions
├── include/
│   └── drogon/drogon.h         # Drogon framework header & standalone POSIX/HTTP runtime fallback
└── src/
    ├── main.cpp                # Application bootstrap, signal handling & Drogon listener startup
    ├── core/
    │   ├── config.hpp / .cpp   # Argon2id/PBKDF2 hashing, JWT HS256, SSN/VIN/IBAN/Serial generators
    │   └── db_pool.hpp / .cpp  # Thread-safe libpq connection pool, PgTransaction & WriteAuditLog
    ├── domain/
    │   ├── models.hpp          # Game-agnostic structs, perk/charter/mod bitmasks, interior presets
    │   └── role_registry.hpp/.cpp # All 25 starting roles & 41-skill matrix definitions
    ├── services/
    │   ├── auth_rbac_service.hpp / .cpp  # Accounts, sessions, IP/HWID bans, dynamic RBAC & punishments
    │   ├── storage_service.hpp / .cpp    # Polymorphic storages, FOR UPDATE locks, recursive weight/volume
    │   ├── character_service.hpp / .cpp  # Atomic char creation, 41 skills, trauma ballistics, weapons
    │   ├── economy_service.hpp / .cpp    # Dynamic node yield, 92 recipes, ports (90/5/5), /foundbiz, /editbiz, /raidbiz
    │   └── world_service.hpp / .cpp      # Banking, laundering, 21+ orgs, /armory, 100-level wanted, properties, vehicles, telecom
    └── controllers/
        └── api_controllers.hpp / .cpp    # REST/JSON endpoints (/api/v1/...)
```

---

## 2. Game-Agnostic PostgreSQL 16 Schema Adaptations

1. **String `code_name` Identifiers Instead of GTA Numeric IDs:**
   * `item_definitions`: `weapon_code VARCHAR(48)` (e.g., `WEAPON_M4`, `WEAPON_AK74`) and `caliber_code VARCHAR(48)` (`AMMO_556X45_NATO`) replace `gta_weapon_id`.
   * `characters`: `outfit_code VARCHAR(48)` (`OUTFIT_VETERAN`, `OUTFIT_UNDERWEAR_MALE`), `fighting_style_code VARCHAR(32)` (`STYLE_BOXING`), `interior_code VARCHAR(48)`, and `dimension_id INTEGER` replace `skin_id`, numeric `fighting_style`, and SA `interior`.
   * `properties`: `interior_preset_code VARCHAR(48)` (`INT_LSPD_HQ`, `INT_MADD_DOGG_MANSION`) and `dimension_id = 10000 + property_id`.
   * `vehicles`: `model_code VARCHAR(48)` (`VEH_SULTAN`, `VEH_ROADTRAIN`) replaces GTA SA `model_id`.
2. **`JSONB` Item Metadata (`storage_items.meta` with GIN Index):**
   * Replaces legacy `meta_int1`, `meta_int2`, `meta_str` columns with structured JSONB:
     ```json
     {
       "serial": 100001,
       "mod_flags": 33,
       "jammed": false,
       "currency": "USD",
       "is_dirty": false,
       "outfit_code": "OUTFIT_VETERAN",
       "equipped": true,
       "vehicle_id": 42,
       "phone_number": "555-0199",
       "ssn": "123-45-6789"
     }
     ```
3. **Deterministic Row-Level Locking (`FOR UPDATE`):**
   * `StorageService::TransferItem` locks source and destination storages in ascending ID order:
     ```sql
     BEGIN;
     SELECT id, storage_type, owner_id, max_weight_g, max_volume_ml, is_locked
       FROM storages
      WHERE id IN ($1, $2) AND realm_id = $3
      ORDER BY id ASC
        FOR UPDATE;
     -- Validate capacity, can_layer2, MAX_NESTING_DEPTH = 2, and mutate storage_items
     COMMIT;
     ```
4. **Range-Partitioned `audit_logs`:**
   * Partitioned by `RANGE (created_at)` (`audit_logs_2025`, `audit_logs_2026`, `audit_logs_2027`, `audit_logs_default`) with composite indexes on `(realm_id, actor_char_id)`, `(admin_account_id)`, and `(created_at)`.

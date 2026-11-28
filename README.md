# sarpEngine — Multi-Game Distributed Roleplay Core (C++20 / Drogon / PostgreSQL 16)

**`sarpEngine`** is the standalone, 100% game-agnostic backend core for the **San Andreas RP** ecosystem. Built with **C++20**, **Drogon**, **PostgreSQL 16**, **Nginx**, and **Docker Compose**, it decouples all domain persistence, integer weight/volume physics, Zero-Faucet economics, and RBAC administration from specific game engines — ready to serve **`open.mp` (GTA San Andreas)**, **`FiveM / RAGE:MP / alt:V` (GTA V)**, and future **GTA VI** bridge nodes simultaneously.

---

## Key Architectural Highlights

1. **100% Game-Agnostic Domain Model:**
   - Replaces GTA-specific numeric IDs (`gta_weapon_id`, `skin_id`, numeric interior IDs, vehicle model IDs) with canonical string `code_name` identifiers (`WEAPON_M4`, `OUTFIT_VETERAN`, `INT_LSPD_HQ`, `VEH_SULTAN`) and GIN-indexed `meta JSONB`.
2. **Multi-World Isolation (`realm_id`):**
   - `accounts` and dynamic RBAC `admin_roles` are global across all games, while world-bound entities (`characters`, `storages`, `organizations`, `enterprises`, `properties`, `vehicles`, `port_market_quotes`) are isolated per `realm_id` (`sa_main`, `gtav_main`, `gtavi_main`).
3. **PostgreSQL 16 Row-Level Locking (`FOR UPDATE`):**
   - Replaces in-memory server mutexes with deterministic PostgreSQL ACID row locks (`SELECT ... FROM storages WHERE id IN ($1, $2) ORDER BY id ASC FOR UPDATE`) to guarantee zero item duplication across distributed nodes.
4. **Complete Feature Scope:**
   - **114 Items & 92 Zero-Faucet Recipes**, **25 Starting Roles & 41 Skills (`0..1000`)**, **21 Permanent Factions + Custom Orgs**, **6-Factor Dynamic Work-Node Yield Physics**, **Player Enterprise Constructor (`/foundbiz`, `/editbiz`, `/raidbiz`)**, **Caliber Ballistics & Multi-Class Armor**, **100-Level Wanted & Non-AFK Warrant Decay**, and **Range-Partitioned `audit_logs`**.

---

## Quick Start

### 1. Build & Launch with Docker Compose (Recommended)
```bash
cp .env.example .env
docker compose config --quiet
docker compose up -d --build
```
This launches `sarp-postgres` (`postgres:16-alpine`), `sarp-engine` (C++20 Drogon on port `8080`), and `sarp-nginx` (port `80` inside `sarp_core_net`, port `8088` on host). Game server nodes on `sarp_core_net` connect to `SARP_ENGINE_URL=http://sarp-nginx:80/api/v1`.

### 2. Local C++20 CMake Build
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
./build/sarp_engine --self-check
```

---

## Documentation
- [`AGENTS.md`](file:///home/oleksandr/IT/Projects/sarpEngine/AGENTS.md) — AI Agent Engineering Playbook & Invariants
- [`TECH_CONTEXT.MD`](file:///home/oleksandr/IT/Projects/sarpEngine/TECH_CONTEXT.MD) — Technical Architecture, PostgreSQL 16 Schema & API Contract
- [`CONTEXT_OF_PROJECT.md`](file:///home/oleksandr/IT/Projects/sarpEngine/CONTEXT_OF_PROJECT.md) — Core Domain & Game Design Specification
- [`ROADMAP.md`](file:///home/oleksandr/IT/Projects/sarpEngine/ROADMAP.md) — Engineering Roadmap

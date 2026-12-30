-- =============================================================================
--  sarpEngine — Phase 17.2 Core Gameplay & World Fixes (PostgreSQL 16+)
--  File:        sql/011_fixes_kpz_sfport.sql
--  Encoding:    UTF-8
--  Description: 1. Idempotently extend `characters` with two-stage KPZ booking
--                  and judicial sentencing state (`kpz_seconds_left`,
--                  `kpz_facility_id`, `court_pending`).
--               2. Idempotently extend `port_market_quotes` with terminal
--                  anchor coordinates (`anchor_x`, `anchor_y`, `anchor_z`,
--                  `interior_code`, `dimension_id`) and relocate `sa_main`
--                  `port_id = 2` (San Fierro Port) from Easter Basin carrier
--                  water onto the solid dockside terminal apron
--                  (-1704.5, 136.0, 3.55, 'EXT_WORLD', 0).
-- =============================================================================

BEGIN;

SET client_encoding = 'UTF8';

-- -----------------------------------------------------------------------------
--  1. TWO-STAGE KPZ DETENTION & COURT SENTENCING COLUMNS ON `characters`
-- -----------------------------------------------------------------------------
ALTER TABLE characters
    ADD COLUMN IF NOT EXISTS kpz_seconds_left INTEGER NOT NULL DEFAULT 0 CHECK (kpz_seconds_left >= 0);

ALTER TABLE characters
    ADD COLUMN IF NOT EXISTS kpz_facility_id SMALLINT NOT NULL DEFAULT 0 CHECK (kpz_facility_id >= 0);

ALTER TABLE characters
    ADD COLUMN IF NOT EXISTS court_pending BOOLEAN NOT NULL DEFAULT FALSE;

UPDATE characters
SET kpz_seconds_left = jail_seconds_left,
    court_pending = TRUE
WHERE jail_type = 'KPZ'
  AND jail_seconds_left > 0
  AND kpz_seconds_left = 0;

-- -----------------------------------------------------------------------------
--  2. PORT TERMINAL ANCHOR METADATA & SAN FIERRO DOCKSIDE RELOCATION
-- -----------------------------------------------------------------------------
ALTER TABLE port_market_quotes
    ADD COLUMN IF NOT EXISTS anchor_x DOUBLE PRECISION NOT NULL DEFAULT 0.0;

ALTER TABLE port_market_quotes
    ADD COLUMN IF NOT EXISTS anchor_y DOUBLE PRECISION NOT NULL DEFAULT 0.0;

ALTER TABLE port_market_quotes
    ADD COLUMN IF NOT EXISTS anchor_z DOUBLE PRECISION NOT NULL DEFAULT 0.0;

ALTER TABLE port_market_quotes
    ADD COLUMN IF NOT EXISTS interior_code VARCHAR(48) NOT NULL DEFAULT 'EXT_WORLD';

ALTER TABLE port_market_quotes
    ADD COLUMN IF NOT EXISTS dimension_id INTEGER NOT NULL DEFAULT 0;

-- Port 1: Los Santos (Ocean Docks)
UPDATE port_market_quotes
SET anchor_x = 2746.1,
    anchor_y = -2437.2,
    anchor_z = 13.6,
    interior_code = 'EXT_WORLD',
    dimension_id = 0,
    updated_at = NOW()
WHERE realm_id = 'sa_main'
  AND port_id = 1;

-- Port 2: San Fierro Port (Relocated from Easter Basin carrier fairway to solid dockside terminal apron)
UPDATE port_market_quotes
SET anchor_x = -1704.5,
    anchor_y = 136.0,
    anchor_z = 3.55,
    interior_code = 'EXT_WORLD',
    dimension_id = 0,
    updated_at = NOW()
WHERE realm_id = 'sa_main'
  AND port_id = 2;

-- Port 3: Las Venturas Rail/Cargo Hub
UPDATE port_market_quotes
SET anchor_x = 2115.2,
    anchor_y = 920.1,
    anchor_z = 10.8,
    interior_code = 'EXT_WORLD',
    dimension_id = 0,
    updated_at = NOW()
WHERE realm_id = 'sa_main'
  AND port_id = 3;

COMMIT;

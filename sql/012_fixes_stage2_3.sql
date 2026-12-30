-- =============================================================================
--  sarpEngine — Phase 17.3 Remaining Gameplay, World & UX Fixes (PostgreSQL 16+)
--  File:        sql/012_fixes_stage2_3.sql
--  Encoding:    UTF-8
--  Description: 1. Idempotently extend `properties` with standalone garage
--                  anchor, interior preset, virtual world, lock, and exit fields.
--               2. Create & populate `role_display_localization` preserving
--                  canonical English `code_name` while localizing display labels.
-- =============================================================================

BEGIN;

SET client_encoding = 'UTF8';

-- -----------------------------------------------------------------------------
--  1. STANDALONE GARAGE ANCHOR COLUMNS ON `properties`
-- -----------------------------------------------------------------------------
ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_enabled BOOLEAN NOT NULL DEFAULT FALSE;

ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_x DOUBLE PRECISION NOT NULL DEFAULT 0.0;

ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_y DOUBLE PRECISION NOT NULL DEFAULT 0.0;

ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_z DOUBLE PRECISION NOT NULL DEFAULT 0.0;

ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_angle DOUBLE PRECISION NOT NULL DEFAULT 0.0;

ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_interior_code VARCHAR(48) NOT NULL DEFAULT 'INT_GARAGE_SMALL';

ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_dimension_id INTEGER NOT NULL DEFAULT 0;

ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_capacity SMALLINT NOT NULL DEFAULT 2 CHECK (garage_capacity >= 0);

ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_is_locked BOOLEAN NOT NULL DEFAULT TRUE;

ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_exit_x DOUBLE PRECISION NOT NULL DEFAULT 0.0;

ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_exit_y DOUBLE PRECISION NOT NULL DEFAULT 0.0;

ALTER TABLE properties
    ADD COLUMN IF NOT EXISTS garage_exit_z DOUBLE PRECISION NOT NULL DEFAULT 0.0;

-- Backfill existing properties that already have non-zero garage coordinates
UPDATE properties
SET garage_angle = garage_a,
    garage_enabled = TRUE,
    garage_dimension_id = CASE WHEN garage_dimension_id = 0 THEN 20000 + id ELSE garage_dimension_id END,
    garage_exit_x = CASE WHEN garage_exit_x = 0.0 THEN garage_x ELSE garage_exit_x END,
    garage_exit_y = CASE WHEN garage_exit_y = 0.0 THEN garage_y ELSE garage_exit_y END,
    garage_exit_z = CASE WHEN garage_exit_z = 0.0 THEN garage_z ELSE garage_exit_z END
WHERE garage_enabled = FALSE
  AND (garage_x <> 0.0 OR garage_y <> 0.0);

-- -----------------------------------------------------------------------------
--  2. CHARACTER ROLE DISPLAY LOCALIZATION (CANONICAL `code_name` PRESERVED)
-- -----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS role_display_localization (
    role_id         INTEGER PRIMARY KEY,
    code_name       VARCHAR(48) NOT NULL UNIQUE,
    locale          VARCHAR(12) NOT NULL DEFAULT 'uk',
    display_name    VARCHAR(96) NOT NULL,
    subtitle        VARCHAR(96) NOT NULL DEFAULT '',
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

INSERT INTO role_display_localization (role_id, code_name, locale, display_name, subtitle) VALUES
    (1,  'ROLE_GUTTER_RAT',        'uk', 'Бомж',                     'Мешканець провулків'),
    (2,  'ROLE_TWEAKER',           'uk', 'Вуличний залежний',        'Нічний бродяга'),
    (3,  'ROLE_STREETWALKER',      'uk', 'Проститутка',              'Вулична спокусниця'),
    (4,  'ROLE_UNHINGED_PSYCHO',   'uk', 'Психопат',                 'Небезпечний одинак'),
    (5,  'ROLE_AVERAGE_JOE',       'uk', 'Звичайний громадянин',     'Законослухняний житель'),
    (6,  'ROLE_VETERAN',           'uk', 'Ветеран бойових дій',      'Загартований солдат'),
    (7,  'ROLE_DESERT_RADICAL',    'uk', 'Бойовик Аль Каїди',        'Підривник-радикал'),
    (8,  'ROLE_GREASE_MONKEY',     'uk', 'Автомеханік',              'Майстер СТО'),
    (9,  'ROLE_HOODLUM',           'uk', 'Вуличний хуліган',         'Зламник і грабіжник'),
    (10, 'ROLE_OLIGARCH_EXILE',    'uk', 'Олігарх у вигнанні',       'Закордонний інвестор'),
    (11, 'ROLE_BURNED_DETECTIVE',  'uk', 'Минулий детектив',         'Колишній слідчий'),
    (12, 'ROLE_DISBARRED_SURGEON', 'uk', 'Підпільний хірург',        'Польовий лікар'),
    (13, 'ROLE_DOCK_RAT',          'uk', 'Портовий контрабандист',   'Докер-нелегал'),
    (14, 'ROLE_LONG_HAUL_TRUCKER', 'uk', 'Далекобійник',             'Король траси'),
    (15, 'ROLE_TRAILER_CHEMIST',   'uk', 'Наркохімік із Мексики',    'Лаборант-синтезатор'),
    (16, 'ROLE_GUNRUNNER',         'uk', 'Зброяр-нелегал',           'Підпільний торговець'),
    (17, 'ROLE_OUTLAW_BIKER',      'uk', 'Байкер 1%',                'Вільний вершник'),
    (18, 'ROLE_SMUGGLER_PILOT',    'uk', 'Пілот-контрабандист',      'Авіатор картелю'),
    (19, 'ROLE_SWAMP_REDNECK',     'uk', 'Болотний браконьєр',       'Лісовий мисливець'),
    (20, 'ROLE_COAL_MINER',        'uk', 'Шахтар-стахановець',       'Гірничий майстер'),
    (21, 'ROLE_STEROID_GYMBRO',    'uk', 'Викидайло-атлет',          'Силовик клубу'),
    (22, 'ROLE_STREET_URCHIN',     'uk', 'Кишеньковий злодій',       'Вуличний спритник'),
    (23, 'ROLE_DOOMSDAY_CULTIST',  'uk', 'Сектант-піроман',          'Фанатик кінця світу'),
    (24, 'ROLE_EX_SWAT_BREACHER',  'uk', 'Колишній боєць SWAT',      'Штурмовик-сапер'),
    (25, 'ROLE_TRUST_FUND_KID',    'uk', 'Син депутата',             'Золота молодь')
ON CONFLICT (role_id) DO UPDATE SET
    code_name = EXCLUDED.code_name,
    locale = EXCLUDED.locale,
    display_name = EXCLUDED.display_name,
    subtitle = EXCLUDED.subtitle,
    updated_at = NOW();

COMMIT;

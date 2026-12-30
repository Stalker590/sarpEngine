-- =============================================================================
--  sarpEngine — Game-Agnostic Distributed Roleplay Core Schema (PostgreSQL 16+)
--  File:        sql/001_init_postgres.sql
--  Encoding:    UTF-8
--  Design:      1. 100% Game-Agnostic string `code_name` identifiers and JSONB
--                  metadata (`meta JSONB`) replacing GTA-specific numeric IDs.
--               2. Multi-World isolation via `realm_id VARCHAR(24) NOT NULL`
--                  across world-bound tables (`sa_main`, `gtav_main`, `gtavi_main`),
--                  with global `accounts` and RBAC `admin_roles`.
--               3. Integer Physics: mass in grams (INT/BIGINT), volume in
--                  milliliters (INT/BIGINT), currency in whole units (BIGINT).
--               4. Range-partitioned `audit_logs` by `created_at`.
-- =============================================================================

BEGIN;

SET client_encoding = 'UTF8';

-- =============================================================================
--  GROUP 1: GLOBAL ACCOUNTS, SESSIONS & DYNAMIC RBAC ADMIN SYSTEM (5 tables)
-- =============================================================================

CREATE TABLE IF NOT EXISTS accounts (
    id              BIGSERIAL PRIMARY KEY,
    username        VARCHAR(32) NOT NULL,
    password_hash   VARCHAR(255) NOT NULL,
    email           VARCHAR(128) DEFAULT NULL,
    admin_level     SMALLINT NOT NULL DEFAULT 0,
    admin_role_id   INTEGER DEFAULT NULL,
    is_banned       BOOLEAN NOT NULL DEFAULT FALSE,
    ban_reason      VARCHAR(255) DEFAULT NULL,
    ban_expires_at  TIMESTAMPTZ DEFAULT NULL,
    reg_ip          VARCHAR(45) NOT NULL,
    last_ip         VARCHAR(45) NOT NULL,
    last_hwid       VARCHAR(64) DEFAULT NULL,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    last_login_at   TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    CONSTRAINT uk_accounts_username UNIQUE (username)
);

CREATE INDEX IF NOT EXISTS idx_accounts_admin_role ON accounts (admin_role_id);
CREATE INDEX IF NOT EXISTS idx_accounts_last_ip ON accounts (last_ip);
CREATE INDEX IF NOT EXISTS idx_accounts_last_hwid ON accounts (last_hwid);

CREATE TABLE IF NOT EXISTS account_sessions (
    id                  BIGSERIAL PRIMARY KEY,
    account_id          BIGINT NOT NULL REFERENCES accounts(id) ON DELETE CASCADE,
    realm_id            VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    char_id             BIGINT DEFAULT NULL,
    session_token       VARCHAR(128) NOT NULL,
    ip_address          VARCHAR(45) NOT NULL,
    hwid_hash           VARCHAR(64) DEFAULT NULL,
    connected_at        TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    disconnected_at     TIMESTAMPTZ DEFAULT NULL,
    disconnect_reason   SMALLINT DEFAULT NULL
);

CREATE INDEX IF NOT EXISTS idx_sessions_account ON account_sessions (account_id);
CREATE INDEX IF NOT EXISTS idx_sessions_token ON account_sessions (session_token);

CREATE TABLE IF NOT EXISTS admin_roles (
    id                      SERIAL PRIMARY KEY,
    name                    VARCHAR(48) NOT NULL,
    level                   SMALLINT NOT NULL DEFAULT 1 CHECK (level BETWEEN 1 AND 100),
    is_root                 BOOLEAN NOT NULL DEFAULT FALSE,
    is_system               BOOLEAN NOT NULL DEFAULT FALSE,
    permissions_mask        NUMERIC(20, 0) NOT NULL DEFAULT 0,
    chat_color_hex          CHAR(6) NOT NULL DEFAULT 'FFFFFF',
    created_by_account_id   BIGINT REFERENCES accounts(id) ON DELETE SET NULL,
    created_at              TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    CONSTRAINT uk_admin_roles_name UNIQUE (name)
);

CREATE INDEX IF NOT EXISTS idx_admin_roles_root ON admin_roles (is_root);

CREATE TABLE IF NOT EXISTS admin_role_permissions (
    role_id         INTEGER NOT NULL REFERENCES admin_roles(id) ON DELETE CASCADE,
    permission_key  VARCHAR(48) NOT NULL,
    is_allowed      BOOLEAN NOT NULL DEFAULT TRUE,
    PRIMARY KEY (role_id, permission_key)
);

CREATE TABLE IF NOT EXISTS admin_punishments (
    id                      BIGSERIAL PRIMARY KEY,
    target_account_id       BIGINT NOT NULL REFERENCES accounts(id) ON DELETE CASCADE,
    target_char_id          BIGINT DEFAULT NULL,
    admin_account_id        BIGINT REFERENCES accounts(id) ON DELETE SET NULL,
    realm_id                VARCHAR(24) NOT NULL DEFAULT 'global',
    punishment_type         VARCHAR(24) NOT NULL CHECK (
        punishment_type IN ('MUTE', 'WARN', 'DEMORGAN', 'BAN_TEMP', 'BAN_PERM')
    ),
    reason                  VARCHAR(255) NOT NULL,
    issued_at               TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    expires_at              TIMESTAMPTZ DEFAULT NULL,
    is_active               BOOLEAN NOT NULL DEFAULT TRUE,
    revoked_by_account_id   BIGINT REFERENCES accounts(id) ON DELETE SET NULL,
    revoked_at              TIMESTAMPTZ DEFAULT NULL
);

CREATE INDEX IF NOT EXISTS idx_punish_target ON admin_punishments (target_account_id, is_active);
CREATE INDEX IF NOT EXISTS idx_punish_expires ON admin_punishments (expires_at);

-- =============================================================================
--  GROUP 2: GAME-AGNOSTIC ITEM DEFINITIONS, STORAGES & CRAFTING (5 tables)
-- =============================================================================

CREATE TABLE IF NOT EXISTS item_definitions (
    id                      SMALLINT PRIMARY KEY,
    code_name               VARCHAR(48) NOT NULL,
    display_name            VARCHAR(64) NOT NULL,
    category                VARCHAR(24) NOT NULL CHECK (
        category IN (
            'RAW',
            'INTERMEDIATE',
            'MELEE',
            'FIREARM',
            'HEAVY_THROWABLE',
            'GEAR_ELECTRONICS',
            'MEDICAL_FOOD',
            'ILLEGAL',
            'DOCUMENT_CURRENCY'
        )
    ),
    base_weight_g           INTEGER NOT NULL CHECK (base_weight_g >= 0),
    base_volume_ml          INTEGER NOT NULL CHECK (base_volume_ml >= 0),
    is_stackable            BOOLEAN NOT NULL DEFAULT TRUE,
    max_stack               INTEGER NOT NULL DEFAULT 1000 CHECK (max_stack >= 1),
    weapon_code             VARCHAR(48) NOT NULL DEFAULT 'NONE',
    caliber_code            VARCHAR(48) NOT NULL DEFAULT 'NONE',
    ammo_unit_weight_g      SMALLINT NOT NULL DEFAULT 0 CHECK (ammo_unit_weight_g >= 0),
    inner_max_weight_g      INTEGER NOT NULL DEFAULT 0 CHECK (inner_max_weight_g >= 0),
    inner_max_volume_ml     INTEGER NOT NULL DEFAULT 0 CHECK (inner_max_volume_ml >= 0),
    can_layer2              BOOLEAN NOT NULL DEFAULT FALSE,
    meta                    JSONB NOT NULL DEFAULT '{}'::jsonb,
    CONSTRAINT uk_item_code UNIQUE (code_name)
);

CREATE TABLE IF NOT EXISTS storages (
    id              BIGSERIAL PRIMARY KEY,
    realm_id        VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    storage_type    VARCHAR(32) NOT NULL CHECK (
        storage_type IN (
            'PLAYER_LAYER1',
            'PLAYER_LAYER2',
            'VEHICLE_GLOVEBOX',
            'VEHICLE_TRUNK',
            'PROPERTY_STASH',
            'ORG_VAULT',
            'ENTERPRISE_WAREHOUSE',
            'NESTED_BAG',
            'WORLD_DROP',
            'CORPSE_LOOT'
        )
    ),
    owner_id        BIGINT NOT NULL DEFAULT 0,
    max_weight_g    BIGINT NOT NULL CHECK (max_weight_g > 0),
    max_volume_ml   BIGINT NOT NULL CHECK (max_volume_ml > 0),
    is_locked       BOOLEAN NOT NULL DEFAULT FALSE,
    lock_level      SMALLINT NOT NULL DEFAULT 0 CHECK (lock_level BETWEEN 0 AND 5),
    pos_x           DOUBLE PRECISION DEFAULT NULL,
    pos_y           DOUBLE PRECISION DEFAULT NULL,
    pos_z           DOUBLE PRECISION DEFAULT NULL,
    interior_code   VARCHAR(48) NOT NULL DEFAULT 'EXT_WORLD',
    dimension_id    INTEGER NOT NULL DEFAULT 0,
    expires_at      TIMESTAMPTZ DEFAULT NULL,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE INDEX IF NOT EXISTS idx_storage_realm_owner ON storages (realm_id, storage_type, owner_id);
CREATE INDEX IF NOT EXISTS idx_storage_expires ON storages (expires_at) WHERE expires_at IS NOT NULL;

CREATE TABLE IF NOT EXISTS storage_items (
    id                  BIGSERIAL PRIMARY KEY,
    storage_id          BIGINT NOT NULL REFERENCES storages(id) ON DELETE CASCADE,
    item_def_id         SMALLINT NOT NULL REFERENCES item_definitions(id),
    amount              INTEGER NOT NULL DEFAULT 1 CHECK (amount > 0),
    durability          DOUBLE PRECISION NOT NULL DEFAULT 100.0 CHECK (durability BETWEEN 0.0 AND 100.0),
    ammo_count          INTEGER NOT NULL DEFAULT 0 CHECK (ammo_count >= 0),
    nested_storage_id   BIGINT DEFAULT NULL REFERENCES storages(id) ON DELETE SET NULL,
    meta                JSONB NOT NULL DEFAULT '{}'::jsonb
);

CREATE INDEX IF NOT EXISTS idx_sitems_storage ON storage_items (storage_id);
CREATE INDEX IF NOT EXISTS idx_sitems_def ON storage_items (item_def_id);
CREATE INDEX IF NOT EXISTS idx_sitems_nested ON storage_items (nested_storage_id);
CREATE INDEX IF NOT EXISTS idx_sitems_meta_gin ON storage_items USING GIN (meta);

CREATE TABLE IF NOT EXISTS craft_recipes (
    id              SMALLINT PRIMARY KEY,
    output_item_id  SMALLINT NOT NULL REFERENCES item_definitions(id),
    output_amount   INTEGER NOT NULL DEFAULT 1 CHECK (output_amount > 0),
    station_type    VARCHAR(32) NOT NULL CHECK (
        station_type IN (
            'HAND',
            'WORKBENCH_WEAPON',
            'WORKBENCH_CHEM',
            'FACTORY_REFINERY',
            'FACTORY_METALLURGY',
            'FACTORY_ASSEMBLY'
        )
    ),
    required_skill  VARCHAR(32) DEFAULT NULL,
    min_skill_level SMALLINT NOT NULL DEFAULT 0 CHECK (min_skill_level BETWEEN 0 AND 1000),
    craft_time_sec  SMALLINT NOT NULL DEFAULT 5 CHECK (craft_time_sec > 0)
);

CREATE TABLE IF NOT EXISTS craft_recipe_inputs (
    recipe_id       SMALLINT NOT NULL REFERENCES craft_recipes(id) ON DELETE CASCADE,
    input_item_id   SMALLINT NOT NULL REFERENCES item_definitions(id),
    input_amount    INTEGER NOT NULL CHECK (input_amount > 0),
    PRIMARY KEY (recipe_id, input_item_id)
);

-- =============================================================================
--  GROUP 3: UNIFIED ORGANIZATION ENGINE (2 tables)
-- =============================================================================

CREATE TABLE IF NOT EXISTS organizations (
    id                      SERIAL PRIMARY KEY,
    realm_id                VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    code_name               VARCHAR(48) NOT NULL,
    name                    VARCHAR(64) NOT NULL,
    tag                     VARCHAR(8) NOT NULL,
    legal_status            VARCHAR(24) NOT NULL DEFAULT 'UNREGISTERED' CHECK (
        legal_status IN ('UNREGISTERED', 'PRIVATE_CORP', 'STATE_AGENCY')
    ),
    is_permanent            BOOLEAN NOT NULL DEFAULT FALSE,
    charter_flags           INTEGER NOT NULL DEFAULT 0,
    vault_storage_id        BIGINT NOT NULL REFERENCES storages(id),
    bank_balance_usd        BIGINT NOT NULL DEFAULT 0,
    is_bank_frozen          BOOLEAN NOT NULL DEFAULT FALSE,
    radio_freq              INTEGER NOT NULL DEFAULT 0,
    hq_x                    DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    hq_y                    DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    hq_z                    DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    vault_x                 DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    vault_y                 DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    vault_z                 DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    vault_interior_code     VARCHAR(48) NOT NULL DEFAULT 'EXT_WORLD',
    vault_dimension         INTEGER NOT NULL DEFAULT 0,
    armory_x                DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    armory_y                DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    armory_z                DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    armory_interior_code    VARCHAR(48) NOT NULL DEFAULT 'EXT_WORLD',
    armory_dimension        INTEGER NOT NULL DEFAULT 0,
    created_at              TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    CONSTRAINT uk_org_realm_name UNIQUE (realm_id, name),
    CONSTRAINT uk_org_realm_code UNIQUE (realm_id, code_name)
);

CREATE TABLE IF NOT EXISTS organization_ranks (
    id                  SERIAL PRIMARY KEY,
    org_id              INTEGER NOT NULL REFERENCES organizations(id) ON DELETE CASCADE,
    rank_order          SMALLINT NOT NULL CHECK (rank_order BETWEEN 1 AND 20),
    title               VARCHAR(48) NOT NULL,
    salary_usd          INTEGER NOT NULL DEFAULT 0 CHECK (salary_usd >= 0),
    permissions_mask    BIGINT NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS idx_ranks_org ON organization_ranks (org_id, rank_order);

-- =============================================================================
--  GROUP 4: CHARACTERS, 41-SKILL MATRIX & ZONAL TRAUMA (3 tables)
-- =============================================================================

CREATE TABLE IF NOT EXISTS characters (
    id                      BIGSERIAL PRIMARY KEY,
    realm_id                VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    account_id              BIGINT NOT NULL REFERENCES accounts(id) ON DELETE CASCADE,
    rp_name                 VARCHAR(24) NOT NULL,
    gender                  SMALLINT NOT NULL CHECK (gender IN (1, 2)),
    race                    SMALLINT NOT NULL DEFAULT 1,
    role_id                 SMALLINT NOT NULL CHECK (role_id BETWEEN 1 AND 25),
    level                   SMALLINT NOT NULL DEFAULT 1 CHECK (level >= 1),
    exp_seconds             INTEGER NOT NULL DEFAULT 0 CHECK (exp_seconds >= 0),
    citizenship             VARCHAR(16) NOT NULL DEFAULT 'CITIZEN' CHECK (
        citizenship IN ('CITIZEN', 'IMMIGRANT')
    ),
    ssn                     CHAR(11) DEFAULT NULL,
    outfit_code             VARCHAR(48) NOT NULL DEFAULT 'OUTFIT_CASUAL_MALE',
    fighting_style_code     VARCHAR(32) NOT NULL DEFAULT 'STYLE_NORMAL',
    hp                      DOUBLE PRECISION NOT NULL DEFAULT 100.0,
    armour                  DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    hunger                  DOUBLE PRECISION NOT NULL DEFAULT 100.0,
    thirst                  DOUBLE PRECISION NOT NULL DEFAULT 100.0,
    stamina                 DOUBLE PRECISION NOT NULL DEFAULT 100.0,
    stress                  DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    addiction_level         DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    last_drug_at            BIGINT NOT NULL DEFAULT 0,
    wanted_level            SMALLINT NOT NULL DEFAULT 0 CHECK (wanted_level BETWEEN 0 AND 100),
    active_play_seconds     INTEGER NOT NULL DEFAULT 0 CHECK (active_play_seconds >= 0),
    jail_seconds_left       INTEGER NOT NULL DEFAULT 0 CHECK (jail_seconds_left >= 0),
    kpz_seconds_left        INTEGER NOT NULL DEFAULT 0 CHECK (kpz_seconds_left >= 0),
    kpz_facility_id         SMALLINT NOT NULL DEFAULT 0 CHECK (kpz_facility_id >= 0),
    court_pending           BOOLEAN NOT NULL DEFAULT FALSE,
    jail_type               VARCHAR(24) NOT NULL DEFAULT 'NONE' CHECK (
        jail_type IN ('NONE', 'KPZ', 'STATE_PRISON', 'FEDERAL_SUPERMAX')
    ),
    weapon_license_banned   BOOLEAN NOT NULL DEFAULT FALSE,
    is_ck_dead              BOOLEAN NOT NULL DEFAULT FALSE,
    has_claimed_free_tool   BOOLEAN NOT NULL DEFAULT FALSE,
    layer1_storage_id       BIGINT NOT NULL REFERENCES storages(id),
    layer2_storage_id       BIGINT NOT NULL REFERENCES storages(id),
    org_id                  INTEGER DEFAULT NULL REFERENCES organizations(id) ON DELETE SET NULL,
    org_rank_id             INTEGER DEFAULT NULL REFERENCES organization_ranks(id) ON DELETE SET NULL,
    bank_debt_usd           BIGINT NOT NULL DEFAULT 0 CHECK (bank_debt_usd >= 0),
    pos_x                   DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    pos_y                   DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    pos_z                   DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    pos_a                   DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    interior_code           VARCHAR(48) NOT NULL DEFAULT 'EXT_WORLD',
    dimension_id            INTEGER NOT NULL DEFAULT 0,
    created_at              TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    CONSTRAINT uk_characters_realm_name UNIQUE (realm_id, rp_name),
    CONSTRAINT uk_characters_realm_ssn UNIQUE (realm_id, ssn)
);

CREATE INDEX IF NOT EXISTS idx_characters_account ON characters (account_id, realm_id);
CREATE INDEX IF NOT EXISTS idx_characters_org ON characters (realm_id, org_id);

CREATE TABLE IF NOT EXISTS character_skills (
    char_id             BIGINT PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    -- Weapon Skills (18)
    melee_blunt         SMALLINT NOT NULL DEFAULT 0 CHECK (melee_blunt BETWEEN 0 AND 1000),
    melee_bladed        SMALLINT NOT NULL DEFAULT 0 CHECK (melee_bladed BETWEEN 0 AND 1000),
    heavy_tools         SMALLINT NOT NULL DEFAULT 0 CHECK (heavy_tools BETWEEN 0 AND 1000),
    pistol              SMALLINT NOT NULL DEFAULT 0 CHECK (pistol BETWEEN 0 AND 1000),
    pistol_silenced     SMALLINT NOT NULL DEFAULT 0 CHECK (pistol_silenced BETWEEN 0 AND 1000),
    desert_eagle        SMALLINT NOT NULL DEFAULT 0 CHECK (desert_eagle BETWEEN 0 AND 1000),
    shotgun             SMALLINT NOT NULL DEFAULT 0 CHECK (shotgun BETWEEN 0 AND 1000),
    sawnoff_shotgun     SMALLINT NOT NULL DEFAULT 0 CHECK (sawnoff_shotgun BETWEEN 0 AND 1000),
    spas12_shotgun      SMALLINT NOT NULL DEFAULT 0 CHECK (spas12_shotgun BETWEEN 0 AND 1000),
    micro_uzi           SMALLINT NOT NULL DEFAULT 0 CHECK (micro_uzi BETWEEN 0 AND 1000),
    tec9_skill          SMALLINT NOT NULL DEFAULT 0 CHECK (tec9_skill BETWEEN 0 AND 1000),
    mp5                 SMALLINT NOT NULL DEFAULT 0 CHECK (mp5 BETWEEN 0 AND 1000),
    ak47                SMALLINT NOT NULL DEFAULT 0 CHECK (ak47 BETWEEN 0 AND 1000),
    m4                  SMALLINT NOT NULL DEFAULT 0 CHECK (m4 BETWEEN 0 AND 1000),
    country_rifle       SMALLINT NOT NULL DEFAULT 0 CHECK (country_rifle BETWEEN 0 AND 1000),
    sniper_rifle        SMALLINT NOT NULL DEFAULT 0 CHECK (sniper_rifle BETWEEN 0 AND 1000),
    heavy_ordnance      SMALLINT NOT NULL DEFAULT 0 CHECK (heavy_ordnance BETWEEN 0 AND 1000),
    throwables          SMALLINT NOT NULL DEFAULT 0 CHECK (throwables BETWEEN 0 AND 1000),
    -- Physical & Vehicle Skills (7)
    stamina             SMALLINT NOT NULL DEFAULT 100 CHECK (stamina BETWEEN 0 AND 1000),
    muscle              SMALLINT NOT NULL DEFAULT 100 CHECK (muscle BETWEEN 0 AND 1000),
    driving_skill       SMALLINT NOT NULL DEFAULT 100 CHECK (driving_skill BETWEEN 0 AND 1000),
    bike_skill          SMALLINT NOT NULL DEFAULT 100 CHECK (bike_skill BETWEEN 0 AND 1000),
    cycling_skill       SMALLINT NOT NULL DEFAULT 100 CHECK (cycling_skill BETWEEN 0 AND 1000),
    flying_skill        SMALLINT NOT NULL DEFAULT 0 CHECK (flying_skill BETWEEN 0 AND 1000),
    lung_capacity       SMALLINT NOT NULL DEFAULT 100 CHECK (lung_capacity BETWEEN 0 AND 1000),
    -- Criminal Skills (6)
    lockpicking         SMALLINT NOT NULL DEFAULT 0 CHECK (lockpicking BETWEEN 0 AND 1000),
    hotwiring           SMALLINT NOT NULL DEFAULT 0 CHECK (hotwiring BETWEEN 0 AND 1000),
    safe_cracking       SMALLINT NOT NULL DEFAULT 0 CHECK (safe_cracking BETWEEN 0 AND 1000),
    pickpocketing       SMALLINT NOT NULL DEFAULT 0 CHECK (pickpocketing BETWEEN 0 AND 1000),
    demolitions         SMALLINT NOT NULL DEFAULT 0 CHECK (demolitions BETWEEN 0 AND 1000),
    stealth             SMALLINT NOT NULL DEFAULT 0 CHECK (stealth BETWEEN 0 AND 1000),
    -- Crafting & Industrial Skills (5)
    mechanics           SMALLINT NOT NULL DEFAULT 0 CHECK (mechanics BETWEEN 0 AND 1000),
    gunsmithing         SMALLINT NOT NULL DEFAULT 0 CHECK (gunsmithing BETWEEN 0 AND 1000),
    chemistry           SMALLINT NOT NULL DEFAULT 0 CHECK (chemistry BETWEEN 0 AND 1000),
    mining_logging      SMALLINT NOT NULL DEFAULT 0 CHECK (mining_logging BETWEEN 0 AND 1000),
    metallurgy          SMALLINT NOT NULL DEFAULT 0 CHECK (metallurgy BETWEEN 0 AND 1000),
    -- Medical & Survival Skills (5)
    first_aid           SMALLINT NOT NULL DEFAULT 0 CHECK (first_aid BETWEEN 0 AND 1000),
    surgery             SMALLINT NOT NULL DEFAULT 0 CHECK (surgery BETWEEN 0 AND 1000),
    survivalism         SMALLINT NOT NULL DEFAULT 0 CHECK (survivalism BETWEEN 0 AND 1000),
    forensics           SMALLINT NOT NULL DEFAULT 0 CHECK (forensics BETWEEN 0 AND 1000),
    charisma_barter     SMALLINT NOT NULL DEFAULT 0 CHECK (charisma_barter BETWEEN 0 AND 1000)
);

CREATE TABLE IF NOT EXISTS character_injuries (
    char_id             BIGINT PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    head_hp             SMALLINT NOT NULL DEFAULT 100 CHECK (head_hp BETWEEN 0 AND 100),
    torso_hp            SMALLINT NOT NULL DEFAULT 100 CHECK (torso_hp BETWEEN 0 AND 100),
    left_arm_hp         SMALLINT NOT NULL DEFAULT 100 CHECK (left_arm_hp BETWEEN 0 AND 100),
    right_arm_hp        SMALLINT NOT NULL DEFAULT 100 CHECK (right_arm_hp BETWEEN 0 AND 100),
    left_leg_hp         SMALLINT NOT NULL DEFAULT 100 CHECK (left_leg_hp BETWEEN 0 AND 100),
    right_leg_hp        SMALLINT NOT NULL DEFAULT 100 CHECK (right_leg_hp BETWEEN 0 AND 100),
    bleeding_type       VARCHAR(16) NOT NULL DEFAULT 'NONE' CHECK (
        bleeding_type IN ('NONE', 'VENOUS', 'ARTERIAL')
    ),
    arterial_timer_sec  SMALLINT NOT NULL DEFAULT 0 CHECK (arterial_timer_sec >= 0),
    pain_shock          BOOLEAN NOT NULL DEFAULT FALSE,
    fracture_flags      SMALLINT NOT NULL DEFAULT 0
);

-- =============================================================================
--  GROUP 5: ZERO-FAUCET ECONOMY, ENTERPRISES, WORK POINTS, PORTS & LOGISTICS (5 tables)
-- =============================================================================

CREATE TABLE IF NOT EXISTS enterprises (
    id                      SERIAL PRIMARY KEY,
    realm_id                VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    name                    VARCHAR(64) NOT NULL,
    enterprise_type         VARCHAR(24) NOT NULL CHECK (
        enterprise_type IN (
            'MINE_ORE',
            'OIL_RIG',
            'SAWMILL',
            'FARM',
            'REFINERY',
            'METALLURGY',
            'FACTORY',
            'RETAIL_SHOP',
            'GAS_STATION',
            'CHOP_SHOP',
            'WORKBENCH_CHEM'
        )
    ),
    ownership               VARCHAR(24) NOT NULL DEFAULT 'UNOWNED' CHECK (
        ownership IN ('STATE', 'PRIVATE', 'UNOWNED', 'ORG_OWNED')
    ),
    owner_char_id           BIGINT DEFAULT NULL REFERENCES characters(id) ON DELETE SET NULL,
    owner_org_id            INTEGER DEFAULT NULL REFERENCES organizations(id) ON DELETE SET NULL,
    warehouse_storage_id    BIGINT NOT NULL REFERENCES storages(id),
    reserve_usd             BIGINT NOT NULL DEFAULT 0,
    wage_per_kg_usd         INTEGER NOT NULL DEFAULT 5 CHECK (wage_per_kg_usd >= 0),
    pos_x                   DOUBLE PRECISION NOT NULL,
    pos_y                   DOUBLE PRECISION NOT NULL,
    pos_z                   DOUBLE PRECISION NOT NULL,
    auction_price_usd       BIGINT DEFAULT NULL,
    work_mode               VARCHAR(24) NOT NULL DEFAULT 'NONE' CHECK (
        work_mode IN ('NONE', 'INVENTORY', 'CARRY_PROP', 'MANUAL_EXTRACT')
    ),
    visual_preset_code      VARCHAR(48) NOT NULL DEFAULT 'PRESET_ORE_ROCK',
    require_tool            BOOLEAN NOT NULL DEFAULT FALSE,
    work_duration_sec       SMALLINT NOT NULL DEFAULT 5 CHECK (work_duration_sec BETWEEN 1 AND 300),
    yield_item_def_id       SMALLINT NOT NULL DEFAULT 0,
    yield_min_g             INTEGER NOT NULL DEFAULT 10,
    yield_max_g             INTEGER NOT NULL DEFAULT 20,
    is_registered           BOOLEAN NOT NULL DEFAULT TRUE,
    property_id             INTEGER DEFAULT NULL,
    max_work_nodes          SMALLINT NOT NULL DEFAULT 6 CHECK (max_work_nodes BETWEEN 1 AND 32),
    interior_code           VARCHAR(48) NOT NULL DEFAULT 'EXT_WORLD',
    dimension_id            INTEGER NOT NULL DEFAULT 0,
    marker_code             VARCHAR(48) NOT NULL DEFAULT 'MARKER_DOLLAR_ICON'
);

CREATE INDEX IF NOT EXISTS idx_ent_realm ON enterprises (realm_id, enterprise_type);

CREATE TABLE IF NOT EXISTS enterprise_work_points (
    id              SERIAL PRIMARY KEY,
    realm_id        VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    enterprise_id   INTEGER NOT NULL REFERENCES enterprises(id) ON DELETE CASCADE,
    node_index      SMALLINT NOT NULL,
    pos_x           DOUBLE PRECISION NOT NULL,
    pos_y           DOUBLE PRECISION NOT NULL,
    pos_z           DOUBLE PRECISION NOT NULL,
    interior_code   VARCHAR(48) NOT NULL DEFAULT 'EXT_WORLD',
    dimension_id    INTEGER NOT NULL DEFAULT 0,
    cooldown_sec    SMALLINT NOT NULL DEFAULT 15 CHECK (cooldown_sec BETWEEN 1 AND 3600),
    prop_code       VARCHAR(48) NOT NULL DEFAULT 'PROP_DEFAULT_NODE',
    output_item_id  SMALLINT NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS idx_ewp_enterprise ON enterprise_work_points (enterprise_id, node_index);

CREATE TABLE IF NOT EXISTS enterprise_market_orders (
    id                  SERIAL PRIMARY KEY,
    enterprise_id       INTEGER NOT NULL REFERENCES enterprises(id) ON DELETE CASCADE,
    order_type          VARCHAR(24) NOT NULL CHECK (order_type IN ('BUY_RAW', 'SELL_PRODUCT')),
    item_def_id         SMALLINT NOT NULL REFERENCES item_definitions(id),
    price_per_unit_usd  INTEGER NOT NULL CHECK (price_per_unit_usd > 0),
    target_amount       INTEGER NOT NULL CHECK (target_amount > 0),
    fulfilled_amount    INTEGER NOT NULL DEFAULT 0 CHECK (fulfilled_amount >= 0)
);

CREATE INDEX IF NOT EXISTS idx_orders_ent ON enterprise_market_orders (enterprise_id);

CREATE TABLE IF NOT EXISTS port_market_quotes (
    realm_id        VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    port_id         SMALLINT NOT NULL CHECK (port_id >= 1),
    item_def_id     SMALLINT NOT NULL REFERENCES item_definitions(id),
    ref_price_usd   INTEGER NOT NULL CHECK (ref_price_usd > 0),
    current_stock   BIGINT NOT NULL DEFAULT 10000 CHECK (current_stock >= 0),
    target_stock    BIGINT NOT NULL DEFAULT 10000 CHECK (target_stock > 0),
    spread_percent  DOUBLE PRECISION NOT NULL DEFAULT 0.12,
    anchor_x        DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    anchor_y        DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    anchor_z        DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    interior_code   VARCHAR(48) NOT NULL DEFAULT 'EXT_WORLD',
    dimension_id    INTEGER NOT NULL DEFAULT 0,
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    PRIMARY KEY (realm_id, port_id, item_def_id)
);

CREATE TABLE IF NOT EXISTS logistics_contracts (
    id              BIGSERIAL PRIMARY KEY,
    realm_id        VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    source_ent_id   INTEGER NOT NULL REFERENCES enterprises(id) ON DELETE CASCADE,
    dest_type       VARCHAR(24) NOT NULL CHECK (dest_type IN ('ENTERPRISE', 'PORT')),
    dest_id         INTEGER NOT NULL,
    item_def_id     SMALLINT NOT NULL REFERENCES item_definitions(id),
    amount          INTEGER NOT NULL CHECK (amount > 0),
    total_weight_g  BIGINT NOT NULL CHECK (total_weight_g > 0),
    trucker_char_id BIGINT DEFAULT NULL REFERENCES characters(id) ON DELETE SET NULL,
    status          VARCHAR(24) NOT NULL DEFAULT 'OPEN' CHECK (
        status IN ('OPEN', 'IN_TRANSIT', 'COMPLETED', 'HIJACKED')
    ),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE INDEX IF NOT EXISTS idx_logistics_realm_status ON logistics_contracts (realm_id, status);

-- =============================================================================
--  GROUP 6: PROPERTIES, VEHICLES, BANKING, TELECOM, FORENSICS & AUDIT (6 tables)
-- =============================================================================

CREATE TABLE IF NOT EXISTS properties (
    id                      SERIAL PRIMARY KEY,
    realm_id                VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    name                    VARCHAR(64) NOT NULL DEFAULT 'Property',
    prop_type               VARCHAR(24) NOT NULL CHECK (
        prop_type IN (
            'TRAILER',
            'APARTMENT',
            'HOUSE',
            'MANSION',
            'COMMERCIAL',
            'WAREHOUSE',
            'GARAGE',
            'ORG_HQ'
        )
    ),
    ownership               VARCHAR(24) NOT NULL DEFAULT 'STATE_FOR_SALE' CHECK (
        ownership IN ('STATE_FOR_SALE', 'STATE_FOR_RENT', 'PRIVATE', 'ORG_OWNED')
    ),
    owner_char_id           BIGINT DEFAULT NULL REFERENCES characters(id) ON DELETE SET NULL,
    owner_org_id            INTEGER DEFAULT NULL REFERENCES organizations(id) ON DELETE SET NULL,
    interior_preset_code    VARCHAR(48) NOT NULL DEFAULT 'INT_TRAILER_BASIC',
    purchase_price_usd      BIGINT NOT NULL CHECK (purchase_price_usd >= 0),
    rent_per_day_usd        INTEGER NOT NULL DEFAULT 0 CHECK (rent_per_day_usd >= 0),
    utility_debt_usd        INTEGER NOT NULL DEFAULT 0 CHECK (utility_debt_usd >= 0),
    utilities_active        BOOLEAN NOT NULL DEFAULT TRUE,
    lock_level              SMALLINT NOT NULL DEFAULT 1 CHECK (lock_level BETWEEN 0 AND 5),
    is_locked               BOOLEAN NOT NULL DEFAULT TRUE,
    storage_id              BIGINT NOT NULL REFERENCES storages(id),
    garage_capacity         SMALLINT NOT NULL DEFAULT 0 CHECK (garage_capacity >= 0),
    ext_x                   DOUBLE PRECISION NOT NULL,
    ext_y                   DOUBLE PRECISION NOT NULL,
    ext_z                   DOUBLE PRECISION NOT NULL,
    int_x                   DOUBLE PRECISION NOT NULL,
    int_y                   DOUBLE PRECISION NOT NULL,
    int_z                   DOUBLE PRECISION NOT NULL,
    interior_code           VARCHAR(48) NOT NULL DEFAULT 'INT_TRAILER_BASIC',
    dimension_id            INTEGER NOT NULL,
    garage_x                DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    garage_y                DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    garage_z                DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    garage_a                DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    garage_enabled          BOOLEAN NOT NULL DEFAULT FALSE,
    garage_angle            DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    garage_interior_code    VARCHAR(48) NOT NULL DEFAULT 'INT_GARAGE_SMALL',
    garage_dimension_id     INTEGER NOT NULL DEFAULT 0,
    garage_is_locked        BOOLEAN NOT NULL DEFAULT TRUE,
    garage_exit_x           DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    garage_exit_y           DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    garage_exit_z           DOUBLE PRECISION NOT NULL DEFAULT 0.0
);

CREATE TABLE IF NOT EXISTS role_display_localization (
    role_id         INTEGER PRIMARY KEY,
    code_name       VARCHAR(48) NOT NULL UNIQUE,
    locale          VARCHAR(12) NOT NULL DEFAULT 'uk',
    display_name    VARCHAR(96) NOT NULL,
    subtitle        VARCHAR(96) NOT NULL DEFAULT '',
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE INDEX IF NOT EXISTS idx_prop_realm ON properties (realm_id, ownership);

CREATE TABLE IF NOT EXISTS vehicles (
    id                  SERIAL PRIMARY KEY,
    realm_id            VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    model_code          VARCHAR(48) NOT NULL,
    vin                 CHAR(17) NOT NULL,
    plate               VARCHAR(12) NOT NULL,
    owner_type          VARCHAR(24) NOT NULL CHECK (
        owner_type IN ('CHARACTER', 'ORGANIZATION', 'STATE_FLEET')
    ),
    owner_id            BIGINT NOT NULL,
    fuel_type           VARCHAR(16) NOT NULL DEFAULT 'REGULAR' CHECK (
        fuel_type IN ('REGULAR', 'DIESEL', 'JET_FUEL')
    ),
    fuel_ml             INTEGER NOT NULL DEFAULT 50000 CHECK (fuel_ml >= 0),
    max_fuel_ml         INTEGER NOT NULL DEFAULT 60000 CHECK (max_fuel_ml > 0),
    engine_hp           DOUBLE PRECISION NOT NULL DEFAULT 1000.0,
    body_hp             DOUBLE PRECISION NOT NULL DEFAULT 1000.0,
    panels_dmg          INTEGER NOT NULL DEFAULT 0,
    doors_dmg           INTEGER NOT NULL DEFAULT 0,
    lights_dmg          INTEGER NOT NULL DEFAULT 0,
    tires_dmg           INTEGER NOT NULL DEFAULT 0,
    mileage_meters      BIGINT NOT NULL DEFAULT 0 CHECK (mileage_meters >= 0),
    glovebox_storage_id BIGINT NOT NULL REFERENCES storages(id),
    trunk_storage_id    BIGINT NOT NULL REFERENCES storages(id),
    color1              SMALLINT NOT NULL DEFAULT 1,
    color2              SMALLINT NOT NULL DEFAULT 1,
    pos_x               DOUBLE PRECISION NOT NULL,
    pos_y               DOUBLE PRECISION NOT NULL,
    pos_z               DOUBLE PRECISION NOT NULL,
    pos_a               DOUBLE PRECISION NOT NULL,
    garage_property_id  INTEGER DEFAULT NULL REFERENCES properties(id) ON DELETE SET NULL,
    meta                JSONB NOT NULL DEFAULT '{}'::jsonb,
    CONSTRAINT uk_veh_realm_vin UNIQUE (realm_id, vin)
);

CREATE INDEX IF NOT EXISTS idx_veh_realm_owner ON vehicles (realm_id, owner_type, owner_id);

CREATE TABLE IF NOT EXISTS bank_accounts (
    id              SERIAL PRIMARY KEY,
    realm_id        VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    iban            VARCHAR(20) NOT NULL,
    owner_char_id   BIGINT NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    balance_usd     BIGINT NOT NULL DEFAULT 0,
    is_frozen       BOOLEAN NOT NULL DEFAULT FALSE,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    CONSTRAINT uk_bank_realm_iban UNIQUE (realm_id, iban)
);

CREATE INDEX IF NOT EXISTS idx_bank_owner ON bank_accounts (owner_char_id);

CREATE TABLE IF NOT EXISTS telecom_sims (
    realm_id        VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    phone_number    VARCHAR(12) NOT NULL,
    sim_item_id     BIGINT NOT NULL REFERENCES storage_items(id) ON DELETE CASCADE,
    registered_ssn  CHAR(11) DEFAULT NULL,
    is_wiretapped   BOOLEAN NOT NULL DEFAULT FALSE,
    wiretap_org_id  INTEGER DEFAULT NULL REFERENCES organizations(id) ON DELETE SET NULL,
    PRIMARY KEY (realm_id, phone_number)
);

CREATE TABLE IF NOT EXISTS forensic_evidence (
    id              BIGSERIAL PRIMARY KEY,
    realm_id        VARCHAR(24) NOT NULL DEFAULT 'sa_main',
    evidence_type   VARCHAR(24) NOT NULL CHECK (
        evidence_type IN (
            'BULLET_CASING',
            'BLOOD_DNA',
            'BROKEN_GLASS',
            'LOCKPICK_SCRATCH',
            'FINGERPRINT'
        )
    ),
    suspect_char_id BIGINT DEFAULT NULL REFERENCES characters(id) ON DELETE SET NULL,
    weapon_serial   BIGINT DEFAULT NULL,
    pos_x           DOUBLE PRECISION NOT NULL,
    pos_y           DOUBLE PRECISION NOT NULL,
    pos_z           DOUBLE PRECISION NOT NULL,
    interior_code   VARCHAR(48) NOT NULL DEFAULT 'EXT_WORLD',
    dimension_id    INTEGER NOT NULL DEFAULT 0,
    expires_at      TIMESTAMPTZ NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_evidence_realm_expires ON forensic_evidence (realm_id, expires_at);

-- Range-Partitioned Audit Trail Table
CREATE TABLE IF NOT EXISTS audit_logs (
    id                  BIGSERIAL,
    realm_id            VARCHAR(24) NOT NULL DEFAULT 'global',
    actor_char_id       BIGINT DEFAULT NULL,
    admin_account_id    BIGINT DEFAULT NULL,
    target_account_id   BIGINT DEFAULT NULL,
    target_char_id      BIGINT DEFAULT NULL,
    action_type         VARCHAR(32) NOT NULL,
    source_entity       VARCHAR(48) NOT NULL,
    target_entity       VARCHAR(48) NOT NULL,
    item_def_id         SMALLINT DEFAULT NULL,
    amount              BIGINT NOT NULL,
    details             VARCHAR(255) DEFAULT NULL,
    meta                JSONB NOT NULL DEFAULT '{}'::jsonb,
    created_at          TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    PRIMARY KEY (id, created_at)
) PARTITION BY RANGE (created_at);

CREATE TABLE IF NOT EXISTS audit_logs_2025 PARTITION OF audit_logs
    FOR VALUES FROM ('2025-01-01 00:00:00+00') TO ('2026-01-01 00:00:00+00');

CREATE TABLE IF NOT EXISTS audit_logs_2026 PARTITION OF audit_logs
    FOR VALUES FROM ('2026-01-01 00:00:00+00') TO ('2027-01-01 00:00:00+00');

CREATE TABLE IF NOT EXISTS audit_logs_2027 PARTITION OF audit_logs
    FOR VALUES FROM ('2027-01-01 00:00:00+00') TO ('2028-01-01 00:00:00+00');

CREATE TABLE IF NOT EXISTS audit_logs_default PARTITION OF audit_logs DEFAULT;

CREATE INDEX IF NOT EXISTS idx_audit_actor ON audit_logs (realm_id, actor_char_id);
CREATE INDEX IF NOT EXISTS idx_audit_admin ON audit_logs (admin_account_id);
CREATE INDEX IF NOT EXISTS idx_audit_target ON audit_logs (target_account_id, target_char_id);
CREATE INDEX IF NOT EXISTS idx_audit_time ON audit_logs (created_at);

-- Compatibility casts & operators for integer <-> boolean predicates from game nodes
CREATE OR REPLACE FUNCTION sarp_int_to_bool(i integer) RETURNS boolean AS $$
BEGIN
    RETURN i <> 0;
END;
$$ LANGUAGE plpgsql IMMUTABLE;

CREATE OR REPLACE FUNCTION sarp_bool_eq_int(b boolean, i integer) RETURNS boolean AS $$
BEGIN
    RETURN b = (i <> 0);
END;
$$ LANGUAGE plpgsql IMMUTABLE;

CREATE OR REPLACE FUNCTION sarp_int_eq_bool(i integer, b boolean) RETURNS boolean AS $$
BEGIN
    RETURN (i <> 0) = b;
END;
$$ LANGUAGE plpgsql IMMUTABLE;

DO $$
BEGIN
    IF NOT EXISTS (
        SELECT 1 FROM pg_cast
        WHERE castsource = 'integer'::regtype AND casttarget = 'boolean'::regtype
    ) THEN
        CREATE CAST (integer AS boolean) WITH FUNCTION sarp_int_to_bool(integer) AS IMPLICIT;
    ELSE
        UPDATE pg_cast SET castcontext = 'i'
        WHERE castsource = 'integer'::regtype AND casttarget = 'boolean'::regtype;
    END IF;
    IF NOT EXISTS (
        SELECT 1 FROM pg_operator
        WHERE oprname = '=' AND oprleft = 'boolean'::regtype AND oprright = 'integer'::regtype
    ) THEN
        CREATE OPERATOR = (LEFTARG = boolean, RIGHTARG = integer, PROCEDURE = sarp_bool_eq_int, COMMUTATOR = =);
    END IF;
    IF NOT EXISTS (
        SELECT 1 FROM pg_operator
        WHERE oprname = '=' AND oprleft = 'integer'::regtype AND oprright = 'boolean'::regtype
    ) THEN
        CREATE OPERATOR = (LEFTARG = integer, RIGHTARG = boolean, PROCEDURE = sarp_int_eq_bool, COMMUTATOR = =);
    END IF;
END $$;

COMMIT;

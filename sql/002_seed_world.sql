-- =============================================================================
--  sarpEngine — Complete World Seed Data (PostgreSQL 16+)
--  File:        sql/002_seed_world.sql
--  Contains:    1. System Root RBAC role (`Root Administrator`, level=100, is_root=TRUE)
--               2. All 114 Game-Agnostic Item Definitions (`item_definitions` 1..114)
--               3. All 92 Zero-Faucet Crafting Recipes (`craft_recipes` 1..92 + inputs)
--               4. Realm `sa_main`: 37 Storages (21 ORG_VAULT + 16 ENTERPRISE_WAREHOUSE)
--               5. Realm `sa_main`: 21 Permanent Factions + 105 Ranks
--               6. Realm `sa_main`: 16 Enterprises + 9 Work Nodes + 18 Market Orders
--               7. Realm `sa_main`: 69 Global Port Market Quotes (Ports 1, 2, 3)
--               8. Realm `sa_main`: Initial Seed Money, Faction Armories & Warehouses
-- =============================================================================

BEGIN;

SET client_encoding = 'UTF8';

-- =============================================================================
--  1. SYSTEM ROOT ADMINISTRATOR ROLE (Global RBAC)
-- =============================================================================

INSERT INTO admin_roles (id, name, level, is_root, is_system, permissions_mask, chat_color_hex)
VALUES (1, 'Root Administrator', 100, TRUE, TRUE, 18446744073709551615, 'FFD700')
ON CONFLICT (name) DO UPDATE SET
    level = EXCLUDED.level,
    is_root = TRUE,
    is_system = TRUE,
    permissions_mask = EXCLUDED.permissions_mask,
    chat_color_hex = EXCLUDED.chat_color_hex;

SELECT setval(pg_get_serial_sequence('admin_roles', 'id'), GREATEST((SELECT MAX(id) FROM admin_roles), 1));

-- =============================================================================
--  2. COMPLETE ITEM REGISTRY (`item_definitions` — 114 ITEMS, ID 1..114)
-- =============================================================================

INSERT INTO item_definitions (
    id, code_name, display_name, category,
    base_weight_g, base_volume_ml, is_stackable, max_stack,
    weapon_code, caliber_code, ammo_unit_weight_g,
    inner_max_weight_g, inner_max_volume_ml, can_layer2, meta
) VALUES
-- A. Melee Weapons and Tools (ID 1..12)
(1,  'MELEE_BRASS_KNUCKLES', 'Brass Knuckles',                        'MELEE',            300,   200,   FALSE, 1,     'WEAPON_BRASS_KNUCKLES', 'NONE',                  0,    0,     0,     TRUE,  '{"slot":"MELEE","concealable":true}'::jsonb),
(2,  'MELEE_GOLF_CLUB',      'Golf Club',                             'MELEE',            900,   1500,  FALSE, 1,     'WEAPON_GOLF_CLUB',      'NONE',                  0,    0,     0,     FALSE, '{"slot":"MELEE"}'::jsonb),
(3,  'MELEE_NIGHTSTICK',     'Police Nightstick',                     'MELEE',            700,   800,   FALSE, 1,     'WEAPON_NIGHTSTICK',     'NONE',                  0,    0,     0,     FALSE, '{"slot":"MELEE","law_enforcement":true}'::jsonb),
(4,  'MELEE_KNIFE',          'Combat Knife',                          'MELEE',            400,   300,   FALSE, 1,     'WEAPON_KNIFE',          'NONE',                  0,    0,     0,     TRUE,  '{"slot":"MELEE","bladed":true}'::jsonb),
(5,  'MELEE_BASEBALL_BAT',   'Baseball Bat',                          'MELEE',            1200,  2000,  FALSE, 1,     'WEAPON_BASEBALL_BAT',   'NONE',                  0,    0,     0,     FALSE, '{"slot":"MELEE"}'::jsonb),
(6,  'MELEE_SHOVEL',         'Shovel',                                'MELEE',            2500,  4000,  FALSE, 1,     'WEAPON_SHOVEL',         'NONE',                  0,    0,     0,     FALSE, '{"slot":"MELEE","tool":"DIGGING"}'::jsonb),
(7,  'MELEE_POOL_CUE',       'Pool Cue',                              'MELEE',            600,   1500,  FALSE, 1,     'WEAPON_POOL_CUE',       'NONE',                  0,    0,     0,     FALSE, '{"slot":"MELEE"}'::jsonb),
(8,  'MELEE_KATANA',         'Katana',                                'MELEE',            1800,  2500,  FALSE, 1,     'WEAPON_KATANA',         'NONE',                  0,    0,     0,     FALSE, '{"slot":"MELEE","bladed":true}'::jsonb),
(9,  'MELEE_CHAINSAW',       'Chainsaw',                              'MELEE',            6500,  7000,  FALSE, 1,     'WEAPON_CHAINSAW',       'NONE',                  0,    0,     0,     FALSE, '{"slot":"MELEE","tool":"LOGGING"}'::jsonb),
(10, 'MELEE_CANE',           'Cane',                                  'MELEE',            800,   1200,  FALSE, 1,     'WEAPON_CANE',           'NONE',                  0,    0,     0,     FALSE, '{"slot":"MELEE"}'::jsonb),
(11, 'MELEE_FLOWERS',        'Bouquet of Flowers',                    'MELEE',            300,   1000,  FALSE, 1,     'WEAPON_FLOWERS',        'NONE',                  0,    0,     0,     FALSE, '{"slot":"MELEE"}'::jsonb),
(12, 'MELEE_DILDO',          'Adult Toy',                             'MELEE',            500,   500,   FALSE, 1,     'WEAPON_DILDO',          'NONE',                  0,    0,     0,     FALSE, '{"slot":"MELEE"}'::jsonb),

-- B. Firearms (ID 13..25)
(13, 'WEAPON_PISTOL_9MM',    '9mm Pistol',                            'FIREARM',          1100,  1000,  FALSE, 1,     'WEAPON_PISTOL_9MM',     'AMMO_9X19_PARABELLUM',  8,    0,     0,     FALSE, '{"base_damage":24,"skill":"pistol"}'::jsonb),
(14, 'WEAPON_SILENCED_9MM',  'Silenced 9mm Pistol',                   'FIREARM',          1300,  1500,  FALSE, 1,     'WEAPON_SILENCED_9MM',   'AMMO_9X19_PARABELLUM',  8,    0,     0,     FALSE, '{"base_damage":24,"suppressed":true,"skill":"pistol_silenced"}'::jsonb),
(15, 'WEAPON_DESERT_EAGLE',  'Desert Eagle',                          'FIREARM',          2000,  1500,  FALSE, 1,     'WEAPON_DESERT_EAGLE',   'AMMO_50_AE',            20,   0,     0,     FALSE, '{"base_damage":48,"skill":"desert_eagle"}'::jsonb),
(16, 'WEAPON_PUMP_SHOTGUN',  'Pump Shotgun',                          'FIREARM',          3600,  4000,  FALSE, 1,     'WEAPON_PUMP_SHOTGUN',   'AMMO_12_GAUGE_BUCKSHOT',45,   0,     0,     FALSE, '{"base_damage":112,"pellets":8,"skill":"shotgun"}'::jsonb),
(17, 'WEAPON_SAWNOFF',       'Sawed-off Shotgun',                     'FIREARM',          2200,  2500,  FALSE, 1,     'WEAPON_SAWNOFF',        'AMMO_12_GAUGE_BUCKSHOT',45,   0,     0,     FALSE, '{"base_damage":112,"pellets":8,"skill":"sawnoff_shotgun"}'::jsonb),
(18, 'WEAPON_SPAS12',        'Combat Shotgun SPAS-12',                'FIREARM',          4400,  4500,  FALSE, 1,     'WEAPON_SPAS12',         'AMMO_12_GAUGE_BUCKSHOT',45,   0,     0,     FALSE, '{"base_damage":112,"pellets":8,"skill":"spas12_shotgun"}'::jsonb),
(19, 'WEAPON_MICRO_UZI',     'Micro Uzi',                             'FIREARM',          1500,  1500,  FALSE, 1,     'WEAPON_MICRO_UZI',      'AMMO_9X19_PARABELLUM',  8,    0,     0,     FALSE, '{"base_damage":24,"skill":"micro_uzi"}'::jsonb),
(20, 'WEAPON_TEC9',          'Tec-9',                                 'FIREARM',          1400,  1500,  FALSE, 1,     'WEAPON_TEC9',           'AMMO_9X19_PARABELLUM',  8,    0,     0,     FALSE, '{"base_damage":24,"skill":"tec9_skill"}'::jsonb),
(21, 'WEAPON_MP5',           'MP5',                                   'FIREARM',          2900,  3000,  FALSE, 1,     'WEAPON_MP5',            'AMMO_9X19_PARABELLUM',  8,    0,     0,     FALSE, '{"base_damage":24,"skill":"mp5"}'::jsonb),
(22, 'WEAPON_AK47',          'AK-47 Assault Rifle',                   'FIREARM',          4300,  4500,  FALSE, 1,     'WEAPON_AK47',           'AMMO_762X39_SOVIET',    16,   0,     0,     FALSE, '{"base_damage":55,"skill":"ak47"}'::jsonb),
(23, 'WEAPON_M4',            'M4 Assault Rifle',                      'FIREARM',          3400,  4000,  FALSE, 1,     'WEAPON_M4',             'AMMO_556X45_NATO',      12,   0,     0,     FALSE, '{"base_damage":48,"skill":"m4"}'::jsonb),
(24, 'WEAPON_COUNTRY_RIFLE', 'Hunting Rifle',                         'FIREARM',          3800,  4500,  FALSE, 1,     'WEAPON_COUNTRY_RIFLE',  'AMMO_762X51_NATO',      24,   0,     0,     FALSE, '{"base_damage":90,"skill":"country_rifle"}'::jsonb),
(25, 'WEAPON_SNIPER_RIFLE',  'Sniper Rifle',                          'FIREARM',          6500,  6000,  FALSE, 1,     'WEAPON_SNIPER_RIFLE',   'AMMO_762X51_NATO',      26,   0,     0,     FALSE, '{"base_damage":90,"scoped":true,"skill":"sniper_rifle"}'::jsonb),

-- C. Heavy Ordnance, Throwables, and Special Equipment (ID 26..39)
(26, 'HEAVY_GRENADE',        'Frag Grenade',                          'HEAVY_THROWABLE',  600,   500,   FALSE, 1,     'HEAVY_GRENADE',         'NONE',                  0,    0,     0,     FALSE, '{"charge_mass_g":400,"lethal_m":9,"shrapnel_m":35}'::jsonb),
(27, 'HEAVY_TEARGAS',        'Tear Gas',                              'HEAVY_THROWABLE',  500,   500,   FALSE, 1,     'HEAVY_TEARGAS',         'NONE',                  0,    0,     0,     FALSE, '{"effect":"TEARGAS"}'::jsonb),
(28, 'HEAVY_MOLOTOV',        'Molotov Cocktail',                      'HEAVY_THROWABLE',  800,   800,   FALSE, 1,     'HEAVY_MOLOTOV',         'NONE',                  0,    0,     0,     FALSE, '{"effect":"INCENDIARY"}'::jsonb),
(29, 'HEAVY_SATCHEL_CHARGE', 'Satchel Charge',                        'HEAVY_THROWABLE',  3000,  2500,  FALSE, 1,     'HEAVY_SATCHEL_CHARGE',  'NONE',                  0,    0,     0,     FALSE, '{"charge_mass_g":2000,"lethal_m":35,"shrapnel_m":100}'::jsonb),
(30, 'HEAVY_RPG7',           'RPG-7',                                 'HEAVY_THROWABLE',  7000,  12000, FALSE, 1,     'HEAVY_RPG7',            'AMMO_PG7V_ROCKET',      2200, 0,     0,     FALSE, '{"skill":"heavy_ordnance"}'::jsonb),
(31, 'HEAVY_HS_ROCKET',      'Heat-seeking SAM Launcher',             'HEAVY_THROWABLE',  10500, 15000, FALSE, 1,     'HEAVY_HS_ROCKET',       'AMMO_FIM92_MISSILE',    3000, 0,     0,     FALSE, '{"skill":"heavy_ordnance"}'::jsonb),
(32, 'HEAVY_FLAMETHROWER',   'Flamethrower',                          'HEAVY_THROWABLE',  12000, 14000, FALSE, 1,     'HEAVY_FLAMETHROWER',    'AMMO_NAPALM_FUEL_CAN',  100,  0,     0,     FALSE, '{"skill":"heavy_ordnance"}'::jsonb),
(33, 'HEAVY_MINIGUN',        'Minigun',                               'HEAVY_THROWABLE',  38000, 25000, FALSE, 1,     'HEAVY_MINIGUN',         'AMMO_556X45_NATO',      12,   0,     0,     FALSE, '{"skill":"heavy_ordnance"}'::jsonb),
(34, 'SPEC_SPRAYCAN',        'Pepper Spray',                          'HEAVY_THROWABLE',  500,   500,   FALSE, 1,     'SPEC_SPRAYCAN',         'NONE',                  1,    0,     0,     FALSE, '{"effect":"PEPPER_SPRAY"}'::jsonb),
(35, 'SPEC_FIRE_EXT',        'Fire Extinguisher',                     'HEAVY_THROWABLE',  6000,  5000,  FALSE, 1,     'SPEC_FIRE_EXT',         'NONE',                  5,    0,     0,     FALSE, '{"effect":"EXTINGUISH"}'::jsonb),
(36, 'SPEC_CAMERA',          'Camera',                                'HEAVY_THROWABLE',  900,   1000,  FALSE, 1,     'SPEC_CAMERA',           'NONE',                  1,    0,     0,     FALSE, '{"effect":"OPTICAL_CAMERA"}'::jsonb),
(37, 'SPEC_NV_GOGGLES',      'Night Vision Goggles',                  'HEAVY_THROWABLE',  800,   1000,  FALSE, 1,     'SPEC_NV_GOGGLES',       'NONE',                  0,    0,     0,     FALSE, '{"vision":"NIGHT"}'::jsonb),
(38, 'SPEC_THERMAL_GOGGLES', 'Thermal Goggles',                       'HEAVY_THROWABLE',  1000,  1200,  FALSE, 1,     'SPEC_THERMAL_GOGGLES',  'NONE',                  0,    0,     0,     FALSE, '{"vision":"THERMAL"}'::jsonb),
(39, 'SPEC_PARACHUTE',       'Parachute',                             'HEAVY_THROWABLE',  11000, 15000, FALSE, 1,     'SPEC_PARACHUTE',        'NONE',                  0,    0,     0,     FALSE, '{"slot":"PARACHUTE"}'::jsonb),

-- D. Gear, Tools, and Electronics (ID 40..55)
(40, 'GEAR_BODY_ARMOR',      'Heavy Body Armor',                      'GEAR_ELECTRONICS', 6500,  8000,  FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"armor_class":"IIIA","mitigation_pct":75}'::jsonb),
(41, 'GEAR_BACKPACK',        'Hiking Backpack',                       'GEAR_ELECTRONICS', 1500,  2000,  FALSE, 1,     'NONE',                  'NONE',                  0,    25000, 35000, FALSE, '{"container_type":"NESTED_BAG"}'::jsonb),
(42, 'GEAR_DUFFLE_BAG',      'Duffle Bag',                            'GEAR_ELECTRONICS', 1200,  2500,  FALSE, 1,     'NONE',                  'NONE',                  0,    35000, 45000, FALSE, '{"container_type":"NESTED_BAG"}'::jsonb),
(43, 'GEAR_BALACLAVA',       'Tactical Balaclava',                    'GEAR_ELECTRONICS', 200,   300,   FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"conceals_identity":true}'::jsonb),
(44, 'GEAR_HANDCUFFS',       'Steel Handcuffs',                       'GEAR_ELECTRONICS', 500,   400,   TRUE,  10,    'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"restraint":true}'::jsonb),
(45, 'TOOL_LOCKPICK_SET',    'Lockpick Set',                          'GEAR_ELECTRONICS', 300,   300,   TRUE,  20,    'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"tool":"LOCKPICK"}'::jsonb),
(46, 'TOOL_WRENCH_KIT',      'Mechanic''s Wrench Kit',                'GEAR_ELECTRONICS', 4500,  3500,  FALSE, 1,     'NONE',                  'NONE',                  0,    10000, 8000,  FALSE, '{"container_type":"NESTED_BAG","tool":"MECHANIC"}'::jsonb),
(47, 'TOOL_GUNSMITH_KIT',    'Gunsmith Kit',                          'GEAR_ELECTRONICS', 2500,  2000,  FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tool":"GUNSMITH"}'::jsonb),
(48, 'TOOL_FUEL_CANISTER',   '20L Fuel Canister',                     'GEAR_ELECTRONICS', 16000, 20000, FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"capacity_ml":20000,"fuel_type":"REGULAR"}'::jsonb),
(49, 'TOOL_BOLT_CUTTERS',    'Bolt Cutters',                          'GEAR_ELECTRONICS', 3200,  2500,  FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tool":"BREACHING"}'::jsonb),
(50, 'ELEC_MOBILE_PHONE',    'Smartphone',                            'GEAR_ELECTRONICS', 200,   200,   FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"telecom":"SMARTPHONE"}'::jsonb),
(51, 'ELEC_BURNER_PHONE',    'Burner Phone',                          'GEAR_ELECTRONICS', 150,   100,   FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"telecom":"BURNER","anonymous":true}'::jsonb),
(52, 'ELEC_SIM_CARD',        'SIM Card',                              'GEAR_ELECTRONICS', 10,    10,    FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"telecom":"SIM"}'::jsonb),
(53, 'ELEC_WALKIE_TALKIE',   'Walkie-Talkie',                         'GEAR_ELECTRONICS', 600,   700,   FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"telecom":"RADIO_TRANSCEIVER"}'::jsonb),
(54, 'TOOL_MINING_PICKAXE',  'Mining Pickaxe',                        'GEAR_ELECTRONICS', 3800,  3000,  FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tool":"MINING"}'::jsonb),
(55, 'TOOL_FORENSICS_KIT',   'Forensics Kit',                         'GEAR_ELECTRONICS', 2000,  2500,  FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tool":"FORENSICS"}'::jsonb),

-- E. Medical Supplies, Food, Drinks, and Contraband (ID 56..67)
(56, 'MED_FIRST_AID_KIT',    'First Aid Kit',                         'MEDICAL_FOOD',     1500,  2000,  TRUE,  10,    'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"heal_hp":45}'::jsonb),
(57, 'MED_SURGICAL_KIT',     'Surgical Kit',                          'MEDICAL_FOOD',     2200,  2500,  FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"treats":"ARTERIAL_FRACTURE"}'::jsonb),
(58, 'MED_BANDAGE',          'Sterile Bandage',                       'MEDICAL_FOOD',     100,   100,   TRUE,  50,    'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"treats":"VENOUS"}'::jsonb),
(59, 'MED_TOURNIQUET',       'Tourniquet',                            'MEDICAL_FOOD',     200,   200,   TRUE,  20,    'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"treats":"ARTERIAL_CLAMP"}'::jsonb),
(60, 'MED_MORPHINE_SYRINGE', 'Morphine Syringe',                      'MEDICAL_FOOD',     100,   100,   TRUE,  20,    'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"treats":"PAIN_SHOCK"}'::jsonb),
(61, 'FOOD_WATER_BOTTLE',    '1L Water Bottle',                       'MEDICAL_FOOD',     1000,  1000,  TRUE,  20,    'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"thirst_restore":45}'::jsonb),
(62, 'FOOD_MRE_RATION',      'Military MRE Ration',                   'MEDICAL_FOOD',     800,   1000,  TRUE,  20,    'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"hunger_restore":60,"thirst_restore":20}'::jsonb),
(63, 'FOOD_FASTFOOD_BURGER', 'Hot Burger',                            'MEDICAL_FOOD',     400,   500,   TRUE,  20,    'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"hunger_restore":35}'::jsonb),
(64, 'FOOD_LIQUOR_BOTTLE',   'Whiskey Bottle',                        'MEDICAL_FOOD',     1200,  1000,  TRUE,  20,    'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"stress_relief":25}'::jsonb),
(65, 'FOOD_CIGARETTE_PACK',  'Cigarette Pack',                        'MEDICAL_FOOD',     50,    50,    TRUE,  50,    'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"stress_relief":15}'::jsonb),
(66, 'ILLEGAL_HARD_DRUG',    'Methamphetamine Dose',                  'ILLEGAL',          50,    50,    TRUE,  100,   'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"contraband":true,"addiction_delta":8.0}'::jsonb),
(67, 'ILLEGAL_WEED_PACK',    'Marijuana Brick',                       'ILLEGAL',          1000,  1000,  TRUE,  50,    'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"contraband":true,"addiction_delta":2.5}'::jsonb),

-- F. Documents, Currency, and Bulk Industrial Lots (ID 68..75)
(68, 'DOC_PASSPORT_ID',      'Passport / ID',                         'DOCUMENT_CURRENCY',50,    50,    FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"document":"PASSPORT"}'::jsonb),
(69, 'DOC_WEAPON_LICENSE',   'Weapon License',                        'DOCUMENT_CURRENCY',20,    20,    FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"document":"WEAPON_LICENSE"}'::jsonb),
(70, 'DOC_VEHICLE_TITLE',    'Vehicle Title',                         'DOCUMENT_CURRENCY',20,    20,    FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"document":"VEHICLE_TITLE"}'::jsonb),
(71, 'DOC_BANK_CARD',        'Bank Debit Card',                       'DOCUMENT_CURRENCY',10,    10,    FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"document":"BANK_CARD"}'::jsonb),
(72, 'ITEM_PHYSICAL_KEYS',   'Set of Keys',                           'DOCUMENT_CURRENCY',100,   50,    FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"key_type":"VEHICLE_OR_PROPERTY"}'::jsonb),
(73, 'CURR_CASH_BUNDLE',     'Cash Bundle',                           'DOCUMENT_CURRENCY',500,   400,   TRUE,  10000, 'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"supported_currencies":["USD","EUR","CNY"]}'::jsonb),
(74, 'RAW_COMMODITY_UNIT',   'Raw Commodity Unit',                    'RAW',              1000,  1000,  TRUE,  5000,  'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":0}'::jsonb),
(75, 'INT_PROCESSED_METAL',  'Processed Metal Unit',                  'INTERMEDIATE',     1000,  800,   TRUE,  5000,  'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":1}'::jsonb),

-- G. Tier 0 Primary Raw Materials (ID 76..81)
(76, 'RAW_CRUDE_OIL',        'Crude Oil',                             'RAW',              1000,  1000,  TRUE,  10000, 'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":0,"source":"OIL_RIG"}'::jsonb),
(77, 'RAW_IRON_ORE',         'Iron Ore',                              'RAW',              1000,  1000,  TRUE,  10000, 'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":0,"source":"MINE_ORE"}'::jsonb),
(78, 'RAW_WOOD_LOG',         'Raw Log',                               'RAW',              1000,  1000,  TRUE,  10000, 'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":0,"source":"SAWMILL"}'::jsonb),
(79, 'RAW_TECH_WATER',       'Raw Water',                             'RAW',              1000,  1000,  TRUE,  10000, 'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":0,"source":"FARM"}'::jsonb),
(80, 'RAW_GRAIN_FLOUR',      'Grain and Flour',                       'RAW',              1000,  1000,  TRUE,  10000, 'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":0,"source":"FARM"}'::jsonb),
(81, 'RAW_CHEM_PRECURSORS',  'Chemical Precursors',                   'RAW',              1000,  1000,  TRUE,  5000,  'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":0,"source":"PORT_OR_CHEM"}'::jsonb),

-- H. Tier 1 Factory Intermediate Components (ID 82..90)
(82, 'INT_STEEL_SHEET',      'Steel Sheet',                           'INTERMEDIATE',     1000,  800,   TRUE,  5000,  'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":1}'::jsonb),
(83, 'INT_SPRINGS_PINS',     'Springs and Pins',                      'INTERMEDIATE',     500,   300,   TRUE,  5000,  'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":1}'::jsonb),
(84, 'INT_BEARINGS',         'Bearings',                              'INTERMEDIATE',     200,   100,   TRUE,  5000,  'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":1}'::jsonb),
(85, 'INT_NAILS_FASTENERS',  'Nails and Fasteners',                   'INTERMEDIATE',     100,   50,    TRUE,  5000,  'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":1}'::jsonb),
(86, 'INT_SYNTH_PLASTIC',    'Synthetic Plastic',                     'INTERMEDIATE',     1000,  1200,  TRUE,  5000,  'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":1}'::jsonb),
(87, 'INT_GUNPOWDER',        'Smokeless Gunpowder',                   'INTERMEDIATE',     500,   500,   TRUE,  5000,  'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":1}'::jsonb),
(88, 'INT_WOOD_PLANKS',      'Planks',                                'INTERMEDIATE',     1000,  1000,  TRUE,  5000,  'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":1}'::jsonb),
(89, 'INT_TEXTILE_FABRIC',   'Fabric',                                'INTERMEDIATE',     500,   800,   TRUE,  5000,  'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":1}'::jsonb),
(90, 'INT_REFINED_FUEL',     'Refined Fuel',                          'INTERMEDIATE',     1000,  1000,  TRUE,  10000, 'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":1}'::jsonb),

-- I. Character Wardrobe and Clothing Outfits (ID 91)
(91, 'GEAR_CLOTHING_OUTFIT', 'Clothing Outfit',                       'GEAR_ELECTRONICS', 3000,  3000,  FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"wardrobe":true,"default_male":"OUTFIT_UNDERWEAR_MALE","default_female":"OUTFIT_UNDERWEAR_FEMALE"}'::jsonb),

-- J. Physical Caliber Ammunition & Heavy Ordnance Rounds (ID 92..101, Phase 14)
(92,  'AMMO_9X19_PARABELLUM',   '9x19mm Parabellum',                  'GEAR_ELECTRONICS', 8,     5,     TRUE,  500,   'NONE',                  'AMMO_9X19_PARABELLUM',  0,    0,     0,     TRUE,  '{"caliber":"9x19mm","torso_damage":24}'::jsonb),
(93,  'AMMO_50_AE',             '.50 Action Express',                 'GEAR_ELECTRONICS', 20,    12,    TRUE,  300,   'NONE',                  'AMMO_50_AE',            0,    0,     0,     TRUE,  '{"caliber":".50 AE","torso_damage":48}'::jsonb),
(94,  'AMMO_12_GAUGE_BUCKSHOT', '12 Gauge Buckshot',                  'GEAR_ELECTRONICS', 45,    30,    TRUE,  200,   'NONE',                  'AMMO_12_GAUGE_BUCKSHOT',0,    0,     0,     FALSE, '{"caliber":"12 Gauge","torso_damage":112}'::jsonb),
(95,  'AMMO_545X39_SOVIET',     '5.45x39mm Soviet',                   'GEAR_ELECTRONICS', 11,    8,     TRUE,  600,   'NONE',                  'AMMO_545X39_SOVIET',    0,    0,     0,     FALSE, '{"caliber":"5.45x39mm","torso_damage":42}'::jsonb),
(96,  'AMMO_762X39_SOVIET',     '7.62x39mm Soviet',                   'GEAR_ELECTRONICS', 16,    11,    TRUE,  600,   'NONE',                  'AMMO_762X39_SOVIET',    0,    0,     0,     FALSE, '{"caliber":"7.62x39mm","torso_damage":55}'::jsonb),
(97,  'AMMO_556X45_NATO',       '5.56x45mm NATO',                     'GEAR_ELECTRONICS', 12,    9,     TRUE,  600,   'NONE',                  'AMMO_556X45_NATO',      0,    0,     0,     FALSE, '{"caliber":"5.56x45mm","torso_damage":48}'::jsonb),
(98,  'AMMO_762X51_NATO',       '7.62x51mm NATO',                     'GEAR_ELECTRONICS', 24,    16,    TRUE,  400,   'NONE',                  'AMMO_762X51_NATO',      0,    0,     0,     FALSE, '{"caliber":"7.62x51mm","torso_damage":90,"penetrates_class_iv":true}'::jsonb),
(99,  'AMMO_PG7V_ROCKET',       'PG-7V Rocket',                       'HEAVY_THROWABLE',  2200,  3500,  TRUE,  10,    'NONE',                  'AMMO_PG7V_ROCKET',      0,    0,     0,     FALSE, '{"caliber":"PG-7V","charge_mass_g":1500}'::jsonb),
(100, 'AMMO_FIM92_MISSILE',     'FIM-92 Missile',                     'HEAVY_THROWABLE',  3000,  4500,  TRUE,  10,    'NONE',                  'AMMO_FIM92_MISSILE',    0,    0,     0,     FALSE, '{"caliber":"FIM-92","charge_mass_g":2000}'::jsonb),
(101, 'AMMO_NAPALM_FUEL_CAN',   'Napalm Fuel Can',                    'HEAVY_THROWABLE',  100,   100,   TRUE,  500,   'NONE',                  'AMMO_NAPALM_FUEL_CAN',  0,    0,     0,     FALSE, '{"caliber":"NAPALM"}'::jsonb),

-- K. AK-74 Assault Rifle, Weapon Maintenance & Tactical Modifications (ID 102..109, Phase 14)
(102, 'WEAPON_AK74',            'AK-74 Assault Rifle',                'FIREARM',          3600,  4200,  FALSE, 1,     'WEAPON_AK74',           'AMMO_545X39_SOVIET',    11,   0,     0,     FALSE, '{"base_damage":42,"skill":"ak47"}'::jsonb),
(103, 'TOOL_WEAPON_OIL',        'Weapon Oil',                         'GEAR_ELECTRONICS', 250,   250,   TRUE,  20,    'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"durability_restore":35.0}'::jsonb),
(104, 'MOD_SUPPRESSOR',         'Suppressor (9mm / 5.45 / 5.56 / 7.62)','GEAR_ELECTRONICS', 450, 350,   FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"mod_flag":1,"blocks_casings":true}'::jsonb),
(105, 'MOD_OPTICAL_SCOPE_4X',   '4x ACOG / PSO-1 Optical Scope',      'GEAR_ELECTRONICS', 600,   500,   FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"mod_flag":2,"range_bonus_pct":35}'::jsonb),
(106, 'MOD_TACTICAL_STOCK',     'Tactical Stock',                     'GEAR_ELECTRONICS', 550,   600,   FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"mod_flag":4,"arm_drop_reduction_pct":25}'::jsonb),
(107, 'MOD_VERTICAL_FOREGRIP',  'Vertical Foregrip',                  'GEAR_ELECTRONICS', 250,   200,   FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"mod_flag":8,"arm_drop_reduction_pct":30}'::jsonb),
(108, 'MOD_EXTENDED_MAG_45',    'Extended 45-Rnd Magazine',           'GEAR_ELECTRONICS', 400,   350,   FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"mod_flag":16,"jam_reduction_pct":15}'::jsonb),
(109, 'MOD_TACTICAL_SLING',     'Tactical Sling',                     'GEAR_ELECTRONICS', 300,   250,   FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"mod_flag":32,"weight_reduction_pct":25}'::jsonb),

-- L. Multi-Class Body Armor, Ballistic Helmet & Ceramic Plate (ID 110..114, Phase 14)
(110, 'GEAR_ARMOR_CLASS_II',    'Concealed Kevlar Vest (Class II)',   'GEAR_ELECTRONICS', 2200,  2500,  FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     TRUE,  '{"armor_class":"II","pistol_mitigation_pct":75,"rifle_mitigation_pct":15}'::jsonb),
(111, 'GEAR_ARMOR_CLASS_IIIA',  'Tactical Plate Carrier (Class IIIA)','GEAR_ELECTRONICS', 5500,  6500,  FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"armor_class":"IIIA","pistol_mitigation_pct":85,"rifle_mitigation_pct":55}'::jsonb),
(112, 'GEAR_ARMOR_CLASS_IV',    'Heavy Ceramic Armor (Class IV)',     'GEAR_ELECTRONICS', 11500, 12000, FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"armor_class":"IV","pistol_mitigation_pct":95,"rifle_mitigation_pct":90}'::jsonb),
(113, 'GEAR_BALLISTIC_HELMET',  'Ballistic Helmet',                   'GEAR_ELECTRONICS', 2000,  3000,  FALSE, 1,     'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"helmet":true,"stops_pistol_headshot":true}'::jsonb),
(114, 'INT_CERAMIC_PLATE',      'Ceramic Armor Plate',                'INTERMEDIATE',     1500,  1000,  TRUE,  500,   'NONE',                  'NONE',                  0,    0,     0,     FALSE, '{"tier":1}'::jsonb)
ON CONFLICT (id) DO UPDATE SET
    code_name = EXCLUDED.code_name,
    display_name = EXCLUDED.display_name,
    category = EXCLUDED.category,
    base_weight_g = EXCLUDED.base_weight_g,
    base_volume_ml = EXCLUDED.base_volume_ml,
    is_stackable = EXCLUDED.is_stackable,
    max_stack = EXCLUDED.max_stack,
    weapon_code = EXCLUDED.weapon_code,
    caliber_code = EXCLUDED.caliber_code,
    ammo_unit_weight_g = EXCLUDED.ammo_unit_weight_g,
    inner_max_weight_g = EXCLUDED.inner_max_weight_g,
    inner_max_volume_ml = EXCLUDED.inner_max_volume_ml,
    can_layer2 = EXCLUDED.can_layer2,
    meta = EXCLUDED.meta;

-- =============================================================================
--  3. ALL 92 CRAFTING RECIPES (`craft_recipes` + `craft_recipe_inputs`, ID 1..92)
-- =============================================================================

INSERT INTO craft_recipes (
    id, output_item_id, output_amount, station_type,
    required_skill, min_skill_level, craft_time_sec
) VALUES
-- Industrial Refining & Metallurgy (1..10)
(1,  82,  1,  'FACTORY_METALLURGY', 'metallurgy',     0,   10),
(2,  83,  2,  'FACTORY_METALLURGY', 'metallurgy',     100, 8),
(3,  84,  2,  'FACTORY_METALLURGY', 'metallurgy',     150, 8),
(4,  85,  5,  'FACTORY_METALLURGY', 'metallurgy',     0,   6),
(5,  86,  1,  'FACTORY_REFINERY',   'chemistry',      50,  10),
(6,  87,  2,  'WORKBENCH_CHEM',     'chemistry',      200, 12),
(7,  88,  1,  'FACTORY_ASSEMBLY',   'mining_logging', 0,   6),
(8,  89,  2,  'FACTORY_ASSEMBLY',   'survivalism',    0,   8),
(9,  90,  5,  'FACTORY_REFINERY',   'chemistry',      0,   15),
(10, 82,  6,  'FACTORY_METALLURGY', 'metallurgy',     300, 45),
-- Melee & Tools (11..20)
(11, 1,   1,  'WORKBENCH_WEAPON',   'gunsmithing',    50,  8),
(12, 2,   1,  'FACTORY_ASSEMBLY',   'mechanics',      50,  10),
(13, 3,   1,  'FACTORY_ASSEMBLY',   'mechanics',      100, 10),
(14, 4,   1,  'WORKBENCH_WEAPON',   'gunsmithing',    50,  8),
(15, 5,   1,  'HAND',               'survivalism',    0,   8),
(16, 6,   1,  'FACTORY_ASSEMBLY',   'mechanics',      0,   10),
(17, 7,   1,  'HAND',               'survivalism',    0,   6),
(18, 8,   1,  'WORKBENCH_WEAPON',   'gunsmithing',    400, 20),
(19, 9,   1,  'FACTORY_ASSEMBLY',   'mechanics',      350, 25),
(20, 10,  1,  'HAND',               'survivalism',    0,   6),
-- Firearms (21..33)
(21, 13,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    150, 15),
(22, 14,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    250, 18),
(23, 15,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    350, 20),
(24, 16,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    300, 22),
(25, 17,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    200, 12),
(26, 18,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    550, 28),
(27, 19,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    300, 18),
(28, 20,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    280, 18),
(29, 21,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    450, 24),
(30, 22,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    600, 30),
(31, 23,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    650, 32),
(32, 24,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    400, 22),
(33, 25,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    750, 40),
-- Heavy Ordnance & Special Gear (34..45)
(34, 26,  1,  'WORKBENCH_WEAPON',   'demolitions',    400, 15),
(35, 27,  1,  'WORKBENCH_CHEM',     'chemistry',      250, 12),
(36, 28,  1,  'HAND',               'survivalism',    100, 8),
(37, 29,  1,  'WORKBENCH_WEAPON',   'demolitions',    650, 25),
(38, 30,  1,  'WORKBENCH_WEAPON',   'demolitions',    800, 45),
(39, 31,  1,  'FACTORY_ASSEMBLY',   'demolitions',    900, 60),
(40, 32,  1,  'WORKBENCH_WEAPON',   'mechanics',      700, 40),
(41, 33,  1,  'FACTORY_ASSEMBLY',   'gunsmithing',    950, 90),
(42, 34,  1,  'WORKBENCH_CHEM',     'chemistry',      100, 8),
(43, 35,  1,  'FACTORY_ASSEMBLY',   'mechanics',      150, 12),
(44, 37,  1,  'FACTORY_ASSEMBLY',   'mechanics',      500, 20),
(45, 39,  1,  'FACTORY_ASSEMBLY',   'survivalism',    300, 18),
-- Gear, Tools & Electronics (46..58)
(46, 40,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    350, 20),
(47, 41,  1,  'HAND',               'survivalism',    100, 12),
(48, 42,  1,  'HAND',               'survivalism',    50,  10),
(49, 43,  1,  'HAND',               'survivalism',    0,   5),
(50, 44,  1,  'FACTORY_ASSEMBLY',   'mechanics',      200, 12),
(51, 45,  2,  'HAND',               'lockpicking',    100, 8),
(52, 46,  1,  'FACTORY_ASSEMBLY',   'mechanics',      250, 15),
(53, 47,  1,  'WORKBENCH_WEAPON',   'gunsmithing',    300, 15),
(54, 48,  1,  'FACTORY_REFINERY',   'mechanics',      0,   10),
(55, 49,  1,  'FACTORY_ASSEMBLY',   'mechanics',      200, 14),
(56, 53,  1,  'FACTORY_ASSEMBLY',   'mechanics',      300, 15),
(57, 54,  1,  'FACTORY_ASSEMBLY',   'mining_logging', 0,   10),
(58, 55,  1,  'WORKBENCH_CHEM',     'forensics',      250, 18),
-- Medical, Food & Contraband (59..69)
(59, 56,  1,  'WORKBENCH_CHEM',     'first_aid',      150, 10),
(60, 57,  1,  'FACTORY_ASSEMBLY',   'surgery',        400, 18),
(61, 58,  2,  'HAND',               'first_aid',      0,   5),
(62, 59,  1,  'HAND',               'first_aid',      50,  6),
(63, 60,  2,  'WORKBENCH_CHEM',     'chemistry',      350, 14),
(64, 61,  2,  'FACTORY_ASSEMBLY',   'survivalism',    0,   5),
(65, 62,  2,  'FACTORY_ASSEMBLY',   'survivalism',    100, 8),
(66, 63,  2,  'HAND',               'survivalism',    0,   5),
(67, 64,  1,  'WORKBENCH_CHEM',     'chemistry',      100, 10),
(68, 66,  3,  'WORKBENCH_CHEM',     'chemistry',      500, 25),
(69, 67,  1,  'WORKBENCH_CHEM',     'chemistry',      200, 15),
-- Phase 14 Caliber Ammunition & Ordnance (70..79)
(70, 92,  60, 'WORKBENCH_WEAPON',   'gunsmithing',    100, 10),
(71, 93,  35, 'WORKBENCH_WEAPON',   'gunsmithing',    250, 12),
(72, 94,  24, 'WORKBENCH_WEAPON',   'gunsmithing',    200, 12),
(73, 95,  60, 'WORKBENCH_WEAPON',   'gunsmithing',    450, 15),
(74, 96,  60, 'WORKBENCH_WEAPON',   'gunsmithing',    500, 16),
(75, 97,  60, 'WORKBENCH_WEAPON',   'gunsmithing',    500, 16),
(76, 98,  30, 'WORKBENCH_WEAPON',   'gunsmithing',    600, 18),
(77, 99,  1,  'WORKBENCH_WEAPON',   'demolitions',    700, 25),
(78, 100, 1,  'FACTORY_ASSEMBLY',   'demolitions',    850, 35),
(79, 101, 50, 'WORKBENCH_CHEM',     'chemistry',      300, 15),
-- Phase 14 AK-74, Weapon Oil & Tactical Attachments (80..87)
(80, 102, 1,  'WORKBENCH_WEAPON',   'gunsmithing',    580, 28),
(81, 103, 2,  'WORKBENCH_CHEM',     'chemistry',      100, 8),
(82, 104, 1,  'WORKBENCH_WEAPON',   'gunsmithing',    400, 18),
(83, 105, 1,  'FACTORY_ASSEMBLY',   'gunsmithing',    500, 22),
(84, 106, 1,  'WORKBENCH_WEAPON',   'gunsmithing',    250, 14),
(85, 107, 1,  'WORKBENCH_WEAPON',   'gunsmithing',    200, 12),
(86, 108, 1,  'WORKBENCH_WEAPON',   'gunsmithing',    350, 15),
(87, 109, 1,  'HAND',               'survivalism',    150, 10),
-- Phase 14 Ceramic Plate, Multi-Class Body Armor & Ballistic Helmet (88..92)
(88, 114, 1,  'FACTORY_METALLURGY', 'metallurgy',     400, 16),
(89, 110, 1,  'WORKBENCH_WEAPON',   'gunsmithing',    250, 16),
(90, 111, 1,  'WORKBENCH_WEAPON',   'gunsmithing',    450, 22),
(91, 112, 1,  'FACTORY_ASSEMBLY',   'gunsmithing',    700, 32),
(92, 113, 1,  'WORKBENCH_WEAPON',   'gunsmithing',    400, 18)
ON CONFLICT (id) DO UPDATE SET
    output_item_id = EXCLUDED.output_item_id,
    output_amount = EXCLUDED.output_amount,
    station_type = EXCLUDED.station_type,
    required_skill = EXCLUDED.required_skill,
    min_skill_level = EXCLUDED.min_skill_level,
    craft_time_sec = EXCLUDED.craft_time_sec;

INSERT INTO craft_recipe_inputs (recipe_id, input_item_id, input_amount) VALUES
-- Industrial Refining (1..10)
(1,  77, 2), (1,  76, 1),
(2,  77, 1),
(3,  77, 1),
(4,  77, 1),
(5,  76, 2),
(6,  81, 1), (6,  76, 1),
(7,  78, 1),
(8,  80, 1), (8,  79, 1),
(9,  76, 6),
(10, 77, 10), (10, 76, 2),
-- Melee & Tools (11..20)
(11, 82, 1),
(12, 82, 1), (12, 86, 1),
(13, 86, 1), (13, 82, 1),
(14, 82, 1), (14, 86, 1),
(15, 88, 2),
(16, 82, 2), (16, 88, 1),
(17, 88, 1),
(18, 82, 2), (18, 89, 1),
(19, 82, 3), (19, 86, 2), (19, 84, 2),
(20, 88, 1), (20, 85, 1),
-- Firearms (21..33)
(21, 82, 1), (21, 83, 1), (21, 84, 1), (21, 87, 1),
(22, 13, 1), (22, 82, 1), (22, 86, 1),
(23, 82, 2), (23, 83, 2), (23, 87, 2),
(24, 82, 3), (24, 88, 1), (24, 83, 1), (24, 87, 2),
(25, 16, 1), (25, 85, 1),
(26, 82, 4), (26, 86, 1), (26, 83, 2), (26, 87, 3),
(27, 82, 2), (27, 83, 2), (27, 84, 1), (27, 87, 2),
(28, 82, 2), (28, 83, 1), (28, 86, 1), (28, 87, 2),
(29, 82, 3), (29, 86, 1), (29, 84, 2), (29, 87, 2),
(30, 82, 4), (30, 88, 1), (30, 83, 2), (30, 87, 3),
(31, 82, 3), (31, 86, 2), (31, 83, 2), (31, 84, 2), (31, 87, 3),
(32, 82, 3), (32, 88, 2), (32, 83, 1), (32, 87, 2),
(33, 82, 6), (33, 83, 2), (33, 84, 2), (33, 87, 3),
-- Heavy Ordnance & Special Gear (34..45)
(34, 82, 1), (34, 87, 2), (34, 83, 1),
(35, 82, 1), (35, 81, 1),
(36, 64, 1), (36, 90, 1), (36, 89, 1),
(37, 86, 2), (37, 87, 4), (37, 81, 2),
(38, 82, 6), (38, 87, 5), (38, 83, 2),
(39, 82, 8), (39, 87, 6), (39, 86, 3),
(40, 82, 6), (40, 90, 5), (40, 84, 2),
(41, 82, 15),(41, 84, 8), (41, 83, 6), (41, 87, 8),
(42, 82, 1), (42, 81, 1),
(43, 82, 3), (43, 81, 2), (43, 79, 2),
(44, 86, 2), (44, 84, 1),
(45, 89, 6), (45, 86, 2), (45, 85, 2),
-- Gear, Tools & Electronics (46..58)
(46, 89, 4), (46, 82, 4),
(47, 89, 3), (47, 86, 1),
(48, 89, 3), (48, 85, 1),
(49, 89, 1),
(50, 82, 1), (50, 83, 1), (50, 85, 1),
(51, 83, 1), (51, 85, 2),
(52, 82, 3), (52, 86, 1),
(53, 82, 2), (53, 83, 2), (53, 84, 2),
(54, 82, 3), (54, 90, 20),
(55, 82, 3), (55, 86, 1),
(56, 86, 1), (56, 85, 2),
(57, 82, 2), (57, 88, 1),
(58, 86, 2), (58, 81, 2),
-- Medical, Food & Contraband (59..69)
(59, 89, 2), (59, 81, 1), (59, 79, 1),
(60, 82, 2), (60, 89, 2), (60, 81, 1),
(61, 89, 1),
(62, 89, 1), (62, 86, 1),
(63, 86, 1), (63, 81, 2),
(64, 79, 2), (64, 86, 1),
(65, 80, 2), (65, 79, 1), (65, 86, 1),
(66, 80, 1), (66, 79, 1),
(67, 80, 2), (67, 79, 2),
(68, 81, 3), (68, 79, 1),
(69, 80, 1), (69, 81, 1),
-- Phase 14 Caliber Ammunition & Ordnance (70..79)
(70, 82, 1), (70, 87, 1),
(71, 82, 1), (71, 87, 2),
(72, 82, 1), (72, 86, 1), (72, 87, 1),
(73, 82, 1), (73, 87, 2),
(74, 82, 2), (74, 87, 2),
(75, 82, 1), (75, 87, 2),
(76, 82, 2), (76, 87, 2),
(77, 82, 2), (77, 87, 3), (77, 81, 1),
(78, 82, 3), (78, 87, 4), (78, 86, 1),
(79, 90, 2), (79, 81, 1),
-- Phase 14 AK-74, Weapon Oil & Tactical Attachments (80..87)
(80, 82, 3), (80, 86, 1), (80, 83, 2), (80, 87, 2),
(81, 76, 1), (81, 81, 1),
(82, 82, 1), (82, 83, 1),
(83, 82, 1), (83, 86, 1), (83, 84, 1),
(84, 86, 1), (84, 83, 1),
(85, 86, 1), (85, 85, 1),
(86, 82, 1), (86, 83, 1),
(87, 89, 2), (87, 85, 1),
-- Phase 14 Ceramic Plate, Multi-Class Body Armor & Ballistic Helmet (88..92)
(88, 77, 2), (88, 81, 1),
(89, 89, 3), (89, 86, 1),
(90, 89, 4), (90, 82, 2), (90, 114, 1),
(91, 89, 4), (91, 82, 3), (91, 114, 3),
(92, 89, 2), (92, 82, 1), (92, 86, 1)
ON CONFLICT (recipe_id, input_item_id) DO UPDATE SET
    input_amount = EXCLUDED.input_amount;

-- =============================================================================
--  4. REALM `sa_main`: FACTION VAULTS & ENTERPRISE WAREHOUSES (`storages` 1..37)
-- =============================================================================

INSERT INTO storages (
    id, realm_id, storage_type, owner_id, max_weight_g, max_volume_ml,
    is_locked, lock_level, pos_x, pos_y, pos_z, interior_code, dimension_id
) VALUES
-- 21 Armored Faction Vaults (ID 1..21)
(1,  'sa_main', 'ORG_VAULT', 1,  10000000, 10000000, TRUE, 5, 1481.0,  -1771.0, 18.8,  'EXT_WORLD', 0),
(2,  'sa_main', 'ORG_VAULT', 2,  5000000,  5000000,  TRUE, 5, 1554.9,  -1675.6, 16.2,  'EXT_WORLD', 0),
(3,  'sa_main', 'ORG_VAULT', 3,  5000000,  5000000,  TRUE, 5, -1605.5, 710.8,   13.9,  'EXT_WORLD', 0),
(4,  'sa_main', 'ORG_VAULT', 4,  5000000,  5000000,  TRUE, 5, 2287.0,  2431.8,  10.8,  'EXT_WORLD', 0),
(5,  'sa_main', 'ORG_VAULT', 5,  5000000,  5000000,  TRUE, 5, 627.6,   -571.8,  17.9,  'EXT_WORLD', 0),
(6,  'sa_main', 'ORG_VAULT', 6,  15000000, 15000000, TRUE, 5, 2728.5,  -2451.4, 17.6,  'EXT_WORLD', 0),
(7,  'sa_main', 'ORG_VAULT', 7,  15000000, 15000000, TRUE, 5, -1346.8, 492.4,   11.2,  'EXT_WORLD', 0),
(8,  'sa_main', 'ORG_VAULT', 8,  20000000, 20000000, TRUE, 5, 213.8,   1872.5,  13.1,  'EXT_WORLD', 0),
(9,  'sa_main', 'ORG_VAULT', 9,  8000000,  8000000,  TRUE, 5, -2442.2, 502.3,   30.1,  'EXT_WORLD', 0),
(10, 'sa_main', 'ORG_VAULT', 10, 8000000,  8000000,  TRUE, 5, 1245.5,  -764.2,  92.1,  'EXT_WORLD', 0),
(11, 'sa_main', 'ORG_VAULT', 11, 5000000,  5000000,  TRUE, 5, 55.6,    -1531.9, 5.1,   'EXT_WORLD', 0),
(12, 'sa_main', 'ORG_VAULT', 12, 5000000,  5000000,  TRUE, 4, 1172.8,  -1323.4, 15.4,  'EXT_WORLD', 0),
(13, 'sa_main', 'ORG_VAULT', 13, 10000000, 10000000, TRUE, 5, 2504.3,  2772.9,  10.8,  'EXT_WORLD', 0),
(14, 'sa_main', 'ORG_VAULT', 14, 25000000, 25000000, TRUE, 5, 2746.1,  -2437.2, 13.6,  'EXT_WORLD', 0),
(15, 'sa_main', 'ORG_VAULT', 15, 3000000,  3000000,  TRUE, 3, 777.8,   -1330.2, 13.5,  'EXT_WORLD', 0),
(16, 'sa_main', 'ORG_VAULT', 16, 4000000,  4000000,  TRUE, 4, 2495.3,  -1690.7, 14.8,  'EXT_WORLD', 0),
(17, 'sa_main', 'ORG_VAULT', 17, 4000000,  4000000,  TRUE, 4, 2000.2,  -1114.1, 27.1,  'EXT_WORLD', 0),
(18, 'sa_main', 'ORG_VAULT', 18, 4000000,  4000000,  TRUE, 4, 2808.5,  -1176.9, 25.4,  'EXT_WORLD', 0),
(19, 'sa_main', 'ORG_VAULT', 19, 4000000,  4000000,  TRUE, 4, 1882.4,  -2023.7, 13.5,  'EXT_WORLD', 0),
(20, 'sa_main', 'ORG_VAULT', 20, 6000000,  6000000,  TRUE, 5, -2172.6, 680.1,   55.2,  'EXT_WORLD', 0),
(21, 'sa_main', 'ORG_VAULT', 21, 8000000,  8000000,  TRUE, 5, 2196.4,  1677.1,  12.4,  'EXT_WORLD', 0),

-- 16 Industrial Enterprise Warehouses (ID 22..37)
(22, 'sa_main', 'ENTERPRISE_WAREHOUSE', 1,  100000000, 100000000, FALSE, 2, 595.4,   872.6,   -42.5, 'EXT_WORLD', 0),
(23, 'sa_main', 'ENTERPRISE_WAREHOUSE', 2,  100000000, 100000000, FALSE, 2, 261.2,   1411.8,  10.6,  'EXT_WORLD', 0),
(24, 'sa_main', 'ENTERPRISE_WAREHOUSE', 3,  80000000,  80000000,  FALSE, 2, -533.8,  -179.4,  78.4,  'EXT_WORLD', 0),
(25, 'sa_main', 'ENTERPRISE_WAREHOUSE', 4,  60000000,  60000000,  FALSE, 2, -382.1,  -1426.3, 25.7,  'EXT_WORLD', 0),
(26, 'sa_main', 'ENTERPRISE_WAREHOUSE', 5,  120000000, 120000000, FALSE, 3, 248.4,   1396.2,  10.6,  'EXT_WORLD', 0),
(27, 'sa_main', 'ENTERPRISE_WAREHOUSE', 6,  120000000, 120000000, FALSE, 3, 2180.5,  -2253.8, 13.5,  'EXT_WORLD', 0),
(28, 'sa_main', 'ENTERPRISE_WAREHOUSE', 7,  90000000,  90000000,  FALSE, 4, -1042.6, -664.2,  32.0,  'EXT_WORLD', 0),
(29, 'sa_main', 'ENTERPRISE_WAREHOUSE', 8,  20000000,  20000000,  FALSE, 3, 1352.3,  -1759.2, 13.5,  'EXT_WORLD', 0),
(30, 'sa_main', 'ENTERPRISE_WAREHOUSE', 9,  20000000,  20000000,  FALSE, 3, -2442.6, 754.8,   35.2,  'EXT_WORLD', 0),
(31, 'sa_main', 'ENTERPRISE_WAREHOUSE', 10, 20000000,  20000000,  FALSE, 3, 2194.2,  1991.0,  12.3,  'EXT_WORLD', 0),
(32, 'sa_main', 'ENTERPRISE_WAREHOUSE', 11, 80000000,  80000000,  FALSE, 2, 1940.1,  -1772.9, 13.4,  'EXT_WORLD', 0),
(33, 'sa_main', 'ENTERPRISE_WAREHOUSE', 12, 80000000,  80000000,  FALSE, 2, -1676.3, 413.2,   7.2,   'EXT_WORLD', 0),
(34, 'sa_main', 'ENTERPRISE_WAREHOUSE', 13, 80000000,  80000000,  FALSE, 2, 2115.2,  920.1,   10.8,  'EXT_WORLD', 0),
(35, 'sa_main', 'ENTERPRISE_WAREHOUSE', 14, 40000000,  40000000,  TRUE,  4, 2403.5,  -1406.2, 24.0,  'EXT_WORLD', 0),
(36, 'sa_main', 'ENTERPRISE_WAREHOUSE', 15, 40000000,  40000000,  TRUE,  4, -2051.8, 178.4,   28.8,  'EXT_WORLD', 0),
(37, 'sa_main', 'ENTERPRISE_WAREHOUSE', 16, 40000000,  40000000,  TRUE,  4, 1658.4,  2196.1,  10.8,  'EXT_WORLD', 0)
ON CONFLICT (id) DO NOTHING;

SELECT setval(pg_get_serial_sequence('storages', 'id'), GREATEST((SELECT MAX(id) FROM storages), 37));

-- =============================================================================
--  5. REALM `sa_main`: 21 PERMANENT FACTIONS & 105 RANKS
-- =============================================================================

INSERT INTO organizations (
    id, realm_id, code_name, name, tag, legal_status, is_permanent, charter_flags,
    vault_storage_id, bank_balance_usd, is_bank_frozen, radio_freq,
    hq_x, hq_y, hq_z, vault_x, vault_y, vault_z, armory_x, armory_y, armory_z
) VALUES
(1,  'sa_main', 'ORG_GOVERNMENT', 'State Government of San Andreas',               'GOV',    'STATE_AGENCY', TRUE, 5,  1,  100000000, FALSE, 100100, 1481.0,  -1771.0, 18.8, 1481.0,  -1771.0, 18.8, 1483.0,  -1771.0, 18.8),
(2,  'sa_main', 'ORG_LSPD',       'Los Santos Police Department',                  'LSPD',   'STATE_AGENCY', TRUE, 23, 2,  5000000,   FALSE, 101100, 1554.9,  -1675.6, 16.2, 1554.9,  -1675.6, 16.2, 1556.9,  -1675.6, 16.2),
(3,  'sa_main', 'ORG_SFPD',       'San Fierro Police Department',                  'SFPD',   'STATE_AGENCY', TRUE, 23, 3,  5000000,   FALSE, 102100, -1605.5, 710.8,   13.9, -1605.5, 710.8,   13.9, -1603.5, 710.8,   13.9),
(4,  'sa_main', 'ORG_LVPD',       'Las Venturas Police Department',                'LVPD',   'STATE_AGENCY', TRUE, 23, 4,  5000000,   FALSE, 103100, 2287.0,  2431.8,  10.8, 2287.0,  2431.8,  10.8, 2289.0,  2431.8,  10.8),
(5,  'sa_main', 'ORG_SASD',       'County Sheriff''s Department',                  'SASD',   'STATE_AGENCY', TRUE, 23, 5,  4500000,   FALSE, 104100, 627.6,   -571.8,  17.9, 627.6,   -571.8,  17.9, 629.6,   -571.8,  17.9),
(6,  'sa_main', 'ORG_LSA',        'Los Santos National Guard',                     'LSA',    'STATE_AGENCY', TRUE, 3,  6,  8000000,   FALSE, 105100, 2728.5,  -2451.4, 17.6, 2728.5,  -2451.4, 17.6, 2730.5,  -2451.4, 17.6),
(7,  'sa_main', 'ORG_SFA',        'San Fierro Naval Forces',                       'SFA',    'STATE_AGENCY', TRUE, 3,  7,  8000000,   FALSE, 106100, -1346.8, 492.4,   11.2, -1346.8, 492.4,   11.2, -1344.8, 492.4,   11.2),
(8,  'sa_main', 'ORG_LVA',        'Area 69 Military Garrison',                     'LVA',    'STATE_AGENCY', TRUE, 3,  8,  10000000,  FALSE, 107100, 213.8,   1872.5,  13.1, 213.8,   1872.5,  13.1, 215.8,   1872.5,  13.1),
(9,  'sa_main', 'ORG_FBI',        'Federal Bureau of Investigation',               'FBI',    'STATE_AGENCY', TRUE, 31, 9,  12000000,  FALSE, 108100, -2442.2, 502.3,   30.1, -2442.2, 502.3,   30.1, -2440.2, 502.3,   30.1),
(10, 'sa_main', 'ORG_CIA',        'Central Intelligence Agency',                   'CIA',    'STATE_AGENCY', TRUE, 63, 10, 15000000,  FALSE, 109100, 1245.5,  -764.2,  92.1, 1245.5,  -764.2,  92.1, 1247.5,  -764.2,  92.1),
(11, 'sa_main', 'ORG_ICE',        'Immigration and Customs Enforcement',           'ICE',    'STATE_AGENCY', TRUE, 23, 11, 4000000,   FALSE, 110100, 55.6,    -1531.9, 5.1,  55.6,    -1531.9, 5.1,  57.6,    -1531.9, 5.1),
(12, 'sa_main', 'ORG_EMS',        'Department of Health and Emergency Services',   'EMS',    'STATE_AGENCY', TRUE, 1,  12, 6000000,   FALSE, 112100, 1172.8,  -1323.4, 15.4, 1172.8,  -1323.4, 15.4, 1174.8,  -1323.4, 15.4),
(13, 'sa_main', 'ORG_PMC',        'Blackwater San Andreas PMC',                    'PMC',    'PRIVATE_CORP', TRUE, 3,  13, 7500000,   FALSE, 200100, 2504.3,  2772.9,  10.8, 2504.3,  2772.9,  10.8, 2506.3,  2772.9,  10.8),
(14, 'sa_main', 'ORG_PORT',       'Port Authority and Logistics',                  'PORT',   'STATE_AGENCY', TRUE, 17, 14, 10000000,  FALSE, 201100, 2746.1,  -2437.2, 13.6, 2746.1,  -2437.2, 13.6, 2748.1,  -2437.2, 13.6),
(15, 'sa_main', 'ORG_SAN_NEWS',   'San Andreas News Network',                      'NEWS',   'PRIVATE_CORP', TRUE, 1,  15, 2500000,   FALSE, 202100, 777.8,   -1330.2, 13.5, 777.8,   -1330.2, 13.5, 779.8,   -1330.2, 13.5),
(16, 'sa_main', 'ORG_GROVE',      'Grove Street Families',                         'GROVE',  'UNREGISTERED', TRUE, 0,  16, 0,         FALSE, 420100, 2495.3,  -1690.7, 14.8, 2495.3,  -1690.7, 14.8, 2497.3,  -1690.7, 14.8),
(17, 'sa_main', 'ORG_BALLAS',     'Ballas Gang',                                   'BALLAS', 'UNREGISTERED', TRUE, 0,  17, 0,         FALSE, 420200, 2000.2,  -1114.1, 27.1, 2000.2,  -1114.1, 27.1, 2002.2,  -1114.1, 27.1),
(18, 'sa_main', 'ORG_VAGOS',      'Los Santos Vagos',                              'VAGOS',  'UNREGISTERED', TRUE, 0,  18, 0,         FALSE, 420300, 2808.5,  -1176.9, 25.4, 2808.5,  -1176.9, 25.4, 2810.5,  -1176.9, 25.4),
(19, 'sa_main', 'ORG_AZTECAS',    'Varrios Los Aztecas',                           'AZTEC',  'UNREGISTERED', TRUE, 0,  19, 0,         FALSE, 420400, 1882.4,  -2023.7, 13.5, 1882.4,  -2023.7, 13.5, 1884.4,  -2023.7, 13.5),
(20, 'sa_main', 'ORG_TRIADS',     'San Fierro Triad Syndicate',                    'TRIAD',  'UNREGISTERED', TRUE, 0,  20, 0,         FALSE, 420500, -2172.6, 680.1,   55.2, -2172.6, 680.1,   55.2, -2170.6, 680.1,   55.2),
(21, 'sa_main', 'ORG_LV_MAFIA',   'Las Venturas Crime Family',                     'MAFIA',  'UNREGISTERED', TRUE, 0,  21, 0,         FALSE, 420600, 2196.4,  1677.1,  12.4, 2196.4,  1677.1,  12.4, 2198.4,  1677.1,  12.4)
ON CONFLICT (id) DO NOTHING;

SELECT setval(pg_get_serial_sequence('organizations', 'id'), GREATEST((SELECT MAX(id) FROM organizations), 21));

INSERT INTO organization_ranks (id, org_id, rank_order, title, salary_usd, permissions_mask) VALUES
(1,  1,  1, 'Executive Secretary',             800,  3),
(2,  1,  2, 'Tax Service Inspector',           1200, 7),
(3,  1,  3, 'State Federal Judge',             2200, 15),
(4,  1,  4, 'Lieutenant Governor',             3000, 31),
(5,  1,  5, 'Governor of San Andreas',         4500, 127),
(6,  2,  1, 'Academy Cadet',                   600,  3),
(7,  2,  2, 'Patrol Officer',                  1100, 7),
(8,  2,  3, 'Detective, Investigations Division', 1600, 7),
(9,  2,  4, 'Precinct Captain',                2400, 31),
(10, 2,  5, 'Chief of Los Santos Police',      3500, 127),
(11, 3,  1, 'Academy Cadet',                   600,  3),
(12, 3,  2, 'Patrol Officer',                  1100, 7),
(13, 3,  3, 'Port District Inspector',         1600, 7),
(14, 3,  4, 'Police Captain',                  2400, 31),
(15, 3,  5, 'Chief of San Fierro Police',      3500, 127),
(16, 4,  1, 'Academy Cadet',                   600,  3),
(17, 4,  2, 'Patrol Officer',                  1100, 7),
(18, 4,  3, 'Gaming Control Investigator',     1600, 7),
(19, 4,  4, 'Police Captain',                  2400, 31),
(20, 4,  5, 'Chief of Las Venturas Police',    3500, 127),
(21, 5,  1, 'Sheriff''s Department Intern',    600,  3),
(22, 5,  2, 'Deputy Sheriff',                  1100, 7),
(23, 5,  3, 'County Senior Ranger',            1600, 7),
(24, 5,  4, 'Undersheriff',                    2400, 31),
(25, 5,  5, 'Sheriff of San Andreas County',   3500, 127),
(26, 6,  1, 'Guardsman',                       700,  3),
(27, 6,  2, 'Motorized Infantry Sergeant',     1200, 7),
(28, 6,  3, 'Logistics Lieutenant',            1700, 7),
(29, 6,  4, 'Garrison Colonel',                2500, 31),
(30, 6,  5, 'National Guard General',          3600, 127),
(31, 7,  1, 'Coast Guard Seaman',              700,  3),
(32, 7,  2, 'Fleet Petty Officer',             1200, 7),
(33, 7,  3, 'Naval Aviation Lieutenant',       1700, 7),
(34, 7,  4, 'Captain First Rank',              2500, 31),
(35, 7,  5, 'Admiral of the San Fierro Fleet', 3600, 127),
(36, 8,  1, 'Perimeter Guard',                 750,  3),
(37, 8,  2, 'Missile Battalion Sergeant',      1300, 7),
(38, 8,  3, 'Classified Sector Officer',       1900, 7),
(39, 8,  4, 'Deputy Commander of Area 69',     2700, 31),
(40, 8,  5, 'Commander of Area 69',            3800, 127),
(41, 9,  1, 'FBI Junior Agent',                1200, 7),
(42, 9,  2, 'FBI Special Agent',               1800, 7),
(43, 9,  3, 'FBI Senior Investigator',         2400, 15),
(44, 9,  4, 'Deputy Office Director',          3200, 31),
(45, 9,  5, 'Director of the FBI Field Office',4200, 127),
(46, 10, 1, 'Station Analyst',                 1400, 7),
(47, 10, 2, 'CIA Operations Officer',          2000, 7),
(48, 10, 3, 'Foreign Operations Handler',      2700, 15),
(49, 10, 4, 'Deputy Station Chief',            3500, 31),
(50, 10, 5, 'CIA Station Chief',               4500, 127),
(51, 11, 1, 'Checkpoint Inspector',            700,  3),
(52, 11, 2, 'Customs Inspection Officer',      1150, 7),
(53, 11, 3, 'Immigration Investigator',        1600, 7),
(54, 11, 4, 'Border Sector Chief',             2300, 31),
(55, 11, 5, 'ICE Customs Commissioner',        3300, 127),
(56, 12, 1, 'Paramedic',                       700,  3),
(57, 12, 2, 'Critical Care Paramedic',         1150, 7),
(58, 12, 3, 'Trauma Surgeon',                  1750, 7),
(59, 12, 4, 'Department Head',                 2400, 31),
(60, 12, 5, 'EMS Chief Medical Officer',       3400, 127),
(61, 13, 1, 'Security Contract Recruit',       900,  3),
(62, 13, 2, 'Convoy Escort Operator',          1400, 7),
(63, 13, 3, 'Assault Team Leader',             2000, 7),
(64, 13, 4, 'Chief of Operations',             2800, 31),
(65, 13, 5, 'PMC Executive Director',          3800, 127),
(66, 14, 1, 'Dock Dispatcher',                 700,  3),
(67, 14, 2, 'Terminal Customs Logistician',    1100, 7),
(68, 14, 3, 'Senior Freight Inspector',        1600, 15),
(69, 14, 4, 'Deputy Port Director',            2300, 31),
(70, 14, 5, 'Port Director General',           3300, 127),
(71, 15, 1, 'Newsroom Intern',                 550,  3),
(72, 15, 2, 'Crime Reporter',                  950,  3),
(73, 15, 3, 'Live Broadcast Anchor',           1400, 7),
(74, 15, 4, 'Broadcast Editor-in-Chief',       2000, 31),
(75, 15, 5, 'SAN News Executive Producer',     2900, 127),
(76, 16, 1, 'Street Hustler',                  0,    1),
(77, 16, 2, 'Block Soldier',                   0,    3),
(78, 16, 3, 'Senior Gangster',                 0,    7),
(79, 16, 4, 'Neighborhood Right Hand',         0,    31),
(80, 16, 5, 'Leader of Grove Street Families', 0,    127),
(81, 17, 1, 'Corner Runner',                   0,    1),
(82, 17, 2, 'Block Shooter',                   0,    3),
(83, 17, 3, 'Corner Boss',                     0,    7),
(84, 17, 4, 'Idlewood Authority',              0,    31),
(85, 17, 5, 'Ballas Gang Leader',              0,    127),
(86, 18, 1, 'Barrio Rookie',                   0,    1),
(87, 18, 2, 'Street Soldier',                  0,    3),
(88, 18, 3, 'Arms Smuggler',                   0,    7),
(89, 18, 4, 'Cartel Advisor',                  0,    31),
(90, 18, 5, 'Padre of Los Santos Vagos',       0,    127),
(91, 19, 1, 'Junior Racer',                    0,    1),
(92, 19, 2, 'Little Mexico Soldier',           0,    3),
(93, 19, 3, 'Auto Syndicate Mechanic',         0,    7),
(94, 19, 4, 'Neighborhood Veteran',            0,    31),
(95, 19, 5, 'Jefe of Varrios Los Aztecas',     0,    127),
(96, 20, 1, 'Chinatown Street Fighter',        0,    1),
(97, 20, 2, 'Syndicate Enforcer',              0,    3),
(98, 20, 3, 'Red Pole',                        0,    7),
(99, 20, 4, 'Lodge Vanguard',                  0,    31),
(100,20, 5, 'Dragon Head of the Triads',       0,    127),
(101,21, 1, 'Family Associate',                0,    1),
(102,21, 2, 'Family Soldier',                  0,    3),
(103,21, 3, 'Caporegime',                      0,    7),
(104,21, 4, 'Consigliere',                     0,    31),
(105,21, 5, 'Don of the Crime Family',         0,    127)
ON CONFLICT (id) DO NOTHING;

SELECT setval(pg_get_serial_sequence('organization_ranks', 'id'), GREATEST((SELECT MAX(id) FROM organization_ranks), 105));

-- =============================================================================
--  6. REALM `sa_main`: 16 STARTING ENTERPRISES, WORK POINTS & MARKET ORDERS
-- =============================================================================

INSERT INTO enterprises (
    id, realm_id, name, enterprise_type, ownership, owner_char_id, owner_org_id,
    warehouse_storage_id, reserve_usd, wage_per_kg_usd,
    pos_x, pos_y, pos_z, auction_price_usd,
    work_mode, visual_preset_code, require_tool, work_duration_sec,
    yield_item_def_id, yield_min_g, yield_max_g, is_registered, marker_code
) VALUES
(1,  'sa_main', 'Hunter Quarry Iron Mine',       'MINE_ORE',    'STATE',   NULL, 1,    22, 1500000, 14, 595.4,   872.6,   -42.5, NULL,   'CARRY_PROP', 'PRESET_ORE_ROCK',        TRUE,  5, 77, 10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(2,  'sa_main', 'Octane Springs Oil Field',      'OIL_RIG',     'STATE',   NULL, 1,    23, 1500000, 16, 261.2,   1411.8,  10.6,  NULL,   'INVENTORY',  'PRESET_OIL_BARREL',      TRUE,  6, 76, 10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(3,  'sa_main', 'Angel Pine Logging Complex',    'SAWMILL',     'STATE',   NULL, 1,    24, 1000000, 12, -533.8,  -179.4,  78.4,  NULL,   'CARRY_PROP', 'PRESET_TIMBER_LOG',      TRUE,  5, 78, 10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(4,  'sa_main', 'Flint County Grain Farm',       'FARM',        'STATE',   NULL, 1,    25, 1000000, 10, -382.1,  -1426.3, 25.7,  NULL,   'CARRY_PROP', 'PRESET_HAY_CROP',        FALSE, 4, 80, 10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(5,  'sa_main', 'Green Palms Oil Refinery',      'REFINERY',    'STATE',   NULL, 1,    26, 2500000, 8,  248.4,   1396.2,  10.6,  NULL,   'NONE',       'PRESET_INDUSTRIAL_CRATE',FALSE, 5, 90, 10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(6,  'sa_main', 'Ocean Docks Steel Mill',        'METALLURGY',  'STATE',   NULL, 1,    27, 2500000, 10, 2180.5,  -2253.8, 13.5,  NULL,   'NONE',       'PRESET_INDUSTRIAL_CRATE',FALSE, 5, 82, 10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(7,  'sa_main', 'Easter Basin Assembly Plant',   'FACTORY',     'UNOWNED', NULL, NULL, 28, 1200000, 12, -1042.6, -664.2,  32.0,  850000, 'NONE',       'PRESET_INDUSTRIAL_CRATE',FALSE, 5, 0,  10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(8,  'sa_main', 'Idlewood 24/7 Supermarket',     'RETAIL_SHOP', 'UNOWNED', NULL, NULL, 29, 400000,  5,  1352.3,  -1759.2, 13.5,  250000, 'NONE',       'PRESET_INDUSTRIAL_CRATE',FALSE, 5, 0,  10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(9,  'sa_main', 'Juniper Hill 24/7 Supermarket', 'RETAIL_SHOP', 'UNOWNED', NULL, NULL, 30, 400000,  5,  -2442.6, 754.8,   35.2,  250000, 'NONE',       'PRESET_INDUSTRIAL_CRATE',FALSE, 5, 0,  10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(10, 'sa_main', 'Las Venturas Creek Trading House','RETAIL_SHOP','UNOWNED',NULL, NULL, 31, 400000,  5,  2194.2,  1991.0,  12.3,  275000, 'NONE',       'PRESET_INDUSTRIAL_CRATE',FALSE, 5, 0,  10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(11, 'sa_main', 'Idlewood Gas Station',          'GAS_STATION', 'UNOWNED', NULL, NULL, 32, 600000,  5,  1940.1,  -1772.9, 13.4,  350000, 'NONE',       'PRESET_OIL_BARREL',      FALSE, 5, 0,  10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(12, 'sa_main', 'Easter Basin Gas Station',      'GAS_STATION', 'UNOWNED', NULL, NULL, 33, 600000,  5,  -1676.3, 413.2,   7.2,   350000, 'NONE',       'PRESET_OIL_BARREL',      FALSE, 5, 0,  10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(13, 'sa_main', 'Emerald Isle Gas Station',      'GAS_STATION', 'UNOWNED', NULL, NULL, 34, 600000,  5,  2115.2,  920.1,   10.8,  375000, 'NONE',       'PRESET_OIL_BARREL',      FALSE, 5, 0,  10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(14, 'sa_main', 'East Los Santos Chop Shop',     'CHOP_SHOP',   'PRIVATE', NULL, 19,   35, 300000,  8,  2403.5,  -1406.2, 24.0,  NULL,   'NONE',       'PRESET_INDUSTRIAL_CRATE',FALSE, 5, 0,  10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(15, 'sa_main', 'Doherty Underground Garage',    'CHOP_SHOP',   'PRIVATE', NULL, 20,   36, 350000,  8,  -2051.8, 178.4,   28.8,  NULL,   'NONE',       'PRESET_INDUSTRIAL_CRATE',FALSE, 5, 0,  10, 20, TRUE, 'MARKER_DOLLAR_ICON'),
(16, 'sa_main', 'Redsands West Chop Shop',       'CHOP_SHOP',   'PRIVATE', NULL, 21,   37, 400000,  8,  1658.4,  2196.1,  10.8,  NULL,   'NONE',       'PRESET_INDUSTRIAL_CRATE',FALSE, 5, 0,  10, 20, TRUE, 'MARKER_DOLLAR_ICON')
ON CONFLICT (id) DO NOTHING;

SELECT setval(pg_get_serial_sequence('enterprises', 'id'), GREATEST((SELECT MAX(id) FROM enterprises), 16));

INSERT INTO enterprise_work_points (
    id, realm_id, enterprise_id, node_index, pos_x, pos_y, pos_z,
    interior_code, dimension_id, cooldown_sec, prop_code, output_item_id
) VALUES
(1, 'sa_main', 1, 1, 608.50,  868.20,  -42.96, 'EXT_WORLD', 0, 15, 'PROP_ORE_ROCK',   77),
(2, 'sa_main', 1, 2, 616.80,  879.40,  -42.96, 'EXT_WORLD', 0, 15, 'PROP_ORE_ROCK',   77),
(3, 'sa_main', 1, 3, 584.10,  859.30,  -42.50, 'EXT_WORLD', 0, 15, 'PROP_ORE_ROCK',   77),
(4, 'sa_main', 2, 1, 272.40,  1419.60, 10.58,  'EXT_WORLD', 0, 15, 'PROP_OIL_BARREL', 76),
(5, 'sa_main', 2, 2, 252.80,  1424.10, 10.58,  'EXT_WORLD', 0, 15, 'PROP_OIL_BARREL', 76),
(6, 'sa_main', 3, 1, -522.40, -187.10, 78.40,  'EXT_WORLD', 0, 15, 'PROP_TIMBER_LOG', 78),
(7, 'sa_main', 3, 2, -544.90, -191.60, 78.40,  'EXT_WORLD', 0, 15, 'PROP_TIMBER_LOG', 78),
(8, 'sa_main', 4, 1, -371.50, -1434.80,25.72,  'EXT_WORLD', 0, 15, 'PROP_HAY_BALE',   80),
(9, 'sa_main', 4, 2, -393.20, -1438.10,25.72,  'EXT_WORLD', 0, 15, 'PROP_HAY_BALE',   80)
ON CONFLICT (id) DO NOTHING;

SELECT setval(pg_get_serial_sequence('enterprise_work_points', 'id'), GREATEST((SELECT MAX(id) FROM enterprise_work_points), 9));

INSERT INTO enterprise_market_orders (
    id, enterprise_id, order_type, item_def_id, price_per_unit_usd, target_amount, fulfilled_amount
) VALUES
(1,  5,  'BUY_RAW',      76, 20,  5000, 0),
(2,  6,  'BUY_RAW',      77, 18,  5000, 0),
(3,  6,  'BUY_RAW',      76, 20,  2000, 0),
(4,  7,  'BUY_RAW',      82, 48,  3000, 0),
(5,  7,  'BUY_RAW',      86, 36,  2000, 0),
(6,  7,  'BUY_RAW',      88, 22,  2000, 0),
(7,  11, 'BUY_RAW',      90, 28,  4000, 0),
(8,  12, 'BUY_RAW',      90, 28,  4000, 0),
(9,  13, 'BUY_RAW',      90, 28,  4000, 0),
(10, 5,  'SELL_PRODUCT', 90, 32,  5000, 0),
(11, 5,  'SELL_PRODUCT', 86, 40,  2000, 0),
(12, 6,  'SELL_PRODUCT', 82, 52,  3000, 0),
(13, 6,  'SELL_PRODUCT', 83, 30,  2000, 0),
(14, 6,  'SELL_PRODUCT', 84, 24,  2000, 0),
(15, 8,  'SELL_PRODUCT', 61, 15,  500,  0),
(16, 8,  'SELL_PRODUCT', 63, 25,  500,  0),
(17, 8,  'SELL_PRODUCT', 58, 30,  300,  0),
(18, 8,  'SELL_PRODUCT', 41, 180, 100,  0)
ON CONFLICT (id) DO NOTHING;

SELECT setval(pg_get_serial_sequence('enterprise_market_orders', 'id'), GREATEST((SELECT MAX(id) FROM enterprise_market_orders), 18));

-- =============================================================================
--  7. REALM `sa_main`: GLOBAL PORT MARKET QUOTES (`port_market_quotes`)
-- =============================================================================

INSERT INTO port_market_quotes (
    realm_id, port_id, item_def_id, ref_price_usd, current_stock, target_stock, spread_percent
) VALUES
-- Port 1: Los Santos (Ocean Docks)
('sa_main', 1, 76,  22,   12000, 10000, 0.12),
('sa_main', 1, 77,  20,   10000, 10000, 0.12),
('sa_main', 1, 78,  16,   10000, 10000, 0.12),
('sa_main', 1, 79,  8,    15000, 15000, 0.12),
('sa_main', 1, 80,  14,   12000, 10000, 0.12),
('sa_main', 1, 81,  45,   6000,  8000,  0.12),
('sa_main', 1, 82,  55,   8000,  10000, 0.12),
('sa_main', 1, 83,  32,   6000,  6000,  0.12),
('sa_main', 1, 84,  26,   6000,  6000,  0.12),
('sa_main', 1, 85,  12,   10000, 10000, 0.12),
('sa_main', 1, 86,  42,   9000,  10000, 0.12),
('sa_main', 1, 87,  68,   4000,  5000,  0.12),
('sa_main', 1, 88,  25,   8000,  8000,  0.12),
('sa_main', 1, 89,  28,   7500,  8000,  0.12),
('sa_main', 1, 90,  34,   15000, 15000, 0.12),
('sa_main', 1, 48,  650,  1000,  1000,  0.12),
('sa_main', 1, 56,  120,  2000,  2000,  0.12),
('sa_main', 1, 62,  45,   5000,  5000,  0.12),
('sa_main', 1, 92,  3,    15000, 15000, 0.12),
('sa_main', 1, 94,  6,    8000,  8000,  0.12),
('sa_main', 1, 97,  5,    12000, 12000, 0.12),
('sa_main', 1, 103, 40,   3000,  3000,  0.12),
('sa_main', 1, 110, 420,  1000,  1000,  0.12),

-- Port 2: San Fierro (Easter Basin)
('sa_main', 2, 76,  24,   9000,  10000, 0.12),
('sa_main', 2, 77,  19,   11000, 10000, 0.12),
('sa_main', 2, 78,  15,   12000, 10000, 0.12),
('sa_main', 2, 79,  8,    15000, 15000, 0.12),
('sa_main', 2, 80,  16,   9000,  10000, 0.12),
('sa_main', 2, 81,  40,   9000,  8000,  0.12),
('sa_main', 2, 82,  54,   10000, 10000, 0.12),
('sa_main', 2, 83,  30,   7000,  6000,  0.12),
('sa_main', 2, 84,  24,   7500,  6000,  0.12),
('sa_main', 2, 85,  12,   10000, 10000, 0.12),
('sa_main', 2, 86,  38,   11000, 10000, 0.12),
('sa_main', 2, 87,  65,   5000,  5000,  0.12),
('sa_main', 2, 88,  24,   9000,  8000,  0.12),
('sa_main', 2, 89,  26,   9000,  8000,  0.12),
('sa_main', 2, 90,  36,   13000, 15000, 0.12),
('sa_main', 2, 50,  280,  1500,  1500,  0.12),
('sa_main', 2, 53,  220,  1500,  1500,  0.12),
('sa_main', 2, 55,  340,  800,   1000,  0.12),
('sa_main', 2, 95,  5,    12000, 12000, 0.12),
('sa_main', 2, 96,  6,    12000, 12000, 0.12),
('sa_main', 2, 104, 320,  800,   800,   0.12),
('sa_main', 2, 105, 450,  800,   800,   0.12),
('sa_main', 2, 114, 140,  3000,  3000,  0.12),

-- Port 3: Las Venturas Freight Hub
('sa_main', 3, 76,  20,   14000, 10000, 0.12),
('sa_main', 3, 77,  18,   14000, 10000, 0.12),
('sa_main', 3, 78,  19,   7000,  10000, 0.12),
('sa_main', 3, 79,  10,   10000, 15000, 0.12),
('sa_main', 3, 80,  17,   8000,  10000, 0.12),
('sa_main', 3, 81,  44,   7000,  8000,  0.12),
('sa_main', 3, 82,  58,   7500,  10000, 0.12),
('sa_main', 3, 83,  34,   5500,  6000,  0.12),
('sa_main', 3, 84,  28,   5500,  6000,  0.12),
('sa_main', 3, 85,  13,   9000,  10000, 0.12),
('sa_main', 3, 86,  40,   10000, 10000, 0.12),
('sa_main', 3, 87,  70,   4500,  5000,  0.12),
('sa_main', 3, 88,  28,   6500,  8000,  0.12),
('sa_main', 3, 89,  30,   7000,  8000,  0.12),
('sa_main', 3, 90,  32,   16000, 15000, 0.12),
('sa_main', 3, 46,  260,  1200,  1200,  0.12),
('sa_main', 3, 54,  150,  1500,  1500,  0.12),
('sa_main', 3, 64,  40,   3000,  3000,  0.12),
('sa_main', 3, 93,  7,    8000,  8000,  0.12),
('sa_main', 3, 98,  9,    8000,  8000,  0.12),
('sa_main', 3, 111, 850,  800,   800,   0.12),
('sa_main', 3, 112, 1650, 500,   500,   0.12),
('sa_main', 3, 113, 380,  1000,  1000,  0.12)
ON CONFLICT (realm_id, port_id, item_def_id) DO UPDATE SET
    ref_price_usd = EXCLUDED.ref_price_usd,
    target_stock = EXCLUDED.target_stock;

-- =============================================================================
--  8. INITIAL SEED MONEY, FACTION ARMORIES & ENTERPRISE WAREHOUSE STOCKS
-- =============================================================================

INSERT INTO storage_items (storage_id, item_def_id, amount, durability, ammo_count, nested_storage_id, meta) VALUES
-- 1. Government Treasury Seed Money & Blank Documents
(1,  73,  10000, 100.0, 0,   NULL, '{"currency":"USD","is_dirty":false,"tag":"FEDERAL_RESERVE_SEED_USD"}'::jsonb),
(1,  68,  100,   100.0, 0,   NULL, '{"tag":"GOV_BLANK_PASSPORT"}'::jsonb),
(1,  69,  100,   100.0, 0,   NULL, '{"tag":"GOV_BLANK_WEAPON_LIC"}'::jsonb),

-- 2..5. LSPD, SFPD, LVPD, SASD Armories
(2,  23,  10,    100.0, 180, NULL, '{"serial":100001,"tag":"LSPD_ARMORY_M4"}'::jsonb),
(2,  13,  15,    100.0, 60,  NULL, '{"serial":100002,"tag":"LSPD_ARMORY_9MM"}'::jsonb),
(2,  40,  20,    100.0, 0,   NULL, '{"tag":"LSPD_ARMORY_VEST"}'::jsonb),
(2,  44,  10,    100.0, 0,   NULL, '{"tag":"LSPD_ARMORY_CUFFS"}'::jsonb),
(2,  92,  1800,  100.0, 0,   NULL, '{"tag":"LSPD_AMMO_9X19"}'::jsonb),
(2,  97,  2400,  100.0, 0,   NULL, '{"tag":"LSPD_AMMO_556"}'::jsonb),
(2,  94,  600,   100.0, 0,   NULL, '{"tag":"LSPD_AMMO_12G"}'::jsonb),
(2,  110, 15,    100.0, 0,   NULL, '{"tag":"LSPD_VEST_CLASS_II"}'::jsonb),
(2,  111, 15,    100.0, 0,   NULL, '{"tag":"LSPD_VEST_CLASS_IIIA"}'::jsonb),
(2,  113, 15,    100.0, 0,   NULL, '{"tag":"LSPD_BALLISTIC_HELMET"}'::jsonb),
(2,  103, 30,    100.0, 0,   NULL, '{"tag":"LSPD_WEAPON_OIL"}'::jsonb),

(3,  23,  10,    100.0, 180, NULL, '{"serial":200001,"tag":"SFPD_ARMORY_M4"}'::jsonb),
(3,  13,  15,    100.0, 60,  NULL, '{"serial":200002,"tag":"SFPD_ARMORY_9MM"}'::jsonb),
(3,  40,  20,    100.0, 0,   NULL, '{"tag":"SFPD_ARMORY_VEST"}'::jsonb),
(3,  92,  1800,  100.0, 0,   NULL, '{"tag":"SFPD_AMMO_9X19"}'::jsonb),
(3,  97,  2400,  100.0, 0,   NULL, '{"tag":"SFPD_AMMO_556"}'::jsonb),
(3,  111, 15,    100.0, 0,   NULL, '{"tag":"SFPD_VEST_CLASS_IIIA"}'::jsonb),
(3,  113, 15,    100.0, 0,   NULL, '{"tag":"SFPD_BALLISTIC_HELMET"}'::jsonb),

(4,  23,  10,    100.0, 180, NULL, '{"serial":300001,"tag":"LVPD_ARMORY_M4"}'::jsonb),
(4,  13,  15,    100.0, 60,  NULL, '{"serial":300002,"tag":"LVPD_ARMORY_9MM"}'::jsonb),
(4,  40,  20,    100.0, 0,   NULL, '{"tag":"LVPD_ARMORY_VEST"}'::jsonb),
(4,  92,  1800,  100.0, 0,   NULL, '{"tag":"LVPD_AMMO_9X19"}'::jsonb),
(4,  97,  2400,  100.0, 0,   NULL, '{"tag":"LVPD_AMMO_556"}'::jsonb),
(4,  111, 15,    100.0, 0,   NULL, '{"tag":"LVPD_VEST_CLASS_IIIA"}'::jsonb),
(4,  113, 15,    100.0, 0,   NULL, '{"tag":"LVPD_BALLISTIC_HELMET"}'::jsonb),

(5,  16,  10,    100.0, 40,  NULL, '{"serial":400001,"tag":"SASD_ARMORY_SHOTGUN"}'::jsonb),
(5,  13,  15,    100.0, 60,  NULL, '{"serial":400002,"tag":"SASD_ARMORY_9MM"}'::jsonb),
(5,  40,  20,    100.0, 0,   NULL, '{"tag":"SASD_ARMORY_VEST"}'::jsonb),
(5,  92,  1500,  100.0, 0,   NULL, '{"tag":"SASD_AMMO_9X19"}'::jsonb),
(5,  94,  800,   100.0, 0,   NULL, '{"tag":"SASD_AMMO_12G"}'::jsonb),
(5,  98,  600,   100.0, 0,   NULL, '{"tag":"SASD_AMMO_762X51"}'::jsonb),
(5,  111, 15,    100.0, 0,   NULL, '{"tag":"SASD_VEST_CLASS_IIIA"}'::jsonb),
(5,  113, 15,    100.0, 0,   NULL, '{"tag":"SASD_BALLISTIC_HELMET"}'::jsonb),

-- 6..11, 13. Military, FBI, CIA, ICE, PMC
(6,  23,  25,    100.0, 240, NULL, '{"serial":500001,"tag":"LSA_ARMORY_M4"}'::jsonb),
(6,  97,  6000,  100.0, 0,   NULL, '{"tag":"LSA_AMMO_556"}'::jsonb),
(6,  98,  2000,  100.0, 0,   NULL, '{"tag":"LSA_AMMO_762X51"}'::jsonb),
(6,  112, 20,    100.0, 0,   NULL, '{"tag":"LSA_ARMOR_CLASS_IV"}'::jsonb),
(6,  113, 25,    100.0, 0,   NULL, '{"tag":"LSA_BALLISTIC_HELMET"}'::jsonb),
(6,  105, 10,    100.0, 0,   NULL, '{"tag":"LSA_ACOG_SCOPES"}'::jsonb),

(7,  23,  25,    100.0, 240, NULL, '{"serial":600001,"tag":"SFA_ARMORY_M4"}'::jsonb),
(7,  97,  6000,  100.0, 0,   NULL, '{"tag":"SFA_AMMO_556"}'::jsonb),
(7,  112, 20,    100.0, 0,   NULL, '{"tag":"SFA_ARMOR_CLASS_IV"}'::jsonb),
(7,  113, 25,    100.0, 0,   NULL, '{"tag":"SFA_BALLISTIC_HELMET"}'::jsonb),

(8,  23,  30,    100.0, 240, NULL, '{"serial":700001,"tag":"LVA_ARMORY_M4"}'::jsonb),
(8,  97,  8000,  100.0, 0,   NULL, '{"tag":"LVA_AMMO_556"}'::jsonb),
(8,  98,  3000,  100.0, 0,   NULL, '{"tag":"LVA_AMMO_762X51"}'::jsonb),
(8,  99,  20,    100.0, 0,   NULL, '{"tag":"LVA_PG7V_ROCKETS"}'::jsonb),
(8,  100, 15,    100.0, 0,   NULL, '{"tag":"LVA_FIM92_MISSILES"}'::jsonb),
(8,  112, 30,    100.0, 0,   NULL, '{"tag":"LVA_ARMOR_CLASS_IV"}'::jsonb),
(8,  113, 30,    100.0, 0,   NULL, '{"tag":"LVA_BALLISTIC_HELMET"}'::jsonb),

(9,  21,  15,    100.0, 150, NULL, '{"serial":800001,"tag":"FBI_ARMORY_MP5"}'::jsonb),
(9,  55,  10,    100.0, 0,   NULL, '{"tag":"FBI_FORENSICS_KIT"}'::jsonb),
(9,  92,  3000,  100.0, 0,   NULL, '{"tag":"FBI_AMMO_9X19"}'::jsonb),
(9,  97,  3000,  100.0, 0,   NULL, '{"tag":"FBI_AMMO_556"}'::jsonb),
(9,  104, 15,    100.0, 0,   NULL, '{"tag":"FBI_SUPPRESSORS"}'::jsonb),
(9,  105, 10,    100.0, 0,   NULL, '{"tag":"FBI_OPTICAL_SCOPES"}'::jsonb),
(9,  111, 20,    100.0, 0,   NULL, '{"tag":"FBI_VEST_CLASS_IIIA"}'::jsonb),
(9,  112, 10,    100.0, 0,   NULL, '{"tag":"FBI_ARMOR_CLASS_IV"}'::jsonb),
(9,  113, 20,    100.0, 0,   NULL, '{"tag":"FBI_BALLISTIC_HELMET"}'::jsonb),

(10, 14,  15,    100.0, 60,  NULL, '{"serial":900001,"tag":"CIA_SILENCED_9MM"}'::jsonb),
(10, 92,  2400,  100.0, 0,   NULL, '{"tag":"CIA_AMMO_9X19"}'::jsonb),
(10, 95,  2400,  100.0, 0,   NULL, '{"tag":"CIA_AMMO_545X39"}'::jsonb),
(10, 102, 10,    100.0, 0,   NULL, '{"serial":900102,"tag":"CIA_AK74_RIFLES"}'::jsonb),
(10, 104, 20,    100.0, 0,   NULL, '{"tag":"CIA_SUPPRESSORS"}'::jsonb),
(10, 110, 20,    100.0, 0,   NULL, '{"tag":"CIA_CONCEALED_KEVLAR"}'::jsonb),

(11, 21,  10,    100.0, 120, NULL, '{"serial":910001,"tag":"ICE_ARMORY_MP5"}'::jsonb),

(12, 56,  50,    100.0, 0,   NULL, '{"tag":"EMS_MEDKITS"}'::jsonb),
(12, 57,  15,    100.0, 0,   NULL, '{"tag":"EMS_SURGICAL_KITS"}'::jsonb),
(12, 58,  100,   100.0, 0,   NULL, '{"tag":"EMS_BANDAGES"}'::jsonb),
(12, 59,  50,    100.0, 0,   NULL, '{"tag":"EMS_TOURNIQUETS"}'::jsonb),
(12, 60,  50,    100.0, 0,   NULL, '{"tag":"EMS_MORPHINE"}'::jsonb),

(13, 97,  4000,  100.0, 0,   NULL, '{"tag":"PMC_AMMO_556"}'::jsonb),
(13, 95,  2400,  100.0, 0,   NULL, '{"tag":"PMC_AMMO_545"}'::jsonb),
(13, 102, 10,    100.0, 0,   NULL, '{"serial":930102,"tag":"PMC_AK74_RIFLES"}'::jsonb),
(13, 111, 20,    100.0, 0,   NULL, '{"tag":"PMC_VEST_CLASS_IIIA"}'::jsonb),
(13, 112, 15,    100.0, 0,   NULL, '{"tag":"PMC_ARMOR_CLASS_IV"}'::jsonb),
(13, 113, 20,    100.0, 0,   NULL, '{"tag":"PMC_BALLISTIC_HELMET"}'::jsonb),

-- 16..21. Criminal Syndicate Vaults
(16, 73,  50,    100.0, 0,   NULL, '{"currency":"USD","is_dirty":true,"tag":"GROVE_STASH_CASH"}'::jsonb),
(17, 73,  50,    100.0, 0,   NULL, '{"currency":"USD","is_dirty":true,"tag":"BALLAS_STASH_CASH"}'::jsonb),
(18, 73,  50,    100.0, 0,   NULL, '{"currency":"USD","is_dirty":true,"tag":"VAGOS_STASH_CASH"}'::jsonb),
(19, 73,  50,    100.0, 0,   NULL, '{"currency":"USD","is_dirty":true,"tag":"AZTECAS_STASH_CASH"}'::jsonb),
(20, 73,  100,   100.0, 0,   NULL, '{"currency":"CNY","is_dirty":true,"tag":"TRIADS_STASH_CNY"}'::jsonb),
(21, 73,  120,   100.0, 0,   NULL, '{"currency":"USD","is_dirty":true,"tag":"LV_MAFIA_STASH_USD"}'::jsonb),

-- 22..34. Initial Enterprise Warehouse Stocks
(22, 77,  1500,  100.0, 0,   NULL, '{"tag":"INITIAL_IRON_ORE"}'::jsonb),
(23, 76,  1500,  100.0, 0,   NULL, '{"tag":"INITIAL_CRUDE_OIL"}'::jsonb),
(24, 78,  1200,  100.0, 0,   NULL, '{"tag":"INITIAL_WOOD_LOGS"}'::jsonb),
(25, 80,  1200,  100.0, 0,   NULL, '{"tag":"INITIAL_GRAIN_FLOUR"}'::jsonb),
(26, 90,  2500,  100.0, 0,   NULL, '{"tag":"INITIAL_REFINED_FUEL"}'::jsonb),
(26, 86,  800,   100.0, 0,   NULL, '{"tag":"INITIAL_PLASTIC"}'::jsonb),
(27, 82,  1200,  100.0, 0,   NULL, '{"tag":"INITIAL_STEEL_SHEETS"}'::jsonb),
(27, 83,  600,   100.0, 0,   NULL, '{"tag":"INITIAL_SPRINGS"}'::jsonb),
(27, 84,  600,   100.0, 0,   NULL, '{"tag":"INITIAL_BEARINGS"}'::jsonb),
(29, 61,  200,   100.0, 0,   NULL, '{"tag":"SHOP_LS_WATER"}'::jsonb),
(29, 63,  200,   100.0, 0,   NULL, '{"tag":"SHOP_LS_BURGERS"}'::jsonb),
(29, 58,  100,   100.0, 0,   NULL, '{"tag":"SHOP_LS_BANDAGES"}'::jsonb),
(30, 61,  200,   100.0, 0,   NULL, '{"tag":"SHOP_SF_WATER"}'::jsonb),
(30, 63,  200,   100.0, 0,   NULL, '{"tag":"SHOP_SF_BURGERS"}'::jsonb),
(31, 61,  200,   100.0, 0,   NULL, '{"tag":"SHOP_LV_WATER"}'::jsonb),
(31, 63,  200,   100.0, 0,   NULL, '{"tag":"SHOP_LV_BURGERS"}'::jsonb),
(32, 90,  5000,  100.0, 0,   NULL, '{"tag":"GAS_LS_FUEL_RESERVE"}'::jsonb),
(33, 90,  5000,  100.0, 0,   NULL, '{"tag":"GAS_SF_FUEL_RESERVE"}'::jsonb),
(34, 90,  5000,  100.0, 0,   NULL, '{"tag":"GAS_LV_FUEL_RESERVE"}'::jsonb);

INSERT INTO audit_logs (
    realm_id, actor_char_id, action_type, source_entity, target_entity,
    item_def_id, amount, details, meta
) VALUES (
    'sa_main', NULL, 'SEED_GENESIS', 'SYSTEM_TREASURY', 'ORG_1_GOVERNMENT',
    73, 100000000, 'Initial seeding of the state reserve (Seed Money) during PostgreSQL deployment',
    '{"genesis":true,"realm":"sa_main"}'::jsonb
);

-- =============================================================================
--  9. DEFAULT REAL ESTATE PROPERTIES & PROPERTY STASH STORAGES (38..49)
-- =============================================================================

INSERT INTO storages (id, realm_id, storage_type, owner_id, max_weight_g, max_volume_ml, is_locked, lock_level) VALUES
(38, 'sa_main', 'PROPERTY_STASH', 1,  80000,  100000, TRUE, 1),
(39, 'sa_main', 'PROPERTY_STASH', 2,  100000, 120000, TRUE, 1),
(40, 'sa_main', 'PROPERTY_STASH', 3,  180000, 220000, TRUE, 2),
(41, 'sa_main', 'PROPERTY_STASH', 4,  250000, 300000, TRUE, 3),
(42, 'sa_main', 'PROPERTY_STASH', 5,  500000, 600000, TRUE, 4),
(43, 'sa_main', 'PROPERTY_STASH', 6,  240000, 280000, TRUE, 3),
(44, 'sa_main', 'PROPERTY_STASH', 7,  300000, 350000, TRUE, 3),
(45, 'sa_main', 'PROPERTY_STASH', 8,  450000, 520000, TRUE, 4),
(46, 'sa_main', 'PROPERTY_STASH', 9,  200000, 250000, TRUE, 2),
(47, 'sa_main', 'PROPERTY_STASH', 10, 500000, 600000, TRUE, 5),
(48, 'sa_main', 'PROPERTY_STASH', 11, 200000, 250000, TRUE, 2),
(49, 'sa_main', 'PROPERTY_STASH', 12, 120000, 150000, TRUE, 1)
ON CONFLICT (id) DO NOTHING;

SELECT setval('storages_id_seq', GREATEST((SELECT COALESCE(MAX(id), 49) FROM storages), 49), true);

INSERT INTO properties (
    id, realm_id, name, prop_type, ownership, owner_char_id, owner_org_id,
    interior_preset_code, purchase_price_usd, rent_per_day_usd, utility_debt_usd,
    utilities_active, lock_level, is_locked, storage_id, garage_capacity,
    ext_x, ext_y, ext_z, int_x, int_y, int_z, interior_code, dimension_id,
    garage_x, garage_y, garage_z, garage_a
) VALUES
(1,  'sa_main', 'Ganton Trailer #101',          'TRAILER',   'STATE_FOR_RENT', NULL, NULL, 'INT_TRAILER_BASIC',     15000,  75,   0, TRUE, 1, TRUE, 38, 1,  2451.80, -1690.20, 13.55, 244.41, 305.03,  999.15,  'INT_TRAILER_BASIC',     10001,  2448.00, -1685.00, 13.50, 90.0),
(2,  'sa_main', 'Idlewood Motel Suite #204',    'APARTMENT', 'STATE_FOR_RENT', NULL, NULL, 'INT_TRAILER_BASIC',     22000,  110,  0, TRUE, 1, TRUE, 39, 0,  1968.40, -1754.10, 13.55, 244.41, 305.03,  999.15,  'INT_TRAILER_BASIC',     10002,  0.0,     0.0,      0.0,   0.0),
(3,  'sa_main', 'Jefferson Family House #12',   'HOUSE',     'STATE_FOR_SALE', NULL, NULL, 'INT_APT_LOW',           65000,  180,  0, TRUE, 2, TRUE, 40, 2,  2144.20, -1181.50, 23.99, 2233.69,-1115.26,1050.88, 'INT_APT_LOW',           10003,  2149.00, -1181.50, 23.90, 0.0),
(4,  'sa_main', 'Marina Canal Apartment #8',    'APARTMENT', 'STATE_FOR_SALE', NULL, NULL, 'INT_HOUSE_SUBURBAN',    95000,  260,  0, TRUE, 3, TRUE, 41, 1,  836.50,  -1595.40, 13.55, 2365.22,-1135.59,1050.88, 'INT_HOUSE_SUBURBAN',    10004,  840.00,  -1595.40, 13.50, 180.0),
(5,  'sa_main', 'Vinewood Hills Villa #1',      'MANSION',   'STATE_FOR_SALE', NULL, NULL, 'INT_MANSION_MADD_DOGG', 480000, 950,  0, TRUE, 4, TRUE, 42, 4,  1298.80, -798.50,  84.14, 1260.63,-785.37, 1091.91, 'INT_MANSION_MADD_DOGG', 10005,  1288.00, -798.50,  84.00, 180.0),
(6,  'sa_main', 'Hashbury Victorian House #4',  'HOUSE',     'STATE_FOR_SALE', NULL, NULL, 'INT_HOUSE_VICTORIAN',   115000, 300,  0, TRUE, 3, TRUE, 43, 2, -2455.20, -135.80,  26.15, 2365.22,-1135.59,1050.88, 'INT_HOUSE_VICTORIAN',   10006, -2450.00, -135.80,  26.10, 90.0),
(7,  'sa_main', 'Queens Executive Loft #14',    'APARTMENT', 'STATE_FOR_SALE', NULL, NULL, 'INT_APT_LUXURY',        165000, 420,  0, TRUE, 3, TRUE, 44, 2, -2520.40,  725.10,  27.95, 225.75, 1021.45, 1084.02, 'INT_APT_LUXURY',        10007, -2515.00,  725.10,  27.90, 0.0),
(8,  'sa_main', 'Paradiso Bay Residence #2',    'MANSION',   'STATE_FOR_SALE', NULL, NULL, 'INT_APT_LUXURY',        340000, 720,  0, TRUE, 4, TRUE, 45, 3, -2672.10,  1268.40, 55.95, 225.75, 1021.45, 1084.02, 'INT_APT_LUXURY',        10008, -2665.00,  1268.40, 55.90, 270.0),
(9,  'sa_main', 'Redsands West Ranch #19',      'HOUSE',     'STATE_FOR_SALE', NULL, NULL, 'INT_APT_LOW',           88000,  220,  0, TRUE, 2, TRUE, 46, 2,  1412.60,  1985.30, 10.82, 2233.69,-1115.26,1050.88, 'INT_APT_LOW',           10009,  1418.00,  1985.30, 10.80, 180.0),
(10, 'sa_main', 'Prickle Pine Penthouse #3',    'MANSION',   'STATE_FOR_SALE', NULL, NULL, 'INT_MANSION_EXECUTIVE', 520000, 1100, 0, TRUE, 5, TRUE, 47, 4,  1965.40,  2722.10, 10.82, 2324.42,-1149.55,1050.71, 'INT_MANSION_EXECUTIVE', 10010,  1972.00,  2722.10, 10.80, 90.0),
(11, 'sa_main', 'Palomino Creek Cottage #7',    'HOUSE',     'STATE_FOR_SALE', NULL, NULL, 'INT_HOUSE_SUBURBAN',    76000,  195,  0, TRUE, 2, TRUE, 48, 2,  2332.10,  75.20,   26.48, 2365.22,-1135.59,1050.88, 'INT_HOUSE_SUBURBAN',    10011,  2338.00,  75.20,   26.45, 0.0),
(12, 'sa_main', 'Angel Pine Woods Cabin #5',    'TRAILER',   'STATE_FOR_RENT', NULL, NULL, 'INT_TRAILER_BASIC',     28000,  95,   0, TRUE, 1, TRUE, 49, 1, -2162.40, -2385.10, 30.62, 244.41, 305.03,  999.15,  'INT_TRAILER_BASIC',     10012, -2156.00, -2385.10, 30.60, 180.0)
ON CONFLICT (id) DO NOTHING;

SELECT setval('properties_id_seq', GREATEST((SELECT COALESCE(MAX(id), 12) FROM properties), 12), true);

COMMIT;

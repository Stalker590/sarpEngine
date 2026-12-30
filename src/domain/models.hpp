#pragma once

#include <json/json.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sarp::domain
{

constexpr int32_t kMaxNestingDepth = 2;
constexpr int64_t kDefaultLayer1MaxWeightG = 35000;
constexpr int64_t kDefaultLayer1MaxVolumeMl = 40000;
constexpr int64_t kDefaultLayer2MaxWeightG = 5000;
constexpr int64_t kDefaultLayer2MaxVolumeMl = 5000;
constexpr int32_t kWarrantDecaySeconds = 3600;
constexpr int32_t kLevelUpSeconds = 36000; // 10 hours of active play = +1 Level (+1 Year of age)

// Role Perk Bitmask
enum RolePerkFlags : uint64_t
{
    PERK_NONE               = 0ULL,
    PERK_NO_POISON          = (1ULL << 0),  // #1 The Gutter Rat: immunity to food poisoning, -60% drain
    PERK_DRUG_BOOST         = (1ULL << 1),  // #2 The Tweaker: 2.5x drug duration, +35 HP heal
    PERK_DOUBLE_LAYER2      = (1ULL << 2),  // #3 The Streetwalker: 2x Layer 2 capacity
    PERK_NO_WEAPON_LIC      = (1ULL << 3),  // #4 The Unhinged Psycho: pain shock immunity, weapon lic ban
    PERK_TAX_DISCOUNT_20    = (1ULL << 4),  // #5 The Average Joe: -20% taxes/fees, +20% state job wages
    PERK_RIFLE_WEAR_REDUCE  = (1ULL << 5),  // #6 The Shell-Shocked Veteran: -30% rifle durability wear
    PERK_FAST_DEMOLITION    = (1ULL << 6),  // #7 The Desert Radical: rapid explosive rigging
    PERK_SPEED_BONUS_10     = (1ULL << 7),  // #8 The Grease Monkey: +10 km/h vehicle top speed, 2x repair
    PERK_LOCKPICK_BONUS_35  = (1ULL << 8),  // #9 The Hoodlum: +35% lockpick success chance
    PERK_CORP_DISCOUNT_25   = (1ULL << 9),  // #10 The Oligarch Exile: -25% enterprise/org registration fee
    PERK_COP_SENSE          = (1ULL << 10), // #11 The Burned Detective: passive forensic evidence detection
    PERK_FAST_REVIVE        = (1ULL << 11), // #12 The Disbarred Surgeon: 2x faster revive to 50 HP
    PERK_PORT_SMUGGLER      = (1ULL << 12), // #13 The Dock Rat: +20% contraband discovery at ports
    PERK_TRUCKER_BONUS_20   = (1ULL << 13), // #14 The Long-Haul Trucker: +20% logistics payout, -15% fuel burn
    PERK_CHEM_YIELD_40      = (1ULL << 14), // #15 The Trailer Park Chemist: +40% chemical/lab synthesis yield
    PERK_GUNRUNNER_STEEL_25 = (1ULL << 15), // #16 The Gunrunner: -25% steel usage, field firearm repair
    PERK_NO_BIKE_FALL       = (1ULL << 16), // #17 The 1% Outlaw Biker: cannot be knocked off motorcycles
    PERK_STEALTH_RADAR_50   = (1ULL << 17), // #18 The Smuggler Pilot: -50% air radar detection range
    PERK_FOREST_YIELD_20    = (1ULL << 18), // #19 The Swamp Redneck: +20% rural/forest yield, -30% rural stamina drain
    PERK_MINER_YIELD_35     = (1ULL << 19), // #20 The Coal Miner: +35% ore/timber yield, +15 kg carry limit
    PERK_HIGH_METABOLISM    = (1ULL << 20), // #21 The Steroid Gym-Bro: +25 kg carry limit, 1.5x hunger/thirst drain
    PERK_SILENT_PICKPOCKET  = (1ULL << 21), // #22 The Street Urchin: silent pickpocket bonus
    PERK_NO_BANK_ACCOUNT    = (1ULL << 22), // #23 The Doomsday Cultist: -50% burn damage, prohibited from banking
    PERK_SWAT_DOOR_BREACH   = (1ULL << 23), // #24 The Ex-SWAT Breacher: +20% armor durability, 1-kick door breach
    PERK_VIP_LENIENCY       = (1ULL << 24)  // #25 The Spoiled Trust-Fund Kid: 50% sentence reduction up to Wanted 10
};

// Organization Statutory Charter Flags
enum OrgCharterFlags : uint32_t
{
    FLAG_CAN_BANK            = 0x01,
    FLAG_LEGAL_HEAVY_WEAPONS = 0x02,
    FLAG_ISSUE_WARRANTS      = 0x04,
    FLAG_WIRETAP             = 0x08,
    FLAG_BORDER_CONTROL      = 0x10,
    FLAG_EXTRALEGAL_OPS      = 0x20
};

// Organization Rank RBAC Permission Flags
enum OrgRankPermissionFlags : uint64_t
{
    ORG_PERM_RADIO         = (1ULL << 0), // 1
    ORG_PERM_FLEET         = (1ULL << 1), // 2
    ORG_PERM_ARMORY        = (1ULL << 2), // 4
    ORG_PERM_HIRE_FIRE     = (1ULL << 3), // 8
    ORG_PERM_VAULT_BANK    = (1ULL << 4), // 16
    ORG_PERM_MANAGE_RANKS  = (1ULL << 5), // 32
    ORG_PERM_MANAGE_POINTS = (1ULL << 6)  // 64
};

// Weapon Tactical Modification Bitflags (stored in storage_items.meta["mod_flags"])
enum WeaponModFlags : uint32_t
{
    WEAPON_MOD_NONE           = 0x00,
    WEAPON_MOD_SUPPRESSOR     = 0x01, // ID 104: blocks bullet casing evidence
    WEAPON_MOD_OPTICAL_SCOPE  = 0x02, // ID 105: +35% effective ballistic range
    WEAPON_MOD_TACTICAL_STOCK = 0x04, // ID 106: -25% arm-hit weapon drop probability
    WEAPON_MOD_FOREGRIP       = 0x08, // ID 107: -30% arm-hit weapon drop probability
    WEAPON_MOD_EXTENDED_MAG   = 0x10, // ID 108: -15% bolt jam probability
    WEAPON_MOD_TACTICAL_SLING = 0x20  // ID 109: -25% effective firearm base weight
};

// Fracture Bitmask
enum FractureFlags : uint8_t
{
    FRACTURE_NONE      = 0x00,
    FRACTURE_LEFT_ARM  = 0x01,
    FRACTURE_RIGHT_ARM = 0x02,
    FRACTURE_LEFT_LEG  = 0x04,
    FRACTURE_RIGHT_LEG = 0x08,
    FRACTURE_RIBS      = 0x10
};

struct StartingItemGrant
{
    std::string itemCodeName;
    int32_t amount{1};
    int32_t ammoCount{0};
    bool placeInLayer2{false};
    Json::Value meta{Json::objectValue};
};

struct RoleTemplate
{
    int32_t roleId{1};
    std::string codeName;
    std::string displayName;
    std::string citizenship{"CITIZEN"};
    int64_t startCashUsd{0};
    int64_t startBankUsd{0};
    int64_t startDebtUsd{0};
    int32_t startWantedLevel{0};
    int64_t carryWeightBonusG{0};
    std::string outfitCode{"OUTFIT_CASUAL_MALE"};
    std::string fightingStyleCode{"STYLE_NORMAL"};
    uint64_t perkFlags{0};
    double spawnX{0.0};
    double spawnY{0.0};
    double spawnZ{0.0};
    double spawnA{0.0};
    std::map<std::string, int32_t> startingSkills;
    std::map<std::string, int32_t> skillCaps;
    std::vector<StartingItemGrant> startingItems;
};

struct InteriorPreset
{
    std::string presetCode;
    std::string displayName;
    std::string recommendedPropType;
    std::string category;
    int32_t interiorId{0};
    double intX{0.0};
    double intY{0.0};
    double intZ{0.0};
    double spawnAngle{0.0};
    std::string interiorCode;
};

const std::vector<InteriorPreset> &GetInteriorPresets();
const InteriorPreset *FindInteriorPreset(const std::string &presetCode);
std::string GetLocalizedRoleDisplayName(int32_t roleId);
const std::vector<std::string> &GetAll41SkillColumns();
bool IsValidSkillColumn(const std::string &skillName);

} // namespace sarp::domain

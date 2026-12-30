#include "services/character_service.hpp"
#include "core/config.hpp"
#include "core/db_pool.hpp"
#include "domain/models.hpp"
#include "domain/role_registry.hpp"
#include "services/auth_rbac_service.hpp"
#include "services/storage_service.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <regex>

namespace sarp::services
{

namespace
{
bool isValidRpName(const std::string &rpName)
{
    static const std::regex kRpRegex("^[A-Z][a-z]{1,10}_[A-Z][a-z]{1,11}$");
    return rpName.size() <= 24 && std::regex_match(rpName, kRpRegex);
}

int32_t getCaliberBaseDamage(const std::string &caliberCode, double distanceMeters)
{
    if (caliberCode == "AMMO_9X19_PARABELLUM") return 24;
    if (caliberCode == "AMMO_50_AE") return 48;
    if (caliberCode == "AMMO_545X39_SOVIET") return 42;
    if (caliberCode == "AMMO_556X45_NATO") return 48;
    if (caliberCode == "AMMO_762X39_SOVIET") return 55;
    if (caliberCode == "AMMO_762X51_NATO") return 90;
    if (caliberCode == "AMMO_12_GAUGE_BUCKSHOT")
    {
        if (distanceMeters > 35.0) return 18;
        if (distanceMeters > 18.0) return 56;
        return 112; // 8 x 14 HP close range
    }
    return 20;
}

uint32_t modCodeToFlag(const std::string &modCode)
{
    if (modCode == "MOD_SUPPRESSOR") return domain::WEAPON_MOD_SUPPRESSOR;
    if (modCode == "MOD_OPTICAL_SCOPE_4X") return domain::WEAPON_MOD_OPTICAL_SCOPE;
    if (modCode == "MOD_TACTICAL_STOCK") return domain::WEAPON_MOD_TACTICAL_STOCK;
    if (modCode == "MOD_VERTICAL_FOREGRIP") return domain::WEAPON_MOD_FOREGRIP;
    if (modCode == "MOD_EXTENDED_MAG_45") return domain::WEAPON_MOD_EXTENDED_MAG;
    if (modCode == "MOD_TACTICAL_SLING") return domain::WEAPON_MOD_TACTICAL_SLING;
    return domain::WEAPON_MOD_NONE;
}

std::string flagToModCode(uint32_t flag)
{
    switch (flag)
    {
        case domain::WEAPON_MOD_SUPPRESSOR: return "MOD_SUPPRESSOR";
        case domain::WEAPON_MOD_OPTICAL_SCOPE: return "MOD_OPTICAL_SCOPE_4X";
        case domain::WEAPON_MOD_TACTICAL_STOCK: return "MOD_TACTICAL_STOCK";
        case domain::WEAPON_MOD_FOREGRIP: return "MOD_VERTICAL_FOREGRIP";
        case domain::WEAPON_MOD_EXTENDED_MAG: return "MOD_EXTENDED_MAG_45";
        case domain::WEAPON_MOD_TACTICAL_SLING: return "MOD_TACTICAL_SLING";
        default: return "";
    }
}
} // namespace

Json::Value CharacterService::CreateCharacter(
    const std::string &realmId,
    int64_t accountId,
    const std::string &rpName,
    int32_t gender,
    int32_t race,
    int32_t roleId)
{
    Json::Value out;
    if (!isValidRpName(rpName))
    {
        out["ok"] = false;
        out["error"] = "INVALID_RP_NAME_FORMAT";
        out["expected_format"] = "First_Last";
        return out;
    }

    const domain::RoleTemplate *role = domain::FindRoleTemplate(roleId);
    if (role == nullptr)
    {
        out["ok"] = false;
        out["error"] = "INVALID_ROLE_ID";
        return out;
    }

    int32_t validGender = (gender == 2) ? 2 : 1;
    int32_t validRace = std::clamp(race, 1, 5);

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    // Check duplicate RP name in this realm
    auto dupRes = conn.execParams(
        "SELECT id FROM characters WHERE realm_id = $1 AND rp_name = $2",
        {realmId, rpName});
    if (dupRes.ok() && dupRes.rowCount() > 0)
    {
        out["ok"] = false;
        out["error"] = "RP_NAME_ALREADY_TAKEN_IN_REALM";
        return out;
    }

    int64_t layer2WeightCap = domain::kDefaultLayer2MaxWeightG;
    int64_t layer2VolumeCap = domain::kDefaultLayer2MaxVolumeMl;
    if ((role->perkFlags & domain::PERK_DOUBLE_LAYER2) != 0)
    {
        layer2WeightCap *= 2;
        layer2VolumeCap *= 2;
    }

    int64_t layer1StorageId = StorageService::CreateStorageInTx(
        conn, realmId, "PLAYER_LAYER1", 0,
        domain::kDefaultLayer1MaxWeightG, domain::kDefaultLayer1MaxVolumeMl);
    int64_t layer2StorageId = StorageService::CreateStorageInTx(
        conn, realmId, "PLAYER_LAYER2", 0,
        layer2WeightCap, layer2VolumeCap);

    if (layer1StorageId <= 0 || layer2StorageId <= 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_STORAGE_ALLOCATION_FAILED";
        return out;
    }

    std::string ssn;
    if (role->citizenship == "CITIZEN")
    {
        ssn = core::GenerateSSN();
    }
    bool weaponLicBanned = ((role->perkFlags & domain::PERK_NO_WEAPON_LIC) != 0);

    // Level is strictly initialized to 1 -> Age = 17 + Level = 18
    constexpr int32_t kInitialLevel = 1;

    auto charIns = conn.execParams(
        "INSERT INTO characters ("
        "realm_id, account_id, rp_name, gender, race, role_id, level, exp_seconds, "
        "citizenship, ssn, outfit_code, fighting_style_code, wanted_level, weapon_license_banned, "
        "layer1_storage_id, layer2_storage_id, bank_debt_usd, pos_x, pos_y, pos_z, pos_a, interior_code, dimension_id"
        ") VALUES ("
        "$1, $2, $3, $4, $5, $6, $7, 0, "
        "$8, $9, $10, $11, $12, $13, "
        "$14, $15, $16, $17, $18, $19, $20, 'EXT_WORLD', 0"
        ") RETURNING id",
        {realmId,
         std::to_string(accountId),
         rpName,
         std::to_string(validGender),
         std::to_string(validRace),
         std::to_string(roleId),
         std::to_string(kInitialLevel),
         role->citizenship,
         ssn.empty() ? std::nullopt : std::optional<std::string>(ssn),
         role->outfitCode,
         role->fightingStyleCode,
         std::to_string(role->startWantedLevel),
         weaponLicBanned ? "TRUE" : "FALSE",
         std::to_string(layer1StorageId),
         std::to_string(layer2StorageId),
         std::to_string(role->startDebtUsd),
         std::to_string(role->spawnX),
         std::to_string(role->spawnY),
         std::to_string(role->spawnZ),
         std::to_string(role->spawnA)});

    if (!charIns.ok() || charIns.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_INSERT_FAILED";
        out["details"] = charIns.errorMessage();
        return out;
    }

    int64_t charId = charIns.getInt64(0, 0);

    // Bind owner_id on Layer 1 and Layer 2 storages to charId
    (void)conn.execParams(
        "UPDATE storages SET owner_id = $1 WHERE id IN ($2, $3)",
        {std::to_string(charId), std::to_string(layer1StorageId), std::to_string(layer2StorageId)});

    // Initialize 41 skills row
    (void)conn.execParams(
        "INSERT INTO character_skills (char_id) VALUES ($1)",
        {std::to_string(charId)});

    for (const auto &[skillCol, skillVal] : role->startingSkills)
    {
        if (domain::IsValidSkillColumn(skillCol))
        {
            std::string updateSql = "UPDATE character_skills SET " + skillCol + " = $1 WHERE char_id = $2";
            (void)conn.execParams(updateSql, {std::to_string(std::clamp(skillVal, 0, 1000)), std::to_string(charId)});
        }
    }

    // Initialize zonal trauma row (100% across all body parts)
    (void)conn.execParams(
        "INSERT INTO character_injuries (char_id) VALUES ($1)",
        {std::to_string(charId)});

    // Grant starting physical USD cash bundle if startCashUsd > 0
    if (role->startCashUsd > 0)
    {
        Json::Value cashMeta;
        cashMeta["currency"] = "USD";
        cashMeta["is_dirty"] = false;
        (void)StorageService::GiveItemInTx(
            conn, realmId, layer1StorageId, "CURR_CASH_BUNDLE",
            static_cast<int32_t>(role->startCashUsd), 0, 100.0, cashMeta, charId);
    }

    // Grant Passport / ID in Layer 2 if CITIZEN
    if (!ssn.empty())
    {
        Json::Value passMeta;
        passMeta["ssn"] = ssn;
        passMeta["rp_name"] = rpName;
        (void)StorageService::GiveItemInTx(
            conn, realmId, layer2StorageId, "DOC_PASSPORT_ID", 1, 0, 100.0, passMeta, charId);
    }

    // Grant all role starting items
    for (const auto &grant : role->startingItems)
    {
        int64_t targetStorage = grant.placeInLayer2 ? layer2StorageId : layer1StorageId;
        (void)StorageService::GiveItemInTx(
            conn, realmId, targetStorage, grant.itemCodeName,
            grant.amount, grant.ammoCount, 100.0, grant.meta, charId);
    }

    // Create bank account if CITIZEN and not prohibited (e.g. Role #23 The Doomsday Cultist)
    std::string iban;
    if (role->citizenship == "CITIZEN" && (role->perkFlags & domain::PERK_NO_BANK_ACCOUNT) == 0)
    {
        iban = core::GenerateIBAN();
        (void)conn.execParams(
            "INSERT INTO bank_accounts (realm_id, iban, owner_char_id, balance_usd) "
            "VALUES ($1, $2, $3, $4)",
            {realmId, iban, std::to_string(charId), std::to_string(role->startBankUsd)});
    }

    core::WriteAuditLog(
        conn, realmId, charId, std::nullopt, accountId, charId,
        "CHARACTER_CREATE", "ACCOUNT_" + std::to_string(accountId),
        "CHAR_" + std::to_string(charId), std::nullopt, roleId,
        "Created character " + rpName + " with role " + role->codeName);

    if (!tx.commit())
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_COMMIT_FAILED";
        return out;
    }

    out["ok"] = true;
    out["char_id"] = static_cast<Json::Int64>(charId);
    out["realm_id"] = realmId;
    out["rp_name"] = rpName;
    out["level"] = kInitialLevel;
    out["age"] = domain::CalculateCharacterAge(kInitialLevel);
    out["role_id"] = roleId;
    out["role_code"] = role->codeName;
    out["role_name"] = domain::GetLocalizedRoleDisplayName(roleId);
    out["role_display_name"] = domain::GetLocalizedRoleDisplayName(roleId);
    out["citizenship"] = role->citizenship;
    out["ssn"] = ssn;
    out["iban"] = iban;
    out["outfit_code"] = role->outfitCode;
    out["fighting_style_code"] = role->fightingStyleCode;
    out["layer1_storage_id"] = static_cast<Json::Int64>(layer1StorageId);
    out["layer2_storage_id"] = static_cast<Json::Int64>(layer2StorageId);
    out["spawn"]["x"] = role->spawnX;
    out["spawn"]["y"] = role->spawnY;
    out["spawn"]["z"] = role->spawnZ;
    out["spawn"]["a"] = role->spawnA;
    return out;
}

Json::Value CharacterService::GetCharacterProfile(
    const std::string &realmId,
    int64_t charId)
{
    Json::Value out;
    core::ScopedPgConn conn;

    auto res = conn.execParams(
        "SELECT id, account_id, rp_name, gender, race, role_id, level, exp_seconds, "
        "citizenship, COALESCE(ssn, ''), outfit_code, fighting_style_code, "
        "hp, armour, hunger, thirst, stamina, stress, addiction_level, "
        "wanted_level, active_play_seconds, jail_seconds_left, jail_type, "
        "weapon_license_banned, is_ck_dead, layer1_storage_id, layer2_storage_id, "
        "COALESCE(org_id, 0), COALESCE(org_rank_id, 0), bank_debt_usd, "
        "pos_x, pos_y, pos_z, pos_a, interior_code, dimension_id, "
        "kpz_seconds_left, kpz_facility_id, court_pending "
        "FROM characters WHERE id = $1 AND realm_id = $2",
        {std::to_string(charId), realmId});

    if (!res.ok() || res.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }

    int32_t roleId = res.getInt32(0, 5, 1);
    int32_t level = res.getInt32(0, 6, 1);
    int64_t layer1Id = res.getInt64(0, 25);
    int64_t layer2Id = res.getInt64(0, 26);

    // Fetch 41 skills
    auto skRes = conn.execParams("SELECT * FROM character_skills WHERE char_id = $1", {std::to_string(charId)});
    Json::Value skillsJson(Json::objectValue);
    int32_t muscleSkill = 100;
    if (skRes.ok() && skRes.rowCount() > 0)
    {
        for (const auto &col : domain::GetAll41SkillColumns())
        {
            int32_t v = skRes.getInt32ByName(0, col, 0);
            skillsJson[col] = v;
        }
        muscleSkill = skillsJson.get("muscle", 100).asInt();
    }

    // Fetch injuries
    auto injRes = conn.execParams(
        "SELECT head_hp, torso_hp, left_arm_hp, right_arm_hp, left_leg_hp, right_leg_hp, "
        "bleeding_type, arterial_timer_sec, pain_shock, fracture_flags "
        "FROM character_injuries WHERE char_id = $1",
        {std::to_string(charId)});

    Json::Value injJson(Json::objectValue);
    if (injRes.ok() && injRes.rowCount() > 0)
    {
        injJson["head_hp"] = injRes.getInt32(0, 0, 100);
        injJson["torso_hp"] = injRes.getInt32(0, 1, 100);
        injJson["left_arm_hp"] = injRes.getInt32(0, 2, 100);
        injJson["right_arm_hp"] = injRes.getInt32(0, 3, 100);
        injJson["left_leg_hp"] = injRes.getInt32(0, 4, 100);
        injJson["right_leg_hp"] = injRes.getInt32(0, 5, 100);
        injJson["bleeding_type"] = injRes.getString(0, 6);
        injJson["arterial_timer_sec"] = injRes.getInt32(0, 7, 0);
        injJson["pain_shock"] = injRes.getBool(0, 8, false);
        injJson["fracture_flags"] = injRes.getInt32(0, 9, 0);
    }

    StorageMetrics l1Metrics = StorageService::CalculateStorageMetrics(conn, layer1Id, 0);
    StorageMetrics l2Metrics = StorageService::CalculateStorageMetrics(conn, layer2Id, 0);
    int64_t maxCarryWeightG = domain::CalculateMaxCarryWeightG(muscleSkill, roleId);
    double loadRatio = (maxCarryWeightG > 0)
                           ? static_cast<double>(l1Metrics.currentWeightG) / static_cast<double>(maxCarryWeightG)
                           : 0.0;

    out["ok"] = true;
    out["char_id"] = static_cast<Json::Int64>(charId);
    out["realm_id"] = realmId;
    out["account_id"] = static_cast<Json::Int64>(res.getInt64(0, 1));
    out["rp_name"] = res.getString(0, 2);
    out["gender"] = res.getInt32(0, 3);
    out["race"] = res.getInt32(0, 4);
    out["role_id"] = roleId;
    if (const auto *role = domain::FindRoleTemplate(roleId))
    {
        out["role_code"] = role->codeName;
        out["role_name"] = domain::GetLocalizedRoleDisplayName(roleId);
        out["role_display_name"] = domain::GetLocalizedRoleDisplayName(roleId);
        out["perk_flags"] = static_cast<Json::UInt64>(role->perkFlags);
    }
    out["level"] = level;
    out["age"] = domain::CalculateCharacterAge(level);
    out["exp_seconds"] = res.getInt32(0, 7);
    out["citizenship"] = res.getString(0, 8);
    out["ssn"] = res.getString(0, 9);
    out["outfit_code"] = res.getString(0, 10);
    out["fighting_style_code"] = res.getString(0, 11);
    out["vitals"]["hp"] = res.getDouble(0, 12);
    out["vitals"]["armour"] = res.getDouble(0, 13);
    out["vitals"]["hunger"] = res.getDouble(0, 14);
    out["vitals"]["thirst"] = res.getDouble(0, 15);
    out["vitals"]["stamina"] = res.getDouble(0, 16);
    out["vitals"]["stress"] = res.getDouble(0, 17);
    out["vitals"]["addiction_level"] = res.getDouble(0, 18);
    out["wanted_level"] = res.getInt32(0, 19);
    out["active_play_seconds"] = res.getInt32(0, 20);
    out["jail_seconds_left"] = res.getInt32(0, 21);
    out["jail_type"] = res.getString(0, 22);
    out["kpz_seconds_left"] = res.getInt32(0, 36, 0);
    out["kpz_facility_id"] = res.getInt32(0, 37, 0);
    out["court_pending"] = res.getBool(0, 38, false);
    out["weapon_license_banned"] = res.getBool(0, 23);
    out["is_ck_dead"] = res.getBool(0, 24);
    out["layer1_storage_id"] = static_cast<Json::Int64>(layer1Id);
    out["layer2_storage_id"] = static_cast<Json::Int64>(layer2Id);
    out["encumbrance"]["layer1_weight_g"] = static_cast<Json::Int64>(l1Metrics.currentWeightG);
    out["encumbrance"]["layer1_volume_ml"] = static_cast<Json::Int64>(l1Metrics.currentVolumeMl);
    out["encumbrance"]["layer2_weight_g"] = static_cast<Json::Int64>(l2Metrics.currentWeightG);
    out["encumbrance"]["max_carry_weight_g"] = static_cast<Json::Int64>(maxCarryWeightG);
    out["encumbrance"]["load_ratio"] = loadRatio;
    out["encumbrance"]["sprint_blocked"] = (loadRatio > 1.0);
    out["org_id"] = res.getInt32(0, 27);
    out["org_rank_id"] = res.getInt32(0, 28);
    out["bank_debt_usd"] = static_cast<Json::Int64>(res.getInt64(0, 29));
    out["position"]["x"] = res.getDouble(0, 30);
    out["position"]["y"] = res.getDouble(0, 31);
    out["position"]["z"] = res.getDouble(0, 32);
    out["position"]["a"] = res.getDouble(0, 33);
    out["position"]["interior_code"] = res.getString(0, 34);
    out["position"]["dimension_id"] = res.getInt32(0, 35);
    out["skills"] = skillsJson;
    out["injuries"] = injJson;
    return out;
}

Json::Value CharacterService::ModifySkill(
    const std::string &realmId,
    int64_t charId,
    const std::string &skillName,
    int32_t delta)
{
    Json::Value out;
    if (!domain::IsValidSkillColumn(skillName))
    {
        out["ok"] = false;
        out["error"] = "INVALID_SKILL_NAME";
        return out;
    }

    core::ScopedPgConn conn;
    auto cRes = conn.execParams(
        "SELECT role_id FROM characters WHERE id = $1 AND realm_id = $2",
        {std::to_string(charId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }

    int32_t roleId = cRes.getInt32(0, 0, 1);
    int32_t maxCap = 1000;
    if (const auto *role = domain::FindRoleTemplate(roleId))
    {
        auto it = role->skillCaps.find(skillName);
        if (it != role->skillCaps.end())
        {
            maxCap = it->second;
        }
    }

    std::string sql =
        "UPDATE character_skills SET " + skillName + " = LEAST($1, GREATEST(0, " + skillName + " + $2)) "
        "WHERE char_id = $3 RETURNING " + skillName;
    auto upRes = conn.execParams(sql, {std::to_string(maxCap), std::to_string(delta), std::to_string(charId)});
    if (!upRes.ok() || upRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "SKILL_UPDATE_FAILED";
        return out;
    }

    out["ok"] = true;
    out["char_id"] = static_cast<Json::Int64>(charId);
    out["skill"] = skillName;
    out["new_value"] = upRes.getInt32(0, 0);
    out["cap"] = maxCap;
    return out;
}

Json::Value CharacterService::TickSurvivalAndPlaytime(
    const std::string &realmId,
    int64_t charId,
    int32_t elapsedSeconds,
    int64_t lastPacketDeltaMs,
    bool isInMetropolitanArea)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto res = conn.execParams(
        "SELECT role_id, level, exp_seconds, hp, hunger, thirst, stress, addiction_level, "
        "wanted_level, active_play_seconds, jail_seconds_left, jail_type, layer1_storage_id, "
        "kpz_seconds_left, kpz_facility_id, court_pending "
        "FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!res.ok() || res.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }

    int32_t roleId = res.getInt32(0, 0, 1);
    int32_t level = res.getInt32(0, 1, 1);
    int32_t expSec = res.getInt32(0, 2, 0);
    double hp = res.getDouble(0, 3, 100.0);
    double hunger = res.getDouble(0, 4, 100.0);
    double thirst = res.getDouble(0, 5, 100.0);
    double stress = res.getDouble(0, 6, 0.0);
    double addiction = res.getDouble(0, 7, 0.0);
    int32_t wanted = res.getInt32(0, 8, 0);
    int32_t activePlaySec = res.getInt32(0, 9, 0);
    int32_t jailLeftSec = res.getInt32(0, 10, 0);
    std::string jailType = res.getString(0, 11);
    int64_t layer1Id = res.getInt64(0, 12);
    int32_t kpzLeftSec = res.getInt32(0, 13, 0);
    int32_t kpzFacilityId = res.getInt32(0, 14, 0);
    bool courtPending = res.getBool(0, 15, false);

    uint64_t perks = 0;
    if (const auto *role = domain::FindRoleTemplate(roleId))
    {
        perks = role->perkFlags;
    }

    auto skRes = conn.execParams("SELECT muscle FROM character_skills WHERE char_id = $1", {std::to_string(charId)});
    int32_t muscle = (skRes.ok() && skRes.rowCount() > 0) ? skRes.getInt32(0, 0, 100) : 100;

    StorageMetrics l1 = StorageService::CalculateStorageMetrics(conn, layer1Id, 0);
    int64_t maxCarryG = domain::CalculateMaxCarryWeightG(muscle, roleId);
    double loadRatio = (maxCarryG > 0) ? static_cast<double>(l1.currentWeightG) / static_cast<double>(maxCarryG) : 0.0;

    bool isActiveNonAfk = (lastPacketDeltaMs < 15000);
    bool warrantDecayed = false;
    bool leveledUp = false;
    int32_t clampedElapsed = std::clamp(elapsedSeconds, 1, 300);

    if (isActiveNonAfk)
    {
        expSec += clampedElapsed;
        if (expSec >= domain::kLevelUpSeconds)
        {
            expSec -= domain::kLevelUpSeconds;
            level += 1;
            leveledUp = true;
        }

        if (jailLeftSec > 0)
        {
            jailLeftSec = std::max(0, jailLeftSec - clampedElapsed);
            if (jailType == "KPZ")
            {
                kpzLeftSec = jailLeftSec;
            }
            if (jailLeftSec == 0)
            {
                jailType = "NONE";
                wanted = 0;
                kpzLeftSec = 0;
                kpzFacilityId = 0;
                courtPending = false;
            }
        }
        else if (wanted > 0)
        {
            activePlaySec += clampedElapsed;
            if (activePlaySec >= domain::kWarrantDecaySeconds)
            {
                activePlaySec -= domain::kWarrantDecaySeconds;
                wanted = std::max(0, wanted - 1);
                warrantDecayed = true;

                core::WriteAuditLog(
                    conn, realmId, charId, std::nullopt, std::nullopt, charId,
                    "WARRANT_DECAY", "JUSTICE_TIMER", "CHAR_" + std::to_string(charId),
                    std::nullopt, wanted, "Active non-AFK hour completed: wanted level decayed by 1");
            }
        }
    }

    // Drain calculations per minute equivalent
    double minuteFactor = static_cast<double>(clampedElapsed) / 60.0;
    double drainMult = 1.0;
    if ((perks & domain::PERK_NO_POISON) != 0)
    {
        drainMult *= 0.40; // -60% hunger/thirst drain for The Gutter Rat
    }
    if ((perks & domain::PERK_HIGH_METABOLISM) != 0)
    {
        drainMult *= 1.50; // 1.5x drain for The Steroid Gym-Bro
    }
    if (loadRatio > 1.0)
    {
        drainMult *= (1.0 + 1.5 * (loadRatio - 1.0));
    }

    hunger = std::clamp(hunger - (0.65 * drainMult * minuteFactor), 0.0, 100.0);
    thirst = std::clamp(thirst - (0.95 * drainMult * minuteFactor), 0.0, 100.0);

    // Role #19 The Swamp Redneck accumulates stress in metropolitan areas
    if (roleId == 19 && isInMetropolitanArea)
    {
        stress = std::clamp(stress + (1.5 * minuteFactor), 0.0, 100.0);
    }

    if (hunger <= 0.0 || thirst <= 0.0)
    {
        hp = std::max(5.0, hp - (2.0 * minuteFactor));
    }
    if (addiction >= 35.0)
    {
        stress = std::clamp(stress + (0.8 * minuteFactor), 0.0, 100.0);
    }

    (void)conn.execParams(
        "UPDATE characters SET level = $1, exp_seconds = $2, hp = $3, hunger = $4, thirst = $5, "
        "stress = $6, wanted_level = $7, active_play_seconds = $8, jail_seconds_left = $9, jail_type = $10, "
        "kpz_seconds_left = $11, kpz_facility_id = $12, court_pending = $13 "
        "WHERE id = $14",
        {std::to_string(level),
         std::to_string(expSec),
         std::to_string(hp),
         std::to_string(hunger),
         std::to_string(thirst),
         std::to_string(stress),
         std::to_string(wanted),
         std::to_string(activePlaySec),
         std::to_string(jailLeftSec),
         jailType,
         std::to_string(kpzLeftSec),
         std::to_string(kpzFacilityId),
         courtPending ? "TRUE" : "FALSE",
         std::to_string(charId)});

    tx.commit();
    out["ok"] = true;
    out["level"] = level;
    out["age"] = domain::CalculateCharacterAge(level);
    out["leveled_up"] = leveledUp;
    out["wanted_level"] = wanted;
    out["warrant_decayed"] = warrantDecayed;
    out["active_play_seconds"] = activePlaySec;
    out["jail_seconds_left"] = jailLeftSec;
    out["jail_type"] = jailType;
    out["kpz_seconds_left"] = kpzLeftSec;
    out["kpz_facility_id"] = kpzFacilityId;
    out["court_pending"] = courtPending;
    out["hp"] = hp;
    out["hunger"] = hunger;
    out["thirst"] = thirst;
    out["stress"] = stress;
    out["load_ratio"] = loadRatio;
    out["sprint_blocked"] = (loadRatio > 1.0);
    return out;
}

Json::Value CharacterService::ApplyBallisticDamage(
    const std::string &realmId,
    int64_t attackerCharId,
    int64_t victimCharId,
    const std::string &weaponCode,
    const std::string &caliberCode,
    int32_t bodypart,
    double distanceMeters,
    double victimX,
    double victimY,
    double victimZ)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto vRes = conn.execParams(
        "SELECT role_id, hp, armour, layer1_storage_id, layer2_storage_id, interior_code, dimension_id "
        "FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(victimCharId), realmId});
    if (!vRes.ok() || vRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "VICTIM_NOT_FOUND";
        return out;
    }

    int32_t roleId = vRes.getInt32(0, 0, 1);
    double hp = vRes.getDouble(0, 1, 100.0);
    double armour = vRes.getDouble(0, 2, 0.0);
    int64_t layer1Id = vRes.getInt64(0, 3);
    int64_t layer2Id = vRes.getInt64(0, 4);
    std::string interiorCode = vRes.getString(0, 5);
    int32_t dimensionId = vRes.getInt32(0, 6);

    auto injRes = conn.execParams(
        "SELECT head_hp, torso_hp, left_arm_hp, right_arm_hp, left_leg_hp, right_leg_hp, "
        "bleeding_type, arterial_timer_sec, pain_shock, fracture_flags "
        "FROM character_injuries WHERE char_id = $1 FOR UPDATE",
        {std::to_string(victimCharId)});

    int32_t headHp = injRes.getInt32(0, 0, 100);
    int32_t torsoHp = injRes.getInt32(0, 1, 100);
    int32_t lArmHp = injRes.getInt32(0, 2, 100);
    int32_t rArmHp = injRes.getInt32(0, 3, 100);
    int32_t lLegHp = injRes.getInt32(0, 4, 100);
    int32_t rLegHp = injRes.getInt32(0, 5, 100);
    std::string bleedingType = injRes.getString(0, 6);
    int32_t arterialTimer = injRes.getInt32(0, 7, 0);
    bool painShock = injRes.getBool(0, 8, false);
    int32_t fractureFlags = injRes.getInt32(0, 9, 0);

    // Check equipped body armor class & ballistic helmet in Layer 1 / Layer 2
    auto armorRes = conn.execParams(
        "SELECT d.code_name FROM storage_items si "
        "JOIN item_definitions d ON d.id = si.item_def_id "
        "WHERE si.storage_id IN ($1, $2) AND d.code_name IN ("
        "'GEAR_ARMOR_CLASS_IV', 'GEAR_ARMOR_CLASS_IIIA', 'GEAR_BODY_ARMOR', 'GEAR_ARMOR_CLASS_II', 'GEAR_BALLISTIC_HELMET'"
        ") AND si.durability > 5.0",
        {std::to_string(layer1Id), std::to_string(layer2Id)});

    bool hasHelmet = false;
    std::string bestArmor = "NONE";
    for (int i = 0; i < armorRes.rowCount(); ++i)
    {
        std::string cn = armorRes.getString(i, 0);
        if (cn == "GEAR_BALLISTIC_HELMET") hasHelmet = true;
        else if (cn == "GEAR_ARMOR_CLASS_IV") bestArmor = "CLASS_IV";
        else if ((cn == "GEAR_ARMOR_CLASS_IIIA" || cn == "GEAR_BODY_ARMOR") && bestArmor != "CLASS_IV") bestArmor = "CLASS_IIIA";
        else if (cn == "GEAR_ARMOR_CLASS_II" && bestArmor == "NONE") bestArmor = "CLASS_II";
    }

    double rawDmg = static_cast<double>(getCaliberBaseDamage(caliberCode, distanceMeters));
    bool isRifleCaliber =
        (caliberCode == "AMMO_545X39_SOVIET" || caliberCode == "AMMO_556X45_NATO" ||
         caliberCode == "AMMO_762X39_SOVIET" || caliberCode == "AMMO_762X51_NATO");

    // Role #22 The Street Urchin has fragile constitution
    if (roleId == 22)
    {
        rawDmg *= 1.45;
    }

    double finalHpDmg = rawDmg;
    bool weaponDropped = false;

    if (bodypart == 9) // Headshot
    {
        if (hasHelmet && (!isRifleCaliber || distanceMeters > 45.0))
        {
            finalHpDmg = rawDmg * 0.45;
            painShock = (roleId != 4); // Role #4 Unhinged Psycho is immune to pain shock
            headHp = std::max(15, headHp - 35);
        }
        else
        {
            finalHpDmg = rawDmg * 3.5;
            headHp = 0;
        }
    }
    else if (bodypart == 3 || bodypart == 4) // Torso / Groin
    {
        double mitigation = 0.0;
        if (bestArmor == "CLASS_IV")
        {
            mitigation = (caliberCode == "AMMO_762X51_NATO") ? 0.35 : 0.90;
        }
        else if (bestArmor == "CLASS_IIIA")
        {
            mitigation = isRifleCaliber ? 0.55 : 0.85;
        }
        else if (bestArmor == "CLASS_II")
        {
            mitigation = isRifleCaliber ? 0.15 : 0.75;
        }

        double absorbed = finalHpDmg * mitigation;
        if (armour > 0.0)
        {
            armour = std::max(0.0, armour - absorbed);
        }
        finalHpDmg -= absorbed;
        torsoHp = std::max(0, torsoHp - static_cast<int32_t>(finalHpDmg));
        if (torsoHp < 25)
        {
            fractureFlags |= domain::FRACTURE_RIBS;
        }
    }
    else if (bodypart == 5 || bodypart == 6) // Left or Right Arm
    {
        finalHpDmg = rawDmg * 0.65;
        if (bodypart == 5)
        {
            lArmHp = std::max(0, lArmHp - static_cast<int32_t>(finalHpDmg * 1.5));
            if (lArmHp < 30) fractureFlags |= domain::FRACTURE_LEFT_ARM;
        }
        else
        {
            rArmHp = std::max(0, rArmHp - static_cast<int32_t>(finalHpDmg * 1.5));
            if (rArmHp < 30) fractureFlags |= domain::FRACTURE_RIGHT_ARM;
        }

        if (lArmHp < 30 || rArmHp < 30)
        {
            // Force equipped weapon drop into WORLD_DROP unless prevented by Stock/Foregrip
            auto fwRes = conn.execParams(
                "SELECT si.id FROM storage_items si "
                "JOIN item_definitions d ON d.id = si.item_def_id "
                "WHERE si.storage_id = $1 AND d.category = 'FIREARM' ORDER BY si.id ASC LIMIT 1",
                {std::to_string(layer1Id)});
            if (fwRes.ok() && fwRes.rowCount() > 0)
            {
                int64_t fwId = fwRes.getInt64(0, 0);
                int64_t dropSt = StorageService::CreateStorageInTx(
                    conn, realmId, "WORLD_DROP", victimCharId, 100000, 100000,
                    false, 0, victimX, victimY, victimZ, interiorCode, dimensionId, 1800);
                if (dropSt > 0)
                {
                    (void)conn.execParams(
                        "UPDATE storage_items SET storage_id = $1 WHERE id = $2",
                        {std::to_string(dropSt), std::to_string(fwId)});
                    weaponDropped = true;
                }
            }
        }
    }
    else if (bodypart == 7 || bodypart == 8) // Left or Right Leg
    {
        finalHpDmg = rawDmg * 0.75;
        if (bodypart == 7)
        {
            lLegHp = std::max(0, lLegHp - static_cast<int32_t>(finalHpDmg * 1.5));
            if (lLegHp < 30) fractureFlags |= domain::FRACTURE_LEFT_LEG;
        }
        else
        {
            rLegHp = std::max(0, rLegHp - static_cast<int32_t>(finalHpDmg * 1.5));
            if (rLegHp < 30) fractureFlags |= domain::FRACTURE_RIGHT_LEG;
        }
    }

    // Bleeding thresholds: > 55 HP single-hit -> ARTERIAL (90s timer), > 25 HP -> VENOUS
    if (finalHpDmg > 55.0)
    {
        bleedingType = "ARTERIAL";
        if (arterialTimer <= 0) arterialTimer = 90;
    }
    else if (finalHpDmg > 25.0 && bleedingType == "NONE")
    {
        bleedingType = "VENOUS";
    }

    hp = std::max(0.0, hp - finalHpDmg);

    (void)conn.execParams(
        "UPDATE character_injuries SET head_hp = $1, torso_hp = $2, left_arm_hp = $3, right_arm_hp = $4, "
        "left_leg_hp = $5, right_leg_hp = $6, bleeding_type = $7, arterial_timer_sec = $8, "
        "pain_shock = $9, fracture_flags = $10 WHERE char_id = $11",
        {std::to_string(headHp),
         std::to_string(torsoHp),
         std::to_string(lArmHp),
         std::to_string(rArmHp),
         std::to_string(lLegHp),
         std::to_string(rLegHp),
         bleedingType,
         std::to_string(arterialTimer),
         painShock ? "TRUE" : "FALSE",
         std::to_string(fractureFlags),
         std::to_string(victimCharId)});

    (void)conn.execParams(
        "UPDATE characters SET hp = $1, armour = $2 WHERE id = $3",
        {std::to_string(hp), std::to_string(armour), std::to_string(victimCharId)});

    tx.commit();

    Json::Value corpseResult;
    if (hp <= 0.0)
    {
        corpseResult = StorageService::SpawnCorpseLootOnDeath(
            realmId, victimCharId, victimX, victimY, victimZ, interiorCode, dimensionId);
    }

    out["ok"] = true;
    out["attacker_char_id"] = static_cast<Json::Int64>(attackerCharId);
    out["victim_char_id"] = static_cast<Json::Int64>(victimCharId);
    out["weapon_code"] = weaponCode;
    out["caliber_code"] = caliberCode;
    out["damage_applied"] = finalHpDmg;
    out["remaining_hp"] = hp;
    out["remaining_armour"] = armour;
    out["bleeding_type"] = bleedingType;
    out["fracture_flags"] = fractureFlags;
    out["weapon_dropped"] = weaponDropped;
    out["is_pk_dead"] = (hp <= 0.0);
    if (hp <= 0.0)
    {
        out["corpse_loot"] = corpseResult;
    }
    return out;
}

Json::Value CharacterService::ApplyExplosionTrauma(
    const std::string &realmId,
    int64_t victimCharId,
    int32_t chargeMassG,
    double distanceMeters)
{
    Json::Value out;
    int32_t clampedMassG = std::max(100, chargeMassG);

    // Mass-scaled blast & shrapnel radii:
    // 400g Frag Grenade -> ~9m lethal, ~35m shrapnel
    // 2000g..50000g Satchel/C4 -> up to 150m lethal, 300m shrapnel/concussion
    double massKg = static_cast<double>(clampedMassG) / 1000.0;
    double lethalRadiusM = std::clamp(13.5 * std::cbrt(massKg), 6.0, 150.0);
    double shrapnelRadiusM = std::clamp(50.0 * std::cbrt(massKg), 25.0, 300.0);

    if (distanceMeters > shrapnelRadiusM)
    {
        out["ok"] = true;
        out["affected"] = false;
        out["lethal_radius_m"] = lethalRadiusM;
        out["shrapnel_radius_m"] = shrapnelRadiusM;
        return out;
    }

    double damage = 0.0;
    std::string bleeding = "NONE";
    if (distanceMeters <= lethalRadiusM)
    {
        damage = 120.0;
        bleeding = "ARTERIAL";
    }
    else
    {
        double ratio = 1.0 - ((distanceMeters - lethalRadiusM) / (shrapnelRadiusM - lethalRadiusM));
        damage = std::clamp(95.0 * ratio, 10.0, 95.0);
        bleeding = (damage > 45.0) ? "ARTERIAL" : "VENOUS";
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);
    auto vRes = conn.execParams(
        "SELECT role_id, hp FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(victimCharId), realmId});
    if (!vRes.ok() || vRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "VICTIM_NOT_FOUND";
        return out;
    }

    int32_t roleId = vRes.getInt32(0, 0, 1);
    double hp = vRes.getDouble(0, 1, 100.0);

    // Role #23 The Doomsday Cultist takes -50% burn/fire damage
    if (roleId == 23)
    {
        damage *= 0.50;
    }

    hp = std::max(0.0, hp - damage);
    (void)conn.execParams("UPDATE characters SET hp = $1 WHERE id = $2", {std::to_string(hp), std::to_string(victimCharId)});
    (void)conn.execParams(
        "UPDATE character_injuries SET bleeding_type = $1, arterial_timer_sec = CASE WHEN $1 = 'ARTERIAL' THEN 90 ELSE 0 END, "
        "pain_shock = TRUE WHERE char_id = $2",
        {bleeding, std::to_string(victimCharId)});

    tx.commit();
    out["ok"] = true;
    out["affected"] = true;
    out["lethal_radius_m"] = lethalRadiusM;
    out["shrapnel_radius_m"] = shrapnelRadiusM;
    out["damage_applied"] = damage;
    out["remaining_hp"] = hp;
    out["bleeding_type"] = bleeding;
    return out;
}

Json::Value CharacterService::TreatPatient(
    const std::string &realmId,
    int64_t medicCharId,
    int64_t patientCharId,
    const std::string &medicalItemCode)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto mRes = conn.execParams(
        "SELECT c.role_id, c.layer1_storage_id, c.layer2_storage_id, s.first_aid, s.surgery "
        "FROM characters c JOIN character_skills s ON s.char_id = c.id "
        "WHERE c.id = $1 AND c.realm_id = $2 FOR UPDATE",
        {std::to_string(medicCharId), realmId});
    if (!mRes.ok() || mRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "MEDIC_NOT_FOUND";
        return out;
    }

    int32_t medicRoleId = mRes.getInt32(0, 0, 1);
    int64_t mLayer1 = mRes.getInt64(0, 1);
    int64_t mLayer2 = mRes.getInt64(0, 2);

    // Verify medic possesses the medical item in Layer 1 or Layer 2
    auto itemRes = conn.execParams(
        "SELECT si.id, si.amount FROM storage_items si "
        "JOIN item_definitions d ON d.id = si.item_def_id "
        "WHERE si.storage_id IN ($1, $2) AND d.code_name = $3 ORDER BY si.id ASC LIMIT 1 FOR UPDATE",
        {std::to_string(mLayer1), std::to_string(mLayer2), medicalItemCode});
    if (!itemRes.ok() || itemRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "MEDICAL_SUPPLY_NOT_IN_INVENTORY";
        return out;
    }

    int64_t itemInstId = itemRes.getInt64(0, 0);
    int32_t itemAmt = itemRes.getInt32(0, 1);

    // Consume 1 unit (except Surgical Kit which degrades durability)
    if (medicalItemCode != "MED_SURGICAL_KIT")
    {
        if (itemAmt <= 1)
        {
            (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(itemInstId)});
        }
        else
        {
            (void)conn.execParams("UPDATE storage_items SET amount = amount - 1 WHERE id = $1", {std::to_string(itemInstId)});
        }
    }

    if (medicalItemCode == "MED_BANDAGE")
    {
        (void)conn.execParams(
            "UPDATE character_injuries SET bleeding_type = 'NONE' "
            "WHERE char_id = $1 AND bleeding_type = 'VENOUS'",
            {std::to_string(patientCharId)});
    }
    else if (medicalItemCode == "MED_TOURNIQUET")
    {
        (void)conn.execParams(
            "UPDATE character_injuries SET bleeding_type = 'VENOUS', arterial_timer_sec = 0 "
            "WHERE char_id = $1 AND bleeding_type = 'ARTERIAL'",
            {std::to_string(patientCharId)});
    }
    else if (medicalItemCode == "MED_MORPHINE_SYRINGE")
    {
        (void)conn.execParams(
            "UPDATE character_injuries SET pain_shock = FALSE WHERE char_id = $1",
            {std::to_string(patientCharId)});
    }
    else if (medicalItemCode == "MED_SURGICAL_KIT")
    {
        (void)conn.execParams(
            "UPDATE character_injuries SET head_hp = 100, torso_hp = 100, left_arm_hp = 100, "
            "right_arm_hp = 100, left_leg_hp = 100, right_leg_hp = 100, "
            "bleeding_type = 'NONE', arterial_timer_sec = 0, pain_shock = FALSE, fracture_flags = 0 "
            "WHERE char_id = $1",
            {std::to_string(patientCharId)});
        double healHp = (medicRoleId == 12) ? 50.0 : 35.0; // Role #12 The Disbarred Surgeon restores to 50+ HP
        (void)conn.execParams(
            "UPDATE characters SET hp = LEAST(100.0, GREATEST(hp, $1) + 25.0) WHERE id = $2",
            {std::to_string(healHp), std::to_string(patientCharId)});
    }
    else if (medicalItemCode == "MED_FIRST_AID_KIT")
    {
        (void)conn.execParams(
            "UPDATE characters SET hp = LEAST(100.0, hp + 45.0) WHERE id = $1",
            {std::to_string(patientCharId)});
    }

    tx.commit();
    out["ok"] = true;
    out["medic_char_id"] = static_cast<Json::Int64>(medicCharId);
    out["patient_char_id"] = static_cast<Json::Int64>(patientCharId);
    out["item_used"] = medicalItemCode;
    return out;
}

Json::Value CharacterService::ExecuteCharacterKill(
    const std::string &realmId,
    int64_t actorCharId,
    int64_t adminAccountId,
    int64_t targetCharId,
    const std::string &reason)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto res = conn.execParams(
        "UPDATE characters SET is_ck_dead = TRUE, hp = 0.0 WHERE id = $1 AND realm_id = $2 RETURNING rp_name",
        {std::to_string(targetCharId), realmId});
    if (!res.ok() || res.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }

    (void)conn.execParams(
        "UPDATE bank_accounts SET is_frozen = TRUE WHERE owner_char_id = $1 AND realm_id = $2",
        {std::to_string(targetCharId), realmId});

    core::WriteAuditLog(
        conn, realmId,
        actorCharId > 0 ? std::optional<int64_t>(actorCharId) : std::nullopt,
        adminAccountId > 0 ? std::optional<int64_t>(adminAccountId) : std::nullopt,
        std::nullopt, targetCharId,
        "CHARACTER_KILL_CK", "AUTHORITY", "CHAR_" + std::to_string(targetCharId),
        std::nullopt, 1, "Permanent Death (CK): " + reason);

    tx.commit();
    out["ok"] = true;
    out["target_char_id"] = static_cast<Json::Int64>(targetCharId);
    out["rp_name"] = res.getString(0, 0);
    out["is_ck_dead"] = true;
    return out;
}

Json::Value CharacterService::FireWeaponShot(
    const std::string &realmId,
    int64_t charId,
    int64_t firearmInstanceId,
    double posX,
    double posY,
    double posZ,
    const std::string &interiorCode,
    int32_t dimensionId)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT role_id, layer1_storage_id FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }
    int32_t roleId = cRes.getInt32(0, 0, 1);
    int64_t layer1Id = cRes.getInt64(0, 1);

    auto fwRes = conn.execParams(
        "SELECT si.durability, si.ammo_count, si.meta, d.code_name, d.caliber_code "
        "FROM storage_items si "
        "JOIN item_definitions d ON d.id = si.item_def_id "
        "WHERE si.id = $1 AND si.storage_id = $2 FOR UPDATE",
        {std::to_string(firearmInstanceId), std::to_string(layer1Id)});
    if (!fwRes.ok() || fwRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "FIREARM_NOT_IN_LAYER1";
        return out;
    }

    double durability = fwRes.getDouble(0, 0, 100.0);
    int32_t internalAmmo = fwRes.getInt32(0, 1, 0);
    Json::Value meta = core::ParseJsonOrDefault(fwRes.getString(0, 2));
    std::string weaponCode = fwRes.getString(0, 3);
    std::string caliberCode = fwRes.getString(0, 4);
    uint32_t modFlags = meta.get("mod_flags", 0).asUInt();
    bool isSuppressed = ((modFlags & domain::WEAPON_MOD_SUPPRESSOR) != 0) || (weaponCode == "WEAPON_SILENCED_9MM");

    if (meta.get("jammed", false).asBool())
    {
        out["ok"] = false;
        out["error"] = "WEAPON_JAMMED";
        return out;
    }

    // Consume 1 physical caliber cartridge from PLAYER_LAYER1 (Phase 14) or internal ammo_count fallback
    bool consumedRound = false;
    int32_t remainingCaliberRounds = 0;

    if (!caliberCode.empty() && caliberCode != "NONE")
    {
        auto calRes = conn.execParams(
            "SELECT si.id, si.amount FROM storage_items si "
            "JOIN item_definitions d ON d.id = si.item_def_id "
            "WHERE si.storage_id = $1 AND d.code_name = $2 ORDER BY si.id ASC FOR UPDATE",
            {std::to_string(layer1Id), caliberCode});

        if (calRes.ok() && calRes.rowCount() > 0)
        {
            int64_t stackId = calRes.getInt64(0, 0);
            int32_t stackAmt = calRes.getInt32(0, 1);
            if (stackAmt <= 1)
            {
                (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(stackId)});
            }
            else
            {
                (void)conn.execParams("UPDATE storage_items SET amount = amount - 1 WHERE id = $1", {std::to_string(stackId)});
            }
            consumedRound = true;
            for (int i = 0; i < calRes.rowCount(); ++i)
            {
                remainingCaliberRounds += calRes.getInt32(i, 1);
            }
            remainingCaliberRounds -= 1;
        }
    }

    if (!consumedRound)
    {
        if (internalAmmo <= 0)
        {
            out["ok"] = false;
            out["error"] = "OUT_OF_AMMUNITION";
            return out;
        }
        internalAmmo -= 1;
        remainingCaliberRounds = internalAmmo;
    }

    // Degrade durability (-30% wear for Role #6 The Shell-Shocked Veteran)
    double wear = 0.04;
    if (roleId == 6) wear *= 0.70;
    durability = std::max(0.0, durability - wear);

    bool jammedNow = false;
    if (durability < 30.0)
    {
        double jamChancePct = (30.0 - durability) * 0.8;
        if ((modFlags & domain::WEAPON_MOD_EXTENDED_MAG) != 0)
        {
            jamChancePct *= 0.85; // -15% jam chance with Extended Mag
        }
        static thread_local std::mt19937 rng{std::random_device{}()};
        std::uniform_real_distribution<double> dist(0.0, 100.0);
        if (dist(rng) < jamChancePct)
        {
            jammedNow = true;
            meta["jammed"] = true;
        }
    }

    (void)conn.execParams(
        "UPDATE storage_items SET durability = $1, ammo_count = $2, meta = $3::jsonb WHERE id = $4",
        {std::to_string(durability),
         std::to_string(internalAmmo),
         core::JsonToString(meta),
         std::to_string(firearmInstanceId)});

    // Spawn BULLET_CASING forensic evidence if not suppressed (TTL = 45 min)
    int64_t casingEvidenceId = 0;
    if (!isSuppressed)
    {
        int64_t serial = meta.get("serial", 0).asInt64();
        auto evIns = conn.execParams(
            "INSERT INTO forensic_evidence ("
            "realm_id, evidence_type, suspect_char_id, weapon_serial, pos_x, pos_y, pos_z, "
            "interior_code, dimension_id, expires_at"
            ") VALUES ($1, 'BULLET_CASING', $2, $3, $4, $5, $6, $7, $8, NOW() + INTERVAL '45 minutes') RETURNING id",
            {realmId,
             std::to_string(charId),
             std::to_string(serial),
             std::to_string(posX),
             std::to_string(posY),
             std::to_string(posZ),
             interiorCode,
             std::to_string(dimensionId)});
        if (evIns.ok() && evIns.rowCount() > 0)
        {
            casingEvidenceId = evIns.getInt64(0, 0);
        }
    }

    StorageMetrics l1Metrics = StorageService::CalculateStorageMetrics(conn, layer1Id, 0);
    tx.commit();

    out["ok"] = true;
    out["weapon_code"] = weaponCode;
    out["caliber_code"] = caliberCode;
    out["remaining_rounds"] = remainingCaliberRounds;
    out["disarm_client_model"] = (remainingCaliberRounds == 0);
    out["durability"] = durability;
    out["jammed"] = jammedNow;
    out["suppressed"] = isSuppressed;
    out["casing_evidence_id"] = static_cast<Json::Int64>(casingEvidenceId);
    out["new_layer1_weight_g"] = static_cast<Json::Int64>(l1Metrics.currentWeightG);
    return out;
}

Json::Value CharacterService::ModifyFirearmAttachment(
    const std::string &realmId,
    int64_t charId,
    int64_t firearmInstanceId,
    const std::string &action,
    const std::string &modItemCode)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT c.layer1_storage_id, c.layer2_storage_id, s.gunsmithing "
        "FROM characters c JOIN character_skills s ON s.char_id = c.id "
        "WHERE c.id = $1 AND c.realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }

    int64_t layer1Id = cRes.getInt64(0, 0);
    int64_t layer2Id = cRes.getInt64(0, 1);
    int32_t gunsmithing = cRes.getInt32(0, 2, 0);

    auto fwRes = conn.execParams(
        "SELECT si.durability, si.meta, d.code_name, d.base_weight_g, si.ammo_count, d.ammo_unit_weight_g "
        "FROM storage_items si JOIN item_definitions d ON d.id = si.item_def_id "
        "WHERE si.id = $1 AND si.storage_id = $2 AND d.category = 'FIREARM' FOR UPDATE",
        {std::to_string(firearmInstanceId), std::to_string(layer1Id)});
    if (!fwRes.ok() || fwRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "FIREARM_NOT_FOUND_IN_LAYER1";
        return out;
    }

    double durability = fwRes.getDouble(0, 0, 100.0);
    Json::Value meta = core::ParseJsonOrDefault(fwRes.getString(0, 1));
    int32_t baseWeightG = fwRes.getInt32(0, 3);
    int32_t ammoCount = fwRes.getInt32(0, 4);
    int32_t ammoWeightG = fwRes.getInt32(0, 5);
    uint32_t modFlags = meta.get("mod_flags", 0).asUInt();

    if (action == "ATTACH_MOD")
    {
        uint32_t flag = modCodeToFlag(modItemCode);
        if (flag == 0 || (modFlags & flag) != 0)
        {
            out["ok"] = false;
            out["error"] = "MOD_INVALID_OR_ALREADY_INSTALLED";
            return out;
        }
        auto modRes = conn.execParams(
            "SELECT si.id, si.amount FROM storage_items si "
            "JOIN item_definitions d ON d.id = si.item_def_id "
            "WHERE si.storage_id IN ($1, $2) AND d.code_name = $3 ORDER BY si.id ASC LIMIT 1 FOR UPDATE",
            {std::to_string(layer1Id), std::to_string(layer2Id), modItemCode});
        if (!modRes.ok() || modRes.rowCount() == 0)
        {
            out["ok"] = false;
            out["error"] = "MOD_ITEM_NOT_IN_INVENTORY";
            return out;
        }
        int64_t modInstId = modRes.getInt64(0, 0);
        if (modRes.getInt32(0, 1) <= 1)
        {
            (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(modInstId)});
        }
        else
        {
            (void)conn.execParams("UPDATE storage_items SET amount = amount - 1 WHERE id = $1", {std::to_string(modInstId)});
        }
        modFlags |= flag;
        meta["mod_flags"] = modFlags;
    }
    else if (action == "DETACH_MOD")
    {
        uint32_t flag = modCodeToFlag(modItemCode);
        std::string returnCode = flagToModCode(flag);
        if (flag == 0 || (modFlags & flag) == 0 || returnCode.empty())
        {
            out["ok"] = false;
            out["error"] = "MOD_NOT_INSTALLED";
            return out;
        }
        modFlags &= ~flag;
        meta["mod_flags"] = modFlags;
        (void)StorageService::GiveItemInTx(
            conn, realmId, layer1Id, returnCode, 1, 0, 100.0, Json::Value(Json::objectValue), charId);
    }
    else if (action == "CLEAN_OIL")
    {
        auto oilRes = conn.execParams(
            "SELECT si.id, si.amount FROM storage_items si "
            "JOIN item_definitions d ON d.id = si.item_def_id "
            "WHERE si.storage_id IN ($1, $2) AND d.code_name = 'TOOL_WEAPON_OIL' ORDER BY si.id ASC LIMIT 1 FOR UPDATE",
            {std::to_string(layer1Id), std::to_string(layer2Id)});
        if (!oilRes.ok() || oilRes.rowCount() == 0)
        {
            out["ok"] = false;
            out["error"] = "WEAPON_OIL_REQUIRED";
            return out;
        }
        int64_t oilId = oilRes.getInt64(0, 0);
        if (oilRes.getInt32(0, 1) <= 1)
        {
            (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(oilId)});
        }
        else
        {
            (void)conn.execParams("UPDATE storage_items SET amount = amount - 1 WHERE id = $1", {std::to_string(oilId)});
        }
        durability = std::min(100.0, durability + 35.0);
        meta["jammed"] = false;
    }
    else if (action == "CLEAR_JAM")
    {
        meta["jammed"] = false;
    }
    else if (action == "FILE_SERIAL")
    {
        if (gunsmithing < 400)
        {
            out["ok"] = false;
            out["error"] = "GUNSMITHING_400_REQUIRED";
            return out;
        }
        meta["serial"] = 0;
        meta["serial_status"] = "FILED_SERIAL";
    }
    else if (action == "DISASSEMBLE")
    {
        if (gunsmithing < 500)
        {
            out["ok"] = false;
            out["error"] = "GUNSMITHING_500_REQUIRED";
            return out;
        }
        (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(firearmInstanceId)});
        (void)StorageService::GiveItemInTx(
            conn, realmId, layer1Id, "INT_STEEL_SHEET", 1, 0, 100.0, Json::Value(Json::objectValue), charId);
        (void)StorageService::GiveItemInTx(
            conn, realmId, layer1Id, "INT_SPRINGS_PINS", 1, 0, 100.0, Json::Value(Json::objectValue), charId);
        tx.commit();
        out["ok"] = true;
        out["disassembled"] = true;
        return out;
    }
    else
    {
        out["ok"] = false;
        out["error"] = "UNKNOWN_FIREARM_ACTION";
        return out;
    }

    (void)conn.execParams(
        "UPDATE storage_items SET durability = $1, meta = $2::jsonb WHERE id = $3",
        {std::to_string(durability), core::JsonToString(meta), std::to_string(firearmInstanceId)});

    int64_t effectiveWeightG = StorageService::CalculateItemInstanceWeightG(
        baseWeightG, 1, ammoCount, ammoWeightG, meta);

    tx.commit();
    out["ok"] = true;
    out["action"] = action;
    out["mod_flags"] = modFlags;
    out["durability"] = durability;
    out["effective_weight_g"] = static_cast<Json::Int64>(effectiveWeightG);
    out["meta"] = meta;
    return out;
}

Json::Value CharacterService::AdminGrantOutfitItem(
    const std::string &realmId,
    int64_t adminAccountId,
    int64_t actorCharId,
    int64_t targetCharId,
    const std::string &outfitCode,
    const Json::Value &outfitMeta,
    int64_t forceItemId,
    bool writeAudit)
{
    Json::Value out;
    if (targetCharId <= 0 || outfitCode.empty())
    {
        out["ok"] = false;
        out["error"] = "INVALID_OUTFIT_GRANT_PARAMETERS";
        return out;
    }

    if (adminAccountId > 0)
    {
        bool allowed =
            AuthRbacService::HasPermission(adminAccountId, "INV_GIVE_ITEM") ||
            AuthRbacService::HasPermission(adminAccountId, "ADMIN_PERM_INV_GIVE_ITEM") ||
            AuthRbacService::HasPermission(adminAccountId, "PLAYER_SET_SKIN") ||
            AuthRbacService::HasPermission(adminAccountId, "ADMIN_PERM_PLAYER_SET_SKIN");
        if (!allowed)
        {
            out["ok"] = false;
            out["error"] = "ADMIN_DENIED_MISSING_OUTFIT_PERMISSION";
            return out;
        }
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT account_id, layer1_storage_id, layer2_storage_id, outfit_code "
        "FROM characters WHERE id = $1 AND realm_id = $2",
        {std::to_string(targetCharId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "TARGET_CHARACTER_NOT_FOUND";
        return out;
    }

    int64_t targetAccountId = cRes.getInt64(0, 0, 0);
    int64_t layer1Id = cRes.getInt64(0, 1, 0);
    int64_t layer2Id = cRes.getInt64(0, 2, 0);

    auto defRes = conn.execParams(
        "SELECT id, base_weight_g, base_volume_ml, can_layer2 "
        "FROM item_definitions WHERE code_name = 'GEAR_CLOTHING_OUTFIT' LIMIT 1",
        {});
    if (!defRes.ok() || defRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "OUTFIT_DEFINITION_NOT_FOUND";
        return out;
    }

    int32_t itemDefId = defRes.getInt32(0, 0, 91);
    int64_t baseWeightG = defRes.getInt64(0, 1, 3000);
    int64_t baseVolumeMl = defRes.getInt64(0, 2, 3000);
    bool canLayer2 = defRes.getBool(0, 3, false);

    // Deterministic ascending lock across Layer 1 & Layer 2 storages
    auto lockRes = conn.execParams(
        "SELECT id, storage_type, max_weight_g, max_volume_ml "
        "FROM storages WHERE id IN ($1, $2) AND realm_id = $3 ORDER BY id ASC FOR UPDATE",
        {std::to_string(layer1Id), std::to_string(layer2Id), realmId});
    if (!lockRes.ok() || lockRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "TARGET_STORAGE_NOT_FOUND";
        return out;
    }

    int64_t l1MaxWeightG = 0;
    int64_t l1MaxVolumeMl = 0;
    int64_t l2MaxWeightG = 0;
    int64_t l2MaxVolumeMl = 0;
    for (int i = 0; i < lockRes.rowCount(); ++i)
    {
        int64_t sid = lockRes.getInt64(i, 0);
        if (sid == layer1Id)
        {
            l1MaxWeightG = lockRes.getInt64(i, 2);
            l1MaxVolumeMl = lockRes.getInt64(i, 3);
        }
        else if (sid == layer2Id)
        {
            l2MaxWeightG = lockRes.getInt64(i, 2);
            l2MaxVolumeMl = lockRes.getInt64(i, 3);
        }
    }

    Json::Value meta = outfitMeta.isObject() ? outfitMeta : Json::Value(Json::objectValue);
    meta["outfit_code"] = outfitCode;
    meta["equipped"] = false;
    meta["meta_int2"] = 0;
    if (!meta.isMember("meta_str") || meta["meta_str"].asString().empty())
    {
        meta["meta_str"] = outfitCode;
    }

    int64_t chosenStorageId = 0;
    std::string chosenStorageType = "PLAYER_LAYER1";
    int64_t itemInstanceId = 0;

    // Idempotent path when game node pre-allocated forceItemId via Storage_GiveItem
    if (forceItemId > 0)
    {
        auto exRes = conn.execParams(
            "SELECT storage_id FROM storage_items WHERE id = $1 FOR UPDATE",
            {std::to_string(forceItemId)});
        if (exRes.ok() && exRes.rowCount() > 0)
        {
            chosenStorageId = exRes.getInt64(0, 0);
            chosenStorageType = (chosenStorageId == layer2Id) ? "PLAYER_LAYER2" : "PLAYER_LAYER1";
            (void)conn.execParams(
                "UPDATE storage_items SET item_def_id = $1, amount = 1, durability = 100.0, "
                "ammo_count = 0, meta = $2::jsonb WHERE id = $3",
                {std::to_string(itemDefId), core::JsonToString(meta), std::to_string(forceItemId)});
            itemInstanceId = forceItemId;
        }
    }

    if (itemInstanceId == 0)
    {
        StorageMetrics l1Metrics = StorageService::CalculateStorageMetrics(conn, layer1Id, 0);
        if (l1Metrics.currentWeightG + baseWeightG <= l1MaxWeightG &&
            l1Metrics.currentVolumeMl + baseVolumeMl <= l1MaxVolumeMl)
        {
            chosenStorageId = layer1Id;
            chosenStorageType = "PLAYER_LAYER1";
        }
        else if (canLayer2 && layer2Id > 0)
        {
            StorageMetrics l2Metrics = StorageService::CalculateStorageMetrics(conn, layer2Id, 0);
            if (l2Metrics.currentWeightG + baseWeightG <= l2MaxWeightG &&
                l2Metrics.currentVolumeMl + baseVolumeMl <= l2MaxVolumeMl)
            {
                chosenStorageId = layer2Id;
                chosenStorageType = "PLAYER_LAYER2";
            }
        }

        if (chosenStorageId <= 0)
        {
            out["ok"] = false;
            out["error"] = "STORAGE_CAPACITY_EXCEEDED";
            out["required_weight_g"] = static_cast<Json::Int64>(baseWeightG);
            out["required_volume_ml"] = static_cast<Json::Int64>(baseVolumeMl);
            return out;
        }

        core::PgResult ins(nullptr);
        if (forceItemId > 0)
        {
            ins = conn.execParams(
                "INSERT INTO storage_items (id, storage_id, item_def_id, amount, durability, ammo_count, meta) "
                "VALUES ($1, $2, $3, 1, 100.0, 0, $4::jsonb) "
                "ON CONFLICT (id) DO UPDATE SET storage_id = EXCLUDED.storage_id, meta = EXCLUDED.meta RETURNING id",
                {std::to_string(forceItemId),
                 std::to_string(chosenStorageId),
                 std::to_string(itemDefId),
                 core::JsonToString(meta)});
            (void)conn.execSimple("SELECT setval('storage_items_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM storage_items), 1), true)");
        }
        else
        {
            ins = conn.execParams(
                "INSERT INTO storage_items (storage_id, item_def_id, amount, durability, ammo_count, meta) "
                "VALUES ($1, $2, 1, 100.0, 0, $3::jsonb) RETURNING id",
                {std::to_string(chosenStorageId),
                 std::to_string(itemDefId),
                 core::JsonToString(meta)});
        }

        if (!ins.ok() || ins.rowCount() == 0)
        {
            out["ok"] = false;
            out["error"] = "OUTFIT_ITEM_INSERT_FAILED";
            return out;
        }
        itemInstanceId = ins.getInt64(0, 0);
    }

    if (writeAudit)
    {
        core::WriteAuditLog(
            conn, realmId,
            actorCharId > 0 ? std::optional<int64_t>(actorCharId) : std::nullopt,
            adminAccountId > 0 ? std::optional<int64_t>(adminAccountId) : std::nullopt,
            targetAccountId > 0 ? std::optional<int64_t>(targetAccountId) : std::nullopt,
            targetCharId,
            "ADMIN_GIVE_OUTFIT_ITEM",
            adminAccountId > 0 ? ("ADMIN_" + std::to_string(adminAccountId)) : "ADMIN_CONSOLE",
            "STORAGE_" + std::to_string(chosenStorageId),
            itemDefId,
            1,
            "Issued GEAR_CLOTHING_OUTFIT (" + outfitCode + ") into " + chosenStorageType,
            meta);
    }

    if (!tx.commit())
    {
        out["ok"] = false;
        out["error"] = "OUTFIT_GRANT_COMMIT_FAILED";
        return out;
    }

    out["ok"] = true;
    out["item_instance_id"] = static_cast<Json::Int64>(itemInstanceId);
    out["insert_id"] = static_cast<Json::Int64>(itemInstanceId);
    out["item_def_id"] = itemDefId;
    out["storage_id"] = static_cast<Json::Int64>(chosenStorageId);
    out["storage_type"] = chosenStorageType;
    out["outfit_code"] = outfitCode;
    out["equipped"] = false;
    return out;
}

} // namespace sarp::services

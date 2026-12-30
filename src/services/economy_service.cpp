#include "services/economy_service.hpp"
#include "core/config.hpp"
#include "core/db_pool.hpp"
#include "domain/models.hpp"
#include "domain/role_registry.hpp"
#include "services/storage_service.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <random>
#include <sstream>

namespace sarp::services
{

namespace
{
bool deductCharacterCleanCashInTx(const core::ScopedPgConn &conn, int64_t layer1StorageId, int64_t requiredUsd)
{
    if (requiredUsd <= 0)
    {
        return true;
    }
    auto res = conn.execParams(
        "SELECT id, amount FROM storage_items "
        "WHERE storage_id = $1 AND item_def_id = 73 "
        "AND COALESCE(meta->>'currency', 'USD') = 'USD' "
        "AND COALESCE((meta->>'is_dirty')::boolean, FALSE) = FALSE "
        "ORDER BY id ASC FOR UPDATE",
        {std::to_string(layer1StorageId)});

    int64_t totalAvailable = 0;
    for (int i = 0; i < res.rowCount(); ++i)
    {
        totalAvailable += res.getInt64(i, 1);
    }
    if (totalAvailable < requiredUsd)
    {
        return false;
    }

    int64_t remainingToDeduct = requiredUsd;
    for (int i = 0; i < res.rowCount() && remainingToDeduct > 0; ++i)
    {
        int64_t rowId = res.getInt64(i, 0);
        int64_t rowAmt = res.getInt64(i, 1);
        if (rowAmt <= remainingToDeduct)
        {
            (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(rowId)});
            remainingToDeduct -= rowAmt;
        }
        else
        {
            (void)conn.execParams(
                "UPDATE storage_items SET amount = amount - $1 WHERE id = $2",
                {std::to_string(remainingToDeduct), std::to_string(rowId)});
            remainingToDeduct = 0;
        }
    }
    return true;
}

bool consumeItemByCodeInTx(const core::ScopedPgConn &conn, int64_t storageId, const std::string &codeName, int32_t neededAmount)
{
    if (neededAmount <= 0)
    {
        return true;
    }
    auto res = conn.execParams(
        "SELECT si.id, si.amount FROM storage_items si "
        "JOIN item_definitions d ON d.id = si.item_def_id "
        "WHERE si.storage_id = $1 AND d.code_name = $2 ORDER BY si.id ASC FOR UPDATE",
        {std::to_string(storageId), codeName});

    int32_t total = 0;
    for (int i = 0; i < res.rowCount(); ++i)
    {
        total += res.getInt32(i, 1);
    }
    if (total < neededAmount)
    {
        return false;
    }

    int32_t rem = neededAmount;
    for (int i = 0; i < res.rowCount() && rem > 0; ++i)
    {
        int64_t rowId = res.getInt64(i, 0);
        int32_t rowAmt = res.getInt32(i, 1);
        if (rowAmt <= rem)
        {
            (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(rowId)});
            rem -= rowAmt;
        }
        else
        {
            (void)conn.execParams(
                "UPDATE storage_items SET amount = amount - $1 WHERE id = $2",
                {std::to_string(rem), std::to_string(rowId)});
            rem = 0;
        }
    }
    return true;
}

std::pair<int32_t, int32_t> calculatePortBuySellPrices(int32_t refPriceUsd, int64_t currentStock, int64_t targetStock, double spreadPct)
{
    double ratio = static_cast<double>(targetStock) / static_cast<double>(std::max<int64_t>(0, currentStock) + 1);
    double clampedRatio = std::clamp(ratio, 0.35, 3.00);
    double pMid = static_cast<double>(refPriceUsd) * clampedRatio;
    int32_t pBuy = std::max(1, static_cast<int32_t>(std::ceil(pMid * (1.0 + spreadPct))));
    int32_t pSell = std::max(1, static_cast<int32_t>(std::floor(pMid * (1.0 - spreadPct))));
    return {pBuy, pSell};
}
} // namespace

DynamicYieldResult EconomyService::CalculateDynamicNodeYield(
    int32_t roleId,
    const std::string &enterpriseType,
    bool isRegistered,
    int32_t relevantSkillValue,
    double toolDurability,
    double hunger,
    double thirst,
    bool isOverencumbered,
    int32_t worldHour,
    bool isStormyWeather,
    int64_t remainingWeightCapacityG,
    int64_t remainingVolumeCapacityMl,
    int32_t unitWeightG,
    int32_t unitVolumeMl)
{
    DynamicYieldResult res;
    static thread_local std::mt19937 rng{std::random_device{}()};
    std::uniform_int_distribution<int32_t> baseDist(6, 14);
    std::uniform_int_distribution<int32_t> critDist(1, 100);

    // 1. Base Node Roll (6..14 units)
    res.baseRoll = baseDist(rng);

    // 2. Character Skill (0..1000 -> 0%..+40% yield, +0.04% per skill point)
    int32_t clampedSkill = std::clamp(relevantSkillValue, 0, 1000);
    res.skillBonusPct = static_cast<double>(clampedSkill) * 0.04;

    // 3. Tool Quality & Condition (> 80% -> +15%, < 30% -> -25%)
    if (toolDurability > 80.0)
    {
        res.toolBonusPct = 15.0;
    }
    else if (toolDurability < 30.0)
    {
        res.toolBonusPct = -25.0;
    }

    // 4. Character Physical & Survival State
    if (hunger > 70.0 && thirst > 70.0)
    {
        res.vitalsBonusPct += 10.0;
    }
    else if (hunger < 25.0 || thirst < 25.0)
    {
        res.vitalsBonusPct -= 20.0;
    }
    if (isOverencumbered)
    {
        res.vitalsBonusPct -= 25.0;
    }

    // 5. Role Perks & Environmental Context
    if (roleId == 20 && (enterpriseType == "MINE_ORE" || enterpriseType == "SAWMILL"))
    {
        res.roleEnvBonusPct += 35.0; // The Coal Miner +35% on ore/timber
    }
    if (roleId == 15 && (enterpriseType == "WORKBENCH_CHEM" || !isRegistered))
    {
        res.roleEnvBonusPct += 40.0; // The Trailer Park Chemist +40% on chemical/clandestine labs
    }
    if (roleId == 19 && (enterpriseType == "SAWMILL" || enterpriseType == "FARM" || enterpriseType == "MINE_ORE"))
    {
        res.roleEnvBonusPct += 20.0; // The Swamp Redneck +20% on outdoor rural/forest nodes
    }

    bool isNightHours = (worldHour >= 0 && worldHour <= 5);
    if (enterpriseType == "FARM" && (isStormyWeather || isNightHours))
    {
        res.roleEnvBonusPct -= 15.0;
    }
    if (!isRegistered && isNightHours)
    {
        res.roleEnvBonusPct += 10.0; // Indoor clandestine lab +10% night stealth efficiency
    }

    // 6. Rich Vein / Poor Seam Roll (10% chance 1.5x, 10% chance 0.7x)
    int32_t critRoll = critDist(rng);
    if (critRoll <= 10)
    {
        res.seamMultiplier = 1.5;
        res.seamLabel = "Rich Vein / Bumper Crop (1.5x)";
    }
    else if (critRoll >= 91)
    {
        res.seamMultiplier = 0.7;
        res.seamLabel = "Poor Seam / Low Purity (0.7x)";
    }

    double totalBonusPct = res.skillBonusPct + res.toolBonusPct + res.vitalsBonusPct + res.roleEnvBonusPct;
    double rawUnits = static_cast<double>(res.baseRoll) *
                      std::max(0.25, 1.0 + (totalBonusPct / 100.0)) *
                      res.seamMultiplier;
    int32_t computedUnits = std::max(1, static_cast<int32_t>(std::llround(rawUnits)));

    // Cap output to remaining PLAYER_LAYER1 weight and volume capacity
    if (unitWeightG > 0 && remainingWeightCapacityG > 0)
    {
        int32_t maxByWeight = static_cast<int32_t>(remainingWeightCapacityG / unitWeightG);
        computedUnits = std::min(computedUnits, std::max(1, maxByWeight));
    }
    if (unitVolumeMl > 0 && remainingVolumeCapacityMl > 0)
    {
        int32_t maxByVol = static_cast<int32_t>(remainingVolumeCapacityMl / unitVolumeMl);
        computedUnits = std::min(computedUnits, std::max(1, maxByVol));
    }

    res.finalUnits = std::max(1, computedUnits);

    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1)
        << "[Harvest Yield: " << res.finalUnits << " units] Base: " << res.baseRoll
        << " | Skill: +" << res.skillBonusPct << "%"
        << " | Tool: " << (res.toolBonusPct >= 0.0 ? "+" : "") << res.toolBonusPct << "%"
        << " | Vitals: " << (res.vitalsBonusPct >= 0.0 ? "+" : "") << res.vitalsBonusPct << "%"
        << " | Role/Env: " << (res.roleEnvBonusPct >= 0.0 ? "+" : "") << res.roleEnvBonusPct << "%"
        << " | " << res.seamLabel;
    res.breakdownText = oss.str();
    return res;
}

Json::Value EconomyService::HarvestWorkNode(
    const std::string &realmId,
    int64_t charId,
    int32_t enterpriseId,
    int32_t nodeIndex,
    int32_t worldHour,
    bool isStormyWeather)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT c.role_id, c.hunger, c.thirst, c.layer1_storage_id, "
        "s.muscle, s.mining_logging, s.chemistry, s.survivalism "
        "FROM characters c JOIN character_skills s ON s.char_id = c.id "
        "WHERE c.id = $1 AND c.realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }

    int32_t roleId = cRes.getInt32(0, 0, 1);
    double hunger = cRes.getDouble(0, 1, 100.0);
    double thirst = cRes.getDouble(0, 2, 100.0);
    int64_t layer1Id = cRes.getInt64(0, 3);
    int32_t muscle = cRes.getInt32(0, 4, 100);
    int32_t miningLogging = cRes.getInt32(0, 5, 0);
    int32_t chemistry = cRes.getInt32(0, 6, 0);
    int32_t survivalism = cRes.getInt32(0, 7, 0);

    // Role #25 The Spoiled Trust-Fund Kid cannot perform manual extraction labor at mines or sawmills
    auto entRes = conn.execParams(
        "SELECT enterprise_type, require_tool, yield_item_def_id, is_registered "
        "FROM enterprises WHERE id = $1 AND realm_id = $2",
        {std::to_string(enterpriseId), realmId});
    if (!entRes.ok() || entRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ENTERPRISE_NOT_FOUND";
        return out;
    }

    std::string entType = entRes.getString(0, 0);
    bool requireTool = entRes.getBool(0, 1, false);
    int32_t yieldItemId = entRes.getInt32(0, 2, 77);
    bool isRegistered = entRes.getBool(0, 3, true);

    if (roleId == 25 && (entType == "MINE_ORE" || entType == "SAWMILL"))
    {
        out["ok"] = false;
        out["error"] = "TRUST_FUND_ROLE_CANNOT_DO_MANUAL_EXTRACTION";
        return out;
    }

    auto nodeRes = conn.execParams(
        "SELECT output_item_id FROM enterprise_work_points "
        "WHERE enterprise_id = $1 AND node_index = $2 AND realm_id = $3",
        {std::to_string(enterpriseId), std::to_string(nodeIndex), realmId});
    if (nodeRes.ok() && nodeRes.rowCount() > 0 && nodeRes.getInt32(0, 0, 0) > 0)
    {
        yieldItemId = nodeRes.getInt32(0, 0);
    }

    // Check and degrade extraction tool durability by 1.5%
    double toolDurability = 85.0;
    if (requireTool)
    {
        auto toolRes = conn.execParams(
            "SELECT si.id, si.durability FROM storage_items si "
            "JOIN item_definitions d ON d.id = si.item_def_id "
            "WHERE si.storage_id = $1 AND d.code_name IN ('TOOL_MINING_PICKAXE', 'MELEE_CHAINSAW', 'MELEE_SHOVEL', 'TOOL_WRENCH_KIT') "
            "ORDER BY si.durability DESC LIMIT 1 FOR UPDATE",
            {std::to_string(layer1Id)});
        if (!toolRes.ok() || toolRes.rowCount() == 0)
        {
            out["ok"] = false;
            out["error"] = "EXTRACTION_TOOL_REQUIRED";
            return out;
        }
        int64_t toolInstId = toolRes.getInt64(0, 0);
        toolDurability = toolRes.getDouble(0, 1, 100.0);
        double newToolDur = std::max(0.0, toolDurability - 1.5);
        (void)conn.execParams(
            "UPDATE storage_items SET durability = $1 WHERE id = $2",
            {std::to_string(newToolDur), std::to_string(toolInstId)});
    }

    auto itemDefRes = conn.execParams(
        "SELECT code_name, display_name, base_weight_g, base_volume_ml FROM item_definitions WHERE id = $1",
        {std::to_string(yieldItemId)});
    if (!itemDefRes.ok() || itemDefRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "YIELD_ITEM_NOT_FOUND";
        return out;
    }
    std::string outCode = itemDefRes.getString(0, 0);
    std::string outName = itemDefRes.getString(0, 1);
    int32_t unitWeightG = itemDefRes.getInt32(0, 2, 1000);
    int32_t unitVolumeMl = itemDefRes.getInt32(0, 3, 1000);

    StorageMetrics l1 = StorageService::CalculateStorageMetrics(conn, layer1Id, 0);
    int64_t maxCarryG = domain::CalculateMaxCarryWeightG(muscle, roleId);
    bool isOverencumbered = (l1.currentWeightG > maxCarryG);
    int64_t remWeightCapG = std::max<int64_t>(0, l1.maxWeightG - l1.currentWeightG);
    int64_t remVolCapMl = std::max<int64_t>(0, l1.maxVolumeMl - l1.currentVolumeMl);

    int32_t relevantSkill = miningLogging;
    if (entType == "WORKBENCH_CHEM" || entType == "OIL_RIG" || entType == "REFINERY") relevantSkill = chemistry;
    else if (entType == "FARM") relevantSkill = survivalism;

    DynamicYieldResult dyn = CalculateDynamicNodeYield(
        roleId, entType, isRegistered, relevantSkill, toolDurability,
        hunger, thirst, isOverencumbered, worldHour, isStormyWeather,
        remWeightCapG, remVolCapMl, unitWeightG, unitVolumeMl);

    Json::Value grantRes = StorageService::GiveItemInTx(
        conn, realmId, layer1Id, outCode, dyn.finalUnits, 0, 100.0, Json::Value(Json::objectValue), charId);
    if (!grantRes["ok"].asBool())
    {
        return grantRes;
    }

    tx.commit();
    out["ok"] = true;
    out["enterprise_id"] = enterpriseId;
    out["node_index"] = nodeIndex;
    out["output_code_name"] = outCode;
    out["output_display_name"] = outName;
    out["yield_units"] = dyn.finalUnits;
    out["base_roll"] = dyn.baseRoll;
    out["skill_bonus_pct"] = dyn.skillBonusPct;
    out["tool_bonus_pct"] = dyn.toolBonusPct;
    out["vitals_bonus_pct"] = dyn.vitalsBonusPct;
    out["role_env_bonus_pct"] = dyn.roleEnvBonusPct;
    out["seam_multiplier"] = dyn.seamMultiplier;
    out["seam_label"] = dyn.seamLabel;
    out["breakdown"] = dyn.breakdownText;
    return out;
}

Json::Value EconomyService::DeliverExtractedResources(
    const std::string &realmId,
    int64_t charId,
    int32_t enterpriseId,
    const std::string &itemCodeName,
    int32_t amount)
{
    Json::Value out;
    if (amount <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_DELIVERY_AMOUNT";
        return out;
    }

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

    auto entRes = conn.execParams(
        "SELECT warehouse_storage_id, reserve_usd, wage_per_kg_usd, ownership "
        "FROM enterprises WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(enterpriseId), realmId});
    if (!entRes.ok() || entRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ENTERPRISE_NOT_FOUND";
        return out;
    }
    int64_t warehouseId = entRes.getInt64(0, 0);
    int64_t reserveUsd = entRes.getInt64(0, 1);
    int32_t wagePerKgUsd = entRes.getInt32(0, 2);
    std::string ownership = entRes.getString(0, 3);

    auto defRes = conn.execParams(
        "SELECT id, base_weight_g FROM item_definitions WHERE code_name = $1",
        {itemCodeName});
    if (!defRes.ok() || defRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ITEM_DEFINITION_NOT_FOUND";
        return out;
    }
    int32_t baseWeightG = defRes.getInt32(0, 1, 1000);

    // Consume extracted commodity from worker's Layer 1 and place into enterprise warehouse
    if (!consumeItemByCodeInTx(conn, layer1Id, itemCodeName, amount))
    {
        out["ok"] = false;
        out["error"] = "INSUFFICIENT_COMMODITY_IN_LAYER1";
        return out;
    }

    Json::Value whGrant = StorageService::GiveItemInTx(
        conn, realmId, warehouseId, itemCodeName, amount, 0, 100.0, Json::Value(Json::objectValue), charId);
    if (!whGrant["ok"].asBool())
    {
        return whGrant;
    }

    int64_t totalWeightKg = std::max<int64_t>(1, (static_cast<int64_t>(amount) * baseWeightG) / 1000LL);
    int64_t calculatedWageUsd = totalWeightKg * static_cast<int64_t>(wagePerKgUsd);

    // Role #5 The Average Joe receives +20% wage bonus on state jobs
    if (roleId == 5 && ownership == "STATE")
    {
        calculatedWageUsd = (calculatedWageUsd * 120LL) / 100LL;
    }

    // Zero-Faucet Invariant: wages are paid STRICTLY out of the enterprise's reserve_usd!
    bool wagePaid = false;
    int64_t actualPayoutUsd = 0;
    std::string notice;

    if (reserveUsd >= calculatedWageUsd && calculatedWageUsd > 0)
    {
        reserveUsd -= calculatedWageUsd;
        actualPayoutUsd = calculatedWageUsd;
        wagePaid = true;

        (void)conn.execParams(
            "UPDATE enterprises SET reserve_usd = $1 WHERE id = $2",
            {std::to_string(reserveUsd), std::to_string(enterpriseId)});

        Json::Value cashMeta;
        cashMeta["currency"] = "USD";
        cashMeta["is_dirty"] = false;
        (void)StorageService::GiveItemInTx(
            conn, realmId, layer1Id, "CURR_CASH_BUNDLE",
            static_cast<int32_t>(actualPayoutUsd), 0, 100.0, cashMeta, charId);

        notice = "Delivered " + std::to_string(amount) + " units (" + std::to_string(totalWeightKg) +
                 " kg) and received $" + std::to_string(actualPayoutUsd) + " USD from enterprise reserve.";
    }
    else
    {
        notice = "Delivered to warehouse, but cash payout was blocked: enterprise reserve_usd lacks sufficient working capital.";
    }

    core::WriteAuditLog(
        conn, realmId, charId, std::nullopt, std::nullopt, charId,
        "RESOURCE_DELIVERY", "CHAR_" + std::to_string(charId),
        "ENTERPRISE_" + std::to_string(enterpriseId),
        defRes.getInt32(0, 0), actualPayoutUsd, notice);

    tx.commit();
    out["ok"] = true;
    out["delivered_amount"] = amount;
    out["delivered_weight_kg"] = static_cast<Json::Int64>(totalWeightKg);
    out["wage_paid"] = wagePaid;
    out["payout_usd"] = static_cast<Json::Int64>(actualPayoutUsd);
    out["remaining_reserve_usd"] = static_cast<Json::Int64>(reserveUsd);
    out["notice"] = notice;
    return out;
}

Json::Value EconomyService::ExecuteCraftRecipe(
    const std::string &realmId,
    int64_t charId,
    int32_t recipeId,
    const std::string &stationType)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto recRes = conn.execParams(
        "SELECT r.output_item_id, r.output_amount, r.station_type, COALESCE(r.required_skill, ''), "
        "r.min_skill_level, d.code_name, d.display_name, d.category "
        "FROM craft_recipes r JOIN item_definitions d ON d.id = r.output_item_id "
        "WHERE r.id = $1",
        {std::to_string(recipeId)});
    if (!recRes.ok() || recRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "RECIPE_NOT_FOUND";
        return out;
    }

    int32_t outputAmount = recRes.getInt32(0, 1, 1);
    std::string reqStation = recRes.getString(0, 2);
    std::string reqSkill = recRes.getString(0, 3);
    int32_t minSkillLvl = recRes.getInt32(0, 4, 0);
    std::string outCodeName = recRes.getString(0, 5);
    std::string outDisplayName = recRes.getString(0, 6);
    std::string outCategory = recRes.getString(0, 7);

    if (reqStation != "HAND" && reqStation != stationType)
    {
        out["ok"] = false;
        out["error"] = "STATION_TYPE_MISMATCH";
        out["required_station"] = reqStation;
        return out;
    }

    auto charRes = conn.execParams(
        "SELECT role_id, layer1_storage_id FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!charRes.ok() || charRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }
    int32_t roleId = charRes.getInt32(0, 0, 1);
    int64_t layer1Id = charRes.getInt64(0, 1);

    if (!reqSkill.empty() && domain::IsValidSkillColumn(reqSkill))
    {
        auto skRes = conn.execParams(
            "SELECT " + reqSkill + " FROM character_skills WHERE char_id = $1",
            {std::to_string(charId)});
        int32_t charSkillVal = (skRes.ok() && skRes.rowCount() > 0) ? skRes.getInt32(0, 0, 0) : 0;
        if (charSkillVal < minSkillLvl)
        {
            out["ok"] = false;
            out["error"] = "INSUFFICIENT_CRAFTING_SKILL";
            out["required_skill"] = reqSkill;
            out["min_skill_level"] = minSkillLvl;
            out["current_skill_level"] = charSkillVal;
            return out;
        }
    }

    auto inpRes = conn.execParams(
        "SELECT ri.input_item_id, ri.input_amount, d.code_name "
        "FROM craft_recipe_inputs ri JOIN item_definitions d ON d.id = ri.input_item_id "
        "WHERE ri.recipe_id = $1",
        {std::to_string(recipeId)});

    for (int i = 0; i < inpRes.rowCount(); ++i)
    {
        int32_t needed = inpRes.getInt32(i, 1);
        std::string inCode = inpRes.getString(i, 2);

        // Role #16 The Gunrunner uses 25% less steel when crafting firearms
        if (roleId == 16 && outCategory == "FIREARM" && inCode == "INT_STEEL_SHEET" && needed > 1)
        {
            needed = std::max(1, (needed * 75) / 100);
        }

        if (!consumeItemByCodeInTx(conn, layer1Id, inCode, needed))
        {
            out["ok"] = false;
            out["error"] = "MISSING_CRAFTING_INGREDIENT";
            out["missing_item_code"] = inCode;
            out["required_amount"] = needed;
            return out;
        }
    }

    // Role #15 The Trailer Park Chemist gets +40% yield when synthesizing narcotics and pharmaceuticals
    if (roleId == 15 && (outCategory == "ILLEGAL" || reqStation == "WORKBENCH_CHEM"))
    {
        outputAmount = std::max(1, static_cast<int32_t>(std::llround(static_cast<double>(outputAmount) * 1.40)));
    }

    Json::Value grantRes = StorageService::GiveItemInTx(
        conn, realmId, layer1Id, outCodeName, outputAmount, 0, 100.0, Json::Value(Json::objectValue), charId);
    if (!grantRes["ok"].asBool())
    {
        return grantRes;
    }

    core::WriteAuditLog(
        conn, realmId, charId, std::nullopt, std::nullopt, charId,
        "CRAFT_COMPLETE", "CHAR_" + std::to_string(charId),
        "STORAGE_" + std::to_string(layer1Id),
        recRes.getInt32(0, 0), outputAmount, "Crafted " + outCodeName);

    tx.commit();
    out["ok"] = true;
    out["recipe_id"] = recipeId;
    out["output_code_name"] = outCodeName;
    out["output_display_name"] = outDisplayName;
    out["output_amount"] = outputAmount;
    return out;
}

Json::Value EconomyService::GetPortMarketQuotes(
    const std::string &realmId,
    int32_t portId)
{
    Json::Value out;
    core::ScopedPgConn conn;

    auto res = conn.execParams(
        "SELECT q.port_id, q.item_def_id, d.code_name, d.display_name, "
        "q.ref_price_usd, q.current_stock, q.target_stock, q.spread_percent, "
        "q.anchor_x, q.anchor_y, q.anchor_z, q.interior_code, q.dimension_id "
        "FROM port_market_quotes q JOIN item_definitions d ON d.id = q.item_def_id "
        "WHERE q.realm_id = $1 AND ($2::integer <= 0 OR q.port_id = $2::integer) "
        "ORDER BY q.port_id ASC, q.item_def_id ASC",
        {realmId, std::to_string(portId)});

    Json::Value quotes(Json::arrayValue);
    Json::Value terminals(Json::arrayValue);
    int32_t lastTerminalPortId = -1;

    for (int i = 0; i < res.rowCount(); ++i)
    {
        int32_t pid = res.getInt32(i, 0);
        int32_t refPrice = res.getInt32(i, 4);
        int64_t currStock = res.getInt64(i, 5);
        int64_t targStock = res.getInt64(i, 6);
        double spread = res.getDouble(i, 7, 0.12);
        double anchorX = res.getDouble(i, 8, 0.0);
        double anchorY = res.getDouble(i, 9, 0.0);
        double anchorZ = res.getDouble(i, 10, 0.0);
        std::string interiorCode = res.getString(i, 11);
        int32_t dimensionId = res.getInt32(i, 12, 0);
        auto [pBuy, pSell] = calculatePortBuySellPrices(refPrice, currStock, targStock, spread);

        Json::Value q;
        q["port_id"] = pid;
        q["item_def_id"] = res.getInt32(i, 1);
        q["code_name"] = res.getString(i, 2);
        q["display_name"] = res.getString(i, 3);
        q["ref_price_usd"] = refPrice;
        q["current_stock"] = static_cast<Json::Int64>(currStock);
        q["target_stock"] = static_cast<Json::Int64>(targStock);
        q["spread_percent"] = spread;
        q["anchor_x"] = anchorX;
        q["anchor_y"] = anchorY;
        q["anchor_z"] = anchorZ;
        q["interior_code"] = interiorCode;
        q["dimension_id"] = dimensionId;
        q["import_buy_price_usd"] = pBuy;
        q["export_sell_price_usd"] = pSell;
        quotes.append(q);

        if (pid != lastTerminalPortId)
        {
            lastTerminalPortId = pid;
            Json::Value term;
            term["port_id"] = pid;
            term["anchor_x"] = anchorX;
            term["anchor_y"] = anchorY;
            term["anchor_z"] = anchorZ;
            term["interior_code"] = interiorCode;
            term["dimension_id"] = dimensionId;
            terminals.append(term);
        }
    }

    out["ok"] = true;
    out["realm_id"] = realmId;
    out["quotes"] = quotes;
    out["terminals"] = terminals;
    return out;
}

Json::Value EconomyService::ExecutePortExport(
    const std::string &realmId,
    int64_t truckerCharId,
    int32_t sourceEnterpriseId,
    int32_t portId,
    const std::string &itemCodeName,
    int32_t amount)
{
    Json::Value out;
    if (amount <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_EXPORT_AMOUNT";
        return out;
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT role_id, layer1_storage_id FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(truckerCharId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "TRUCKER_CHARACTER_NOT_FOUND";
        return out;
    }
    int32_t roleId = cRes.getInt32(0, 0, 1);
    int64_t truckerLayer1 = cRes.getInt64(0, 1);

    auto entRes = conn.execParams(
        "SELECT warehouse_storage_id, reserve_usd FROM enterprises WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(sourceEnterpriseId), realmId});
    if (!entRes.ok() || entRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "SOURCE_ENTERPRISE_NOT_FOUND";
        return out;
    }
    int64_t warehouseId = entRes.getInt64(0, 0);
    int64_t entReserve = entRes.getInt64(0, 1);

    auto qRes = conn.execParams(
        "SELECT q.item_def_id, q.ref_price_usd, q.current_stock, q.target_stock, q.spread_percent "
        "FROM port_market_quotes q JOIN item_definitions d ON d.id = q.item_def_id "
        "WHERE q.realm_id = $1 AND q.port_id = $2 AND d.code_name = $3 FOR UPDATE",
        {realmId, std::to_string(portId), itemCodeName});
    if (!qRes.ok() || qRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "PORT_QUOTE_NOT_FOUND_FOR_COMMODITY";
        return out;
    }

    int32_t itemDefId = qRes.getInt32(0, 0);
    int32_t refPrice = qRes.getInt32(0, 1);
    int64_t currStock = qRes.getInt64(0, 2);
    int64_t targStock = qRes.getInt64(0, 3);
    double spread = qRes.getDouble(0, 4, 0.12);

    // Consume exported goods from enterprise warehouse (or trucker's Layer 1 if already loaded)
    if (!consumeItemByCodeInTx(conn, warehouseId, itemCodeName, amount))
    {
        if (!consumeItemByCodeInTx(conn, truckerLayer1, itemCodeName, amount))
        {
            out["ok"] = false;
            out["error"] = "INSUFFICIENT_CARGO_FOR_EXPORT";
            return out;
        }
    }

    auto [pBuy, pSell] = calculatePortBuySellPrices(refPrice, currStock, targStock, spread);
    int64_t totalExportValueUsd = static_cast<int64_t>(amount) * static_cast<int64_t>(pSell);

    // 90 / 5 / 5 Export Revenue Split Formula
    int64_t ownerShareUsd = (totalExportValueUsd * 90LL) / 100LL;
    int64_t truckerShareUsd = (totalExportValueUsd * 5LL) / 100LL;
    int64_t stateTariffUsd = totalExportValueUsd - ownerShareUsd - truckerShareUsd;

    // Role #14 The Long-Haul Trucker gets +20% logistics payout bonus funded from the enterprise reserve
    int64_t truckerBonusUsd = 0;
    if (roleId == 14)
    {
        truckerBonusUsd = (truckerShareUsd * 20LL) / 100LL;
    }

    int64_t newEntReserve = entReserve + ownerShareUsd - truckerBonusUsd;
    (void)conn.execParams(
        "UPDATE enterprises SET reserve_usd = $1 WHERE id = $2",
        {std::to_string(newEntReserve), std::to_string(sourceEnterpriseId)});

    // Deposit 5% state export tariff into State Government treasury (ORG_GOVERNMENT)
    (void)conn.execParams(
        "UPDATE organizations SET bank_balance_usd = bank_balance_usd + $1 "
        "WHERE realm_id = $2 AND code_name = 'ORG_GOVERNMENT'",
        {std::to_string(stateTariffUsd), realmId});

    // Pay trucker 5% (+ role bonus) in clean USD cash bundle
    int64_t totalTruckerPayout = truckerShareUsd + truckerBonusUsd;
    if (totalTruckerPayout > 0)
    {
        Json::Value cashMeta;
        cashMeta["currency"] = "USD";
        cashMeta["is_dirty"] = false;
        (void)StorageService::GiveItemInTx(
            conn, realmId, truckerLayer1, "CURR_CASH_BUNDLE",
            static_cast<int32_t>(totalTruckerPayout), 0, 100.0, cashMeta, truckerCharId);
    }

    // Increase port stock -> drives down future export quote via supply & demand
    (void)conn.execParams(
        "UPDATE port_market_quotes SET current_stock = current_stock + $1, updated_at = NOW() "
        "WHERE realm_id = $2 AND port_id = $3 AND item_def_id = $4",
        {std::to_string(amount), realmId, std::to_string(portId), std::to_string(itemDefId)});

    core::WriteAuditLog(
        conn, realmId, truckerCharId, std::nullopt, std::nullopt, truckerCharId,
        "PORT_EXPORT", "ENTERPRISE_" + std::to_string(sourceEnterpriseId),
        "PORT_" + std::to_string(portId), itemDefId, totalExportValueUsd,
        "90/5/5 Split: Owner=$" + std::to_string(ownerShareUsd) +
        ", Trucker=$" + std::to_string(totalTruckerPayout) +
        ", StateTariff=$" + std::to_string(stateTariffUsd));

    tx.commit();
    out["ok"] = true;
    out["port_id"] = portId;
    out["item_code_name"] = itemCodeName;
    out["exported_amount"] = amount;
    out["unit_sell_price_usd"] = pSell;
    out["total_export_value_usd"] = static_cast<Json::Int64>(totalExportValueUsd);
    out["enterprise_share_90_usd"] = static_cast<Json::Int64>(ownerShareUsd);
    out["trucker_share_5_usd"] = static_cast<Json::Int64>(totalTruckerPayout);
    out["state_tariff_5_usd"] = static_cast<Json::Int64>(stateTariffUsd);
    return out;
}

Json::Value EconomyService::ExecutePortImport(
    const std::string &realmId,
    int64_t buyerCharId,
    int32_t destEnterpriseId,
    int32_t portId,
    const std::string &itemCodeName,
    int32_t amount)
{
    Json::Value out;
    if (amount <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_IMPORT_AMOUNT";
        return out;
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto entRes = conn.execParams(
        "SELECT warehouse_storage_id, reserve_usd FROM enterprises WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(destEnterpriseId), realmId});
    if (!entRes.ok() || entRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "DESTINATION_ENTERPRISE_NOT_FOUND";
        return out;
    }
    int64_t warehouseId = entRes.getInt64(0, 0);
    int64_t entReserve = entRes.getInt64(0, 1);

    auto qRes = conn.execParams(
        "SELECT q.item_def_id, q.ref_price_usd, q.current_stock, q.target_stock, q.spread_percent "
        "FROM port_market_quotes q JOIN item_definitions d ON d.id = q.item_def_id "
        "WHERE q.realm_id = $1 AND q.port_id = $2 AND d.code_name = $3 FOR UPDATE",
        {realmId, std::to_string(portId), itemCodeName});
    if (!qRes.ok() || qRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "PORT_QUOTE_NOT_FOUND";
        return out;
    }

    int32_t itemDefId = qRes.getInt32(0, 0);
    int32_t refPrice = qRes.getInt32(0, 1);
    int64_t currStock = qRes.getInt64(0, 2);
    int64_t targStock = qRes.getInt64(0, 3);
    double spread = qRes.getDouble(0, 4, 0.12);

    if (currStock < amount)
    {
        out["ok"] = false;
        out["error"] = "INSUFFICIENT_PORT_STOCK";
        return out;
    }

    auto [pBuy, pSell] = calculatePortBuySellPrices(refPrice, currStock, targStock, spread);
    int64_t totalCostUsd = static_cast<int64_t>(amount) * static_cast<int64_t>(pBuy);

    if (entReserve < totalCostUsd)
    {
        out["ok"] = false;
        out["error"] = "INSUFFICIENT_ENTERPRISE_RESERVE_USD";
        return out;
    }

    Json::Value grantRes = StorageService::GiveItemInTx(
        conn, realmId, warehouseId, itemCodeName, amount, 0, 100.0, Json::Value(Json::objectValue), buyerCharId);
    if (!grantRes["ok"].asBool())
    {
        return grantRes;
    }

    (void)conn.execParams(
        "UPDATE enterprises SET reserve_usd = reserve_usd - $1 WHERE id = $2",
        {std::to_string(totalCostUsd), std::to_string(destEnterpriseId)});

    (void)conn.execParams(
        "UPDATE port_market_quotes SET current_stock = current_stock - $1, updated_at = NOW() "
        "WHERE realm_id = $2 AND port_id = $3 AND item_def_id = $4",
        {std::to_string(amount), realmId, std::to_string(portId), std::to_string(itemDefId)});

    tx.commit();
    out["ok"] = true;
    out["imported_amount"] = amount;
    out["unit_buy_price_usd"] = pBuy;
    out["total_cost_usd"] = static_cast<Json::Int64>(totalCostUsd);
    return out;
}

Json::Value EconomyService::CreateLogisticsContract(
    const std::string &realmId,
    int32_t sourceEnterpriseId,
    const std::string &destType,
    int32_t destId,
    const std::string &itemCodeName,
    int32_t amount)
{
    Json::Value out;
    core::ScopedPgConn conn;
    auto defRes = conn.execParams(
        "SELECT id, base_weight_g FROM item_definitions WHERE code_name = $1",
        {itemCodeName});
    if (!defRes.ok() || defRes.rowCount() == 0 || amount <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_CONTRACT_ITEM_OR_AMOUNT";
        return out;
    }
    int32_t itemDefId = defRes.getInt32(0, 0);
    int64_t totalWeightG = static_cast<int64_t>(amount) * defRes.getInt64(0, 1, 1000);

    auto insRes = conn.execParams(
        "INSERT INTO logistics_contracts ("
        "realm_id, source_ent_id, dest_type, dest_id, item_def_id, amount, total_weight_g, status"
        ") VALUES ($1, $2, $3, $4, $5, $6, $7, 'OPEN') RETURNING id",
        {realmId,
         std::to_string(sourceEnterpriseId),
         destType,
         std::to_string(destId),
         std::to_string(itemDefId),
         std::to_string(amount),
         std::to_string(totalWeightG)});
    if (!insRes.ok() || insRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CONTRACT_INSERT_FAILED";
        return out;
    }

    out["ok"] = true;
    out["contract_id"] = static_cast<Json::Int64>(insRes.getInt64(0, 0));
    out["total_weight_g"] = static_cast<Json::Int64>(totalWeightG);
    return out;
}

Json::Value EconomyService::UpdateLogisticsContractStatus(
    const std::string &realmId,
    int64_t contractId,
    int64_t actorCharId,
    const std::string &newStatus)
{
    Json::Value out;
    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "UPDATE logistics_contracts SET status = $1, trucker_char_id = COALESCE(trucker_char_id, $2) "
        "WHERE id = $3 AND realm_id = $4 RETURNING id",
        {newStatus, std::to_string(actorCharId), std::to_string(contractId), realmId});
    if (!res.ok() || res.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CONTRACT_NOT_FOUND";
        return out;
    }
    out["ok"] = true;
    out["contract_id"] = static_cast<Json::Int64>(contractId);
    out["status"] = newStatus;
    return out;
}

Json::Value EconomyService::FoundEnterprise(
    const std::string &realmId,
    int64_t founderCharId,
    const std::string &name,
    const std::string &enterpriseType,
    bool isRegistered,
    bool assignToOrg,
    int32_t propertyId,
    double posX,
    double posY,
    double posZ,
    const std::string &interiorCode,
    int32_t dimensionId,
    const std::string &markerCode,
    const std::string &workMode)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT role_id, citizenship, COALESCE(ssn, ''), layer1_storage_id, COALESCE(org_id, 0) "
        "FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(founderCharId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "FOUNDER_CHARACTER_NOT_FOUND";
        return out;
    }

    int32_t roleId = cRes.getInt32(0, 0, 1);
    std::string citizenship = cRes.getString(0, 1);
    std::string ssn = cRes.getString(0, 2);
    int64_t layer1Id = cRes.getInt64(0, 3);
    int32_t orgId = cRes.getInt32(0, 4, 0);

    // Check minimum 25.0m clearance from existing enterprises in same realm/dimension
    auto nearRes = conn.execParams(
        "SELECT id, pos_x, pos_y, pos_z FROM enterprises "
        "WHERE realm_id = $1 AND dimension_id = $2",
        {realmId, std::to_string(dimensionId)});
    for (int i = 0; i < nearRes.rowCount(); ++i)
    {
        double dx = nearRes.getDouble(i, 1) - posX;
        double dy = nearRes.getDouble(i, 2) - posY;
        double dz = nearRes.getDouble(i, 3) - posZ;
        if (std::sqrt(dx * dx + dy * dy + dz * dz) < 25.0)
        {
            out["ok"] = false;
            out["error"] = "TOO_CLOSE_TO_EXISTING_ENTERPRISE_MIN_25M";
            return out;
        }
    }

    // Check ownership caps (MAX_PLAYER_ENTERPRISES = 2, MAX_ORG_ENTERPRISES = 3)
    if (assignToOrg && orgId > 0)
    {
        auto cntRes = conn.execParams(
            "SELECT COUNT(*) FROM enterprises WHERE realm_id = $1 AND owner_org_id = $2",
            {realmId, std::to_string(orgId)});
        if (cntRes.ok() && cntRes.getInt32(0, 0) >= 3)
        {
            out["ok"] = false;
            out["error"] = "MAX_ORG_ENTERPRISES_CAP_3_REACHED";
            return out;
        }
    }
    else
    {
        auto cntRes = conn.execParams(
            "SELECT COUNT(*) FROM enterprises WHERE realm_id = $1 AND owner_char_id = $2",
            {realmId, std::to_string(founderCharId)});
        if (cntRes.ok() && cntRes.getInt32(0, 0) >= 2)
        {
            out["ok"] = false;
            out["error"] = "MAX_PLAYER_ENTERPRISES_CAP_2_REACHED";
            return out;
        }
    }

    int64_t feePaidUsd = 0;
    bool stateRegistryNotified = false;

    if (isRegistered)
    {
        // Mode 1: Legal State-Registered Enterprise (requires CITIZEN + valid SSN)
        if (citizenship != "CITIZEN" || ssn.empty())
        {
            out["ok"] = false;
            out["error"] = "CITIZENSHIP_AND_SSN_REQUIRED_FOR_LEGAL_REGISTRATION";
            return out;
        }

        // $10,000 USD registration fee (-25% discount to $7,500 USD for Role #10 The Oligarch Exile)
        feePaidUsd = (roleId == 10) ? 7500 : 10000;
        if (!deductCharacterCleanCashInTx(conn, layer1Id, feePaidUsd))
        {
            out["ok"] = false;
            out["error"] = "INSUFFICIENT_CLEAN_USD_FOR_STATE_REGISTRATION_FEE";
            out["required_usd"] = static_cast<Json::Int64>(feePaidUsd);
            return out;
        }

        // Credit registration fee directly to State Government treasury
        (void)conn.execParams(
            "UPDATE organizations SET bank_balance_usd = bank_balance_usd + $1 "
            "WHERE realm_id = $2 AND code_name = 'ORG_GOVERNMENT'",
            {std::to_string(feePaidUsd), realmId});
        stateRegistryNotified = true;
    }
    else
    {
        // Mode 2: Clandestine Underground Operation ($2,500 USD + physical construction materials)
        feePaidUsd = 2500;
        if (!deductCharacterCleanCashInTx(conn, layer1Id, feePaidUsd))
        {
            out["ok"] = false;
            out["error"] = "INSUFFICIENT_SETUP_CASH_2500_USD";
            return out;
        }

        bool isOutdoorPlantation = (enterpriseType == "FARM" || enterpriseType == "SAWMILL");
        std::string mat1 = isOutdoorPlantation ? "INT_WOOD_PLANKS" : "INT_STEEL_SHEET";
        std::string mat2 = isOutdoorPlantation ? "RAW_TECH_WATER" : "INT_SYNTH_PLASTIC";

        if (!consumeItemByCodeInTx(conn, layer1Id, mat1, 2) ||
            !consumeItemByCodeInTx(conn, layer1Id, mat2, 2))
        {
            out["ok"] = false;
            out["error"] = "MISSING_CLANDESTINE_BUILDING_MATERIALS";
            out["required_materials"] = "2x " + mat1 + " + 2x " + mat2;
            return out;
        }
    }

    int64_t warehouseStorageId = StorageService::CreateStorageInTx(
        conn, realmId, "ENTERPRISE_WAREHOUSE", 0,
        1000000, 1000000, !isRegistered, isRegistered ? 2 : 4,
        posX, posY, posZ, interiorCode, dimensionId);

    int32_t defaultYieldItem = 77;
    if (enterpriseType == "OIL_RIG") defaultYieldItem = 76;
    else if (enterpriseType == "SAWMILL") defaultYieldItem = 78;
    else if (enterpriseType == "FARM") defaultYieldItem = 80;
    else if (enterpriseType == "WORKBENCH_CHEM") defaultYieldItem = 66;

    std::string ownershipStr = (assignToOrg && orgId > 0) ? "ORG_OWNED" : "PRIVATE";

    auto insRes = conn.execParams(
        "INSERT INTO enterprises ("
        "realm_id, name, enterprise_type, ownership, owner_char_id, owner_org_id, "
        "warehouse_storage_id, reserve_usd, wage_per_kg_usd, pos_x, pos_y, pos_z, "
        "work_mode, require_tool, yield_item_def_id, is_registered, property_id, "
        "interior_code, dimension_id, marker_code"
        ") VALUES ("
        "$1, $2, $3, $4, $5, $6, "
        "$7, 0, 10, $8, $9, $10, "
        "$11, $12, $13, $14, $15, "
        "$16, $17, $18"
        ") RETURNING id",
        {realmId,
         name,
         enterpriseType,
         ownershipStr,
         (assignToOrg && orgId > 0) ? std::nullopt : std::optional<std::string>(std::to_string(founderCharId)),
         (assignToOrg && orgId > 0) ? std::optional<std::string>(std::to_string(orgId)) : std::nullopt,
         std::to_string(warehouseStorageId),
         std::to_string(posX),
         std::to_string(posY),
         std::to_string(posZ),
         workMode.empty() ? "CARRY_PROP" : workMode,
         (enterpriseType == "MINE_ORE" || enterpriseType == "SAWMILL") ? "TRUE" : "FALSE",
         std::to_string(defaultYieldItem),
         isRegistered ? "TRUE" : "FALSE",
         propertyId > 0 ? std::optional<std::string>(std::to_string(propertyId)) : std::nullopt,
         interiorCode,
         std::to_string(dimensionId),
         markerCode.empty() ? "MARKER_DOLLAR_ICON" : markerCode});

    if (!insRes.ok() || insRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ENTERPRISE_INSERT_FAILED";
        return out;
    }

    int32_t newEntId = insRes.getInt32(0, 0);
    (void)conn.execParams(
        "UPDATE storages SET owner_id = $1 WHERE id = $2",
        {std::to_string(newEntId), std::to_string(warehouseStorageId)});

    core::WriteAuditLog(
        conn, realmId, founderCharId, std::nullopt, std::nullopt, founderCharId,
        isRegistered ? "FOUNDBIZ_LEGAL" : "FOUNDBIZ_CLANDESTINE",
        "CHAR_" + std::to_string(founderCharId),
        "ENTERPRISE_" + std::to_string(newEntId),
        std::nullopt, feePaidUsd,
        "Founded enterprise '" + name + "' (" + enterpriseType + ")");

    tx.commit();
    out["ok"] = true;
    out["enterprise_id"] = newEntId;
    out["warehouse_storage_id"] = static_cast<Json::Int64>(warehouseStorageId);
    out["is_registered"] = isRegistered;
    out["fee_paid_usd"] = static_cast<Json::Int64>(feePaidUsd);
    out["state_registry_dispatch"] = stateRegistryNotified;
    return out;
}

Json::Value EconomyService::EditEnterprise(
    const std::string &realmId,
    int64_t actorCharId,
    int32_t enterpriseId,
    const std::string &action,
    const Json::Value &params)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto entRes = conn.execParams(
        "SELECT owner_char_id, COALESCE(owner_org_id, 0), warehouse_storage_id, reserve_usd, max_work_nodes, "
        "interior_code, dimension_id "
        "FROM enterprises WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(enterpriseId), realmId});
    if (!entRes.ok() || entRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ENTERPRISE_NOT_FOUND";
        return out;
    }

    int64_t ownerCharId = entRes.getInt64(0, 0, 0);
    int32_t ownerOrgId = entRes.getInt32(0, 1, 0);
    int64_t warehouseId = entRes.getInt64(0, 2);
    int32_t maxNodes = entRes.getInt32(0, 4, 6);
    std::string entInterior = entRes.getString(0, 5);
    int32_t entDim = entRes.getInt32(0, 6);

    auto charRes = conn.execParams(
        "SELECT layer1_storage_id, COALESCE(org_id, 0) FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(actorCharId), realmId});
    if (!charRes.ok() || charRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ACTOR_NOT_FOUND";
        return out;
    }
    int64_t layer1Id = charRes.getInt64(0, 0);
    int32_t charOrgId = charRes.getInt32(0, 1);

    if (ownerCharId != actorCharId && !(ownerOrgId > 0 && ownerOrgId == charOrgId))
    {
        out["ok"] = false;
        out["error"] = "NOT_ENTERPRISE_OWNER";
        return out;
    }

    if (action == "RENAME")
    {
        std::string newName = params.get("name", "Enterprise").asString();
        (void)conn.execParams(
            "UPDATE enterprises SET name = $1 WHERE id = $2",
            {newName, std::to_string(enterpriseId)});
    }
    else if (action == "ADD_WORK_NODE")
    {
        auto cntRes = conn.execParams(
            "SELECT COUNT(*) FROM enterprise_work_points WHERE enterprise_id = $1",
            {std::to_string(enterpriseId)});
        int32_t currCount = cntRes.ok() ? cntRes.getInt32(0, 0, 0) : 0;
        if (currCount >= maxNodes)
        {
            out["ok"] = false;
            out["error"] = "MAX_WORK_NODES_LIMIT_REACHED";
            return out;
        }
        int32_t nodeIdx = currCount + 1;
        double nx = params.get("pos_x", 0.0).asDouble();
        double ny = params.get("pos_y", 0.0).asDouble();
        double nz = params.get("pos_z", 0.0).asDouble();
        std::string propCode = params.get("prop_code", "PROP_DEFAULT_NODE").asString();
        int32_t outItemId = params.get("output_item_id", 77).asInt();
        int32_t cooldownSec = std::clamp(params.get("cooldown_sec", 15).asInt(), 15, 300);

        (void)conn.execParams(
            "INSERT INTO enterprise_work_points ("
            "realm_id, enterprise_id, node_index, pos_x, pos_y, pos_z, "
            "interior_code, dimension_id, cooldown_sec, prop_code, output_item_id"
            ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11)",
            {realmId,
             std::to_string(enterpriseId),
             std::to_string(nodeIdx),
             std::to_string(nx),
             std::to_string(ny),
             std::to_string(nz),
             entInterior,
             std::to_string(entDim),
             std::to_string(cooldownSec),
             propCode,
             std::to_string(outItemId)});
        out["node_index"] = nodeIdx;
    }
    else if (action == "UPGRADE_WAREHOUSE")
    {
        // Upgrade costs $2,500 USD + 2x Steel Sheet -> +250 kg / +250 L up to 5,000 kg
        auto stRes = conn.execParams(
            "SELECT max_weight_g FROM storages WHERE id = $1 FOR UPDATE",
            {std::to_string(warehouseId)});
        int64_t currMaxWeightG = stRes.getInt64(0, 0);
        if (currMaxWeightG >= 5000000)
        {
            out["ok"] = false;
            out["error"] = "WAREHOUSE_MAX_UPGRADE_5000KG_REACHED";
            return out;
        }
        if (!deductCharacterCleanCashInTx(conn, layer1Id, 2500) ||
            !consumeItemByCodeInTx(conn, layer1Id, "INT_STEEL_SHEET", 2))
        {
            out["ok"] = false;
            out["error"] = "UPGRADE_REQUIRES_2500_USD_AND_2_STEEL_SHEETS";
            return out;
        }
        (void)conn.execParams(
            "UPDATE storages SET max_weight_g = LEAST(5000000, max_weight_g + 250000), "
            "max_volume_ml = LEAST(5000000, max_volume_ml + 250000) WHERE id = $1",
            {std::to_string(warehouseId)});
    }
    else
    {
        out["ok"] = false;
        out["error"] = "UNKNOWN_EDITBIZ_ACTION";
        return out;
    }

    core::WriteAuditLog(
        conn, realmId, actorCharId, std::nullopt, std::nullopt, actorCharId,
        "EDITBIZ_" + action, "CHAR_" + std::to_string(actorCharId),
        "ENTERPRISE_" + std::to_string(enterpriseId), std::nullopt, 1,
        "Executed /editbiz action: " + action);

    tx.commit();
    out["ok"] = true;
    out["enterprise_id"] = enterpriseId;
    out["action"] = action;
    return out;
}

Json::Value EconomyService::RaidClandestineEnterprise(
    const std::string &realmId,
    int64_t officerCharId,
    int32_t enterpriseId)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    // Verify officer belongs to LSPD, SFPD, LVPD, SASD, or FBI
    auto offRes = conn.execParams(
        "SELECT o.id, o.code_name, o.vault_storage_id "
        "FROM characters c JOIN organizations o ON o.id = c.org_id "
        "WHERE c.id = $1 AND c.realm_id = $2 "
        "AND o.code_name IN ('ORG_LSPD', 'ORG_SFPD', 'ORG_LVPD', 'ORG_SASD', 'ORG_FBI')",
        {std::to_string(officerCharId), realmId});
    if (!offRes.ok() || offRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "LAW_ENFORCEMENT_AUTHORITY_REQUIRED_FOR_RAIDBIZ";
        return out;
    }
    std::string agencyCode = offRes.getString(0, 1);
    int64_t agencyVaultId = offRes.getInt64(0, 2);

    auto entRes = conn.execParams(
        "SELECT name, warehouse_storage_id, reserve_usd, is_registered "
        "FROM enterprises WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(enterpriseId), realmId});
    if (!entRes.ok() || entRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ENTERPRISE_NOT_FOUND";
        return out;
    }
    if (entRes.getBool(0, 3, true))
    {
        out["ok"] = false;
        out["error"] = "CANNOT_RAID_STATE_REGISTERED_ENTERPRISE_WITHOUT_COURT_ORDER";
        return out;
    }

    std::string entName = entRes.getString(0, 0);
    int64_t whStorageId = entRes.getInt64(0, 1);
    int64_t seizedReserveUsd = entRes.getInt64(0, 2);

    // Move all warehouse items into agency ORG_VAULT
    auto seizedItems = conn.execParams(
        "UPDATE storage_items SET storage_id = $1 WHERE storage_id = $2",
        {std::to_string(agencyVaultId), std::to_string(whStorageId)});

    if (seizedReserveUsd > 0)
    {
        Json::Value cashMeta;
        cashMeta["currency"] = "USD";
        cashMeta["is_dirty"] = true;
        cashMeta["tag"] = "RAID_SEIZED_RESERVE";
        (void)StorageService::GiveItemInTx(
            conn, realmId, agencyVaultId, "CURR_CASH_BUNDLE",
            static_cast<int32_t>(seizedReserveUsd), 0, 100.0, cashMeta, officerCharId);
    }

    (void)conn.execParams("DELETE FROM enterprises WHERE id = $1", {std::to_string(enterpriseId)});
    (void)conn.execParams("DELETE FROM storages WHERE id = $1", {std::to_string(whStorageId)});

    core::WriteAuditLog(
        conn, realmId, officerCharId, std::nullopt, std::nullopt, std::nullopt,
        "RAIDBIZ_SEIZURE", agencyCode, "ENTERPRISE_" + std::to_string(enterpriseId),
        std::nullopt, seizedReserveUsd,
        "Raided and dismantled clandestine enterprise '" + entName + "'");

    tx.commit();
    out["ok"] = true;
    out["dismantled_enterprise_id"] = enterpriseId;
    out["agency_code"] = agencyCode;
    out["seized_item_stacks"] = seizedItems.affectedRows();
    out["seized_reserve_usd"] = static_cast<Json::Int64>(seizedReserveUsd);
    return out;
}

} // namespace sarp::services

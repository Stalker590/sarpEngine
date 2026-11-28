#include "services/storage_service.hpp"
#include "core/config.hpp"
#include "domain/models.hpp"

#include <algorithm>

namespace sarp::services
{

namespace
{
void syncCharacterWardrobeOutfit(const core::ScopedPgConn &conn, int64_t charId)
{
    if (charId <= 0)
    {
        return;
    }
    auto charRes = conn.execParams(
        "SELECT gender, layer1_storage_id, layer2_storage_id FROM characters WHERE id = $1",
        {std::to_string(charId)});
    if (!charRes.ok() || charRes.rowCount() == 0)
    {
        return;
    }
    int32_t gender = charRes.getInt32(0, 0, 1);
    int64_t layer1Id = charRes.getInt64(0, 1);
    int64_t layer2Id = charRes.getInt64(0, 2);

    auto eqRes = conn.execParams(
        "SELECT si.meta FROM storage_items si "
        "JOIN item_definitions d ON d.id = si.item_def_id "
        "WHERE si.storage_id IN ($1, $2) AND d.code_name = 'GEAR_CLOTHING_OUTFIT' "
        "AND COALESCE((si.meta->>'equipped')::boolean, FALSE) = TRUE "
        "ORDER BY si.id ASC LIMIT 1",
        {std::to_string(layer1Id), std::to_string(layer2Id)});

    std::string activeOutfit = (gender == 2) ? "OUTFIT_UNDERWEAR_FEMALE" : "OUTFIT_UNDERWEAR_MALE";
    if (eqRes.ok() && eqRes.rowCount() > 0)
    {
        Json::Value m = core::ParseJsonOrDefault(eqRes.getString(0, 0));
        std::string code = m.get("outfit_code", "").asString();
        if (!code.empty())
        {
            activeOutfit = code;
        }
    }

    (void)conn.execParams(
        "UPDATE characters SET outfit_code = $1 WHERE id = $2",
        {activeOutfit, std::to_string(charId)});
}
} // namespace

int64_t StorageService::CalculateItemInstanceWeightG(
    int32_t baseWeightG,
    int32_t amount,
    int32_t ammoCount,
    int32_t ammoUnitWeightG,
    const Json::Value &meta)
{
    int64_t effectiveBaseG = baseWeightG;
    if (meta.isObject() && meta.isMember("mod_flags"))
    {
        uint32_t modFlags = meta["mod_flags"].asUInt();
        if ((modFlags & domain::WEAPON_MOD_TACTICAL_SLING) != 0)
        {
            // Tactical Sling reduces effective firearm base weight by 25%
            effectiveBaseG = (effectiveBaseG * 75LL) / 100LL;
        }
    }
    return (static_cast<int64_t>(amount) * effectiveBaseG) +
           (static_cast<int64_t>(ammoCount) * static_cast<int64_t>(ammoUnitWeightG));
}

StorageMetrics StorageService::CalculateStorageMetrics(
    const core::ScopedPgConn &conn,
    int64_t storageId,
    int32_t depth)
{
    StorageMetrics metrics;
    auto hdrRes = conn.execParams(
        "SELECT max_weight_g, max_volume_ml FROM storages WHERE id = $1",
        {std::to_string(storageId)});
    if (!hdrRes.ok() || hdrRes.rowCount() == 0)
    {
        return metrics;
    }
    metrics.maxWeightG = hdrRes.getInt64(0, 0);
    metrics.maxVolumeMl = hdrRes.getInt64(0, 1);

    if (depth > domain::kMaxNestingDepth)
    {
        return metrics;
    }

    auto itemsRes = conn.execParams(
        "SELECT si.amount, si.ammo_count, si.nested_storage_id, si.meta, "
        "d.base_weight_g, d.base_volume_ml, d.ammo_unit_weight_g "
        "FROM storage_items si "
        "JOIN item_definitions d ON d.id = si.item_def_id "
        "WHERE si.storage_id = $1",
        {std::to_string(storageId)});

    for (int i = 0; i < itemsRes.rowCount(); ++i)
    {
        int32_t amount = itemsRes.getInt32(i, 0, 1);
        int32_t ammoCount = itemsRes.getInt32(i, 1, 0);
        int64_t nestedId = itemsRes.getInt64(i, 2, 0);
        Json::Value meta = core::ParseJsonOrDefault(itemsRes.getString(i, 3));
        int32_t baseWeightG = itemsRes.getInt32(i, 4, 0);
        int32_t baseVolumeMl = itemsRes.getInt32(i, 5, 0);
        int32_t ammoWeightG = itemsRes.getInt32(i, 6, 0);

        metrics.currentWeightG += CalculateItemInstanceWeightG(
            baseWeightG, amount, ammoCount, ammoWeightG, meta);
        metrics.currentVolumeMl += static_cast<int64_t>(amount) * static_cast<int64_t>(baseVolumeMl);

        if (nestedId > 0 && depth < domain::kMaxNestingDepth)
        {
            StorageMetrics nestedMetrics = CalculateStorageMetrics(conn, nestedId, depth + 1);
            metrics.currentWeightG += nestedMetrics.currentWeightG;
        }
    }

    return metrics;
}

Json::Value StorageService::GetStorageContents(
    const std::string &realmId,
    int64_t storageId)
{
    Json::Value out;
    core::ScopedPgConn conn;

    auto hdrRes = conn.execParams(
        "SELECT id, realm_id, storage_type, owner_id, max_weight_g, max_volume_ml, "
        "is_locked, lock_level, pos_x, pos_y, pos_z, interior_code, dimension_id "
        "FROM storages WHERE id = $1 AND realm_id = $2",
        {std::to_string(storageId), realmId});

    if (!hdrRes.ok() || hdrRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "STORAGE_NOT_FOUND";
        return out;
    }

    StorageMetrics metrics = CalculateStorageMetrics(conn, storageId, 0);

    auto itemsRes = conn.execParams(
        "SELECT si.id, si.item_def_id, d.code_name, d.display_name, d.category, "
        "si.amount, si.durability, si.ammo_count, si.nested_storage_id, si.meta, "
        "d.base_weight_g, d.base_volume_ml, d.ammo_unit_weight_g, d.can_layer2, d.weapon_code, d.caliber_code "
        "FROM storage_items si "
        "JOIN item_definitions d ON d.id = si.item_def_id "
        "WHERE si.storage_id = $1 ORDER BY si.id ASC",
        {std::to_string(storageId)});

    Json::Value itemsArr(Json::arrayValue);
    for (int i = 0; i < itemsRes.rowCount(); ++i)
    {
        Json::Value item;
        int32_t amount = itemsRes.getInt32(i, 5, 1);
        int32_t ammoCount = itemsRes.getInt32(i, 7, 0);
        int64_t nestedId = itemsRes.getInt64(i, 8, 0);
        Json::Value meta = core::ParseJsonOrDefault(itemsRes.getString(i, 9));
        int32_t baseWeightG = itemsRes.getInt32(i, 10, 0);
        int32_t baseVolumeMl = itemsRes.getInt32(i, 11, 0);
        int32_t ammoWeightG = itemsRes.getInt32(i, 12, 0);

        int64_t instWeightG = CalculateItemInstanceWeightG(baseWeightG, amount, ammoCount, ammoWeightG, meta);
        if (nestedId > 0)
        {
            instWeightG += CalculateStorageMetrics(conn, nestedId, 1).currentWeightG;
        }

        item["instance_id"] = static_cast<Json::Int64>(itemsRes.getInt64(i, 0));
        item["item_def_id"] = itemsRes.getInt32(i, 1);
        item["code_name"] = itemsRes.getString(i, 2);
        item["display_name"] = itemsRes.getString(i, 3);
        item["category"] = itemsRes.getString(i, 4);
        item["amount"] = amount;
        item["durability"] = itemsRes.getDouble(i, 6, 100.0);
        item["ammo_count"] = ammoCount;
        item["nested_storage_id"] = static_cast<Json::Int64>(nestedId);
        item["meta"] = meta;
        item["total_weight_g"] = static_cast<Json::Int64>(instWeightG);
        item["total_volume_ml"] = static_cast<Json::Int64>(static_cast<int64_t>(amount) * baseVolumeMl);
        item["can_layer2"] = itemsRes.getBool(i, 13);
        item["weapon_code"] = itemsRes.getString(i, 14);
        item["caliber_code"] = itemsRes.getString(i, 15);
        itemsArr.append(item);
    }

    out["ok"] = true;
    out["storage_id"] = static_cast<Json::Int64>(storageId);
    out["realm_id"] = hdrRes.getString(0, 1);
    out["storage_type"] = hdrRes.getString(0, 2);
    out["owner_id"] = static_cast<Json::Int64>(hdrRes.getInt64(0, 3));
    out["current_weight_g"] = static_cast<Json::Int64>(metrics.currentWeightG);
    out["max_weight_g"] = static_cast<Json::Int64>(metrics.maxWeightG);
    out["current_volume_ml"] = static_cast<Json::Int64>(metrics.currentVolumeMl);
    out["max_volume_ml"] = static_cast<Json::Int64>(metrics.maxVolumeMl);
    out["is_locked"] = hdrRes.getBool(0, 6);
    out["lock_level"] = hdrRes.getInt32(0, 7);
    out["items"] = itemsArr;
    return out;
}

int64_t StorageService::CreateStorageInTx(
    const core::ScopedPgConn &conn,
    const std::string &realmId,
    const std::string &storageType,
    int64_t ownerId,
    int64_t maxWeightG,
    int64_t maxVolumeMl,
    bool isLocked,
    int32_t lockLevel,
    double posX,
    double posY,
    double posZ,
    const std::string &interiorCode,
    int32_t dimensionId,
    int32_t ttlSeconds)
{
    std::string sql;
    std::vector<std::optional<std::string>> params;
    if (ttlSeconds > 0)
    {
        sql = "INSERT INTO storages ("
              "realm_id, storage_type, owner_id, max_weight_g, max_volume_ml, "
              "is_locked, lock_level, pos_x, pos_y, pos_z, interior_code, dimension_id, expires_at"
              ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, NOW() + ($13 || ' seconds')::interval) RETURNING id";
        params = {
            realmId,
            storageType,
            std::to_string(ownerId),
            std::to_string(maxWeightG),
            std::to_string(maxVolumeMl),
            isLocked ? "TRUE" : "FALSE",
            std::to_string(lockLevel),
            std::to_string(posX),
            std::to_string(posY),
            std::to_string(posZ),
            interiorCode,
            std::to_string(dimensionId),
            std::to_string(ttlSeconds)};
    }
    else
    {
        sql = "INSERT INTO storages ("
              "realm_id, storage_type, owner_id, max_weight_g, max_volume_ml, "
              "is_locked, lock_level, pos_x, pos_y, pos_z, interior_code, dimension_id"
              ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12) RETURNING id";
        params = {
            realmId,
            storageType,
            std::to_string(ownerId),
            std::to_string(maxWeightG),
            std::to_string(maxVolumeMl),
            isLocked ? "TRUE" : "FALSE",
            std::to_string(lockLevel),
            std::to_string(posX),
            std::to_string(posY),
            std::to_string(posZ),
            interiorCode,
            std::to_string(dimensionId)};
    }

    auto res = conn.execParams(sql, params);
    if (!res.ok() || res.rowCount() == 0)
    {
        return 0;
    }
    return res.getInt64(0, 0);
}

Json::Value StorageService::GiveItemInTx(
    const core::ScopedPgConn &conn,
    const std::string &realmId,
    int64_t dstStorageId,
    const std::string &itemCodeName,
    int32_t amount,
    int32_t ammoCount,
    double durability,
    const Json::Value &meta,
    int64_t actorCharId)
{
    Json::Value out;
    if (amount <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_ITEM_AMOUNT";
        return out;
    }

    // Lock destination storage row
    auto stRes = conn.execParams(
        "SELECT storage_type, owner_id, max_weight_g, max_volume_ml "
        "FROM storages WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(dstStorageId), realmId});
    if (!stRes.ok() || stRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "STORAGE_NOT_FOUND";
        return out;
    }
    std::string dstType = stRes.getString(0, 0);

    auto defRes = conn.execParams(
        "SELECT id, base_weight_g, base_volume_ml, is_stackable, max_stack, "
        "ammo_unit_weight_g, inner_max_weight_g, inner_max_volume_ml, can_layer2, category "
        "FROM item_definitions WHERE code_name = $1",
        {itemCodeName});
    if (!defRes.ok() || defRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ITEM_DEFINITION_NOT_FOUND";
        out["code_name"] = itemCodeName;
        return out;
    }

    int32_t itemDefId = defRes.getInt32(0, 0);
    int32_t baseWeightG = defRes.getInt32(0, 1);
    int32_t baseVolumeMl = defRes.getInt32(0, 2);
    bool isStackable = defRes.getBool(0, 3);
    int32_t maxStack = defRes.getInt32(0, 4);
    int32_t ammoUnitWeightG = defRes.getInt32(0, 5);
    int32_t innerMaxWeightG = defRes.getInt32(0, 6);
    int32_t innerMaxVolumeMl = defRes.getInt32(0, 7);
    bool canLayer2 = defRes.getBool(0, 8);
    std::string category = defRes.getString(0, 9);

    if (dstType == "PLAYER_LAYER2" && !canLayer2)
    {
        out["ok"] = false;
        out["error"] = "ITEM_NOT_ALLOWED_IN_LAYER2";
        return out;
    }

    if (dstType == "NESTED_BAG" && innerMaxWeightG > 0)
    {
        out["ok"] = false;
        out["error"] = "MAX_NESTING_DEPTH_EXCEEDED";
        return out;
    }

    int64_t addedWeightG = CalculateItemInstanceWeightG(baseWeightG, amount, ammoCount, ammoUnitWeightG, meta);
    int64_t addedVolumeMl = static_cast<int64_t>(amount) * static_cast<int64_t>(baseVolumeMl);

    StorageMetrics metrics = CalculateStorageMetrics(conn, dstStorageId, 0);
    if (metrics.currentWeightG + addedWeightG > metrics.maxWeightG ||
        metrics.currentVolumeMl + addedVolumeMl > metrics.maxVolumeMl)
    {
        out["ok"] = false;
        out["error"] = "STORAGE_CAPACITY_EXCEEDED";
        out["required_weight_g"] = static_cast<Json::Int64>(addedWeightG);
        out["available_weight_g"] = static_cast<Json::Int64>(metrics.maxWeightG - metrics.currentWeightG);
        return out;
    }

    Json::Value finalMeta = meta.isObject() ? meta : Json::Value(Json::objectValue);
    if (category == "FIREARM" && !finalMeta.isMember("serial"))
    {
        finalMeta["serial"] = static_cast<Json::Int64>(core::GenerateWeaponSerial());
    }

    std::string metaStr = core::JsonToString(finalMeta);

    // Check stack merging if stackable
    if (isStackable && innerMaxWeightG == 0)
    {
        auto stackRes = conn.execParams(
            "SELECT id, amount FROM storage_items "
            "WHERE storage_id = $1 AND item_def_id = $2 AND meta = $3::jsonb "
            "AND amount + $4 <= $5 ORDER BY id ASC LIMIT 1 FOR UPDATE",
            {std::to_string(dstStorageId),
             std::to_string(itemDefId),
             metaStr,
             std::to_string(amount),
             std::to_string(maxStack)});
        if (stackRes.ok() && stackRes.rowCount() > 0)
        {
            int64_t existingId = stackRes.getInt64(0, 0);
            int32_t newAmt = stackRes.getInt32(0, 1) + amount;
            (void)conn.execParams(
                "UPDATE storage_items SET amount = $1 WHERE id = $2",
                {std::to_string(newAmt), std::to_string(existingId)});

            out["ok"] = true;
            out["instance_id"] = static_cast<Json::Int64>(existingId);
            out["merged"] = true;
            return out;
        }
    }

    int64_t nestedStorageId = 0;
    if (innerMaxWeightG > 0 && innerMaxVolumeMl > 0)
    {
        nestedStorageId = CreateStorageInTx(
            conn, realmId, "NESTED_BAG", dstStorageId, innerMaxWeightG, innerMaxVolumeMl);
    }

    auto insRes = conn.execParams(
        "INSERT INTO storage_items (storage_id, item_def_id, amount, durability, ammo_count, nested_storage_id, meta) "
        "VALUES ($1, $2, $3, $4, $5, $6, $7::jsonb) RETURNING id",
        {std::to_string(dstStorageId),
         std::to_string(itemDefId),
         std::to_string(amount),
         std::to_string(std::clamp(durability, 0.0, 100.0)),
         std::to_string(std::max(0, ammoCount)),
         nestedStorageId > 0 ? std::optional<std::string>(std::to_string(nestedStorageId)) : std::nullopt,
         metaStr});

    if (!insRes.ok() || insRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "STORAGE_ITEM_INSERT_FAILED";
        return out;
    }

    int64_t instanceId = insRes.getInt64(0, 0);
    core::WriteAuditLog(
        conn, realmId,
        actorCharId > 0 ? std::optional<int64_t>(actorCharId) : std::nullopt,
        std::nullopt, std::nullopt, std::nullopt,
        "ITEM_GRANT", "SYSTEM", "STORAGE_" + std::to_string(dstStorageId),
        itemDefId, amount, "Granted " + itemCodeName);

    out["ok"] = true;
    out["instance_id"] = static_cast<Json::Int64>(instanceId);
    out["nested_storage_id"] = static_cast<Json::Int64>(nestedStorageId);
    return out;
}

Json::Value StorageService::GiveItem(
    const std::string &realmId,
    int64_t dstStorageId,
    const std::string &itemCodeName,
    int32_t amount,
    int32_t ammoCount,
    double durability,
    const Json::Value &meta,
    int64_t actorCharId)
{
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);
    Json::Value res = GiveItemInTx(
        conn, realmId, dstStorageId, itemCodeName, amount, ammoCount, durability, meta, actorCharId);
    if (res["ok"].asBool())
    {
        tx.commit();
    }
    return res;
}

Json::Value StorageService::TransferItem(
    const std::string &realmId,
    int64_t actorCharId,
    int64_t srcStorageId,
    int64_t itemInstanceId,
    int64_t dstStorageId,
    int32_t amount)
{
    Json::Value out;
    if (srcStorageId == dstStorageId || amount <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_TRANSFER_PARAMETERS";
        return out;
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    // Deadlock-free deterministic PostgreSQL row-level locking (replaces gStorageMutex)
    int64_t firstId = std::min(srcStorageId, dstStorageId);
    int64_t secondId = std::max(srcStorageId, dstStorageId);
    auto lockRes = conn.execParams(
        "SELECT id, storage_type, owner_id, max_weight_g, max_volume_ml, is_locked "
        "FROM storages WHERE id IN ($1, $2) AND realm_id = $3 ORDER BY id ASC FOR UPDATE",
        {std::to_string(firstId), std::to_string(secondId), realmId});

    if (!lockRes.ok() || lockRes.rowCount() != 2)
    {
        out["ok"] = false;
        out["error"] = "STORAGE_NOT_FOUND_IN_REALM";
        return out;
    }

    int srcRow = (lockRes.getInt64(0, 0) == srcStorageId) ? 0 : 1;
    int dstRow = 1 - srcRow;

    std::string srcType = lockRes.getString(srcRow, 1);
    int64_t srcOwnerId = lockRes.getInt64(srcRow, 2);
    std::string dstType = lockRes.getString(dstRow, 1);
    int64_t dstOwnerId = lockRes.getInt64(dstRow, 2);

    // Lock the item instance row
    auto itemRes = conn.execParams(
        "SELECT si.item_def_id, si.amount, si.durability, si.ammo_count, si.nested_storage_id, si.meta, "
        "d.code_name, d.base_weight_g, d.base_volume_ml, d.is_stackable, d.max_stack, "
        "d.ammo_unit_weight_g, d.inner_max_weight_g, d.can_layer2 "
        "FROM storage_items si "
        "JOIN item_definitions d ON d.id = si.item_def_id "
        "WHERE si.id = $1 AND si.storage_id = $2 FOR UPDATE",
        {std::to_string(itemInstanceId), std::to_string(srcStorageId)});

    if (!itemRes.ok() || itemRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ITEM_INSTANCE_NOT_FOUND";
        return out;
    }

    int32_t itemDefId = itemRes.getInt32(0, 0);
    int32_t currentAmount = itemRes.getInt32(0, 1);
    double durability = itemRes.getDouble(0, 2, 100.0);
    int32_t ammoCount = itemRes.getInt32(0, 3, 0);
    int64_t nestedStorageId = itemRes.getInt64(0, 4, 0);
    Json::Value meta = core::ParseJsonOrDefault(itemRes.getString(0, 5));
    std::string codeName = itemRes.getString(0, 6);
    int32_t baseWeightG = itemRes.getInt32(0, 7);
    int32_t baseVolumeMl = itemRes.getInt32(0, 8);
    bool isStackable = itemRes.getBool(0, 9);
    int32_t maxStack = itemRes.getInt32(0, 10);
    int32_t ammoUnitWeightG = itemRes.getInt32(0, 11);
    int32_t innerMaxWeightG = itemRes.getInt32(0, 12);
    bool canLayer2 = itemRes.getBool(0, 13);

    if (amount > currentAmount)
    {
        out["ok"] = false;
        out["error"] = "INSUFFICIENT_ITEM_QUANTITY";
        return out;
    }

    // Enforce Layer 2 restriction
    if (dstType == "PLAYER_LAYER2" && !canLayer2)
    {
        out["ok"] = false;
        out["error"] = "ITEM_NOT_ALLOWED_IN_LAYER2";
        return out;
    }

    // Enforce MAX_NESTING_DEPTH = 2 (prevent placing a container inside a NESTED_BAG or self)
    if (nestedStorageId > 0 || innerMaxWeightG > 0)
    {
        if (nestedStorageId == dstStorageId || dstType == "NESTED_BAG")
        {
            out["ok"] = false;
            out["error"] = "MAX_NESTING_DEPTH_EXCEEDED";
            return out;
        }
    }

    int64_t transferWeightG = CalculateItemInstanceWeightG(baseWeightG, amount, ammoCount, ammoUnitWeightG, meta);
    if (nestedStorageId > 0)
    {
        transferWeightG += CalculateStorageMetrics(conn, nestedStorageId, 1).currentWeightG;
    }
    int64_t transferVolumeMl = static_cast<int64_t>(amount) * static_cast<int64_t>(baseVolumeMl);

    // Check destination capacity if dst is not a child of src
    StorageMetrics dstMetrics = CalculateStorageMetrics(conn, dstStorageId, 0);
    if (dstMetrics.currentWeightG + transferWeightG > dstMetrics.maxWeightG ||
        dstMetrics.currentVolumeMl + transferVolumeMl > dstMetrics.maxVolumeMl)
    {
        out["ok"] = false;
        out["error"] = "DESTINATION_STORAGE_CAPACITY_EXCEEDED";
        return out;
    }

    // Wardrobe invariant: if an equipped clothing outfit leaves a character's personal layers, unequip it
    bool isLeavingOwner =
        ((srcType == "PLAYER_LAYER1" || srcType == "PLAYER_LAYER2") &&
         !((dstType == "PLAYER_LAYER1" || dstType == "PLAYER_LAYER2") && dstOwnerId == srcOwnerId));
    if (codeName == "GEAR_CLOTHING_OUTFIT" && isLeavingOwner && meta.get("equipped", false).asBool())
    {
        meta["equipped"] = false;
    }

    std::string metaStr = core::JsonToString(meta);
    int64_t resultingInstanceId = itemInstanceId;

    if (amount == currentAmount)
    {
        // Try merging into existing stack on dst if stackable
        bool merged = false;
        if (isStackable && nestedStorageId == 0)
        {
            auto mergeRes = conn.execParams(
                "SELECT id, amount FROM storage_items "
                "WHERE storage_id = $1 AND item_def_id = $2 AND meta = $3::jsonb "
                "AND amount + $4 <= $5 ORDER BY id ASC LIMIT 1 FOR UPDATE",
                {std::to_string(dstStorageId),
                 std::to_string(itemDefId),
                 metaStr,
                 std::to_string(amount),
                 std::to_string(maxStack)});
            if (mergeRes.ok() && mergeRes.rowCount() > 0)
            {
                int64_t dstItemId = mergeRes.getInt64(0, 0);
                int32_t newDstAmount = mergeRes.getInt32(0, 1) + amount;
                (void)conn.execParams(
                    "UPDATE storage_items SET amount = $1 WHERE id = $2",
                    {std::to_string(newDstAmount), std::to_string(dstItemId)});
                (void)conn.execParams(
                    "DELETE FROM storage_items WHERE id = $1",
                    {std::to_string(itemInstanceId)});
                resultingInstanceId = dstItemId;
                merged = true;
            }
        }
        if (!merged)
        {
            (void)conn.execParams(
                "UPDATE storage_items SET storage_id = $1, meta = $2::jsonb WHERE id = $3",
                {std::to_string(dstStorageId), metaStr, std::to_string(itemInstanceId)});
        }
    }
    else
    {
        // Partial stack split
        (void)conn.execParams(
            "UPDATE storage_items SET amount = amount - $1 WHERE id = $2",
            {std::to_string(amount), std::to_string(itemInstanceId)});

        auto splitIns = conn.execParams(
            "INSERT INTO storage_items (storage_id, item_def_id, amount, durability, ammo_count, nested_storage_id, meta) "
            "VALUES ($1, $2, $3, $4, 0, NULL, $5::jsonb) RETURNING id",
            {std::to_string(dstStorageId),
             std::to_string(itemDefId),
             std::to_string(amount),
             std::to_string(durability),
             metaStr});
        if (splitIns.ok() && splitIns.rowCount() > 0)
        {
            resultingInstanceId = splitIns.getInt64(0, 0);
        }
    }

    if (codeName == "GEAR_CLOTHING_OUTFIT" && isLeavingOwner && srcOwnerId > 0)
    {
        syncCharacterWardrobeOutfit(conn, srcOwnerId);
    }

    core::WriteAuditLog(
        conn, realmId,
        actorCharId > 0 ? std::optional<int64_t>(actorCharId) : std::nullopt,
        std::nullopt, std::nullopt, std::nullopt,
        "ITEM_MOVE",
        "STORAGE_" + std::to_string(srcStorageId),
        "STORAGE_" + std::to_string(dstStorageId),
        itemDefId, amount, "Transferred " + codeName);

    if (!tx.commit())
    {
        out["ok"] = false;
        out["error"] = "TRANSFER_COMMIT_FAILED";
        return out;
    }

    out["ok"] = true;
    out["src_storage_id"] = static_cast<Json::Int64>(srcStorageId);
    out["dst_storage_id"] = static_cast<Json::Int64>(dstStorageId);
    out["instance_id"] = static_cast<Json::Int64>(resultingInstanceId);
    out["transferred_amount"] = amount;
    out["transferred_weight_g"] = static_cast<Json::Int64>(transferWeightG);
    return out;
}

Json::Value StorageService::DropItemToWorld(
    const std::string &realmId,
    int64_t actorCharId,
    int64_t srcStorageId,
    int64_t itemInstanceId,
    int32_t amount,
    double posX,
    double posY,
    double posZ,
    const std::string &interiorCode,
    int32_t dimensionId)
{
    int64_t dropStorageId = 0;
    {
        core::ScopedPgConn conn;
        core::PgTransaction tx(conn);
        dropStorageId = CreateStorageInTx(
            conn, realmId, "WORLD_DROP", actorCharId, 500000, 500000,
            false, 0, posX, posY, posZ, interiorCode, dimensionId, 1800);
        if (dropStorageId <= 0 || !tx.commit())
        {
            Json::Value err;
            err["ok"] = false;
            err["error"] = "WORLD_DROP_CREATE_FAILED";
            return err;
        }
    }

    Json::Value res = TransferItem(realmId, actorCharId, srcStorageId, itemInstanceId, dropStorageId, amount);
    res["world_drop_storage_id"] = static_cast<Json::Int64>(dropStorageId);
    return res;
}

Json::Value StorageService::SpawnCorpseLootOnDeath(
    const std::string &realmId,
    int64_t charId,
    double posX,
    double posY,
    double posZ,
    const std::string &interiorCode,
    int32_t dimensionId)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto charRes = conn.execParams(
        "SELECT layer1_storage_id, layer2_storage_id FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!charRes.ok() || charRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }

    int64_t layer1Id = charRes.getInt64(0, 0);
    int64_t corpseStorageId = CreateStorageInTx(
        conn, realmId, "CORPSE_LOOT", charId, 200000, 200000,
        false, 0, posX, posY, posZ, interiorCode, dimensionId, 1200); // TTL = 20 minutes

    // Unequip any clothing outfits that were stored in Layer 1 before moving them to CORPSE_LOOT
    (void)conn.execParams(
        "UPDATE storage_items SET meta = jsonb_set(meta, '{equipped}', 'false'::jsonb) "
        "WHERE storage_id = $1 AND (meta->>'equipped')::boolean = TRUE",
        {std::to_string(layer1Id)});

    // Move 100% of PLAYER_LAYER1 into CORPSE_LOOT (PLAYER_LAYER2 remains untouched!)
    auto moveRes = conn.execParams(
        "UPDATE storage_items SET storage_id = $1 WHERE storage_id = $2",
        {std::to_string(corpseStorageId), std::to_string(layer1Id)});

    syncCharacterWardrobeOutfit(conn, charId);

    core::WriteAuditLog(
        conn, realmId, charId, std::nullopt, std::nullopt, charId,
        "PK_CORPSE_DROP",
        "STORAGE_" + std::to_string(layer1Id),
        "STORAGE_" + std::to_string(corpseStorageId),
        std::nullopt, moveRes.affectedRows(),
        "Transferred 100% of PLAYER_LAYER1 to CORPSE_LOOT; PLAYER_LAYER2 preserved");

    tx.commit();
    out["ok"] = true;
    out["corpse_storage_id"] = static_cast<Json::Int64>(corpseStorageId);
    out["dropped_stacks"] = moveRes.affectedRows();
    return out;
}

Json::Value StorageService::ToggleEquipOutfit(
    const std::string &realmId,
    int64_t charId,
    int64_t outfitItemInstanceId)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto charRes = conn.execParams(
        "SELECT gender, layer1_storage_id, layer2_storage_id FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!charRes.ok() || charRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }

    int64_t layer1Id = charRes.getInt64(0, 1);
    int64_t layer2Id = charRes.getInt64(0, 2);

    auto itemRes = conn.execParams(
        "SELECT si.meta FROM storage_items si "
        "JOIN item_definitions d ON d.id = si.item_def_id "
        "WHERE si.id = $1 AND si.storage_id IN ($2, $3) AND d.code_name = 'GEAR_CLOTHING_OUTFIT' FOR UPDATE",
        {std::to_string(outfitItemInstanceId), std::to_string(layer1Id), std::to_string(layer2Id)});

    if (!itemRes.ok() || itemRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "OUTFIT_ITEM_NOT_IN_CHARACTER_INVENTORY";
        return out;
    }

    Json::Value meta = core::ParseJsonOrDefault(itemRes.getString(0, 0));
    bool currentlyEquipped = meta.get("equipped", false).asBool();

    // Unequip all outfits in Layer 1 and Layer 2 first (Single Active Outfit Invariant)
    (void)conn.execParams(
        "UPDATE storage_items SET meta = jsonb_set(meta, '{equipped}', 'false'::jsonb) "
        "WHERE storage_id IN ($1, $2) AND item_def_id = 91",
        {std::to_string(layer1Id), std::to_string(layer2Id)});

    if (!currentlyEquipped)
    {
        meta["equipped"] = true;
        (void)conn.execParams(
            "UPDATE storage_items SET meta = $1::jsonb WHERE id = $2",
            {core::JsonToString(meta), std::to_string(outfitItemInstanceId)});
    }

    syncCharacterWardrobeOutfit(conn, charId);

    auto updatedChar = conn.execParams("SELECT outfit_code FROM characters WHERE id = $1", {std::to_string(charId)});
    std::string activeOutfit = updatedChar.ok() && updatedChar.rowCount() > 0 ? updatedChar.getString(0, 0) : "";

    tx.commit();
    out["ok"] = true;
    out["equipped"] = !currentlyEquipped;
    out["active_outfit_code"] = activeOutfit;
    return out;
}

Json::Value StorageService::PurgeExpiredWorldStorages(const std::string &realmId)
{
    Json::Value out;
    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "DELETE FROM storages WHERE realm_id = $1 AND storage_type IN ('WORLD_DROP', 'CORPSE_LOOT') "
        "AND expires_at IS NOT NULL AND expires_at <= NOW()",
        {realmId});
    out["ok"] = true;
    out["purged_count"] = res.affectedRows();
    return out;
}

} // namespace sarp::services

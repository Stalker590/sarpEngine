#pragma once

#include "core/db_pool.hpp"

#include <json/json.h>

#include <cstdint>
#include <string>
#include <utility>

namespace sarp::services
{

struct StorageMetrics
{
    int64_t currentWeightG{0};
    int64_t currentVolumeMl{0};
    int64_t maxWeightG{0};
    int64_t maxVolumeMl{0};
};

class StorageService
{
public:
    // Calculates total recursive mass (grams) and volume (milliliters) up to MAX_NESTING_DEPTH = 2
    static StorageMetrics CalculateStorageMetrics(
        const core::ScopedPgConn &conn,
        int64_t storageId,
        int32_t depth = 0);

    //Calculates single item instance weight in grams (including loaded rounds & Tactical Sling -25%)
    static int64_t CalculateItemInstanceWeightG(
        int32_t baseWeightG,
        int32_t amount,
        int32_t ammoCount,
        int32_t ammoUnitWeightG,
        const Json::Value &meta);

    static Json::Value GetStorageContents(
        const std::string &realmId,
        int64_t storageId);

    static int64_t CreateStorageInTx(
        const core::ScopedPgConn &conn,
        const std::string &realmId,
        const std::string &storageType,
        int64_t ownerId,
        int64_t maxWeightG,
        int64_t maxVolumeMl,
        bool isLocked = false,
        int32_t lockLevel = 0,
        double posX = 0.0,
        double posY = 0.0,
        double posZ = 0.0,
        const std::string &interiorCode = "EXT_WORLD",
        int32_t dimensionId = 0,
        int32_t ttlSeconds = 0);

    static Json::Value GiveItemInTx(
        const core::ScopedPgConn &conn,
        const std::string &realmId,
        int64_t dstStorageId,
        const std::string &itemCodeName,
        int32_t amount,
        int32_t ammoCount,
        double durability,
        const Json::Value &meta,
        int64_t actorCharId = 0);

    static Json::Value GiveItem(
        const std::string &realmId,
        int64_t dstStorageId,
        const std::string &itemCodeName,
        int32_t amount,
        int32_t ammoCount,
        double durability,
        const Json::Value &meta,
        int64_t actorCharId = 0);

    // Atomic Transfer using PostgreSQL row-level locking:
    // SELECT ... FROM storages WHERE id IN ($1, $2) ORDER BY id FOR UPDATE
    static Json::Value TransferItem(
        const std::string &realmId,
        int64_t actorCharId,
        int64_t srcStorageId,
        int64_t itemInstanceId,
        int64_t dstStorageId,
        int32_t amount);

    // Drops an item onto the ground into a WORLD_DROP container (TTL = 30 min)
    static Json::Value DropItemToWorld(
        const std::string &realmId,
        int64_t actorCharId,
        int64_t srcStorageId,
        int64_t itemInstanceId,
        int32_t amount,
        double posX,
        double posY,
        double posZ,
        const std::string &interiorCode,
        int32_t dimensionId);

    // Player Kill (PK): Spawns CORPSE_LOOT (TTL = 20 min) and transfers 100% of PLAYER_LAYER1
    static Json::Value SpawnCorpseLootOnDeath(
        const std::string &realmId,
        int64_t charId,
        double posX,
        double posY,
        double posZ,
        const std::string &interiorCode,
        int32_t dimensionId);

    // Wardrobe Outfit Equip/Unequip (single active outfit invariant + underwear fallback)
    static Json::Value ToggleEquipOutfit(
        const std::string &realmId,
        int64_t charId,
        int64_t outfitItemInstanceId);

    // Purges expired CORPSE_LOOT and WORLD_DROP containers
    static Json::Value PurgeExpiredWorldStorages(const std::string &realmId);
};

} // namespace sarp::services

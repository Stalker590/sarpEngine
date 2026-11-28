#pragma once

#include <json/json.h>

#include <cstdint>
#include <string>

namespace sarp::services
{

struct DynamicYieldResult
{
    int32_t finalUnits{1};
    int32_t baseRoll{10};
    double skillBonusPct{0.0};
    double toolBonusPct{0.0};
    double vitalsBonusPct{0.0};
    double roleEnvBonusPct{0.0};
    double seamMultiplier{1.0};
    std::string seamLabel{"Standard Seam"};
    std::string breakdownText;
};

class EconomyService
{
public:
    static DynamicYieldResult CalculateDynamicNodeYield(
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
        int32_t unitVolumeMl);

    static Json::Value HarvestWorkNode(
        const std::string &realmId,
        int64_t charId,
        int32_t enterpriseId,
        int32_t nodeIndex,
        int32_t worldHour,
        bool isStormyWeather);

    static Json::Value DeliverExtractedResources(
        const std::string &realmId,
        int64_t charId,
        int32_t enterpriseId,
        const std::string &itemCodeName,
        int32_t amount);

    static Json::Value ExecuteCraftRecipe(
        const std::string &realmId,
        int64_t charId,
        int32_t recipeId,
        const std::string &stationType);

    static Json::Value GetPortMarketQuotes(
        const std::string &realmId,
        int32_t portId);

    static Json::Value ExecutePortExport(
        const std::string &realmId,
        int64_t truckerCharId,
        int32_t sourceEnterpriseId,
        int32_t portId,
        const std::string &itemCodeName,
        int32_t amount);

    static Json::Value ExecutePortImport(
        const std::string &realmId,
        int64_t buyerCharId,
        int32_t destEnterpriseId,
        int32_t portId,
        const std::string &itemCodeName,
        int32_t amount);

    static Json::Value CreateLogisticsContract(
        const std::string &realmId,
        int32_t sourceEnterpriseId,
        const std::string &destType,
        int32_t destId,
        const std::string &itemCodeName,
        int32_t amount);

    static Json::Value UpdateLogisticsContractStatus(
        const std::string &realmId,
        int64_t contractId,
        int64_t actorCharId,
        const std::string &newStatus);

    // Phase 15.2: /foundbiz (Legal State-Registered vs Clandestine Underground Operations)
    static Json::Value FoundEnterprise(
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
        const std::string &workMode);

    // Phase 15.3: /editbiz (Non-Admin Work-Node Editor & Warehouse Upgrade)
    static Json::Value EditEnterprise(
        const std::string &realmId,
        int64_t actorCharId,
        int32_t enterpriseId,
        const std::string &action,
        const Json::Value &params);

    // Phase 15.2: /raidbiz (Law Enforcement Contraband Raid on Clandestine Enterprise)
    static Json::Value RaidClandestineEnterprise(
        const std::string &realmId,
        int64_t officerCharId,
        int32_t enterpriseId);
};

} // namespace sarp::services

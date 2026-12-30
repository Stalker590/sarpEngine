#pragma once

#include <json/json.h>

#include <cstdint>
#include <string>

namespace sarp::services
{

class WorldService
{
public:
    // 1. Banking, Multi-Currency & Money Laundering
    static Json::Value DepositCashToAtm(
        const std::string &realmId,
        int64_t charId,
        int64_t cashItemInstanceId,
        int32_t amountUsd);

    static Json::Value WithdrawCashFromAtm(
        const std::string &realmId,
        int64_t charId,
        int32_t amountUsd);

    static Json::Value WireTransferUsd(
        const std::string &realmId,
        int64_t senderCharId,
        const std::string &targetIban,
        int64_t amountUsd);

    static Json::Value LaunderDirtyCash(
        const std::string &realmId,
        int64_t actorCharId,
        int32_t enterpriseId,
        int64_t dirtyCashInstanceId,
        int32_t amountUsd,
        int32_t taxRatePercent);

    // 2. Unified Organizations, ORG_VAULT & Zero-Faucet Armory
    static Json::Value ListOrganizations(const std::string &realmId);

    static Json::Value SetOrganizationPoint(
        const std::string &realmId,
        int64_t actorCharId,
        int32_t orgId,
        const std::string &pointType,
        double posX,
        double posY,
        double posZ,
        const std::string &interiorCode,
        int32_t dimensionId);

    static Json::Value RequisitionFromArmory(
        const std::string &realmId,
        int64_t memberCharId,
        int32_t orgId,
        int64_t vaultItemInstanceId,
        int32_t amount);

    static Json::Value BreachOrganizationVault(
        const std::string &realmId,
        int64_t raiderCharId,
        int32_t targetOrgId);

    // 3. 100-Level Wanted System, Arrests & Penal Labor
    static Json::Value ModifyWantedLevel(
        const std::string &realmId,
        int64_t officerCharId,
        int64_t suspectCharId,
        int32_t delta,
        bool isIllegalArmsCharge,
        const std::string &reason);

    static Json::Value ArrestCharacter(
        const std::string &realmId,
        int64_t officerCharId,
        int64_t suspectCharId);

    static Json::Value ArrestCharacterToKpz(
        const std::string &realmId,
        int64_t officerCharId,
        int64_t suspectCharId,
        int32_t kpzFacilityId,
        int32_t wantedLevelOverride = -1);

    static Json::Value SentenceDetainee(
        const std::string &realmId,
        int64_t judgeCharId,
        int64_t adminAccountId,
        int64_t targetCharId,
        const std::string &facilityType,
        int32_t sentenceMinutes,
        const std::string &reason);

    static Json::Value PerformPenalLabor(
        const std::string &realmId,
        int64_t prisonerCharId,
        int32_t laborSecondsReduction);

    // 4. Universal Real Estate Constructor & Municipal Utilities
    static Json::Value CreateProperty(
        const std::string &realmId,
        int64_t adminAccountId,
        const std::string &name,
        const std::string &propType,
        const std::string &ownership,
        int64_t ownerCharId,
        int32_t ownerOrgId,
        const std::string &interiorPresetCode,
        int64_t purchasePriceUsd,
        int32_t rentPerDayUsd,
        int64_t maxWeightG,
        int64_t maxVolumeMl,
        int32_t lockLevel,
        int32_t garageCapacity,
        double extX,
        double extY,
        double extZ);

    static Json::Value BreachPropertyDoor(
        const std::string &realmId,
        int64_t actorCharId,
        int32_t propertyId,
        const std::string &method);

    static Json::Value PayPropertyUtilityBills(
        const std::string &realmId,
        int64_t charId,
        int32_t propertyId);

    static Json::Value ConfigurePropertyGarage(
        const std::string &realmId,
        int64_t actorAccountId,
        int64_t actorCharId,
        int32_t propertyId,
        const std::string &action,
        double garageX,
        double garageY,
        double garageZ,
        double garageAngle,
        const std::string &garageInteriorCode,
        int32_t garageDimensionId,
        int32_t garageCapacity,
        bool garageIsLocked,
        double garageExitX,
        double garageExitY,
        double garageExitZ);

    static Json::Value GetInteriorCatalog(const std::string &categoryFilter);

    static Json::Value AssignPropertyOwner(
        const std::string &realmId,
        int64_t adminAccountId,
        int32_t propertyId,
        const std::string &ownership,
        int32_t ownerPlayerId,
        int64_t ownerCharId,
        int32_t ownerOrgId);

    // 5. Vehicles, Physical Keys, Fuel Grades, Theft & Chop Shops
    static Json::Value CreateVehicle(
        const std::string &realmId,
        const std::string &modelCode,
        const std::string &plate,
        const std::string &ownerType,
        int64_t ownerId,
        const std::string &fuelType,
        int32_t maxFuelMl,
        int64_t trunkMaxWeightG,
        int64_t trunkMaxVolumeMl,
        double posX,
        double posY,
        double posZ,
        double posA);

    static Json::Value VerifyKeyOrHotwireIgnition(
        const std::string &realmId,
        int64_t charId,
        int32_t vehicleId,
        bool attemptHotwire);

    static Json::Value RefuelVehicle(
        const std::string &realmId,
        int64_t charId,
        int32_t vehicleId,
        const std::string &pumpedFuelType,
        int32_t addedFuelMl);

    static Json::Value BreakVehicleWindow(
        const std::string &realmId,
        int64_t charId,
        int32_t vehicleId,
        bool wearingGloves);

    static Json::Value DismantleVehicleAtChopShop(
        const std::string &realmId,
        int64_t charId,
        int32_t vehicleId,
        int32_t chopShopEnterpriseId);

    // 6. Telecommunications, Burner Phones, Wiretaps & Forensics
    static Json::Value IssueSimCard(
        const std::string &realmId,
        int64_t charId,
        bool isBurnerSim);

    static Json::Value SetPhoneWiretap(
        const std::string &realmId,
        int64_t agentCharId,
        const std::string &phoneNumber,
        bool enableWiretap);

    static Json::Value DispatchPhoneMessage(
        const std::string &realmId,
        int64_t senderCharId,
        const std::string &fromPhone,
        const std::string &toPhone,
        const std::string &messageText);

    static Json::Value InspectNearbyForensics(
        const std::string &realmId,
        int64_t investigatorCharId,
        double posX,
        double posY,
        double posZ,
        double radiusMeters);
};

} // namespace sarp::services

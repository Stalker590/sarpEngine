#pragma once

#include <json/json.h>

#include <cstdint>
#include <string>

namespace sarp::services
{

class CharacterService
{
public:
    static Json::Value CreateCharacter(
        const std::string &realmId,
        int64_t accountId,
        const std::string &rpName,
        int32_t gender,
        int32_t race,
        int32_t roleId);

    static Json::Value GetCharacterProfile(
        const std::string &realmId,
        int64_t charId);

    static Json::Value ModifySkill(
        const std::string &realmId,
        int64_t charId,
        const std::string &skillName,
        int32_t delta);

    static Json::Value TickSurvivalAndPlaytime(
        const std::string &realmId,
        int64_t charId,
        int32_t elapsedSeconds,
        int64_t lastPacketDeltaMs,
        bool isInMetropolitanArea);

    static Json::Value ApplyBallisticDamage(
        const std::string &realmId,
        int64_t attackerCharId,
        int64_t victimCharId,
        const std::string &weaponCode,
        const std::string &caliberCode,
        int32_t bodypart,
        double distanceMeters,
        double victimX,
        double victimY,
        double victimZ);

    static Json::Value ApplyExplosionTrauma(
        const std::string &realmId,
        int64_t victimCharId,
        int32_t chargeMassG,
        double distanceMeters);

    static Json::Value TreatPatient(
        const std::string &realmId,
        int64_t medicCharId,
        int64_t patientCharId,
        const std::string &medicalItemCode);

    static Json::Value ExecuteCharacterKill(
        const std::string &realmId,
        int64_t actorCharId,
        int64_t adminAccountId,
        int64_t targetCharId,
        const std::string &reason);

    static Json::Value FireWeaponShot(
        const std::string &realmId,
        int64_t charId,
        int64_t firearmInstanceId,
        double posX,
        double posY,
        double posZ,
        const std::string &interiorCode,
        int32_t dimensionId);

    static Json::Value ModifyFirearmAttachment(
        const std::string &realmId,
        int64_t charId,
        int64_t firearmInstanceId,
        const std::string &action,
        const std::string &modItemCode);

    static Json::Value AdminGrantOutfitItem(
        const std::string &realmId,
        int64_t adminAccountId,
        int64_t actorCharId,
        int64_t targetCharId,
        const std::string &outfitCode,
        const Json::Value &outfitMeta,
        int64_t forceItemId = 0,
        bool writeAudit = true);
};

} // namespace sarp::services

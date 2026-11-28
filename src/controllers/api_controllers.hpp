#pragma once

#include <drogon/drogon.h>

namespace sarp::controllers
{

class CoreApiController : public drogon::HttpController<CoreApiController>
{
public:
    METHOD_LIST_BEGIN
    // Health & Metadata
    ADD_METHOD_TO(CoreApiController::health, "/api/v1/health", drogon::Get);
    ADD_METHOD_TO(CoreApiController::roleTemplates, "/api/v1/roles/templates", drogon::Get);

    // 1. Auth & RBAC Admin
    ADD_METHOD_TO(CoreApiController::authRegister, "/api/v1/auth/register", drogon::Post);
    ADD_METHOD_TO(CoreApiController::authLogin, "/api/v1/auth/login", drogon::Post);
    ADD_METHOD_TO(CoreApiController::authPassword, "/api/v1/auth/password", drogon::Post);
    ADD_METHOD_TO(CoreApiController::authDisconnect, "/api/v1/auth/disconnect", drogon::Post);
    ADD_METHOD_TO(CoreApiController::adminListRoles, "/api/v1/admin/roles", drogon::Get);
    ADD_METHOD_TO(CoreApiController::adminCreateRole, "/api/v1/admin/roles/create", drogon::Post);
    ADD_METHOD_TO(CoreApiController::adminDeleteRole, "/api/v1/admin/roles/delete", drogon::Post);
    ADD_METHOD_TO(CoreApiController::adminSetRolePerm, "/api/v1/admin/roles/permission", drogon::Post);
    ADD_METHOD_TO(CoreApiController::adminAssignRole, "/api/v1/admin/assign", drogon::Post);
    ADD_METHOD_TO(CoreApiController::adminPunish, "/api/v1/admin/punish", drogon::Post);
    ADD_METHOD_TO(CoreApiController::adminUnpunish, "/api/v1/admin/unpunish", drogon::Post);
    ADD_METHOD_TO(CoreApiController::adminQueryAudit, "/api/v1/admin/audit", drogon::Get);

    // 2. Characters, 25 Roles, 41 Skills, Trauma & Weapons
    ADD_METHOD_TO(CoreApiController::characterCreate, "/api/v1/characters/create", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterProfile, "/api/v1/characters/profile", drogon::Get);
    ADD_METHOD_TO(CoreApiController::characterModifySkill, "/api/v1/characters/skills/modify", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterTick, "/api/v1/characters/tick", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterDamage, "/api/v1/characters/damage", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterExplosion, "/api/v1/characters/explosion", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterTreat, "/api/v1/characters/treat", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterCk, "/api/v1/characters/ck", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterWeaponFire, "/api/v1/characters/weapon/fire", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterWeaponModify, "/api/v1/characters/weapon/modify", drogon::Post);

    // 3. Universal Polymorphic Storage Engine
    ADD_METHOD_TO(CoreApiController::storageContents, "/api/v1/storages/contents", drogon::Get);
    ADD_METHOD_TO(CoreApiController::storageGive, "/api/v1/storages/give", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageTransfer, "/api/v1/storages/transfer", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageDrop, "/api/v1/storages/drop", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageCorpse, "/api/v1/storages/corpse", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageToggleOutfit, "/api/v1/storages/outfit/toggle", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storagePurge, "/api/v1/storages/purge", drogon::Post);

    // 4. Zero-Faucet Economy, Crafting, Ports, Logistics & Player Enterprises
    ADD_METHOD_TO(CoreApiController::economyHarvest, "/api/v1/economy/harvest", drogon::Post);
    ADD_METHOD_TO(CoreApiController::economyDeliver, "/api/v1/economy/deliver", drogon::Post);
    ADD_METHOD_TO(CoreApiController::economyCraft, "/api/v1/economy/craft", drogon::Post);
    ADD_METHOD_TO(CoreApiController::portsQuotes, "/api/v1/ports/quotes", drogon::Get);
    ADD_METHOD_TO(CoreApiController::portsExport, "/api/v1/ports/export", drogon::Post);
    ADD_METHOD_TO(CoreApiController::portsImport, "/api/v1/ports/import", drogon::Post);
    ADD_METHOD_TO(CoreApiController::logisticsCreateContract, "/api/v1/logistics/contracts/create", drogon::Post);
    ADD_METHOD_TO(CoreApiController::logisticsUpdateStatus, "/api/v1/logistics/contracts/status", drogon::Post);
    ADD_METHOD_TO(CoreApiController::enterpriseFound, "/api/v1/economy/enterprises/found", drogon::Post);
    ADD_METHOD_TO(CoreApiController::enterpriseEdit, "/api/v1/economy/enterprises/edit", drogon::Post);
    ADD_METHOD_TO(CoreApiController::enterpriseRaid, "/api/v1/economy/enterprises/raid", drogon::Post);

    // 5. Banking, Organizations, Justice, Properties, Vehicles, Telecom & Forensics
    ADD_METHOD_TO(CoreApiController::bankingDeposit, "/api/v1/banking/deposit", drogon::Post);
    ADD_METHOD_TO(CoreApiController::bankingWithdraw, "/api/v1/banking/withdraw", drogon::Post);
    ADD_METHOD_TO(CoreApiController::bankingWire, "/api/v1/banking/wire", drogon::Post);
    ADD_METHOD_TO(CoreApiController::bankingLaunder, "/api/v1/banking/launder", drogon::Post);
    ADD_METHOD_TO(CoreApiController::organizationsList, "/api/v1/organizations/list", drogon::Get);
    ADD_METHOD_TO(CoreApiController::organizationsSetpoint, "/api/v1/organizations/setpoint", drogon::Post);
    ADD_METHOD_TO(CoreApiController::organizationsArmory, "/api/v1/organizations/armory/requisition", drogon::Post);
    ADD_METHOD_TO(CoreApiController::organizationsVaultBreach, "/api/v1/organizations/vault/breach", drogon::Post);
    ADD_METHOD_TO(CoreApiController::justiceWanted, "/api/v1/justice/wanted", drogon::Post);
    ADD_METHOD_TO(CoreApiController::justiceArrest, "/api/v1/justice/arrest", drogon::Post);
    ADD_METHOD_TO(CoreApiController::justiceLabor, "/api/v1/justice/labor", drogon::Post);
    ADD_METHOD_TO(CoreApiController::propertiesCreate, "/api/v1/properties/create", drogon::Post);
    ADD_METHOD_TO(CoreApiController::propertiesBreach, "/api/v1/properties/breach", drogon::Post);
    ADD_METHOD_TO(CoreApiController::propertiesPaybills, "/api/v1/properties/paybills", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesCreate, "/api/v1/vehicles/create", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesIgnition, "/api/v1/vehicles/ignition", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesRefuel, "/api/v1/vehicles/refuel", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesBreakWindow, "/api/v1/vehicles/breakwindow", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesChopShop, "/api/v1/vehicles/chopshop", drogon::Post);
    ADD_METHOD_TO(CoreApiController::telecomIssueSim, "/api/v1/telecom/sim/issue", drogon::Post);
    ADD_METHOD_TO(CoreApiController::telecomWiretap, "/api/v1/telecom/wiretap", drogon::Post);
    ADD_METHOD_TO(CoreApiController::telecomDispatch, "/api/v1/telecom/dispatch", drogon::Post);
    ADD_METHOD_TO(CoreApiController::forensicsInspect, "/api/v1/forensics/inspect", drogon::Post);
    METHOD_LIST_END

    void health(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void roleTemplates(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);

    void authRegister(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void authLogin(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void authPassword(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void authDisconnect(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void adminListRoles(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void adminCreateRole(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void adminDeleteRole(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void adminSetRolePerm(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void adminAssignRole(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void adminPunish(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void adminUnpunish(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void adminQueryAudit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);

    void characterCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterProfile(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterModifySkill(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterTick(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterDamage(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterExplosion(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterTreat(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterCk(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterWeaponFire(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterWeaponModify(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);

    void storageContents(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageGive(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageTransfer(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageDrop(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageCorpse(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageToggleOutfit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storagePurge(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);

    void economyHarvest(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyDeliver(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyCraft(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void portsQuotes(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void portsExport(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void portsImport(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void logisticsCreateContract(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void logisticsUpdateStatus(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void enterpriseFound(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void enterpriseEdit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void enterpriseRaid(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);

    void bankingDeposit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void bankingWithdraw(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void bankingWire(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void bankingLaunder(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void organizationsList(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void organizationsSetpoint(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void organizationsArmory(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void organizationsVaultBreach(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void justiceWanted(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void justiceArrest(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void justiceLabor(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesBreach(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesPaybills(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesIgnition(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesRefuel(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesBreakWindow(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesChopShop(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void telecomIssueSim(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void telecomWiretap(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void telecomDispatch(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void forensicsInspect(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
};

} // namespace sarp::controllers

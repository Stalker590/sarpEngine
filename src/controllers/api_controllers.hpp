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
    ADD_METHOD_TO(CoreApiController::itemsDefinitions, "/api/v1/items/definitions", drogon::Get);

    // 1. Auth & RBAC Admin
    ADD_METHOD_TO(CoreApiController::authLookup, "/api/v1/auth/lookup", drogon::Post);
    ADD_METHOD_TO(CoreApiController::authSession, "/api/v1/auth/session", drogon::Post);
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
    ADD_METHOD_TO(CoreApiController::adminAccountState, "/api/v1/admin/account-state", drogon::Get);
    ADD_METHOD_TO(CoreApiController::adminQueryAudit, "/api/v1/admin/audit", drogon::Get);
    ADD_METHOD_TO(CoreApiController::adminAuditLog, "/api/v1/admin/audit/log", drogon::Post);
    ADD_METHOD_TO(CoreApiController::adminGiveOutfitItem, "/api/v1/admin/give-outfit-item", drogon::Post);

    // 2. Characters, 25 Roles, 41 Skills, Trauma & Weapons
    ADD_METHOD_TO(CoreApiController::characterCreate, "/api/v1/characters/create", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterByAccount, "/api/v1/characters/by-account", drogon::Get);
    ADD_METHOD_TO(CoreApiController::characterProfile, "/api/v1/characters/profile", drogon::Get);
    ADD_METHOD_TO(CoreApiController::characterSave, "/api/v1/characters/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterSkillsGet, "/api/v1/characters/skills", drogon::Get);
    ADD_METHOD_TO(CoreApiController::characterModifySkill, "/api/v1/characters/skills/modify", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterSkillsSave, "/api/v1/characters/skills/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterInjuriesGet, "/api/v1/characters/injuries", drogon::Get);
    ADD_METHOD_TO(CoreApiController::characterInjuriesSave, "/api/v1/characters/injuries/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterTick, "/api/v1/characters/tick", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterDamage, "/api/v1/characters/damage", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterExplosion, "/api/v1/characters/explosion", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterTreat, "/api/v1/characters/treat", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterCk, "/api/v1/characters/ck", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterWeaponFire, "/api/v1/characters/weapon/fire", drogon::Post);
    ADD_METHOD_TO(CoreApiController::characterWeaponModify, "/api/v1/characters/weapon/modify", drogon::Post);

    // 3. Universal Polymorphic Storage Engine
    ADD_METHOD_TO(CoreApiController::storagesPersistent, "/api/v1/storages/persistent", drogon::Get);
    ADD_METHOD_TO(CoreApiController::storageCreate, "/api/v1/storages/create", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageUpdate, "/api/v1/storages/update", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageItemUpdate, "/api/v1/storages/item/update", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageRemove, "/api/v1/storages/remove", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageContents, "/api/v1/storages/contents", drogon::Get);
    ADD_METHOD_TO(CoreApiController::storageGive, "/api/v1/storages/give", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageTransfer, "/api/v1/storages/transfer", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageDrop, "/api/v1/storages/drop", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageCorpse, "/api/v1/storages/corpse", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storageToggleOutfit, "/api/v1/storages/outfit/toggle", drogon::Post);
    ADD_METHOD_TO(CoreApiController::storagePurge, "/api/v1/storages/purge", drogon::Post);

    // 4. Zero-Faucet Economy, Crafting, Ports, Logistics & Player Enterprises
    ADD_METHOD_TO(CoreApiController::economyEnterprises, "/api/v1/economy/enterprises", drogon::Get);
    ADD_METHOD_TO(CoreApiController::economyEnterprisesSave, "/api/v1/economy/enterprises/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::economyEnterprisesDelete, "/api/v1/economy/enterprises/delete", drogon::Post);
    ADD_METHOD_TO(CoreApiController::economyWorkpoints, "/api/v1/economy/workpoints", drogon::Get);
    ADD_METHOD_TO(CoreApiController::economyWorkpointsSave, "/api/v1/economy/workpoints/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::economyWorkpointsDelete, "/api/v1/economy/workpoints/delete", drogon::Post);
    ADD_METHOD_TO(CoreApiController::economyRecipes, "/api/v1/economy/recipes", drogon::Get);
    ADD_METHOD_TO(CoreApiController::economyOrders, "/api/v1/economy/orders", drogon::Get);
    ADD_METHOD_TO(CoreApiController::economyOrdersSave, "/api/v1/economy/orders/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::economyOrdersDelete, "/api/v1/economy/orders/delete", drogon::Post);
    ADD_METHOD_TO(CoreApiController::economyHarvest, "/api/v1/economy/harvest", drogon::Post);
    ADD_METHOD_TO(CoreApiController::economyDeliver, "/api/v1/economy/deliver", drogon::Post);
    ADD_METHOD_TO(CoreApiController::economyCraft, "/api/v1/economy/craft", drogon::Post);
    ADD_METHOD_TO(CoreApiController::portsQuotes, "/api/v1/ports/quotes", drogon::Get);
    ADD_METHOD_TO(CoreApiController::portsQuotesSave, "/api/v1/ports/quotes/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::portsExport, "/api/v1/ports/export", drogon::Post);
    ADD_METHOD_TO(CoreApiController::portsImport, "/api/v1/ports/import", drogon::Post);
    ADD_METHOD_TO(CoreApiController::logisticsContracts, "/api/v1/logistics/contracts", drogon::Get);
    ADD_METHOD_TO(CoreApiController::logisticsContractsSave, "/api/v1/logistics/contracts/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::logisticsCreateContract, "/api/v1/logistics/contracts/create", drogon::Post);
    ADD_METHOD_TO(CoreApiController::logisticsUpdateStatus, "/api/v1/logistics/contracts/status", drogon::Post);
    ADD_METHOD_TO(CoreApiController::enterpriseFound, "/api/v1/economy/enterprises/found", drogon::Post);
    ADD_METHOD_TO(CoreApiController::enterpriseEdit, "/api/v1/economy/enterprises/edit", drogon::Post);
    ADD_METHOD_TO(CoreApiController::enterpriseRaid, "/api/v1/economy/enterprises/raid", drogon::Post);

    // 5. Banking, Organizations, Justice, Properties, Vehicles, Telecom & Forensics
    ADD_METHOD_TO(CoreApiController::bankingLookup, "/api/v1/banking/lookup", drogon::Get);
    ADD_METHOD_TO(CoreApiController::bankingStatement, "/api/v1/banking/statement", drogon::Get);
    ADD_METHOD_TO(CoreApiController::bankingAccountsSave, "/api/v1/banking/accounts/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::bankingDeposit, "/api/v1/banking/deposit", drogon::Post);
    ADD_METHOD_TO(CoreApiController::bankingWithdraw, "/api/v1/banking/withdraw", drogon::Post);
    ADD_METHOD_TO(CoreApiController::bankingWire, "/api/v1/banking/wire", drogon::Post);
    ADD_METHOD_TO(CoreApiController::bankingLaunder, "/api/v1/banking/launder", drogon::Post);
    ADD_METHOD_TO(CoreApiController::organizationsList, "/api/v1/organizations/list", drogon::Get);
    ADD_METHOD_TO(CoreApiController::organizationsMembers, "/api/v1/organizations/members", drogon::Get);
    ADD_METHOD_TO(CoreApiController::organizationsSave, "/api/v1/organizations/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::organizationsRanksSave, "/api/v1/organizations/ranks/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::organizationsSetpoint, "/api/v1/organizations/setpoint", drogon::Post);
    ADD_METHOD_TO(CoreApiController::organizationsArmory, "/api/v1/organizations/armory/requisition", drogon::Post);
    ADD_METHOD_TO(CoreApiController::organizationsVaultBreach, "/api/v1/organizations/vault/breach", drogon::Post);
    ADD_METHOD_TO(CoreApiController::justiceWanted, "/api/v1/justice/wanted", drogon::Post);
    ADD_METHOD_TO(CoreApiController::justiceArrest, "/api/v1/justice/arrest", drogon::Post);
    ADD_METHOD_TO(CoreApiController::justiceKpzArrest, "/api/v1/justice/kpz-arrest", drogon::Post);
    ADD_METHOD_TO(CoreApiController::justiceSentence, "/api/v1/justice/sentence", drogon::Post);
    ADD_METHOD_TO(CoreApiController::justiceLabor, "/api/v1/justice/labor", drogon::Post);
    ADD_METHOD_TO(CoreApiController::propertiesList, "/api/v1/properties/list", drogon::Get);
    ADD_METHOD_TO(CoreApiController::propertiesCreate, "/api/v1/properties/create", drogon::Post);
    ADD_METHOD_TO(CoreApiController::propertiesSave, "/api/v1/properties/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::propertiesDelete, "/api/v1/properties/delete", drogon::Post);
    ADD_METHOD_TO(CoreApiController::propertiesBreach, "/api/v1/properties/breach", drogon::Post);
    ADD_METHOD_TO(CoreApiController::propertiesPaybills, "/api/v1/properties/paybills", drogon::Post);
    ADD_METHOD_TO(CoreApiController::propertiesGarage, "/api/v1/properties/garage", drogon::Post);
    ADD_METHOD_TO(CoreApiController::propertiesInteriors, "/api/v1/properties/interiors", drogon::Get);
    ADD_METHOD_TO(CoreApiController::propertiesOwner, "/api/v1/properties/owner", drogon::Patch);
    ADD_METHOD_TO(CoreApiController::propertiesOwner, "/api/v1/properties/owner", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesList, "/api/v1/vehicles/list", drogon::Get);
    ADD_METHOD_TO(CoreApiController::vehiclesCreate, "/api/v1/vehicles/create", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesSave, "/api/v1/vehicles/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesDelete, "/api/v1/vehicles/delete", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesIgnition, "/api/v1/vehicles/ignition", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesRefuel, "/api/v1/vehicles/refuel", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesBreakWindow, "/api/v1/vehicles/breakwindow", drogon::Post);
    ADD_METHOD_TO(CoreApiController::vehiclesChopShop, "/api/v1/vehicles/chopshop", drogon::Post);
    ADD_METHOD_TO(CoreApiController::telecomSims, "/api/v1/telecom/sims", drogon::Get);
    ADD_METHOD_TO(CoreApiController::telecomSimsSave, "/api/v1/telecom/sims/save", drogon::Post);
    ADD_METHOD_TO(CoreApiController::telecomIssueSim, "/api/v1/telecom/sim/issue", drogon::Post);
    ADD_METHOD_TO(CoreApiController::telecomWiretap, "/api/v1/telecom/wiretap", drogon::Post);
    ADD_METHOD_TO(CoreApiController::telecomDispatch, "/api/v1/telecom/dispatch", drogon::Post);
    ADD_METHOD_TO(CoreApiController::forensicsActive, "/api/v1/forensics/active", drogon::Get);
    ADD_METHOD_TO(CoreApiController::forensicsCreate, "/api/v1/forensics/create", drogon::Post);
    ADD_METHOD_TO(CoreApiController::forensicsDelete, "/api/v1/forensics/delete", drogon::Post);
    ADD_METHOD_TO(CoreApiController::forensicsInspect, "/api/v1/forensics/inspect", drogon::Post);
    METHOD_LIST_END

    void health(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void roleTemplates(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void itemsDefinitions(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);

    void authLookup(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void authSession(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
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
    void adminAccountState(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void adminQueryAudit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void adminAuditLog(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void adminGiveOutfitItem(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);

    void characterCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterByAccount(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterProfile(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterSkillsGet(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterModifySkill(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterSkillsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterInjuriesGet(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterInjuriesSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterTick(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterDamage(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterExplosion(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterTreat(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterCk(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterWeaponFire(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void characterWeaponModify(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);

    void storagesPersistent(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageUpdate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageItemUpdate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageRemove(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageContents(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageGive(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageTransfer(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageDrop(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageCorpse(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storageToggleOutfit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void storagePurge(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);

    void economyEnterprises(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyEnterprisesSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyEnterprisesDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyWorkpoints(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyWorkpointsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyWorkpointsDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyRecipes(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyOrders(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyOrdersSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyOrdersDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyHarvest(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyDeliver(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void economyCraft(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void portsQuotes(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void portsQuotesSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void portsExport(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void portsImport(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void logisticsContracts(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void logisticsContractsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void logisticsCreateContract(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void logisticsUpdateStatus(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void enterpriseFound(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void enterpriseEdit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void enterpriseRaid(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);

    void bankingLookup(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void bankingStatement(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void bankingAccountsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void bankingDeposit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void bankingWithdraw(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void bankingWire(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void bankingLaunder(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void organizationsList(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void organizationsMembers(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void organizationsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void organizationsRanksSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void organizationsSetpoint(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void organizationsArmory(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void organizationsVaultBreach(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void justiceWanted(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void justiceArrest(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void justiceKpzArrest(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void justiceSentence(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void justiceLabor(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesList(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesBreach(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesPaybills(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesGarage(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesInteriors(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void propertiesOwner(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesList(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesIgnition(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesRefuel(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesBreakWindow(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void vehiclesChopShop(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void telecomSims(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void telecomSimsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void telecomIssueSim(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void telecomWiretap(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void telecomDispatch(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void forensicsActive(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void forensicsCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void forensicsDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
    void forensicsInspect(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb);
};

} // namespace sarp::controllers

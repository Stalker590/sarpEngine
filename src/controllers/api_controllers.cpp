#include "controllers/api_controllers.hpp"
#include "core/config.hpp"
#include "core/db_pool.hpp"
#include "domain/role_registry.hpp"
#include "services/auth_rbac_service.hpp"
#include "services/character_service.hpp"
#include "services/economy_service.hpp"
#include "services/storage_service.hpp"
#include "services/world_service.hpp"

#include <cstdlib>

namespace sarp::controllers
{

namespace
{
Json::Value parseBody(const drogon::HttpRequestPtr &req)
{
    auto ptr = req->getJsonObject();
    if (ptr && ptr->isObject())
    {
        return *ptr;
    }
    return Json::Value(Json::objectValue);
}

void sendJson(std::function<void(const drogon::HttpResponsePtr &)> &cb, const Json::Value &payload, drogon::HttpStatusCode defaultCode = drogon::k200OK)
{
    auto resp = drogon::HttpResponse::newHttpJsonResponse(payload);
    if (payload.isObject() && payload.isMember("ok") && !payload["ok"].asBool())
    {
        std::string err = payload.get("error", "").asString();
        if (err.find("UNAUTHORIZED") != std::string::npos || err.find("CREDENTIALS") != std::string::npos)
            resp->setStatusCode(drogon::k401Unauthorized);
        else if (err.find("DENIED") != std::string::npos || err.find("BANNED") != std::string::npos || err.find("ESCALATION") != std::string::npos)
            resp->setStatusCode(drogon::k403Forbidden);
        else if (err.find("NOT_FOUND") != std::string::npos)
            resp->setStatusCode(drogon::k404NotFound);
        else
            resp->setStatusCode(drogon::k400BadRequest);
    }
    else
    {
        resp->setStatusCode(defaultCode);
    }
    cb(resp);
}

bool requireAuth(
    const drogon::HttpRequestPtr &req,
    const Json::Value &body,
    core::RequestAuthContext &outCtx,
    std::function<void(const drogon::HttpResponsePtr &)> &cb)
{
    outCtx = core::AuthenticateRequest(req, &body);
    if (!outCtx.authorized)
    {
        Json::Value err;
        err["ok"] = false;
        err["error"] = "UNAUTHORIZED";
        err["details"] = outCtx.errorReason;
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(drogon::k401Unauthorized);
        cb(resp);
        return false;
    }
    return true;
}
} // namespace

void CoreApiController::health(const drogon::HttpRequestPtr &, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value out;
    out["ok"] = true;
    out["service"] = "sarpEngine";
    out["version"] = "1.2.0";
    out["architecture"] = "Game-Agnostic Distributed Core (C++20 / Drogon / PostgreSQL 16)";
    out["supported_realms"].append("sa_main");
    out["supported_realms"].append("gtav_main");
    out["supported_realms"].append("gtavi_main");
    sendJson(cb, out);
}

void CoreApiController::roleTemplates(const drogon::HttpRequestPtr &, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value out;
    Json::Value roles(Json::arrayValue);
    for (const auto &r : domain::GetAllRoleTemplates())
    {
        Json::Value item;
        item["role_id"] = r.roleId;
        item["code_name"] = r.codeName;
        item["display_name"] = r.displayName;
        item["citizenship"] = r.citizenship;
        item["start_cash_usd"] = static_cast<Json::Int64>(r.startCashUsd);
        item["start_bank_usd"] = static_cast<Json::Int64>(r.startBankUsd);
        item["start_debt_usd"] = static_cast<Json::Int64>(r.startDebtUsd);
        item["start_wanted_level"] = r.startWantedLevel;
        item["carry_weight_bonus_g"] = static_cast<Json::Int64>(r.carryWeightBonusG);
        item["outfit_code"] = r.outfitCode;
        item["fighting_style_code"] = r.fightingStyleCode;
        item["perk_flags"] = static_cast<Json::UInt64>(r.perkFlags);
        roles.append(item);
    }
    out["ok"] = true;
    out["count"] = static_cast<int>(roles.size());
    out["roles"] = roles;
    sendJson(cb, out);
}

void CoreApiController::authRegister(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    std::string realmId = req->getHeader("x-realm-id");
    if (realmId.empty()) realmId = b.get("realm_id", core::EngineConfig::instance().defaultRealmId).asString();
    std::string ip = b.get("ip_address", req->peerAddr()).asString();

    Json::Value res = services::AuthRbacService::RegisterAccount(
        b.get("username", "").asString(),
        b.get("password", "").asString(),
        b.get("email", "").asString(),
        ip,
        b.get("hwid_hash", "").asString(),
        realmId);
    sendJson(cb, res, drogon::k201Created);
}

void CoreApiController::authLogin(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    std::string realmId = req->getHeader("x-realm-id");
    if (realmId.empty()) realmId = b.get("realm_id", core::EngineConfig::instance().defaultRealmId).asString();
    std::string ip = b.get("ip_address", req->peerAddr()).asString();

    Json::Value res = services::AuthRbacService::LoginAccount(
        b.get("username", "").asString(),
        b.get("password", "").asString(),
        ip,
        b.get("hwid_hash", "").asString(),
        realmId);
    sendJson(cb, res);
}

void CoreApiController::authPassword(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::AuthRbacService::ChangePassword(
        b.get("account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("current_password", "").asString(),
        b.get("new_password", "").asString());
    sendJson(cb, res);
}

void CoreApiController::authDisconnect(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::AuthRbacService::DisconnectSession(
        b.get("session_id", 0).asInt64(),
        b.get("disconnect_reason", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::adminListRoles(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    sendJson(cb, services::AuthRbacService::ListRoles());
}

void CoreApiController::adminCreateRole(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::AuthRbacService::CreateRole(
        b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("name", "").asString(),
        b.get("level", 1).asInt(),
        b.get("chat_color_hex", "FFFFFF").asString());
    sendJson(cb, res, drogon::k201Created);
}

void CoreApiController::adminDeleteRole(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::AuthRbacService::DeleteRole(
        b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("role_id", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::adminSetRolePerm(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::AuthRbacService::SetRolePermission(
        b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("role_id", 0).asInt(),
        b.get("permission_key", "").asString(),
        b.get("is_allowed", true).asBool());
    sendJson(cb, res);
}

void CoreApiController::adminAssignRole(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::AuthRbacService::AssignAdminRole(
        b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("target_account_id", 0).asInt64(),
        b.get("role_id", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::adminPunish(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::AuthRbacService::IssuePunishment(
        b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("target_account_id", 0).asInt64(),
        b.get("target_char_id", 0).asInt64(),
        ctx.realmId,
        b.get("punishment_type", "WARN").asString(),
        b.get("reason", "Administrative punishment").asString(),
        b.get("duration_seconds", 0).asInt64());
    sendJson(cb, res);
}

void CoreApiController::adminUnpunish(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::AuthRbacService::RevokePunishment(
        b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("target_account_id", 0).asInt64(),
        b.get("punishment_type", "BAN_PERM").asString(),
        ctx.realmId);
    sendJson(cb, res);
}

void CoreApiController::adminQueryAudit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t adminAccId = ctx.accountId;
    if (!req->getParameter("admin_account_id").empty())
    {
        adminAccId = std::strtoll(req->getParameter("admin_account_id").c_str(), nullptr, 10);
    }
    int32_t limit = 50;
    if (!req->getParameter("limit").empty())
    {
        limit = std::atoi(req->getParameter("limit").c_str());
    }
    Json::Value res = services::AuthRbacService::QueryAuditLogs(
        adminAccId, ctx.realmId, req->getParameter("action_type"), limit);
    sendJson(cb, res);
}

void CoreApiController::characterCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::CharacterService::CreateCharacter(
        ctx.realmId,
        b.get("account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("rp_name", "").asString(),
        b.get("gender", 1).asInt(),
        b.get("race", 1).asInt(),
        b.get("role_id", 5).asInt());
    sendJson(cb, res, drogon::k201Created);
}

void CoreApiController::characterProfile(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t charId = ctx.charId;
    if (!req->getParameter("char_id").empty())
    {
        charId = std::strtoll(req->getParameter("char_id").c_str(), nullptr, 10);
    }
    sendJson(cb, services::CharacterService::GetCharacterProfile(ctx.realmId, charId));
}

void CoreApiController::characterModifySkill(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::CharacterService::ModifySkill(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("skill", "").asString(),
        b.get("delta", 1).asInt());
    sendJson(cb, res);
}

void CoreApiController::characterTick(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::CharacterService::TickSurvivalAndPlaytime(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("elapsed_seconds", 60).asInt(),
        b.get("last_packet_delta_ms", 500).asInt64(),
        b.get("is_in_metropolitan_area", false).asBool());
    sendJson(cb, res);
}

void CoreApiController::characterDamage(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::CharacterService::ApplyBallisticDamage(
        ctx.realmId,
        b.get("attacker_char_id", 0).asInt64(),
        b.get("victim_char_id", 0).asInt64(),
        b.get("weapon_code", "WEAPON_M4").asString(),
        b.get("caliber_code", "AMMO_556X45_NATO").asString(),
        b.get("bodypart", 3).asInt(),
        b.get("distance_m", 10.0).asDouble(),
        b.get("pos_x", 0.0).asDouble(),
        b.get("pos_y", 0.0).asDouble(),
        b.get("pos_z", 0.0).asDouble());
    sendJson(cb, res);
}

void CoreApiController::characterExplosion(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::CharacterService::ApplyExplosionTrauma(
        ctx.realmId,
        b.get("victim_char_id", 0).asInt64(),
        b.get("charge_mass_g", 400).asInt(),
        b.get("distance_m", 5.0).asDouble());
    sendJson(cb, res);
}

void CoreApiController::characterTreat(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::CharacterService::TreatPatient(
        ctx.realmId,
        b.get("medic_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("patient_char_id", 0).asInt64(),
        b.get("medical_item_code", "MED_BANDAGE").asString());
    sendJson(cb, res);
}

void CoreApiController::characterCk(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::CharacterService::ExecuteCharacterKill(
        ctx.realmId,
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("target_char_id", 0).asInt64(),
        b.get("reason", "Court / Federal CK Order").asString());
    sendJson(cb, res);
}

void CoreApiController::characterWeaponFire(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::CharacterService::FireWeaponShot(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("firearm_instance_id", 0).asInt64(),
        b.get("pos_x", 0.0).asDouble(),
        b.get("pos_y", 0.0).asDouble(),
        b.get("pos_z", 0.0).asDouble(),
        b.get("interior_code", "EXT_WORLD").asString(),
        b.get("dimension_id", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::characterWeaponModify(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::CharacterService::ModifyFirearmAttachment(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("firearm_instance_id", 0).asInt64(),
        b.get("action", "ATTACH_MOD").asString(),
        b.get("mod_item_code", "").asString());
    sendJson(cb, res);
}

void CoreApiController::storageContents(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t storageId = std::strtoll(req->getParameter("storage_id").c_str(), nullptr, 10);
    sendJson(cb, services::StorageService::GetStorageContents(ctx.realmId, storageId));
}

void CoreApiController::storageGive(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::StorageService::GiveItem(
        ctx.realmId,
        b.get("storage_id", 0).asInt64(),
        b.get("code_name", "").asString(),
        b.get("amount", 1).asInt(),
        b.get("ammo_count", 0).asInt(),
        b.get("durability", 100.0).asDouble(),
        b["meta"],
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64());
    sendJson(cb, res);
}

void CoreApiController::storageTransfer(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::StorageService::TransferItem(
        ctx.realmId,
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("src_storage_id", 0).asInt64(),
        b.get("item_instance_id", 0).asInt64(),
        b.get("dst_storage_id", 0).asInt64(),
        b.get("amount", 1).asInt());
    sendJson(cb, res);
}

void CoreApiController::storageDrop(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::StorageService::DropItemToWorld(
        ctx.realmId,
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("src_storage_id", 0).asInt64(),
        b.get("item_instance_id", 0).asInt64(),
        b.get("amount", 1).asInt(),
        b.get("pos_x", 0.0).asDouble(),
        b.get("pos_y", 0.0).asDouble(),
        b.get("pos_z", 0.0).asDouble(),
        b.get("interior_code", "EXT_WORLD").asString(),
        b.get("dimension_id", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::storageCorpse(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::StorageService::SpawnCorpseLootOnDeath(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("pos_x", 0.0).asDouble(),
        b.get("pos_y", 0.0).asDouble(),
        b.get("pos_z", 0.0).asDouble(),
        b.get("interior_code", "EXT_WORLD").asString(),
        b.get("dimension_id", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::storageToggleOutfit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::StorageService::ToggleEquipOutfit(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("outfit_instance_id", 0).asInt64());
    sendJson(cb, res);
}

void CoreApiController::storagePurge(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    sendJson(cb, services::StorageService::PurgeExpiredWorldStorages(ctx.realmId));
}

void CoreApiController::economyHarvest(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::EconomyService::HarvestWorkNode(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("enterprise_id", 1).asInt(),
        b.get("node_index", 1).asInt(),
        b.get("world_hour", 12).asInt(),
        b.get("is_stormy_weather", false).asBool());
    sendJson(cb, res);
}

void CoreApiController::economyDeliver(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::EconomyService::DeliverExtractedResources(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("enterprise_id", 1).asInt(),
        b.get("item_code_name", "RAW_IRON_ORE").asString(),
        b.get("amount", 1).asInt());
    sendJson(cb, res);
}

void CoreApiController::economyCraft(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::EconomyService::ExecuteCraftRecipe(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("recipe_id", 1).asInt(),
        b.get("station_type", "HAND").asString());
    sendJson(cb, res);
}

void CoreApiController::portsQuotes(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int32_t portId = std::atoi(req->getParameter("port_id").c_str());
    sendJson(cb, services::EconomyService::GetPortMarketQuotes(ctx.realmId, portId));
}

void CoreApiController::portsExport(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::EconomyService::ExecutePortExport(
        ctx.realmId,
        b.get("trucker_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("source_enterprise_id", 1).asInt(),
        b.get("port_id", 1).asInt(),
        b.get("item_code_name", "").asString(),
        b.get("amount", 1).asInt());
    sendJson(cb, res);
}

void CoreApiController::portsImport(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::EconomyService::ExecutePortImport(
        ctx.realmId,
        b.get("buyer_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("dest_enterprise_id", 1).asInt(),
        b.get("port_id", 1).asInt(),
        b.get("item_code_name", "").asString(),
        b.get("amount", 1).asInt());
    sendJson(cb, res);
}

void CoreApiController::logisticsCreateContract(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::EconomyService::CreateLogisticsContract(
        ctx.realmId,
        b.get("source_enterprise_id", 1).asInt(),
        b.get("dest_type", "PORT").asString(),
        b.get("dest_id", 1).asInt(),
        b.get("item_code_name", "INT_STEEL_SHEET").asString(),
        b.get("amount", 100).asInt());
    sendJson(cb, res, drogon::k201Created);
}

void CoreApiController::logisticsUpdateStatus(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::EconomyService::UpdateLogisticsContractStatus(
        ctx.realmId,
        b.get("contract_id", 0).asInt64(),
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("status", "IN_TRANSIT").asString());
    sendJson(cb, res);
}

void CoreApiController::enterpriseFound(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::EconomyService::FoundEnterprise(
        ctx.realmId,
        b.get("founder_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("name", "Player Enterprise").asString(),
        b.get("enterprise_type", "FACTORY").asString(),
        b.get("is_registered", true).asBool(),
        b.get("assign_to_org", false).asBool(),
        b.get("property_id", 0).asInt(),
        b.get("pos_x", 0.0).asDouble(),
        b.get("pos_y", 0.0).asDouble(),
        b.get("pos_z", 0.0).asDouble(),
        b.get("interior_code", "EXT_WORLD").asString(),
        b.get("dimension_id", 0).asInt(),
        b.get("marker_code", "MARKER_DOLLAR_ICON").asString(),
        b.get("work_mode", "CARRY_PROP").asString());
    sendJson(cb, res, drogon::k201Created);
}

void CoreApiController::enterpriseEdit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::EconomyService::EditEnterprise(
        ctx.realmId,
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("enterprise_id", 0).asInt(),
        b.get("action", "RENAME").asString(),
        b["params"]);
    sendJson(cb, res);
}

void CoreApiController::enterpriseRaid(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::EconomyService::RaidClandestineEnterprise(
        ctx.realmId,
        b.get("officer_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("enterprise_id", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::bankingDeposit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::DepositCashToAtm(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("cash_item_instance_id", 0).asInt64(),
        b.get("amount_usd", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::bankingWithdraw(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::WithdrawCashFromAtm(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("amount_usd", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::bankingWire(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::WireTransferUsd(
        ctx.realmId,
        b.get("sender_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("target_iban", "").asString(),
        b.get("amount_usd", 0).asInt64());
    sendJson(cb, res);
}

void CoreApiController::bankingLaunder(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::LaunderDirtyCash(
        ctx.realmId,
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("enterprise_id", 0).asInt(),
        b.get("dirty_cash_instance_id", 0).asInt64(),
        b.get("amount_usd", 0).asInt(),
        b.get("tax_rate_percent", 20).asInt());
    sendJson(cb, res);
}

void CoreApiController::organizationsList(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    sendJson(cb, services::WorldService::ListOrganizations(ctx.realmId));
}

void CoreApiController::organizationsSetpoint(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::SetOrganizationPoint(
        ctx.realmId,
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("org_id", 0).asInt(),
        b.get("point_type", "VAULT").asString(),
        b.get("pos_x", 0.0).asDouble(),
        b.get("pos_y", 0.0).asDouble(),
        b.get("pos_z", 0.0).asDouble(),
        b.get("interior_code", "EXT_WORLD").asString(),
        b.get("dimension_id", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::organizationsArmory(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::RequisitionFromArmory(
        ctx.realmId,
        b.get("member_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("org_id", 0).asInt(),
        b.get("vault_item_instance_id", 0).asInt64(),
        b.get("amount", 1).asInt());
    sendJson(cb, res);
}

void CoreApiController::organizationsVaultBreach(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::BreachOrganizationVault(
        ctx.realmId,
        b.get("raider_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("target_org_id", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::justiceWanted(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::ModifyWantedLevel(
        ctx.realmId,
        b.get("officer_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("suspect_char_id", 0).asInt64(),
        b.get("delta", 1).asInt(),
        b.get("is_illegal_arms_charge", false).asBool(),
        b.get("reason", "Criminal offense").asString());
    sendJson(cb, res);
}

void CoreApiController::justiceArrest(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::ArrestCharacter(
        ctx.realmId,
        b.get("officer_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("suspect_char_id", 0).asInt64());
    sendJson(cb, res);
}

void CoreApiController::justiceLabor(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::PerformPenalLabor(
        ctx.realmId,
        b.get("prisoner_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("labor_seconds_reduction", 300).asInt());
    sendJson(cb, res);
}

void CoreApiController::propertiesCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::CreateProperty(
        ctx.realmId,
        b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("name", "Property").asString(),
        b.get("prop_type", "HOUSE").asString(),
        b.get("ownership", "STATE_FOR_SALE").asString(),
        b.get("owner_char_id", 0).asInt64(),
        b.get("owner_org_id", 0).asInt(),
        b.get("interior_preset_code", "INT_HOUSE_SUBURBAN").asString(),
        b.get("purchase_price_usd", 50000).asInt64(),
        b.get("rent_per_day_usd", 250).asInt(),
        b.get("max_weight_g", 250000).asInt64(),
        b.get("max_volume_ml", 250000).asInt64(),
        b.get("lock_level", 2).asInt(),
        b.get("garage_capacity", 2).asInt(),
        b.get("ext_x", 0.0).asDouble(),
        b.get("ext_y", 0.0).asDouble(),
        b.get("ext_z", 0.0).asDouble());
    sendJson(cb, res, drogon::k201Created);
}

void CoreApiController::propertiesBreach(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::BreachPropertyDoor(
        ctx.realmId,
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("property_id", 0).asInt(),
        b.get("method", "LOCKPICK").asString());
    sendJson(cb, res);
}

void CoreApiController::propertiesPaybills(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::PayPropertyUtilityBills(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("property_id", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::vehiclesCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::CreateVehicle(
        ctx.realmId,
        b.get("model_code", "VEH_SULTAN").asString(),
        b.get("plate", "SA-0001").asString(),
        b.get("owner_type", "CHARACTER").asString(),
        b.get("owner_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("fuel_type", "REGULAR").asString(),
        b.get("max_fuel_ml", 60000).asInt(),
        b.get("trunk_max_weight_g", 300000).asInt64(),
        b.get("trunk_max_volume_ml", 300000).asInt64(),
        b.get("pos_x", 0.0).asDouble(),
        b.get("pos_y", 0.0).asDouble(),
        b.get("pos_z", 0.0).asDouble(),
        b.get("pos_a", 0.0).asDouble());
    sendJson(cb, res, drogon::k201Created);
}

void CoreApiController::vehiclesIgnition(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::VerifyKeyOrHotwireIgnition(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("vehicle_id", 0).asInt(),
        b.get("attempt_hotwire", false).asBool());
    sendJson(cb, res);
}

void CoreApiController::vehiclesRefuel(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::RefuelVehicle(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("vehicle_id", 0).asInt(),
        b.get("pumped_fuel_type", "REGULAR").asString(),
        b.get("added_fuel_ml", 20000).asInt());
    sendJson(cb, res);
}

void CoreApiController::vehiclesBreakWindow(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::BreakVehicleWindow(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("vehicle_id", 0).asInt(),
        b.get("wearing_gloves", false).asBool());
    sendJson(cb, res);
}

void CoreApiController::vehiclesChopShop(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::DismantleVehicleAtChopShop(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("vehicle_id", 0).asInt(),
        b.get("chop_shop_enterprise_id", 14).asInt());
    sendJson(cb, res);
}

void CoreApiController::telecomIssueSim(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::IssueSimCard(
        ctx.realmId,
        b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("is_burner", false).asBool());
    sendJson(cb, res, drogon::k201Created);
}

void CoreApiController::telecomWiretap(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::SetPhoneWiretap(
        ctx.realmId,
        b.get("agent_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("phone_number", "").asString(),
        b.get("enable_wiretap", true).asBool());
    sendJson(cb, res);
}

void CoreApiController::telecomDispatch(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::DispatchPhoneMessage(
        ctx.realmId,
        b.get("sender_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("from_phone", "").asString(),
        b.get("to_phone", "").asString(),
        b.get("message", "").asString());
    sendJson(cb, res);
}

void CoreApiController::forensicsInspect(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::InspectNearbyForensics(
        ctx.realmId,
        b.get("investigator_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("pos_x", 0.0).asDouble(),
        b.get("pos_y", 0.0).asDouble(),
        b.get("pos_z", 0.0).asDouble(),
        b.get("radius_m", 15.0).asDouble());
    sendJson(cb, res);
}

} // namespace sarp::controllers

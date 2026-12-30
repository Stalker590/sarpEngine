#include "controllers/api_controllers.hpp"
#include "core/config.hpp"
#include "core/db_pool.hpp"
#include "domain/models.hpp"
#include "domain/role_registry.hpp"
#include "services/auth_rbac_service.hpp"
#include "services/character_service.hpp"
#include "services/economy_service.hpp"
#include "services/storage_service.hpp"
#include "services/world_service.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <vector>

namespace sarp::controllers
{

namespace
{
std::string toCompactJson(const Json::Value &v)
{
    Json::StreamWriterBuilder builder;
    builder["indentation"] = "";
    return Json::writeString(builder, v);
}

Json::Value parseBody(const drogon::HttpRequestPtr &req)
{
    auto ptr = req->getJsonObject();
    if (ptr && ptr->isObject())
    {
        return *ptr;
    }
    return Json::Value(Json::objectValue);
}

void sendJson(
    std::function<void(const drogon::HttpResponsePtr &)> &cb,
    const Json::Value &payload,
    drogon::HttpStatusCode defaultCode = drogon::k200OK)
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

void populateLegacyMetaFields(int32_t itemDefId, const Json::Value &meta, Json::Value &outItem)
{
    int64_t m1 = 0;
    int64_t m2 = 0;
    std::string ms;

    if (meta.isObject())
    {
        if (meta.isMember("meta_int1")) m1 = meta["meta_int1"].asInt64();
        if (meta.isMember("meta_int2")) m2 = meta["meta_int2"].asInt64();
        if (meta.isMember("meta_str")) ms = meta["meta_str"].asString();

        // Cash bundle (item_def_id == 73): meta_int1 = is_dirty, meta_int2 = currency (1=USD,2=EUR,3=CNY)
        if (itemDefId == 73)
        {
            if (!meta.isMember("meta_int1") && meta.isMember("is_dirty"))
            {
                m1 = meta["is_dirty"].asBool() ? 1 : 0;
            }
            if (!meta.isMember("meta_int2"))
            {
                std::string cur = meta.get("currency", "USD").asString();
                if (cur == "EUR") m2 = 2;
                else if (cur == "CNY") m2 = 3;
                else m2 = 1;
            }
        }
        // Clothing outfit (item_def_id == 91): meta_int2 = equipped, outfit_code
        else if (itemDefId == 91)
        {
            if (!meta.isMember("meta_int2") && meta.isMember("equipped"))
            {
                m2 = meta["equipped"].asBool() ? 1 : 0;
            }
            if (ms.empty() && meta.isMember("outfit_code"))
            {
                ms = meta["outfit_code"].asString();
            }
        }
        else
        {
            if (!meta.isMember("meta_int1") && meta.isMember("mod_flags"))
            {
                m1 = meta["mod_flags"].asInt64();
            }
            if (!meta.isMember("meta_int2") && meta.isMember("serial"))
            {
                m2 = meta["serial"].asInt64();
            }
            else if (!meta.isMember("meta_int2") && meta.isMember("vehicle_id"))
            {
                m2 = meta["vehicle_id"].asInt64();
            }
            if (ms.empty())
            {
                if (meta.isMember("ssn")) ms = meta["ssn"].asString();
                else if (meta.isMember("iban")) ms = meta["iban"].asString();
                else if (meta.isMember("phone_number")) ms = meta["phone_number"].asString();
                else if (meta.isMember("vin")) ms = meta["vin"].asString();
            }
        }

        if (meta.isMember("outfit_code"))
        {
            outItem["outfit_code"] = meta["outfit_code"].asString();
        }
    }

    outItem["meta_int1"] = static_cast<Json::Int64>(m1);
    outItem["meta_int2"] = static_cast<Json::Int64>(m2);
    outItem["meta_str"] = ms;
}

Json::Value buildMetaFromRequest(int32_t itemDefId, const Json::Value &b, const Json::Value &existing = Json::Value(Json::objectValue))
{
    Json::Value meta = existing.isObject() ? existing : Json::Value(Json::objectValue);
    if (b.isMember("meta") && b["meta"].isObject())
    {
        for (const auto &k : b["meta"].getMemberNames())
        {
            meta[k] = b["meta"][k];
        }
    }
    if (b.isMember("meta_int1"))
    {
        int64_t m1 = b["meta_int1"].asInt64();
        meta["meta_int1"] = static_cast<Json::Int64>(m1);
        if (itemDefId == 73) meta["is_dirty"] = (m1 != 0);
        else if (itemDefId >= 13 && itemDefId <= 39) meta["mod_flags"] = static_cast<Json::Int64>(m1);
    }
    if (b.isMember("meta_int2"))
    {
        int64_t m2 = b["meta_int2"].asInt64();
        meta["meta_int2"] = static_cast<Json::Int64>(m2);
        if (itemDefId == 73)
        {
            meta["currency"] = (m2 == 2) ? "EUR" : ((m2 == 3) ? "CNY" : "USD");
        }
        else if (itemDefId == 91)
        {
            meta["equipped"] = (m2 != 0);
        }
    }
    if (b.isMember("meta_str"))
    {
        std::string ms = b["meta_str"].asString();
        meta["meta_str"] = ms;
        if (itemDefId == 68 && !ms.empty()) meta["ssn"] = ms;
        else if (itemDefId == 71 && !ms.empty()) meta["iban"] = ms;
        else if (itemDefId == 91 && !ms.empty() && !b.isMember("outfit_code")) meta["outfit_code"] = ms;
    }
    if (b.isMember("outfit_code"))
    {
        meta["outfit_code"] = b["outfit_code"].asString();
    }
    return meta;
}

const std::vector<std::string> &allSkillColumns()
{
    static const std::vector<std::string> cols = {
        "melee_blunt", "melee_bladed", "heavy_tools", "pistol", "pistol_silenced",
        "desert_eagle", "shotgun", "sawnoff_shotgun", "spas12_shotgun", "micro_uzi",
        "tec9_skill", "mp5", "ak47", "m4", "country_rifle",
        "sniper_rifle", "heavy_ordnance", "throwables", "stamina", "muscle",
        "driving_skill", "bike_skill", "cycling_skill", "flying_skill", "lung_capacity",
        "lockpicking", "hotwiring", "safe_cracking", "pickpocketing", "demolitions",
        "stealth", "mechanics", "gunsmithing", "chemistry", "mining_logging",
        "metallurgy", "first_aid", "surgery", "survivalism", "forensics",
        "charisma_barter"};
    return cols;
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
        item["display_name"] = domain::GetLocalizedRoleDisplayName(r.roleId);
        item["display_name_en"] = r.displayName;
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
    out["rows"] = roles;
    sendJson(cb, out);
}

void CoreApiController::itemsDefinitions(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    auto res = conn.execSimple(
        "SELECT id, code_name, display_name, category, base_weight_g, base_volume_ml, "
        "is_stackable, max_stack, weapon_code, caliber_code, ammo_unit_weight_g, "
        "inner_max_weight_g, inner_max_volume_ml, can_layer2, meta "
        "FROM item_definitions ORDER BY id ASC");

    Json::Value items(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value it;
        it["id"] = res.getInt32(i, 0);
        it["code_name"] = res.getString(i, 1);
        it["display_name"] = res.getString(i, 2);
        it["category"] = res.getString(i, 3);
        it["base_weight_g"] = res.getInt32(i, 4);
        it["base_volume_ml"] = res.getInt32(i, 5);
        it["is_stackable"] = res.getBool(i, 6) ? 1 : 0;
        it["max_stack"] = res.getInt32(i, 7);
        it["weapon_code"] = res.getString(i, 8);
        it["caliber_code"] = res.getString(i, 9);
        it["ammo_unit_weight_g"] = res.getInt32(i, 10);
        it["inner_max_weight_g"] = res.getInt32(i, 11);
        it["inner_max_volume_ml"] = res.getInt32(i, 12);
        it["can_layer2"] = res.getBool(i, 13) ? 1 : 0;
        it["meta"] = res.getJsonByName(i, "meta");
        items.append(it);
    }

    Json::Value out;
    out["ok"] = true;
    out["count"] = static_cast<int>(items.size());
    out["items"] = items;
    out["rows"] = items;
    sendJson(cb, out);
}

// =============================================================================
//  1. AUTH, ACCOUNTS, SESSIONS & DYNAMIC RBAC ADMIN
// =============================================================================

void CoreApiController::authLookup(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    std::string username = b.get("username", "").asString();
    std::string ip = b.get("ip_address", "").asString();
    std::string hwid = b.get("hwid_hash", "").asString();

    core::ScopedPgConn conn;
    // Auto-expire elapsed temporary bans/punishments
    (void)conn.execSimple(
        "UPDATE accounts SET is_banned = FALSE, ban_reason = NULL, ban_expires_at = NULL "
        "WHERE is_banned = TRUE AND ban_expires_at IS NOT NULL AND ban_expires_at <= NOW()");
    (void)conn.execSimple(
        "UPDATE admin_punishments SET is_active = FALSE "
        "WHERE is_active = TRUE AND expires_at IS NOT NULL AND expires_at <= NOW()");

    auto res = conn.execParams(
        "SELECT id, username, password_hash, COALESCE(email, '') AS email, admin_level, "
        "COALESCE(admin_role_id, 0) AS admin_role_id, is_banned, COALESCE(ban_reason, '') AS ban_reason, "
        "COALESCE(EXTRACT(EPOCH FROM ban_expires_at)::bigint, 0) AS ban_expires_unix "
        "FROM accounts "
        "WHERE LOWER(username) = LOWER($1) "
        "OR (is_banned = TRUE AND (($2 <> '' AND last_ip = $2) OR ($3 <> '' AND last_hwid IS NOT NULL AND last_hwid = $3))) "
        "ORDER BY (LOWER(username) = LOWER($1)) DESC, is_banned DESC LIMIT 1",
        {username, ip, hwid});

    Json::Value rows(Json::arrayValue);
    int64_t accId = 0;
    if (res.ok() && res.rowCount() > 0)
    {
        Json::Value r;
        accId = res.getInt64(0, 0);
        r["id"] = static_cast<Json::Int64>(accId);
        r["username"] = res.getString(0, 1);
        r["password_hash"] = res.getString(0, 2);
        r["email"] = res.getString(0, 3);
        r["admin_level"] = res.getInt32(0, 4);
        r["admin_role_id"] = res.getInt32(0, 5);
        r["is_banned"] = res.getBool(0, 6) ? 1 : 0;
        r["ban_reason"] = res.getString(0, 7);
        r["ban_expires_unix"] = static_cast<Json::Int64>(res.getInt64(0, 8));
        rows.append(r);
    }

    Json::Value out;
    out["ok"] = true;
    out["account_exists"] = (accId > 0 && rows.size() > 0 &&
                             rows[0]["username"].asString().size() == username.size());
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::authRegister(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    std::string realmId = req->getHeader("x-realm-id");
    if (realmId.empty()) realmId = b.get("realm_id", core::EngineConfig::instance().defaultRealmId).asString();
    std::string ip = b.get("ip_address", req->peerAddr()).asString();
    std::string hwid = b.get("hwid_hash", "").asString();
    std::string username = b.get("username", "").asString();
    std::string email = b.get("email", "").asString();

    // Support pre-hashed bcrypt from trusted open.mp game node
    core::RequestAuthContext authCtx = core::AuthenticateRequest(req, &b);
    if (authCtx.authorized && b.isMember("password_hash") && !b["password_hash"].asString().empty())
    {
        core::ScopedPgConn conn;
        core::PgTransaction tx(conn);
        std::string passHash = b["password_hash"].asString();

        auto insRes = conn.execParams(
            "INSERT INTO accounts (username, password_hash, email, reg_ip, last_ip, last_hwid) "
            "VALUES ($1, $2, $3, $4, $4, $5) RETURNING id",
            {username,
             passHash,
             email.empty() ? std::nullopt : std::optional<std::string>(email),
             ip,
             hwid.empty() ? std::nullopt : std::optional<std::string>(hwid)});

        Json::Value out;
        if (!insRes.ok() || insRes.rowCount() == 0)
        {
            out["ok"] = false;
            out["error"] = "USERNAME_ALREADY_EXISTS";
            sendJson(cb, out);
            return;
        }
        int64_t accountId = insRes.getInt64(0, 0);
        std::string sessionToken = core::GenerateSessionToken();
        auto sessRes = conn.execParams(
            "INSERT INTO account_sessions (account_id, realm_id, session_token, ip_address, hwid_hash) "
            "VALUES ($1, $2, $3, $4, $5) RETURNING id",
            {std::to_string(accountId),
             realmId,
             sessionToken,
             ip,
             hwid.empty() ? std::nullopt : std::optional<std::string>(hwid)});
        int64_t sessionId = (sessRes.ok() && sessRes.rowCount() > 0) ? sessRes.getInt64(0, 0) : 0;

        core::WriteAuditLog(
            conn, realmId, std::nullopt, std::nullopt, accountId, std::nullopt,
            "ACCOUNT_REGISTER", "AUTH_BRIDGE", "ACCOUNT_" + std::to_string(accountId),
            std::nullopt, 1, "Account registered from IP " + ip);
        tx.commit();

        out["ok"] = true;
        out["account_id"] = static_cast<Json::Int64>(accountId);
        out["insert_id"] = static_cast<Json::Int64>(accountId);
        out["session_id"] = static_cast<Json::Int64>(sessionId);
        out["session_token"] = sessionToken;
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    Json::Value res = services::AuthRbacService::RegisterAccount(
        username,
        b.get("password", "").asString(),
        email,
        ip,
        hwid,
        realmId);
    if (res.isMember("account_id"))
    {
        res["insert_id"] = res["account_id"];
    }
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

void CoreApiController::authSession(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    std::string action = b.get("action", "create").asString();
    core::ScopedPgConn conn;
    Json::Value out;
    out["ok"] = true;

    if (action == "bind_char")
    {
        int64_t sessionId = b.get("session_id", 0).asInt64();
        int64_t charId = b.get("char_id", 0).asInt64();
        if (sessionId > 0 && charId > 0)
        {
            (void)conn.execParams(
                "UPDATE account_sessions SET char_id = $1 WHERE id = $2",
                {std::to_string(charId), std::to_string(sessionId)});
        }
        out["session_id"] = static_cast<Json::Int64>(sessionId);
        sendJson(cb, out);
        return;
    }

    if (action == "set_admin_level")
    {
        int64_t accountId = b.get("account_id", 0).asInt64();
        int32_t adminLevel = b.get("admin_level", 0).asInt();
        if (accountId > 0)
        {
            (void)conn.execParams(
                "UPDATE accounts SET admin_level = $1 WHERE id = $2",
                {std::to_string(adminLevel), std::to_string(accountId)});
        }
        sendJson(cb, out);
        return;
    }

    int64_t accountId = b.get("account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64();
    std::string ip = b.get("ip_address", req->peerAddr()).asString();
    std::string hwid = b.get("hwid_hash", "").asString();

    (void)conn.execParams(
        "UPDATE accounts SET last_ip = $1, last_hwid = COALESCE($2, last_hwid), last_login_at = NOW() WHERE id = $3",
        {ip, hwid.empty() ? std::nullopt : std::optional<std::string>(hwid), std::to_string(accountId)});

    std::string token = core::GenerateSessionToken();
    auto sRes = conn.execParams(
        "INSERT INTO account_sessions (account_id, realm_id, session_token, ip_address, hwid_hash) "
        "VALUES ($1, $2, $3, $4, $5) RETURNING id",
        {std::to_string(accountId),
         ctx.realmId,
         token,
         ip,
         hwid.empty() ? std::nullopt : std::optional<std::string>(hwid)});

    int64_t sessionId = (sRes.ok() && sRes.rowCount() > 0) ? sRes.getInt64(0, 0) : 0;
    out["session_id"] = static_cast<Json::Int64>(sessionId);
    out["insert_id"] = static_cast<Json::Int64>(sessionId);
    out["session_token"] = token;
    sendJson(cb, out, drogon::k201Created);
}

void CoreApiController::authPassword(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t accountId = b.get("account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64();
    if (b.isMember("password_hash") && !b["password_hash"].asString().empty())
    {
        core::ScopedPgConn conn;
        auto res = conn.execParams(
            "UPDATE accounts SET password_hash = $1 WHERE id = $2",
            {b["password_hash"].asString(), std::to_string(accountId)});
        Json::Value out;
        out["ok"] = res.ok();
        out["account_id"] = static_cast<Json::Int64>(accountId);
        sendJson(cb, out);
        return;
    }

    Json::Value res = services::AuthRbacService::ChangePassword(
        accountId,
        b.get("current_password", "").asString(),
        b.get("new_password", "").asString());
    sendJson(cb, res);
}

void CoreApiController::authDisconnect(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t sessionId = b.get("session_id", 0).asInt64();
    int32_t reason = b.get("disconnect_reason", 0).asInt();
    int64_t charId = b.get("char_id", 0).asInt64();

    if (charId > 0 && sessionId > 0)
    {
        core::ScopedPgConn conn;
        (void)conn.execParams(
            "UPDATE account_sessions SET char_id = $1 WHERE id = $2",
            {std::to_string(charId), std::to_string(sessionId)});
    }
    Json::Value res = services::AuthRbacService::DisconnectSession(sessionId, reason);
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

    int64_t adminAccId = b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64();
    if (b.isMember("force_id") && b["force_id"].asInt() > 0)
    {
        core::ScopedPgConn conn;
        int32_t forceId = b["force_id"].asInt();
        std::string name = b.get("name", "Role").asString();
        int32_t level = std::clamp(b.get("level", 1).asInt(), 1, 99);
        auto res = conn.execParams(
            "INSERT INTO admin_roles (id, name, level, is_root, is_system, permissions_mask, chat_color_hex, created_by_account_id) "
            "VALUES ($1, $2, $3, FALSE, FALSE, 0, $4, $5) ON CONFLICT (id) DO UPDATE SET name = EXCLUDED.name, level = EXCLUDED.level RETURNING id",
            {std::to_string(forceId),
             name,
             std::to_string(level),
             b.get("chat_color_hex", "FFFFFF").asString(),
             adminAccId > 0 ? std::optional<std::string>(std::to_string(adminAccId)) : std::nullopt});
        (void)conn.execSimple("SELECT setval('admin_roles_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM admin_roles), 1), true)");
        Json::Value out;
        out["ok"] = res.ok();
        out["role_id"] = forceId;
        out["insert_id"] = forceId;
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    Json::Value res = services::AuthRbacService::CreateRole(
        adminAccId,
        b.get("name", "").asString(),
        b.get("level", 1).asInt(),
        b.get("chat_color_hex", "FFFFFF").asString());
    if (res.isMember("role_id")) res["insert_id"] = res["role_id"];
    sendJson(cb, res, drogon::k201Created);
}

void CoreApiController::adminDeleteRole(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int32_t roleId = b.get("role_id", 0).asInt();
    int64_t adminAccId = b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64();
    if (adminAccId <= 0)
    {
        core::ScopedPgConn conn;
        (void)conn.execParams("UPDATE accounts SET admin_role_id = NULL WHERE admin_role_id = $1", {std::to_string(roleId)});
        auto res = conn.execParams("DELETE FROM admin_roles WHERE id = $1 AND is_root = FALSE AND is_system = FALSE", {std::to_string(roleId)});
        Json::Value out;
        out["ok"] = res.ok();
        sendJson(cb, out);
        return;
    }
    Json::Value res = services::AuthRbacService::DeleteRole(adminAccId, roleId);
    sendJson(cb, res);
}

void CoreApiController::adminSetRolePerm(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int32_t roleId = b.get("role_id", 0).asInt();
    std::string permKey = b.get("permission_key", "").asString();
    bool allowed = b.get("is_allowed", true).asBool();
    int64_t adminAccId = b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64();

    if (adminAccId <= 0)
    {
        core::ScopedPgConn conn;
        auto res = conn.execParams(
            "INSERT INTO admin_role_permissions (role_id, permission_key, is_allowed) "
            "VALUES ($1, $2, $3) ON CONFLICT (role_id, permission_key) DO UPDATE SET is_allowed = EXCLUDED.is_allowed",
            {std::to_string(roleId), permKey, allowed ? "TRUE" : "FALSE"});
        Json::Value out;
        out["ok"] = res.ok();
        sendJson(cb, out);
        return;
    }

    Json::Value res = services::AuthRbacService::SetRolePermission(adminAccId, roleId, permKey, allowed);
    sendJson(cb, res);
}

void CoreApiController::adminAssignRole(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t adminAccId = b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64();
    int64_t targetAccId = b.get("target_account_id", 0).asInt64();
    int32_t roleId = b.get("role_id", 0).asInt();

    if (adminAccId <= 0 || b.get("console_override", false).asBool())
    {
        core::ScopedPgConn conn;
        auto res = conn.execParams(
            "UPDATE accounts SET admin_role_id = $1 WHERE id = $2",
            {roleId > 0 ? std::optional<std::string>(std::to_string(roleId)) : std::nullopt,
             std::to_string(targetAccId)});
        Json::Value out;
        out["ok"] = res.ok();
        out["target_account_id"] = static_cast<Json::Int64>(targetAccId);
        out["role_id"] = roleId;
        sendJson(cb, out);
        return;
    }

    Json::Value res = services::AuthRbacService::AssignAdminRole(adminAccId, targetAccId, roleId);
    sendJson(cb, res);
}

void CoreApiController::adminPunish(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t adminAccId = b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64();
    int64_t targetAccId = b.get("target_account_id", 0).asInt64();
    int64_t targetCharId = b.get("target_char_id", 0).asInt64();
    std::string pType = b.get("punishment_type", "WARN").asString();
    std::string reason = b.get("reason", "Administrative punishment").asString();
    int64_t durationSec = b.get("duration_seconds", 0).asInt64();

    // Support lookup by username / ip / hwid for offline bans
    if (targetAccId <= 0)
    {
        core::ScopedPgConn conn;
        std::string matchField = b.get("match_field", "username").asString();
        std::string matchValue = b.get("match_value", b.get("target_username", "").asString()).asString();
        std::string lookupCol = "username";
        if (matchField == "last_ip") lookupCol = "last_ip";
        else if (matchField == "last_hwid") lookupCol = "last_hwid";

        auto findRes = conn.execParams(
            "SELECT id FROM accounts WHERE LOWER(" + lookupCol + ") = LOWER($1)",
            {matchValue});
        int affected = 0;
        for (int i = 0; i < findRes.rowCount(); ++i)
        {
            int64_t aid = findRes.getInt64(i, 0);
            if (pType == "BAN_TEMP" && durationSec > 0)
            {
                (void)conn.execParams(
                    "UPDATE accounts SET is_banned = TRUE, ban_reason = $1, "
                    "ban_expires_at = NOW() + ($2 || ' seconds')::interval WHERE id = $3",
                    {reason, std::to_string(durationSec), std::to_string(aid)});
                (void)conn.execParams(
                    "INSERT INTO admin_punishments (target_account_id, admin_account_id, realm_id, punishment_type, reason, expires_at, is_active) "
                    "VALUES ($1, $2, $3, 'BAN_TEMP', $4, NOW() + ($5 || ' seconds')::interval, TRUE)",
                    {std::to_string(aid),
                     adminAccId > 0 ? std::optional<std::string>(std::to_string(adminAccId)) : std::nullopt,
                     ctx.realmId,
                     reason,
                     std::to_string(durationSec)});
            }
            else if (pType == "BAN_PERM")
            {
                (void)conn.execParams(
                    "UPDATE accounts SET is_banned = TRUE, ban_reason = $1, ban_expires_at = NULL WHERE id = $2",
                    {reason, std::to_string(aid)});
                (void)conn.execParams(
                    "INSERT INTO admin_punishments (target_account_id, admin_account_id, realm_id, punishment_type, reason, expires_at, is_active) "
                    "VALUES ($1, $2, $3, 'BAN_PERM', $4, NULL, TRUE)",
                    {std::to_string(aid),
                     adminAccId > 0 ? std::optional<std::string>(std::to_string(adminAccId)) : std::nullopt,
                     ctx.realmId,
                     reason});
            }
            ++affected;
        }
        Json::Value out;
        out["ok"] = true;
        out["affected_accounts"] = affected;
        sendJson(cb, out);
        return;
    }

    if (adminAccId <= 0)
    {
        core::ScopedPgConn conn;
        if (pType == "BAN_TEMP" && durationSec > 0)
        {
            (void)conn.execParams(
                "UPDATE accounts SET is_banned = TRUE, ban_reason = $1, "
                "ban_expires_at = NOW() + ($2 || ' seconds')::interval WHERE id = $3",
                {reason, std::to_string(durationSec), std::to_string(targetAccId)});
        }
        else if (pType == "BAN_PERM")
        {
            (void)conn.execParams(
                "UPDATE accounts SET is_banned = TRUE, ban_reason = $1, ban_expires_at = NULL WHERE id = $2",
                {reason, std::to_string(targetAccId)});
        }

        core::PgResult ins(nullptr);
        if (durationSec > 0)
        {
            ins = conn.execParams(
                "INSERT INTO admin_punishments (target_account_id, target_char_id, realm_id, punishment_type, reason, expires_at, is_active) "
                "VALUES ($1, $2, $3, $4, $5, NOW() + ($6 || ' seconds')::interval, TRUE) RETURNING id",
                {std::to_string(targetAccId),
                 targetCharId > 0 ? std::optional<std::string>(std::to_string(targetCharId)) : std::nullopt,
                 ctx.realmId,
                 pType,
                 reason,
                 std::to_string(durationSec)});
        }
        else
        {
            ins = conn.execParams(
                "INSERT INTO admin_punishments (target_account_id, target_char_id, realm_id, punishment_type, reason, expires_at, is_active) "
                "VALUES ($1, $2, $3, $4, $5, NULL, TRUE) RETURNING id",
                {std::to_string(targetAccId),
                 targetCharId > 0 ? std::optional<std::string>(std::to_string(targetCharId)) : std::nullopt,
                 ctx.realmId,
                 pType,
                 reason});
        }
        Json::Value out;
        out["ok"] = ins.ok();
        out["punishment_id"] = static_cast<Json::Int64>((ins.ok() && ins.rowCount() > 0) ? ins.getInt64(0, 0) : 0);
        sendJson(cb, out);
        return;
    }

    Json::Value res = services::AuthRbacService::IssuePunishment(
        adminAccId, targetAccId, targetCharId, ctx.realmId, pType, reason, durationSec);
    sendJson(cb, res);
}

void CoreApiController::adminUnpunish(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t adminAccId = b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64();
    int64_t targetAccId = b.get("target_account_id", 0).asInt64();
    std::string targetUsername = b.get("target_username", "").asString();
    std::string pType = b.get("punishment_type", "BAN_PERM").asString();

    core::ScopedPgConn conn;
    if (targetAccId <= 0 && !targetUsername.empty())
    {
        auto uRes = conn.execParams("SELECT id FROM accounts WHERE LOWER(username) = LOWER($1) LIMIT 1", {targetUsername});
        if (uRes.ok() && uRes.rowCount() > 0)
        {
            targetAccId = uRes.getInt64(0, 0);
        }
    }

    if (targetAccId <= 0)
    {
        Json::Value out;
        out["ok"] = false;
        out["error"] = "ACCOUNT_NOT_FOUND";
        sendJson(cb, out);
        return;
    }

    if (pType == "BAN_ANY" || pType == "BAN_PERM" || pType == "BAN_TEMP")
    {
        (void)conn.execParams(
            "UPDATE accounts SET is_banned = FALSE, ban_reason = NULL, ban_expires_at = NULL WHERE id = $1",
            {std::to_string(targetAccId)});
        (void)conn.execParams(
            "UPDATE admin_punishments SET is_active = FALSE, revoked_by_account_id = $1, revoked_at = NOW() "
            "WHERE target_account_id = $2 AND is_active = TRUE AND punishment_type IN ('BAN_TEMP', 'BAN_PERM')",
            {adminAccId > 0 ? std::optional<std::string>(std::to_string(adminAccId)) : std::nullopt,
             std::to_string(targetAccId)});
        Json::Value out;
        out["ok"] = true;
        out["target_account_id"] = static_cast<Json::Int64>(targetAccId);
        sendJson(cb, out);
        return;
    }

    if (adminAccId <= 0)
    {
        (void)conn.execParams(
            "UPDATE admin_punishments SET is_active = FALSE, revoked_at = NOW() "
            "WHERE target_account_id = $1 AND punishment_type = $2 AND is_active = TRUE",
            {std::to_string(targetAccId), pType});
        Json::Value out;
        out["ok"] = true;
        sendJson(cb, out);
        return;
    }

    Json::Value res = services::AuthRbacService::RevokePunishment(adminAccId, targetAccId, pType, ctx.realmId);
    sendJson(cb, res);
}

void CoreApiController::adminAccountState(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t accountId = std::strtoll(req->getParameter("account_id").c_str(), nullptr, 10);
    core::ScopedPgConn conn;
    auto aRes = conn.execParams(
        "SELECT COALESCE(admin_role_id, 0) AS role_id FROM accounts WHERE id = $1 LIMIT 1",
        {std::to_string(accountId)});

    auto pRes = conn.execParams(
        "SELECT punishment_type, COALESCE(EXTRACT(EPOCH FROM expires_at)::bigint, 0) AS expires_unix "
        "FROM admin_punishments "
        "WHERE target_account_id = $1 AND is_active = TRUE AND (expires_at IS NULL OR expires_at > NOW())",
        {std::to_string(accountId)});

    Json::Value punishments(Json::arrayValue);
    for (int i = 0; i < pRes.rowCount(); ++i)
    {
        Json::Value p;
        p["punishment_type"] = pRes.getString(i, 0);
        p["expires_unix"] = static_cast<Json::Int64>(pRes.getInt64(i, 1));
        punishments.append(p);
    }

    Json::Value out;
    out["ok"] = true;
    out["account_id"] = static_cast<Json::Int64>(accountId);
    out["role_id"] = (aRes.ok() && aRes.rowCount() > 0) ? aRes.getInt32(0, 0) : 0;
    out["punishments"] = punishments;
    out["rows"] = punishments;
    sendJson(cb, out);
}

void CoreApiController::adminQueryAudit(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int32_t limit = 50;
    if (!req->getParameter("limit").empty())
    {
        limit = std::clamp(std::atoi(req->getParameter("limit").c_str()), 1, 200);
    }

    core::ScopedPgConn conn;
    std::string actionFilter = req->getParameter("action_type");
    core::PgResult res(nullptr);
    if (!actionFilter.empty())
    {
        res = conn.execParams(
            "SELECT id, COALESCE(admin_account_id, 0) AS admin_id, COALESCE(target_account_id, 0) AS target_id, "
            "action_type, COALESCE(details, '') AS details, TO_CHAR(created_at, 'YYYY-MM-DD HH24:MI:SS') AS created_at "
            "FROM audit_logs WHERE action_type = $1 ORDER BY created_at DESC, id DESC LIMIT $2",
            {actionFilter, std::to_string(limit)});
    }
    else
    {
        res = conn.execParams(
            "SELECT id, COALESCE(admin_account_id, 0) AS admin_id, COALESCE(target_account_id, 0) AS target_id, "
            "action_type, COALESCE(details, '') AS details, TO_CHAR(created_at, 'YYYY-MM-DD HH24:MI:SS') AS created_at "
            "FROM audit_logs ORDER BY created_at DESC, id DESC LIMIT $1",
            {std::to_string(limit)});
    }

    Json::Value rows(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value r;
        r["id"] = static_cast<Json::Int64>(res.getInt64(i, 0));
        r["admin_id"] = static_cast<Json::Int64>(res.getInt64(i, 1));
        r["target_id"] = static_cast<Json::Int64>(res.getInt64(i, 2));
        r["action_type"] = res.getString(i, 3);
        r["details"] = res.getString(i, 4);
        r["created_at"] = res.getString(i, 5);
        rows.append(r);
    }

    Json::Value out;
    out["ok"] = true;
    out["logs"] = rows;
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::adminAuditLog(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    auto writeOne = [&](const Json::Value &entry) {
        int64_t actorChar = entry.get("actor_char_id", 0).asInt64();
        int64_t adminAcc = entry.get("admin_account_id", 0).asInt64();
        int64_t targetAcc = entry.get("target_account_id", 0).asInt64();
        int64_t targetChar = entry.get("target_char_id", 0).asInt64();
        int32_t itemDef = entry.get("item_def_id", 0).asInt();
        int64_t amount = entry.get("amount", 0).asInt64();
        core::WriteAuditLog(
            conn,
            ctx.realmId,
            actorChar > 0 ? std::optional<int64_t>(actorChar) : std::nullopt,
            adminAcc > 0 ? std::optional<int64_t>(adminAcc) : std::nullopt,
            targetAcc > 0 ? std::optional<int64_t>(targetAcc) : std::nullopt,
            targetChar > 0 ? std::optional<int64_t>(targetChar) : std::nullopt,
            entry.get("action_type", "GAME_EVENT").asString(),
            entry.get("source_entity", "SERVER").asString(),
            entry.get("target_entity", "WORLD").asString(),
            itemDef > 0 ? std::optional<int32_t>(itemDef) : std::nullopt,
            amount,
            entry.get("details", "").asString(),
            entry.isMember("meta") ? entry["meta"] : Json::Value(Json::objectValue));
    };

    int count = 0;
    if (b.isMember("entries") && b["entries"].isArray())
    {
        for (const auto &entry : b["entries"])
        {
            writeOne(entry);
            ++count;
        }
    }
    else
    {
        writeOne(b);
        count = 1;
    }

    Json::Value out;
    out["ok"] = true;
    out["logged_count"] = count;
    sendJson(cb, out);
}

void CoreApiController::adminGiveOutfitItem(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t adminAccountId = b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64();
    int64_t actorCharId = b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64();
    int64_t targetCharId = b.get("target_char_id", 0).asInt64();
    std::string outfitCode = b.get("outfit_code", b.get("meta_str", "").asString()).asString();
    int64_t forceItemId = b.get("force_id", b.get("item_instance_id", 0).asInt64()).asInt64();

    Json::Value outfitMeta = buildMetaFromRequest(91, b);
    if (!outfitCode.empty())
    {
        outfitMeta["outfit_code"] = outfitCode;
    }
    outfitMeta["equipped"] = false;
    outfitMeta["meta_int2"] = 0;

    Json::Value res = services::CharacterService::AdminGrantOutfitItem(
        ctx.realmId,
        adminAccountId,
        actorCharId,
        targetCharId,
        outfitCode,
        outfitMeta,
        forceItemId,
        !b.get("skip_audit", false).asBool());
    sendJson(cb, res);
}

// =============================================================================
//  2. CHARACTERS, 25 ROLES, 41 SKILLS, SURVIVAL & ZONAL TRAUMA
// =============================================================================

void CoreApiController::characterCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    // Support game-node explicit character insertion when layer1_storage_id & layer2_storage_id are pre-allocated
    if (b.isMember("layer1_storage_id") && b["layer1_storage_id"].asInt64() > 0 &&
        b.isMember("layer2_storage_id") && b["layer2_storage_id"].asInt64() > 0)
    {
        core::ScopedPgConn conn;
        core::PgTransaction tx(conn);

        int64_t accountId = b.get("account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64();
        std::string rpName = b.get("rp_name", "").asString();
        int32_t gender = std::clamp(b.get("gender", 1).asInt(), 1, 2);
        int32_t race = std::clamp(b.get("race", 1).asInt(), 1, 5);
        int32_t roleId = std::clamp(b.get("role_id", 1).asInt(), 1, 25);
        int32_t level = std::max(1, b.get("level", 1).asInt());
        int32_t expSec = std::max(0, b.get("exp_seconds", 0).asInt());
        std::string citizenship = b.get("citizenship", "CITIZEN").asString();
        std::string ssn = b.get("ssn", "").asString();
        std::string outfitCode = b.get("outfit_code", "OUTFIT_CASUAL_MALE").asString();
        std::string styleCode = b.get("fighting_style_code", "STYLE_NORMAL").asString();
        double hp = b.get("hp", 100.0).asDouble();
        double armour = b.get("armour", 0.0).asDouble();
        double hunger = b.get("hunger", 100.0).asDouble();
        double thirst = b.get("thirst", 100.0).asDouble();
        double stamina = b.get("stamina", 100.0).asDouble();
        double stress = b.get("stress", 0.0).asDouble();
        double addiction = b.get("addiction_level", 0.0).asDouble();
        int32_t wanted = std::clamp(b.get("wanted_level", 0).asInt(), 0, 100);
        bool weapBanned = b.get("weapon_license_banned", false).asBool();
        int64_t l1Id = b["layer1_storage_id"].asInt64();
        int64_t l2Id = b["layer2_storage_id"].asInt64();
        int64_t debtUsd = std::max<int64_t>(0, b.get("bank_debt_usd", 0).asInt64());
        double posX = b.get("pos_x", 1642.45).asDouble();
        double posY = b.get("pos_y", -2241.32).asDouble();
        double posZ = b.get("pos_z", 13.49).asDouble();
        double posA = b.get("pos_a", 180.0).asDouble();
        std::string intCode = b.get("interior_code", "EXT_WORLD").asString();
        int32_t dimId = b.get("dimension_id", 0).asInt();

        auto ins = conn.execParams(
            "INSERT INTO characters ("
            "realm_id, account_id, rp_name, gender, race, role_id, level, exp_seconds, "
            "citizenship, ssn, outfit_code, fighting_style_code, hp, armour, hunger, thirst, "
            "stamina, stress, addiction_level, wanted_level, weapon_license_banned, "
            "layer1_storage_id, layer2_storage_id, bank_debt_usd, pos_x, pos_y, pos_z, pos_a, "
            "interior_code, dimension_id"
            ") VALUES ("
            "$1, $2, $3, $4, $5, $6, $7, $8, "
            "$9, $10, $11, $12, $13, $14, $15, $16, "
            "$17, $18, $19, $20, $21, "
            "$22, $23, $24, $25, $26, $27, $28, $29, $30"
            ") RETURNING id",
            {ctx.realmId,
             std::to_string(accountId),
             rpName,
             std::to_string(gender),
             std::to_string(race),
             std::to_string(roleId),
             std::to_string(level),
             std::to_string(expSec),
             citizenship,
             ssn.empty() ? std::nullopt : std::optional<std::string>(ssn),
             outfitCode,
             styleCode,
             std::to_string(hp),
             std::to_string(armour),
             std::to_string(hunger),
             std::to_string(thirst),
             std::to_string(stamina),
             std::to_string(stress),
             std::to_string(addiction),
             std::to_string(wanted),
             weapBanned ? "TRUE" : "FALSE",
             std::to_string(l1Id),
             std::to_string(l2Id),
             std::to_string(debtUsd),
             std::to_string(posX),
             std::to_string(posY),
             std::to_string(posZ),
             std::to_string(posA),
             intCode,
             std::to_string(dimId)});

        Json::Value out;
        if (!ins.ok() || ins.rowCount() == 0)
        {
            out["ok"] = false;
            out["error"] = "RP_NAME_ALREADY_TAKEN_IN_REALM";
            out["details"] = ins.errorMessage();
            sendJson(cb, out);
            return;
        }
        int64_t charId = ins.getInt64(0, 0);
        (void)conn.execParams(
            "UPDATE storages SET owner_id = $1 WHERE id IN ($2, $3)",
            {std::to_string(charId), std::to_string(l1Id), std::to_string(l2Id)});
        (void)conn.execParams(
            "INSERT INTO character_skills (char_id) VALUES ($1) ON CONFLICT (char_id) DO NOTHING",
            {std::to_string(charId)});
        (void)conn.execParams(
            "INSERT INTO character_injuries (char_id) VALUES ($1) ON CONFLICT (char_id) DO NOTHING",
            {std::to_string(charId)});

        int64_t bankAccountId = 0;
        if (b.isMember("iban") && !b["iban"].asString().empty())
        {
            int64_t startBankUsd = b.get("bank_balance_usd", 0).asInt64();
            auto bIns = conn.execParams(
                "INSERT INTO bank_accounts (realm_id, iban, owner_char_id, balance_usd, is_frozen) "
                "VALUES ($1, $2, $3, $4, FALSE) ON CONFLICT (realm_id, iban) DO UPDATE SET balance_usd = EXCLUDED.balance_usd RETURNING id",
                {ctx.realmId, b["iban"].asString(), std::to_string(charId), std::to_string(startBankUsd)});
            if (bIns.ok() && bIns.rowCount() > 0)
            {
                bankAccountId = bIns.getInt64(0, 0);
            }
        }

        tx.commit();
        out["ok"] = true;
        out["char_id"] = static_cast<Json::Int64>(charId);
        out["insert_id"] = static_cast<Json::Int64>(charId);
        out["bank_account_id"] = static_cast<Json::Int64>(bankAccountId);
        out["layer1_storage_id"] = static_cast<Json::Int64>(l1Id);
        out["layer2_storage_id"] = static_cast<Json::Int64>(l2Id);
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    Json::Value res = services::CharacterService::CreateCharacter(
        ctx.realmId,
        b.get("account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("rp_name", "").asString(),
        b.get("gender", 1).asInt(),
        b.get("race", 1).asInt(),
        b.get("role_id", 5).asInt());
    if (res.isMember("char_id")) res["insert_id"] = res["char_id"];
    sendJson(cb, res, drogon::k201Created);
}

void CoreApiController::characterByAccount(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t accountId = std::strtoll(req->getParameter("account_id").c_str(), nullptr, 10);
    std::string rpNameFilter = req->getParameter("rp_name");

    core::ScopedPgConn conn;
    core::PgResult res(nullptr);
    if (!rpNameFilter.empty())
    {
        res = conn.execParams(
            "SELECT id, rp_name, gender, race, role_id, level, exp_seconds, citizenship, "
            "COALESCE(ssn, '') AS ssn, outfit_code, fighting_style_code, hp, armour, hunger, thirst, "
            "stamina, stress, addiction_level, last_drug_at, wanted_level, active_play_seconds, "
            "jail_seconds_left, jail_type, weapon_license_banned, is_ck_dead, layer1_storage_id, "
            "layer2_storage_id, COALESCE(org_id, 0) AS org_id, COALESCE(org_rank_id, 0) AS org_rank_id, "
            "bank_debt_usd, pos_x, pos_y, pos_z, pos_a, interior_code, dimension_id, "
            "COALESCE(has_claimed_free_tool, FALSE) AS has_claimed_free_tool, "
            "COALESCE(kpz_seconds_left, 0) AS kpz_seconds_left, "
            "COALESCE(kpz_facility_id, 0) AS kpz_facility_id, "
            "COALESCE(court_pending, FALSE) AS court_pending "
            "FROM characters WHERE account_id = $1 AND realm_id = $2 "
            "ORDER BY (LOWER(rp_name) = LOWER($3)) DESC, is_ck_dead ASC, id ASC LIMIT 1",
            {std::to_string(accountId), ctx.realmId, rpNameFilter});
    }
    else
    {
        res = conn.execParams(
            "SELECT id, rp_name, gender, race, role_id, level, exp_seconds, citizenship, "
            "COALESCE(ssn, '') AS ssn, outfit_code, fighting_style_code, hp, armour, hunger, thirst, "
            "stamina, stress, addiction_level, last_drug_at, wanted_level, active_play_seconds, "
            "jail_seconds_left, jail_type, weapon_license_banned, is_ck_dead, layer1_storage_id, "
            "layer2_storage_id, COALESCE(org_id, 0) AS org_id, COALESCE(org_rank_id, 0) AS org_rank_id, "
            "bank_debt_usd, pos_x, pos_y, pos_z, pos_a, interior_code, dimension_id, "
            "COALESCE(has_claimed_free_tool, FALSE) AS has_claimed_free_tool, "
            "COALESCE(kpz_seconds_left, 0) AS kpz_seconds_left, "
            "COALESCE(kpz_facility_id, 0) AS kpz_facility_id, "
            "COALESCE(court_pending, FALSE) AS court_pending "
            "FROM characters WHERE account_id = $1 AND realm_id = $2 "
            "ORDER BY is_ck_dead ASC, id ASC LIMIT 1",
            {std::to_string(accountId), ctx.realmId});
    }

    Json::Value rows(Json::arrayValue);
    Json::Value bankRows(Json::arrayValue);
    if (res.ok() && res.rowCount() > 0)
    {
        Json::Value c;
        int64_t charId = res.getInt64(0, 0);
        c["id"] = static_cast<Json::Int64>(charId);
        c["rp_name"] = res.getString(0, 1);
        c["gender"] = res.getInt32(0, 2);
        c["race"] = res.getInt32(0, 3);
        c["role_id"] = res.getInt32(0, 4);
        c["level"] = res.getInt32(0, 5);
        c["exp_seconds"] = res.getInt32(0, 6);
        c["citizenship"] = res.getString(0, 7);
        c["ssn"] = res.getString(0, 8);
        c["outfit_code"] = res.getString(0, 9);
        c["fighting_style_code"] = res.getString(0, 10);
        c["hp"] = res.getDouble(0, 11);
        c["armour"] = res.getDouble(0, 12);
        c["hunger"] = res.getDouble(0, 13);
        c["thirst"] = res.getDouble(0, 14);
        c["stamina"] = res.getDouble(0, 15);
        c["stress"] = res.getDouble(0, 16);
        c["addiction_level"] = res.getDouble(0, 17);
        c["last_drug_at"] = static_cast<Json::Int64>(res.getInt64(0, 18));
        c["wanted_level"] = res.getInt32(0, 19);
        c["active_play_seconds"] = res.getInt32(0, 20);
        c["jail_seconds_left"] = res.getInt32(0, 21);
        c["jail_type"] = res.getString(0, 22);
        c["weapon_license_banned"] = res.getBool(0, 23) ? 1 : 0;
        c["is_ck_dead"] = res.getBool(0, 24) ? 1 : 0;
        c["layer1_storage_id"] = static_cast<Json::Int64>(res.getInt64(0, 25));
        c["layer2_storage_id"] = static_cast<Json::Int64>(res.getInt64(0, 26));
        c["org_id"] = res.getInt32(0, 27);
        c["org_rank_id"] = res.getInt32(0, 28);
        c["bank_debt_usd"] = static_cast<Json::Int64>(res.getInt64(0, 29));
        c["pos_x"] = res.getDouble(0, 30);
        c["pos_y"] = res.getDouble(0, 31);
        c["pos_z"] = res.getDouble(0, 32);
        c["pos_a"] = res.getDouble(0, 33);
        c["interior_code"] = res.getString(0, 34);
        c["dimension_id"] = res.getInt32(0, 35);
        c["has_claimed_free_tool"] = res.getBool(0, 36) ? 1 : 0;
        c["kpz_seconds_left"] = res.getInt32(0, 37, 0);
        c["kpz_facility_id"] = res.getInt32(0, 38, 0);
        c["court_pending"] = res.getBool(0, 39, false) ? 1 : 0;
        rows.append(c);

        auto bRes = conn.execParams(
            "SELECT id, iban, balance_usd, is_frozen FROM bank_accounts "
            "WHERE owner_char_id = $1 AND realm_id = $2 ORDER BY id ASC LIMIT 1",
            {std::to_string(charId), ctx.realmId});
        if (bRes.ok() && bRes.rowCount() > 0)
        {
            Json::Value bk;
            bk["id"] = bRes.getInt32(0, 0);
            bk["iban"] = bRes.getString(0, 1);
            bk["balance_usd"] = static_cast<Json::Int64>(bRes.getInt64(0, 2));
            bk["is_frozen"] = bRes.getBool(0, 3) ? 1 : 0;
            bankRows.append(bk);
        }
    }

    Json::Value out;
    out["ok"] = true;
    out["rows"] = rows;
    out["bank"] = bankRows;
    sendJson(cb, out);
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

void CoreApiController::characterSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t charId = b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64();
    if (charId <= 0)
    {
        Json::Value err;
        err["ok"] = false;
        err["error"] = "INVALID_CHAR_ID";
        sendJson(cb, err);
        return;
    }

    core::ScopedPgConn conn;
    std::vector<std::string> sets;
    std::vector<std::optional<std::string>> params;
    auto addParam = [&](const std::string &colExpr, std::optional<std::string> val) {
        params.push_back(std::move(val));
        sets.push_back(colExpr + " = $" + std::to_string(params.size()));
    };

    if (b.isMember("level")) addParam("level", std::to_string(std::max(1, b["level"].asInt())));
    if (b.isMember("exp_seconds")) addParam("exp_seconds", std::to_string(std::max(0, b["exp_seconds"].asInt())));
    if (b.isMember("citizenship")) addParam("citizenship", b["citizenship"].asString());
    if (b.isMember("ssn"))
    {
        std::string s = b["ssn"].asString();
        addParam("ssn", s.empty() ? std::nullopt : std::optional<std::string>(s));
    }
    if (b.isMember("outfit_code")) addParam("outfit_code", b["outfit_code"].asString());
    if (b.isMember("fighting_style_code")) addParam("fighting_style_code", b["fighting_style_code"].asString());
    if (b.isMember("hp")) addParam("hp", std::to_string(b["hp"].asDouble()));
    if (b.isMember("armour")) addParam("armour", std::to_string(b["armour"].asDouble()));
    if (b.isMember("hunger")) addParam("hunger", std::to_string(b["hunger"].asDouble()));
    if (b.isMember("thirst")) addParam("thirst", std::to_string(b["thirst"].asDouble()));
    if (b.isMember("stamina")) addParam("stamina", std::to_string(b["stamina"].asDouble()));
    if (b.isMember("stress")) addParam("stress", std::to_string(b["stress"].asDouble()));
    if (b.isMember("addiction_level")) addParam("addiction_level", std::to_string(b["addiction_level"].asDouble()));
    if (b.isMember("last_drug_at")) addParam("last_drug_at", std::to_string(b["last_drug_at"].asInt64()));
    if (b.isMember("wanted_level")) addParam("wanted_level", std::to_string(std::clamp(b["wanted_level"].asInt(), 0, 100)));
    if (b.isMember("active_play_seconds")) addParam("active_play_seconds", std::to_string(std::max(0, b["active_play_seconds"].asInt())));
    if (b.isMember("jail_seconds_left")) addParam("jail_seconds_left", std::to_string(std::max(0, b["jail_seconds_left"].asInt())));
    if (b.isMember("kpz_seconds_left")) addParam("kpz_seconds_left", std::to_string(std::max(0, b["kpz_seconds_left"].asInt())));
    if (b.isMember("kpz_facility_id")) addParam("kpz_facility_id", std::to_string(std::clamp(b["kpz_facility_id"].asInt(), 0, 32)));
    if (b.isMember("court_pending")) addParam("court_pending", b["court_pending"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("jail_type")) addParam("jail_type", b["jail_type"].asString());
    if (b.isMember("weapon_license_banned")) addParam("weapon_license_banned", b["weapon_license_banned"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("is_ck_dead")) addParam("is_ck_dead", b["is_ck_dead"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("has_claimed_free_tool")) addParam("has_claimed_free_tool", b["has_claimed_free_tool"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("org_id"))
    {
        int32_t oid = b["org_id"].asInt();
        addParam("org_id", oid > 0 ? std::optional<std::string>(std::to_string(oid)) : std::nullopt);
    }
    if (b.isMember("org_rank_id"))
    {
        int32_t rid = b["org_rank_id"].asInt();
        addParam("org_rank_id", rid > 0 ? std::optional<std::string>(std::to_string(rid)) : std::nullopt);
    }
    if (b.isMember("bank_debt_usd")) addParam("bank_debt_usd", std::to_string(std::max<int64_t>(0, b["bank_debt_usd"].asInt64())));
    if (b.isMember("pos_x")) addParam("pos_x", std::to_string(b["pos_x"].asDouble()));
    if (b.isMember("pos_y")) addParam("pos_y", std::to_string(b["pos_y"].asDouble()));
    if (b.isMember("pos_z")) addParam("pos_z", std::to_string(b["pos_z"].asDouble()));
    if (b.isMember("pos_a")) addParam("pos_a", std::to_string(b["pos_a"].asDouble()));
    if (b.isMember("interior_code")) addParam("interior_code", b["interior_code"].asString());
    if (b.isMember("dimension_id")) addParam("dimension_id", std::to_string(b["dimension_id"].asInt()));

    bool ok = true;
    if (!sets.empty())
    {
        std::ostringstream oss;
        oss << "UPDATE characters SET ";
        for (size_t i = 0; i < sets.size(); ++i)
        {
            if (i > 0) oss << ", ";
            oss << sets[i];
        }
        params.push_back(std::to_string(charId));
        oss << " WHERE id = $" << params.size();
        params.push_back(ctx.realmId);
        oss << " AND realm_id = $" << params.size();

        auto res = conn.execParams(oss.str(), params);
        ok = res.ok();
    }

    Json::Value out;
    out["ok"] = ok;
    out["char_id"] = static_cast<Json::Int64>(charId);
    sendJson(cb, out);
}

void CoreApiController::characterSkillsGet(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t charId = std::strtoll(req->getParameter("char_id").c_str(), nullptr, 10);
    core::ScopedPgConn conn;
    auto res = conn.execParams("SELECT * FROM character_skills WHERE char_id = $1 LIMIT 1", {std::to_string(charId)});

    Json::Value rows(Json::arrayValue);
    if (res.ok() && res.rowCount() > 0)
    {
        Json::Value s;
        s["char_id"] = static_cast<Json::Int64>(charId);
        for (const auto &col : allSkillColumns())
        {
            s[col] = res.getInt32ByName(0, col, 0);
        }
        rows.append(s);
    }

    Json::Value out;
    out["ok"] = true;
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::characterModifySkill(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t charId = b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64();
    std::string skillCol = b.get("skill", "").asString();

    if (b.isMember("value") && domain::IsValidSkillColumn(skillCol))
    {
        core::ScopedPgConn conn;
        int32_t clamped = std::clamp(b["value"].asInt(), 0, 1000);
        (void)conn.execParams(
            "INSERT INTO character_skills (char_id) VALUES ($1) ON CONFLICT (char_id) DO NOTHING",
            {std::to_string(charId)});
        auto res = conn.execParams(
            "UPDATE character_skills SET " + skillCol + " = $1 WHERE char_id = $2",
            {std::to_string(clamped), std::to_string(charId)});
        Json::Value out;
        out["ok"] = res.ok();
        out["char_id"] = static_cast<Json::Int64>(charId);
        out["skill"] = skillCol;
        out["value"] = clamped;
        sendJson(cb, out);
        return;
    }

    Json::Value res = services::CharacterService::ModifySkill(
        ctx.realmId, charId, skillCol, b.get("delta", 1).asInt());
    sendJson(cb, res);
}

void CoreApiController::characterSkillsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t charId = b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64();
    if (charId <= 0)
    {
        Json::Value err;
        err["ok"] = false;
        err["error"] = "INVALID_CHAR_ID";
        sendJson(cb, err);
        return;
    }

    core::ScopedPgConn conn;
    (void)conn.execParams(
        "INSERT INTO character_skills (char_id) VALUES ($1) ON CONFLICT (char_id) DO NOTHING",
        {std::to_string(charId)});

    const Json::Value &skillsObj = (b.isMember("skills") && b["skills"].isObject()) ? b["skills"] : b;
    std::vector<std::string> sets;
    std::vector<std::optional<std::string>> params;
    for (const auto &col : allSkillColumns())
    {
        if (skillsObj.isMember(col))
        {
            int32_t v = std::clamp(skillsObj[col].asInt(), 0, 1000);
            params.push_back(std::to_string(v));
            sets.push_back(col + " = $" + std::to_string(params.size()));
        }
    }

    bool ok = true;
    if (!sets.empty())
    {
        std::ostringstream oss;
        oss << "UPDATE character_skills SET ";
        for (size_t i = 0; i < sets.size(); ++i)
        {
            if (i > 0) oss << ", ";
            oss << sets[i];
        }
        params.push_back(std::to_string(charId));
        oss << " WHERE char_id = $" << params.size();
        ok = conn.execParams(oss.str(), params).ok();
    }

    Json::Value out;
    out["ok"] = ok;
    out["char_id"] = static_cast<Json::Int64>(charId);
    sendJson(cb, out);
}

void CoreApiController::characterInjuriesGet(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t charId = std::strtoll(req->getParameter("char_id").c_str(), nullptr, 10);
    core::ScopedPgConn conn;
    (void)conn.execParams(
        "INSERT INTO character_injuries (char_id) VALUES ($1) ON CONFLICT (char_id) DO NOTHING",
        {std::to_string(charId)});
    auto res = conn.execParams(
        "SELECT head_hp, torso_hp, left_arm_hp, right_arm_hp, left_leg_hp, right_leg_hp, "
        "bleeding_type, arterial_timer_sec, pain_shock, fracture_flags "
        "FROM character_injuries WHERE char_id = $1 LIMIT 1",
        {std::to_string(charId)});

    Json::Value rows(Json::arrayValue);
    if (res.ok() && res.rowCount() > 0)
    {
        Json::Value r;
        r["head_hp"] = res.getInt32(0, 0);
        r["torso_hp"] = res.getInt32(0, 1);
        r["left_arm_hp"] = res.getInt32(0, 2);
        r["right_arm_hp"] = res.getInt32(0, 3);
        r["left_leg_hp"] = res.getInt32(0, 4);
        r["right_leg_hp"] = res.getInt32(0, 5);
        r["bleeding_type"] = res.getString(0, 6);
        r["arterial_timer_sec"] = res.getInt32(0, 7);
        r["pain_shock"] = res.getBool(0, 8) ? 1 : 0;
        r["fracture_flags"] = res.getInt32(0, 9);
        rows.append(r);
    }

    Json::Value out;
    out["ok"] = true;
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::characterInjuriesSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t charId = b.get("char_id", static_cast<Json::Int64>(ctx.charId)).asInt64();
    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "INSERT INTO character_injuries ("
        "char_id, head_hp, torso_hp, left_arm_hp, right_arm_hp, left_leg_hp, right_leg_hp, "
        "bleeding_type, arterial_timer_sec, pain_shock, fracture_flags"
        ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11) "
        "ON CONFLICT (char_id) DO UPDATE SET "
        "head_hp = EXCLUDED.head_hp, torso_hp = EXCLUDED.torso_hp, "
        "left_arm_hp = EXCLUDED.left_arm_hp, right_arm_hp = EXCLUDED.right_arm_hp, "
        "left_leg_hp = EXCLUDED.left_leg_hp, right_leg_hp = EXCLUDED.right_leg_hp, "
        "bleeding_type = EXCLUDED.bleeding_type, arterial_timer_sec = EXCLUDED.arterial_timer_sec, "
        "pain_shock = EXCLUDED.pain_shock, fracture_flags = EXCLUDED.fracture_flags",
        {std::to_string(charId),
         std::to_string(std::clamp(b.get("head_hp", 100).asInt(), 0, 100)),
         std::to_string(std::clamp(b.get("torso_hp", 100).asInt(), 0, 100)),
         std::to_string(std::clamp(b.get("left_arm_hp", 100).asInt(), 0, 100)),
         std::to_string(std::clamp(b.get("right_arm_hp", 100).asInt(), 0, 100)),
         std::to_string(std::clamp(b.get("left_leg_hp", 100).asInt(), 0, 100)),
         std::to_string(std::clamp(b.get("right_leg_hp", 100).asInt(), 0, 100)),
         b.get("bleeding_type", "NONE").asString(),
         std::to_string(std::max(0, b.get("arterial_timer_sec", 0).asInt())),
         b.get("pain_shock", false).asBool() ? "TRUE" : "FALSE",
         std::to_string(b.get("fracture_flags", 0).asInt())});

    Json::Value out;
    out["ok"] = res.ok();
    out["char_id"] = static_cast<Json::Int64>(charId);
    sendJson(cb, out);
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

    int64_t targetCharId = b.get("target_char_id", b.get("char_id", 0).asInt64()).asInt64();
    int64_t adminAccId = b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64();
    if (adminAccId <= 0)
    {
        core::ScopedPgConn conn;
        (void)conn.execParams(
            "UPDATE characters SET is_ck_dead = TRUE, hp = 0, armour = 0, weapon_license_banned = TRUE "
            "WHERE id = $1 AND realm_id = $2",
            {std::to_string(targetCharId), ctx.realmId});
        (void)conn.execParams(
            "DELETE FROM bank_accounts WHERE owner_char_id = $1 AND realm_id = $2",
            {std::to_string(targetCharId), ctx.realmId});
        Json::Value out;
        out["ok"] = true;
        out["target_char_id"] = static_cast<Json::Int64>(targetCharId);
        sendJson(cb, out);
        return;
    }

    Json::Value res = services::CharacterService::ExecuteCharacterKill(
        ctx.realmId,
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        adminAccId,
        targetCharId,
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

// =============================================================================
//  3. UNIVERSAL POLYMORPHIC STORAGE ENGINE (SELECT ... FOR UPDATE)
// =============================================================================

void CoreApiController::storagesPersistent(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    (void)conn.execParams(
        "DELETE FROM storages WHERE realm_id = $1 AND expires_at IS NOT NULL AND expires_at <= NOW()",
        {ctx.realmId});

    auto maxRes = conn.execSimple(
        "SELECT COALESCE((SELECT MAX(id) FROM storages), 0), "
        "COALESCE((SELECT MAX(id) FROM storage_items), 0)");
    int64_t maxStorageId = (maxRes.ok() && maxRes.rowCount() > 0) ? maxRes.getInt64(0, 0) : 0;
    int64_t maxItemId = (maxRes.ok() && maxRes.rowCount() > 0) ? maxRes.getInt64(0, 1) : 0;

    auto sRes = conn.execParams(
        "SELECT id, storage_type, owner_id, max_weight_g, max_volume_ml, "
        "is_locked, lock_level, COALESCE(pos_x, 0.0) AS px, COALESCE(pos_y, 0.0) AS py, COALESCE(pos_z, 0.0) AS pz, "
        "interior_code, dimension_id "
        "FROM storages WHERE realm_id = $1 AND storage_type IN "
        "('ORG_VAULT', 'ENTERPRISE_WAREHOUSE', 'NESTED_BAG', 'VEHICLE_GLOVEBOX', 'VEHICLE_TRUNK', 'PROPERTY_STASH') "
        "ORDER BY id ASC",
        {ctx.realmId});

    Json::Value storages(Json::arrayValue);
    for (int i = 0; i < sRes.rowCount(); ++i)
    {
        Json::Value st;
        st["id"] = static_cast<Json::Int64>(sRes.getInt64(i, 0));
        st["storage_type"] = sRes.getString(i, 1);
        st["owner_id"] = static_cast<Json::Int64>(sRes.getInt64(i, 2));
        st["max_weight_g"] = static_cast<Json::Int64>(sRes.getInt64(i, 3));
        st["max_volume_ml"] = static_cast<Json::Int64>(sRes.getInt64(i, 4));
        st["is_locked"] = sRes.getBool(i, 5) ? 1 : 0;
        st["lock_level"] = sRes.getInt32(i, 6);
        st["pos_x"] = sRes.getDouble(i, 7);
        st["pos_y"] = sRes.getDouble(i, 8);
        st["pos_z"] = sRes.getDouble(i, 9);
        st["interior_code"] = sRes.getString(i, 10);
        st["dimension_id"] = sRes.getInt32(i, 11);
        storages.append(st);
    }

    auto iRes = conn.execParams(
        "SELECT si.id, si.storage_id, si.item_def_id, si.amount, si.durability, si.ammo_count, "
        "COALESCE(si.nested_storage_id, 0) AS nested_id, si.meta "
        "FROM storage_items si JOIN storages s ON s.id = si.storage_id "
        "WHERE s.realm_id = $1 AND s.storage_type IN "
        "('ORG_VAULT', 'ENTERPRISE_WAREHOUSE', 'NESTED_BAG', 'VEHICLE_GLOVEBOX', 'VEHICLE_TRUNK', 'PROPERTY_STASH') "
        "ORDER BY si.storage_id ASC, si.id ASC",
        {ctx.realmId});

    Json::Value items(Json::arrayValue);
    for (int i = 0; i < iRes.rowCount(); ++i)
    {
        Json::Value it;
        int32_t defId = iRes.getInt32(i, 2);
        Json::Value meta = iRes.getJsonByName(i, "meta");
        it["id"] = static_cast<Json::Int64>(iRes.getInt64(i, 0));
        it["storage_id"] = static_cast<Json::Int64>(iRes.getInt64(i, 1));
        it["item_def_id"] = defId;
        it["amount"] = iRes.getInt32(i, 3);
        it["durability"] = iRes.getDouble(i, 4);
        it["ammo_count"] = iRes.getInt32(i, 5);
        it["nested_storage_id"] = static_cast<Json::Int64>(iRes.getInt64(i, 6));
        it["meta"] = meta;
        populateLegacyMetaFields(defId, meta, it);
        items.append(it);
    }

    Json::Value out;
    out["ok"] = true;
    out["max_storage_id"] = static_cast<Json::Int64>(maxStorageId);
    out["max_item_id"] = static_cast<Json::Int64>(maxItemId);
    out["storages"] = storages;
    out["rows"] = storages;
    out["items"] = items;
    sendJson(cb, out);
}

void CoreApiController::storageContents(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t storageId = std::strtoll(req->getParameter("storage_id").c_str(), nullptr, 10);
    Json::Value res = services::StorageService::GetStorageContents(ctx.realmId, storageId);
    if (res.isMember("items") && res["items"].isArray())
    {
        for (Json::ArrayIndex i = 0; i < res["items"].size(); ++i)
        {
            int32_t defId = res["items"][i].get("item_def_id", 0).asInt();
            res["items"][i]["id"] = res["items"][i]["instance_id"];
            populateLegacyMetaFields(defId, res["items"][i]["meta"], res["items"][i]);
        }
        res["rows"] = res["items"];
    }
    sendJson(cb, res);
}

void CoreApiController::storageCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    std::string storageType = b.get("storage_type", "NESTED_BAG").asString();
    int64_t ownerId = b.get("owner_id", 0).asInt64();
    int64_t maxWeightG = std::max<int64_t>(1, b.get("max_weight_g", 25000).asInt64());
    int64_t maxVolumeMl = std::max<int64_t>(1, b.get("max_volume_ml", 30000).asInt64());
    bool isLocked = b.get("is_locked", false).asBool();
    int32_t lockLevel = std::clamp(b.get("lock_level", 0).asInt(), 0, 5);
    double posX = b.get("pos_x", 0.0).asDouble();
    double posY = b.get("pos_y", 0.0).asDouble();
    double posZ = b.get("pos_z", 0.0).asDouble();
    std::string interiorCode = b.get("interior_code", "EXT_WORLD").asString();
    int32_t dimensionId = b.get("dimension_id", 0).asInt();
    int32_t ttlSec = b.get("ttl_seconds", 0).asInt();

    if (b.isMember("force_id") && b["force_id"].asInt64() > 0)
    {
        int64_t forceId = b["force_id"].asInt64();
        core::PgResult res(nullptr);
        if (ttlSec > 0)
        {
            res = conn.execParams(
                "INSERT INTO storages (id, realm_id, storage_type, owner_id, max_weight_g, max_volume_ml, "
                "is_locked, lock_level, pos_x, pos_y, pos_z, interior_code, dimension_id, expires_at) "
                "VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13, NOW() + ($14 || ' seconds')::interval) "
                "ON CONFLICT (id) DO UPDATE SET max_weight_g = EXCLUDED.max_weight_g, max_volume_ml = EXCLUDED.max_volume_ml RETURNING id",
                {std::to_string(forceId), ctx.realmId, storageType, std::to_string(ownerId),
                 std::to_string(maxWeightG), std::to_string(maxVolumeMl), isLocked ? "TRUE" : "FALSE",
                 std::to_string(lockLevel), std::to_string(posX), std::to_string(posY), std::to_string(posZ),
                 interiorCode, std::to_string(dimensionId), std::to_string(ttlSec)});
        }
        else
        {
            res = conn.execParams(
                "INSERT INTO storages (id, realm_id, storage_type, owner_id, max_weight_g, max_volume_ml, "
                "is_locked, lock_level, pos_x, pos_y, pos_z, interior_code, dimension_id) "
                "VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13) "
                "ON CONFLICT (id) DO UPDATE SET max_weight_g = EXCLUDED.max_weight_g, max_volume_ml = EXCLUDED.max_volume_ml RETURNING id",
                {std::to_string(forceId), ctx.realmId, storageType, std::to_string(ownerId),
                 std::to_string(maxWeightG), std::to_string(maxVolumeMl), isLocked ? "TRUE" : "FALSE",
                 std::to_string(lockLevel), std::to_string(posX), std::to_string(posY), std::to_string(posZ),
                 interiorCode, std::to_string(dimensionId)});
        }
        (void)conn.execSimple("SELECT setval('storages_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM storages), 1), true)");
        Json::Value out;
        out["ok"] = res.ok();
        out["storage_id"] = static_cast<Json::Int64>(forceId);
        out["insert_id"] = static_cast<Json::Int64>(forceId);
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    int64_t newId = services::StorageService::CreateStorageInTx(
        conn, ctx.realmId, storageType, ownerId, maxWeightG, maxVolumeMl,
        isLocked, lockLevel, posX, posY, posZ, interiorCode, dimensionId, ttlSec);

    Json::Value out;
    if (newId <= 0)
    {
        out["ok"] = false;
        out["error"] = "STORAGE_CREATE_FAILED";
        sendJson(cb, out);
        return;
    }
    out["ok"] = true;
    out["storage_id"] = static_cast<Json::Int64>(newId);
    out["insert_id"] = static_cast<Json::Int64>(newId);
    sendJson(cb, out, drogon::k201Created);
}

void CoreApiController::storageUpdate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t storageId = b.get("storage_id", 0).asInt64();
    core::ScopedPgConn conn;

    if (b.get("action", "update").asString() == "delete")
    {
        auto res = conn.execParams("DELETE FROM storages WHERE id = $1 AND realm_id = $2", {std::to_string(storageId), ctx.realmId});
        Json::Value out;
        out["ok"] = res.ok();
        sendJson(cb, out);
        return;
    }

    std::vector<std::string> sets;
    std::vector<std::optional<std::string>> params;
    auto addParam = [&](const std::string &col, std::optional<std::string> val) {
        params.push_back(std::move(val));
        sets.push_back(col + " = $" + std::to_string(params.size()));
    };

    if (b.isMember("owner_id")) addParam("owner_id", std::to_string(b["owner_id"].asInt64()));
    if (b.isMember("max_weight_g")) addParam("max_weight_g", std::to_string(b["max_weight_g"].asInt64()));
    if (b.isMember("max_volume_ml")) addParam("max_volume_ml", std::to_string(b["max_volume_ml"].asInt64()));
    if (b.isMember("is_locked")) addParam("is_locked", b["is_locked"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("lock_level")) addParam("lock_level", std::to_string(std::clamp(b["lock_level"].asInt(), 0, 5)));
    if (b.isMember("pos_x")) addParam("pos_x", std::to_string(b["pos_x"].asDouble()));
    if (b.isMember("pos_y")) addParam("pos_y", std::to_string(b["pos_y"].asDouble()));
    if (b.isMember("pos_z")) addParam("pos_z", std::to_string(b["pos_z"].asDouble()));
    if (b.isMember("interior_code")) addParam("interior_code", b["interior_code"].asString());
    if (b.isMember("dimension_id")) addParam("dimension_id", std::to_string(b["dimension_id"].asInt()));

    bool ok = true;
    if (!sets.empty())
    {
        std::ostringstream oss;
        oss << "UPDATE storages SET ";
        for (size_t i = 0; i < sets.size(); ++i)
        {
            if (i > 0) oss << ", ";
            oss << sets[i];
        }
        params.push_back(std::to_string(storageId));
        oss << " WHERE id = $" << params.size();
        params.push_back(ctx.realmId);
        oss << " AND realm_id = $" << params.size();
        ok = conn.execParams(oss.str(), params).ok();
    }

    Json::Value out;
    out["ok"] = ok;
    out["storage_id"] = static_cast<Json::Int64>(storageId);
    sendJson(cb, out);
}

void CoreApiController::storageGive(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t storageId = b.get("storage_id", 0).asInt64();
    int32_t itemDefId = b.get("item_def_id", 0).asInt();
    std::string codeName = b.get("code_name", "").asString();
    int32_t amount = b.get("amount", 1).asInt();
    int32_t ammoCount = b.get("ammo_count", 0).asInt();
    double durability = b.get("durability", 100.0).asDouble();
    int64_t nestedStorageId = b.get("nested_storage_id", 0).asInt64();

    // Direct row-locked insert/update when Pawn manages exact item instance ID or item_def_id
    if (itemDefId > 0 || b.isMember("force_id"))
    {
        core::ScopedPgConn conn;
        core::PgTransaction tx(conn);

        auto lockSt = conn.execParams(
            "SELECT id FROM storages WHERE id = $1 AND realm_id = $2 FOR UPDATE",
            {std::to_string(storageId), ctx.realmId});
        if (!lockSt.ok() || lockSt.rowCount() == 0)
        {
            Json::Value err;
            err["ok"] = false;
            err["error"] = "STORAGE_NOT_FOUND";
            sendJson(cb, err);
            return;
        }

        Json::Value meta = buildMetaFromRequest(itemDefId, b);
        std::string metaJson = toCompactJson(meta);
        int64_t forceId = b.get("force_id", 0).asInt64();
        core::PgResult ins(nullptr);

        if (forceId > 0)
        {
            ins = conn.execParams(
                "INSERT INTO storage_items (id, storage_id, item_def_id, amount, durability, ammo_count, nested_storage_id, meta) "
                "VALUES ($1, $2, $3, $4, $5, $6, $7, $8::jsonb) "
                "ON CONFLICT (id) DO UPDATE SET storage_id = EXCLUDED.storage_id, amount = EXCLUDED.amount, "
                "durability = EXCLUDED.durability, ammo_count = EXCLUDED.ammo_count, meta = EXCLUDED.meta RETURNING id",
                {std::to_string(forceId),
                 std::to_string(storageId),
                 std::to_string(itemDefId),
                 std::to_string(std::max(1, amount)),
                 std::to_string(std::clamp(durability, 0.0, 100.0)),
                 std::to_string(std::max(0, ammoCount)),
                 nestedStorageId > 0 ? std::optional<std::string>(std::to_string(nestedStorageId)) : std::nullopt,
                 metaJson});
            (void)conn.execSimple("SELECT setval('storage_items_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM storage_items), 1), true)");
        }
        else
        {
            ins = conn.execParams(
                "INSERT INTO storage_items (storage_id, item_def_id, amount, durability, ammo_count, nested_storage_id, meta) "
                "VALUES ($1, $2, $3, $4, $5, $6, $7::jsonb) RETURNING id",
                {std::to_string(storageId),
                 std::to_string(itemDefId),
                 std::to_string(std::max(1, amount)),
                 std::to_string(std::clamp(durability, 0.0, 100.0)),
                 std::to_string(std::max(0, ammoCount)),
                 nestedStorageId > 0 ? std::optional<std::string>(std::to_string(nestedStorageId)) : std::nullopt,
                 metaJson});
        }

        tx.commit();
        int64_t newItemId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt64(0, 0) : 0;
        Json::Value out;
        out["ok"] = (newItemId > 0);
        out["item_instance_id"] = static_cast<Json::Int64>(newItemId);
        out["insert_id"] = static_cast<Json::Int64>(newItemId);
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    Json::Value res = services::StorageService::GiveItem(
        ctx.realmId,
        storageId,
        codeName,
        amount,
        ammoCount,
        durability,
        b["meta"],
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64());
    if (res.isMember("item_instance_id")) res["insert_id"] = res["item_instance_id"];
    sendJson(cb, res);
}

void CoreApiController::storageItemUpdate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t itemId = b.get("item_instance_id", b.get("id", 0).asInt64()).asInt64();
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto qRes = conn.execParams(
        "SELECT item_def_id, amount, durability, ammo_count, meta FROM storage_items WHERE id = $1 FOR UPDATE",
        {std::to_string(itemId)});
    if (!qRes.ok() || qRes.rowCount() == 0)
    {
        Json::Value err;
        err["ok"] = false;
        err["error"] = "ITEM_INSTANCE_NOT_FOUND";
        sendJson(cb, err);
        return;
    }

    int32_t defId = qRes.getInt32(0, 0);
    int32_t curAmt = b.isMember("amount") ? b["amount"].asInt() : qRes.getInt32(0, 1);
    double curDur = b.isMember("durability") ? b["durability"].asDouble() : qRes.getDouble(0, 2);
    int32_t curAmmo = b.isMember("ammo_count") ? b["ammo_count"].asInt() : qRes.getInt32(0, 3);
    Json::Value curMeta = core::ParseJsonOrDefault(qRes.getString(0, 4));
    Json::Value newMeta = buildMetaFromRequest(defId, b, curMeta);

    if (curAmt <= 0)
    {
        (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(itemId)});
    }
    else
    {
        (void)conn.execParams(
            "UPDATE storage_items SET amount = $1, durability = $2, ammo_count = $3, meta = $4::jsonb WHERE id = $5",
            {std::to_string(curAmt),
             std::to_string(std::clamp(curDur, 0.0, 100.0)),
             std::to_string(std::max(0, curAmmo)),
             toCompactJson(newMeta),
             std::to_string(itemId)});
    }

    tx.commit();
    Json::Value out;
    out["ok"] = true;
    out["item_instance_id"] = static_cast<Json::Int64>(itemId);
    sendJson(cb, out);
}

void CoreApiController::storageRemove(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t itemInstanceId = b.get("item_instance_id", b.get("id", 0).asInt64()).asInt64();
    int32_t amount = b.get("amount", 0).asInt();

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto qRes = conn.execParams(
        "SELECT amount FROM storage_items WHERE id = $1 FOR UPDATE",
        {std::to_string(itemInstanceId)});
    Json::Value out;
    if (!qRes.ok() || qRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ITEM_INSTANCE_NOT_FOUND";
        sendJson(cb, out);
        return;
    }
    int32_t curAmt = qRes.getInt32(0, 0);
    if (amount <= 0 || amount >= curAmt)
    {
        (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(itemInstanceId)});
        out["remaining_amount"] = 0;
    }
    else
    {
        (void)conn.execParams(
            "UPDATE storage_items SET amount = amount - $1 WHERE id = $2",
            {std::to_string(amount), std::to_string(itemInstanceId)});
        out["remaining_amount"] = curAmt - amount;
    }
    tx.commit();
    out["ok"] = true;
    out["item_instance_id"] = static_cast<Json::Int64>(itemInstanceId);
    sendJson(cb, out);
}

void CoreApiController::storageTransfer(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    // Support explicit game-node transfer modes (move / merge / split) under PostgreSQL FOR UPDATE locks
    if (b.isMember("mode"))
    {
        std::string mode = b["mode"].asString();
        int64_t srcStorageId = b.get("src_storage_id", 0).asInt64();
        int64_t dstStorageId = b.get("dst_storage_id", 0).asInt64();
        int64_t srcItemId = b.get("item_instance_id", 0).asInt64();

        core::ScopedPgConn conn;
        core::PgTransaction tx(conn);

        // Deterministic ascending ID row lock to eliminate deadlocks
        if (srcStorageId > 0 && dstStorageId > 0)
        {
            (void)conn.execParams(
                "SELECT id FROM storages WHERE id IN ($1, $2) AND realm_id = $3 ORDER BY id ASC FOR UPDATE",
                {std::to_string(srcStorageId), std::to_string(dstStorageId), ctx.realmId});
        }

        Json::Value out;
        out["ok"] = true;

        if (mode == "merge_full")
        {
            int64_t dstItemId = b.get("dst_item_id", 0).asInt64();
            int32_t dstNewAmt = b.get("dst_new_amount", 1).asInt();
            (void)conn.execParams(
                "UPDATE storage_items SET amount = $1 WHERE id = $2",
                {std::to_string(dstNewAmt), std::to_string(dstItemId)});
            (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(srcItemId)});
            out["dst_item_id"] = static_cast<Json::Int64>(dstItemId);
        }
        else if (mode == "merge_partial")
        {
            int64_t dstItemId = b.get("dst_item_id", 0).asInt64();
            int32_t srcNewAmt = b.get("src_new_amount", 1).asInt();
            int32_t dstNewAmt = b.get("dst_new_amount", 1).asInt();
            (void)conn.execParams(
                "UPDATE storage_items SET amount = $1 WHERE id = $2",
                {std::to_string(srcNewAmt), std::to_string(srcItemId)});
            (void)conn.execParams(
                "UPDATE storage_items SET amount = $1 WHERE id = $2",
                {std::to_string(dstNewAmt), std::to_string(dstItemId)});
            out["dst_item_id"] = static_cast<Json::Int64>(dstItemId);
        }
        else if (mode == "move_full")
        {
            if (b.get("unequip_outfit", false).asBool())
            {
                (void)conn.execParams(
                    "UPDATE storage_items SET storage_id = $1, "
                    "meta = COALESCE(meta, '{}'::jsonb) || '{\"equipped\":false,\"meta_int2\":0}'::jsonb "
                    "WHERE id = $2",
                    {std::to_string(dstStorageId), std::to_string(srcItemId)});
            }
            else
            {
                (void)conn.execParams(
                    "UPDATE storage_items SET storage_id = $1 WHERE id = $2",
                    {std::to_string(dstStorageId), std::to_string(srcItemId)});
            }
            out["dst_item_id"] = static_cast<Json::Int64>(srcItemId);
        }
        else if (mode == "split_new")
        {
            int32_t srcNewAmt = b.get("src_new_amount", 1).asInt();
            int32_t splitAmt = b.get("amount", 1).asInt();
            auto srcRow = conn.execParams(
                "SELECT item_def_id, durability, meta FROM storage_items WHERE id = $1 FOR UPDATE",
                {std::to_string(srcItemId)});
            if (!srcRow.ok() || srcRow.rowCount() == 0)
            {
                out["ok"] = false;
                out["error"] = "SRC_ITEM_NOT_FOUND";
                sendJson(cb, out);
                return;
            }
            (void)conn.execParams(
                "UPDATE storage_items SET amount = $1 WHERE id = $2",
                {std::to_string(srcNewAmt), std::to_string(srcItemId)});
            int64_t forceNewId = b.get("force_new_id", 0).asInt64();
            core::PgResult ins(nullptr);
            if (forceNewId > 0)
            {
                ins = conn.execParams(
                    "INSERT INTO storage_items (id, storage_id, item_def_id, amount, durability, ammo_count, meta) "
                    "VALUES ($1, $2, $3, $4, $5, 0, $6::jsonb) RETURNING id",
                    {std::to_string(forceNewId),
                     std::to_string(dstStorageId),
                     std::to_string(srcRow.getInt32(0, 0)),
                     std::to_string(splitAmt),
                     std::to_string(srcRow.getDouble(0, 1)),
                     srcRow.getString(0, 2)});
                (void)conn.execSimple("SELECT setval('storage_items_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM storage_items), 1), true)");
            }
            else
            {
                ins = conn.execParams(
                    "INSERT INTO storage_items (storage_id, item_def_id, amount, durability, ammo_count, meta) "
                    "VALUES ($1, $2, $3, $4, 0, $5::jsonb) RETURNING id",
                    {std::to_string(dstStorageId),
                     std::to_string(srcRow.getInt32(0, 0)),
                     std::to_string(splitAmt),
                     std::to_string(srcRow.getDouble(0, 1)),
                     srcRow.getString(0, 2)});
            }
            int64_t newId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt64(0, 0) : 0;
            out["dst_item_id"] = static_cast<Json::Int64>(newId);
            out["insert_id"] = static_cast<Json::Int64>(newId);
        }

        tx.commit();
        sendJson(cb, out);
        return;
    }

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

// =============================================================================
//  4. ZERO-FAUCET ECONOMY, CRAFTING, PORTS, LOGISTICS & PLAYER ENTERPRISES
// =============================================================================

void CoreApiController::economyEnterprises(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "SELECT id, name, enterprise_type, ownership, COALESCE(owner_char_id, 0) AS owner_char, "
        "COALESCE(owner_org_id, 0) AS owner_org, warehouse_storage_id, reserve_usd, wage_per_kg_usd, "
        "pos_x, pos_y, pos_z, COALESCE(auction_price_usd, 0) AS auction_price, work_mode, "
        "visual_preset_code, require_tool, work_duration_sec, yield_item_def_id, yield_min_g, yield_max_g, "
        "is_registered, COALESCE(property_id, 0) AS property_id, max_work_nodes, "
        "interior_code, dimension_id, marker_code "
        "FROM enterprises WHERE realm_id = $1 ORDER BY id ASC",
        {ctx.realmId});

    Json::Value rows(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value e;
        e["id"] = res.getInt32(i, 0);
        e["name"] = res.getString(i, 1);
        e["enterprise_type"] = res.getString(i, 2);
        e["ownership"] = res.getString(i, 3);
        e["owner_char"] = static_cast<Json::Int64>(res.getInt64(i, 4));
        e["owner_char_id"] = static_cast<Json::Int64>(res.getInt64(i, 4));
        e["owner_org"] = res.getInt32(i, 5);
        e["owner_org_id"] = res.getInt32(i, 5);
        e["warehouse_storage_id"] = static_cast<Json::Int64>(res.getInt64(i, 6));
        e["reserve_usd"] = static_cast<Json::Int64>(res.getInt64(i, 7));
        e["wage_per_kg_usd"] = res.getInt32(i, 8);
        e["pos_x"] = res.getDouble(i, 9);
        e["pos_y"] = res.getDouble(i, 10);
        e["pos_z"] = res.getDouble(i, 11);
        e["auction_price"] = static_cast<Json::Int64>(res.getInt64(i, 12));
        e["work_mode"] = res.getString(i, 13);
        e["visual_preset_code"] = res.getString(i, 14);
        e["require_tool"] = res.getBool(i, 15) ? 1 : 0;
        e["work_duration_sec"] = res.getInt32(i, 16);
        e["yield_item_def_id"] = res.getInt32(i, 17);
        e["yield_min_g"] = res.getInt32(i, 18);
        e["yield_max_g"] = res.getInt32(i, 19);
        e["is_registered"] = res.getBool(i, 20) ? 1 : 0;
        e["property_id"] = res.getInt32(i, 21);
        e["max_work_nodes"] = res.getInt32(i, 22);
        e["interior_code"] = res.getString(i, 23);
        e["dimension_id"] = res.getInt32(i, 24);
        e["marker_code"] = res.getString(i, 25);
        rows.append(e);
    }

    Json::Value out;
    out["ok"] = true;
    out["enterprises"] = rows;
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::economyEnterprisesSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    int32_t entId = b.get("id", b.get("enterprise_id", 0).asInt()).asInt();

    if (b.get("action", "update").asString() == "create" || (entId > 0 && b.get("upsert", false).asBool()))
    {
        int64_t ownerChar = b.get("owner_char_id", 0).asInt64();
        int32_t ownerOrg = b.get("owner_org_id", 0).asInt();
        int64_t auctionPrice = b.get("auction_price_usd", 0).asInt64();
        int32_t propId = b.get("property_id", 0).asInt();

        core::PgResult ins(nullptr);
        if (entId > 0)
        {
            ins = conn.execParams(
                "INSERT INTO enterprises ("
                "id, realm_id, name, enterprise_type, ownership, owner_char_id, owner_org_id, "
                "warehouse_storage_id, reserve_usd, wage_per_kg_usd, pos_x, pos_y, pos_z, "
                "auction_price_usd, work_mode, visual_preset_code, require_tool, work_duration_sec, "
                "yield_item_def_id, yield_min_g, yield_max_g, is_registered, property_id, "
                "max_work_nodes, interior_code, dimension_id, marker_code"
                ") VALUES ("
                "$1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13, "
                "$14, $15, $16, $17, $18, $19, $20, $21, $22, $23, $24, $25, $26, $27"
                ") ON CONFLICT (id) DO UPDATE SET "
                "name = EXCLUDED.name, enterprise_type = EXCLUDED.enterprise_type, "
                "ownership = EXCLUDED.ownership, owner_char_id = EXCLUDED.owner_char_id, "
                "owner_org_id = EXCLUDED.owner_org_id, reserve_usd = EXCLUDED.reserve_usd, "
                "wage_per_kg_usd = EXCLUDED.wage_per_kg_usd, pos_x = EXCLUDED.pos_x, "
                "pos_y = EXCLUDED.pos_y, pos_z = EXCLUDED.pos_z, auction_price_usd = EXCLUDED.auction_price_usd, "
                "work_mode = EXCLUDED.work_mode, visual_preset_code = EXCLUDED.visual_preset_code, "
                "require_tool = EXCLUDED.require_tool, work_duration_sec = EXCLUDED.work_duration_sec, "
                "yield_item_def_id = EXCLUDED.yield_item_def_id, yield_min_g = EXCLUDED.yield_min_g, "
                "yield_max_g = EXCLUDED.yield_max_g, is_registered = EXCLUDED.is_registered, "
                "property_id = EXCLUDED.property_id, max_work_nodes = EXCLUDED.max_work_nodes, "
                "interior_code = EXCLUDED.interior_code, "
                "dimension_id = EXCLUDED.dimension_id, marker_code = EXCLUDED.marker_code RETURNING id",
                {std::to_string(entId),
                 ctx.realmId,
                 b.get("name", "Enterprise").asString(),
                 b.get("enterprise_type", "FACTORY").asString(),
                 b.get("ownership", "UNOWNED").asString(),
                 ownerChar > 0 ? std::optional<std::string>(std::to_string(ownerChar)) : std::nullopt,
                 ownerOrg > 0 ? std::optional<std::string>(std::to_string(ownerOrg)) : std::nullopt,
                 std::to_string(b.get("warehouse_storage_id", 1).asInt64()),
                 std::to_string(b.get("reserve_usd", 0).asInt64()),
                 std::to_string(std::max(0, b.get("wage_per_kg_usd", 5).asInt())),
                 std::to_string(b.get("pos_x", 0.0).asDouble()),
                 std::to_string(b.get("pos_y", 0.0).asDouble()),
                 std::to_string(b.get("pos_z", 0.0).asDouble()),
                 auctionPrice > 0 ? std::optional<std::string>(std::to_string(auctionPrice)) : std::nullopt,
                 b.get("work_mode", "NONE").asString(),
                 b.get("visual_preset_code", "PRESET_ORE_ROCK").asString(),
                 b.get("require_tool", false).asBool() ? "TRUE" : "FALSE",
                 std::to_string(std::clamp(b.get("work_duration_sec", 5).asInt(), 1, 300)),
                 std::to_string(b.get("yield_item_def_id", 0).asInt()),
                 std::to_string(b.get("yield_min_g", 10).asInt()),
                 std::to_string(b.get("yield_max_g", 20).asInt()),
                 b.get("is_registered", true).asBool() ? "TRUE" : "FALSE",
                 propId > 0 ? std::optional<std::string>(std::to_string(propId)) : std::nullopt,
                 std::to_string(std::clamp(b.get("max_work_nodes", 6).asInt(), 1, 32)),
                 b.get("interior_code", "EXT_WORLD").asString(),
                 std::to_string(b.get("dimension_id", 0).asInt()),
                 b.get("marker_code", "MARKER_DOLLAR_ICON").asString()});
            (void)conn.execSimple("SELECT setval('enterprises_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM enterprises), 1), true)");
        }
        else
        {
            ins = conn.execParams(
                "INSERT INTO enterprises ("
                "realm_id, name, enterprise_type, ownership, owner_char_id, owner_org_id, "
                "warehouse_storage_id, reserve_usd, wage_per_kg_usd, pos_x, pos_y, pos_z, "
                "auction_price_usd, work_mode, visual_preset_code, require_tool, work_duration_sec, "
                "yield_item_def_id, yield_min_g, yield_max_g, is_registered, property_id, "
                "max_work_nodes, interior_code, dimension_id, marker_code"
                ") VALUES ("
                "$1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, "
                "$13, $14, $15, $16, $17, $18, $19, $20, $21, $22, $23, $24, $25, $26"
                ") RETURNING id",
                {ctx.realmId,
                 b.get("name", "Enterprise").asString(),
                 b.get("enterprise_type", "FACTORY").asString(),
                 b.get("ownership", "UNOWNED").asString(),
                 ownerChar > 0 ? std::optional<std::string>(std::to_string(ownerChar)) : std::nullopt,
                 ownerOrg > 0 ? std::optional<std::string>(std::to_string(ownerOrg)) : std::nullopt,
                 std::to_string(b.get("warehouse_storage_id", 1).asInt64()),
                 std::to_string(b.get("reserve_usd", 0).asInt64()),
                 std::to_string(std::max(0, b.get("wage_per_kg_usd", 5).asInt())),
                 std::to_string(b.get("pos_x", 0.0).asDouble()),
                 std::to_string(b.get("pos_y", 0.0).asDouble()),
                 std::to_string(b.get("pos_z", 0.0).asDouble()),
                 auctionPrice > 0 ? std::optional<std::string>(std::to_string(auctionPrice)) : std::nullopt,
                 b.get("work_mode", "NONE").asString(),
                 b.get("visual_preset_code", "PRESET_ORE_ROCK").asString(),
                 b.get("require_tool", false).asBool() ? "TRUE" : "FALSE",
                 std::to_string(std::clamp(b.get("work_duration_sec", 5).asInt(), 1, 300)),
                 std::to_string(b.get("yield_item_def_id", 0).asInt()),
                 std::to_string(b.get("yield_min_g", 10).asInt()),
                 std::to_string(b.get("yield_max_g", 20).asInt()),
                 b.get("is_registered", true).asBool() ? "TRUE" : "FALSE",
                 propId > 0 ? std::optional<std::string>(std::to_string(propId)) : std::nullopt,
                 std::to_string(std::clamp(b.get("max_work_nodes", 6).asInt(), 1, 32)),
                 b.get("interior_code", "EXT_WORLD").asString(),
                 std::to_string(b.get("dimension_id", 0).asInt()),
                 b.get("marker_code", "MARKER_DOLLAR_ICON").asString()});
        }
        int32_t newId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt32(0, 0) : entId;
        Json::Value out;
        out["ok"] = ins.ok();
        out["enterprise_id"] = newId;
        out["insert_id"] = newId;
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    if (b.isMember("reserve_delta"))
    {
        int64_t delta = b["reserve_delta"].asInt64();
        if (delta >= 0)
        {
            (void)conn.execParams(
                "UPDATE enterprises SET reserve_usd = reserve_usd + $1 WHERE id = $2 AND realm_id = $3",
                {std::to_string(delta), std::to_string(entId), ctx.realmId});
        }
        else
        {
            int64_t absAmt = -delta;
            (void)conn.execParams(
                "UPDATE enterprises SET reserve_usd = reserve_usd - $1 WHERE id = $2 AND realm_id = $3 AND reserve_usd >= $1",
                {std::to_string(absAmt), std::to_string(entId), ctx.realmId});
        }
    }

    std::vector<std::string> sets;
    std::vector<std::optional<std::string>> params;
    auto addParam = [&](const std::string &col, std::optional<std::string> val) {
        params.push_back(std::move(val));
        sets.push_back(col + " = $" + std::to_string(params.size()));
    };

    if (b.isMember("name")) addParam("name", b["name"].asString());
    if (b.isMember("enterprise_type")) addParam("enterprise_type", b["enterprise_type"].asString());
    if (b.isMember("ownership")) addParam("ownership", b["ownership"].asString());
    if (b.isMember("owner_char_id"))
    {
        int64_t oc = b["owner_char_id"].asInt64();
        addParam("owner_char_id", oc > 0 ? std::optional<std::string>(std::to_string(oc)) : std::nullopt);
    }
    if (b.isMember("owner_org_id"))
    {
        int32_t oo = b["owner_org_id"].asInt();
        addParam("owner_org_id", oo > 0 ? std::optional<std::string>(std::to_string(oo)) : std::nullopt);
    }
    if (b.isMember("reserve_usd")) addParam("reserve_usd", std::to_string(b["reserve_usd"].asInt64()));
    if (b.isMember("wage_per_kg_usd")) addParam("wage_per_kg_usd", std::to_string(std::max(0, b["wage_per_kg_usd"].asInt())));
    if (b.isMember("auction_price_usd"))
    {
        int64_t ap = b["auction_price_usd"].asInt64();
        addParam("auction_price_usd", ap > 0 ? std::optional<std::string>(std::to_string(ap)) : std::nullopt);
    }
    if (b.isMember("pos_x")) addParam("pos_x", std::to_string(b["pos_x"].asDouble()));
    if (b.isMember("pos_y")) addParam("pos_y", std::to_string(b["pos_y"].asDouble()));
    if (b.isMember("pos_z")) addParam("pos_z", std::to_string(b["pos_z"].asDouble()));
    if (b.isMember("work_mode")) addParam("work_mode", b["work_mode"].asString());
    if (b.isMember("visual_preset_code")) addParam("visual_preset_code", b["visual_preset_code"].asString());
    if (b.isMember("require_tool")) addParam("require_tool", b["require_tool"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("work_duration_sec")) addParam("work_duration_sec", std::to_string(std::clamp(b["work_duration_sec"].asInt(), 1, 300)));
    if (b.isMember("yield_item_def_id")) addParam("yield_item_def_id", std::to_string(b["yield_item_def_id"].asInt()));
    if (b.isMember("yield_min_g")) addParam("yield_min_g", std::to_string(std::max(1, b["yield_min_g"].asInt())));
    if (b.isMember("yield_max_g")) addParam("yield_max_g", std::to_string(std::max(1, b["yield_max_g"].asInt())));
    if (b.isMember("is_registered")) addParam("is_registered", b["is_registered"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("property_id"))
    {
        int32_t pid = b["property_id"].asInt();
        addParam("property_id", pid > 0 ? std::optional<std::string>(std::to_string(pid)) : std::nullopt);
    }
    if (b.isMember("max_work_nodes")) addParam("max_work_nodes", std::to_string(std::clamp(b["max_work_nodes"].asInt(), 1, 32)));
    if (b.isMember("interior_code")) addParam("interior_code", b["interior_code"].asString());
    if (b.isMember("dimension_id")) addParam("dimension_id", std::to_string(b["dimension_id"].asInt()));
    if (b.isMember("marker_code")) addParam("marker_code", b["marker_code"].asString());

    bool ok = true;
    if (!sets.empty())
    {
        std::ostringstream oss;
        oss << "UPDATE enterprises SET ";
        for (size_t i = 0; i < sets.size(); ++i)
        {
            if (i > 0) oss << ", ";
            oss << sets[i];
        }
        params.push_back(std::to_string(entId));
        oss << " WHERE id = $" << params.size();
        params.push_back(ctx.realmId);
        oss << " AND realm_id = $" << params.size();
        ok = conn.execParams(oss.str(), params).ok();
    }

    Json::Value out;
    out["ok"] = ok;
    out["enterprise_id"] = entId;
    sendJson(cb, out);
}

void CoreApiController::economyEnterprisesDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int32_t entId = b.get("enterprise_id", b.get("id", 0).asInt()).asInt();
    int64_t whStorageId = b.get("warehouse_storage_id", 0).asInt64();
    core::ScopedPgConn conn;
    (void)conn.execParams("DELETE FROM enterprises WHERE id = $1 AND realm_id = $2", {std::to_string(entId), ctx.realmId});
    if (whStorageId > 0)
    {
        (void)conn.execParams("DELETE FROM storages WHERE id = $1 AND realm_id = $2", {std::to_string(whStorageId), ctx.realmId});
    }
    Json::Value out;
    out["ok"] = true;
    sendJson(cb, out);
}

void CoreApiController::economyWorkpoints(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "SELECT wp.id, wp.enterprise_id, wp.node_index, wp.pos_x, wp.pos_y, wp.pos_z, "
        "wp.interior_code, wp.dimension_id, wp.cooldown_sec, wp.prop_code, wp.output_item_id "
        "FROM enterprise_work_points wp JOIN enterprises e ON e.id = wp.enterprise_id "
        "WHERE e.realm_id = $1 ORDER BY wp.enterprise_id ASC, wp.node_index ASC",
        {ctx.realmId});

    Json::Value rows(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value w;
        w["id"] = res.getInt32(i, 0);
        w["enterprise_id"] = res.getInt32(i, 1);
        w["node_index"] = res.getInt32(i, 2);
        w["pos_x"] = res.getDouble(i, 3);
        w["pos_y"] = res.getDouble(i, 4);
        w["pos_z"] = res.getDouble(i, 5);
        w["interior_code"] = res.getString(i, 6);
        w["dimension_id"] = res.getInt32(i, 7);
        w["cooldown_sec"] = res.getInt32(i, 8);
        w["prop_code"] = res.getString(i, 9);
        w["output_item_id"] = res.getInt32(i, 10);
        rows.append(w);
    }

    Json::Value out;
    out["ok"] = true;
    out["workpoints"] = rows;
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::economyWorkpointsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    std::string action = b.get("action", "update").asString();
    int32_t wpId = b.get("id", 0).asInt();

    if (action == "create")
    {
        core::PgResult ins(nullptr);
        if (wpId > 0)
        {
            ins = conn.execParams(
                "INSERT INTO enterprise_work_points ("
                "id, realm_id, enterprise_id, node_index, pos_x, pos_y, pos_z, "
                "interior_code, dimension_id, cooldown_sec, prop_code, output_item_id"
                ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12) "
                "ON CONFLICT (id) DO UPDATE SET pos_x = EXCLUDED.pos_x, pos_y = EXCLUDED.pos_y, pos_z = EXCLUDED.pos_z RETURNING id",
                {std::to_string(wpId),
                 ctx.realmId,
                 std::to_string(b.get("enterprise_id", 1).asInt()),
                 std::to_string(b.get("node_index", 1).asInt()),
                 std::to_string(b.get("pos_x", 0.0).asDouble()),
                 std::to_string(b.get("pos_y", 0.0).asDouble()),
                 std::to_string(b.get("pos_z", 0.0).asDouble()),
                 b.get("interior_code", "EXT_WORLD").asString(),
                 std::to_string(b.get("dimension_id", 0).asInt()),
                 std::to_string(std::clamp(b.get("cooldown_sec", 15).asInt(), 1, 3600)),
                 b.get("prop_code", "PROP_DEFAULT_NODE").asString(),
                 std::to_string(b.get("output_item_id", 0).asInt())});
            (void)conn.execSimple("SELECT setval('enterprise_work_points_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM enterprise_work_points), 1), true)");
        }
        else
        {
            ins = conn.execParams(
                "INSERT INTO enterprise_work_points ("
                "realm_id, enterprise_id, node_index, pos_x, pos_y, pos_z, "
                "interior_code, dimension_id, cooldown_sec, prop_code, output_item_id"
                ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11) RETURNING id",
                {ctx.realmId,
                 std::to_string(b.get("enterprise_id", 1).asInt()),
                 std::to_string(b.get("node_index", 1).asInt()),
                 std::to_string(b.get("pos_x", 0.0).asDouble()),
                 std::to_string(b.get("pos_y", 0.0).asDouble()),
                 std::to_string(b.get("pos_z", 0.0).asDouble()),
                 b.get("interior_code", "EXT_WORLD").asString(),
                 std::to_string(b.get("dimension_id", 0).asInt()),
                 std::to_string(std::clamp(b.get("cooldown_sec", 15).asInt(), 1, 3600)),
                 b.get("prop_code", "PROP_DEFAULT_NODE").asString(),
                 std::to_string(b.get("output_item_id", 0).asInt())});
        }
        int32_t newId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt32(0, 0) : wpId;
        Json::Value out;
        out["ok"] = ins.ok();
        out["id"] = newId;
        out["insert_id"] = newId;
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    if (action == "set_enterprise_cooldown")
    {
        int32_t entId = b.get("enterprise_id", 0).asInt();
        int32_t cd = std::clamp(b.get("cooldown_sec", 15).asInt(), 1, 3600);
        auto res = conn.execParams(
            "UPDATE enterprise_work_points SET cooldown_sec = $1 WHERE enterprise_id = $2 AND realm_id = $3",
            {std::to_string(cd), std::to_string(entId), ctx.realmId});
        Json::Value out;
        out["ok"] = res.ok();
        sendJson(cb, out);
        return;
    }

    std::vector<std::string> sets;
    std::vector<std::optional<std::string>> params;
    auto addParam = [&](const std::string &col, std::optional<std::string> val) {
        params.push_back(std::move(val));
        sets.push_back(col + " = $" + std::to_string(params.size()));
    };

    if (b.isMember("pos_x")) addParam("pos_x", std::to_string(b["pos_x"].asDouble()));
    if (b.isMember("pos_y")) addParam("pos_y", std::to_string(b["pos_y"].asDouble()));
    if (b.isMember("pos_z")) addParam("pos_z", std::to_string(b["pos_z"].asDouble()));
    if (b.isMember("interior_code")) addParam("interior_code", b["interior_code"].asString());
    if (b.isMember("dimension_id")) addParam("dimension_id", std::to_string(b["dimension_id"].asInt()));
    if (b.isMember("cooldown_sec")) addParam("cooldown_sec", std::to_string(std::clamp(b["cooldown_sec"].asInt(), 1, 3600)));
    if (b.isMember("prop_code")) addParam("prop_code", b["prop_code"].asString());
    if (b.isMember("output_item_id")) addParam("output_item_id", std::to_string(b["output_item_id"].asInt()));

    bool ok = true;
    if (!sets.empty())
    {
        std::ostringstream oss;
        oss << "UPDATE enterprise_work_points SET ";
        for (size_t i = 0; i < sets.size(); ++i)
        {
            if (i > 0) oss << ", ";
            oss << sets[i];
        }
        params.push_back(std::to_string(wpId));
        oss << " WHERE id = $" << params.size();
        ok = conn.execParams(oss.str(), params).ok();
    }

    Json::Value out;
    out["ok"] = ok;
    sendJson(cb, out);
}

void CoreApiController::economyWorkpointsDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    if (b.isMember("id") && b["id"].asInt() > 0)
    {
        (void)conn.execParams("DELETE FROM enterprise_work_points WHERE id = $1", {std::to_string(b["id"].asInt())});
    }
    else if (b.isMember("enterprise_id") && b["enterprise_id"].asInt() > 0)
    {
        (void)conn.execParams(
            "DELETE FROM enterprise_work_points WHERE enterprise_id = $1 AND realm_id = $2",
            {std::to_string(b["enterprise_id"].asInt()), ctx.realmId});
    }
    Json::Value out;
    out["ok"] = true;
    sendJson(cb, out);
}

void CoreApiController::economyRecipes(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    auto rRes = conn.execSimple(
        "SELECT id, output_item_id, output_amount, station_type, COALESCE(required_skill, '') AS required_skill, "
        "min_skill_level, craft_time_sec FROM craft_recipes ORDER BY id ASC");

    auto iRes = conn.execSimple(
        "SELECT recipe_id, input_item_id, input_amount FROM craft_recipe_inputs ORDER BY recipe_id ASC, input_item_id ASC");

    Json::Value recipes(Json::arrayValue);
    for (int i = 0; i < rRes.rowCount(); ++i)
    {
        Json::Value r;
        r["id"] = rRes.getInt32(i, 0);
        r["output_item_id"] = rRes.getInt32(i, 1);
        r["output_amount"] = rRes.getInt32(i, 2);
        r["station_type"] = rRes.getString(i, 3);
        r["required_skill"] = rRes.getString(i, 4);
        r["min_skill_level"] = rRes.getInt32(i, 5);
        r["craft_time_sec"] = rRes.getInt32(i, 6);
        recipes.append(r);
    }

    Json::Value inputs(Json::arrayValue);
    for (int i = 0; i < iRes.rowCount(); ++i)
    {
        Json::Value inp;
        inp["recipe_id"] = iRes.getInt32(i, 0);
        inp["input_item_id"] = iRes.getInt32(i, 1);
        inp["input_amount"] = iRes.getInt32(i, 2);
        inputs.append(inp);
    }

    Json::Value out;
    out["ok"] = true;
    out["recipes"] = recipes;
    out["rows"] = recipes;
    out["inputs"] = inputs;
    sendJson(cb, out);
}

void CoreApiController::economyOrders(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "SELECT m.id, m.enterprise_id, m.order_type, m.item_def_id, m.price_per_unit_usd, "
        "m.target_amount, m.fulfilled_amount "
        "FROM enterprise_market_orders m JOIN enterprises e ON e.id = m.enterprise_id "
        "WHERE e.realm_id = $1 ORDER BY m.id ASC",
        {ctx.realmId});

    Json::Value rows(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value o;
        o["id"] = res.getInt32(i, 0);
        o["enterprise_id"] = res.getInt32(i, 1);
        o["order_type"] = res.getString(i, 2);
        o["item_def_id"] = res.getInt32(i, 3);
        o["price_per_unit_usd"] = res.getInt32(i, 4);
        o["target_amount"] = res.getInt32(i, 5);
        o["fulfilled_amount"] = res.getInt32(i, 6);
        rows.append(o);
    }

    Json::Value out;
    out["ok"] = true;
    out["orders"] = rows;
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::economyOrdersSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    std::string action = b.get("action", "update").asString();
    int32_t orderId = b.get("id", 0).asInt();

    if (action == "create")
    {
        core::PgResult ins(nullptr);
        if (orderId > 0)
        {
            ins = conn.execParams(
                "INSERT INTO enterprise_market_orders ("
                "id, enterprise_id, order_type, item_def_id, price_per_unit_usd, target_amount, fulfilled_amount"
                ") VALUES ($1, $2, $3, $4, $5, $6, $7) "
                "ON CONFLICT (id) DO UPDATE SET price_per_unit_usd = EXCLUDED.price_per_unit_usd, "
                "target_amount = EXCLUDED.target_amount, fulfilled_amount = EXCLUDED.fulfilled_amount RETURNING id",
                {std::to_string(orderId),
                 std::to_string(b.get("enterprise_id", 1).asInt()),
                 b.get("order_type", "BUY_RAW").asString(),
                 std::to_string(b.get("item_def_id", 1).asInt()),
                 std::to_string(std::max(1, b.get("price_per_unit_usd", 1).asInt())),
                 std::to_string(std::max(1, b.get("target_amount", 1).asInt())),
                 std::to_string(std::max(0, b.get("fulfilled_amount", 0).asInt()))});
            (void)conn.execSimple("SELECT setval('enterprise_market_orders_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM enterprise_market_orders), 1), true)");
        }
        else
        {
            ins = conn.execParams(
                "INSERT INTO enterprise_market_orders ("
                "enterprise_id, order_type, item_def_id, price_per_unit_usd, target_amount, fulfilled_amount"
                ") VALUES ($1, $2, $3, $4, $5, $6) RETURNING id",
                {std::to_string(b.get("enterprise_id", 1).asInt()),
                 b.get("order_type", "BUY_RAW").asString(),
                 std::to_string(b.get("item_def_id", 1).asInt()),
                 std::to_string(std::max(1, b.get("price_per_unit_usd", 1).asInt())),
                 std::to_string(std::max(1, b.get("target_amount", 1).asInt())),
                 std::to_string(std::max(0, b.get("fulfilled_amount", 0).asInt()))});
        }
        int32_t newId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt32(0, 0) : orderId;
        Json::Value out;
        out["ok"] = ins.ok();
        out["id"] = newId;
        out["insert_id"] = newId;
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    if (b.isMember("fulfilled_delta"))
    {
        (void)conn.execParams(
            "UPDATE enterprise_market_orders SET fulfilled_amount = fulfilled_amount + $1 WHERE id = $2",
            {std::to_string(b["fulfilled_delta"].asInt()), std::to_string(orderId)});
    }
    else
    {
        (void)conn.execParams(
            "UPDATE enterprise_market_orders SET price_per_unit_usd = $1, target_amount = $2, fulfilled_amount = $3 WHERE id = $4",
            {std::to_string(std::max(1, b.get("price_per_unit_usd", 1).asInt())),
             std::to_string(std::max(1, b.get("target_amount", 1).asInt())),
             std::to_string(std::max(0, b.get("fulfilled_amount", 0).asInt())),
             std::to_string(orderId)});
    }

    if (b.isMember("gov_tax_usd") && b["gov_tax_usd"].asInt64() > 0)
    {
        (void)conn.execParams(
            "UPDATE organizations SET bank_balance_usd = bank_balance_usd + $1 WHERE id = 1 AND realm_id = $2",
            {std::to_string(b["gov_tax_usd"].asInt64()), ctx.realmId});
    }

    Json::Value out;
    out["ok"] = true;
    sendJson(cb, out);
}

void CoreApiController::economyOrdersDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    if (b.isMember("id") && b["id"].asInt() > 0)
    {
        (void)conn.execParams("DELETE FROM enterprise_market_orders WHERE id = $1", {std::to_string(b["id"].asInt())});
    }
    else if (b.isMember("enterprise_id") && b["enterprise_id"].asInt() > 0)
    {
        (void)conn.execParams("DELETE FROM enterprise_market_orders WHERE enterprise_id = $1", {std::to_string(b["enterprise_id"].asInt())});
    }
    Json::Value out;
    out["ok"] = true;
    sendJson(cb, out);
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
    Json::Value res = services::EconomyService::GetPortMarketQuotes(ctx.realmId, portId);
    if (res.isMember("quotes")) res["rows"] = res["quotes"];
    sendJson(cb, res);
}

void CoreApiController::portsQuotesSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    if (b.isMember("port_id") && b.isMember("item_def_id") && b.isMember("current_stock"))
    {
        (void)conn.execParams(
            "UPDATE port_market_quotes SET current_stock = $1, updated_at = NOW() "
            "WHERE realm_id = $2 AND port_id = $3 AND item_def_id = $4",
            {std::to_string(std::max<int64_t>(0, b["current_stock"].asInt64())),
             ctx.realmId,
             std::to_string(b["port_id"].asInt()),
             std::to_string(b["item_def_id"].asInt())});
    }
    if (b.isMember("gov_tariff_usd") && b["gov_tariff_usd"].asInt64() > 0)
    {
        int32_t govOrgId = b.get("gov_org_id", 1).asInt();
        (void)conn.execParams(
            "UPDATE organizations SET bank_balance_usd = bank_balance_usd + $1 WHERE id = $2 AND realm_id = $3",
            {std::to_string(b["gov_tariff_usd"].asInt64()), std::to_string(govOrgId), ctx.realmId});
    }

    Json::Value out;
    out["ok"] = true;
    sendJson(cb, out);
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

void CoreApiController::logisticsContracts(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    (void)conn.execParams(
        "DELETE FROM storages s WHERE s.realm_id = $1 AND s.storage_type = 'VEHICLE_TRUNK' "
        "AND s.created_at < NOW() - INTERVAL '7 days' "
        "AND NOT EXISTS (SELECT 1 FROM storage_items si WHERE si.storage_id = s.id)",
        {ctx.realmId});

    auto maxRes = conn.execSimple("SELECT COALESCE(MAX(id), 0) FROM logistics_contracts");
    int64_t maxContractId = (maxRes.ok() && maxRes.rowCount() > 0) ? maxRes.getInt64(0, 0) : 0;

    auto res = conn.execParams(
        "SELECT id, source_ent_id, dest_type, dest_id, item_def_id, amount, total_weight_g, "
        "COALESCE(trucker_char_id, 0) AS trucker, status, EXTRACT(EPOCH FROM created_at)::bigint AS created_ts "
        "FROM logistics_contracts WHERE realm_id = $1 AND status IN ('OPEN', 'IN_TRANSIT') "
        "ORDER BY id ASC",
        {ctx.realmId});

    Json::Value rows(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value c;
        c["id"] = static_cast<Json::Int64>(res.getInt64(i, 0));
        c["source_ent_id"] = res.getInt32(i, 1);
        c["dest_type"] = res.getString(i, 2);
        c["dest_id"] = res.getInt32(i, 3);
        c["item_def_id"] = res.getInt32(i, 4);
        c["amount"] = res.getInt32(i, 5);
        c["total_weight_g"] = static_cast<Json::Int64>(res.getInt64(i, 6));
        c["trucker"] = static_cast<Json::Int64>(res.getInt64(i, 7));
        c["status"] = res.getString(i, 8);
        c["created_ts"] = static_cast<Json::Int64>(res.getInt64(i, 9));
        rows.append(c);
    }

    auto tRes = conn.execParams(
        "SELECT id, owner_id, max_weight_g, max_volume_ml "
        "FROM storages WHERE realm_id = $1 AND storage_type = 'VEHICLE_TRUNK' ORDER BY id DESC LIMIT 256",
        {ctx.realmId});
    Json::Value trunks(Json::arrayValue);
    for (int i = 0; i < tRes.rowCount(); ++i)
    {
        Json::Value t;
        t["id"] = static_cast<Json::Int64>(tRes.getInt64(i, 0));
        t["owner_id"] = static_cast<Json::Int64>(tRes.getInt64(i, 1));
        t["max_weight_g"] = static_cast<Json::Int64>(tRes.getInt64(i, 2));
        t["max_volume_ml"] = static_cast<Json::Int64>(tRes.getInt64(i, 3));
        trunks.append(t);
    }

    Json::Value out;
    out["ok"] = true;
    out["max_contract_id"] = static_cast<Json::Int64>(maxContractId);
    out["contracts"] = rows;
    out["rows"] = rows;
    out["trunks"] = trunks;
    sendJson(cb, out);
}

void CoreApiController::logisticsContractsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    std::string action = b.get("action", "update").asString();
    int64_t contractId = b.get("id", b.get("contract_id", 0).asInt64()).asInt64();

    if (action == "delete")
    {
        (void)conn.execParams(
            "DELETE FROM logistics_contracts WHERE id = $1 AND realm_id = $2 AND status = 'OPEN'",
            {std::to_string(contractId), ctx.realmId});
        Json::Value out;
        out["ok"] = true;
        sendJson(cb, out);
        return;
    }

    if (action == "create")
    {
        int64_t truckerId = b.get("trucker_char_id", 0).asInt64();
        core::PgResult ins(nullptr);
        if (contractId > 0)
        {
            ins = conn.execParams(
                "INSERT INTO logistics_contracts ("
                "id, realm_id, source_ent_id, dest_type, dest_id, item_def_id, amount, total_weight_g, trucker_char_id, status"
                ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10) "
                "ON CONFLICT (id) DO UPDATE SET status = EXCLUDED.status, trucker_char_id = EXCLUDED.trucker_char_id RETURNING id",
                {std::to_string(contractId),
                 ctx.realmId,
                 std::to_string(b.get("source_ent_id", 1).asInt()),
                 b.get("dest_type", "PORT").asString(),
                 std::to_string(b.get("dest_id", 1).asInt()),
                 std::to_string(b.get("item_def_id", 1).asInt()),
                 std::to_string(std::max(1, b.get("amount", 1).asInt())),
                 std::to_string(std::max<int64_t>(1, b.get("total_weight_g", 1000).asInt64())),
                 truckerId > 0 ? std::optional<std::string>(std::to_string(truckerId)) : std::nullopt,
                 b.get("status", "OPEN").asString()});
            (void)conn.execSimple("SELECT setval('logistics_contracts_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM logistics_contracts), 1), true)");
        }
        else
        {
            ins = conn.execParams(
                "INSERT INTO logistics_contracts ("
                "realm_id, source_ent_id, dest_type, dest_id, item_def_id, amount, total_weight_g, trucker_char_id, status"
                ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9) RETURNING id",
                {ctx.realmId,
                 std::to_string(b.get("source_ent_id", 1).asInt()),
                 b.get("dest_type", "PORT").asString(),
                 std::to_string(b.get("dest_id", 1).asInt()),
                 std::to_string(b.get("item_def_id", 1).asInt()),
                 std::to_string(std::max(1, b.get("amount", 1).asInt())),
                 std::to_string(std::max<int64_t>(1, b.get("total_weight_g", 1000).asInt64())),
                 truckerId > 0 ? std::optional<std::string>(std::to_string(truckerId)) : std::nullopt,
                 b.get("status", "OPEN").asString()});
        }
        int64_t newId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt64(0, 0) : contractId;
        Json::Value out;
        out["ok"] = ins.ok();
        out["id"] = static_cast<Json::Int64>(newId);
        out["insert_id"] = static_cast<Json::Int64>(newId);
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    int64_t truckerId = b.get("trucker_char_id", 0).asInt64();
    (void)conn.execParams(
        "UPDATE logistics_contracts SET amount = $1, total_weight_g = $2, trucker_char_id = $3, status = $4 "
        "WHERE id = $5 AND realm_id = $6",
        {std::to_string(std::max(1, b.get("amount", 1).asInt())),
         std::to_string(std::max<int64_t>(1, b.get("total_weight_g", 1000).asInt64())),
         truckerId > 0 ? std::optional<std::string>(std::to_string(truckerId)) : std::nullopt,
         b.get("status", "OPEN").asString(),
         std::to_string(contractId),
         ctx.realmId});

    if (b.isMember("gov_fee_usd") && b["gov_fee_usd"].asInt64() > 0)
    {
        (void)conn.execParams(
            "UPDATE organizations SET bank_balance_usd = bank_balance_usd + $1 WHERE id = 1 AND realm_id = $2",
            {std::to_string(b["gov_fee_usd"].asInt64()), ctx.realmId});
    }

    Json::Value out;
    out["ok"] = true;
    sendJson(cb, out);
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

// =============================================================================
//  5. BANKING, ORGANIZATIONS, JUSTICE, PROPERTIES, VEHICLES, TELECOM & FORENSICS
// =============================================================================

void CoreApiController::bankingLookup(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    std::string iban = req->getParameter("iban");
    std::string charStr = req->getParameter("owner_char_id");

    core::PgResult res(nullptr);
    if (!iban.empty())
    {
        res = conn.execParams(
            "SELECT id, iban, owner_char_id, balance_usd, is_frozen FROM bank_accounts "
            "WHERE realm_id = $1 AND iban = $2 LIMIT 1",
            {ctx.realmId, iban});
    }
    else
    {
        int64_t cid = std::strtoll(charStr.c_str(), nullptr, 10);
        res = conn.execParams(
            "SELECT id, iban, owner_char_id, balance_usd, is_frozen FROM bank_accounts "
            "WHERE realm_id = $1 AND owner_char_id = $2 ORDER BY id ASC LIMIT 1",
            {ctx.realmId, std::to_string(cid)});
    }

    Json::Value rows(Json::arrayValue);
    if (res.ok() && res.rowCount() > 0)
    {
        Json::Value r;
        r["id"] = res.getInt32(0, 0);
        r["iban"] = res.getString(0, 1);
        r["owner_char_id"] = static_cast<Json::Int64>(res.getInt64(0, 2));
        r["balance_usd"] = static_cast<Json::Int64>(res.getInt64(0, 3));
        r["is_frozen"] = res.getBool(0, 4) ? 1 : 0;
        rows.append(r);
    }

    Json::Value out;
    out["ok"] = true;
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::bankingStatement(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t charId = std::strtoll(req->getParameter("char_id").c_str(), nullptr, 10);
    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "SELECT action_type, amount, COALESCE(details, '') AS details, "
        "TO_CHAR(created_at, 'YYYY-MM-DD HH24:MI:SS') AS created_at "
        "FROM audit_logs WHERE realm_id = $1 AND actor_char_id = $2 "
        "AND (action_type LIKE 'BANK%' OR action_type LIKE 'ATM%' OR action_type LIKE 'LAUNDER%' OR action_type = 'MONEY_LAUNDER') "
        "ORDER BY created_at DESC, id DESC LIMIT 15",
        {ctx.realmId, std::to_string(charId)});

    Json::Value rows(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value r;
        r["action_type"] = res.getString(i, 0);
        r["amount"] = static_cast<Json::Int64>(res.getInt64(i, 1));
        r["details"] = res.getString(i, 2);
        r["created_at"] = res.getString(i, 3);
        rows.append(r);
    }

    Json::Value out;
    out["ok"] = true;
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::bankingAccountsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    std::string action = b.get("action", "update").asString();

    if (action == "create")
    {
        std::string iban = b.get("iban", "").asString();
        int64_t ownerCharId = b.get("owner_char_id", 0).asInt64();
        int64_t balanceUsd = b.get("balance_usd", 0).asInt64();
        auto ins = conn.execParams(
            "INSERT INTO bank_accounts (realm_id, iban, owner_char_id, balance_usd, is_frozen) "
            "VALUES ($1, $2, $3, $4, FALSE) ON CONFLICT (realm_id, iban) DO UPDATE SET balance_usd = EXCLUDED.balance_usd RETURNING id",
            {ctx.realmId, iban, std::to_string(ownerCharId), std::to_string(balanceUsd)});
        int32_t newId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt32(0, 0) : 0;
        Json::Value out;
        out["ok"] = ins.ok();
        out["id"] = newId;
        out["insert_id"] = newId;
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    if (action == "transfer")
    {
        core::PgTransaction tx(conn);
        int64_t senderCharId = b.get("sender_char_id", 0).asInt64();
        int32_t targetAccountId = b.get("target_bank_id", 0).asInt();
        int64_t debitUsd = b.get("debit_usd", 0).asInt64();
        int64_t creditUsd = b.get("credit_usd", 0).asInt64();
        int64_t govFeeUsd = b.get("gov_fee_usd", 0).asInt64();

        auto deb = conn.execParams(
            "UPDATE bank_accounts SET balance_usd = balance_usd - $1 "
            "WHERE realm_id = $2 AND owner_char_id = $3 AND balance_usd >= $1 AND is_frozen = FALSE",
            {std::to_string(debitUsd), ctx.realmId, std::to_string(senderCharId)});
        if (!deb.ok() || deb.affectedRows() == 0)
        {
            Json::Value err;
            err["ok"] = false;
            err["error"] = "INSUFFICIENT_FUNDS_OR_FROZEN";
            sendJson(cb, err);
            return;
        }
        (void)conn.execParams(
            "UPDATE bank_accounts SET balance_usd = balance_usd + $1 WHERE id = $2 AND realm_id = $3",
            {std::to_string(creditUsd), std::to_string(targetAccountId), ctx.realmId});
        if (govFeeUsd > 0)
        {
            (void)conn.execParams(
                "UPDATE organizations SET bank_balance_usd = bank_balance_usd + $1 WHERE id = 1 AND realm_id = $2",
                {std::to_string(govFeeUsd), ctx.realmId});
        }
        tx.commit();
        Json::Value out;
        out["ok"] = true;
        sendJson(cb, out);
        return;
    }

    int64_t ownerCharId = b.get("owner_char_id", 0).asInt64();
    if (b.isMember("balance_delta"))
    {
        int64_t delta = b["balance_delta"].asInt64();
        if (delta >= 0)
        {
            (void)conn.execParams(
                "UPDATE bank_accounts SET balance_usd = balance_usd + $1 WHERE realm_id = $2 AND owner_char_id = $3 AND is_frozen = FALSE",
                {std::to_string(delta), ctx.realmId, std::to_string(ownerCharId)});
        }
        else
        {
            int64_t absAmt = -delta;
            (void)conn.execParams(
                "UPDATE bank_accounts SET balance_usd = balance_usd - $1 "
                "WHERE realm_id = $2 AND owner_char_id = $3 AND balance_usd >= $1 AND is_frozen = FALSE",
                {std::to_string(absAmt), ctx.realmId, std::to_string(ownerCharId)});
        }
    }
    if (b.isMember("balance_usd"))
    {
        (void)conn.execParams(
            "UPDATE bank_accounts SET balance_usd = $1 WHERE realm_id = $2 AND owner_char_id = $3",
            {std::to_string(std::max<int64_t>(0, b["balance_usd"].asInt64())), ctx.realmId, std::to_string(ownerCharId)});
    }
    if (b.isMember("is_frozen"))
    {
        (void)conn.execParams(
            "UPDATE bank_accounts SET is_frozen = $1 WHERE realm_id = $2 AND owner_char_id = $3",
            {b["is_frozen"].asBool() ? "TRUE" : "FALSE", ctx.realmId, std::to_string(ownerCharId)});
    }

    Json::Value out;
    out["ok"] = true;
    sendJson(cb, out);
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

void CoreApiController::organizationsMembers(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int32_t orgId = std::atoi(req->getParameter("org_id").c_str());
    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "SELECT c.id AS char_id, c.rp_name, COALESCE(c.org_rank_id, 0) AS rank_id, "
        "COALESCE(r.title, 'No position') AS rank_title, COALESCE(r.rank_order, 0) AS rank_order "
        "FROM characters c LEFT JOIN organization_ranks r ON r.id = c.org_rank_id "
        "WHERE c.realm_id = $1 AND c.org_id = $2 AND c.is_ck_dead = FALSE "
        "ORDER BY COALESCE(r.rank_order, 0) DESC, c.rp_name ASC LIMIT 50",
        {ctx.realmId, std::to_string(orgId)});

    Json::Value rows(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value m;
        m["char_id"] = static_cast<Json::Int64>(res.getInt64(i, 0));
        m["rp_name"] = res.getString(i, 1);
        m["rank_id"] = res.getInt32(i, 2);
        m["rank_title"] = res.getString(i, 3);
        m["rank_order"] = res.getInt32(i, 4);
        rows.append(m);
    }

    Json::Value out;
    out["ok"] = true;
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::organizationsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    int32_t orgId = b.get("id", b.get("org_id", 0).asInt()).asInt();
    std::string action = b.get("action", "update").asString();

    if (action == "create")
    {
        std::string name = b.get("name", "Organization").asString();
        std::string codeName = b.get("code_name", "ORG_PLAYER_" + std::to_string(orgId > 0 ? orgId : std::rand())).asString();
        core::PgResult ins(nullptr);
        if (orgId > 0)
        {
            ins = conn.execParams(
                "INSERT INTO organizations ("
                "id, realm_id, code_name, name, tag, legal_status, is_permanent, charter_flags, "
                "vault_storage_id, bank_balance_usd, is_bank_frozen, radio_freq, hq_x, hq_y, hq_z"
                ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13, $14, $15) "
                "ON CONFLICT (id) DO UPDATE SET name = EXCLUDED.name, tag = EXCLUDED.tag RETURNING id",
                {std::to_string(orgId),
                 ctx.realmId,
                 codeName,
                 name,
                 b.get("tag", "ORG").asString(),
                 b.get("legal_status", "UNREGISTERED").asString(),
                 b.get("is_permanent", false).asBool() ? "TRUE" : "FALSE",
                 std::to_string(b.get("charter_flags", 0).asInt()),
                 std::to_string(b.get("vault_storage_id", 1).asInt64()),
                 std::to_string(b.get("bank_balance_usd", 0).asInt64()),
                 b.get("is_bank_frozen", false).asBool() ? "TRUE" : "FALSE",
                 std::to_string(b.get("radio_freq", 0).asInt()),
                 std::to_string(b.get("hq_x", 0.0).asDouble()),
                 std::to_string(b.get("hq_y", 0.0).asDouble()),
                 std::to_string(b.get("hq_z", 0.0).asDouble())});
            (void)conn.execSimple("SELECT setval('organizations_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM organizations), 1), true)");
        }
        else
        {
            ins = conn.execParams(
                "INSERT INTO organizations ("
                "realm_id, code_name, name, tag, legal_status, is_permanent, charter_flags, "
                "vault_storage_id, bank_balance_usd, is_bank_frozen, radio_freq, hq_x, hq_y, hq_z"
                ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13, $14) RETURNING id",
                {ctx.realmId,
                 codeName,
                 name,
                 b.get("tag", "ORG").asString(),
                 b.get("legal_status", "UNREGISTERED").asString(),
                 b.get("is_permanent", false).asBool() ? "TRUE" : "FALSE",
                 std::to_string(b.get("charter_flags", 0).asInt()),
                 std::to_string(b.get("vault_storage_id", 1).asInt64()),
                 std::to_string(b.get("bank_balance_usd", 0).asInt64()),
                 b.get("is_bank_frozen", false).asBool() ? "TRUE" : "FALSE",
                 std::to_string(b.get("radio_freq", 0).asInt()),
                 std::to_string(b.get("hq_x", 0.0).asDouble()),
                 std::to_string(b.get("hq_y", 0.0).asDouble()),
                 std::to_string(b.get("hq_z", 0.0).asDouble())});
        }
        int32_t newId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt32(0, 0) : orgId;
        Json::Value out;
        out["ok"] = ins.ok();
        out["org_id"] = newId;
        out["insert_id"] = newId;
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    if (b.isMember("bank_balance_delta"))
    {
        int64_t delta = b["bank_balance_delta"].asInt64();
        if (delta >= 0)
        {
            (void)conn.execParams(
                "UPDATE organizations SET bank_balance_usd = bank_balance_usd + $1 WHERE id = $2 AND realm_id = $3",
                {std::to_string(delta), std::to_string(orgId), ctx.realmId});
        }
        else
        {
            int64_t absAmt = -delta;
            (void)conn.execParams(
                "UPDATE organizations SET bank_balance_usd = bank_balance_usd - $1 "
                "WHERE id = $2 AND realm_id = $3 AND bank_balance_usd >= $1 AND is_bank_frozen = FALSE",
                {std::to_string(absAmt), std::to_string(orgId), ctx.realmId});
        }
    }

    std::vector<std::string> sets;
    std::vector<std::optional<std::string>> params;
    auto addParam = [&](const std::string &col, std::optional<std::string> val) {
        params.push_back(std::move(val));
        sets.push_back(col + " = $" + std::to_string(params.size()));
    };

    if (b.isMember("is_bank_frozen")) addParam("is_bank_frozen", b["is_bank_frozen"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("charter_flags")) addParam("charter_flags", std::to_string(b["charter_flags"].asInt()));
    if (b.isMember("legal_status")) addParam("legal_status", b["legal_status"].asString());
    if (b.isMember("radio_freq")) addParam("radio_freq", std::to_string(b["radio_freq"].asInt()));
    if (b.isMember("vault_x")) addParam("vault_x", std::to_string(b["vault_x"].asDouble()));
    if (b.isMember("vault_y")) addParam("vault_y", std::to_string(b["vault_y"].asDouble()));
    if (b.isMember("vault_z")) addParam("vault_z", std::to_string(b["vault_z"].asDouble()));
    if (b.isMember("vault_interior_code")) addParam("vault_interior_code", b["vault_interior_code"].asString());
    if (b.isMember("vault_dimension")) addParam("vault_dimension", std::to_string(b["vault_dimension"].asInt()));
    if (b.isMember("armory_x")) addParam("armory_x", std::to_string(b["armory_x"].asDouble()));
    if (b.isMember("armory_y")) addParam("armory_y", std::to_string(b["armory_y"].asDouble()));
    if (b.isMember("armory_z")) addParam("armory_z", std::to_string(b["armory_z"].asDouble()));
    if (b.isMember("armory_interior_code")) addParam("armory_interior_code", b["armory_interior_code"].asString());
    if (b.isMember("armory_dimension")) addParam("armory_dimension", std::to_string(b["armory_dimension"].asInt()));

    bool ok = true;
    if (!sets.empty())
    {
        std::ostringstream oss;
        oss << "UPDATE organizations SET ";
        for (size_t i = 0; i < sets.size(); ++i)
        {
            if (i > 0) oss << ", ";
            oss << sets[i];
        }
        params.push_back(std::to_string(orgId));
        oss << " WHERE id = $" << params.size();
        params.push_back(ctx.realmId);
        oss << " AND realm_id = $" << params.size();
        ok = conn.execParams(oss.str(), params).ok();
    }

    Json::Value out;
    out["ok"] = ok;
    sendJson(cb, out);
}

void CoreApiController::organizationsRanksSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    std::string action = b.get("action", "update").asString();
    int32_t rankId = b.get("id", b.get("rank_id", 0).asInt()).asInt();

    if (action == "delete")
    {
        core::PgTransaction tx(conn);
        (void)conn.execParams("UPDATE characters SET org_rank_id = NULL WHERE org_rank_id = $1 AND realm_id = $2", {std::to_string(rankId), ctx.realmId});
        (void)conn.execParams("DELETE FROM organization_ranks WHERE id = $1", {std::to_string(rankId)});
        tx.commit();
        Json::Value out;
        out["ok"] = true;
        sendJson(cb, out);
        return;
    }

    if (action == "create")
    {
        core::PgResult ins(nullptr);
        if (rankId > 0)
        {
            ins = conn.execParams(
                "INSERT INTO organization_ranks (id, org_id, rank_order, title, salary_usd, permissions_mask) "
                "VALUES ($1, $2, $3, $4, $5, $6) "
                "ON CONFLICT (id) DO UPDATE SET rank_order = EXCLUDED.rank_order, title = EXCLUDED.title, "
                "salary_usd = EXCLUDED.salary_usd, permissions_mask = EXCLUDED.permissions_mask RETURNING id",
                {std::to_string(rankId),
                 std::to_string(b.get("org_id", 1).asInt()),
                 std::to_string(std::clamp(b.get("rank_order", 1).asInt(), 1, 20)),
                 b.get("title", "Member").asString(),
                 std::to_string(std::max(0, b.get("salary_usd", 0).asInt())),
                 std::to_string(b.get("permissions_mask", 0).asInt64())});
            (void)conn.execSimple("SELECT setval('organization_ranks_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM organization_ranks), 1), true)");
        }
        else
        {
            ins = conn.execParams(
                "INSERT INTO organization_ranks (org_id, rank_order, title, salary_usd, permissions_mask) "
                "VALUES ($1, $2, $3, $4, $5) RETURNING id",
                {std::to_string(b.get("org_id", 1).asInt()),
                 std::to_string(std::clamp(b.get("rank_order", 1).asInt(), 1, 20)),
                 b.get("title", "Member").asString(),
                 std::to_string(std::max(0, b.get("salary_usd", 0).asInt())),
                 std::to_string(b.get("permissions_mask", 0).asInt64())});
        }
        int32_t newId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt32(0, 0) : rankId;
        Json::Value out;
        out["ok"] = ins.ok();
        out["id"] = newId;
        out["insert_id"] = newId;
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    std::vector<std::string> sets;
    std::vector<std::optional<std::string>> params;
    auto addParam = [&](const std::string &col, std::optional<std::string> val) {
        params.push_back(std::move(val));
        sets.push_back(col + " = $" + std::to_string(params.size()));
    };
    if (b.isMember("rank_order")) addParam("rank_order", std::to_string(std::clamp(b["rank_order"].asInt(), 1, 20)));
    if (b.isMember("title")) addParam("title", b["title"].asString());
    if (b.isMember("salary_usd")) addParam("salary_usd", std::to_string(std::max(0, b["salary_usd"].asInt())));
    if (b.isMember("permissions_mask")) addParam("permissions_mask", std::to_string(b["permissions_mask"].asInt64()));

    bool ok = true;
    if (!sets.empty())
    {
        std::ostringstream oss;
        oss << "UPDATE organization_ranks SET ";
        for (size_t i = 0; i < sets.size(); ++i)
        {
            if (i > 0) oss << ", ";
            oss << sets[i];
        }
        params.push_back(std::to_string(rankId));
        oss << " WHERE id = $" << params.size();
        ok = conn.execParams(oss.str(), params).ok();
    }

    Json::Value out;
    out["ok"] = ok;
    sendJson(cb, out);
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

    Json::Value res = services::WorldService::ArrestCharacterToKpz(
        ctx.realmId,
        b.get("officer_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("suspect_char_id", 0).asInt64(),
        b.get("kpz_facility_id", 1).asInt(),
        b.get("wanted_level", -1).asInt());
    sendJson(cb, res);
}

void CoreApiController::justiceKpzArrest(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::ArrestCharacterToKpz(
        ctx.realmId,
        b.get("officer_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("suspect_char_id", 0).asInt64(),
        b.get("kpz_facility_id", 1).asInt(),
        b.get("wanted_level", -1).asInt());
    sendJson(cb, res);
}

void CoreApiController::justiceSentence(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::SentenceDetainee(
        ctx.realmId,
        b.get("judge_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("target_char_id", 0).asInt64(),
        b.get("facility", b.get("jail_type", "").asString()).asString(),
        b.get("minutes", b.get("sentence_minutes", 0).asInt()).asInt(),
        b.get("reason", "Judicial verdict").asString());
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

void CoreApiController::propertiesList(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "SELECT id, name, prop_type, ownership, COALESCE(owner_char_id, 0) AS owner_char, "
        "COALESCE(owner_org_id, 0) AS owner_org, interior_preset_code, purchase_price_usd, "
        "rent_per_day_usd, utility_debt_usd, utilities_active, lock_level, is_locked, "
        "storage_id, garage_capacity, ext_x, ext_y, ext_z, int_x, int_y, int_z, "
        "interior_code, dimension_id, garage_x, garage_y, garage_z, garage_a, "
        "garage_enabled, garage_angle, garage_interior_code, garage_dimension_id, "
        "garage_is_locked, garage_exit_x, garage_exit_y, garage_exit_z "
        "FROM properties WHERE realm_id = $1 ORDER BY id ASC",
        {ctx.realmId});

    Json::Value rows(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value p;
        p["id"] = res.getInt32(i, 0);
        p["name"] = res.getString(i, 1);
        p["prop_name"] = res.getString(i, 1);
        p["prop_type"] = res.getString(i, 2);
        p["ownership"] = res.getString(i, 3);
        p["owner_char"] = static_cast<Json::Int64>(res.getInt64(i, 4));
        p["owner_char_id"] = static_cast<Json::Int64>(res.getInt64(i, 4));
        p["owner_org"] = res.getInt32(i, 5);
        p["owner_org_id"] = res.getInt32(i, 5);
        p["interior_preset_code"] = res.getString(i, 6);
        p["purchase_price_usd"] = static_cast<Json::Int64>(res.getInt64(i, 7));
        p["rent_per_day_usd"] = res.getInt32(i, 8);
        p["utility_debt_usd"] = res.getInt32(i, 9);
        p["utilities_active"] = res.getBool(i, 10) ? 1 : 0;
        p["lock_level"] = res.getInt32(i, 11);
        p["is_locked"] = res.getBool(i, 12) ? 1 : 0;
        p["storage_id"] = static_cast<Json::Int64>(res.getInt64(i, 13));
        p["garage_capacity"] = res.getInt32(i, 14);
        p["ext_x"] = res.getDouble(i, 15);
        p["ext_y"] = res.getDouble(i, 16);
        p["ext_z"] = res.getDouble(i, 17);
        p["int_x"] = res.getDouble(i, 18);
        p["int_y"] = res.getDouble(i, 19);
        p["int_z"] = res.getDouble(i, 20);
        p["interior_code"] = res.getString(i, 21);
        p["dimension_id"] = res.getInt32(i, 22);
        p["garage_x"] = res.getDouble(i, 23);
        p["garage_y"] = res.getDouble(i, 24);
        p["garage_z"] = res.getDouble(i, 25);
        p["garage_a"] = res.getDouble(i, 26);
        p["garage_enabled"] = res.getBool(i, 27) ? 1 : 0;
        p["garage_angle"] = res.getDouble(i, 28);
        p["garage_interior_code"] = res.getString(i, 29);
        p["garage_dimension_id"] = res.getInt32(i, 30);
        p["garage_is_locked"] = res.getBool(i, 31) ? 1 : 0;
        p["garage_exit_x"] = res.getDouble(i, 32);
        p["garage_exit_y"] = res.getDouble(i, 33);
        p["garage_exit_z"] = res.getDouble(i, 34);
        rows.append(p);
    }

    Json::Value out;
    out["ok"] = true;
    out["properties"] = rows;
    out["rows"] = rows;
    sendJson(cb, out);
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

void CoreApiController::propertiesSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    int32_t propId = b.get("id", b.get("property_id", 0).asInt()).asInt();
    int64_t ownerChar = b.get("owner_char_id", 0).asInt64();
    int32_t ownerOrg = b.get("owner_org_id", 0).asInt();

    if (b.get("action", "update").asString() == "create" || b.get("upsert", false).asBool())
    {
        core::PgResult ins(nullptr);
        if (propId > 0)
        {
            ins = conn.execParams(
                "INSERT INTO properties ("
                "id, realm_id, name, prop_type, ownership, owner_char_id, owner_org_id, "
                "interior_preset_code, purchase_price_usd, rent_per_day_usd, utility_debt_usd, "
                "utilities_active, lock_level, is_locked, storage_id, garage_capacity, "
                "ext_x, ext_y, ext_z, int_x, int_y, int_z, interior_code, dimension_id, "
                "garage_x, garage_y, garage_z, garage_a"
                ") VALUES ("
                "$1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13, $14, $15, $16, "
                "$17, $18, $19, $20, $21, $22, $23, $24, $25, $26, $27, $28"
                ") ON CONFLICT (id) DO UPDATE SET "
                "name = EXCLUDED.name, prop_type = EXCLUDED.prop_type, ownership = EXCLUDED.ownership, "
                "owner_char_id = EXCLUDED.owner_char_id, owner_org_id = EXCLUDED.owner_org_id, "
                "interior_preset_code = EXCLUDED.interior_preset_code, purchase_price_usd = EXCLUDED.purchase_price_usd, "
                "rent_per_day_usd = EXCLUDED.rent_per_day_usd, utility_debt_usd = EXCLUDED.utility_debt_usd, "
                "utilities_active = EXCLUDED.utilities_active, lock_level = EXCLUDED.lock_level, "
                "is_locked = EXCLUDED.is_locked, garage_capacity = EXCLUDED.garage_capacity, "
                "ext_x = EXCLUDED.ext_x, ext_y = EXCLUDED.ext_y, ext_z = EXCLUDED.ext_z, "
                "int_x = EXCLUDED.int_x, int_y = EXCLUDED.int_y, int_z = EXCLUDED.int_z, "
                "interior_code = EXCLUDED.interior_code, dimension_id = EXCLUDED.dimension_id, "
                "garage_x = EXCLUDED.garage_x, garage_y = EXCLUDED.garage_y, garage_z = EXCLUDED.garage_z, garage_a = EXCLUDED.garage_a "
                "RETURNING id",
                {std::to_string(propId),
                 ctx.realmId,
                 b.get("name", "Property").asString(),
                 b.get("prop_type", "HOUSE").asString(),
                 b.get("ownership", "STATE_FOR_SALE").asString(),
                 ownerChar > 0 ? std::optional<std::string>(std::to_string(ownerChar)) : std::nullopt,
                 ownerOrg > 0 ? std::optional<std::string>(std::to_string(ownerOrg)) : std::nullopt,
                 b.get("interior_preset_code", "INT_TRAILER_BASIC").asString(),
                 std::to_string(std::max<int64_t>(0, b.get("purchase_price_usd", 25000).asInt64())),
                 std::to_string(std::max(0, b.get("rent_per_day_usd", 0).asInt())),
                 std::to_string(std::max(0, b.get("utility_debt_usd", 0).asInt())),
                 b.get("utilities_active", true).asBool() ? "TRUE" : "FALSE",
                 std::to_string(std::clamp(b.get("lock_level", 1).asInt(), 0, 5)),
                 b.get("is_locked", true).asBool() ? "TRUE" : "FALSE",
                 std::to_string(b.get("storage_id", 1).asInt64()),
                 std::to_string(std::max(0, b.get("garage_capacity", 0).asInt())),
                 std::to_string(b.get("ext_x", 0.0).asDouble()),
                 std::to_string(b.get("ext_y", 0.0).asDouble()),
                 std::to_string(b.get("ext_z", 0.0).asDouble()),
                 std::to_string(b.get("int_x", 0.0).asDouble()),
                 std::to_string(b.get("int_y", 0.0).asDouble()),
                 std::to_string(b.get("int_z", 0.0).asDouble()),
                 b.get("interior_code", "INT_TRAILER_BASIC").asString(),
                 std::to_string(b.get("dimension_id", 10000 + propId).asInt()),
                 std::to_string(b.get("garage_x", 0.0).asDouble()),
                 std::to_string(b.get("garage_y", 0.0).asDouble()),
                 std::to_string(b.get("garage_z", 0.0).asDouble()),
                 std::to_string(b.get("garage_a", 0.0).asDouble())});
            (void)conn.execSimple("SELECT setval('properties_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM properties), 1), true)");
        }
        else
        {
            ins = conn.execParams(
                "INSERT INTO properties ("
                "realm_id, name, prop_type, ownership, owner_char_id, owner_org_id, "
                "interior_preset_code, purchase_price_usd, rent_per_day_usd, utility_debt_usd, "
                "utilities_active, lock_level, is_locked, storage_id, garage_capacity, "
                "ext_x, ext_y, ext_z, int_x, int_y, int_z, interior_code, dimension_id, "
                "garage_x, garage_y, garage_z, garage_a"
                ") VALUES ("
                "$1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13, $14, $15, "
                "$16, $17, $18, $19, $20, $21, $22, $23, $24, $25, $26, $27"
                ") RETURNING id",
                {ctx.realmId,
                 b.get("name", "Property").asString(),
                 b.get("prop_type", "HOUSE").asString(),
                 b.get("ownership", "STATE_FOR_SALE").asString(),
                 ownerChar > 0 ? std::optional<std::string>(std::to_string(ownerChar)) : std::nullopt,
                 ownerOrg > 0 ? std::optional<std::string>(std::to_string(ownerOrg)) : std::nullopt,
                 b.get("interior_preset_code", "INT_TRAILER_BASIC").asString(),
                 std::to_string(std::max<int64_t>(0, b.get("purchase_price_usd", 25000).asInt64())),
                 std::to_string(std::max(0, b.get("rent_per_day_usd", 0).asInt())),
                 std::to_string(std::max(0, b.get("utility_debt_usd", 0).asInt())),
                 b.get("utilities_active", true).asBool() ? "TRUE" : "FALSE",
                 std::to_string(std::clamp(b.get("lock_level", 1).asInt(), 0, 5)),
                 b.get("is_locked", true).asBool() ? "TRUE" : "FALSE",
                 std::to_string(b.get("storage_id", 1).asInt64()),
                 std::to_string(std::max(0, b.get("garage_capacity", 0).asInt())),
                 std::to_string(b.get("ext_x", 0.0).asDouble()),
                 std::to_string(b.get("ext_y", 0.0).asDouble()),
                 std::to_string(b.get("ext_z", 0.0).asDouble()),
                 std::to_string(b.get("int_x", 0.0).asDouble()),
                 std::to_string(b.get("int_y", 0.0).asDouble()),
                 std::to_string(b.get("int_z", 0.0).asDouble()),
                 b.get("interior_code", "INT_TRAILER_BASIC").asString(),
                 std::to_string(b.get("dimension_id", 10000).asInt()),
                 std::to_string(b.get("garage_x", 0.0).asDouble()),
                 std::to_string(b.get("garage_y", 0.0).asDouble()),
                 std::to_string(b.get("garage_z", 0.0).asDouble()),
                 std::to_string(b.get("garage_a", 0.0).asDouble())});
        }
        int32_t newId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt32(0, 0) : propId;
        Json::Value out;
        out["ok"] = ins.ok();
        out["property_id"] = newId;
        out["insert_id"] = newId;
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    std::vector<std::string> sets;
    std::vector<std::optional<std::string>> params;
    auto addParam = [&](const std::string &col, std::optional<std::string> val) {
        params.push_back(std::move(val));
        sets.push_back(col + " = $" + std::to_string(params.size()));
    };

    if (b.isMember("name")) addParam("name", b["name"].asString());
    if (b.isMember("prop_type")) addParam("prop_type", b["prop_type"].asString());
    if (b.isMember("ownership")) addParam("ownership", b["ownership"].asString());
    if (b.isMember("owner_char_id")) addParam("owner_char_id", ownerChar > 0 ? std::optional<std::string>(std::to_string(ownerChar)) : std::nullopt);
    if (b.isMember("owner_org_id")) addParam("owner_org_id", ownerOrg > 0 ? std::optional<std::string>(std::to_string(ownerOrg)) : std::nullopt);
    if (b.isMember("interior_preset_code")) addParam("interior_preset_code", b["interior_preset_code"].asString());
    if (b.isMember("purchase_price_usd")) addParam("purchase_price_usd", std::to_string(std::max<int64_t>(0, b["purchase_price_usd"].asInt64())));
    if (b.isMember("rent_per_day_usd")) addParam("rent_per_day_usd", std::to_string(std::max(0, b["rent_per_day_usd"].asInt())));
    if (b.isMember("utility_debt_usd")) addParam("utility_debt_usd", std::to_string(std::max(0, b["utility_debt_usd"].asInt())));
    if (b.isMember("utilities_active")) addParam("utilities_active", b["utilities_active"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("lock_level")) addParam("lock_level", std::to_string(std::clamp(b["lock_level"].asInt(), 0, 5)));
    if (b.isMember("is_locked")) addParam("is_locked", b["is_locked"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("garage_capacity")) addParam("garage_capacity", std::to_string(std::max(0, b["garage_capacity"].asInt())));
    if (b.isMember("ext_x")) addParam("ext_x", std::to_string(b["ext_x"].asDouble()));
    if (b.isMember("ext_y")) addParam("ext_y", std::to_string(b["ext_y"].asDouble()));
    if (b.isMember("ext_z")) addParam("ext_z", std::to_string(b["ext_z"].asDouble()));
    if (b.isMember("int_x")) addParam("int_x", std::to_string(b["int_x"].asDouble()));
    if (b.isMember("int_y")) addParam("int_y", std::to_string(b["int_y"].asDouble()));
    if (b.isMember("int_z")) addParam("int_z", std::to_string(b["int_z"].asDouble()));
    if (b.isMember("interior_code")) addParam("interior_code", b["interior_code"].asString());
    if (b.isMember("dimension_id")) addParam("dimension_id", std::to_string(b["dimension_id"].asInt()));
    if (b.isMember("garage_x")) addParam("garage_x", std::to_string(b["garage_x"].asDouble()));
    if (b.isMember("garage_y")) addParam("garage_y", std::to_string(b["garage_y"].asDouble()));
    if (b.isMember("garage_z")) addParam("garage_z", std::to_string(b["garage_z"].asDouble()));
    if (b.isMember("garage_a")) addParam("garage_a", std::to_string(b["garage_a"].asDouble()));
    if (b.isMember("garage_enabled")) addParam("garage_enabled", b["garage_enabled"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("garage_angle")) addParam("garage_angle", std::to_string(b["garage_angle"].asDouble()));
    if (b.isMember("garage_interior_code")) addParam("garage_interior_code", b["garage_interior_code"].asString());
    if (b.isMember("garage_dimension_id")) addParam("garage_dimension_id", std::to_string(b["garage_dimension_id"].asInt()));
    if (b.isMember("garage_is_locked")) addParam("garage_is_locked", b["garage_is_locked"].asBool() ? "TRUE" : "FALSE");
    if (b.isMember("garage_exit_x")) addParam("garage_exit_x", std::to_string(b["garage_exit_x"].asDouble()));
    if (b.isMember("garage_exit_y")) addParam("garage_exit_y", std::to_string(b["garage_exit_y"].asDouble()));
    if (b.isMember("garage_exit_z")) addParam("garage_exit_z", std::to_string(b["garage_exit_z"].asDouble()));

    bool ok = true;
    if (!sets.empty())
    {
        std::ostringstream oss;
        oss << "UPDATE properties SET ";
        for (size_t i = 0; i < sets.size(); ++i)
        {
            if (i > 0) oss << ", ";
            oss << sets[i];
        }
        params.push_back(std::to_string(propId));
        oss << " WHERE id = $" << params.size();
        params.push_back(ctx.realmId);
        oss << " AND realm_id = $" << params.size();
        ok = conn.execParams(oss.str(), params).ok();
    }

    Json::Value out;
    out["ok"] = ok;
    out["property_id"] = propId;
    sendJson(cb, out);
}

void CoreApiController::propertiesDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int32_t propId = b.get("property_id", b.get("id", 0).asInt()).asInt();
    int64_t storageId = b.get("storage_id", 0).asInt64();
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);
    (void)conn.execParams(
        "UPDATE vehicles SET garage_property_id = NULL WHERE garage_property_id = $1 AND realm_id = $2",
        {std::to_string(propId), ctx.realmId});
    (void)conn.execParams("DELETE FROM properties WHERE id = $1 AND realm_id = $2", {std::to_string(propId), ctx.realmId});
    if (storageId > 0)
    {
        (void)conn.execParams("DELETE FROM storages WHERE id = $1 AND realm_id = $2", {std::to_string(storageId), ctx.realmId});
    }
    tx.commit();

    Json::Value out;
    out["ok"] = true;
    sendJson(cb, out);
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

void CoreApiController::propertiesGarage(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::ConfigurePropertyGarage(
        ctx.realmId,
        b.get("actor_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("actor_char_id", static_cast<Json::Int64>(ctx.charId)).asInt64(),
        b.get("property_id", b.get("id", 0).asInt()).asInt(),
        b.get("action", "set").asString(),
        b.get("garage_x", 0.0).asDouble(),
        b.get("garage_y", 0.0).asDouble(),
        b.get("garage_z", 0.0).asDouble(),
        b.get("garage_angle", b.get("garage_a", 0.0).asDouble()).asDouble(),
        b.get("garage_interior_code", "INT_GARAGE_SMALL").asString(),
        b.get("garage_dimension_id", 0).asInt(),
        b.get("garage_capacity", 2).asInt(),
        b.get("garage_is_locked", true).asBool(),
        b.get("garage_exit_x", 0.0).asDouble(),
        b.get("garage_exit_y", 0.0).asDouble(),
        b.get("garage_exit_z", 0.0).asDouble());
    sendJson(cb, res);
}

void CoreApiController::propertiesInteriors(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    std::string category = req->getParameter("category");
    Json::Value res = services::WorldService::GetInteriorCatalog(category);
    sendJson(cb, res);
}

void CoreApiController::propertiesOwner(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    Json::Value res = services::WorldService::AssignPropertyOwner(
        ctx.realmId,
        b.get("admin_account_id", static_cast<Json::Int64>(ctx.accountId)).asInt64(),
        b.get("property_id", b.get("id", 0).asInt()).asInt(),
        b.get("ownership", "PRIVATE").asString(),
        b.get("owner_player_id", -1).asInt(),
        b.get("owner_char_id", 0).asInt64(),
        b.get("owner_org_id", 0).asInt());
    sendJson(cb, res);
}

void CoreApiController::vehiclesList(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "SELECT id, model_code, vin, plate, owner_type, owner_id, fuel_type, fuel_ml, max_fuel_ml, "
        "engine_hp, body_hp, panels_dmg, doors_dmg, lights_dmg, tires_dmg, mileage_meters, "
        "glovebox_storage_id, trunk_storage_id, color1, color2, pos_x, pos_y, pos_z, pos_a, "
        "COALESCE(garage_property_id, 0) AS garage_property_id, meta "
        "FROM vehicles WHERE realm_id = $1 ORDER BY id ASC",
        {ctx.realmId});

    Json::Value rows(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value v;
        v["id"] = res.getInt32(i, 0);
        v["model_code"] = res.getString(i, 1);
        v["vin"] = res.getString(i, 2);
        v["plate"] = res.getString(i, 3);
        v["owner_type"] = res.getString(i, 4);
        v["owner_id"] = static_cast<Json::Int64>(res.getInt64(i, 5));
        v["fuel_type"] = res.getString(i, 6);
        v["fuel_ml"] = res.getInt32(i, 7);
        v["max_fuel_ml"] = res.getInt32(i, 8);
        v["engine_hp"] = res.getDouble(i, 9);
        v["body_hp"] = res.getDouble(i, 10);
        v["panels_dmg"] = res.getInt32(i, 11);
        v["doors_dmg"] = res.getInt32(i, 12);
        v["lights_dmg"] = res.getInt32(i, 13);
        v["tires_dmg"] = res.getInt32(i, 14);
        v["mileage_meters"] = static_cast<Json::Int64>(res.getInt64(i, 15));
        v["glovebox_storage_id"] = static_cast<Json::Int64>(res.getInt64(i, 16));
        v["trunk_storage_id"] = static_cast<Json::Int64>(res.getInt64(i, 17));
        v["color1"] = res.getInt32(i, 18);
        v["color2"] = res.getInt32(i, 19);
        v["pos_x"] = res.getDouble(i, 20);
        v["pos_y"] = res.getDouble(i, 21);
        v["pos_z"] = res.getDouble(i, 22);
        v["pos_a"] = res.getDouble(i, 23);
        v["garage_property_id"] = res.getInt32(i, 24);
        Json::Value meta = res.getJsonByName(i, "meta");
        v["meta"] = meta;
        v["is_locked"] = meta.get("is_locked", true).asBool() ? 1 : 0;
        v["alarm_level"] = meta.get("alarm_level", 1).asInt();
        v["siren_installed"] = meta.get("siren_installed", false).asBool() ? 1 : 0;
        rows.append(v);
    }

    Json::Value out;
    out["ok"] = true;
    out["vehicles"] = rows;
    out["rows"] = rows;
    sendJson(cb, out);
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

void CoreApiController::vehiclesSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    int32_t vehId = b.get("id", b.get("vehicle_id", 0).asInt()).asInt();
    int32_t garagePropId = b.get("garage_property_id", 0).asInt();

    Json::Value metaObj(Json::objectValue);
    metaObj["is_locked"] = b.get("is_locked", true).asBool();
    metaObj["alarm_level"] = b.get("alarm_level", 1).asInt();
    metaObj["siren_installed"] = b.get("siren_installed", false).asBool();

    if (b.get("action", "update").asString() == "create" || b.get("upsert", false).asBool())
    {
        core::PgResult ins(nullptr);
        if (vehId > 0)
        {
            ins = conn.execParams(
                "INSERT INTO vehicles ("
                "id, realm_id, model_code, vin, plate, owner_type, owner_id, fuel_type, "
                "fuel_ml, max_fuel_ml, engine_hp, body_hp, panels_dmg, doors_dmg, lights_dmg, tires_dmg, "
                "mileage_meters, glovebox_storage_id, trunk_storage_id, color1, color2, "
                "pos_x, pos_y, pos_z, pos_a, garage_property_id, meta"
                ") VALUES ("
                "$1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13, $14, $15, $16, "
                "$17, $18, $19, $20, $21, $22, $23, $24, $25, $26, $27::jsonb"
                ") ON CONFLICT (id) DO UPDATE SET "
                "model_code = EXCLUDED.model_code, plate = EXCLUDED.plate, owner_type = EXCLUDED.owner_type, "
                "owner_id = EXCLUDED.owner_id, fuel_ml = EXCLUDED.fuel_ml, engine_hp = EXCLUDED.engine_hp, "
                "body_hp = EXCLUDED.body_hp, mileage_meters = EXCLUDED.mileage_meters, "
                "pos_x = EXCLUDED.pos_x, pos_y = EXCLUDED.pos_y, pos_z = EXCLUDED.pos_z, pos_a = EXCLUDED.pos_a, "
                "garage_property_id = EXCLUDED.garage_property_id, meta = EXCLUDED.meta RETURNING id",
                {std::to_string(vehId),
                 ctx.realmId,
                 b.get("model_code", "VEH_SULTAN").asString(),
                 b.get("vin", core::GenerateVIN()).asString(),
                 b.get("plate", "SA-0001").asString(),
                 b.get("owner_type", "CHARACTER").asString(),
                 std::to_string(b.get("owner_id", 0).asInt64()),
                 b.get("fuel_type", "REGULAR").asString(),
                 std::to_string(std::max(0, b.get("fuel_ml", 50000).asInt())),
                 std::to_string(std::max(1, b.get("max_fuel_ml", 60000).asInt())),
                 std::to_string(b.get("engine_hp", 1000.0).asDouble()),
                 std::to_string(b.get("body_hp", 1000.0).asDouble()),
                 std::to_string(b.get("panels_dmg", 0).asInt()),
                 std::to_string(b.get("doors_dmg", 0).asInt()),
                 std::to_string(b.get("lights_dmg", 0).asInt()),
                 std::to_string(b.get("tires_dmg", 0).asInt()),
                 std::to_string(std::max<int64_t>(0, b.get("mileage_meters", 0).asInt64())),
                 std::to_string(b.get("glovebox_storage_id", 1).asInt64()),
                 std::to_string(b.get("trunk_storage_id", 1).asInt64()),
                 std::to_string(b.get("color1", 1).asInt()),
                 std::to_string(b.get("color2", 1).asInt()),
                 std::to_string(b.get("pos_x", 0.0).asDouble()),
                 std::to_string(b.get("pos_y", 0.0).asDouble()),
                 std::to_string(b.get("pos_z", 0.0).asDouble()),
                 std::to_string(b.get("pos_a", 0.0).asDouble()),
                 garagePropId > 0 ? std::optional<std::string>(std::to_string(garagePropId)) : std::nullopt,
                 toCompactJson(metaObj)});
            (void)conn.execSimple("SELECT setval('vehicles_id_seq', GREATEST((SELECT COALESCE(MAX(id), 1) FROM vehicles), 1), true)");
        }
        else
        {
            ins = conn.execParams(
                "INSERT INTO vehicles ("
                "realm_id, model_code, vin, plate, owner_type, owner_id, fuel_type, "
                "fuel_ml, max_fuel_ml, engine_hp, body_hp, panels_dmg, doors_dmg, lights_dmg, tires_dmg, "
                "mileage_meters, glovebox_storage_id, trunk_storage_id, color1, color2, "
                "pos_x, pos_y, pos_z, pos_a, garage_property_id, meta"
                ") VALUES ("
                "$1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13, $14, $15, "
                "$16, $17, $18, $19, $20, $21, $22, $23, $24, $25, $26::jsonb"
                ") RETURNING id",
                {ctx.realmId,
                 b.get("model_code", "VEH_SULTAN").asString(),
                 b.get("vin", core::GenerateVIN()).asString(),
                 b.get("plate", "SA-0001").asString(),
                 b.get("owner_type", "CHARACTER").asString(),
                 std::to_string(b.get("owner_id", 0).asInt64()),
                 b.get("fuel_type", "REGULAR").asString(),
                 std::to_string(std::max(0, b.get("fuel_ml", 50000).asInt())),
                 std::to_string(std::max(1, b.get("max_fuel_ml", 60000).asInt())),
                 std::to_string(b.get("engine_hp", 1000.0).asDouble()),
                 std::to_string(b.get("body_hp", 1000.0).asDouble()),
                 std::to_string(b.get("panels_dmg", 0).asInt()),
                 std::to_string(b.get("doors_dmg", 0).asInt()),
                 std::to_string(b.get("lights_dmg", 0).asInt()),
                 std::to_string(b.get("tires_dmg", 0).asInt()),
                 std::to_string(std::max<int64_t>(0, b.get("mileage_meters", 0).asInt64())),
                 std::to_string(b.get("glovebox_storage_id", 1).asInt64()),
                 std::to_string(b.get("trunk_storage_id", 1).asInt64()),
                 std::to_string(b.get("color1", 1).asInt()),
                 std::to_string(b.get("color2", 1).asInt()),
                 std::to_string(b.get("pos_x", 0.0).asDouble()),
                 std::to_string(b.get("pos_y", 0.0).asDouble()),
                 std::to_string(b.get("pos_z", 0.0).asDouble()),
                 std::to_string(b.get("pos_a", 0.0).asDouble()),
                 garagePropId > 0 ? std::optional<std::string>(std::to_string(garagePropId)) : std::nullopt,
                 toCompactJson(metaObj)});
        }
        int32_t newId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt32(0, 0) : vehId;
        Json::Value out;
        out["ok"] = ins.ok();
        out["vehicle_id"] = newId;
        out["insert_id"] = newId;
        sendJson(cb, out, drogon::k201Created);
        return;
    }

    auto curRes = conn.execParams(
        "SELECT meta FROM vehicles WHERE id = $1 AND realm_id = $2",
        {std::to_string(vehId), ctx.realmId});
    Json::Value mergedMeta = (curRes.ok() && curRes.rowCount() > 0)
                                 ? core::ParseJsonOrDefault(curRes.getString(0, 0))
                                 : Json::Value(Json::objectValue);
    if (b.isMember("is_locked")) mergedMeta["is_locked"] = b["is_locked"].asBool();
    if (b.isMember("alarm_level")) mergedMeta["alarm_level"] = b["alarm_level"].asInt();
    if (b.isMember("siren_installed")) mergedMeta["siren_installed"] = b["siren_installed"].asBool();

    std::vector<std::string> sets;
    std::vector<std::optional<std::string>> params;
    auto addParam = [&](const std::string &col, std::optional<std::string> val, const std::string &castSuffix = "") {
        params.push_back(std::move(val));
        sets.push_back(col + " = $" + std::to_string(params.size()) + castSuffix);
    };

    if (b.isMember("fuel_ml")) addParam("fuel_ml", std::to_string(std::max(0, b["fuel_ml"].asInt())));
    if (b.isMember("max_fuel_ml")) addParam("max_fuel_ml", std::to_string(std::max(1, b["max_fuel_ml"].asInt())));
    if (b.isMember("engine_hp")) addParam("engine_hp", std::to_string(b["engine_hp"].asDouble()));
    if (b.isMember("body_hp")) addParam("body_hp", std::to_string(b["body_hp"].asDouble()));
    if (b.isMember("panels_dmg")) addParam("panels_dmg", std::to_string(b["panels_dmg"].asInt()));
    if (b.isMember("doors_dmg")) addParam("doors_dmg", std::to_string(b["doors_dmg"].asInt()));
    if (b.isMember("lights_dmg")) addParam("lights_dmg", std::to_string(b["lights_dmg"].asInt()));
    if (b.isMember("tires_dmg")) addParam("tires_dmg", std::to_string(b["tires_dmg"].asInt()));
    if (b.isMember("mileage_meters")) addParam("mileage_meters", std::to_string(std::max<int64_t>(0, b["mileage_meters"].asInt64())));
    if (b.isMember("garage_property_id")) addParam("garage_property_id", garagePropId > 0 ? std::optional<std::string>(std::to_string(garagePropId)) : std::nullopt);
    if (b.isMember("pos_x")) addParam("pos_x", std::to_string(b["pos_x"].asDouble()));
    if (b.isMember("pos_y")) addParam("pos_y", std::to_string(b["pos_y"].asDouble()));
    if (b.isMember("pos_z")) addParam("pos_z", std::to_string(b["pos_z"].asDouble()));
    if (b.isMember("pos_a")) addParam("pos_a", std::to_string(b["pos_a"].asDouble()));
    if (b.isMember("color1")) addParam("color1", std::to_string(b["color1"].asInt()));
    if (b.isMember("color2")) addParam("color2", std::to_string(b["color2"].asInt()));
    if (b.isMember("owner_type")) addParam("owner_type", b["owner_type"].asString());
    if (b.isMember("owner_id")) addParam("owner_id", std::to_string(b["owner_id"].asInt64()));
    if (b.isMember("plate")) addParam("plate", b["plate"].asString());
    addParam("meta", toCompactJson(mergedMeta), "::jsonb");

    std::ostringstream oss;
    oss << "UPDATE vehicles SET ";
    for (size_t i = 0; i < sets.size(); ++i)
    {
        if (i > 0) oss << ", ";
        oss << sets[i];
    }
    params.push_back(std::to_string(vehId));
    oss << " WHERE id = $" << params.size();
    params.push_back(ctx.realmId);
    oss << " AND realm_id = $" << params.size();
    bool ok = conn.execParams(oss.str(), params).ok();

    Json::Value out;
    out["ok"] = ok;
    out["vehicle_id"] = vehId;
    sendJson(cb, out);
}

void CoreApiController::vehiclesDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int32_t vehId = b.get("vehicle_id", b.get("id", 0).asInt()).asInt();
    int64_t gloveboxId = b.get("glovebox_storage_id", 0).asInt64();
    int64_t trunkId = b.get("trunk_storage_id", 0).asInt64();

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);
    (void)conn.execParams("DELETE FROM vehicles WHERE id = $1 AND realm_id = $2", {std::to_string(vehId), ctx.realmId});
    if (gloveboxId > 0 || trunkId > 0)
    {
        (void)conn.execParams(
            "DELETE FROM storages WHERE id IN ($1, $2) AND realm_id = $3",
            {std::to_string(gloveboxId), std::to_string(trunkId), ctx.realmId});
    }
    tx.commit();

    Json::Value out;
    out["ok"] = true;
    sendJson(cb, out);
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

void CoreApiController::telecomSims(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "SELECT phone_number, sim_item_id, COALESCE(registered_ssn, '') AS ssn, "
        "is_wiretapped, COALESCE(wiretap_org_id, 0) AS org_id "
        "FROM telecom_sims WHERE realm_id = $1 ORDER BY phone_number ASC",
        {ctx.realmId});

    Json::Value rows(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value s;
        s["phone_number"] = res.getString(i, 0);
        s["sim_item_id"] = static_cast<Json::Int64>(res.getInt64(i, 1));
        s["ssn"] = res.getString(i, 2);
        s["registered_ssn"] = res.getString(i, 2);
        s["is_wiretapped"] = res.getBool(i, 3) ? 1 : 0;
        s["org_id"] = res.getInt32(i, 4);
        s["wiretap_org_id"] = res.getInt32(i, 4);
        rows.append(s);
    }

    Json::Value out;
    out["ok"] = true;
    out["sims"] = rows;
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::telecomSimsSave(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    std::string phone = b.get("phone_number", "").asString();
    std::string action = b.get("action", "upsert").asString();

    if (action == "wiretap")
    {
        bool wt = b.get("is_wiretapped", false).asBool();
        int32_t wOrg = b.get("wiretap_org_id", 0).asInt();
        auto res = conn.execParams(
            "UPDATE telecom_sims SET is_wiretapped = $1, wiretap_org_id = $2 WHERE realm_id = $3 AND phone_number = $4",
            {wt ? "TRUE" : "FALSE",
             (wt && wOrg > 0) ? std::optional<std::string>(std::to_string(wOrg)) : std::nullopt,
             ctx.realmId,
             phone});
        Json::Value out;
        out["ok"] = res.ok();
        sendJson(cb, out);
        return;
    }

    int64_t simItemId = b.get("sim_item_id", 0).asInt64();
    std::string ssn = b.get("registered_ssn", b.get("ssn", "").asString()).asString();
    auto res = conn.execParams(
        "INSERT INTO telecom_sims (realm_id, phone_number, sim_item_id, registered_ssn, is_wiretapped, wiretap_org_id) "
        "VALUES ($1, $2, $3, $4, FALSE, NULL) "
        "ON CONFLICT (realm_id, phone_number) DO UPDATE SET sim_item_id = EXCLUDED.sim_item_id, registered_ssn = EXCLUDED.registered_ssn",
        {ctx.realmId,
         phone,
         std::to_string(simItemId),
         ssn.empty() ? std::nullopt : std::optional<std::string>(ssn)});

    Json::Value out;
    out["ok"] = res.ok();
    sendJson(cb, out);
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

void CoreApiController::forensicsActive(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b(Json::objectValue);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    (void)conn.execParams("DELETE FROM forensic_evidence WHERE realm_id = $1 AND expires_at <= NOW()", {ctx.realmId});
    auto res = conn.execParams(
        "SELECT id, evidence_type, COALESCE(suspect_char_id, 0) AS suspect_char_id, "
        "COALESCE(weapon_serial, 0) AS weapon_serial, pos_x, pos_y, pos_z, interior_code, dimension_id, "
        "GREATEST(60, EXTRACT(EPOCH FROM (expires_at - NOW()))::bigint) AS ttl_remaining "
        "FROM forensic_evidence WHERE realm_id = $1 AND expires_at > NOW() ORDER BY id ASC",
        {ctx.realmId});

    Json::Value rows(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value f;
        f["id"] = static_cast<Json::Int64>(res.getInt64(i, 0));
        f["evidence_type"] = res.getString(i, 1);
        f["suspect_char_id"] = static_cast<Json::Int64>(res.getInt64(i, 2));
        f["weapon_serial"] = static_cast<Json::Int64>(res.getInt64(i, 3));
        f["pos_x"] = res.getDouble(i, 4);
        f["pos_y"] = res.getDouble(i, 5);
        f["pos_z"] = res.getDouble(i, 6);
        f["interior_code"] = res.getString(i, 7);
        f["dimension_id"] = res.getInt32(i, 8);
        f["ttl_remaining"] = static_cast<Json::Int64>(res.getInt64(i, 9));
        rows.append(f);
    }

    Json::Value out;
    out["ok"] = true;
    out["evidence"] = rows;
    out["rows"] = rows;
    sendJson(cb, out);
}

void CoreApiController::forensicsCreate(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    int64_t suspectCharId = b.get("suspect_char_id", 0).asInt64();
    int64_t weaponSerial = b.get("weapon_serial", 0).asInt64();
    int32_t ttlSec = std::max(60, b.get("ttl_seconds", 2700).asInt());

    core::ScopedPgConn conn;
    auto ins = conn.execParams(
        "INSERT INTO forensic_evidence ("
        "realm_id, evidence_type, suspect_char_id, weapon_serial, pos_x, pos_y, pos_z, "
        "interior_code, dimension_id, expires_at"
        ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, NOW() + ($10 || ' seconds')::interval) RETURNING id",
        {ctx.realmId,
         b.get("evidence_type", "BULLET_CASING").asString(),
         suspectCharId > 0 ? std::optional<std::string>(std::to_string(suspectCharId)) : std::nullopt,
         weaponSerial > 0 ? std::optional<std::string>(std::to_string(weaponSerial)) : std::nullopt,
         std::to_string(b.get("pos_x", 0.0).asDouble()),
         std::to_string(b.get("pos_y", 0.0).asDouble()),
         std::to_string(b.get("pos_z", 0.0).asDouble()),
         b.get("interior_code", "EXT_WORLD").asString(),
         std::to_string(b.get("dimension_id", 0).asInt()),
         std::to_string(ttlSec)});

    int64_t newId = (ins.ok() && ins.rowCount() > 0) ? ins.getInt64(0, 0) : 0;
    Json::Value out;
    out["ok"] = ins.ok();
    out["id"] = static_cast<Json::Int64>(newId);
    out["insert_id"] = static_cast<Json::Int64>(newId);
    sendJson(cb, out, drogon::k201Created);
}

void CoreApiController::forensicsDelete(const drogon::HttpRequestPtr &req, std::function<void(const drogon::HttpResponsePtr &)> &&cb)
{
    Json::Value b = parseBody(req);
    core::RequestAuthContext ctx;
    if (!requireAuth(req, b, ctx, cb)) return;

    core::ScopedPgConn conn;
    int64_t evId = b.get("id", 0).asInt64();
    if (evId > 0)
    {
        (void)conn.execParams("DELETE FROM forensic_evidence WHERE id = $1 AND realm_id = $2", {std::to_string(evId), ctx.realmId});
    }
    else
    {
        (void)conn.execParams("DELETE FROM forensic_evidence WHERE realm_id = $1 AND expires_at <= NOW()", {ctx.realmId});
    }
    Json::Value out;
    out["ok"] = true;
    sendJson(cb, out);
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

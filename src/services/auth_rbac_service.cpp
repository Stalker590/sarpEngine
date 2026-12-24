#include "services/auth_rbac_service.hpp"
#include "core/config.hpp"
#include "core/db_pool.hpp"

#include <algorithm>
#include <regex>

namespace sarp::services
{

namespace
{
bool isValidUsername(const std::string &u)
{
    static const std::regex kUserRegex("^[A-Za-z0-9_]{3,32}$");
    return std::regex_match(u, kUserRegex);
}

int32_t getAdminRoleLevel(const core::ScopedPgConn &conn, int64_t accountId, bool &outIsRoot, int32_t &outRoleId)
{
    outIsRoot = false;
    outRoleId = 0;
    auto res = conn.execParams(
        "SELECT r.id, r.level, r.is_root "
        "FROM accounts a "
        "JOIN admin_roles r ON r.id = a.admin_role_id "
        "WHERE a.id = $1",
        {std::to_string(accountId)});
    if (!res.ok() || res.rowCount() == 0)
    {
        return 0;
    }
    outRoleId = res.getInt32(0, 0, 0);
    outIsRoot = res.getBool(0, 2, false);
    return res.getInt32(0, 1, 0);
}
} // namespace

Json::Value AuthRbacService::RegisterAccount(
    const std::string &username,
    const std::string &plainPassword,
    const std::string &email,
    const std::string &ipAddress,
    const std::string &hwidHash,
    const std::string &realmId)
{
    Json::Value out;
    if (!isValidUsername(username))
    {
        out["ok"] = false;
        out["error"] = "INVALID_USERNAME_FORMAT";
        return out;
    }
    if (plainPassword.size() < 6 || plainPassword.size() > 128)
    {
        out["ok"] = false;
        out["error"] = "INVALID_PASSWORD_LENGTH";
        return out;
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    // Check active IP or HWID ban
    auto banRes = conn.execParams(
        "SELECT id, ban_reason FROM accounts "
        "WHERE is_banned = TRUE AND (ban_expires_at IS NULL OR ban_expires_at > NOW()) "
        "AND (last_ip = $1 OR (last_hwid IS NOT NULL AND last_hwid != '' AND last_hwid = $2)) LIMIT 1",
        {ipAddress, hwidHash});
    if (banRes.ok() && banRes.rowCount() > 0)
    {
        out["ok"] = false;
        out["error"] = "IP_OR_HWID_BANNED";
        out["ban_reason"] = banRes.getString(0, 1);
        return out;
    }

    std::string passHash = core::HashPassword(plainPassword);
    auto insRes = conn.execParams(
        "INSERT INTO accounts (username, password_hash, email, reg_ip, last_ip, last_hwid) "
        "VALUES ($1, $2, $3, $4, $4, $5) RETURNING id",
        {username,
         passHash,
         email.empty() ? std::nullopt : std::optional<std::string>(email),
         ipAddress,
         hwidHash.empty() ? std::nullopt : std::optional<std::string>(hwidHash)});

    if (!insRes.ok() || insRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "USERNAME_ALREADY_EXISTS";
        return out;
    }

    int64_t accountId = insRes.getInt64(0, 0);
    std::string sessionToken = core::GenerateSessionToken();

    auto sessRes = conn.execParams(
        "INSERT INTO account_sessions (account_id, realm_id, session_token, ip_address, hwid_hash) "
        "VALUES ($1, $2, $3, $4, $5) RETURNING id",
        {std::to_string(accountId),
         realmId,
         sessionToken,
         ipAddress,
         hwidHash.empty() ? std::nullopt : std::optional<std::string>(hwidHash)});

    int64_t sessionId = sessRes.ok() && sessRes.rowCount() > 0 ? sessRes.getInt64(0, 0) : 0;

    core::WriteAuditLog(
        conn, realmId, std::nullopt, std::nullopt, accountId, std::nullopt,
        "ACCOUNT_REGISTER", "AUTH_SERVICE", "ACCOUNT_" + std::to_string(accountId),
        std::nullopt, 1, "Account registered from IP " + ipAddress);

    if (!tx.commit())
    {
        out["ok"] = false;
        out["error"] = "DB_COMMIT_FAILED";
        return out;
    }

    out["ok"] = true;
    out["account_id"] = static_cast<Json::Int64>(accountId);
    out["username"] = username;
    out["session_id"] = static_cast<Json::Int64>(sessionId);
    out["session_token"] = sessionToken;
    out["jwt"] = core::CreateJwtToken(accountId, 0, realmId, false);
    return out;
}

Json::Value AuthRbacService::LoginAccount(
    const std::string &username,
    const std::string &plainPassword,
    const std::string &ipAddress,
    const std::string &hwidHash,
    const std::string &realmId)
{
    Json::Value out;
    core::ScopedPgConn conn;

    // Auto-clear expired temporary bans
    (void)conn.execSimple(
        "UPDATE accounts SET is_banned = FALSE, ban_expires_at = NULL "
        "WHERE is_banned = TRUE AND ban_expires_at IS NOT NULL AND ban_expires_at <= NOW()");
    (void)conn.execSimple(
        "UPDATE admin_punishments SET is_active = FALSE "
        "WHERE is_active = TRUE AND expires_at IS NOT NULL AND expires_at <= NOW()");

    auto res = conn.execParams(
        "SELECT a.id, a.password_hash, a.is_banned, a.ban_reason, a.admin_role_id, "
        "COALESCE(r.name, 'None') AS role_name, COALESCE(r.level, 0) AS role_level, COALESCE(r.is_root, FALSE) AS is_root "
        "FROM accounts a "
        "LEFT JOIN admin_roles r ON r.id = a.admin_role_id "
        "WHERE a.username = $1",
        {username});

    if (!res.ok() || res.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ACCOUNT_NOT_FOUND";
        return out;
    }

    int64_t accountId = res.getInt64(0, 0);
    std::string storedHash = res.getString(0, 1);
    bool isBanned = res.getBool(0, 2, false);
    std::string banReason = res.getString(0, 3);
    int32_t adminRoleId = res.getInt32(0, 4, 0);
    std::string roleName = res.getString(0, 5);
    int32_t roleLevel = res.getInt32(0, 6, 0);
    bool isRoot = res.getBool(0, 7, false);

    if (isBanned)
    {
        out["ok"] = false;
        out["error"] = "ACCOUNT_BANNED";
        out["ban_reason"] = banReason;
        return out;
    }

    if (!core::VerifyPassword(plainPassword, storedHash))
    {
        out["ok"] = false;
        out["error"] = "INVALID_CREDENTIALS";
        return out;
    }

    (void)conn.execParams(
        "UPDATE accounts SET last_ip = $1, last_hwid = COALESCE($2, last_hwid), last_login_at = NOW() WHERE id = $3",
        {ipAddress,
         hwidHash.empty() ? std::nullopt : std::optional<std::string>(hwidHash),
         std::to_string(accountId)});

    std::string sessionToken = core::GenerateSessionToken();
    auto sessRes = conn.execParams(
        "INSERT INTO account_sessions (account_id, realm_id, session_token, ip_address, hwid_hash) "
        "VALUES ($1, $2, $3, $4, $5) RETURNING id",
        {std::to_string(accountId),
         realmId,
         sessionToken,
         ipAddress,
         hwidHash.empty() ? std::nullopt : std::optional<std::string>(hwidHash)});

    int64_t sessionId = (sessRes.ok() && sessRes.rowCount() > 0) ? sessRes.getInt64(0, 0) : 0;

    // Fetch characters for this account in this realm
    auto charRes = conn.execParams(
        "SELECT id, rp_name, level, role_id, citizenship, outfit_code, wanted_level, is_ck_dead "
        "FROM characters WHERE account_id = $1 AND realm_id = $2 ORDER BY id ASC",
        {std::to_string(accountId), realmId});

    Json::Value charsJson(Json::arrayValue);
    for (int i = 0; i < charRes.rowCount(); ++i)
    {
        Json::Value c;
        int32_t lvl = charRes.getInt32(i, 2, 1);
        c["char_id"] = static_cast<Json::Int64>(charRes.getInt64(i, 0));
        c["rp_name"] = charRes.getString(i, 1);
        c["level"] = lvl;
        c["age"] = 17 + lvl;
        c["role_id"] = charRes.getInt32(i, 3, 1);
        c["citizenship"] = charRes.getString(i, 4);
        c["outfit_code"] = charRes.getString(i, 5);
        c["wanted_level"] = charRes.getInt32(i, 6, 0);
        c["is_ck_dead"] = charRes.getBool(i, 7, false);
        charsJson.append(c);
    }

    out["ok"] = true;
    out["account_id"] = static_cast<Json::Int64>(accountId);
    out["username"] = username;
    out["admin_role_id"] = adminRoleId;
    out["admin_role_name"] = roleName;
    out["admin_role_level"] = roleLevel;
    out["is_root"] = isRoot;
    out["session_id"] = static_cast<Json::Int64>(sessionId);
    out["session_token"] = sessionToken;
    out["jwt"] = core::CreateJwtToken(accountId, 0, realmId, isRoot);
    out["characters"] = charsJson;
    return out;
}

Json::Value AuthRbacService::ChangePassword(
    int64_t accountId,
    const std::string &currentPassword,
    const std::string &newPassword)
{
    Json::Value out;
    if (newPassword.size() < 6 || newPassword.size() > 128)
    {
        out["ok"] = false;
        out["error"] = "INVALID_NEW_PASSWORD_LENGTH";
        return out;
    }

    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "SELECT password_hash FROM accounts WHERE id = $1",
        {std::to_string(accountId)});
    if (!res.ok() || res.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ACCOUNT_NOT_FOUND";
        return out;
    }

    if (!core::VerifyPassword(currentPassword, res.getString(0, 0)))
    {
        out["ok"] = false;
        out["error"] = "CURRENT_PASSWORD_MISMATCH";
        return out;
    }

    std::string newHash = core::HashPassword(newPassword);
    (void)conn.execParams(
        "UPDATE accounts SET password_hash = $1 WHERE id = $2",
        {newHash, std::to_string(accountId)});

    core::WriteAuditLog(
        conn, "global", std::nullopt, std::nullopt, accountId, std::nullopt,
        "PASSWORD_CHANGED", "ACCOUNT_" + std::to_string(accountId), "ACCOUNT_" + std::to_string(accountId),
        std::nullopt, 1, "Account password updated via Argon2id");

    out["ok"] = true;
    return out;
}

Json::Value AuthRbacService::DisconnectSession(int64_t sessionId, int32_t disconnectReason)
{
    Json::Value out;
    core::ScopedPgConn conn;
    (void)conn.execParams(
        "UPDATE account_sessions SET disconnected_at = NOW(), disconnect_reason = $1 WHERE id = $2",
        {std::to_string(disconnectReason), std::to_string(sessionId)});
    out["ok"] = true;
    return out;
}

bool AuthRbacService::IsRoot(int64_t adminAccountId)
{
    if (adminAccountId <= 0)
    {
        return false;
    }
    core::ScopedPgConn conn;
    bool isRoot = false;
    int32_t roleId = 0;
    (void)getAdminRoleLevel(conn, adminAccountId, isRoot, roleId);
    return isRoot;
}

bool AuthRbacService::HasPermission(int64_t adminAccountId, const std::string &permissionKey)
{
    if (adminAccountId <= 0)
    {
        return false;
    }
    core::ScopedPgConn conn;
    bool isRoot = false;
    int32_t roleId = 0;
    (void)getAdminRoleLevel(conn, adminAccountId, isRoot, roleId);
    if (isRoot)
    {
        return true; // Root-only unconditional RBAC bypass
    }
    if (roleId <= 0)
    {
        return false;
    }
    auto permRes = conn.execParams(
        "SELECT is_allowed FROM admin_role_permissions WHERE role_id = $1 AND permission_key = $2",
        {std::to_string(roleId), permissionKey});
    return permRes.ok() && permRes.rowCount() > 0 && permRes.getBool(0, 0, false);
}

Json::Value AuthRbacService::ListRoles()
{
    Json::Value out;
    core::ScopedPgConn conn;
    auto res = conn.execSimple(
        "SELECT id, name, level, is_root, is_system, chat_color_hex, COALESCE(created_by_account_id, 0) AS created_by_account_id "
        "FROM admin_roles ORDER BY level DESC, id ASC");

    Json::Value arr(Json::arrayValue);
    Json::Value flatPerms(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value r;
        int32_t roleId = res.getInt32(i, 0);
        r["id"] = roleId;
        r["name"] = res.getString(i, 1);
        r["level"] = res.getInt32(i, 2);
        r["is_root"] = res.getBool(i, 3) ? 1 : 0;
        r["is_system"] = res.getBool(i, 4) ? 1 : 0;
        r["chat_color_hex"] = res.getString(i, 5);
        r["created_by_account_id"] = static_cast<Json::Int64>(res.getInt64(i, 6));

        auto pRes = conn.execParams(
            "SELECT permission_key, is_allowed FROM admin_role_permissions WHERE role_id = $1",
            {std::to_string(roleId)});
        Json::Value perms(Json::objectValue);
        for (int j = 0; j < pRes.rowCount(); ++j)
        {
            std::string pKey = pRes.getString(j, 0);
            bool allowed = pRes.getBool(j, 1);
            perms[pKey] = allowed;
            Json::Value fp;
            fp["role_id"] = roleId;
            fp["permission_key"] = pKey;
            fp["is_allowed"] = allowed ? 1 : 0;
            flatPerms.append(fp);
        }
        r["permissions"] = perms;
        arr.append(r);
    }
    out["ok"] = true;
    out["roles"] = arr;
    out["permissions"] = flatPerms;
    return out;
}

Json::Value AuthRbacService::CreateRole(
    int64_t actorAdminAccountId,
    const std::string &roleName,
    int32_t level,
    const std::string &chatColorHex)
{
    Json::Value out;
    core::ScopedPgConn conn;

    if (!HasPermission(actorAdminAccountId, "ADMIN_PERM_MANAGE_ROLES"))
    {
        core::WriteAuditLog(
            conn, "global", std::nullopt, actorAdminAccountId, std::nullopt, std::nullopt,
            "ADMIN_DENIED", "ADMIN_" + std::to_string(actorAdminAccountId), "RBAC_ROLES",
            std::nullopt, 0, "Denied CreateRole: missing ADMIN_PERM_MANAGE_ROLES");
        out["ok"] = false;
        out["error"] = "ADMIN_DENIED";
        return out;
    }

    bool actorIsRoot = false;
    int32_t actorRoleId = 0;
    int32_t actorLevel = getAdminRoleLevel(conn, actorAdminAccountId, actorIsRoot, actorRoleId);
    int32_t clampedLevel = std::clamp(level, 1, 99);

    if (!actorIsRoot && clampedLevel >= actorLevel)
    {
        out["ok"] = false;
        out["error"] = "PRIVILEGE_ESCALATION_BLOCKED";
        return out;
    }

    auto insRes = conn.execParams(
        "INSERT INTO admin_roles (name, level, is_root, is_system, chat_color_hex, created_by_account_id) "
        "VALUES ($1, $2, FALSE, FALSE, $3, $4) RETURNING id",
        {roleName,
         std::to_string(clampedLevel),
         chatColorHex.size() == 6 ? chatColorHex : "FFFFFF",
         std::to_string(actorAdminAccountId)});

    if (!insRes.ok() || insRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ROLE_NAME_ALREADY_EXISTS";
        return out;
    }

    int32_t newRoleId = insRes.getInt32(0, 0);
    core::WriteAuditLog(
        conn, "global", std::nullopt, actorAdminAccountId, std::nullopt, std::nullopt,
        "ADMIN_ROLE_CREATE", "ADMIN_" + std::to_string(actorAdminAccountId),
        "ROLE_" + std::to_string(newRoleId), std::nullopt, clampedLevel,
        "Created custom RBAC role: " + roleName);

    out["ok"] = true;
    out["role_id"] = newRoleId;
    return out;
}

Json::Value AuthRbacService::DeleteRole(int64_t actorAdminAccountId, int32_t targetRoleId)
{
    Json::Value out;
    core::ScopedPgConn conn;

    if (!HasPermission(actorAdminAccountId, "ADMIN_PERM_MANAGE_ROLES"))
    {
        core::WriteAuditLog(
            conn, "global", std::nullopt, actorAdminAccountId, std::nullopt, std::nullopt,
            "ADMIN_DENIED", "ADMIN_" + std::to_string(actorAdminAccountId), "ROLE_" + std::to_string(targetRoleId),
            std::nullopt, 0, "Denied DeleteRole: missing ADMIN_PERM_MANAGE_ROLES");
        out["ok"] = false;
        out["error"] = "ADMIN_DENIED";
        return out;
    }

    auto roleRes = conn.execParams(
        "SELECT name, level, is_root, is_system FROM admin_roles WHERE id = $1",
        {std::to_string(targetRoleId)});
    if (!roleRes.ok() || roleRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ROLE_NOT_FOUND";
        return out;
    }

    if (roleRes.getBool(0, 2) || roleRes.getBool(0, 3))
    {
        out["ok"] = false;
        out["error"] = "CANNOT_DELETE_SYSTEM_OR_ROOT_ROLE";
        return out;
    }

    bool actorIsRoot = false;
    int32_t actorRoleId = 0;
    int32_t actorLevel = getAdminRoleLevel(conn, actorAdminAccountId, actorIsRoot, actorRoleId);
    if (!actorIsRoot && roleRes.getInt32(0, 1) >= actorLevel)
    {
        out["ok"] = false;
        out["error"] = "PRIVILEGE_ESCALATION_BLOCKED";
        return out;
    }

    (void)conn.execParams("UPDATE accounts SET admin_role_id = NULL WHERE admin_role_id = $1", {std::to_string(targetRoleId)});
    (void)conn.execParams("DELETE FROM admin_roles WHERE id = $1", {std::to_string(targetRoleId)});

    core::WriteAuditLog(
        conn, "global", std::nullopt, actorAdminAccountId, std::nullopt, std::nullopt,
        "ADMIN_ROLE_DELETE", "ADMIN_" + std::to_string(actorAdminAccountId),
        "ROLE_" + std::to_string(targetRoleId), std::nullopt, 0,
        "Deleted custom RBAC role: " + roleRes.getString(0, 0));

    out["ok"] = true;
    return out;
}

Json::Value AuthRbacService::SetRolePermission(
    int64_t actorAdminAccountId,
    int32_t targetRoleId,
    const std::string &permissionKey,
    bool isAllowed)
{
    Json::Value out;
    core::ScopedPgConn conn;

    if (!HasPermission(actorAdminAccountId, "ADMIN_PERM_MANAGE_ROLES"))
    {
        core::WriteAuditLog(
            conn, "global", std::nullopt, actorAdminAccountId, std::nullopt, std::nullopt,
            "ADMIN_DENIED", "ADMIN_" + std::to_string(actorAdminAccountId), "ROLE_" + std::to_string(targetRoleId),
            std::nullopt, 0, "Denied SetRolePermission: missing ADMIN_PERM_MANAGE_ROLES");
        out["ok"] = false;
        out["error"] = "ADMIN_DENIED";
        return out;
    }

    // Privilege escalation protection: non-Root cannot grant a permission they do not hold
    if (!HasPermission(actorAdminAccountId, permissionKey))
    {
        out["ok"] = false;
        out["error"] = "CANNOT_GRANT_UNOWNED_PERMISSION";
        return out;
    }

    auto roleRes = conn.execParams(
        "SELECT level, is_root FROM admin_roles WHERE id = $1",
        {std::to_string(targetRoleId)});
    if (!roleRes.ok() || roleRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ROLE_NOT_FOUND";
        return out;
    }
    if (roleRes.getBool(0, 1))
    {
        out["ok"] = false;
        out["error"] = "CANNOT_MUTATE_ROOT_ROLE_PERMISSIONS";
        return out;
    }

    bool actorIsRoot = false;
    int32_t actorRoleId = 0;
    int32_t actorLevel = getAdminRoleLevel(conn, actorAdminAccountId, actorIsRoot, actorRoleId);
    if (!actorIsRoot && roleRes.getInt32(0, 0) >= actorLevel)
    {
        out["ok"] = false;
        out["error"] = "PRIVILEGE_ESCALATION_BLOCKED";
        return out;
    }

    (void)conn.execParams(
        "INSERT INTO admin_role_permissions (role_id, permission_key, is_allowed) "
        "VALUES ($1, $2, $3) "
        "ON CONFLICT (role_id, permission_key) DO UPDATE SET is_allowed = EXCLUDED.is_allowed",
        {std::to_string(targetRoleId), permissionKey, isAllowed ? "TRUE" : "FALSE"});

    core::WriteAuditLog(
        conn, "global", std::nullopt, actorAdminAccountId, std::nullopt, std::nullopt,
        "ADMIN_PERM_CHANGE", "ADMIN_" + std::to_string(actorAdminAccountId),
        "ROLE_" + std::to_string(targetRoleId), std::nullopt, isAllowed ? 1 : 0,
        "Permission " + permissionKey + " set to " + (isAllowed ? "ALLOW" : "DENY"));

    out["ok"] = true;
    return out;
}

Json::Value AuthRbacService::AssignAdminRole(
    int64_t actorAdminAccountId,
    int64_t targetAccountId,
    int32_t roleId)
{
    Json::Value out;
    core::ScopedPgConn conn;

    if (!HasPermission(actorAdminAccountId, "ADMIN_PERM_MANAGE_ADMINS"))
    {
        core::WriteAuditLog(
            conn, "global", std::nullopt, actorAdminAccountId, targetAccountId, std::nullopt,
            "ADMIN_DENIED", "ADMIN_" + std::to_string(actorAdminAccountId),
            "ACCOUNT_" + std::to_string(targetAccountId), std::nullopt, 0,
            "Denied AssignAdminRole: missing ADMIN_PERM_MANAGE_ADMINS");
        out["ok"] = false;
        out["error"] = "ADMIN_DENIED";
        return out;
    }

    bool actorIsRoot = false;
    int32_t actorRoleId = 0;
    int32_t actorLevel = getAdminRoleLevel(conn, actorAdminAccountId, actorIsRoot, actorRoleId);

    bool targetIsRoot = false;
    int32_t targetCurrentRole = 0;
    int32_t targetCurrentLevel = getAdminRoleLevel(conn, targetAccountId, targetIsRoot, targetCurrentRole);

    if (targetIsRoot)
    {
        auto rootCountRes = conn.execSimple(
            "SELECT COUNT(*) FROM accounts a JOIN admin_roles r ON r.id = a.admin_role_id WHERE r.is_root = TRUE");
        if (rootCountRes.ok() && rootCountRes.getInt64(0, 0) <= 1 && roleId != targetCurrentRole)
        {
            out["ok"] = false;
            out["error"] = "CANNOT_DEMOTE_LAST_ROOT_ADMINISTRATOR";
            return out;
        }
    }

    if (!actorIsRoot && targetCurrentLevel >= actorLevel)
    {
        out["ok"] = false;
        out["error"] = "PRIVILEGE_ESCALATION_BLOCKED";
        return out;
    }

    if (roleId > 0)
    {
        auto newRoleRes = conn.execParams("SELECT level, is_root FROM admin_roles WHERE id = $1", {std::to_string(roleId)});
        if (!newRoleRes.ok() || newRoleRes.rowCount() == 0)
        {
            out["ok"] = false;
            out["error"] = "ROLE_NOT_FOUND";
            return out;
        }
        if (!actorIsRoot && (newRoleRes.getBool(0, 1) || newRoleRes.getInt32(0, 0) >= actorLevel))
        {
            out["ok"] = false;
            out["error"] = "PRIVILEGE_ESCALATION_BLOCKED";
            return out;
        }
        (void)conn.execParams(
            "UPDATE accounts SET admin_role_id = $1 WHERE id = $2",
            {std::to_string(roleId), std::to_string(targetAccountId)});
    }
    else
    {
        (void)conn.execParams(
            "UPDATE accounts SET admin_role_id = NULL WHERE id = $1",
            {std::to_string(targetAccountId)});
    }

    core::WriteAuditLog(
        conn, "global", std::nullopt, actorAdminAccountId, targetAccountId, std::nullopt,
        "ADMIN_ROLE_ASSIGN", "ADMIN_" + std::to_string(actorAdminAccountId),
        "ACCOUNT_" + std::to_string(targetAccountId), std::nullopt, roleId,
        "Assigned admin_role_id=" + std::to_string(roleId));

    out["ok"] = true;
    return out;
}

Json::Value AuthRbacService::IssuePunishment(
    int64_t actorAdminAccountId,
    int64_t targetAccountId,
    int64_t targetCharId,
    const std::string &realmId,
    const std::string &punishmentType,
    const std::string &reason,
    int64_t durationSeconds)
{
    Json::Value out;
    std::string requiredPerm = "ADMIN_PERM_PLAYER_WARN";
    if (punishmentType == "MUTE") requiredPerm = "ADMIN_PERM_PLAYER_MUTE";
    else if (punishmentType == "DEMORGAN") requiredPerm = "ADMIN_PERM_PLAYER_JAIL";
    else if (punishmentType == "BAN_TEMP" || punishmentType == "BAN_PERM") requiredPerm = "ADMIN_PERM_PLAYER_BAN";

    core::ScopedPgConn conn;
    if (!HasPermission(actorAdminAccountId, requiredPerm))
    {
        core::WriteAuditLog(
            conn, realmId, std::nullopt, actorAdminAccountId, targetAccountId,
            targetCharId > 0 ? std::optional<int64_t>(targetCharId) : std::nullopt,
            "ADMIN_DENIED", "ADMIN_" + std::to_string(actorAdminAccountId),
            "ACCOUNT_" + std::to_string(targetAccountId), std::nullopt, 0,
            "Denied IssuePunishment: missing " + requiredPerm);
        out["ok"] = false;
        out["error"] = "ADMIN_DENIED";
        return out;
    }

    core::PgTransaction tx(conn);
    std::string sql;
    std::vector<std::optional<std::string>> params;
    if (durationSeconds > 0 && punishmentType != "BAN_PERM")
    {
        sql = "INSERT INTO admin_punishments ("
              "target_account_id, target_char_id, admin_account_id, realm_id, punishment_type, reason, expires_at"
              ") VALUES ($1, $2, $3, $4, $5, $6, NOW() + ($7 || ' seconds')::interval) RETURNING id";
        params = {
            std::to_string(targetAccountId),
            targetCharId > 0 ? std::optional<std::string>(std::to_string(targetCharId)) : std::nullopt,
            std::to_string(actorAdminAccountId),
            realmId,
            punishmentType,
            reason,
            std::to_string(durationSeconds)};
    }
    else
    {
        sql = "INSERT INTO admin_punishments ("
              "target_account_id, target_char_id, admin_account_id, realm_id, punishment_type, reason, expires_at"
              ") VALUES ($1, $2, $3, $4, $5, $6, NULL) RETURNING id";
        params = {
            std::to_string(targetAccountId),
            targetCharId > 0 ? std::optional<std::string>(std::to_string(targetCharId)) : std::nullopt,
            std::to_string(actorAdminAccountId),
            realmId,
            punishmentType,
            reason};
    }

    auto pRes = conn.execParams(sql, params);
    if (!pRes.ok() || pRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "PUNISHMENT_INSERT_FAILED";
        return out;
    }

    if (punishmentType == "BAN_TEMP")
    {
        (void)conn.execParams(
            "UPDATE accounts SET is_banned = TRUE, ban_reason = $1, "
            "ban_expires_at = NOW() + ($2 || ' seconds')::interval WHERE id = $3",
            {reason, std::to_string(durationSeconds), std::to_string(targetAccountId)});
    }
    else if (punishmentType == "BAN_PERM")
    {
        (void)conn.execParams(
            "UPDATE accounts SET is_banned = TRUE, ban_reason = $1, ban_expires_at = NULL WHERE id = $2",
            {reason, std::to_string(targetAccountId)});
    }

    core::WriteAuditLog(
        conn, realmId, std::nullopt, actorAdminAccountId, targetAccountId,
        targetCharId > 0 ? std::optional<int64_t>(targetCharId) : std::nullopt,
        "ADMIN_" + punishmentType, "ADMIN_" + std::to_string(actorAdminAccountId),
        "ACCOUNT_" + std::to_string(targetAccountId), std::nullopt, durationSeconds, reason);

    tx.commit();
    out["ok"] = true;
    out["punishment_id"] = static_cast<Json::Int64>(pRes.getInt64(0, 0));
    return out;
}

Json::Value AuthRbacService::RevokePunishment(
    int64_t actorAdminAccountId,
    int64_t targetAccountId,
    const std::string &punishmentType,
    const std::string &realmId)
{
    Json::Value out;
    core::ScopedPgConn conn;

    if (!HasPermission(actorAdminAccountId, "ADMIN_PERM_PLAYER_UNBAN"))
    {
        core::WriteAuditLog(
            conn, realmId, std::nullopt, actorAdminAccountId, targetAccountId, std::nullopt,
            "ADMIN_DENIED", "ADMIN_" + std::to_string(actorAdminAccountId),
            "ACCOUNT_" + std::to_string(targetAccountId), std::nullopt, 0,
            "Denied RevokePunishment: missing ADMIN_PERM_PLAYER_UNBAN");
        out["ok"] = false;
        out["error"] = "ADMIN_DENIED";
        return out;
    }

    core::PgTransaction tx(conn);
    (void)conn.execParams(
        "UPDATE admin_punishments SET is_active = FALSE, revoked_by_account_id = $1, revoked_at = NOW() "
        "WHERE target_account_id = $2 AND punishment_type = $3 AND is_active = TRUE",
        {std::to_string(actorAdminAccountId), std::to_string(targetAccountId), punishmentType});

    if (punishmentType == "BAN_TEMP" || punishmentType == "BAN_PERM")
    {
        (void)conn.execParams(
            "UPDATE accounts SET is_banned = FALSE, ban_reason = NULL, ban_expires_at = NULL WHERE id = $1",
            {std::to_string(targetAccountId)});
    }

    core::WriteAuditLog(
        conn, realmId, std::nullopt, actorAdminAccountId, targetAccountId, std::nullopt,
        "ADMIN_REVOKE_" + punishmentType, "ADMIN_" + std::to_string(actorAdminAccountId),
        "ACCOUNT_" + std::to_string(targetAccountId), std::nullopt, 0,
        "Revoked active punishment: " + punishmentType);

    tx.commit();
    out["ok"] = true;
    return out;
}

Json::Value AuthRbacService::QueryAuditLogs(
    int64_t actorAdminAccountId,
    const std::string &realmId,
    const std::string &actionFilter,
    int32_t limit)
{
    Json::Value out;
    core::ScopedPgConn conn;

    if (!HasPermission(actorAdminAccountId, "ADMIN_PERM_VIEW_AUDIT"))
    {
        out["ok"] = false;
        out["error"] = "ADMIN_DENIED";
        return out;
    }

    int32_t clampedLimit = std::clamp(limit, 1, 200);
    core::PgResult res(nullptr);
    if (!actionFilter.empty())
    {
        res = conn.execParams(
            "SELECT id, realm_id, actor_char_id, admin_account_id, target_account_id, target_char_id, "
            "action_type, source_entity, target_entity, item_def_id, amount, details, created_at "
            "FROM audit_logs WHERE ($1 = '' OR realm_id = $1) AND action_type = $2 "
            "ORDER BY created_at DESC LIMIT $3",
            {realmId, actionFilter, std::to_string(clampedLimit)});
    }
    else
    {
        res = conn.execParams(
            "SELECT id, realm_id, actor_char_id, admin_account_id, target_account_id, target_char_id, "
            "action_type, source_entity, target_entity, item_def_id, amount, details, created_at "
            "FROM audit_logs WHERE ($1 = '' OR realm_id = $1) "
            "ORDER BY created_at DESC LIMIT $2",
            {realmId, std::to_string(clampedLimit)});
    }

    Json::Value logs(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value entry;
        entry["id"] = static_cast<Json::Int64>(res.getInt64(i, 0));
        entry["realm_id"] = res.getString(i, 1);
        entry["actor_char_id"] = static_cast<Json::Int64>(res.getInt64(i, 2));
        entry["admin_account_id"] = static_cast<Json::Int64>(res.getInt64(i, 3));
        entry["target_account_id"] = static_cast<Json::Int64>(res.getInt64(i, 4));
        entry["target_char_id"] = static_cast<Json::Int64>(res.getInt64(i, 5));
        entry["action_type"] = res.getString(i, 6);
        entry["source_entity"] = res.getString(i, 7);
        entry["target_entity"] = res.getString(i, 8);
        entry["item_def_id"] = res.getInt32(i, 9);
        entry["amount"] = static_cast<Json::Int64>(res.getInt64(i, 10));
        entry["details"] = res.getString(i, 11);
        entry["created_at"] = res.getString(i, 12);
        logs.append(entry);
    }

    out["ok"] = true;
    out["logs"] = logs;
    return out;
}

} // namespace sarp::services

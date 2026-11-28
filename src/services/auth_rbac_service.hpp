#pragma once

#include <json/json.h>

#include <cstdint>
#include <string>

namespace sarp::services
{

class AuthRbacService
{
public:
    static Json::Value RegisterAccount(
        const std::string &username,
        const std::string &plainPassword,
        const std::string &email,
        const std::string &ipAddress,
        const std::string &hwidHash,
        const std::string &realmId);

    static Json::Value LoginAccount(
        const std::string &username,
        const std::string &plainPassword,
        const std::string &ipAddress,
        const std::string &hwidHash,
        const std::string &realmId);

    static Json::Value ChangePassword(
        int64_t accountId,
        const std::string &currentPassword,
        const std::string &newPassword);

    static Json::Value DisconnectSession(
        int64_t sessionId,
        int32_t disconnectReason);

    static bool HasPermission(
        int64_t adminAccountId,
        const std::string &permissionKey);

    static bool IsRoot(int64_t adminAccountId);

    static Json::Value ListRoles();

    static Json::Value CreateRole(
        int64_t actorAdminAccountId,
        const std::string &roleName,
        int32_t level,
        const std::string &chatColorHex);

    static Json::Value DeleteRole(
        int64_t actorAdminAccountId,
        int32_t targetRoleId);

    static Json::Value SetRolePermission(
        int64_t actorAdminAccountId,
        int32_t targetRoleId,
        const std::string &permissionKey,
        bool isAllowed);

    static Json::Value AssignAdminRole(
        int64_t actorAdminAccountId,
        int64_t targetAccountId,
        int32_t roleId);

    static Json::Value IssuePunishment(
        int64_t actorAdminAccountId,
        int64_t targetAccountId,
        int64_t targetCharId,
        const std::string &realmId,
        const std::string &punishmentType,
        const std::string &reason,
        int64_t durationSeconds);

    static Json::Value RevokePunishment(
        int64_t actorAdminAccountId,
        int64_t targetAccountId,
        const std::string &punishmentType,
        const std::string &realmId);

    static Json::Value QueryAuditLogs(
        int64_t actorAdminAccountId,
        const std::string &realmId,
        const std::string &actionFilter,
        int32_t limit);
};

} // namespace sarp::services

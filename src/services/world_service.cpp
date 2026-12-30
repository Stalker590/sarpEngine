#include "services/world_service.hpp"
#include "core/config.hpp"
#include "core/db_pool.hpp"
#include "domain/models.hpp"
#include "domain/role_registry.hpp"
#include "services/auth_rbac_service.hpp"
#include "services/storage_service.hpp"

#include <algorithm>
#include <cmath>

namespace sarp::services
{

Json::Value WorldService::DepositCashToAtm(
    const std::string &realmId,
    int64_t charId,
    int64_t cashItemInstanceId,
    int32_t amountUsd)
{
    Json::Value out;
    if (amountUsd <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_DEPOSIT_AMOUNT";
        return out;
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT role_id, citizenship, layer1_storage_id, bank_debt_usd "
        "FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }

    int32_t roleId = cRes.getInt32(0, 0, 1);
    std::string citizenship = cRes.getString(0, 1);
    int64_t layer1Id = cRes.getInt64(0, 2);
    int64_t bankDebt = cRes.getInt64(0, 3);

    // Role #23 The Doomsday Cultist and undocumented IMMIGRANTs cannot use bank accounts
    if (citizenship != "CITIZEN" || roleId == 23)
    {
        out["ok"] = false;
        out["error"] = "BANKING_PROHIBITED_FOR_CITIZENSHIP_OR_ROLE";
        return out;
    }

    auto itemRes = conn.execParams(
        "SELECT amount, meta FROM storage_items "
        "WHERE id = $1 AND storage_id = $2 AND item_def_id = 73 FOR UPDATE",
        {std::to_string(cashItemInstanceId), std::to_string(layer1Id)});
    if (!itemRes.ok() || itemRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CASH_BUNDLE_NOT_FOUND_IN_LAYER1";
        return out;
    }

    int32_t stackAmount = itemRes.getInt32(0, 0);
    Json::Value meta = core::ParseJsonOrDefault(itemRes.getString(0, 1));
    std::string currency = meta.get("currency", "USD").asString();
    bool isDirty = meta.get("is_dirty", false).asBool();

    if (currency != "USD")
    {
        out["ok"] = false;
        out["error"] = "ATM_ACCEPTS_USD_LEGAL_TENDER_ONLY";
        return out;
    }
    if (isDirty)
    {
        out["ok"] = false;
        out["error"] = "DIRTY_CASH_REJECTED_BY_ATM_LAUNDERING_REQUIRED";
        return out;
    }
    if (amountUsd > stackAmount)
    {
        out["ok"] = false;
        out["error"] = "INSUFFICIENT_CASH_IN_BUNDLE";
        return out;
    }

    auto bRes = conn.execParams(
        "SELECT id, balance_usd, is_frozen FROM bank_accounts "
        "WHERE owner_char_id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!bRes.ok() || bRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "BANK_ACCOUNT_NOT_FOUND";
        return out;
    }
    if (bRes.getBool(0, 2, false))
    {
        out["ok"] = false;
        out["error"] = "BANK_ACCOUNT_FROZEN_BY_FEDERAL_ORDER";
        return out;
    }

    int32_t bankId = bRes.getInt32(0, 0);

    if (amountUsd == stackAmount)
    {
        (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(cashItemInstanceId)});
    }
    else
    {
        (void)conn.execParams(
            "UPDATE storage_items SET amount = amount - $1 WHERE id = $2",
            {std::to_string(amountUsd), std::to_string(cashItemInstanceId)});
    }

    // Role #18 The Smuggler Pilot: 15% of legal income is automatically garnished until bank debt is repaid
    int64_t garnishedUsd = 0;
    int64_t netCreditedUsd = amountUsd;
    if (bankDebt > 0)
    {
        garnishedUsd = std::min<int64_t>(bankDebt, (static_cast<int64_t>(amountUsd) * 15) / 100);
        bankDebt -= garnishedUsd;
        netCreditedUsd -= garnishedUsd;
        (void)conn.execParams(
            "UPDATE characters SET bank_debt_usd = $1 WHERE id = $2",
            {std::to_string(bankDebt), std::to_string(charId)});
    }

    auto upBank = conn.execParams(
        "UPDATE bank_accounts SET balance_usd = balance_usd + $1 WHERE id = $2 RETURNING balance_usd",
        {std::to_string(netCreditedUsd), std::to_string(bankId)});

    core::WriteAuditLog(
        conn, realmId, charId, std::nullopt, std::nullopt, charId,
        "ATM_DEPOSIT", "CHAR_" + std::to_string(charId), "BANK_" + std::to_string(bankId),
        73, netCreditedUsd, "Deposited clean USD cash into bank account");

    tx.commit();
    out["ok"] = true;
    out["deposited_usd"] = static_cast<Json::Int64>(netCreditedUsd);
    out["debt_garnished_usd"] = static_cast<Json::Int64>(garnishedUsd);
    out["new_balance_usd"] = static_cast<Json::Int64>(upBank.getInt64(0, 0));
    return out;
}

Json::Value WorldService::WithdrawCashFromAtm(
    const std::string &realmId,
    int64_t charId,
    int32_t amountUsd)
{
    Json::Value out;
    if (amountUsd <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_WITHDRAW_AMOUNT";
        return out;
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT layer1_storage_id FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }
    int64_t layer1Id = cRes.getInt64(0, 0);

    auto bRes = conn.execParams(
        "SELECT id, balance_usd, is_frozen FROM bank_accounts "
        "WHERE owner_char_id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!bRes.ok() || bRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "BANK_ACCOUNT_NOT_FOUND";
        return out;
    }
    if (bRes.getBool(0, 2, false))
    {
        out["ok"] = false;
        out["error"] = "BANK_ACCOUNT_FROZEN";
        return out;
    }
    int32_t bankId = bRes.getInt32(0, 0);
    int64_t balanceUsd = bRes.getInt64(0, 1);
    if (balanceUsd < amountUsd)
    {
        out["ok"] = false;
        out["error"] = "INSUFFICIENT_BANK_BALANCE";
        return out;
    }

    Json::Value cashMeta;
    cashMeta["currency"] = "USD";
    cashMeta["is_dirty"] = false;
    Json::Value grantRes = StorageService::GiveItemInTx(
        conn, realmId, layer1Id, "CURR_CASH_BUNDLE", amountUsd, 0, 100.0, cashMeta, charId);
    if (!grantRes["ok"].asBool())
    {
        return grantRes;
    }

    (void)conn.execParams(
        "UPDATE bank_accounts SET balance_usd = balance_usd - $1 WHERE id = $2",
        {std::to_string(amountUsd), std::to_string(bankId)});

    core::WriteAuditLog(
        conn, realmId, charId, std::nullopt, std::nullopt, charId,
        "ATM_WITHDRAW", "BANK_" + std::to_string(bankId), "CHAR_" + std::to_string(charId),
        73, amountUsd, "Withdrew physical USD cash bundle");

    tx.commit();
    out["ok"] = true;
    out["withdrawn_usd"] = amountUsd;
    out["new_balance_usd"] = static_cast<Json::Int64>(balanceUsd - amountUsd);
    return out;
}

Json::Value WorldService::WireTransferUsd(
    const std::string &realmId,
    int64_t senderCharId,
    const std::string &targetIban,
    int64_t amountUsd)
{
    Json::Value out;
    if (amountUsd <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_WIRE_AMOUNT";
        return out;
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto sRes = conn.execParams(
        "SELECT b.id, b.iban, b.balance_usd, b.is_frozen, c.role_id "
        "FROM bank_accounts b JOIN characters c ON c.id = b.owner_char_id "
        "WHERE b.owner_char_id = $1 AND b.realm_id = $2 FOR UPDATE",
        {std::to_string(senderCharId), realmId});
    if (!sRes.ok() || sRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "SENDER_BANK_ACCOUNT_NOT_FOUND";
        return out;
    }
    if (sRes.getBool(0, 3, false))
    {
        out["ok"] = false;
        out["error"] = "SENDER_ACCOUNT_FROZEN";
        return out;
    }

    int32_t senderBankId = sRes.getInt32(0, 0);
    int64_t senderBal = sRes.getInt64(0, 2);
    int32_t senderRoleId = sRes.getInt32(0, 4, 1);

    // 1% wire fee (-20% discount for Role #5 The Average Joe)
    int64_t feeUsd = std::max<int64_t>(1, amountUsd / 100LL);
    if (senderRoleId == 5)
    {
        feeUsd = (feeUsd * 80LL) / 100LL;
    }

    if (senderBal < amountUsd + feeUsd)
    {
        out["ok"] = false;
        out["error"] = "INSUFFICIENT_FUNDS_FOR_WIRE_AND_FEE";
        return out;
    }

    auto tRes = conn.execParams(
        "SELECT id, owner_char_id, is_frozen FROM bank_accounts WHERE iban = $1 AND realm_id = $2 FOR UPDATE",
        {targetIban, realmId});
    if (!tRes.ok() || tRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "TARGET_IBAN_NOT_FOUND";
        return out;
    }
    if (tRes.getBool(0, 2, false))
    {
        out["ok"] = false;
        out["error"] = "TARGET_ACCOUNT_FROZEN";
        return out;
    }
    int32_t targetBankId = tRes.getInt32(0, 0);
    int64_t targetCharId = tRes.getInt64(0, 1);

    (void)conn.execParams(
        "UPDATE bank_accounts SET balance_usd = balance_usd - $1 WHERE id = $2",
        {std::to_string(amountUsd + feeUsd), std::to_string(senderBankId)});
    (void)conn.execParams(
        "UPDATE bank_accounts SET balance_usd = balance_usd + $1 WHERE id = $2",
        {std::to_string(amountUsd), std::to_string(targetBankId)});
    (void)conn.execParams(
        "UPDATE organizations SET bank_balance_usd = bank_balance_usd + $1 "
        "WHERE realm_id = $2 AND code_name = 'ORG_GOVERNMENT'",
        {std::to_string(feeUsd), realmId});

    core::WriteAuditLog(
        conn, realmId, senderCharId, std::nullopt, std::nullopt, targetCharId,
        "BANK_WIRE", sRes.getString(0, 1), targetIban,
        std::nullopt, amountUsd, "IBAN wire transfer (fee=$" + std::to_string(feeUsd) + ")");

    tx.commit();
    out["ok"] = true;
    out["transferred_usd"] = static_cast<Json::Int64>(amountUsd);
    out["fee_usd"] = static_cast<Json::Int64>(feeUsd);
    return out;
}

Json::Value WorldService::LaunderDirtyCash(
    const std::string &realmId,
    int64_t actorCharId,
    int32_t enterpriseId,
    int64_t dirtyCashInstanceId,
    int32_t amountUsd,
    int32_t taxRatePercent)
{
    Json::Value out;
    int32_t clampedTaxPct = std::clamp(taxRatePercent, 15, 25);
    if (amountUsd <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_LAUNDER_AMOUNT";
        return out;
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto entRes = conn.execParams(
        "SELECT name, enterprise_type, is_registered FROM enterprises WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(enterpriseId), realmId});
    if (!entRes.ok() || entRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ENTERPRISE_NOT_FOUND";
        return out;
    }
    if (!entRes.getBool(0, 2, true))
    {
        out["ok"] = false;
        out["error"] = "LAUNDERING_REQUIRES_STATE_REGISTERED_LEGAL_ENTERPRISE";
        return out;
    }

    auto cRes = conn.execParams(
        "SELECT layer1_storage_id FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(actorCharId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }
    int64_t layer1Id = cRes.getInt64(0, 0);

    auto cashRes = conn.execParams(
        "SELECT amount, meta FROM storage_items WHERE id = $1 AND storage_id = $2 AND item_def_id = 73 FOR UPDATE",
        {std::to_string(dirtyCashInstanceId), std::to_string(layer1Id)});
    if (!cashRes.ok() || cashRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "DIRTY_CASH_BUNDLE_NOT_FOUND";
        return out;
    }
    int32_t bundleAmt = cashRes.getInt32(0, 0);
    Json::Value meta = core::ParseJsonOrDefault(cashRes.getString(0, 1));
    if (!meta.get("is_dirty", false).asBool() || bundleAmt < amountUsd)
    {
        out["ok"] = false;
        out["error"] = "CASH_NOT_DIRTY_OR_INSUFFICIENT_AMOUNT";
        return out;
    }

    auto bankRes = conn.execParams(
        "SELECT id, is_frozen FROM bank_accounts WHERE owner_char_id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(actorCharId), realmId});
    if (!bankRes.ok() || bankRes.rowCount() == 0 || bankRes.getBool(0, 1, false))
    {
        out["ok"] = false;
        out["error"] = "ACTIVE_UNFROZEN_BANK_ACCOUNT_REQUIRED";
        return out;
    }
    int32_t bankId = bankRes.getInt32(0, 0);

    if (amountUsd == bundleAmt)
    {
        (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(dirtyCashInstanceId)});
    }
    else
    {
        (void)conn.execParams(
            "UPDATE storage_items SET amount = amount - $1 WHERE id = $2",
            {std::to_string(amountUsd), std::to_string(dirtyCashInstanceId)});
    }

    int64_t corporateTaxUsd = (static_cast<int64_t>(amountUsd) * clampedTaxPct) / 100LL;
    int64_t cleanNetUsd = static_cast<int64_t>(amountUsd) - corporateTaxUsd;

    (void)conn.execParams(
        "UPDATE bank_accounts SET balance_usd = balance_usd + $1 WHERE id = $2",
        {std::to_string(cleanNetUsd), std::to_string(bankId)});
    (void)conn.execParams(
        "UPDATE organizations SET bank_balance_usd = bank_balance_usd + $1 "
        "WHERE realm_id = $2 AND code_name = 'ORG_GOVERNMENT'",
        {std::to_string(corporateTaxUsd), realmId});

    // Check daily laundering turnover for this enterprise (> 3x state average = $150,000 USD triggers FBI anomaly alert)
    auto dailyRes = conn.execParams(
        "SELECT COALESCE(SUM(amount), 0) FROM audit_logs "
        "WHERE realm_id = $1 AND action_type = 'CASH_LAUNDER' AND source_entity = $2 "
        "AND created_at >= NOW() - INTERVAL '24 hours'",
        {realmId, "ENTERPRISE_" + std::to_string(enterpriseId)});
    int64_t dailyTotal = (dailyRes.ok() ? dailyRes.getInt64(0, 0, 0) : 0) + amountUsd;
    bool fbiAlertTriggered = (dailyTotal > 150000);

    core::WriteAuditLog(
        conn, realmId, actorCharId, std::nullopt, std::nullopt, actorCharId,
        "CASH_LAUNDER", "ENTERPRISE_" + std::to_string(enterpriseId),
        "BANK_" + std::to_string(bankId), 73, amountUsd,
        "Laundered $" + std::to_string(amountUsd) + " dirty cash -> $" + std::to_string(cleanNetUsd) +
        " clean (Tax: " + std::to_string(clampedTaxPct) + "%)");

    if (fbiAlertTriggered)
    {
        core::WriteAuditLog(
            conn, realmId, actorCharId, std::nullopt, std::nullopt, actorCharId,
            "FBI_FINANCIAL_ANOMALY_ALERT", "ENTERPRISE_" + std::to_string(enterpriseId),
            "ORG_FBI_TREASURY", 73, dailyTotal,
            "ALERT: 24h turnover ($" + std::to_string(dailyTotal) + ") exceeded 3x state average at " + entRes.getString(0, 0));
    }

    tx.commit();
    out["ok"] = true;
    out["gross_dirty_usd"] = amountUsd;
    out["corporate_tax_usd"] = static_cast<Json::Int64>(corporateTaxUsd);
    out["clean_credited_usd"] = static_cast<Json::Int64>(cleanNetUsd);
    out["fbi_anomaly_alert_triggered"] = fbiAlertTriggered;
    return out;
}

Json::Value WorldService::ListOrganizations(const std::string &realmId)
{
    Json::Value out;
    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "SELECT id, code_name, name, tag, legal_status, is_permanent, charter_flags, "
        "vault_storage_id, bank_balance_usd, is_bank_frozen, radio_freq, "
        "hq_x, hq_y, hq_z, vault_x, vault_y, vault_z, vault_interior_code, vault_dimension, "
        "armory_x, armory_y, armory_z, armory_interior_code, armory_dimension "
        "FROM organizations WHERE realm_id = $1 ORDER BY id ASC",
        {realmId});

    Json::Value orgs(Json::arrayValue);
    for (int i = 0; i < res.rowCount(); ++i)
    {
        Json::Value o;
        o["id"] = res.getInt32(i, 0);
        o["code_name"] = res.getString(i, 1);
        o["name"] = res.getString(i, 2);
        o["tag"] = res.getString(i, 3);
        o["legal_status"] = res.getString(i, 4);
        o["is_permanent"] = res.getBool(i, 5) ? 1 : 0;
        o["charter_flags"] = res.getInt32(i, 6);
        o["vault_storage_id"] = static_cast<Json::Int64>(res.getInt64(i, 7));
        o["bank_balance_usd"] = static_cast<Json::Int64>(res.getInt64(i, 8));
        o["is_bank_frozen"] = res.getBool(i, 9) ? 1 : 0;
        o["radio_freq"] = res.getInt32(i, 10);
        o["hq_x"] = res.getDouble(i, 11);
        o["hq_y"] = res.getDouble(i, 12);
        o["hq_z"] = res.getDouble(i, 13);
        o["vault_x"] = res.getDouble(i, 14);
        o["vault_y"] = res.getDouble(i, 15);
        o["vault_z"] = res.getDouble(i, 16);
        o["vault_interior_code"] = res.getString(i, 17);
        o["vault_dimension"] = res.getInt32(i, 18);
        o["armory_x"] = res.getDouble(i, 19);
        o["armory_y"] = res.getDouble(i, 20);
        o["armory_z"] = res.getDouble(i, 21);
        o["armory_interior_code"] = res.getString(i, 22);
        o["armory_dimension"] = res.getInt32(i, 23);
        o["hq"]["x"] = res.getDouble(i, 11);
        o["hq"]["y"] = res.getDouble(i, 12);
        o["hq"]["z"] = res.getDouble(i, 13);
        o["vault_point"]["x"] = res.getDouble(i, 14);
        o["vault_point"]["y"] = res.getDouble(i, 15);
        o["vault_point"]["z"] = res.getDouble(i, 16);
        o["vault_point"]["interior_code"] = res.getString(i, 17);
        o["vault_point"]["dimension_id"] = res.getInt32(i, 18);
        o["armory_point"]["x"] = res.getDouble(i, 19);
        o["armory_point"]["y"] = res.getDouble(i, 20);
        o["armory_point"]["z"] = res.getDouble(i, 21);
        o["armory_point"]["interior_code"] = res.getString(i, 22);
        o["armory_point"]["dimension_id"] = res.getInt32(i, 23);
        orgs.append(o);
    }

    auto rRes = conn.execParams(
        "SELECT r.id, r.org_id, r.rank_order, r.title, r.salary_usd, r.permissions_mask "
        "FROM organization_ranks r JOIN organizations o ON o.id = r.org_id "
        "WHERE o.realm_id = $1 ORDER BY r.org_id ASC, r.rank_order ASC",
        {realmId});
    Json::Value ranks(Json::arrayValue);
    for (int i = 0; i < rRes.rowCount(); ++i)
    {
        Json::Value rk;
        rk["id"] = rRes.getInt32(i, 0);
        rk["org_id"] = rRes.getInt32(i, 1);
        rk["rank_order"] = rRes.getInt32(i, 2);
        rk["rank_index"] = rRes.getInt32(i, 2);
        rk["title"] = rRes.getString(i, 3);
        rk["salary_usd"] = rRes.getInt32(i, 4);
        rk["permissions_mask"] = static_cast<Json::Int64>(rRes.getInt64(i, 5));
        ranks.append(rk);
    }

    auto maxRes = conn.execSimple(
        "SELECT (SELECT COALESCE(MAX(id), 0) FROM organizations), "
        "(SELECT COALESCE(MAX(id), 0) FROM organization_ranks)");
    int32_t maxOrgId = (maxRes.ok() && maxRes.rowCount() > 0) ? maxRes.getInt32(0, 0) : 0;
    int32_t maxRankId = (maxRes.ok() && maxRes.rowCount() > 0) ? maxRes.getInt32(0, 1) : 0;

    out["ok"] = true;
    out["realm_id"] = realmId;
    out["max_org_id"] = maxOrgId;
    out["max_rank_id"] = maxRankId;
    out["organizations"] = orgs;
    out["rows"] = orgs;
    out["ranks"] = ranks;
    return out;
}

Json::Value WorldService::SetOrganizationPoint(
    const std::string &realmId,
    int64_t actorCharId,
    int32_t orgId,
    const std::string &pointType,
    double posX,
    double posY,
    double posZ,
    const std::string &interiorCode,
    int32_t dimensionId)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto permRes = conn.execParams(
        "SELECT r.permissions_mask, o.vault_storage_id "
        "FROM characters c "
        "JOIN organizations o ON o.id = c.org_id "
        "JOIN organization_ranks r ON r.id = c.org_rank_id "
        "WHERE c.id = $1 AND c.realm_id = $2 AND o.id = $3",
        {std::to_string(actorCharId), realmId, std::to_string(orgId)});
    if (!permRes.ok() || permRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "NOT_ORGANIZATION_MEMBER";
        return out;
    }

    uint64_t mask = static_cast<uint64_t>(permRes.getInt64(0, 0, 0));
    int64_t vaultStorageId = permRes.getInt64(0, 1);
    if ((mask & domain::ORG_PERM_MANAGE_POINTS) == 0)
    {
        out["ok"] = false;
        out["error"] = "ORG_PERM_MANAGE_POINTS_REQUIRED";
        return out;
    }

    if (pointType == "VAULT")
    {
        (void)conn.execParams(
            "UPDATE organizations SET vault_x = $1, vault_y = $2, vault_z = $3, "
            "vault_interior_code = $4, vault_dimension = $5 WHERE id = $6",
            {std::to_string(posX),
             std::to_string(posY),
             std::to_string(posZ),
             interiorCode,
             std::to_string(dimensionId),
             std::to_string(orgId)});
        (void)conn.execParams(
            "UPDATE storages SET pos_x = $1, pos_y = $2, pos_z = $3, interior_code = $4, dimension_id = $5 WHERE id = $6",
            {std::to_string(posX),
             std::to_string(posY),
             std::to_string(posZ),
             interiorCode,
             std::to_string(dimensionId),
             std::to_string(vaultStorageId)});
    }
    else if (pointType == "ARMORY")
    {
        (void)conn.execParams(
            "UPDATE organizations SET armory_x = $1, armory_y = $2, armory_z = $3, "
            "armory_interior_code = $4, armory_dimension = $5 WHERE id = $6",
            {std::to_string(posX),
             std::to_string(posY),
             std::to_string(posZ),
             interiorCode,
             std::to_string(dimensionId),
             std::to_string(orgId)});
    }
    else
    {
        out["ok"] = false;
        out["error"] = "INVALID_POINT_TYPE_USE_VAULT_OR_ARMORY";
        return out;
    }

    core::WriteAuditLog(
        conn, realmId, actorCharId, std::nullopt, std::nullopt, actorCharId,
        "ORG_SET_POINT", "CHAR_" + std::to_string(actorCharId),
        "ORG_" + std::to_string(orgId), std::nullopt, 1,
        "Relocated organization " + pointType + " marker");

    tx.commit();
    out["ok"] = true;
    out["org_id"] = orgId;
    out["point_type"] = pointType;
    return out;
}

Json::Value WorldService::RequisitionFromArmory(
    const std::string &realmId,
    int64_t memberCharId,
    int32_t orgId,
    int64_t vaultItemInstanceId,
    int32_t amount)
{
    Json::Value out;
    int64_t vaultStorageId = 0;
    int64_t memberLayer1Id = 0;
    {
        core::ScopedPgConn conn;
        auto res = conn.execParams(
            "SELECT c.layer1_storage_id, o.vault_storage_id, r.permissions_mask "
            "FROM characters c "
            "JOIN organizations o ON o.id = c.org_id "
            "JOIN organization_ranks r ON r.id = c.org_rank_id "
            "WHERE c.id = $1 AND c.realm_id = $2 AND o.id = $3",
            {std::to_string(memberCharId), realmId, std::to_string(orgId)});
        if (!res.ok() || res.rowCount() == 0)
        {
            out["ok"] = false;
            out["error"] = "NOT_ORGANIZATION_MEMBER";
            return out;
        }
        uint64_t mask = static_cast<uint64_t>(res.getInt64(0, 2, 0));
        if ((mask & domain::ORG_PERM_ARMORY) == 0)
        {
            out["ok"] = false;
            out["error"] = "ORG_PERM_ARMORY_REQUIRED";
            return out;
        }
        memberLayer1Id = res.getInt64(0, 0);
        vaultStorageId = res.getInt64(0, 1);
    }

    // Zero-Faucet Armory Requisition: transfers directly from organization's physical vault_storage_id!
    return StorageService::TransferItem(
        realmId, memberCharId, vaultStorageId, vaultItemInstanceId, memberLayer1Id, amount);
}

Json::Value WorldService::BreachOrganizationVault(
    const std::string &realmId,
    int64_t raiderCharId,
    int32_t targetOrgId)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT c.layer1_storage_id, s.safe_cracking, s.demolitions "
        "FROM characters c JOIN character_skills s ON s.char_id = c.id "
        "WHERE c.id = $1 AND c.realm_id = $2 FOR UPDATE",
        {std::to_string(raiderCharId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "RAIDER_NOT_FOUND";
        return out;
    }
    int64_t layer1Id = cRes.getInt64(0, 0);
    int32_t safeCracking = cRes.getInt32(0, 1, 0);
    int32_t demolitions = cRes.getInt32(0, 2, 0);

    auto orgRes = conn.execParams(
        "SELECT vault_storage_id, name FROM organizations WHERE id = $1 AND realm_id = $2",
        {std::to_string(targetOrgId), realmId});
    if (!orgRes.ok() || orgRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "TARGET_ORGANIZATION_NOT_FOUND";
        return out;
    }
    int64_t vaultId = orgRes.getInt64(0, 0);

    // Requires either Satchel Charge (with demolitions >= 400) or Lockpick Set (with safe_cracking >= 600)
    auto satRes = conn.execParams(
        "SELECT si.id, si.amount FROM storage_items si JOIN item_definitions d ON d.id = si.item_def_id "
        "WHERE si.storage_id = $1 AND d.code_name = 'HEAVY_SATCHEL_CHARGE' LIMIT 1 FOR UPDATE",
        {std::to_string(layer1Id)});

    std::string breachMethod;
    if (satRes.ok() && satRes.rowCount() > 0 && demolitions >= 400)
    {
        int64_t satId = satRes.getInt64(0, 0);
        if (satRes.getInt32(0, 1) <= 1)
        {
            (void)conn.execParams("DELETE FROM storage_items WHERE id = $1", {std::to_string(satId)});
        }
        else
        {
            (void)conn.execParams("UPDATE storage_items SET amount = amount - 1 WHERE id = $1", {std::to_string(satId)});
        }
        breachMethod = "EXPLOSIVE_SATCHEL_BREACH";
    }
    else if (safeCracking >= 600)
    {
        breachMethod = "SAFE_CRACKING_BREACH";
    }
    else
    {
        out["ok"] = false;
        out["error"] = "VAULT_BREACH_REQUIRES_SATCHEL_CHARGE_DEMOLITIONS_400_OR_SAFE_CRACKING_600";
        return out;
    }

    (void)conn.execParams("UPDATE storages SET is_locked = FALSE WHERE id = $1", {std::to_string(vaultId)});

    core::WriteAuditLog(
        conn, realmId, raiderCharId, std::nullopt, std::nullopt, std::nullopt,
        "VAULT_BREACH", "CHAR_" + std::to_string(raiderCharId),
        "ORG_VAULT_" + std::to_string(vaultId), std::nullopt, 1,
        "Breached vault of " + orgRes.getString(0, 1) + " via " + breachMethod);

    tx.commit();
    out["ok"] = true;
    out["vault_storage_id"] = static_cast<Json::Int64>(vaultId);
    out["breach_method"] = breachMethod;
    out["is_locked"] = false;
    return out;
}

Json::Value WorldService::ModifyWantedLevel(
    const std::string &realmId,
    int64_t officerCharId,
    int64_t suspectCharId,
    int32_t delta,
    bool isIllegalArmsCharge,
    const std::string &reason)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT role_id, wanted_level FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(suspectCharId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "SUSPECT_NOT_FOUND";
        return out;
    }
    int32_t roleId = cRes.getInt32(0, 0, 1);
    int32_t currentWanted = cRes.getInt32(0, 1, 0);

    int32_t effectiveDelta = delta;
    // Role #16 The Gunrunner receives double sentence for illegal firearms possession
    if (roleId == 16 && isIllegalArmsCharge && effectiveDelta > 0)
    {
        effectiveDelta *= 2;
    }

    int32_t newWanted = std::clamp(currentWanted + effectiveDelta, 0, 100);

    // Role #25 The Spoiled Trust-Fund Kid: wanted levels up to Level 10 are cut in half
    if (roleId == 25 && effectiveDelta > 0 && newWanted <= 10)
    {
        newWanted = std::max(1, newWanted / 2);
    }

    (void)conn.execParams(
        "UPDATE characters SET wanted_level = $1 WHERE id = $2",
        {std::to_string(newWanted), std::to_string(suspectCharId)});

    core::WriteAuditLog(
        conn, realmId,
        officerCharId > 0 ? std::optional<int64_t>(officerCharId) : std::nullopt,
        std::nullopt, std::nullopt, suspectCharId,
        "WANTED_MODIFY", "JUSTICE", "CHAR_" + std::to_string(suspectCharId),
        std::nullopt, newWanted, "Wanted changed to " + std::to_string(newWanted) + ": " + reason);

    tx.commit();
    out["ok"] = true;
    out["suspect_char_id"] = static_cast<Json::Int64>(suspectCharId);
    out["previous_wanted_level"] = currentWanted;
    out["new_wanted_level"] = newWanted;
    return out;
}

Json::Value WorldService::ArrestCharacter(
    const std::string &realmId,
    int64_t officerCharId,
    int64_t suspectCharId)
{
    return ArrestCharacterToKpz(realmId, officerCharId, suspectCharId, 1, -1);
}

Json::Value WorldService::ArrestCharacterToKpz(
    const std::string &realmId,
    int64_t officerCharId,
    int64_t suspectCharId,
    int32_t kpzFacilityId,
    int32_t wantedLevelOverride)
{
    Json::Value out;
    if (suspectCharId <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_SUSPECT_CHAR_ID";
        return out;
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    if (officerCharId > 0)
    {
        auto offRes = conn.execParams(
            "SELECT COALESCE(o.code_name, ''), COALESCE(o.charter_flags, 0) "
            "FROM characters c LEFT JOIN organizations o ON o.id = c.org_id "
            "WHERE c.id = $1 AND c.realm_id = $2",
            {std::to_string(officerCharId), realmId});
        if (!offRes.ok() || offRes.rowCount() == 0)
        {
            out["ok"] = false;
            out["error"] = "OFFICER_NOT_FOUND";
            return out;
        }
        std::string orgCode = offRes.getString(0, 0);
        bool isLeoOrg = (orgCode == "ORG_LSPD" || orgCode == "ORG_SFPD" || orgCode == "ORG_LVPD" ||
                         orgCode == "ORG_SASD" || orgCode == "ORG_FBI");
        if (!isLeoOrg)
        {
            out["ok"] = false;
            out["error"] = "OFFICER_NOT_LAW_ENFORCEMENT";
            return out;
        }
    }

    auto cRes = conn.execParams(
        "SELECT wanted_level, account_id FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(suspectCharId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "SUSPECT_NOT_FOUND";
        return out;
    }

    int32_t dbWanted = cRes.getInt32(0, 0, 0);
    int64_t suspectAccId = cRes.getInt64(0, 1, 0);
    int32_t effectiveWanted = (wantedLevelOverride >= 0)
        ? std::clamp(wantedLevelOverride, 0, 100)
        : std::clamp(dbWanted, 0, 100);

    int32_t kpzSeconds = std::clamp(effectiveWanted * 180, 300, 3600);
    int32_t clampedFacility = std::clamp(kpzFacilityId, 0, 32);

    auto upRes = conn.execParams(
        "UPDATE characters SET jail_type = 'KPZ', kpz_seconds_left = $1, jail_seconds_left = $1, "
        "kpz_facility_id = $2, court_pending = TRUE, wanted_level = $3, active_play_seconds = 0 "
        "WHERE id = $4 AND realm_id = $5",
        {std::to_string(kpzSeconds),
         std::to_string(clampedFacility),
         std::to_string(effectiveWanted),
         std::to_string(suspectCharId),
         realmId});
    if (!upRes.ok())
    {
        out["ok"] = false;
        out["error"] = "KPZ_UPDATE_FAILED";
        return out;
    }

    Json::Value auditMeta(Json::objectValue);
    auditMeta["wanted_level"] = effectiveWanted;
    auditMeta["kpz_seconds_left"] = kpzSeconds;
    auditMeta["kpz_facility_id"] = clampedFacility;
    auditMeta["court_pending"] = true;

    core::WriteAuditLog(
        conn, realmId,
        officerCharId > 0 ? std::optional<int64_t>(officerCharId) : std::nullopt,
        std::nullopt,
        suspectAccId > 0 ? std::optional<int64_t>(suspectAccId) : std::nullopt,
        suspectCharId,
        "ARREST_KPZ",
        officerCharId > 0 ? ("CHAR_" + std::to_string(officerCharId)) : "JUSTICE",
        "CHAR_" + std::to_string(suspectCharId),
        std::nullopt,
        kpzSeconds,
        "Booked into KPZ facility #" + std::to_string(clampedFacility) +
            " for Wanted Level " + std::to_string(effectiveWanted) + " (court pending)",
        auditMeta);

    if (!tx.commit())
    {
        out["ok"] = false;
        out["error"] = "KPZ_COMMIT_FAILED";
        return out;
    }

    out["ok"] = true;
    out["suspect_char_id"] = static_cast<Json::Int64>(suspectCharId);
    out["wanted_level"] = effectiveWanted;
    out["facility"] = "KPZ";
    out["jail_type"] = "KPZ";
    out["kpz_facility_id"] = clampedFacility;
    out["kpz_seconds_left"] = kpzSeconds;
    out["sentence_seconds"] = kpzSeconds;
    out["court_pending"] = true;
    return out;
}

Json::Value WorldService::SentenceDetainee(
    const std::string &realmId,
    int64_t judgeCharId,
    int64_t adminAccountId,
    int64_t targetCharId,
    const std::string &facilityType,
    int32_t sentenceMinutes,
    const std::string &reason)
{
    Json::Value out;
    if (targetCharId <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_TARGET_CHAR_ID";
        return out;
    }

    std::string normalizedFacility;
    if (facilityType == "STATE_PRISON" || facilityType == "state" || facilityType == "STATE" ||
        facilityType == "prison" || facilityType == "PRISON")
    {
        normalizedFacility = "STATE_PRISON";
        if (sentenceMinutes < 15 || sentenceMinutes > 240)
        {
            out["ok"] = false;
            out["error"] = "STATE_PRISON_MINUTES_OUT_OF_RANGE_15_240";
            return out;
        }
    }
    else if (facilityType == "FEDERAL_SUPERMAX" || facilityType == "supermax" || facilityType == "SUPERMAX")
    {
        normalizedFacility = "FEDERAL_SUPERMAX";
        if (sentenceMinutes < 60 || sentenceMinutes > 480)
        {
            out["ok"] = false;
            out["error"] = "FEDERAL_SUPERMAX_MINUTES_OUT_OF_RANGE_60_480";
            return out;
        }
    }
    else
    {
        out["ok"] = false;
        out["error"] = "INVALID_SENTENCE_FACILITY";
        return out;
    }

    bool hasAdminJailPerm = false;
    if (adminAccountId > 0)
    {
        hasAdminJailPerm =
            AuthRbacService::HasPermission(adminAccountId, "PLAYER_JAIL") ||
            AuthRbacService::HasPermission(adminAccountId, "ADMIN_PERM_PLAYER_JAIL");
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    bool hasJudicialAuthority = hasAdminJailPerm;
    if (!hasJudicialAuthority && judgeCharId > 0)
    {
        auto jRes = conn.execParams(
            "SELECT COALESCE(o.code_name, ''), COALESCE(o.charter_flags, 0), COALESCE(r.rank_order, 0) "
            "FROM characters c "
            "LEFT JOIN organizations o ON o.id = c.org_id "
            "LEFT JOIN organization_ranks r ON r.id = c.org_rank_id "
            "WHERE c.id = $1 AND c.realm_id = $2",
            {std::to_string(judgeCharId), realmId});
        if (jRes.ok() && jRes.rowCount() > 0)
        {
            std::string orgCode = jRes.getString(0, 0);
            int32_t charterFlags = jRes.getInt32(0, 1, 0);
            int32_t rankOrder = jRes.getInt32(0, 2, 0);
            if (orgCode == "ORG_GOVERNMENT" &&
                rankOrder >= 3 &&
                (charterFlags & static_cast<int32_t>(domain::FLAG_ISSUE_WARRANTS)) != 0)
            {
                hasJudicialAuthority = true;
            }
        }
    }

    if (!hasJudicialAuthority)
    {
        out["ok"] = false;
        out["error"] = "JUDICIAL_AUTHORITY_REQUIRED";
        return out;
    }

    auto tRes = conn.execParams(
        "SELECT jail_type, kpz_seconds_left, court_pending, wanted_level, account_id "
        "FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(targetCharId), realmId});
    if (!tRes.ok() || tRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "TARGET_CHARACTER_NOT_FOUND";
        return out;
    }

    std::string curJailType = tRes.getString(0, 0);
    bool curCourtPending = tRes.getBool(0, 2, false);
    int64_t targetAccId = tRes.getInt64(0, 4, 0);

    if (curJailType != "KPZ" && !curCourtPending)
    {
        out["ok"] = false;
        out["error"] = "TARGET_NOT_IN_KPZ";
        return out;
    }

    int32_t sentenceSeconds = sentenceMinutes * 60;
    auto upRes = conn.execParams(
        "UPDATE characters SET jail_type = $1, jail_seconds_left = $2, kpz_seconds_left = 0, "
        "kpz_facility_id = 0, court_pending = FALSE, wanted_level = 0, active_play_seconds = 0 "
        "WHERE id = $3 AND realm_id = $4",
        {normalizedFacility, std::to_string(sentenceSeconds), std::to_string(targetCharId), realmId});
    if (!upRes.ok())
    {
        out["ok"] = false;
        out["error"] = "SENTENCE_UPDATE_FAILED";
        return out;
    }

    Json::Value auditMeta(Json::objectValue);
    auditMeta["facility"] = normalizedFacility;
    auditMeta["sentence_minutes"] = sentenceMinutes;
    auditMeta["sentence_seconds"] = sentenceSeconds;
    auditMeta["previous_jail_type"] = curJailType;

    std::string cleanReason = reason.empty() ? "Judicial verdict" : reason;
    core::WriteAuditLog(
        conn, realmId,
        judgeCharId > 0 ? std::optional<int64_t>(judgeCharId) : std::nullopt,
        adminAccountId > 0 ? std::optional<int64_t>(adminAccountId) : std::nullopt,
        targetAccId > 0 ? std::optional<int64_t>(targetAccId) : std::nullopt,
        targetCharId,
        "COURT_SENTENCE",
        judgeCharId > 0 ? ("CHAR_" + std::to_string(judgeCharId)) : ("ADMIN_" + std::to_string(adminAccountId)),
        "CHAR_" + std::to_string(targetCharId),
        std::nullopt,
        sentenceSeconds,
        "Sentenced from KPZ to " + normalizedFacility + " for " + std::to_string(sentenceMinutes) + " min: " + cleanReason,
        auditMeta);

    if (!tx.commit())
    {
        out["ok"] = false;
        out["error"] = "SENTENCE_COMMIT_FAILED";
        return out;
    }

    out["ok"] = true;
    out["target_char_id"] = static_cast<Json::Int64>(targetCharId);
    out["facility"] = normalizedFacility;
    out["jail_type"] = normalizedFacility;
    out["sentence_minutes"] = sentenceMinutes;
    out["jail_seconds_left"] = sentenceSeconds;
    out["kpz_seconds_left"] = 0;
    out["court_pending"] = false;
    return out;
}

Json::Value WorldService::PerformPenalLabor(
    const std::string &realmId,
    int64_t prisonerCharId,
    int32_t laborSecondsReduction)
{
    Json::Value out;
    int32_t reduction = std::clamp(laborSecondsReduction, 60, 1800);
    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "UPDATE characters SET jail_seconds_left = GREATEST(0, jail_seconds_left - $1), "
        "kpz_seconds_left = CASE WHEN jail_seconds_left - $1 <= 0 THEN 0 "
        "                        WHEN jail_type = 'KPZ' THEN GREATEST(0, kpz_seconds_left - $1) "
        "                        ELSE kpz_seconds_left END, "
        "kpz_facility_id = CASE WHEN jail_seconds_left - $1 <= 0 THEN 0 ELSE kpz_facility_id END, "
        "court_pending = CASE WHEN jail_seconds_left - $1 <= 0 THEN FALSE ELSE court_pending END, "
        "jail_type = CASE WHEN jail_seconds_left - $1 <= 0 THEN 'NONE' ELSE jail_type END, "
        "wanted_level = CASE WHEN jail_seconds_left - $1 <= 0 THEN 0 ELSE wanted_level END "
        "WHERE id = $2 AND realm_id = $3 AND jail_seconds_left > 0 "
        "RETURNING jail_seconds_left, jail_type, kpz_seconds_left, court_pending",
        {std::to_string(reduction), std::to_string(prisonerCharId), realmId});
    if (!res.ok() || res.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_INCARCERATED";
        return out;
    }
    out["ok"] = true;
    out["jail_seconds_left"] = res.getInt32(0, 0);
    out["jail_type"] = res.getString(0, 1);
    out["kpz_seconds_left"] = res.getInt32(0, 2, 0);
    out["court_pending"] = res.getBool(0, 3, false);
    return out;
}

Json::Value WorldService::CreateProperty(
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
    double extZ)
{
    Json::Value out;
    if (!AuthRbacService::HasPermission(adminAccountId, "ADMIN_PERM_PROP_CREATE"))
    {
        out["ok"] = false;
        out["error"] = "ADMIN_DENIED_MISSING_PROP_CREATE";
        return out;
    }

    const domain::InteriorPreset *preset = domain::FindInteriorPreset(interiorPresetCode);
    if (preset == nullptr)
    {
        preset = domain::FindInteriorPreset("INT_TRAILER_BASIC");
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    int64_t propStashId = StorageService::CreateStorageInTx(
        conn, realmId, "PROPERTY_STASH", 0,
        std::max<int64_t>(50000, maxWeightG), std::max<int64_t>(50000, maxVolumeMl),
        true, std::clamp(lockLevel, 0, 5), extX, extY, extZ, preset->interiorCode, 10000);

    auto insRes = conn.execParams(
        "INSERT INTO properties ("
        "realm_id, name, prop_type, ownership, owner_char_id, owner_org_id, "
        "interior_preset_code, purchase_price_usd, rent_per_day_usd, lock_level, is_locked, "
        "storage_id, garage_capacity, ext_x, ext_y, ext_z, int_x, int_y, int_z, interior_code, dimension_id"
        ") VALUES ("
        "$1, $2, $3, $4, $5, $6, "
        "$7, $8, $9, $10, TRUE, "
        "$11, $12, $13, $14, $15, $16, $17, $18, $19, 10000"
        ") RETURNING id",
        {realmId,
         name,
         propType,
         ownership,
         ownerCharId > 0 ? std::optional<std::string>(std::to_string(ownerCharId)) : std::nullopt,
         ownerOrgId > 0 ? std::optional<std::string>(std::to_string(ownerOrgId)) : std::nullopt,
         preset->presetCode,
         std::to_string(std::max<int64_t>(0, purchasePriceUsd)),
         std::to_string(std::max(0, rentPerDayUsd)),
         std::to_string(std::clamp(lockLevel, 0, 5)),
         std::to_string(propStashId),
         std::to_string(std::clamp(garageCapacity, 0, 10)),
         std::to_string(extX),
         std::to_string(extY),
         std::to_string(extZ),
         std::to_string(preset->intX),
         std::to_string(preset->intY),
         std::to_string(preset->intZ),
         preset->interiorCode});

    if (!insRes.ok() || insRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "PROPERTY_INSERT_FAILED";
        return out;
    }

    int32_t propId = insRes.getInt32(0, 0);
    int32_t isolatedDimension = 10000 + propId;
    (void)conn.execParams(
        "UPDATE properties SET dimension_id = $1 WHERE id = $2",
        {std::to_string(isolatedDimension), std::to_string(propId)});
    (void)conn.execParams(
        "UPDATE storages SET owner_id = $1, dimension_id = $2 WHERE id = $3",
        {std::to_string(propId), std::to_string(isolatedDimension), std::to_string(propStashId)});

    core::WriteAuditLog(
        conn, realmId, std::nullopt, adminAccountId, std::nullopt, std::nullopt,
        "ADMIN_CREATE_PROPERTY", "ADMIN_" + std::to_string(adminAccountId),
        "PROPERTY_" + std::to_string(propId), std::nullopt, purchasePriceUsd,
        "Created property '" + name + "' with preset " + preset->presetCode);

    tx.commit();
    out["ok"] = true;
    out["property_id"] = propId;
    out["storage_id"] = static_cast<Json::Int64>(propStashId);
    out["interior_preset_code"] = preset->presetCode;
    out["dimension_id"] = isolatedDimension;
    return out;
}

Json::Value WorldService::BreachPropertyDoor(
    const std::string &realmId,
    int64_t actorCharId,
    int32_t propertyId,
    const std::string &method)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT c.role_id, s.lockpicking FROM characters c "
        "JOIN character_skills s ON s.char_id = c.id WHERE c.id = $1 AND c.realm_id = $2",
        {std::to_string(actorCharId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "ACTOR_NOT_FOUND";
        return out;
    }
    int32_t roleId = cRes.getInt32(0, 0, 1);
    int32_t lockpicking = cRes.getInt32(0, 1, 0);

    auto pRes = conn.execParams(
        "SELECT lock_level, ext_x, ext_y, ext_z FROM properties WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(propertyId), realmId});
    if (!pRes.ok() || pRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "PROPERTY_NOT_FOUND";
        return out;
    }
    int32_t lockLevel = pRes.getInt32(0, 0, 1);

    if (method == "KICKDOOR")
    {
        // Role #24 The Ex-SWAT Breacher breaches locked property doors in 1 kick
        if (roleId != 24)
        {
            out["ok"] = false;
            out["error"] = "SWAT_BREACHER_ROLE_REQUIRED_FOR_SINGLE_KICK_BREACH";
            return out;
        }
    }
    else if (method == "LOCKPICK")
    {
        int32_t requiredSkill = lockLevel * 150;
        if (roleId == 9) requiredSkill = (requiredSkill * 65) / 100; // Role #9 The Hoodlum +35% lockpick bonus
        if (lockpicking < requiredSkill)
        {
            // Spawn LOCKPICK_SCRATCH forensic evidence on failed lockpick
            (void)conn.execParams(
                "INSERT INTO forensic_evidence (realm_id, evidence_type, suspect_char_id, pos_x, pos_y, pos_z, expires_at) "
                "VALUES ($1, 'LOCKPICK_SCRATCH', $2, $3, $4, $5, NOW() + INTERVAL '30 minutes')",
                {realmId,
                 std::to_string(actorCharId),
                 std::to_string(pRes.getDouble(0, 1)),
                 std::to_string(pRes.getDouble(0, 2)),
                 std::to_string(pRes.getDouble(0, 3))});
            tx.commit();
            out["ok"] = false;
            out["error"] = "LOCKPICK_FAILED_SCRATCH_EVIDENCE_LEFT";
            return out;
        }
    }

    (void)conn.execParams("UPDATE properties SET is_locked = FALSE WHERE id = $1", {std::to_string(propertyId)});
    tx.commit();
    out["ok"] = true;
    out["property_id"] = propertyId;
    out["is_locked"] = false;
    out["method"] = method;
    return out;
}

Json::Value WorldService::PayPropertyUtilityBills(
    const std::string &realmId,
    int64_t charId,
    int32_t propertyId)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto pRes = conn.execParams(
        "SELECT utility_debt_usd FROM properties WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(propertyId), realmId});
    if (!pRes.ok() || pRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "PROPERTY_NOT_FOUND";
        return out;
    }
    int32_t debtUsd = pRes.getInt32(0, 0, 0);
    if (debtUsd <= 0)
    {
        out["ok"] = true;
        out["paid_usd"] = 0;
        out["utilities_active"] = true;
        return out;
    }

    auto bRes = conn.execParams(
        "SELECT id, balance_usd FROM bank_accounts WHERE owner_char_id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!bRes.ok() || bRes.rowCount() == 0 || bRes.getInt64(0, 1) < debtUsd)
    {
        out["ok"] = false;
        out["error"] = "INSUFFICIENT_BANK_BALANCE_FOR_UTILITY_BILLS";
        return out;
    }

    (void)conn.execParams(
        "UPDATE bank_accounts SET balance_usd = balance_usd - $1 WHERE id = $2",
        {std::to_string(debtUsd), std::to_string(bRes.getInt32(0, 0))});
    (void)conn.execParams(
        "UPDATE properties SET utility_debt_usd = 0, utilities_active = TRUE WHERE id = $1",
        {std::to_string(propertyId)});
    (void)conn.execParams(
        "UPDATE organizations SET bank_balance_usd = bank_balance_usd + $1 "
        "WHERE realm_id = $2 AND code_name = 'ORG_GOVERNMENT'",
        {std::to_string(debtUsd), realmId});

    tx.commit();
    out["ok"] = true;
    out["paid_usd"] = debtUsd;
    out["utilities_active"] = true;
    return out;
}

Json::Value WorldService::ConfigurePropertyGarage(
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
    double garageExitZ)
{
    Json::Value out;
    if (propertyId <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_PROPERTY_ID";
        return out;
    }

    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto pRes = conn.execParams(
        "SELECT id, COALESCE(owner_char_id, 0), garage_dimension_id, garage_capacity "
        "FROM properties WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(propertyId), realmId});
    if (!pRes.ok() || pRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "PROPERTY_NOT_FOUND";
        return out;
    }

    int64_t ownerCharId = pRes.getInt64(0, 1, 0);
    bool isAdmin = (actorAccountId > 0) && AuthRbacService::HasPermission(actorAccountId, "ADMIN_PERM_PROP_EDIT");
    bool isOwner = (actorCharId > 0 && ownerCharId > 0 && ownerCharId == actorCharId);
    if (!isAdmin && !isOwner)
    {
        core::WriteAuditLog(
            conn, realmId, actorCharId > 0 ? std::optional<int64_t>(actorCharId) : std::nullopt,
            actorAccountId > 0 ? std::optional<int64_t>(actorAccountId) : std::nullopt,
            std::nullopt, std::nullopt,
            "PROP_GARAGE_DENIED", "CHAR_" + std::to_string(actorCharId),
            "PROPERTY_" + std::to_string(propertyId), std::nullopt, 0,
            "Denied garage configuration action=" + action);
        tx.commit();
        out["ok"] = false;
        out["error"] = "PERMISSION_DENIED";
        return out;
    }

    if (action == "delete")
    {
        (void)conn.execParams(
            "UPDATE properties SET "
            "garage_enabled = FALSE, garage_x = 0.0, garage_y = 0.0, garage_z = 0.0, "
            "garage_a = 0.0, garage_angle = 0.0, garage_exit_x = 0.0, garage_exit_y = 0.0, garage_exit_z = 0.0 "
            "WHERE id = $1 AND realm_id = $2",
            {std::to_string(propertyId), realmId});
        (void)conn.execParams(
            "UPDATE vehicles SET in_garage_property_id = NULL "
            "WHERE in_garage_property_id = $1 AND realm_id = $2",
            {std::to_string(propertyId), realmId});

        core::WriteAuditLog(
            conn, realmId, actorCharId > 0 ? std::optional<int64_t>(actorCharId) : std::nullopt,
            actorAccountId > 0 ? std::optional<int64_t>(actorAccountId) : std::nullopt,
            std::nullopt, std::nullopt,
            "PROP_GARAGE_DELETE", "ACTOR_" + std::to_string(actorAccountId),
            "PROPERTY_" + std::to_string(propertyId), std::nullopt, 0,
            "Deleted standalone garage anchor and unbound parked vehicles");

        tx.commit();
        out["ok"] = true;
        out["property_id"] = propertyId;
        out["garage_enabled"] = false;
        return out;
    }

    std::string resolvedInterior = garageInteriorCode.empty() ? "INT_GARAGE_SMALL" : garageInteriorCode;
    if (domain::FindInteriorPreset(resolvedInterior) == nullptr)
    {
        resolvedInterior = "INT_GARAGE_SMALL";
    }
    int32_t clampedCap = std::clamp(garageCapacity, 1, 10);
    int32_t resolvedDim = (garageDimensionId > 0) ? garageDimensionId : (20000 + propertyId);
    double exitX = (garageExitX != 0.0 || garageExitY != 0.0) ? garageExitX : garageX;
    double exitY = (garageExitX != 0.0 || garageExitY != 0.0) ? garageExitY : garageY;
    double exitZ = (garageExitX != 0.0 || garageExitY != 0.0) ? garageExitZ : garageZ;

    auto upd = conn.execParams(
        "UPDATE properties SET "
        "garage_enabled = TRUE, garage_x = $1, garage_y = $2, garage_z = $3, "
        "garage_a = $4, garage_angle = $4, garage_interior_code = $5, "
        "garage_dimension_id = $6, garage_capacity = $7, garage_is_locked = $8, "
        "garage_exit_x = $9, garage_exit_y = $10, garage_exit_z = $11 "
        "WHERE id = $12 AND realm_id = $13",
        {std::to_string(garageX),
         std::to_string(garageY),
         std::to_string(garageZ),
         std::to_string(garageAngle),
         resolvedInterior,
         std::to_string(resolvedDim),
         std::to_string(clampedCap),
         garageIsLocked ? "TRUE" : "FALSE",
         std::to_string(exitX),
         std::to_string(exitY),
         std::to_string(exitZ),
         std::to_string(propertyId),
         realmId});
    if (!upd.ok())
    {
        out["ok"] = false;
        out["error"] = "GARAGE_UPDATE_FAILED";
        out["details"] = upd.errorMessage();
        return out;
    }

    core::WriteAuditLog(
        conn, realmId, actorCharId > 0 ? std::optional<int64_t>(actorCharId) : std::nullopt,
        actorAccountId > 0 ? std::optional<int64_t>(actorAccountId) : std::nullopt,
        std::nullopt, std::nullopt,
        "PROP_GARAGE_SAVE", "ACTOR_" + std::to_string(actorAccountId),
        "PROPERTY_" + std::to_string(propertyId), std::nullopt, clampedCap,
        "Configured standalone garage preset=" + resolvedInterior + " vw=" + std::to_string(resolvedDim));

    tx.commit();
    out["ok"] = true;
    out["property_id"] = propertyId;
    out["garage_enabled"] = true;
    out["garage_interior_code"] = resolvedInterior;
    out["garage_dimension_id"] = resolvedDim;
    out["garage_capacity"] = clampedCap;
    out["garage_is_locked"] = garageIsLocked;
    out["garage_x"] = garageX;
    out["garage_y"] = garageY;
    out["garage_z"] = garageZ;
    out["garage_angle"] = garageAngle;
    out["garage_exit_x"] = exitX;
    out["garage_exit_y"] = exitY;
    out["garage_exit_z"] = exitZ;
    return out;
}

Json::Value WorldService::GetInteriorCatalog(const std::string &categoryFilter)
{
    Json::Value out;
    Json::Value rows(Json::arrayValue);
    for (const auto &p : domain::GetInteriorPresets())
    {
        if (!categoryFilter.empty() && p.category != categoryFilter)
        {
            continue;
        }
        Json::Value item;
        item["code_name"] = p.presetCode;
        item["display_name"] = p.displayName;
        item["recommended_prop_type"] = p.recommendedPropType;
        item["category"] = p.category;
        item["interior_id"] = p.interiorId;
        item["spawn_x"] = p.intX;
        item["spawn_y"] = p.intY;
        item["spawn_z"] = p.intZ;
        item["spawn_angle"] = p.spawnAngle;
        rows.append(item);
    }
    out["ok"] = true;
    out["count"] = static_cast<int>(rows.size());
    out["interiors"] = rows;
    out["rows"] = rows;
    return out;
}

Json::Value WorldService::AssignPropertyOwner(
    const std::string &realmId,
    int64_t adminAccountId,
    int32_t propertyId,
    const std::string &ownership,
    int32_t ownerPlayerId,
    int64_t ownerCharId,
    int32_t ownerOrgId)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    if (!AuthRbacService::HasPermission(adminAccountId, "ADMIN_PERM_PROP_EDIT"))
    {
        core::WriteAuditLog(
            conn, realmId, std::nullopt, adminAccountId, std::nullopt, std::nullopt,
            "PROP_OWNER_DENIED", "ADMIN_" + std::to_string(adminAccountId),
            "PROPERTY_" + std::to_string(propertyId), std::nullopt, 0,
            "Missing ADMIN_PERM_PROP_EDIT");
        tx.commit();
        out["ok"] = false;
        out["error"] = "ADMIN_DENIED_MISSING_PROP_EDIT";
        return out;
    }

    if (propertyId <= 0)
    {
        out["ok"] = false;
        out["error"] = "INVALID_PROPERTY_ID";
        return out;
    }

    // Accept runtime player ID 0 (strictly reject < 0 for PRIVATE ownership)
    if (ownership == "PRIVATE" && (ownerPlayerId < 0 || ownerCharId <= 0))
    {
        core::WriteAuditLog(
            conn, realmId, std::nullopt, adminAccountId, std::nullopt, std::nullopt,
            "PROP_OWNER_DENIED", "ADMIN_" + std::to_string(adminAccountId),
            "PROPERTY_" + std::to_string(propertyId), std::nullopt, ownerPlayerId,
            "Rejected invalid private owner assignment (player_id=" + std::to_string(ownerPlayerId) + ")");
        tx.commit();
        out["ok"] = false;
        out["error"] = "INVALID_OWNER_TARGET";
        return out;
    }

    auto pRes = conn.execParams(
        "SELECT id FROM properties WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(propertyId), realmId});
    if (!pRes.ok() || pRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "PROPERTY_NOT_FOUND";
        return out;
    }

    std::optional<std::string> charParam = std::nullopt;
    std::optional<std::string> orgParam = std::nullopt;
    std::string finalOwnership = ownership.empty() ? "PRIVATE" : ownership;
    if (finalOwnership == "PRIVATE")
    {
        charParam = std::to_string(ownerCharId);
    }
    else if (finalOwnership == "ORG_OWNED" && ownerOrgId > 0)
    {
        orgParam = std::to_string(ownerOrgId);
    }

    auto upd = conn.execParams(
        "UPDATE properties SET ownership = $1, owner_char_id = $2, owner_org_id = $3 "
        "WHERE id = $4 AND realm_id = $5",
        {finalOwnership, charParam, orgParam, std::to_string(propertyId), realmId});
    if (!upd.ok())
    {
        out["ok"] = false;
        out["error"] = "PROPERTY_OWNER_UPDATE_FAILED";
        out["details"] = upd.errorMessage();
        return out;
    }

    core::WriteAuditLog(
        conn, realmId, std::nullopt, adminAccountId,
        ownerCharId > 0 ? std::optional<int64_t>(ownerCharId) : std::nullopt,
        std::nullopt,
        "PROP_SET_OWNER", "ADMIN_" + std::to_string(adminAccountId),
        "PROPERTY_" + std::to_string(propertyId), std::nullopt, ownerCharId,
        "Assigned property ownership=" + finalOwnership + " player_id=" + std::to_string(ownerPlayerId) +
            " char_id=" + std::to_string(ownerCharId));

    tx.commit();
    out["ok"] = true;
    out["property_id"] = propertyId;
    out["ownership"] = finalOwnership;
    out["owner_player_id"] = ownerPlayerId;
    out["owner_char_id"] = static_cast<Json::Int64>(ownerCharId);
    out["owner_org_id"] = ownerOrgId;
    return out;
}

Json::Value WorldService::CreateVehicle(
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
    double posA)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    int64_t gloveboxId = StorageService::CreateStorageInTx(
        conn, realmId, "VEHICLE_GLOVEBOX", 0, 10000, 10000);
    int64_t trunkId = StorageService::CreateStorageInTx(
        conn, realmId, "VEHICLE_TRUNK", 0,
        std::max<int64_t>(50000, trunkMaxWeightG), std::max<int64_t>(50000, trunkMaxVolumeMl));

    std::string vin = core::GenerateVIN();
    int32_t validMaxFuel = std::max(10000, maxFuelMl);

    auto insRes = conn.execParams(
        "INSERT INTO vehicles ("
        "realm_id, model_code, vin, plate, owner_type, owner_id, "
        "fuel_type, fuel_ml, max_fuel_ml, glovebox_storage_id, trunk_storage_id, "
        "pos_x, pos_y, pos_z, pos_a"
        ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $8, $9, $10, $11, $12, $13, $14) RETURNING id",
        {realmId,
         modelCode,
         vin,
         plate,
         ownerType,
         std::to_string(ownerId),
         fuelType,
         std::to_string(validMaxFuel),
         std::to_string(gloveboxId),
         std::to_string(trunkId),
         std::to_string(posX),
         std::to_string(posY),
         std::to_string(posZ),
         std::to_string(posA)});

    if (!insRes.ok() || insRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "VEHICLE_INSERT_FAILED";
        return out;
    }

    int32_t vehId = insRes.getInt32(0, 0);
    (void)conn.execParams(
        "UPDATE storages SET owner_id = $1 WHERE id IN ($2, $3)",
        {std::to_string(vehId), std::to_string(gloveboxId), std::to_string(trunkId)});

    // Issue physical vehicle key & title if owned by a character
    if (ownerType == "CHARACTER" && ownerId > 0)
    {
        auto cRes = conn.execParams("SELECT layer2_storage_id FROM characters WHERE id = $1", {std::to_string(ownerId)});
        if (cRes.ok() && cRes.rowCount() > 0)
        {
            int64_t layer2Id = cRes.getInt64(0, 0);
            Json::Value keyMeta;
            keyMeta["key_target_type"] = "VEHICLE";
            keyMeta["vehicle_id"] = vehId;
            keyMeta["vin"] = vin;
            (void)StorageService::GiveItemInTx(
                conn, realmId, layer2Id, "ITEM_PHYSICAL_KEYS", 1, 0, 100.0, keyMeta, ownerId);
            (void)StorageService::GiveItemInTx(
                conn, realmId, layer2Id, "DOC_VEHICLE_TITLE", 1, 0, 100.0, keyMeta, ownerId);
        }
    }

    tx.commit();
    out["ok"] = true;
    out["vehicle_id"] = vehId;
    out["model_code"] = modelCode;
    out["vin"] = vin;
    out["glovebox_storage_id"] = static_cast<Json::Int64>(gloveboxId);
    out["trunk_storage_id"] = static_cast<Json::Int64>(trunkId);
    return out;
}

Json::Value WorldService::VerifyKeyOrHotwireIgnition(
    const std::string &realmId,
    int64_t charId,
    int32_t vehicleId,
    bool attemptHotwire)
{
    Json::Value out;
    core::ScopedPgConn conn;

    auto cRes = conn.execParams(
        "SELECT c.role_id, c.layer1_storage_id, c.layer2_storage_id, s.hotwiring "
        "FROM characters c JOIN character_skills s ON s.char_id = c.id "
        "WHERE c.id = $1 AND c.realm_id = $2",
        {std::to_string(charId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }

    int32_t roleId = cRes.getInt32(0, 0, 1);
    int64_t layer1Id = cRes.getInt64(0, 1);
    int64_t layer2Id = cRes.getInt64(0, 2);
    int32_t hotwiring = cRes.getInt32(0, 3, 0);

    auto vRes = conn.execParams(
        "SELECT fuel_ml, engine_hp FROM vehicles WHERE id = $1 AND realm_id = $2",
        {std::to_string(vehicleId), realmId});
    if (!vRes.ok() || vRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "VEHICLE_NOT_FOUND";
        return out;
    }
    if (vRes.getInt32(0, 0) <= 0 || vRes.getDouble(0, 1) <= 250.0)
    {
        out["ok"] = false;
        out["error"] = "ENGINE_STALLED_NO_FUEL_OR_DAMAGED";
        return out;
    }

    // Check physical key in Layer 1 or Layer 2
    auto keyRes = conn.execParams(
        "SELECT id FROM storage_items "
        "WHERE storage_id IN ($1, $2) AND item_def_id = 72 "
        "AND COALESCE((meta->>'vehicle_id')::int, 0) = $3 LIMIT 1",
        {std::to_string(layer1Id), std::to_string(layer2Id), std::to_string(vehicleId)});

    bool hasKey = (keyRes.ok() && keyRes.rowCount() > 0);
    if (!hasKey)
    {
        if (!attemptHotwire || hotwiring < 250)
        {
            out["ok"] = false;
            out["error"] = "PHYSICAL_VEHICLE_KEY_OR_HOTWIRE_SKILL_250_REQUIRED";
            return out;
        }
    }

    out["ok"] = true;
    out["engine_started"] = true;
    out["started_via"] = hasKey ? "PHYSICAL_KEY" : "HOTWIRE";
    out["top_speed_bonus_kmh"] = (roleId == 8) ? 10 : 0; // Role #8 The Grease Monkey +10 km/h bonus
    out["fuel_burn_reduction_pct"] = (roleId == 14) ? 15 : 0; // Role #14 The Long-Haul Trucker -15% fuel burn
    return out;
}

Json::Value WorldService::RefuelVehicle(
    const std::string &realmId,
    int64_t charId,
    int32_t vehicleId,
    const std::string &pumpedFuelType,
    int32_t addedFuelMl)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto vRes = conn.execParams(
        "SELECT fuel_type, fuel_ml, max_fuel_ml, engine_hp FROM vehicles WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(vehicleId), realmId});
    if (!vRes.ok() || vRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "VEHICLE_NOT_FOUND";
        return out;
    }

    std::string expectedFuel = vRes.getString(0, 0);
    int32_t currFuel = vRes.getInt32(0, 1);
    int32_t maxFuel = vRes.getInt32(0, 2);
    double engineHp = vRes.getDouble(0, 3, 1000.0);

    // Pumping wrong fuel grade stalls and damages the engine!
    if (pumpedFuelType != expectedFuel)
    {
        double damagedHp = std::max(200.0, engineHp - 450.0);
        (void)conn.execParams(
            "UPDATE vehicles SET engine_hp = $1 WHERE id = $2",
            {std::to_string(damagedHp), std::to_string(vehicleId)});
        tx.commit();
        out["ok"] = false;
        out["error"] = "WRONG_FUEL_GRADE_ENGINE_DAMAGED_AND_STALLED";
        out["expected_fuel_type"] = expectedFuel;
        out["pumped_fuel_type"] = pumpedFuelType;
        out["new_engine_hp"] = damagedHp;
        return out;
    }

    int32_t newFuelMl = std::min(maxFuel, currFuel + std::max(0, addedFuelMl));
    (void)conn.execParams(
        "UPDATE vehicles SET fuel_ml = $1 WHERE id = $2",
        {std::to_string(newFuelMl), std::to_string(vehicleId)});

    tx.commit();
    out["ok"] = true;
    out["vehicle_id"] = vehicleId;
    out["fuel_type"] = expectedFuel;
    out["new_fuel_ml"] = newFuelMl;
    out["max_fuel_ml"] = maxFuel;
    return out;
}

Json::Value WorldService::BreakVehicleWindow(
    const std::string &realmId,
    int64_t charId,
    int32_t vehicleId,
    bool wearingGloves)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto vRes = conn.execParams(
        "SELECT pos_x, pos_y, pos_z FROM vehicles WHERE id = $1 AND realm_id = $2",
        {std::to_string(vehicleId), realmId});
    if (!vRes.ok() || vRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "VEHICLE_NOT_FOUND";
        return out;
    }

    double vx = vRes.getDouble(0, 0);
    double vy = vRes.getDouble(0, 1);
    double vz = vRes.getDouble(0, 2);

    // Spawn BROKEN_GLASS evidence (TTL = 30 min)
    (void)conn.execParams(
        "INSERT INTO forensic_evidence (realm_id, evidence_type, suspect_char_id, pos_x, pos_y, pos_z, expires_at) "
        "VALUES ($1, 'BROKEN_GLASS', $2, $3, $4, $5, NOW() + INTERVAL '30 minutes')",
        {realmId, std::to_string(charId), std::to_string(vx), std::to_string(vy), std::to_string(vz)});

    // If not wearing gloves, also spawn BLOOD_DNA evidence
    if (!wearingGloves)
    {
        (void)conn.execParams(
            "INSERT INTO forensic_evidence (realm_id, evidence_type, suspect_char_id, pos_x, pos_y, pos_z, expires_at) "
            "VALUES ($1, 'BLOOD_DNA', $2, $3, $4, $5, NOW() + INTERVAL '30 minutes')",
            {realmId, std::to_string(charId), std::to_string(vx), std::to_string(vy), std::to_string(vz)});
    }

    tx.commit();
    out["ok"] = true;
    out["vehicle_id"] = vehicleId;
    out["window_broken"] = true;
    out["dna_evidence_left"] = !wearingGloves;
    return out;
}

Json::Value WorldService::DismantleVehicleAtChopShop(
    const std::string &realmId,
    int64_t charId,
    int32_t vehicleId,
    int32_t chopShopEnterpriseId)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto entRes = conn.execParams(
        "SELECT warehouse_storage_id FROM enterprises "
        "WHERE id = $1 AND realm_id = $2 AND enterprise_type = 'CHOP_SHOP' FOR UPDATE",
        {std::to_string(chopShopEnterpriseId), realmId});
    if (!entRes.ok() || entRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHOP_SHOP_ENTERPRISE_NOT_FOUND";
        return out;
    }
    int64_t whId = entRes.getInt64(0, 0);

    auto vRes = conn.execParams(
        "SELECT glovebox_storage_id, trunk_storage_id, model_code FROM vehicles WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(vehicleId), realmId});
    if (!vRes.ok() || vRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "VEHICLE_NOT_FOUND";
        return out;
    }
    int64_t gloveId = vRes.getInt64(0, 0);
    int64_t trunkId = vRes.getInt64(0, 1);
    std::string modelCode = vRes.getString(0, 2);

    (void)conn.execParams("DELETE FROM vehicles WHERE id = $1", {std::to_string(vehicleId)});
    (void)conn.execParams("DELETE FROM storages WHERE id IN ($1, $2)", {std::to_string(gloveId), std::to_string(trunkId)});

    (void)StorageService::GiveItemInTx(
        conn, realmId, whId, "INT_STEEL_SHEET", 6, 0, 100.0, Json::Value(Json::objectValue), charId);
    (void)StorageService::GiveItemInTx(
        conn, realmId, whId, "INT_SPRINGS_PINS", 4, 0, 100.0, Json::Value(Json::objectValue), charId);
    (void)StorageService::GiveItemInTx(
        conn, realmId, whId, "INT_BEARINGS", 4, 0, 100.0, Json::Value(Json::objectValue), charId);

    core::WriteAuditLog(
        conn, realmId, charId, std::nullopt, std::nullopt, charId,
        "CHOP_SHOP_DISMANTLE", "VEHICLE_" + std::to_string(vehicleId),
        "ENTERPRISE_" + std::to_string(chopShopEnterpriseId), std::nullopt, 1,
        "Dismantled vehicle " + modelCode + " into industrial parts");

    tx.commit();
    out["ok"] = true;
    out["dismantled_vehicle_id"] = vehicleId;
    out["salvaged_steel_sheets"] = 6;
    out["salvaged_springs"] = 4;
    out["salvaged_bearings"] = 4;
    return out;
}

Json::Value WorldService::IssueSimCard(
    const std::string &realmId,
    int64_t charId,
    bool isBurnerSim)
{
    Json::Value out;
    core::ScopedPgConn conn;
    core::PgTransaction tx(conn);

    auto cRes = conn.execParams(
        "SELECT COALESCE(ssn, ''), layer2_storage_id FROM characters WHERE id = $1 AND realm_id = $2 FOR UPDATE",
        {std::to_string(charId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "CHARACTER_NOT_FOUND";
        return out;
    }
    std::string ssn = cRes.getString(0, 0);
    int64_t layer2Id = cRes.getInt64(0, 1);

    if (!isBurnerSim && ssn.empty())
    {
        out["ok"] = false;
        out["error"] = "REGISTERED_SIM_REQUIRES_VALID_SSN";
        return out;
    }

    std::string phoneNumber = core::GeneratePhoneNumber();
    Json::Value simMeta;
    simMeta["phone_number"] = phoneNumber;
    simMeta["is_burner"] = isBurnerSim;

    Json::Value grantRes = StorageService::GiveItemInTx(
        conn, realmId, layer2Id, isBurnerSim ? "ELEC_BURNER_PHONE" : "ELEC_SIM_CARD",
        1, 0, 100.0, simMeta, charId);
    if (!grantRes["ok"].asBool())
    {
        return grantRes;
    }

    int64_t simInstanceId = grantRes["instance_id"].asInt64();
    (void)conn.execParams(
        "INSERT INTO telecom_sims (realm_id, phone_number, sim_item_id, registered_ssn) "
        "VALUES ($1, $2, $3, $4)",
        {realmId,
         phoneNumber,
         std::to_string(simInstanceId),
         (isBurnerSim || ssn.empty()) ? std::nullopt : std::optional<std::string>(ssn)});

    tx.commit();
    out["ok"] = true;
    out["phone_number"] = phoneNumber;
    out["sim_instance_id"] = static_cast<Json::Int64>(simInstanceId);
    out["is_burner"] = isBurnerSim;
    out["registered_ssn"] = isBurnerSim ? "" : ssn;
    return out;
}

Json::Value WorldService::SetPhoneWiretap(
    const std::string &realmId,
    int64_t agentCharId,
    const std::string &phoneNumber,
    bool enableWiretap)
{
    Json::Value out;
    core::ScopedPgConn conn;

    // Require FLAG_WIRETAP (0x08) on agent's organization (FBI / CIA)
    auto agRes = conn.execParams(
        "SELECT o.id, o.charter_flags FROM characters c "
        "JOIN organizations o ON o.id = c.org_id "
        "WHERE c.id = $1 AND c.realm_id = $2",
        {std::to_string(agentCharId), realmId});
    if (!agRes.ok() || agRes.rowCount() == 0 ||
        (agRes.getInt32(0, 1, 0) & domain::FLAG_WIRETAP) == 0)
    {
        out["ok"] = false;
        out["error"] = "FLAG_WIRETAP_CHARTER_REQUIRED_FBI_OR_CIA";
        return out;
    }
    int32_t agencyOrgId = agRes.getInt32(0, 0);

    auto upRes = conn.execParams(
        "UPDATE telecom_sims SET is_wiretapped = $1, wiretap_org_id = $2 "
        "WHERE realm_id = $3 AND phone_number = $4 RETURNING COALESCE(registered_ssn, 'ANONYMOUS_BURNER')",
        {enableWiretap ? "TRUE" : "FALSE",
         enableWiretap ? std::optional<std::string>(std::to_string(agencyOrgId)) : std::nullopt,
         realmId,
         phoneNumber});
    if (!upRes.ok() || upRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "PHONE_NUMBER_NOT_FOUND";
        return out;
    }

    out["ok"] = true;
    out["phone_number"] = phoneNumber;
    out["is_wiretapped"] = enableWiretap;
    out["billing_subscriber_ssn"] = upRes.getString(0, 0);
    return out;
}

Json::Value WorldService::DispatchPhoneMessage(
    const std::string &realmId,
    int64_t senderCharId,
    const std::string &fromPhone,
    const std::string &toPhone,
    const std::string &messageText)
{
    Json::Value out;
    core::ScopedPgConn conn;
    auto res = conn.execParams(
        "SELECT phone_number, COALESCE(registered_ssn, 'ANONYMOUS_BURNER'), is_wiretapped, COALESCE(wiretap_org_id, 0) "
        "FROM telecom_sims WHERE realm_id = $1 AND phone_number IN ($2, $3)",
        {realmId, fromPhone, toPhone});

    bool intercepted = false;
    int32_t interceptOrgId = 0;
    std::string senderBillingSsn = "ANONYMOUS_BURNER";

    for (int i = 0; i < res.rowCount(); ++i)
    {
        if (res.getString(i, 0) == fromPhone)
        {
            senderBillingSsn = res.getString(i, 1);
        }
        if (res.getBool(i, 2, false))
        {
            intercepted = true;
            interceptOrgId = res.getInt32(i, 3, 0);
        }
    }

    out["ok"] = true;
    out["from_phone"] = fromPhone;
    out["to_phone"] = toPhone;
    out["sender_billing_ssn"] = senderBillingSsn;
    out["wiretap_intercepted"] = intercepted;
    out["wiretap_agency_org_id"] = interceptOrgId;
    out["message"] = messageText;
    return out;
}

Json::Value WorldService::InspectNearbyForensics(
    const std::string &realmId,
    int64_t investigatorCharId,
    double posX,
    double posY,
    double posZ,
    double radiusMeters)
{
    Json::Value out;
    core::ScopedPgConn conn;

    // Purge expired evidence first
    (void)conn.execParams(
        "DELETE FROM forensic_evidence WHERE realm_id = $1 AND expires_at <= NOW()",
        {realmId});

    auto cRes = conn.execParams(
        "SELECT c.role_id, c.layer1_storage_id, s.forensics "
        "FROM characters c JOIN character_skills s ON s.char_id = c.id "
        "WHERE c.id = $1 AND c.realm_id = $2",
        {std::to_string(investigatorCharId), realmId});
    if (!cRes.ok() || cRes.rowCount() == 0)
    {
        out["ok"] = false;
        out["error"] = "INVESTIGATOR_NOT_FOUND";
        return out;
    }

    int32_t roleId = cRes.getInt32(0, 0, 1);
    int64_t layer1Id = cRes.getInt64(0, 1);
    int32_t forensicsSkill = cRes.getInt32(0, 2, 0);

    // Role #11 The Burned Detective spots physical forensic evidence passively without a Forensics Kit
    bool hasPassiveCopSense = (roleId == 11);
    if (!hasPassiveCopSense)
    {
        auto kitRes = conn.execParams(
            "SELECT si.id FROM storage_items si JOIN item_definitions d ON d.id = si.item_def_id "
            "WHERE si.storage_id = $1 AND d.code_name = 'TOOL_FORENSICS_KIT' LIMIT 1",
            {std::to_string(layer1Id)});
        if (!kitRes.ok() || kitRes.rowCount() == 0 || forensicsSkill < 300)
        {
            out["ok"] = false;
            out["error"] = "FORENSICS_KIT_AND_SKILL_300_OR_DETECTIVE_PERK_REQUIRED";
            return out;
        }
    }

    auto evRes = conn.execParams(
        "SELECT id, evidence_type, COALESCE(suspect_char_id, 0), COALESCE(weapon_serial, 0), "
        "pos_x, pos_y, pos_z, expires_at FROM forensic_evidence WHERE realm_id = $1",
        {realmId});

    double maxRad = std::clamp(radiusMeters, 1.0, 50.0);
    Json::Value list(Json::arrayValue);
    for (int i = 0; i < evRes.rowCount(); ++i)
    {
        double ex = evRes.getDouble(i, 4);
        double ey = evRes.getDouble(i, 5);
        double ez = evRes.getDouble(i, 6);
        double dist = std::sqrt((ex - posX) * (ex - posX) + (ey - posY) * (ey - posY) + (ez - posZ) * (ez - posZ));
        if (dist <= maxRad)
        {
            Json::Value e;
            e["evidence_id"] = static_cast<Json::Int64>(evRes.getInt64(i, 0));
            e["evidence_type"] = evRes.getString(i, 1);
            e["suspect_char_id"] = static_cast<Json::Int64>(evRes.getInt64(i, 2));
            e["weapon_serial"] = static_cast<Json::Int64>(evRes.getInt64(i, 3));
            e["distance_m"] = dist;
            e["expires_at"] = evRes.getString(i, 7);
            list.append(e);
        }
    }

    out["ok"] = true;
    out["evidence"] = list;
    return out;
}

} // namespace sarp::services

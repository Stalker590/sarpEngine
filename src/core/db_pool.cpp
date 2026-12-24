#include "core/db_pool.hpp"
#include "core/config.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace sarp::core
{

PgResult::PgResult(PGresult *res) : res_(res)
{
}

PgResult::~PgResult()
{
    if (res_ != nullptr)
    {
        PQclear(res_);
        res_ = nullptr;
    }
}

PgResult::PgResult(PgResult &&other) noexcept : res_(other.res_)
{
    other.res_ = nullptr;
}

PgResult &PgResult::operator=(PgResult &&other) noexcept
{
    if (this != &other)
    {
        if (res_ != nullptr)
        {
            PQclear(res_);
        }
        res_ = other.res_;
        other.res_ = nullptr;
    }
    return *this;
}

bool PgResult::ok() const
{
    if (res_ == nullptr)
    {
        return false;
    }
    ExecStatusType st = PQresultStatus(res_);
    return st == PGRES_COMMAND_OK || st == PGRES_TUPLES_OK;
}

int PgResult::rowCount() const
{
    return (res_ != nullptr) ? PQntuples(res_) : 0;
}

int PgResult::colCount() const
{
    return (res_ != nullptr) ? PQnfields(res_) : 0;
}

std::string PgResult::colName(int col) const
{
    if (res_ == nullptr || col < 0 || col >= colCount())
    {
        return {};
    }
    const char *n = PQfname(res_, col);
    return (n != nullptr) ? std::string(n) : std::string{};
}

Oid PgResult::colOid(int col) const
{
    if (res_ == nullptr || col < 0 || col >= colCount())
    {
        return 0;
    }
    return PQftype(res_, col);
}

int PgResult::affectedRows() const
{
    if (res_ == nullptr)
    {
        return 0;
    }
    const char *s = PQcmdTuples(res_);
    return (s != nullptr && s[0] != '\0') ? std::atoi(s) : 0;
}

std::string PgResult::errorMessage() const
{
    if (res_ == nullptr)
    {
        return "Null PGresult";
    }
    const char *msg = PQresultErrorMessage(res_);
    return (msg != nullptr) ? std::string(msg) : std::string{};
}

bool PgResult::isNull(int row, int col) const
{
    if (res_ == nullptr || row < 0 || row >= rowCount() || col < 0 || col >= colCount())
    {
        return true;
    }
    return PQgetisnull(res_, row, col) != 0;
}

std::string PgResult::getString(int row, int col) const
{
    if (isNull(row, col))
    {
        return {};
    }
    const char *val = PQgetvalue(res_, row, col);
    return (val != nullptr) ? std::string(val) : std::string{};
}

std::string PgResult::getStringByName(int row, const std::string &colName) const
{
    if (res_ == nullptr)
    {
        return {};
    }
    int col = PQfnumber(res_, colName.c_str());
    return (col >= 0) ? getString(row, col) : std::string{};
}

int64_t PgResult::getInt64(int row, int col, int64_t defVal) const
{
    std::string s = getString(row, col);
    if (s.empty())
    {
        return defVal;
    }
    return std::strtoll(s.c_str(), nullptr, 10);
}

int64_t PgResult::getInt64ByName(int row, const std::string &colName, int64_t defVal) const
{
    if (res_ == nullptr)
    {
        return defVal;
    }
    int col = PQfnumber(res_, colName.c_str());
    return (col >= 0) ? getInt64(row, col, defVal) : defVal;
}

int32_t PgResult::getInt32(int row, int col, int32_t defVal) const
{
    return static_cast<int32_t>(getInt64(row, col, defVal));
}

int32_t PgResult::getInt32ByName(int row, const std::string &colName, int32_t defVal) const
{
    return static_cast<int32_t>(getInt64ByName(row, colName, defVal));
}

double PgResult::getDouble(int row, int col, double defVal) const
{
    std::string s = getString(row, col);
    if (s.empty())
    {
        return defVal;
    }
    return std::strtod(s.c_str(), nullptr);
}

double PgResult::getDoubleByName(int row, const std::string &colName, double defVal) const
{
    if (res_ == nullptr)
    {
        return defVal;
    }
    int col = PQfnumber(res_, colName.c_str());
    return (col >= 0) ? getDouble(row, col, defVal) : defVal;
}

bool PgResult::getBool(int row, int col, bool defVal) const
{
    std::string s = getString(row, col);
    if (s.empty())
    {
        return defVal;
    }
    return s == "t" || s == "true" || s == "1" || s == "TRUE";
}

bool PgResult::getBoolByName(int row, const std::string &colName, bool defVal) const
{
    if (res_ == nullptr)
    {
        return defVal;
    }
    int col = PQfnumber(res_, colName.c_str());
    return (col >= 0) ? getBool(row, col, defVal) : defVal;
}

Json::Value PgResult::getJsonByName(int row, const std::string &colName) const
{
    return ParseJsonOrDefault(getStringByName(row, colName));
}

PgConnectionPool &PgConnectionPool::instance()
{
    static PgConnectionPool pool;
    return pool;
}

void PgConnectionPool::initialize(const std::string &connInfo, size_t poolSize)
{
    std::lock_guard<std::mutex> lock(mutex_);
    connInfo_ = connInfo;
    if (initialized_)
    {
        return;
    }
    size_t okCount = 0;
    PGconn *bootstrapConn = nullptr;
    for (size_t i = 0; i < poolSize; ++i)
    {
        PGconn *conn = PQconnectdb(connInfo_.c_str());
        if (conn != nullptr && PQstatus(conn) == CONNECTION_OK)
        {
            ++okCount;
            if (bootstrapConn == nullptr)
            {
                bootstrapConn = conn;
            }
        }
        else if (conn != nullptr)
        {
            std::cerr << "[sarpEngine] [PostgreSQL] Connection slot #" << i
                      << " failed: " << PQerrorMessage(conn) << std::flush;
        }
        pool_.push(conn);
    }

    if (bootstrapConn != nullptr)
    {
        const char *bootstrapSql = R"SQL(
ALTER TABLE characters ADD COLUMN IF NOT EXISTS has_claimed_free_tool BOOLEAN NOT NULL DEFAULT FALSE;

CREATE OR REPLACE FUNCTION sarp_int_to_bool(i integer) RETURNS boolean AS $$
BEGIN
    RETURN i <> 0;
END;
$$ LANGUAGE plpgsql IMMUTABLE;

CREATE OR REPLACE FUNCTION sarp_bool_eq_int(b boolean, i integer) RETURNS boolean AS $$
BEGIN
    RETURN b = (i <> 0);
END;
$$ LANGUAGE plpgsql IMMUTABLE;

CREATE OR REPLACE FUNCTION sarp_int_eq_bool(i integer, b boolean) RETURNS boolean AS $$
BEGIN
    RETURN (i <> 0) = b;
END;
$$ LANGUAGE plpgsql IMMUTABLE;

DO $$
BEGIN
    IF NOT EXISTS (
        SELECT 1 FROM pg_cast
        WHERE castsource = 'integer'::regtype AND casttarget = 'boolean'::regtype
    ) THEN
        CREATE CAST (integer AS boolean) WITH FUNCTION sarp_int_to_bool(integer) AS IMPLICIT;
    ELSE
        UPDATE pg_cast SET castcontext = 'i'
        WHERE castsource = 'integer'::regtype AND casttarget = 'boolean'::regtype;
    END IF;
    IF NOT EXISTS (
        SELECT 1 FROM pg_operator
        WHERE oprname = '=' AND oprleft = 'boolean'::regtype AND oprright = 'integer'::regtype
    ) THEN
        CREATE OPERATOR = (LEFTARG = boolean, RIGHTARG = integer, PROCEDURE = sarp_bool_eq_int, COMMUTATOR = =);
    END IF;
    IF NOT EXISTS (
        SELECT 1 FROM pg_operator
        WHERE oprname = '=' AND oprleft = 'integer'::regtype AND oprright = 'boolean'::regtype
    ) THEN
        CREATE OPERATOR = (LEFTARG = integer, RIGHTARG = boolean, PROCEDURE = sarp_int_eq_bool, COMMUTATOR = =);
    END IF;
END $$;

INSERT INTO storages (id, realm_id, storage_type, owner_id, max_weight_g, max_volume_ml, is_locked, lock_level) VALUES
(38, 'sa_main', 'PROPERTY_STASH', 1,  80000,  100000, TRUE, 1),
(39, 'sa_main', 'PROPERTY_STASH', 2,  100000, 120000, TRUE, 1),
(40, 'sa_main', 'PROPERTY_STASH', 3,  180000, 220000, TRUE, 2),
(41, 'sa_main', 'PROPERTY_STASH', 4,  250000, 300000, TRUE, 3),
(42, 'sa_main', 'PROPERTY_STASH', 5,  500000, 600000, TRUE, 4),
(43, 'sa_main', 'PROPERTY_STASH', 6,  240000, 280000, TRUE, 3),
(44, 'sa_main', 'PROPERTY_STASH', 7,  300000, 350000, TRUE, 3),
(45, 'sa_main', 'PROPERTY_STASH', 8,  450000, 520000, TRUE, 4),
(46, 'sa_main', 'PROPERTY_STASH', 9,  200000, 250000, TRUE, 2),
(47, 'sa_main', 'PROPERTY_STASH', 10, 500000, 600000, TRUE, 5),
(48, 'sa_main', 'PROPERTY_STASH', 11, 200000, 250000, TRUE, 2),
(49, 'sa_main', 'PROPERTY_STASH', 12, 120000, 150000, TRUE, 1)
ON CONFLICT (id) DO NOTHING;

SELECT setval('storages_id_seq', GREATEST((SELECT COALESCE(MAX(id), 49) FROM storages), 49), true);

INSERT INTO properties (
    id, realm_id, name, prop_type, ownership, owner_char_id, owner_org_id,
    interior_preset_code, purchase_price_usd, rent_per_day_usd, utility_debt_usd,
    utilities_active, lock_level, is_locked, storage_id, garage_capacity,
    ext_x, ext_y, ext_z, int_x, int_y, int_z, interior_code, dimension_id,
    garage_x, garage_y, garage_z, garage_a
) VALUES
(1,  'sa_main', 'Ganton Trailer #101',          'TRAILER',   'STATE_FOR_RENT', NULL, NULL, 'INT_TRAILER_BASIC',     15000,  75,   0, TRUE, 1, TRUE, 38, 1,  2451.80, -1690.20, 13.55, 244.41, 305.03,  999.15,  'INT_TRAILER_BASIC',     10001,  2448.00, -1685.00, 13.50, 90.0),
(2,  'sa_main', 'Idlewood Motel Suite #204',    'APARTMENT', 'STATE_FOR_RENT', NULL, NULL, 'INT_TRAILER_BASIC',     22000,  110,  0, TRUE, 1, TRUE, 39, 0,  1968.40, -1754.10, 13.55, 244.41, 305.03,  999.15,  'INT_TRAILER_BASIC',     10002,  0.0,     0.0,      0.0,   0.0),
(3,  'sa_main', 'Jefferson Family House #12',   'HOUSE',     'STATE_FOR_SALE', NULL, NULL, 'INT_APT_LOW',           65000,  180,  0, TRUE, 2, TRUE, 40, 2,  2144.20, -1181.50, 23.99, 2233.69,-1115.26,1050.88, 'INT_APT_LOW',           10003,  2149.00, -1181.50, 23.90, 0.0),
(4,  'sa_main', 'Marina Canal Apartment #8',    'APARTMENT', 'STATE_FOR_SALE', NULL, NULL, 'INT_HOUSE_SUBURBAN',    95000,  260,  0, TRUE, 3, TRUE, 41, 1,  836.50,  -1595.40, 13.55, 2365.22,-1135.59,1050.88, 'INT_HOUSE_SUBURBAN',    10004,  840.00,  -1595.40, 13.50, 180.0),
(5,  'sa_main', 'Vinewood Hills Villa #1',      'MANSION',   'STATE_FOR_SALE', NULL, NULL, 'INT_MANSION_MADD_DOGG', 480000, 950,  0, TRUE, 4, TRUE, 42, 4,  1298.80, -798.50,  84.14, 1260.63,-785.37, 1091.91, 'INT_MANSION_MADD_DOGG', 10005,  1288.00, -798.50,  84.00, 180.0),
(6,  'sa_main', 'Hashbury Victorian House #4',  'HOUSE',     'STATE_FOR_SALE', NULL, NULL, 'INT_HOUSE_VICTORIAN',   115000, 300,  0, TRUE, 3, TRUE, 43, 2, -2455.20, -135.80,  26.15, 2365.22,-1135.59,1050.88, 'INT_HOUSE_VICTORIAN',   10006, -2450.00, -135.80,  26.10, 90.0),
(7,  'sa_main', 'Queens Executive Loft #14',    'APARTMENT', 'STATE_FOR_SALE', NULL, NULL, 'INT_APT_LUXURY',        165000, 420,  0, TRUE, 3, TRUE, 44, 2, -2520.40,  725.10,  27.95, 225.75, 1021.45, 1084.02, 'INT_APT_LUXURY',        10007, -2515.00,  725.10,  27.90, 0.0),
(8,  'sa_main', 'Paradiso Bay Residence #2',    'MANSION',   'STATE_FOR_SALE', NULL, NULL, 'INT_APT_LUXURY',        340000, 720,  0, TRUE, 4, TRUE, 45, 3, -2672.10,  1268.40, 55.95, 225.75, 1021.45, 1084.02, 'INT_APT_LUXURY',        10008, -2665.00,  1268.40, 55.90, 270.0),
(9,  'sa_main', 'Redsands West Ranch #19',      'HOUSE',     'STATE_FOR_SALE', NULL, NULL, 'INT_APT_LOW',           88000,  220,  0, TRUE, 2, TRUE, 46, 2,  1412.60,  1985.30, 10.82, 2233.69,-1115.26,1050.88, 'INT_APT_LOW',           10009,  1418.00,  1985.30, 10.80, 180.0),
(10, 'sa_main', 'Prickle Pine Penthouse #3',    'MANSION',   'STATE_FOR_SALE', NULL, NULL, 'INT_MANSION_EXECUTIVE', 520000, 1100, 0, TRUE, 5, TRUE, 47, 4,  1965.40,  2722.10, 10.82, 2324.42,-1149.55,1050.71, 'INT_MANSION_EXECUTIVE', 10010,  1972.00,  2722.10, 10.80, 90.0),
(11, 'sa_main', 'Palomino Creek Cottage #7',    'HOUSE',     'STATE_FOR_SALE', NULL, NULL, 'INT_HOUSE_SUBURBAN',    76000,  195,  0, TRUE, 2, TRUE, 48, 2,  2332.10,  75.20,   26.48, 2365.22,-1135.59,1050.88, 'INT_HOUSE_SUBURBAN',    10011,  2338.00,  75.20,   26.45, 0.0),
(12, 'sa_main', 'Angel Pine Woods Cabin #5',    'TRAILER',   'STATE_FOR_RENT', NULL, NULL, 'INT_TRAILER_BASIC',     28000,  95,   0, TRUE, 1, TRUE, 49, 1, -2162.40, -2385.10, 30.62, 244.41, 305.03,  999.15,  'INT_TRAILER_BASIC',     10012, -2156.00, -2385.10, 30.60, 180.0)
ON CONFLICT (id) DO NOTHING;

SELECT setval('properties_id_seq', GREATEST((SELECT COALESCE(MAX(id), 12) FROM properties), 12), true);
)SQL";
        PGresult *bRes = PQexec(bootstrapConn, bootstrapSql);
        if (bRes != nullptr)
        {
            ExecStatusType bst = PQresultStatus(bRes);
            if (bst != PGRES_COMMAND_OK && bst != PGRES_TUPLES_OK)
            {
                std::cerr << "[sarpEngine] [PostgreSQL] Bootstrap SQL warning: "
                          << PQresultErrorMessage(bRes) << std::flush;
            }
            PQclear(bRes);
        }
    }

    std::cout << "[sarpEngine] [PostgreSQL] Connection pool ready (active="
              << okCount << "/" << poolSize << ", status="
              << (okCount > 0 ? "OK" : "ERROR") << ")\n"
              << std::flush;
    initialized_ = true;
}

void PgConnectionPool::shutdown()
{
    std::lock_guard<std::mutex> lock(mutex_);
    while (!pool_.empty())
    {
        PGconn *c = pool_.front();
        pool_.pop();
        if (c != nullptr)
        {
            PQfinish(c);
        }
    }
    initialized_ = false;
}

PGconn *PgConnectionPool::acquire()
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (!initialized_)
    {
        connInfo_ = EngineConfig::instance().buildPgConnInfo();
        for (size_t i = 0; i < EngineConfig::instance().pgPoolSize; ++i)
        {
            pool_.push(PQconnectdb(connInfo_.c_str()));
        }
        initialized_ = true;
    }
    cv_.wait(lock, [this]() { return !pool_.empty(); });
    PGconn *conn = pool_.front();
    pool_.pop();
    lock.unlock();

    if (conn == nullptr || PQstatus(conn) != CONNECTION_OK)
    {
        if (conn != nullptr)
        {
            PQreset(conn);
        }
        else
        {
            conn = PQconnectdb(connInfo_.c_str());
        }
    }
    return conn;
}

void PgConnectionPool::release(PGconn *conn)
{
    std::lock_guard<std::mutex> lock(mutex_);
    pool_.push(conn);
    cv_.notify_one();
}

ScopedPgConn::ScopedPgConn() : conn_(PgConnectionPool::instance().acquire())
{
}

ScopedPgConn::~ScopedPgConn()
{
    if (conn_ != nullptr)
    {
        PgConnectionPool::instance().release(conn_);
        conn_ = nullptr;
    }
}

PgResult ScopedPgConn::execParams(const std::string &sql, const std::vector<std::optional<std::string>> &params) const
{
    std::vector<const char *> values;
    values.reserve(params.size());
    for (const auto &p : params)
    {
        values.push_back(p.has_value() ? p->c_str() : nullptr);
    }
    PGresult *res = PQexecParams(
        conn_,
        sql.c_str(),
        static_cast<int>(params.size()),
        nullptr,
        values.data(),
        nullptr,
        nullptr,
        0);
    return PgResult(res);
}

PgResult ScopedPgConn::execSimple(const std::string &sql) const
{
    return PgResult(PQexec(conn_, sql.c_str()));
}

PgTransaction::PgTransaction(const ScopedPgConn &conn) : conn_(conn)
{
    auto res = conn_.execSimple("BEGIN");
    active_ = res.ok();
}

PgTransaction::~PgTransaction()
{
    if (active_)
    {
        rollback();
    }
}

bool PgTransaction::commit()
{
    if (!active_)
    {
        return false;
    }
    auto res = conn_.execSimple("COMMIT");
    active_ = false;
    return res.ok();
}

void PgTransaction::rollback()
{
    if (active_)
    {
        (void)conn_.execSimple("ROLLBACK");
        active_ = false;
    }
}

void WriteAuditLog(
    const ScopedPgConn &conn,
    const std::string &realmId,
    std::optional<int64_t> actorCharId,
    std::optional<int64_t> adminAccountId,
    std::optional<int64_t> targetAccountId,
    std::optional<int64_t> targetCharId,
    const std::string &actionType,
    const std::string &sourceEntity,
    const std::string &targetEntity,
    std::optional<int32_t> itemDefId,
    int64_t amount,
    const std::string &details,
    const Json::Value &meta)
{
    std::vector<std::optional<std::string>> params = {
        realmId,
        actorCharId.has_value() ? std::optional<std::string>(std::to_string(*actorCharId)) : std::nullopt,
        adminAccountId.has_value() ? std::optional<std::string>(std::to_string(*adminAccountId)) : std::nullopt,
        targetAccountId.has_value() ? std::optional<std::string>(std::to_string(*targetAccountId)) : std::nullopt,
        targetCharId.has_value() ? std::optional<std::string>(std::to_string(*targetCharId)) : std::nullopt,
        actionType,
        sourceEntity,
        targetEntity,
        itemDefId.has_value() ? std::optional<std::string>(std::to_string(*itemDefId)) : std::nullopt,
        std::to_string(amount),
        details,
        JsonToString(meta)};

    (void)conn.execParams(
        "INSERT INTO audit_logs ("
        "realm_id, actor_char_id, admin_account_id, target_account_id, target_char_id, "
        "action_type, source_entity, target_entity, item_def_id, amount, details, meta"
        ") VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12::jsonb)",
        params);
}

} // namespace sarp::core

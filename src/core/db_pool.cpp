#include "core/db_pool.hpp"
#include "core/config.hpp"

#include <cstdlib>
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
    for (size_t i = 0; i < poolSize; ++i)
    {
        PGconn *conn = PQconnectdb(connInfo_.c_str());
        pool_.push(conn);
    }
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

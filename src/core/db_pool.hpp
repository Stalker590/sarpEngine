#pragma once

#include <json/json.h>
#include <libpq-fe.h>

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <vector>

namespace sarp::core
{

class PgResult
{
public:
    explicit PgResult(PGresult *res);
    ~PgResult();

    PgResult(const PgResult &) = delete;
    PgResult &operator=(const PgResult &) = delete;
    PgResult(PgResult &&other) noexcept;
    PgResult &operator=(PgResult &&other) noexcept;

    bool ok() const;
    int rowCount() const;
    int colCount() const;
    std::string colName(int col) const;
    Oid colOid(int col) const;
    int affectedRows() const;
    std::string errorMessage() const;

    bool isNull(int row, int col) const;
    std::string getString(int row, int col) const;
    std::string getStringByName(int row, const std::string &colName) const;
    int64_t getInt64(int row, int col, int64_t defVal = 0) const;
    int64_t getInt64ByName(int row, const std::string &colName, int64_t defVal = 0) const;
    int32_t getInt32(int row, int col, int32_t defVal = 0) const;
    int32_t getInt32ByName(int row, const std::string &colName, int32_t defVal = 0) const;
    double getDouble(int row, int col, double defVal = 0.0) const;
    double getDoubleByName(int row, const std::string &colName, double defVal = 0.0) const;
    bool getBool(int row, int col, bool defVal = false) const;
    bool getBoolByName(int row, const std::string &colName, bool defVal = false) const;
    Json::Value getJsonByName(int row, const std::string &colName) const;

private:
    PGresult *res_{nullptr};
};

class PgConnectionPool
{
public:
    static PgConnectionPool &instance();

    void initialize(const std::string &connInfo, size_t poolSize);
    void shutdown();

    PGconn *acquire();
    void release(PGconn *conn);

private:
    PgConnectionPool() = default;

    std::string connInfo_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<PGconn *> pool_;
    bool initialized_{false};
};

class ScopedPgConn
{
public:
    ScopedPgConn();
    ~ScopedPgConn();

    ScopedPgConn(const ScopedPgConn &) = delete;
    ScopedPgConn &operator=(const ScopedPgConn &) = delete;

    PGconn *get() const
    {
        return conn_;
    }

    PgResult execParams(const std::string &sql, const std::vector<std::optional<std::string>> &params) const;
    PgResult execSimple(const std::string &sql) const;

private:
    PGconn *conn_{nullptr};
};

class PgTransaction
{
public:
    explicit PgTransaction(const ScopedPgConn &conn);
    ~PgTransaction();

    PgTransaction(const PgTransaction &) = delete;
    PgTransaction &operator=(const PgTransaction &) = delete;

    bool commit();
    void rollback();

private:
    const ScopedPgConn &conn_;
    bool active_{false};
};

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
    const Json::Value &meta = Json::Value(Json::objectValue));

} // namespace sarp::core

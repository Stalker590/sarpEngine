#pragma once

#include <drogon/drogon.h>
#include <json/json.h>

#include <cstdint>
#include <optional>
#include <string>

namespace sarp::core
{

struct EngineConfig
{
    std::string pgHost{"sarp-postgres"};
    uint16_t pgPort{5432};
    std::string pgDatabase{"sarp_core"};
    std::string pgUser{"sarp_engine"};
    std::string pgPassword{"sarp_pg_secret_dev_2026"};
    size_t pgPoolSize{16};

    std::string bindAddress{"0.0.0.0"};
    uint16_t bindPort{8080};
    size_t threadCount{8};
    std::string defaultRealmId{"sa_main"};

    std::string bridgeSecret{"sarp_bridge_shared_hmac_secret_2026"};
    std::string jwtSecret{"sarp_jwt_hmac_sha256_secret_2026"};

    uint32_t argon2TimeCost{3};
    uint32_t argon2MemoryKb{65536};
    uint32_t argon2Parallelism{2};

    static const EngineConfig &instance();
    static void loadFromEnvAndFile(const std::string &configFilePath);
    std::string buildPgConnInfo() const;
};

struct JwtClaims
{
    int64_t accountId{0};
    int64_t charId{0};
    std::string realmId{"sa_main"};
    bool isRoot{false};
    int64_t expiresAt{0};
};

struct RequestAuthContext
{
    bool authorized{false};
    bool isBridge{false};
    int64_t accountId{0};
    int64_t charId{0};
    std::string realmId{"sa_main"};
    std::string errorReason;
};

// High-entropy unique identifier generators
std::string GenerateSSN();
std::string GenerateVIN();
std::string GenerateIBAN();
int64_t GenerateWeaponSerial();
std::string GeneratePhoneNumber();
std::string GenerateSessionToken();

// Cryptographic password hashing & verification (Argon2id + bcrypt compatibility)
std::string HashPassword(const std::string &plainPassword);
bool VerifyPassword(const std::string &plainPassword, const std::string &storedHash);

// JWT HS256 signing & verification
std::string CreateJwtToken(int64_t accountId, int64_t charId, const std::string &realmId, bool isRoot, int64_t ttlSeconds = 86400);
std::optional<JwtClaims> VerifyJwtToken(const std::string &token);

// Request authentication & realm extraction
RequestAuthContext AuthenticateRequest(const drogon::HttpRequestPtr &req, const Json::Value *bodyJson = nullptr);

// JSON serialization helpers
std::string JsonToString(const Json::Value &val);
Json::Value ParseJsonOrDefault(const std::string &raw);

} // namespace sarp::core

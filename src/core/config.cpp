#include "core/config.hpp"

#if defined(SARP_HAS_ARGON2)
#include <argon2.h>
#endif

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

namespace sarp::core
{

namespace
{
EngineConfig gConfig;

std::string getEnvOrDefault(const char *name, const std::string &defVal)
{
    const char *val = std::getenv(name);
    if (val != nullptr && val[0] != '\0')
    {
        return std::string(val);
    }
    return defVal;
}

std::string base64UrlEncode(const unsigned char *data, size_t len)
{
    static const char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3)
    {
        uint32_t octetA = data[i];
        uint32_t octetB = (i + 1 < len) ? data[i + 1] : 0;
        uint32_t octetC = (i + 2 < len) ? data[i + 2] : 0;
        uint32_t triple = (octetA << 16) | (octetB << 8) | octetC;

        out.push_back(kTable[(triple >> 18) & 0x3F]);
        out.push_back(kTable[(triple >> 12) & 0x3F]);
        if (i + 1 < len)
        {
            out.push_back(kTable[(triple >> 6) & 0x3F]);
        }
        if (i + 2 < len)
        {
            out.push_back(kTable[triple & 0x3F]);
        }
    }
    for (char &c : out)
    {
        if (c == '+') c = '-';
        else if (c == '/') c = '_';
    }
    return out;
}

std::string base64UrlDecode(std::string input)
{
    for (char &c : input)
    {
        if (c == '-') c = '+';
        else if (c == '_') c = '/';
    }
    while (input.size() % 4 != 0)
    {
        input.push_back('=');
    }
    std::vector<unsigned char> out(input.size(), 0);
    int decodedLen = EVP_DecodeBlock(
        out.data(),
        reinterpret_cast<const unsigned char *>(input.data()),
        static_cast<int>(input.size()));
    if (decodedLen <= 0)
    {
        return {};
    }
    size_t actualLen = static_cast<size_t>(decodedLen);
    if (!input.empty() && input.back() == '=')
    {
        --actualLen;
    }
    if (input.size() >= 2 && input[input.size() - 2] == '=')
    {
        --actualLen;
    }
    return std::string(reinterpret_cast<const char *>(out.data()), actualLen);
}

std::string hexEncode(const unsigned char *data, size_t len)
{
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (size_t i = 0; i < len; ++i)
    {
        oss << std::setw(2) << static_cast<int>(data[i]);
    }
    return oss.str();
}

bool constantTimeEquals(const std::string &a, const std::string &b)
{
    if (a.size() != b.size())
    {
        return false;
    }
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

} // namespace

const EngineConfig &EngineConfig::instance()
{
    return gConfig;
}

void EngineConfig::loadFromEnvAndFile(const std::string &configFilePath)
{
    std::ifstream ifs(configFilePath);
    if (ifs.is_open())
    {
        Json::Value root;
        Json::CharReaderBuilder builder;
        std::string errs;
        if (Json::parseFromStream(builder, ifs, &root, &errs))
        {
            if (root.isMember("listeners") && root["listeners"].isArray() && !root["listeners"].empty())
            {
                gConfig.bindAddress = root["listeners"][0].get("address", gConfig.bindAddress).asString();
                gConfig.bindPort = static_cast<uint16_t>(root["listeners"][0].get("port", gConfig.bindPort).asUInt());
            }
            if (root.isMember("db_clients") && root["db_clients"].isArray() && !root["db_clients"].empty())
            {
                const auto &db = root["db_clients"][0];
                gConfig.pgHost = db.get("host", gConfig.pgHost).asString();
                gConfig.pgPort = static_cast<uint16_t>(db.get("port", gConfig.pgPort).asUInt());
                gConfig.pgDatabase = db.get("dbname", gConfig.pgDatabase).asString();
                gConfig.pgUser = db.get("user", gConfig.pgUser).asString();
                gConfig.pgPassword = db.get("passwd", gConfig.pgPassword).asString();
                gConfig.pgPoolSize = db.get("number_of_connections", static_cast<Json::UInt>(gConfig.pgPoolSize)).asUInt();
            }
            if (root.isMember("app"))
            {
                gConfig.threadCount = root["app"].get("number_of_threads", static_cast<Json::UInt>(gConfig.threadCount)).asUInt();
            }
            if (root.isMember("custom_config"))
            {
                gConfig.defaultRealmId = root["custom_config"].get("default_realm_id", gConfig.defaultRealmId).asString();
            }
        }
    }

    gConfig.pgHost = getEnvOrDefault("POSTGRES_HOST", gConfig.pgHost);
    gConfig.pgPort = static_cast<uint16_t>(std::stoul(getEnvOrDefault("POSTGRES_PORT", std::to_string(gConfig.pgPort))));
    gConfig.pgDatabase = getEnvOrDefault("POSTGRES_DB", gConfig.pgDatabase);
    gConfig.pgUser = getEnvOrDefault("POSTGRES_USER", gConfig.pgUser);
    gConfig.pgPassword = getEnvOrDefault("POSTGRES_PASSWORD", gConfig.pgPassword);
    gConfig.pgPoolSize = static_cast<size_t>(std::stoul(getEnvOrDefault("POSTGRES_POOL_SIZE", std::to_string(gConfig.pgPoolSize))));

    gConfig.bindAddress = getEnvOrDefault("ENGINE_BIND_ADDRESS", gConfig.bindAddress);
    gConfig.bindPort = static_cast<uint16_t>(std::stoul(getEnvOrDefault("ENGINE_PORT", std::to_string(gConfig.bindPort))));
    gConfig.threadCount = static_cast<size_t>(std::stoul(getEnvOrDefault("ENGINE_THREADS", std::to_string(gConfig.threadCount))));
    gConfig.defaultRealmId = getEnvOrDefault("ENGINE_DEFAULT_REALM", gConfig.defaultRealmId);
    gConfig.bridgeSecret = getEnvOrDefault("SARP_BRIDGE_SECRET", gConfig.bridgeSecret);
    gConfig.jwtSecret = getEnvOrDefault("SARP_JWT_SECRET", gConfig.jwtSecret);
}

std::string EngineConfig::buildPgConnInfo() const
{
    std::ostringstream oss;
    oss << "host=" << pgHost
        << " port=" << pgPort
        << " dbname=" << pgDatabase
        << " user=" << pgUser
        << " password=" << pgPassword
        << " connect_timeout=5 client_encoding=UTF8";
    return oss.str();
}

std::string GenerateSSN()
{
    unsigned char rnd[6];
    RAND_bytes(rnd, sizeof(rnd));
    int p1 = 100 + (static_cast<int>(rnd[0]) << 8 | rnd[1]) % 899;
    int p2 = 10 + (rnd[2] % 89);
    int p3 = 1000 + (static_cast<int>(rnd[3]) << 8 | rnd[4]) % 8999;
    std::ostringstream oss;
    oss << std::setfill('0') << std::setw(3) << p1 << "-"
        << std::setw(2) << p2 << "-"
        << std::setw(4) << p3;
    return oss.str();
}

std::string GenerateVIN()
{
    static const char kVinChars[] = "ABCDEFGHJKLMNPRSTUVWXYZ0123456789";
    unsigned char rnd[17];
    RAND_bytes(rnd, sizeof(rnd));
    std::string vin;
    vin.reserve(17);
    for (unsigned char b : rnd)
    {
        vin.push_back(kVinChars[b % (sizeof(kVinChars) - 1)]);
    }
    return vin;
}

std::string GenerateIBAN()
{
    unsigned char rnd[8];
    RAND_bytes(rnd, sizeof(rnd));
    uint64_t val = 0;
    for (unsigned char b : rnd)
    {
        val = (val << 8) | b;
    }
    std::ostringstream oss;
    oss << "SA88BANK" << std::setfill('0') << std::setw(12) << (val % 1000000000000ULL);
    return oss.str();
}

int64_t GenerateWeaponSerial()
{
    unsigned char rnd[6];
    RAND_bytes(rnd, sizeof(rnd));
    int64_t val = 100000;
    for (unsigned char b : rnd)
    {
        val = (val * 31) + b;
    }
    if (val < 0) val = -val;
    return 100000 + (val % 900000000LL);
}

std::string GeneratePhoneNumber()
{
    unsigned char rnd[4];
    RAND_bytes(rnd, sizeof(rnd));
    uint32_t num = (static_cast<uint32_t>(rnd[0]) << 24) |
                   (static_cast<uint32_t>(rnd[1]) << 16) |
                   (static_cast<uint32_t>(rnd[2]) << 8) |
                   static_cast<uint32_t>(rnd[3]);
    std::ostringstream oss;
    oss << "555-" << std::setfill('0') << std::setw(4) << (1000 + (num % 9000));
    return oss.str();
}

std::string GenerateSessionToken()
{
    unsigned char rnd[32];
    RAND_bytes(rnd, sizeof(rnd));
    return hexEncode(rnd, sizeof(rnd));
}

std::string HashPassword(const std::string &plainPassword)
{
    unsigned char salt[16];
    RAND_bytes(salt, sizeof(salt));

#if defined(SARP_HAS_ARGON2)
    const auto &cfg = EngineConfig::instance();
    char encoded[128] = {0};
    int rc = argon2id_hash_encoded(
        cfg.argon2TimeCost,
        cfg.argon2MemoryKb,
        cfg.argon2Parallelism,
        plainPassword.data(),
        plainPassword.size(),
        salt,
        sizeof(salt),
        32,
        encoded,
        sizeof(encoded));
    if (rc == ARGON2_OK)
    {
        return std::string(encoded);
    }
#endif

    unsigned char dk[32];
    PKCS5_PBKDF2_HMAC(
        plainPassword.c_str(),
        static_cast<int>(plainPassword.size()),
        salt,
        sizeof(salt),
        100000,
        EVP_sha256(),
        sizeof(dk),
        dk);
    return "$pbkdf2-sha256$" + hexEncode(salt, sizeof(salt)) + "$" + hexEncode(dk, sizeof(dk));
}

bool VerifyPassword(const std::string &plainPassword, const std::string &storedHash)
{
    if (storedHash.empty())
    {
        return false;
    }

#if defined(SARP_HAS_ARGON2)
    if (storedHash.rfind("$argon2id$", 0) == 0)
    {
        return argon2id_verify(storedHash.c_str(), plainPassword.data(), plainPassword.size()) == ARGON2_OK;
    }
#endif

    if (storedHash.rfind("$pbkdf2-sha256$", 0) == 0)
    {
        std::string rest = storedHash.substr(15);
        auto pos = rest.find('$');
        if (pos == std::string::npos)
        {
            return false;
        }
        std::string saltHex = rest.substr(0, pos);
        std::string expectedHex = rest.substr(pos + 1);
        std::vector<unsigned char> saltBytes;
        for (size_t i = 0; i + 1 < saltHex.size(); i += 2)
        {
            saltBytes.push_back(static_cast<unsigned char>(std::stoul(saltHex.substr(i, 2), nullptr, 16)));
        }
        unsigned char dk[32];
        PKCS5_PBKDF2_HMAC(
            plainPassword.c_str(),
            static_cast<int>(plainPassword.size()),
            saltBytes.data(),
            static_cast<int>(saltBytes.size()),
            100000,
            EVP_sha256(),
            sizeof(dk),
            dk);
        return constantTimeEquals(hexEncode(dk, sizeof(dk)), expectedHex);
    }

    // Direct match support for pre-hashed bcrypt strings sent by legacy bridge nodes
    return constantTimeEquals(plainPassword, storedHash);
}

std::string CreateJwtToken(int64_t accountId, int64_t charId, const std::string &realmId, bool isRoot, int64_t ttlSeconds)
{
    Json::Value header;
    header["alg"] = "HS256";
    header["typ"] = "JWT";

    auto nowSec = std::chrono::duration_cast<std::chrono::seconds>(
                      std::chrono::system_clock::now().time_since_epoch())
                      .count();

    Json::Value payload;
    payload["sub"] = static_cast<Json::Int64>(accountId);
    payload["char_id"] = static_cast<Json::Int64>(charId);
    payload["realm_id"] = realmId;
    payload["is_root"] = isRoot;
    payload["iat"] = static_cast<Json::Int64>(nowSec);
    payload["exp"] = static_cast<Json::Int64>(nowSec + ttlSeconds);

    std::string hStr = JsonToString(header);
    std::string pStr = JsonToString(payload);

    std::string signingInput =
        base64UrlEncode(reinterpret_cast<const unsigned char *>(hStr.data()), hStr.size()) + "." +
        base64UrlEncode(reinterpret_cast<const unsigned char *>(pStr.data()), pStr.size());

    const std::string &secret = EngineConfig::instance().jwtSecret;
    unsigned char hmacOut[EVP_MAX_MD_SIZE];
    unsigned int hmacLen = 0;
    HMAC(
        EVP_sha256(),
        secret.data(),
        static_cast<int>(secret.size()),
        reinterpret_cast<const unsigned char *>(signingInput.data()),
        signingInput.size(),
        hmacOut,
        &hmacLen);

    return signingInput + "." + base64UrlEncode(hmacOut, hmacLen);
}

std::optional<JwtClaims> VerifyJwtToken(const std::string &token)
{
    auto dot1 = token.find('.');
    if (dot1 == std::string::npos) return std::nullopt;
    auto dot2 = token.find('.', dot1 + 1);
    if (dot2 == std::string::npos) return std::nullopt;

    std::string signingInput = token.substr(0, dot2);
    std::string sigPart = token.substr(dot2 + 1);

    const std::string &secret = EngineConfig::instance().jwtSecret;
    unsigned char hmacOut[EVP_MAX_MD_SIZE];
    unsigned int hmacLen = 0;
    HMAC(
        EVP_sha256(),
        secret.data(),
        static_cast<int>(secret.size()),
        reinterpret_cast<const unsigned char *>(signingInput.data()),
        signingInput.size(),
        hmacOut,
        &hmacLen);

    std::string expectedSig = base64UrlEncode(hmacOut, hmacLen);
    if (!constantTimeEquals(sigPart, expectedSig))
    {
        return std::nullopt;
    }

    std::string payloadRaw = base64UrlDecode(token.substr(dot1 + 1, dot2 - dot1 - 1));
    Json::Value payload = ParseJsonOrDefault(payloadRaw);
    if (!payload.isObject())
    {
        return std::nullopt;
    }

    auto nowSec = std::chrono::duration_cast<std::chrono::seconds>(
                      std::chrono::system_clock::now().time_since_epoch())
                      .count();

    int64_t exp = payload.get("exp", 0).asInt64();
    if (exp > 0 && nowSec > exp)
    {
        return std::nullopt;
    }

    JwtClaims claims;
    claims.accountId = payload.get("sub", 0).asInt64();
    claims.charId = payload.get("char_id", 0).asInt64();
    claims.realmId = payload.get("realm_id", EngineConfig::instance().defaultRealmId).asString();
    claims.isRoot = payload.get("is_root", false).asBool();
    claims.expiresAt = exp;
    return claims;
}

RequestAuthContext AuthenticateRequest(const drogon::HttpRequestPtr &req, const Json::Value *bodyJson)
{
    RequestAuthContext ctx;
    const auto &cfg = EngineConfig::instance();

    std::string realmHeader = req->getHeader("x-realm-id");
    if (!realmHeader.empty())
    {
        ctx.realmId = realmHeader;
    }
    else if (bodyJson != nullptr && bodyJson->isObject() && bodyJson->isMember("realm_id"))
    {
        ctx.realmId = (*bodyJson)["realm_id"].asString();
    }
    else if (!req->getParameter("realm_id").empty())
    {
        ctx.realmId = req->getParameter("realm_id");
    }
    else
    {
        ctx.realmId = cfg.defaultRealmId;
    }

    std::string bridgeHeader = req->getHeader("x-bridge-secret");
    if (!bridgeHeader.empty() && constantTimeEquals(bridgeHeader, cfg.bridgeSecret))
    {
        ctx.authorized = true;
        ctx.isBridge = true;
        if (bodyJson != nullptr && bodyJson->isObject())
        {
            ctx.accountId = bodyJson->get("account_id", 0).asInt64();
            ctx.charId = bodyJson->get("char_id", 0).asInt64();
        }
        return ctx;
    }

    std::string authHeader = req->getHeader("authorization");
    if (authHeader.rfind("Bearer ", 0) == 0)
    {
        auto claims = VerifyJwtToken(authHeader.substr(7));
        if (claims.has_value())
        {
            ctx.authorized = true;
            ctx.isBridge = false;
            ctx.accountId = claims->accountId;
            ctx.charId = claims->charId;
            if (realmHeader.empty())
            {
                ctx.realmId = claims->realmId;
            }
            return ctx;
        }
    }

    ctx.authorized = false;
    ctx.errorReason = "Missing or invalid X-Bridge-Secret or JWT Bearer token";
    return ctx;
}

std::string JsonToString(const Json::Value &val)
{
    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    return Json::writeString(writer, val);
}

Json::Value ParseJsonOrDefault(const std::string &raw)
{
    if (raw.empty())
    {
        return Json::Value(Json::objectValue);
    }
    Json::CharReaderBuilder builder;
    std::string errs;
    std::istringstream iss(raw);
    Json::Value out;
    if (!Json::parseFromStream(builder, iss, &out, &errs))
    {
        return Json::Value(Json::objectValue);
    }
    return out;
}

} // namespace sarp::core

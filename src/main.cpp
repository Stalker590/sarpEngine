#include "controllers/api_controllers.hpp"
#include "core/config.hpp"
#include "core/db_pool.hpp"

#include <drogon/drogon.h>

#include <csignal>
#include <cstdio>
#include <iostream>

namespace
{
void handleSignal(int)
{
    drogon::app().quit();
}
} // namespace

int main(int argc, char *argv[])
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    std::string configPath = "config.json";
    if (argc > 1 && argv[1] != nullptr)
    {
        configPath = argv[1];
    }

    sarp::core::EngineConfig::loadFromEnvAndFile(configPath);
    const auto &cfg = sarp::core::EngineConfig::instance();

    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    if ( argc > 1 && std::string(argv[1]) == "--self-check" )
    {
        std::cout << "[sarpEngine] Self-check OK (default_realm=" << cfg.defaultRealmId
                  << ", port=" << cfg.bindPort << ")\n";
        return 0;
    }

    std::cout << "[sarpEngine] Initializing PostgreSQL 16 connection pool ("
              << cfg.pgUser << "@" << cfg.pgHost << ":" << cfg.pgPort << "/" << cfg.pgDatabase
              << ", pool_size=" << cfg.pgPoolSize << ")...\n";

    sarp::core::PgConnectionPool::instance().initialize(cfg.buildPgConnInfo(), cfg.pgPoolSize);

#if !defined(SARP_USE_SYSTEM_DROGON)
    sarp::controllers::CoreApiController::initPathRouting();
#endif

    std::cout << "[sarpEngine] Listening on http://" << cfg.bindAddress << ":" << cfg.bindPort
              << "/api/v1 (threads=" << cfg.threadCount << ", default_realm=" << cfg.defaultRealmId << ")\n";

    drogon::app()
        .addListener(cfg.bindAddress, cfg.bindPort)
        .setThreadNum(cfg.threadCount)
        .run();

    sarp::core::PgConnectionPool::instance().shutdown();
    return 0;
}

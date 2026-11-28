cmake_minimum_required(VERSION 3.20)
project(sarpEngine VERSION 1.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_options(
    -Wall
    -Wextra
    -Werror
    -Wpedantic
    -Wno-unused-parameter
)

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
find_package(OpenSSL REQUIRED)

pkg_check_modules(LIBPQ REQUIRED IMPORTED_TARGET libpq)
pkg_check_modules(JSONCPP REQUIRED IMPORTED_TARGET jsoncpp)
pkg_check_modules(ARGON2 QUIET IMPORTED_TARGET libargon2)

find_package(Drogon QUIET)

set(SARP_ENGINE_SOURCES
    src/main.cpp
    src/core/config.cpp
    src/core/db_pool.cpp
    src/domain/role_registry.cpp
    src/services/auth_rbac_service.cpp
    src/services/storage_service.cpp
    src/services/character_service.cpp
    src/services/economy_service.cpp
    src/services/world_service.cpp
    src/controllers/api_controllers.cpp
)

add_executable(sarp_engine ${SARP_ENGINE_SOURCES})

target_include_directories(sarp_engine PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(sarp_engine PRIVATE
    Threads::Threads
    OpenSSL::SSL
    OpenSSL::Crypto
    PkgConfig::LIBPQ
    PkgConfig::JSONCPP
)

if(ARGON2_FOUND)
    target_compile_definitions(sarp_engine PRIVATE SARP_HAS_ARGON2=1)
    target_link_libraries(sarp_engine PRIVATE PkgConfig::ARGON2)
endif()

if(Drogon_FOUND)
    target_compile_definitions(sarp_engine PRIVATE SARP_USE_SYSTEM_DROGON=1)
    target_link_libraries(sarp_engine PRIVATE Drogon::Drogon)
endif()

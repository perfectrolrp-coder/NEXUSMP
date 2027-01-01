#pragma once
#include <cstdint>
#include "engine/physics.hpp"
#include <string>
namespace engine {
struct Config {
    std::string bind = "127.0.0.1";
    std::uint16_t port = 7777;
    unsigned maxPlayers = 64, tickRate = 30, timeoutSeconds = 30, streamDistance = 300, chatRadius = 20;
    std::string hostname = "NEXUS-MP | Development";
    std::string gamemode = "Native prototype";
    std::string language = "Espanol";
    bool legacyQueries = true, legacyPlayerQueries = false, legacyHandshake = false, legacyAuth = false, legacyJoin = false, legacyInit = false, legacySpawn = false;
    std::string plugin;
    std::string luaScript;
    std::string luaLibrary;
    std::string pawnScript;
    std::string storagePath,storageLibrary;
    bool combat=false,dualScripting=false,mysqlEnabled=false,allowRemoteDevelopment=false,chatAutoBroadcast=true,rpChatCommands=true;
    std::string mysqlLibrary;
    PhysicsSettings physics;
    static Config load(const std::string& path);
};
}

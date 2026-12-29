#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace core {
struct EndpointConfig {
    std::string bind = "0.0.0.0";
    uint16_t port = 0;
    std::string publicHost = "127.0.0.1";
};

struct LogConfig {
    std::string level = "info";
    bool color = true;
    std::string file;
    bool packets = false;
    bool packetBodies = false;
};

struct HotfixConfig {
    std::string file = "config/hotfix.json";
    bool enableDesignDataUpdate = true;
    bool enableVideoUpdate = true;
    bool sendResourceUrls = true;
    bool fetchRemote = false;
};

struct PlayerDefaults {
    uint32_t uid = 1337;
    std::string name = "Capybara";
    std::string signature = "powered by CapySR";
    uint32_t level = 70;
    uint32_t worldLevel = 6;
    uint32_t headIcon = 201001;
    uint32_t stamina = 240;
    uint32_t hcoin = 999999;
    uint32_t scoin = 99999999;
    uint32_t mcoin = 0;
};

struct PathsConfig {
    std::string srtoolsFile = "data/freesr-data.json";
    std::string playerFile = "data/player.json";
    std::vector<std::string> dataSources{"resources/excel-4.8.52", "resources/excel",
                                         "resources/excel-4.6.51", "resources/excel-4.6.53",
                                         "resources/excel-4.7.51", "resources/excel-beta"};
    std::string sceneRes = "resources/res.json";
    std::string anchors = "resources/Anchor.json";
    std::string sections = "resources/Sections.json";
    std::string techniques = "resources/Techniques.json";
    std::string resources = "resources";
};

struct WarpBanner {
    uint32_t id = 0;
    uint32_t featured = 0;
};

struct GameplayConfig {
    std::string battleSource = "auto";
    bool globalBuffs = true;
    bool unlockAllChallenges = true;
    uint32_t horizEnhanceChoices = 3;
    uint32_t mainCharacter = 8008;
    uint32_t marchType = 1224;
    std::vector<uint32_t> skipMissions;
    std::vector<WarpBanner> limitedWarpPools;
    uint32_t standardWarpFeatured = 0;

    bool missionSkipped(uint32_t id) const {
        return std::find(skipMissions.begin(), skipMissions.end(), id) != skipMissions.end();
    }
};

struct Config {
    std::string serverName = "CapySR";
    EndpointConfig http{"0.0.0.0", 21000, "127.0.0.1"};
    EndpointConfig game{"0.0.0.0", 23301, "127.0.0.1"};
    LogConfig log;
    HotfixConfig hotfix;
    PlayerDefaults player;
    PathsConfig paths;
    GameplayConfig gameplay;

    static Config& get();
    bool load(const std::string& path);
};
}

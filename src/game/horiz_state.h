#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

#include "game/scene.h"
#include "game/srtools.h"

namespace game {
struct HorizStars {
    uint32_t regular = 0;
    uint32_t color = 0;
};

struct HorizFighter {
    uint32_t avatarId = 0;
    uint32_t level = 0;
    uint32_t skinId = 0;
    uint32_t enhanceLevel = 0;
    std::optional<Lightcone> lightcone;
    std::vector<Relic> relics;
};

struct HorizRecord {
    std::vector<HorizFighter> team;
    uint32_t regularProgress = 0;
    uint32_t colorProgress = 0;
    bool regularMet = false;
    bool colorMet = false;
    uint32_t enhancedAvatar = 0;

    bool has(uint32_t avatarId) const;
    std::vector<uint32_t> members() const;
};

using HorizRecords = std::map<uint32_t, HorizRecord>;

struct HorizRun {
    bool active = false;
    uint32_t groupId = 0;
    uint32_t mapId = 0;
    std::vector<uint32_t> roster;
    std::vector<uint32_t> startEnhances;
    std::map<uint32_t, std::vector<uint32_t>> plans;
    HorizRecords records;
    std::vector<uint32_t> candidates;
    uint32_t refreshesUsed = 0;
    HorizStars startBest;
};

struct HorizArena {
    bool active = false;
    uint32_t nodeId = 0;
    std::vector<uint32_t> team;
    std::vector<uint32_t> party;
    uint32_t mpUsed = 0;
    uint32_t leader = 0;
    std::optional<HorizRecord> unconfirmed;
    SceneLocation origin;
    Position originPos;
};

struct HorizMapHistory {
    uint32_t times = 0;
    HorizRecords records;
};

struct HorizGroupHistory {
    std::map<uint32_t, HorizMapHistory> maps;
    std::set<uint32_t> takenRegular;
    std::set<uint32_t> takenColor;
};

struct HorizProgress {
    HorizRun run;
    uint32_t lastGroupId = 0;
    uint32_t lastMapId = 0;
    std::vector<uint32_t> lastRoster;
    std::map<uint32_t, HorizGroupHistory> groups;
};
}

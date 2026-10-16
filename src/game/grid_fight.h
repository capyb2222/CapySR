#pragma once

#include <cstdint>
#include <vector>

#include "proto/gen/protos.h"

namespace game {
namespace grid_fight {
enum class Phase { SelectingPortal, Preparing };

struct Run {
    uint32_t uniqueId = 0;
    uint32_t season = 0;
    uint32_t divisionId = 0;
    uint32_t tutorialProgressId = 0;
    bool overlock = false;

    Phase phase = Phase::SelectingPortal;
    uint32_t queuePosition = 1;

    uint32_t routeId = 0;
    uint32_t chapterId = 1;
    uint32_t sectionId = 1;
    std::vector<uint32_t> campIds;
    std::vector<uint32_t> portalOffer;

    uint32_t hp = 0;
    uint32_t maxHp = 0;
    uint32_t gold = 0;
    uint32_t level = 1;
    uint32_t exp = 0;
};

Run* find(uint32_t uid);
Run* start(uint32_t uid, uint32_t season, uint32_t divisionId, uint32_t tutorialProgressId,
           bool overlock);
void clear(uint32_t uid);

proto::GridFightCurrentInfo currentInfo(const Run& run);
}
}

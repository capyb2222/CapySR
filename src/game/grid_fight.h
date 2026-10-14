#pragma once

#include <cstdint>
#include <vector>

#include "proto/gen/protos.h"

namespace game {
namespace grid_fight {

// Where a run is waiting. Each of these but Preparing is a pending action the client
// has to answer before anything else unlocks.
enum class Phase { SelectingPortal, Preparing };

// One Currency Wars run. Lives in memory only; a run does not survive a restart.
struct Run {
    uint32_t uniqueId = 0;
    uint32_t season = 0;
    uint32_t divisionId = 0;
    uint32_t tutorialProgressId = 0;  // non-zero for a tutorial stage
    bool overlock = false;

    Phase phase = Phase::SelectingPortal;
    uint32_t queuePosition = 1;

    uint32_t routeId = 0;
    uint32_t chapterId = 1;
    uint32_t sectionId = 1;
    std::vector<uint32_t> campIds;  // one per chapter
    std::vector<uint32_t> portalOffer;

    uint32_t hp = 0;
    uint32_t maxHp = 0;
    uint32_t gold = 0;
    uint32_t level = 1;
    uint32_t exp = 0;
};

// The run of this player, or null.
Run* find(uint32_t uid);
// Replaces any run in progress. Null when the season or rank is not one we have.
Run* start(uint32_t uid, uint32_t season, uint32_t divisionId, uint32_t tutorialProgressId,
           bool overlock);
void clear(uint32_t uid);

proto::GridFightCurrentInfo currentInfo(const Run& run);

}  // namespace grid_fight
}  // namespace game

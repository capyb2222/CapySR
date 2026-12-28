#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "proto/gen/protos.h"

namespace game {
class Player;

struct SlotBuff {
    uint32_t slot = 0;
    uint32_t buffId = 0;
};

struct BattleRequest {
    uint32_t casterEntityId = 0;
    uint32_t attackedByEntityId = 0;
    uint32_t skillIndex = 0;
    std::vector<uint32_t> monsterEntityIds;
    std::vector<uint32_t> stageIds;
    uint32_t cocoonId = 0;
    uint32_t wave = 0;
    uint32_t staminaCost = 0;
    uint32_t mappingInfoId = 0;
    uint32_t worldLevel = 0;
    bool allowSrToolsOverride = false;

    std::vector<uint32_t> party;
    uint32_t mazeBuffId = 0;
    uint32_t stageBuffId = 0;
    std::vector<uint32_t> floorBuffIds;
    std::vector<SlotBuff> slotBuffs;
    uint32_t roundsLimit = 0;
    std::string battleType;
    uint32_t scoreSoFar = 0;
    std::vector<uint32_t> battleTargetIds;
};

namespace battle {
proto::SceneBattleInfo create(Player& player, const BattleRequest& request);

bool srToolsTakesOver(const Player& player, const BattleRequest& request);
}
}

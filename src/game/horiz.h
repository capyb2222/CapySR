#pragma once

#include <cstdint>
#include <vector>

#include "data/excel.h"
#include "game/scene.h"
#include "proto/gen/protos.h"

namespace net {
class Session;
}

namespace game {
class Player;
struct BattleRequest;

namespace horiz {
void dropStaleRun(Player& player);

proto::GetChallengeHorizDataScRsp overview(const Player& player);
proto::ChallengeHorizGroupData groupData(const Player& player, uint32_t groupId);
proto::ChallengeHorizRun run(const Player& player);
proto::ChallengeHorizController controller(const Player& player);
proto::ChallengeHorizPendingEnhance pendingEnhance(const Player& player);

uint32_t start(Player& player, uint32_t groupId, uint32_t mapId,
               const std::vector<uint32_t>& roster);
uint32_t replaceRoster(Player& player, const std::vector<uint32_t>& roster);
uint32_t finish(net::Session& session, Player& player);

uint32_t setPlan(Player& player, uint32_t nodeId, const std::vector<uint32_t>& team);
uint32_t checkNode(const Player& player, uint32_t nodeId, const std::vector<uint32_t>& team,
                   std::vector<uint32_t>& conflicts);
uint32_t startNode(net::Session& session, Player& player, uint32_t nodeId,
                   const std::vector<uint32_t>& team);
uint32_t restartNode(net::Session& session, Player& player);
uint32_t rollback(net::Session& session, Player& player, const std::vector<uint32_t>& nodeIds);
void confirmSettle(net::Session& session, Player& player, bool replace);

uint32_t chooseEnhance(Player& player, uint32_t avatarId);
uint32_t refreshEnhance(Player& player);

uint32_t takeRewards(Player& player, uint32_t groupId, uint32_t rewardLineId,
                     std::vector<proto::ChallengeHorizStarReward>& rewards,
                     std::vector<data::ItemStack>& granted);
void pushGroup(net::Session& session, const Player& player, uint32_t groupId);

proto::LineupInfo lineup(const Player& player);

const ChallengeArena* arena(const Player& player, ChallengeArena& storage);

void prepareBattle(const Player& player, BattleRequest& request);

bool battleFinished(net::Session& session, Player& player, const proto::PVEBattleResultCsReq& req);

void leave(net::Session& session, Player& player);
}
}

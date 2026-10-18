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

namespace challenge {
proto::GetChallengeScRsp history(const Player* player = nullptr);

proto::TakeChallengeRewardScRsp takeRewards(Player& player, uint32_t groupId,
                                            std::vector<data::ItemStack>& granted);

proto::GetChallengeGroupStatisticsScRsp statistics(const Player& player, uint32_t groupId);

proto::CurChallenge current(const Player& player);
void prepareBattle(const Player& player, BattleRequest& request);
proto::LineupInfo lineup(const Player& player, uint32_t stage);

const ChallengeArena* arena(const Player& player, ChallengeArena& storage);

bool enterArena(Player& player, proto::SceneInfo& out);

uint32_t stars(const Player& player);

bool battleFinished(net::Session& session, Player& player,
                    const proto::PVEBattleResultCsReq& req);

bool nextPhase(net::Session& session, Player& player, proto::SceneInfo& out);

void leave(net::Session& session, Player& player);

proto::LineupInfo extraLineup(const Player& player, const std::vector<uint32_t>& party,
                              proto::ExtraLineupType type, uint32_t leader = 0, uint32_t mpUsed = 0);
void putBack(net::Session& session, Player& player, uint32_t entryId, const Position& at);
}
}

#pragma once

#include <cstdint>
#include <vector>

#include "game/scene.h"
#include "proto/gen/protos.h"

namespace net {
class Session;
}

namespace game {
class Player;
struct BattleRequest;

namespace peak {
proto::GetChallengePeakDataScRsp overview(const Player& player);
proto::ChallengePeakGroup group(const Player& player, uint32_t groupId);
void pushGroup(net::Session& session, const Player& player, uint32_t groupId);

uint32_t start(Player& player, uint32_t peakId, uint32_t buffId, std::vector<uint32_t> team,
               proto::SceneInfo& out);

proto::LineupInfo lineup(const Player& player);

const ChallengeArena* arena(const Player& player, ChallengeArena& storage);

void prepareBattle(const Player& player, BattleRequest& request);

bool battleFinished(net::Session& session, Player& player,
                    const proto::PVEBattleResultCsReq& req);

void leave(net::Session& session, Player& player);
}
}

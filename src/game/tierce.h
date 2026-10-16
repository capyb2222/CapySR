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

namespace tierce {
proto::GetChallengeTierceDataScRsp history(const Player& player);
proto::ChallengeTierceChallengeInfo current(const Player& player);
proto::LineupInfo lineup(const Player& player, uint32_t stage);

void setLineups(Player& player, uint32_t tierceId,
                const std::vector<proto::ChallengeTierceStageLineupInfo>& stages);

uint32_t start(Player& player, uint32_t tierceId, bool single, uint32_t stageIndex,
               const std::vector<proto::ChallengeTierceStageLineupInfo>& stages,
               proto::SceneInfo& out);

bool nextStage(net::Session& session, Player& player, proto::SceneInfo& out);
bool restart(net::Session& session, Player& player, proto::SceneInfo& out);

const ChallengeArena* arena(const Player& player, ChallengeArena& storage);

void prepareBattle(const Player& player, BattleRequest& request);

bool battleFinished(net::Session& session, Player& player,
                    const proto::PVEBattleResultCsReq& req);

void leave(net::Session& session, Player& player);
}
}

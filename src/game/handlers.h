#pragma once

#include <cstdint>

#include "proto/gen/protos.h"

namespace net {
class Session;
}

namespace game {
class Player;

inline uint32_t fail(proto::Retcode value) { return static_cast<uint32_t>(value); }

Player* playerOf(net::Session& session, const char* what);

void registerLoginHandlers();
void registerAvatarHandlers();
void registerInventoryHandlers();
void registerLineupHandlers();
void registerSceneHandlers();
void registerBattleHandlers();
void registerMissionHandlers();
void registerTalkHandlers();
void registerChallengeHandlers();
void registerTierceHandlers();
void registerPeakHandlers();
void registerHorizHandlers();
void registerGachaHandlers();
void registerShopHandlers();
void registerCollectionHandlers();
void registerChatHandlers();
void registerGridFightHandlers();
void registerModuleHandlers();
void registerMiscHandlers();

void registerAllHandlers();
}

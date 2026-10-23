#pragma once

#include <cstdint>
#include <vector>

namespace net {
class Session;
}

namespace proto {
struct MotionInfo;
}

namespace game {
class Player;
struct SceneBuff;

namespace notify {
void lineupChanged(net::Session& session, Player& player);

void avatarChanged(net::Session& session, Player& player, uint32_t baseAvatarId,
                   const std::vector<uint32_t>& touchedEquipmentIds,
                   const std::vector<uint32_t>& touchedRelicIds);

void monstersRemoved(net::Session& session, Player& player,
                     const std::vector<uint32_t>& entityIds);

void buffsAdded(net::Session& session, const std::vector<SceneBuff>& buffs);
void summonAdded(net::Session& session, Player& player, const proto::MotionInfo& motion, uint32_t entityId,
                 uint32_t unitId, uint32_t casterEntityId, uint32_t attachEntityId, int32_t lifeTimeMs);
void summonsRemoved(net::Session& session, Player& player, const std::vector<uint32_t>& entityIds);
void buffsRemoved(net::Session& session, const std::vector<SceneBuff>& buffs);
}
}

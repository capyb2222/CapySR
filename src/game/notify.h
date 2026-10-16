#pragma once

#include <cstdint>
#include <vector>

namespace net {
class Session;
}

namespace game {
class Player;

namespace notify {
void lineupChanged(net::Session& session, Player& player);

void avatarChanged(net::Session& session, Player& player, uint32_t baseAvatarId,
                   const std::vector<uint32_t>& touchedEquipmentIds,
                   const std::vector<uint32_t>& touchedRelicIds);

void monstersRemoved(net::Session& session, Player& player,
                     const std::vector<uint32_t>& entityIds);
}
}

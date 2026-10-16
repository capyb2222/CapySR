#pragma once

#include <string>

namespace game {
class Player;

bool loadPlayerState(Player& player);
bool savePlayerState(const Player& player);
std::string playerStateJson(const Player& player);
}

#pragma once

#include <nlohmann/json.hpp>

#include "game/horiz_state.h"

namespace game {
void readHorizProgress(const nlohmann::json& saved, HorizProgress& progress);
nlohmann::json horizProgressJson(const HorizProgress& progress);
}

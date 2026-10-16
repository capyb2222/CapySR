#pragma once

#include <string>

#include "proto/gen/protos.h"

namespace game::lua {
proto::ClientDownloadDataScNotify push(std::string code);

std::string hideUi();
std::string showUi();
}

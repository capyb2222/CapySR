#pragma once

#include <cstdint>
#include <string>

namespace net {
class Session;
}

namespace game {
namespace rescue {
std::string unstick(net::Session& session, uint32_t entryId);

std::string relocate(uint32_t entryId);
}
}

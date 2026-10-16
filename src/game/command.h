#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace net {
class Session;
}

namespace game {
namespace command {
constexpr uint32_t kConsoleUid = 2000;

struct Entry {
    std::string_view name;
    std::string_view usage;
    std::string_view help;
};

const std::vector<Entry>& list();

std::vector<std::string> run(net::Session& session, std::string_view line);
}
}

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace proto {

struct DumpOptions {
    int maxDepth = 12;
    size_t maxBytes = 16 * 1024;
    size_t maxText = 96;
    size_t maxRepeated = 32;
};

bool known(std::string_view message);
std::string dump(std::string_view message, std::string_view body, const DumpOptions& options = {});

template <class T>
    requires requires { T::kName; }
std::string dump(const T& message, const DumpOptions& options = {}) {
    return dump(std::string_view(T::kName), message.serialize(), options);
}

}

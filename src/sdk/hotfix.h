#pragma once

#include <string>

namespace sdk {
struct HotfixUrls {
    std::string assetBundleUrl;
    std::string assetBundleUrlB;
    std::string exResourceUrl;
    std::string luaUrl;
    std::string ifixUrl;
    std::string ifixVersion;
    std::string luaVersion;

    bool empty() const { return assetBundleUrl.empty() && exResourceUrl.empty(); }
};

HotfixUrls lookupHotfix(const std::string& version);
void storeHotfix(const std::string& version, const HotfixUrls& urls);
}

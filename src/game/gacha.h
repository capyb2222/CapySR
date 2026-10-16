#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/config.h"
#include "data/excel.h"
#include "game/srtools.h"
#include "proto/gen/protos.h"

namespace game {
struct GachaPity {
    uint32_t sinceFive = 0;
    uint32_t sinceFour = 0;
    bool guaranteed = false;
    uint32_t total = 0;
};

struct GachaProgress {
    GachaPity standard;
    GachaPity character;
    GachaPity lightcone;

    GachaPity& forType(data::GachaType type);
};

struct GachaItemPools {
    std::vector<uint32_t> fiveStarAvatars;
    std::vector<uint32_t> fiveStarLightcones;
    std::vector<uint32_t> fourStarAvatars;
    std::vector<uint32_t> fourStarLightcones;
    std::vector<uint32_t> threeStarLightcones;

    bool complete() const;
};

GachaItemPools gachaItemPools(const data::Tables& tables);

struct GachaPull {
    uint32_t itemId = 0;
    uint32_t rarity = 3;
    bool avatar = false;
    bool featured = false;
    bool guaranteed = false;
};

using GachaRoll = std::function<double()>;
double gachaRoll();

std::vector<data::GachaPool> offeredGachaPools(const data::Tables& tables,
                                               const std::vector<core::WarpBanner>& limited);
std::optional<data::GachaPool> offeredGachaPool(const data::Tables& tables,
                                                const std::vector<core::WarpBanner>& limited,
                                                uint32_t gachaId);
data::GachaPool effectiveGachaPool(const data::GachaPool& pool, const data::Tables& tables,
                                   uint32_t standardFeatured);

std::vector<GachaPull> pullGacha(const data::GachaPool& pool, const GachaItemPools& items,
                                 GachaPity& pity, uint32_t count, const GachaRoll& roll);

proto::GachaItem gachaResult(const GachaPull& pull, const SrToolsData& roster);
}

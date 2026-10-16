#pragma once

#include <cstdint>
#include <vector>

#include "data/excel.h"
#include "proto/gen/protos.h"

namespace game {
class Player;

namespace shop {
int64_t periodOf(data::GoodsRefresh refresh, int64_t now);

uint32_t boughtTimes(const Player& player, const data::GoodsInfo& goods, int64_t now);

proto::GetShopListScRsp list(const Player& player, uint32_t shopType, int64_t now);

proto::BuyGoodsScRsp buy(Player& player, const proto::BuyGoodsCsReq& req, int64_t now,
                         std::vector<data::ItemStack>& changed);
}
}

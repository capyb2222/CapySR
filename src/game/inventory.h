#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "data/excel.h"
#include "proto/gen/protos.h"

namespace game {
class Player;

namespace inventory {
constexpr uint32_t kStellarJade = 1;
constexpr uint32_t kCredit = 2;
constexpr uint32_t kOneiricShard = 3;
constexpr uint32_t kStamina = 11;
constexpr uint32_t kReserveStamina = 12;
constexpr uint32_t kTrailblazeExp = 22;

void refreshStamina(Player& player, int64_t now);
int64_t nextRecoverTime(const Player& player);
void chargeStamina(Player& player, uint32_t cost, int64_t now);

void grant(Player& player, const std::vector<data::ItemStack>& items);
uint64_t held(const Player& player, uint32_t id);
bool spend(Player& player, const std::vector<data::ItemStack>& items);

const data::MappingInfo* dropTable(uint32_t mappingInfoId, uint32_t worldLevel);
std::vector<data::ItemStack> rollDrops(const data::MappingInfo& table,
                                       const std::function<double()>& roll);
std::vector<data::ItemStack> rewardItems(const data::RewardInfo& reward);
std::vector<data::ItemStack> merged(const std::vector<data::ItemStack>& items);

proto::ItemList itemList(const std::vector<data::ItemStack>& items);
proto::PlayerBasicInfo basicInfo(const Player& player);
proto::PlayerSyncScNotify sync(const Player& player, const std::vector<data::ItemStack>& changed);
proto::StaminaInfoScNotify staminaInfo(const Player& player);
}
}

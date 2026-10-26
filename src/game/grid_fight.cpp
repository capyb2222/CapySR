#include "game/grid_fight.h"

#include <algorithm>
#include <unordered_map>

#include "core/logger.h"
#include "core/util.h"
#include "data/grid_fight.h"
#include "game/battle.h"
#include "game/handlers.h"
#include "game/player.h"
#include "net/cmd_ids.h"
#include "net/session.h"

namespace game {
namespace grid_fight {
namespace {
using data::GridFight;
using data::GridFightNode;
using data::GridFightPlayerLevel;
using data::GridFightRole;

constexpr uint32_t kInitialGold = 10;
constexpr uint32_t kInitialPortalCount = 3;
constexpr uint32_t kInitialRoleCount = 4;
constexpr uint32_t kSupplyOfferCount = 5;
constexpr uint32_t kSupplyQueueAdvance = 4;
constexpr uint32_t kBenchStart = 14;
constexpr uint32_t kForegroundStart = 1;
constexpr uint32_t kForegroundEnd = 4;
constexpr uint32_t kActiveEnd = 13;
constexpr uint32_t kNodeMonster = 1;
constexpr uint32_t kNodeCampMonster = 2;
constexpr uint32_t kNodeEliteBranch = 3;
constexpr uint32_t kNodeBoss = 4;
constexpr uint32_t kNodeSupply = 5;

std::unordered_map<uint32_t, Run> runs;
uint32_t nextUniqueId = 1;

constexpr int32_t kSyncRemoveRole = 730;
constexpr int32_t kSyncItemValue = 1531;
constexpr int32_t kSyncMaxActive = 1583;
constexpr int32_t kSyncFinishPending = 1813;
constexpr int32_t kSyncKeepWin = 89;
constexpr int32_t kSyncAddEquipment = 1415;
constexpr int32_t kSyncRemoveEquipment = 1652;
constexpr int32_t kSyncAddForge = 1821;
constexpr int32_t kSyncRemoveForge = 703;
constexpr uint32_t kCraftedSource = 5;

void setItemValue(proto::GridFightSyncData& data, uint32_t value) {
    data.item_value = value;
    data.MNLCHEJKDHO_case = kSyncItemValue;
}

void setMaxActive(proto::GridFightSyncData& data, uint32_t value) {
    data.max_active_role_count = value;
    data.MNLCHEJKDHO_case = kSyncMaxActive;
}

void setFinishPending(proto::GridFightSyncData& data, uint32_t value) {
    data.finish_pending_action_pos = value;
    data.MNLCHEJKDHO_case = kSyncFinishPending;
}

void setKeepWin(proto::GridFightSyncData& data, uint32_t value) {
    data.keep_win_count = value;
    data.MNLCHEJKDHO_case = kSyncKeepWin;
}

void setRemoveRole(proto::GridFightSyncData& data, uint32_t uniqueId) {
    data.remove_role_unique_id = uniqueId;
    data.MNLCHEJKDHO_case = kSyncRemoveRole;
}

proto::GridFightEquipmentInfo equipmentInfo(const Equipment& equipment) {
    proto::GridFightEquipmentInfo info;
    info.unique_id = equipment.uniqueId;
    info.grid_fight_equipment_id = equipment.equipmentId;
    info.source = equipment.source;
    return info;
}

proto::GridFightGameItemSyncInfo equipmentItems(const std::vector<Equipment>& equipment) {
    proto::GridFightGameItemSyncInfo items;
    for (const Equipment& item : equipment) {
        items.grid_fight_equipment_list.push_back(equipmentInfo(item));
    }
    return items;
}

void setAddEquipment(proto::GridFightSyncData& data, const std::vector<Equipment>& equipment) {
    if (equipment.empty()) return;
    data.add_game_item_info.emplace() = equipmentItems(equipment);
    data.MNLCHEJKDHO_case = kSyncAddEquipment;
}

void setRemoveEquipment(proto::GridFightSyncData& data, const std::vector<Equipment>& equipment) {
    if (equipment.empty()) return;
    data.remove_game_item_info.emplace() = equipmentItems(equipment);
    data.MNLCHEJKDHO_case = kSyncRemoveEquipment;
}

proto::GridGameForgeItemInfo forgeInfo(const ForgeItem& forge) {
    proto::GridGameForgeItemInfo info;
    info.unique_id = forge.uniqueId;
    info.forge_item_id = forge.forgeItemId;
    info.pos = forge.position;
    for (uint32_t equipmentId : forge.choices) {
        info.forge_goods_list.emplace_back().equipment_goods_info.emplace()
            .grid_fight_equipment_id = equipmentId;
    }
    return info;
}

void setAddForge(proto::GridFightSyncData& data, const ForgeItem& forge) {
    data.add_forge_item_info.emplace() = forgeInfo(forge);
    data.MNLCHEJKDHO_case = kSyncAddForge;
}

void setRemoveForge(proto::GridFightSyncData& data, uint32_t uniqueId) {
    data.remove_forge_unique_id = uniqueId;
    data.MNLCHEJKDHO_case = kSyncRemoveForge;
}

uint32_t benchSize() {
    return GridFight::get().constant("GridFight_Bench_AvatarNum", 9);
}

uint32_t shopSize() {
    return GridFight::get().constant("GridFight_CardNumberPerRefresh", 5);
}

uint32_t benchOverflow() {
    return GridFight::get().constant("GridFight_Bench_OverFlow_AvatarNum", 100);
}

uint32_t lastBenchPosition() {
    return kActiveEnd + benchSize() + benchOverflow();
}

const GridFightNode* nodeAt(const Run& run) {
    const std::vector<GridFightNode>* route = GridFight::get().route(run.routeId);
    if (route == nullptr) return nullptr;
    for (const GridFightNode& node : *route) {
        if (node.chapterId == run.chapterId && node.sectionId == run.sectionId) return &node;
    }
    return nullptr;
}

const GridFightNode* nextNode(const Run& run) {
    const std::vector<GridFightNode>* route = GridFight::get().route(run.routeId);
    if (route == nullptr) return nullptr;
    for (const GridFightNode& node : *route) {
        if (node.chapterId > run.chapterId ||
            (node.chapterId == run.chapterId && node.sectionId > run.sectionId)) {
            return &node;
        }
    }
    return nullptr;
}

uint32_t nodeTypeOf(const GridFightNode* node) {
    if (node == nullptr) return 0;
    if (node->type == "Monster") return kNodeMonster;
    if (node->type == "CampMonster") return kNodeCampMonster;
    if (node->type == "EliteBranch") return kNodeEliteBranch;
    if (node->type == "Boss") return kNodeBoss;
    if (node->type == "Supply") return kNodeSupply;
    return 0;
}

bool isCombatNode(const GridFightNode* node) {
    uint32_t type = nodeTypeOf(node);
    return type == kNodeMonster || type == kNodeCampMonster || type == kNodeEliteBranch ||
           type == kNodeBoss;
}

template <class T>
std::vector<T> pickDistinct(const std::vector<T>& pool, size_t count) {
    std::vector<T> remaining = pool;
    std::vector<T> out;
    while (!remaining.empty() && out.size() < count) {
        size_t index = util::randomRange(0, static_cast<uint32_t>(remaining.size() - 1));
        out.push_back(remaining[index]);
        remaining.erase(remaining.begin() + static_cast<std::ptrdiff_t>(index));
    }
    return out;
}

uint32_t maxLevel() {
    return GridFight::get().maxPlayerLevel();
}

bool hasPending(const Run& run) {
    switch (run.phase) {
        case Phase::SelectingPortal:
        case Phase::AwaitingInitialRound:
        case Phase::AwaitingInitialOrb:
        case Phase::AwaitingInitialReturn:
        case Phase::AwaitingBattleRound:
        case Phase::SelectingSupply:
        case Phase::AwaitingSupplyRound:
        case Phase::AwaitingBattleReturn:
            return true;
        default:
            return false;
    }
}

bool buildPending(const Run& run, proto::GridFightPendingAction& pending) {
    pending = proto::GridFightPendingAction{};
    pending.queue_position = run.queuePosition;
    switch (run.phase) {
        case Phase::SelectingPortal: {
            proto::GridFightPortalBuffActionInfo& portal = pending.portal_action.emplace();
            portal.free_reroll_count = 1;
            portal.select_count = 1;
            portal.portal_id_list = run.portalOffer;
            return true;
        }
        case Phase::AwaitingInitialRound:
        case Phase::AwaitingBattleRound:
        case Phase::AwaitingSupplyRound:
            pending.round_begin_action.emplace();
            return true;
        case Phase::SelectingSupply: {
            proto::GridFightSupplyActionInfo& supply = pending.supply_action.emplace();
            supply.select_count = 1;
            supply.free_reroll_count = 1;
            supply.reroll_count = run.supplyRerollCount;
            for (uint32_t roleId : run.supplyOffer) {
                supply.supply_role_info_list.emplace_back().role_id = roleId;
            }
            return true;
        }
        case Phase::AwaitingInitialOrb:
        case Phase::AwaitingInitialReturn:
        case Phase::AwaitingBattleReturn:
            pending.return_preparation_action.emplace();
            return true;
        default:
            return false;
    }
}

void fillRolePropertyScales(std::map<uint32_t, uint32_t>& properties) {
    properties[32] = 180;
    properties[33] = 480;
    properties[34] = 440;
    properties[44] = 304;
    properties[49] = 180;
    properties[52] = 240;
    properties[53] = 480;
    properties[57] = 240;
    properties[59] = 450;
    properties[1013] = 100;
    properties[1014] = 100;
    properties[1019] = 100;
    properties[1025] = 100;
}

proto::GridGameRoleInfo roleInfo(const Run&, const Role& role) {
    proto::GridGameRoleInfo info;
    info.id = role.roleId;
    info.unique_id = role.uniqueId;
    info.role_star = role.star;
    info.pos = role.position;
    info.equipped_equipment_unique_id_list = role.equipment;
    fillRolePropertyScales(info.convert_property_to_fixpoint);
    return info;
}

proto::GridFightRoleInfo battleRoleInfo(const Run& run, const Role& role) {
    proto::GridFightRoleInfo info;
    info.role_id = role.roleId;
    info.unique_id = role.uniqueId;
    info.role_star = role.star;
    info.pos = role.position;
    const GridFightRole* row = GridFight::get().role(role.roleId);
    info.avatar_id = row != nullptr ? row->avatarId : 0;
    for (uint32_t uniqueId : role.equipment) {
        for (const Equipment& equipment : run.equipment) {
            if (equipment.uniqueId != uniqueId) continue;
            proto::BattleGridFightEquipInfo& equipped = info.role_equipment_list.emplace_back();
            equipped.unique_id = equipment.uniqueId;
            equipped.grid_fight_equipment_id = equipment.equipmentId;
        }
    }
    fillRolePropertyScales(info.convert_property_to_fixpoint);
    proto::GridFightRoleBattleExtInfo& ext = info.battle_ext_info.emplace();
    ext.mode_info.emplace().mode = 2;
    ext.state_info.emplace();
    return info;
}

proto::GridFightShopGoodsInfo goodsInfo(const ShopSlot& slot) {
    proto::GridFightShopGoodsInfo goods;
    goods.sold_out = slot.soldOut;
    goods.price = slot.price;
    goods.role_goods_info.emplace().role_id = slot.roleId;
    goods.role_goods_info->role_star = 1;
    return goods;
}

proto::GridFightRarityWeightInfo rarityWeights(const Run& run) {
    proto::GridFightRarityWeightInfo weights;
    const data::GridFightPlayerLevel* level = GridFight::get().playerLevel(run.level);
    for (uint32_t index = 0; index < 5; ++index) {
        proto::GridFightRarityWeightEntry& entry = weights.entry_list.emplace_back();
        entry.rarity = index + 1;
        entry.weight = level != nullptr ? level->rarityWeights[index] : 0;
    }
    return weights;
}

void fillShopSync(proto::GridFightShopSyncInfo& out, const Run& run) {
    out.refresh_cost = GridFight::get().constant("GridFight_LotteryRefreshGold", 2);
    out.rarity_weight_info.emplace() = rarityWeights(run);
    for (const ShopSlot& slot : run.shop) out.goods_list.push_back(goodsInfo(slot));
}

proto::GridFightGameShopInfo shopInfo(const Run& run) {
    proto::GridFightGameShopInfo shop;
    shop.refresh_cost = GridFight::get().constant("GridFight_LotteryRefreshGold", 2);
    shop.rarity_weight_info.emplace() = rarityWeights(run);
    shop.role_pool_list = GridFight::get().rolePool();
    for (const ShopSlot& slot : run.shop) shop.goods_list.push_back(goodsInfo(slot));
    return shop;
}

proto::GridFightLayerInfo layerInfo(const Run& run) {
    proto::GridFightLayerInfo layer;
    if (!run.plan.combat) return layer;
    proto::GridFightLayerData& data = layer.data.emplace();
    data.fight_camp_id = run.plan.campId;
    data.selected_elite_branch_id = 1;
    proto::GridFightEncounterInfo& encounter = data.encounter_list.emplace_back();
    encounter.penalty_rule_id = run.plan.penaltyRuleId;
    proto::GridFightMonsterWaveInfo& wave = encounter.monster_wave_list.emplace_back();
    wave.wave_id = 1;
    for (uint32_t monster : run.plan.monsters) {
        proto::GridFightMonsterInfo& entry = wave.monster_list.emplace_back();
        entry.monster_id = monster;
        entry.role_star = 1;
    }
    return layer;
}

proto::GridFightLevelSyncInfo levelSync(const Run& run) {
    proto::GridFightLevelSyncInfo info;
    info.chapter_id = run.chapterId;
    info.section_id = run.sectionId;
    info.layer_info.emplace() = layerInfo(run);
    return info;
}

proto::GridFightGameBasicInfo basicInfo(const Run& run, bool locked) {
    const GridFight& tables = GridFight::get();
    proto::GridFightGameBasicInfo basic;
    basic.lineup_hp = run.hp;
    basic.max_lineup_hp = run.maxHp;
    basic.gold = run.gold;
    basic.player_level = run.level;
    basic.level_exp = run.exp;
    basic.max_avatar_count = benchSize();
    basic.bench_overflow_size = benchOverflow();
    basic.buy_exp_cost = tables.constant("GridFight_LevelUpGold", 4);
    basic.max_interest_gold = tables.constant("GridFight_GainInterestMax", 5);
    basic.deposit_per_interest = tables.constant("GridFight_DepositPerInterest", 10);
    basic.off_field_max_count = tables.constant("GridFight_Back_AvatarMaxNum", 9);
    basic.max_active_role_count = maxActiveRoles(run);
    basic.current_task_info.emplace();
    proto::GridFightLockInfo& lock = basic.lock_info.emplace();
    if (locked) {
        lock.lock_type = proto::GridFightLockType::GridFightLockType_Gameplay;
        lock.lock_reason = proto::GridFightLockReason::GridFightLockReason_PendingAction;
    }
    basic.module_id_list.push_back(tables.contentModuleId());
    return basic;
}

proto::GridFightGameTeamInfo teamInfo(const Run& run) {
    proto::GridFightGameTeamInfo team;
    for (const Role& role : run.roles) team.grid_game_role_list.push_back(roleInfo(run, role));
    for (const ForgeItem& forge : run.forgeItems) team.forge_item_list.push_back(forgeInfo(forge));
    return team;
}

proto::GridFightGameItemsInfo itemsInfo(const Run& run) {
    proto::GridFightGameItemsInfo items;
    for (const Equipment& equipment : run.equipment) {
        items.grid_fight_equipment_list.push_back(equipmentInfo(equipment));
    }
    return items;
}

proto::GridFightGameItemDescriptor gameItemDescriptor(uint32_t category, uint32_t parameter) {
    proto::GridFightGameItemDescriptor item;
    item.category = static_cast<proto::GridFightGameItemCategory>(category);
    item.parameter_list.push_back(parameter);
    return item;
}

proto::GridFightGameData gameData() {
    const GridFight& tables = GridFight::get();
    proto::GridFightGameData data;

    {
        proto::GridFightGameItemInfo& item = data.game_item_list.emplace_back();
        item.unique_id = 4;
        item.EKLIOPIEKII.emplace();
        item.descriptor.emplace() = gameItemDescriptor(105, 10101);
    }
    {
        proto::GridFightGameItemInfo& item = data.game_item_list.emplace_back();
        item.unique_id = 8;
        proto::GridFightPlayerLevelProgressionInfo& progression = item.GNMCJEFJOKP.emplace();
        for (const GridFightPlayerLevel& row : tables.playerLevels()) {
            progression.level_up_exp_by_level[row.level] = row.levelUpExp;
        }
        item.descriptor.emplace() = gameItemDescriptor(105, 10601);
    }
    {
        proto::GridFightGameItemInfo& item = data.game_item_list.emplace_back();
        item.unique_id = 9;
        item.PKPFNHIKHON.emplace();
        item.descriptor.emplace() = gameItemDescriptor(5, 0);
    }
    {
        proto::GridFightGameItemInfo& item = data.game_item_list.emplace_back();
        item.unique_id = 19;
        item.FBOLADPFLFL.emplace();
        item.descriptor.emplace() = gameItemDescriptor(111, 8009);
    }
    {
        proto::GridFightGameItemInfo& item = data.game_item_list.emplace_back();
        item.unique_id = 56;
        item.PDMOLEDAFIF.emplace().count = 2;
        item.descriptor.emplace() = gameItemDescriptor(107, 3011);
    }
    {
        proto::GridFightGameItemInfo& item = data.game_item_list.emplace_back();
        item.unique_id = 94;
        item.PDMOLEDAFIF.emplace().count = 1;
        item.descriptor.emplace() = gameItemDescriptor(107, 4061);
    }
    return data;
}

proto::GridFightLevelInfo gameLevelInfo(const Run& run) {
    proto::GridFightLevelInfo info;
    info.route_id = run.routeId;
    info.chapter_id = run.chapterId;
    info.section_id = run.sectionId;
    info.section_progress_info.emplace();
    info.boss_info.emplace();
    info.battle_statistics_info.emplace().damage_statistics.emplace();
    for (uint32_t campId : run.campIds) info.camp_info_list.emplace_back().camp_id = campId;
    if (run.selectedPortal != 0) {
        info.grid_fight_portal_buff_list.emplace_back().portal_buff_id = run.selectedPortal;
    }
    return info;
}

uint32_t freeBenchPosition(const Run& run) {
    for (uint32_t position = kBenchStart; position <= lastBenchPosition(); ++position) {
        bool used = std::any_of(run.roles.begin(), run.roles.end(),
                                [&](const Role& role) { return role.position == position; });
        used |= std::any_of(run.forgeItems.begin(), run.forgeItems.end(),
                            [&](const ForgeItem& forge) { return forge.position == position; });
        if (!used) return position;
    }
    return 0;
}

bool validPosition(uint32_t position) {
    return position == 0 || (position >= kForegroundStart && position <= lastBenchPosition());
}

bool activePosition(uint32_t position) { return position >= 1 && position <= kActiveEnd; }

uint32_t rollRarity(const Run& run) {
    const data::GridFightPlayerLevel* level = GridFight::get().playerLevel(run.level);
    if (level == nullptr) return 1;
    uint32_t total = 0;
    for (uint32_t weight : level->rarityWeights) total += weight;
    if (total == 0) return 1;
    uint32_t roll = util::randomRange(0, total - 1);
    for (uint32_t index = 0; index < 5; ++index) {
        if (roll < level->rarityWeights[index]) return index + 1;
        roll -= level->rarityWeights[index];
    }
    return 5;
}

uint32_t rollShopRole(const Run& run) {
    const GridFight& tables = GridFight::get();
    uint32_t rarity = rollRarity(run);
    std::vector<uint32_t> candidates;
    std::vector<uint32_t> fallback;
    for (uint32_t roleId : tables.rolePool()) {
        const GridFightRole* role = tables.role(roleId);
        if (role == nullptr) continue;
        bool maxed = std::any_of(run.roles.begin(), run.roles.end(), [&](const Role& owned) {
            return owned.roleId == roleId && owned.star >= 3;
        });
        if (maxed) continue;
        fallback.push_back(roleId);
        if (role->rarity == rarity) candidates.push_back(roleId);
    }
    if (candidates.empty()) candidates = fallback;
    if (candidates.empty()) {
        for (uint32_t roleId : tables.rolePool()) candidates.push_back(roleId);
    }
    if (candidates.empty()) return 0;
    return candidates[util::randomRange(0, static_cast<uint32_t>(candidates.size() - 1))];
}

void rollShop(Run& run) {
    run.shop.clear();
    const GridFight& tables = GridFight::get();
    for (uint32_t index = 0; index < shopSize(); ++index) {
        ShopSlot slot;
        slot.index = index;
        slot.roleId = rollShopRole(run);
        slot.price = tables.buyPrice(slot.roleId);
        run.shop.push_back(slot);
    }
}

void addExp(Run& run, uint32_t amount) {
    run.exp += amount;
    const GridFight& tables = GridFight::get();
    while (run.level < maxLevel()) {
        const data::GridFightPlayerLevel* level = tables.playerLevel(run.level);
        if (level == nullptr || level->levelUpExp == 0 || run.exp < level->levelUpExp) break;
        run.exp -= level->levelUpExp;
        ++run.level;
    }
}

void addRole(Run& run, uint32_t roleId, uint32_t star, uint32_t position, Acquisition& out) {
    Role role;
    role.uniqueId = run.nextUniqueId++;
    role.roleId = roleId;
    role.star = star;
    role.position = position != 0 ? position : freeBenchPosition(run);
    run.roles.push_back(role);
    out.acquired.push_back(role);
}

std::vector<Role> mergeRoles(Run& run, uint32_t roleId, std::vector<uint32_t>& removed) {
    std::vector<Role> added;
    for (;;) {
        uint32_t mergeStar = 0;
        for (uint32_t star = 1; star < 3; ++star) {
            uint32_t count = static_cast<uint32_t>(std::count_if(
                run.roles.begin(), run.roles.end(),
                [&](const Role& role) { return role.roleId == roleId && role.star == star; }));
            if (count >= 3) {
                mergeStar = star;
                break;
            }
        }
        if (mergeStar == 0) break;

        std::vector<size_t> candidates;
        for (size_t index = 0; index < run.roles.size(); ++index) {
            if (run.roles[index].roleId == roleId && run.roles[index].star == mergeStar) {
                candidates.push_back(index);
            }
        }
        std::sort(candidates.begin(), candidates.end(), [&](size_t a, size_t b) {
            bool aActive = activePosition(run.roles[a].position);
            bool bActive = activePosition(run.roles[b].position);
            if (aActive != bActive) return aActive;
            return run.roles[a].uniqueId < run.roles[b].uniqueId;
        });
        candidates.resize(3);
        uint32_t anchorPosition = run.roles[candidates.front()].position;
        std::vector<uint32_t> ids;
        for (size_t index : candidates) ids.push_back(run.roles[index].uniqueId);
        std::sort(ids.begin(), ids.end());
        for (size_t index : candidates) removed.push_back(run.roles[index].uniqueId);
        run.roles.erase(std::remove_if(run.roles.begin(), run.roles.end(),
                                       [&](const Role& role) {
                                           return std::find(ids.begin(), ids.end(), role.uniqueId) !=
                                                  ids.end();
                                       }),
                        run.roles.end());

        Role merged;
        merged.uniqueId = run.nextUniqueId++;
        merged.roleId = roleId;
        merged.star = mergeStar + 1;
        merged.position = anchorPosition;
        run.roles.push_back(merged);
        added.push_back(merged);
    }
    return added;
}

Acquisition acquireRole(Run& run, uint32_t roleId) {
    Acquisition acquisition;
    acquisition.success = true;
    addRole(run, roleId, 1, 0, acquisition);
    acquisition.merged = mergeRoles(run, roleId, acquisition.removed);
    return acquisition;
}

void enterPreparing(Run& run) { run.phase = Phase::Preparing; }

void prepareNode(Run& run) {
    run.plan = BattlePlan{};
    run.supplyOffer.clear();
    run.supplyRerollCount = 0;
    const GridFightNode* node = nodeAt(run);
    if (node == nullptr) return;
    run.plan.stageId = node->stageId;
    run.plan.penaltyRuleId = node->penaltyRuleId;
    run.plan.goldReward = node->goldReward;
    run.plan.augment = node->isAugment;
    if (!isCombatNode(node)) return;

    const GridFight& tables = GridFight::get();
    size_t chapterIndex = run.chapterId > 0 ? run.chapterId - 1 : 0;
    if (chapterIndex >= run.campIds.size()) chapterIndex = 0;
    if (!run.campIds.empty()) run.plan.campId = run.campIds[chapterIndex];
    const data::GridFightCamp* camp = tables.camp(run.plan.campId);
    uint32_t type = nodeTypeOf(node);
    size_t count = type == kNodeBoss ? 5 : type == kNodeMonster ? 3 : 4;
    if (camp != nullptr) run.plan.monsters = pickDistinct(camp->monsters, count);
    run.plan.combat = !run.plan.monsters.empty() && run.plan.stageId != 0;
}

bool advanceNode(Run& run) {
    const GridFightNode* next = nextNode(run);
    if (next == nullptr) return false;
    run.chapterId = next->chapterId;
    run.sectionId = next->sectionId;
    prepareNode(run);
    rollShop(run);
    return true;
}

void clearBattle(Run& run) {
    run.battleId = 0;
    run.battleLevelBefore = 0;
}

const Equipment* findEquipment(const Run& run, uint32_t uniqueId) {
    for (const Equipment& equipment : run.equipment) {
        if (equipment.uniqueId == uniqueId) return &equipment;
    }
    return nullptr;
}

Equipment* findEquipment(Run& run, uint32_t uniqueId) {
    for (Equipment& equipment : run.equipment) {
        if (equipment.uniqueId == uniqueId) return &equipment;
    }
    return nullptr;
}

Role* findRole(Run& run, uint32_t uniqueId) {
    for (Role& role : run.roles) {
        if (role.uniqueId == uniqueId) return &role;
    }
    return nullptr;
}

bool roleHasEquipment(const Role& role, uint32_t uniqueId) {
    return std::find(role.equipment.begin(), role.equipment.end(), uniqueId) != role.equipment.end();
}

std::vector<uint32_t> roleTraits(const Run& run, const Role& role) {
    std::vector<uint32_t> traits;
    const GridFightRole* row = GridFight::get().role(role.roleId);
    if (row != nullptr) traits = row->traits;
    for (uint32_t uniqueId : role.equipment) {
        const Equipment* equipment = findEquipment(run, uniqueId);
        if (equipment == nullptr) continue;
        const data::GridFightEquipment* config = GridFight::get().equipmentRow(equipment->equipmentId);
        if (config == nullptr) continue;
        if (config->equipFunc != "OriginEmblem" && config->equipFunc != "ClassEmblem") continue;
        if (!config->equipFuncParams.empty()) traits.push_back(config->equipFuncParams.front());
    }
    std::sort(traits.begin(), traits.end());
    traits.erase(std::unique(traits.begin(), traits.end()), traits.end());
    return traits;
}

uint32_t normalEquipmentCount(const Run& run, const Role& role) {
    uint32_t count = 0;
    for (uint32_t uniqueId : role.equipment) {
        const Equipment* equipment = findEquipment(run, uniqueId);
        if (equipment == nullptr) continue;
        const data::GridFightEquipment* config = GridFight::get().equipmentRow(equipment->equipmentId);
        if (config != nullptr && config->type != "Implants") ++count;
    }
    return count;
}

bool hasAutoCraft(const Run& run, const Role& role, uint32_t equipmentId) {
    for (uint32_t uniqueId : role.equipment) {
        const Equipment* equipped = findEquipment(run, uniqueId);
        if (equipped == nullptr) continue;
        const data::GridFightEquipment* config =
            GridFight::get().equipmentRow(equipped->equipmentId);
        if (config == nullptr || config->type == "Implants") continue;
        if (GridFight::get().craftedEquipment(equipmentId, equipped->equipmentId) != 0) return true;
    }
    return false;
}

bool canDress(const Run& run, const Role& role, const data::GridFightEquipment& config) {
    const uint32_t normal = normalEquipmentCount(run, role);
    if (config.type != "Implants") {
        if (normal >= GridFight::get().constant("GridFight_AvatarDressEquipNum", 3) &&
            !hasAutoCraft(run, role, config.id)) {
            return false;
        }
        for (uint32_t uniqueId : role.equipment) {
            const Equipment* equipped = findEquipment(run, uniqueId);
            if (equipped == nullptr) continue;
            const data::GridFightEquipment* slot =
                GridFight::get().equipmentRow(equipped->equipmentId);
            if (slot != nullptr && slot->dressRule == "DressRuleAllSlotEmpty") return false;
        }
    }

    const std::vector<uint32_t> traits = roleTraits(run, role);
    if (config.dressRule == "DressRuleNotUnique") return true;
    if (config.dressRule == "DressRuleUnique" ||
        config.dressRule == "DressRuleUniqueAndExclusiveTrait") {
        for (uint32_t uniqueId : role.equipment) {
            const Equipment* equipped = findEquipment(run, uniqueId);
            if (equipped != nullptr && equipped->equipmentId == config.id) return false;
        }
        if (config.dressRule == "DressRuleUnique") return true;
        for (uint32_t trait : config.dressRuleParams) {
            if (std::find(traits.begin(), traits.end(), trait) != traits.end()) return false;
        }
        return true;
    }
    if (config.dressRule == "DressRuleAllSlotEmpty") return normal == 0;
    if (config.dressRule == "DressRuleLeader") return role.position == 1;
    if (config.dressRule == "DressRuleTraitOnly") {
        for (uint32_t trait : config.dressRuleParams) {
            if (std::find(traits.begin(), traits.end(), trait) != traits.end()) return true;
        }
        return false;
    }
    if (config.dressRule == "DressRuleRoleOnly") {
        return std::find(config.dressRuleParams.begin(), config.dressRuleParams.end(),
                         role.roleId) != config.dressRuleParams.end();
    }
    return false;
}

void removeEquipmentFromRoles(Run& run, uint32_t uniqueId) {
    for (Role& role : run.roles) {
        role.equipment.erase(std::remove(role.equipment.begin(), role.equipment.end(), uniqueId),
                             role.equipment.end());
    }
}

uint32_t equipmentDrop() {
    const std::vector<uint32_t>& pool = GridFight::get().equipmentPool();
    if (pool.empty()) return 0;
    return pool[util::randomRange(0, static_cast<uint32_t>(pool.size() - 1))];
}

ForgeItem* forgeDrop(Run& run) {
    std::vector<uint32_t> options;
    for (const data::GridFightForge& forge : GridFight::get().forgeRows()) {
        if (forge.funcType == "Equip") options.push_back(forge.id);
    }
    if (options.empty()) return nullptr;
    for (uint32_t forgeId : pickDistinct(options, options.size())) {
        ForgeItem* item = addForgeItem(run, forgeId);
        if (item != nullptr) return item;
    }
    return nullptr;
}
}

uint32_t maxActiveRoles(const Run& run) {
    const data::GridFightPlayerLevel* level = GridFight::get().playerLevel(run.level);
    uint32_t max = level != nullptr ? level->maxRoles : 1;
    for (const Role& role : run.roles) {
        for (uint32_t uniqueId : role.equipment) {
            const Equipment* equipment = findEquipment(run, uniqueId);
            if (equipment == nullptr) continue;
            const data::GridFightEquipment* config =
                GridFight::get().equipmentRow(equipment->equipmentId);
            if (config != nullptr && config->equipFunc == "AvatarMaxNumberAdd") ++max;
        }
    }
    return max;
}

Equipment* addEquipment(Run& run, uint32_t equipmentId, uint32_t source) {
    if (GridFight::get().equipmentRow(equipmentId) == nullptr) return nullptr;
    Equipment equipment;
    equipment.uniqueId = run.nextUniqueId++;
    equipment.equipmentId = equipmentId;
    equipment.source = source;
    run.equipment.push_back(equipment);
    return &run.equipment.back();
}

EquipResult dressEquipment(Run& run, uint32_t roleUniqueId, uint32_t equipmentUniqueId) {
    EquipResult result;
    if (run.phase != Phase::Preparing) return result;
    Role* role = findRole(run, roleUniqueId);
    Equipment* equipment = findEquipment(run, equipmentUniqueId);
    if (role == nullptr || equipment == nullptr || roleHasEquipment(*role, equipmentUniqueId)) {
        return result;
    }
    const data::GridFightEquipment* config =
        GridFight::get().equipmentRow(equipment->equipmentId);
    if (config == nullptr || !canDress(run, *role, *config)) return result;

    const uint32_t maxBefore = maxActiveRoles(run);
    removeEquipmentFromRoles(run, equipmentUniqueId);
    role->equipment.push_back(equipmentUniqueId);
    result.success = true;
    result.updatedRoles.push_back(roleUniqueId);

    const Equipment equipped = *equipment;
    std::vector<uint32_t> otherEquipped = role->equipment;
    otherEquipped.erase(std::remove(otherEquipped.begin(), otherEquipped.end(), equipmentUniqueId),
                        otherEquipped.end());
    for (uint32_t otherUniqueId : otherEquipped) {
        const Equipment* other = findEquipment(run, otherUniqueId);
        if (other == nullptr) continue;
        const data::GridFightEquipment* otherConfig =
            GridFight::get().equipmentRow(other->equipmentId);
        if (otherConfig == nullptr || otherConfig->type == "Implants") continue;
        const uint32_t craftedId =
            GridFight::get().craftedEquipment(equipped.equipmentId, other->equipmentId);
        if (craftedId == 0) continue;

        const Equipment otherCopy = *other;
        run.equipment.erase(std::remove_if(run.equipment.begin(), run.equipment.end(),
                                           [&](const Equipment& owned) {
                                               return owned.uniqueId == equipmentUniqueId ||
                                                      owned.uniqueId == otherUniqueId;
                                           }),
                            run.equipment.end());
        role->equipment.erase(
            std::remove(role->equipment.begin(), role->equipment.end(), equipmentUniqueId),
            role->equipment.end());
        role->equipment.erase(
            std::remove(role->equipment.begin(), role->equipment.end(), otherUniqueId),
            role->equipment.end());

        Equipment* crafted = addEquipment(run, craftedId, kCraftedSource);
        if (crafted == nullptr) break;
        role->equipment.push_back(crafted->uniqueId);
        result.removedEquipment = {equipped, otherCopy};
        result.addedEquipment.push_back(*crafted);
        result.autoCrafted = true;
        break;
    }

    result.maxActiveChanged = maxActiveRoles(run) != maxBefore;
    return result;
}

EquipResult undressEquipment(Run& run, uint32_t roleUniqueId) {
    EquipResult result;
    if (run.phase != Phase::Preparing) return result;
    Role* role = findRole(run, roleUniqueId);
    if (role == nullptr || role->equipment.empty()) return result;
    const uint32_t maxBefore = maxActiveRoles(run);
    role->equipment.clear();
    result.success = true;
    result.updatedRoles.push_back(roleUniqueId);
    result.maxActiveChanged = maxActiveRoles(run) != maxBefore;
    return result;
}

CraftResult craftEquipment(Run& run, uint32_t targetEquipmentId,
                           const std::vector<uint32_t>& materialUniqueIds) {
    CraftResult result;
    if (run.phase != Phase::Preparing || materialUniqueIds.size() != 2) return result;
    if (materialUniqueIds[0] == materialUniqueIds[1]) return result;

    std::vector<Equipment> materials;
    for (uint32_t uniqueId : materialUniqueIds) {
        const Equipment* equipment = findEquipment(run, uniqueId);
        if (equipment == nullptr) return result;
        for (const Role& role : run.roles) {
            if (roleHasEquipment(role, uniqueId)) return result;
        }
        materials.push_back(*equipment);
    }

    uint32_t craftedId =
        GridFight::get().craftedEquipment(materials[0].equipmentId, materials[1].equipmentId);
    if (craftedId == 0 || (targetEquipmentId != 0 && targetEquipmentId != craftedId)) return result;

    run.equipment.erase(std::remove_if(run.equipment.begin(), run.equipment.end(),
                                       [&](const Equipment& owned) {
                                           return owned.uniqueId == materialUniqueIds[0] ||
                                                  owned.uniqueId == materialUniqueIds[1];
                                       }),
                        run.equipment.end());
    Equipment* crafted = addEquipment(run, craftedId, kCraftedSource);
    if (crafted == nullptr) return result;
    result.success = true;
    result.removedEquipment = materials;
    result.addedEquipment.push_back(*crafted);
    return result;
}

ForgeItem* addForgeItem(Run& run, uint32_t forgeItemId) {
    std::vector<uint32_t> choices = GridFight::get().forgeChoices(forgeItemId);
    if (choices.empty()) return nullptr;
    uint32_t position = freeBenchPosition(run);
    if (position == 0) return nullptr;
    ForgeItem forge;
    forge.uniqueId = run.nextUniqueId++;
    forge.forgeItemId = forgeItemId;
    forge.position = position;
    forge.choices = std::move(choices);
    run.forgeItems.push_back(forge);
    return &run.forgeItems.back();
}

ForgeResult useForge(Run& run, uint32_t forgeUniqueId, uint32_t targetIndex) {
    ForgeResult result;
    if (run.phase != Phase::Preparing) return result;
    const data::GridFightForge* config = nullptr;
    size_t index = 0;
    for (; index < run.forgeItems.size(); ++index) {
        if (run.forgeItems[index].uniqueId != forgeUniqueId) continue;
        config = GridFight::get().forge(run.forgeItems[index].forgeItemId);
        break;
    }
    if (index >= run.forgeItems.size() || config == nullptr || config->funcType != "Equip" ||
        targetIndex >= run.forgeItems[index].choices.size()) {
        return result;
    }
    const uint32_t equipmentId = run.forgeItems[index].choices[targetIndex];
    Equipment* equipment = addEquipment(run, equipmentId, 0);
    if (equipment == nullptr) return result;
    result.success = true;
    result.removedForge = forgeUniqueId;
    result.addedEquipment.push_back(*equipment);
    run.forgeItems.erase(run.forgeItems.begin() + static_cast<std::ptrdiff_t>(index));
    return result;
}

Run* find(uint32_t uid) {
    auto it = runs.find(uid);
    return it != runs.end() ? &it->second : nullptr;
}

void clear(uint32_t uid) { runs.erase(uid); }

Run* start(uint32_t uid, uint32_t season, uint32_t divisionId, uint32_t tutorialProgressId,
           bool overlock) {
    const GridFight& tables = GridFight::get();
    const data::GridFightDivision* division = tables.division(divisionId);
    if (season != tables.season() || division == nullptr || division->seasonId != season) {
        logging::warn("gridfight", "uid {}: season {} rank {} not available", uid, season,
                      divisionId);
        return nullptr;
    }
    uint32_t routeId = tables.routeFor(*division);
    const std::vector<GridFightNode>* route = tables.route(routeId);
    if (route == nullptr || route->empty()) {
        logging::warn("gridfight", "rank {} has no route", divisionId);
        return nullptr;
    }

    Run run;
    run.uniqueId = nextUniqueId++;
    run.season = season;
    run.divisionId = divisionId;
    run.tutorialProgressId = tutorialProgressId;
    run.overlock = overlock;
    run.routeId = routeId;
    run.chapterId = route->front().chapterId;
    run.sectionId = route->front().sectionId;
    run.hp = run.maxHp = tables.constant("GridFight_InitGlobalPlayerHP", 100);
    run.level = tables.constant("GridFight_LotteryShopStartLevel", 3);
    if (tables.portals().empty() || tables.rolePool().empty()) {
        logging::warn("gridfight", "season {} has no portals or roles", season);
        return nullptr;
    }
    run.portalOffer = pickDistinct(tables.portals(), kInitialPortalCount);

    uint32_t chapterCount = 0;
    for (const GridFightNode& node : *route) chapterCount = std::max(chapterCount, node.chapterId);
    std::vector<uint32_t> camps;
    for (uint32_t id : tables.camps()) {
        const data::GridFightCamp* camp = tables.camp(id);
        if (camp != nullptr && camp->random && !camp->monsters.empty()) camps.push_back(id);
    }
    run.campIds = pickDistinct(camps, chapterCount);
    prepareNode(run);
    for (uint32_t equipmentId : tables.constantList("GridFight_PhainonEquipPreset")) {
        addEquipment(run, equipmentId, 0);
    }

    logging::info("gridfight", "uid {} started run {}: season {} rank {} route {} ({} nodes)", uid,
                  run.uniqueId, season, divisionId, run.routeId, route->size());
    return &(runs[uid] = std::move(run));
}

bool handlePending(Run& run, uint32_t queuePosition, PendingKind kind, uint32_t portalId) {
    if (queuePosition != run.queuePosition) return false;
    switch (kind) {
        case PendingKind::PortalReroll:
            if (run.phase != Phase::SelectingPortal) return false;
            run.portalOffer = pickDistinct(GridFight::get().portals(), kInitialPortalCount);
            return true;
        case PendingKind::PortalSelect: {
            if (run.phase != Phase::SelectingPortal ||
                std::find(run.portalOffer.begin(), run.portalOffer.end(), portalId) ==
                    run.portalOffer.end()) {
                return false;
            }
            run.selectedPortal = portalId;
            Acquisition initial;
            initial.success = true;
            for (uint32_t roleId :
                 pickDistinct(GridFight::get().rolePool(), kInitialRoleCount)) {
                addRole(run, roleId, 1, 0, initial);
            }
            run.gold += kInitialGold;
            run.phase = Phase::AwaitingInitialRound;
            ++run.queuePosition;
            return true;
        }
        case PendingKind::RoundBegin:
            if (run.phase == Phase::AwaitingInitialRound) {
                rollShop(run);
                run.phase = Phase::AwaitingInitialOrb;
                run.queuePosition = 10;
                return true;
            }
            if (run.phase == Phase::AwaitingBattleRound) {
                ++run.queuePosition;
                const GridFightNode* node = nodeAt(run);
                if (nodeTypeOf(node) == kNodeSupply) {
                    run.supplyOffer = pickDistinct(GridFight::get().rolePool(), kSupplyOfferCount);
                    run.supplyRerollCount = 0;
                    run.phase = Phase::SelectingSupply;
                } else {
                    run.phase = Phase::AwaitingBattleReturn;
                }
                return true;
            }
            if (run.phase == Phase::AwaitingSupplyRound) {
                ++run.queuePosition;
                run.phase = Phase::AwaitingBattleReturn;
                return true;
            }
            return false;
        case PendingKind::ReturnPreparation:
            if (run.phase == Phase::AwaitingInitialOrb ||
                run.phase == Phase::AwaitingInitialReturn) {
                ++run.queuePosition;
                enterPreparing(run);
                return true;
            }
            if (run.phase == Phase::AwaitingBattleReturn) {
                ++run.queuePosition;
                run.phase = Phase::AwaitingBackToPrepare;
                return true;
            }
            return false;
        default:
            return false;
    }
}

bool refreshShop(Run& run, bool chargeGold) {
    const uint32_t cost = GridFight::get().constant("GridFight_LotteryRefreshGold", 2);
    if (chargeGold) {
        if (run.phase != Phase::Preparing || run.shopLocked || run.gold < cost) return false;
        run.gold -= cost;
    }
    rollShop(run);
    return true;
}

Acquisition buyGoods(Run& run, const std::vector<uint32_t>& indices) {
    Acquisition result;
    if (run.phase != Phase::Preparing || indices.empty()) return result;
    std::vector<uint32_t> unique = indices;
    std::sort(unique.begin(), unique.end());
    if (std::unique(unique.begin(), unique.end()) != unique.end()) return result;

    std::vector<const ShopSlot*> slots;
    uint32_t cost = 0;
    for (uint32_t index : indices) {
        const ShopSlot* slot = nullptr;
        for (const ShopSlot& candidate : run.shop) {
            if (candidate.index == index) slot = &candidate;
        }
        if (slot == nullptr || slot->soldOut) return result;
        slots.push_back(slot);
        cost += slot->price;
    }
    if (cost > run.gold) return result;
    run.gold -= cost;

    result.success = true;
    for (const ShopSlot* slot : slots) {
        for (ShopSlot& owned : run.shop) {
            if (owned.index == slot->index) owned.soldOut = true;
        }
        uint32_t roleId = slot->roleId;
        Role role;
        role.uniqueId = run.nextUniqueId++;
        role.roleId = roleId;
        role.star = 1;
        role.position = freeBenchPosition(run);
        run.roles.push_back(role);
        result.acquired.push_back(role);
        std::vector<Role> merged = mergeRoles(run, roleId, result.removed);
        result.merged.insert(result.merged.end(), merged.begin(), merged.end());
    }
    return result;
}

bool buyExp(Run& run) {
    const GridFight& tables = GridFight::get();
    uint32_t cost = tables.constant("GridFight_LevelUpGold", 4);
    if (run.phase != Phase::Preparing || run.gold < cost) return false;
    const data::GridFightPlayerLevel* level = tables.playerLevel(run.level);
    if (level == nullptr || level->levelUpExp == 0) return false;
    run.gold -= cost;
    addExp(run, tables.constant("GridFight_LevelUpExp", 4));
    return true;
}

bool recycleRole(Run& run, uint32_t uniqueId) {
    if (run.phase != Phase::Preparing) return false;
    for (size_t index = 0; index < run.roles.size(); ++index) {
        if (run.roles[index].uniqueId != uniqueId) continue;
        run.gold += GridFight::get().sellPrice(run.roles[index].roleId, run.roles[index].star);
        run.roles.erase(run.roles.begin() + static_cast<std::ptrdiff_t>(index));
        return true;
    }
    return false;
}

bool updatePositions(Run& run, const std::vector<std::pair<uint32_t, uint32_t>>& updates) {
    if (run.phase != Phase::Preparing || updates.empty()) return false;
    std::vector<uint32_t> seen;
    for (const auto& [uniqueId, position] : updates) {
        if (std::find(seen.begin(), seen.end(), uniqueId) != seen.end()) return false;
        seen.push_back(uniqueId);
        if (!validPosition(position)) return false;
        if (std::none_of(run.roles.begin(), run.roles.end(),
                         [&](const Role& role) { return role.uniqueId == uniqueId; })) {
            return false;
        }
        for (const ForgeItem& forge : run.forgeItems) {
            if (position != 0 && forge.position == position) return false;
        }
    }

    std::unordered_map<uint32_t, uint32_t> positions;
    for (const Role& role : run.roles) positions[role.uniqueId] = role.position;
    for (const auto& [uniqueId, position] : updates) positions[uniqueId] = position;
    std::vector<uint32_t> occupied;
    for (const auto& [uniqueId, position] : positions) {
        if (position == 0) continue;
        if (std::find(occupied.begin(), occupied.end(), position) != occupied.end()) return false;
        occupied.push_back(position);
    }
    uint32_t active = 0;
    for (const Role& role : run.roles) {
        if (activePosition(positions[role.uniqueId])) ++active;
    }
    if (active > maxActiveRoles(run)) return false;

    for (const auto& [uniqueId, position] : updates) {
        for (Role& role : run.roles) {
            if (role.uniqueId == uniqueId) role.position = position;
        }
    }
    return true;
}

bool setShopLocked(Run& run, bool locked) {
    if (run.phase != Phase::Preparing) return false;
    run.shopLocked = locked;
    return true;
}

bool rerollSupply(Run& run, uint32_t queuePosition) {
    if (run.phase != Phase::SelectingSupply || queuePosition != run.queuePosition ||
        run.supplyRerollCount != 0) {
        return false;
    }
    run.supplyOffer = pickDistinct(GridFight::get().rolePool(), kSupplyOfferCount);
    run.supplyRerollCount = 1;
    return true;
}

Acquisition selectSupply(Run& run, uint32_t queuePosition, uint32_t index) {
    Acquisition result;
    if (run.phase != Phase::SelectingSupply || queuePosition != run.queuePosition || index == 0 ||
        index > run.supplyOffer.size() || nextNode(run) == nullptr) {
        return result;
    }
    uint32_t roleId = run.supplyOffer[index - 1];
    if (GridFight::get().role(roleId) == nullptr) return result;
    result = acquireRole(run, roleId);
    run.supplyOffer.clear();
    run.supplyRerollCount = 0;
    if (!advanceNode(run)) return Acquisition{};
    run.phase = Phase::AwaitingSupplyRound;
    run.queuePosition += kSupplyQueueAdvance;
    return result;
}

bool enterBattle(Run& run) {
    if (run.phase != Phase::Preparing || !run.plan.combat) return false;
    uint32_t active = static_cast<uint32_t>(
        std::count_if(run.roles.begin(), run.roles.end(),
                      [](const Role& role) { return activePosition(role.position); }));
    if (active == 0 || active > maxActiveRoles(run)) return false;
    run.phase = Phase::InBattle;
    return true;
}

BattleResult resolveBattle(Run& run, uint32_t battleId, bool won) {
    BattleResult result;
    if (run.phase != Phase::InBattle || run.battleId != battleId) return result;
    result.valid = true;
    result.won = won;
    result.hpBefore = run.hp;
    result.levelBefore = run.level;
    result.expBefore = run.exp;
    const uint32_t nodeType = nodeTypeOf(nodeAt(run));
    ++run.battlesFinished;
    clearBattle(run);

    if (!won) {
        result.defeated = run.hp <= 10;
        run.hp = run.hp > 10 ? run.hp - 10 : 0;
        result.hpAfter = run.hp;
        if (result.defeated) {
            result.settled = true;
            run.hp = 0;
        } else {
            enterPreparing(run);
        }
        return result;
    }

    const GridFight& tables = GridFight::get();
    result.basicGold = run.plan.goldReward;
    uint32_t deposit = tables.constant("GridFight_DepositPerInterest", 10);
    uint32_t interestCap = tables.constant("GridFight_GainInterestMax", 5);
    result.interestGold = deposit == 0 ? 0 : std::min(run.gold / deposit, interestCap);
    result.keepWinGold = 0;
    run.keepWinCount += 1;
    run.gold += result.basicGold + result.interestGold;
    addExp(run, tables.constant("GridFight_GainExpWhenWaveEnd", 2));

    if (run.plan.combat) {
        if (uint32_t equipmentId = equipmentDrop()) {
            if (Equipment* equipment = addEquipment(run, equipmentId, 0)) {
                result.equipmentDrops.push_back(*equipment);
            }
        }
        if (nodeType == kNodeEliteBranch || nodeType == kNodeBoss) {
            if (ForgeItem* forge = forgeDrop(run)) result.forgeDrops.push_back(*forge);
        }
    }

    if (advanceNode(run)) {
        run.phase = Phase::AwaitingBattleRound;
        ++run.queuePosition;
        result.routeAdvanced = true;
    } else {
        result.settled = true;
    }
    result.hpAfter = run.hp;
    return result;
}

proto::GridFightCurrentInfo currentInfo(const Run& run) {
    const GridFight& tables = GridFight::get();
    proto::GridFightCurrentInfo info;
    info.season = run.season;
    info.division_id = run.divisionId;
    info.unique_id = run.uniqueId;
    info.is_overlock = run.overlock;
    info.tutorial_progress_id = run.tutorialProgressId;
    info.game_data.emplace() = gameData();
    info.context_data.emplace().initial_equipment_id_list =
        tables.constantList("GridFight_PhainonEquipPreset");

    bool pending = hasPending(run);
    if (pending) {
        if (proto::GridFightPendingAction action; buildPending(run, action)) {
            info.pending_action.emplace() = action;
        }
    }

    info.game_info_list.emplace_back().basic_info.emplace() = basicInfo(run, pending);
    info.game_info_list.emplace_back().team_info.emplace() = teamInfo(run);
    info.game_info_list.emplace_back().items_info.emplace() = itemsInfo(run);
    info.game_info_list.emplace_back().shop_info.emplace() = shopInfo(run);
    info.game_info_list.emplace_back().orb_info.emplace();
    info.game_info_list.emplace_back().level_info.emplace() = gameLevelInfo(run);
    info.game_info_list.emplace_back().augment_info.emplace();
    info.game_info_list.emplace_back().trait_info.emplace();
    info.game_info_list.emplace_back();
    info.game_info_list.emplace_back().context_value_info.emplace().context_value_version = 97;
    info.game_info_list.emplace_back().pray_quest_info.emplace();
    return info;
}

proto::GridFightSyncUpdateResultScNotify syncPendingAdvance(const Run& run,
                                                            uint32_t finishedPosition,
                                                            bool includeShop) {
    proto::GridFightSyncUpdateResultScNotify notify;
    proto::GridFightSyncResultData& finish = notify.result_list.emplace_back();
    if (finishedPosition != 0) {
        setFinishPending(finish.update_dynamic_list.emplace_back(), finishedPosition);
    }
    finish.update_dynamic_list.emplace_back().lock_info.emplace();
    setMaxActive(finish.update_dynamic_list.emplace_back(), maxActiveRoles(run));
    if (includeShop) {
        proto::GridFightShopSyncInfo shop;
        fillShopSync(shop, run);
        finish.update_dynamic_list.emplace_back().shop_info.emplace() = std::move(shop);
    }

    proto::GridFightPendingAction pending;
    if (buildPending(run, pending)) {
        proto::GridFightSyncResultData& locked = notify.result_list.emplace_back();
        proto::GridFightLockInfo& lock = locked.update_dynamic_list.emplace_back().lock_info.emplace();
        lock.lock_type = proto::GridFightLockType::GridFightLockType_Gameplay;
        lock.lock_reason = proto::GridFightLockReason::GridFightLockReason_PendingAction;
        locked.update_dynamic_list.emplace_back().pending_action.emplace() = pending;
    }
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncPendingOnly(const Run& run) {
    proto::GridFightSyncUpdateResultScNotify notify;
    proto::GridFightPendingAction pending;
    if (!buildPending(run, pending)) return notify;
    proto::GridFightSyncResultData& result = notify.result_list.emplace_back();
    proto::GridFightLockInfo& lock = result.update_dynamic_list.emplace_back().lock_info.emplace();
    lock.lock_type = proto::GridFightLockType::GridFightLockType_Gameplay;
    lock.lock_reason = proto::GridFightLockReason::GridFightLockReason_PendingAction;
    result.update_dynamic_list.emplace_back().pending_action.emplace() = pending;
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncPortal(const Run& run, uint32_t finishedPosition,
                                                    const std::vector<Role>& addedRoles) {
    proto::GridFightSyncUpdateResultScNotify notify;
    proto::GridFightSyncResultData& portal = notify.result_list.emplace_back();
    portal.update_source = proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcSelectPortalBuff;
    portal.update_dynamic_list.emplace_back().portal_update.emplace().portal_buff_id =
        run.selectedPortal;

    proto::GridFightSyncResultData& supply = notify.result_list.emplace_back();
    supply.update_source =
        proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcInitialSupplySelect;
    setItemValue(supply.update_dynamic_list.emplace_back(), run.gold);
    for (const Role& role : addedRoles) {
        supply.update_dynamic_list.emplace_back().add_role_info.emplace() = roleInfo(run, role);
    }
    setMaxActive(supply.update_dynamic_list.emplace_back(), maxActiveRoles(run));

    proto::GridFightSyncResultData& finish = notify.result_list.emplace_back();
    setFinishPending(finish.update_dynamic_list.emplace_back(), finishedPosition);
    finish.update_dynamic_list.emplace_back().lock_info.emplace();

    proto::GridFightSyncResultData& level = notify.result_list.emplace_back();
    level.update_dynamic_list.emplace_back().level_info.emplace() = levelSync(run);

    proto::GridFightPendingAction pending;
    if (buildPending(run, pending)) {
        proto::GridFightSyncResultData& locked = notify.result_list.emplace_back();
        proto::GridFightLockInfo& lock = locked.update_dynamic_list.emplace_back().lock_info.emplace();
        lock.lock_type = proto::GridFightLockType::GridFightLockType_Gameplay;
        lock.lock_reason = proto::GridFightLockReason::GridFightLockReason_PendingAction;
        locked.update_dynamic_list.emplace_back().pending_action.emplace() = pending;
    }
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncBuy(const Run& run, const Acquisition& acquisition,
                                                 const std::vector<uint32_t>& indices) {
    proto::GridFightSyncUpdateResultScNotify notify;
    if (!acquisition.success) return notify;

    proto::GridFightSyncResultData& purchase = notify.result_list.emplace_back();
    purchase.update_source = proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcBuyGoods;
    purchase.effect_param_list = indices;
    setItemValue(purchase.update_dynamic_list.emplace_back(), run.gold);
    for (const Role& role : acquisition.acquired) {
        purchase.update_dynamic_list.emplace_back().add_role_info.emplace() = roleInfo(run, role);
    }
    setMaxActive(purchase.update_dynamic_list.emplace_back(), maxActiveRoles(run));

    if (!acquisition.removed.empty() || !acquisition.merged.empty()) {
        proto::GridFightSyncResultData& merge = notify.result_list.emplace_back();
        merge.update_source =
            proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcMergeRole;
        for (uint32_t uniqueId : acquisition.removed) {
            setRemoveRole(merge.update_dynamic_list.emplace_back(), uniqueId);
        }
        for (const Role& role : acquisition.merged) {
            merge.update_dynamic_list.emplace_back().add_role_info.emplace() = roleInfo(run, role);
        }
    }

    proto::GridFightSyncResultData& shop = notify.result_list.emplace_back();
    shop.update_source = proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcBuyGoods;
    shop.effect_param_list = indices;
    proto::GridFightShopSyncInfo shopInfoData;
    fillShopSync(shopInfoData, run);
    shop.update_dynamic_list.emplace_back().shop_info.emplace() = std::move(shopInfoData);
    notify.result_list.emplace_back();
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncRefresh(const Run& run) {
    proto::GridFightSyncUpdateResultScNotify notify;
    proto::GridFightSyncResultData& result = notify.result_list.emplace_back();
    result.update_source =
        proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcManualRefreshGoods;
    setItemValue(result.update_dynamic_list.emplace_back(), run.gold);
    proto::GridFightShopSyncInfo shop;
    fillShopSync(shop, run);
    result.update_dynamic_list.emplace_back().shop_info.emplace() = std::move(shop);
    notify.result_list.emplace_back();
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncSupply(const Run& run, uint32_t finishedPosition,
                                                    const Acquisition& acquisition) {
    proto::GridFightSyncUpdateResultScNotify notify;
    if (acquisition.success) {
        proto::GridFightSyncResultData& supply = notify.result_list.emplace_back();
        supply.update_source =
            proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcSelectSupply;
        for (const Role& role : acquisition.acquired) {
            supply.update_dynamic_list.emplace_back().add_role_info.emplace() = roleInfo(run, role);
        }
        for (uint32_t uniqueId : acquisition.removed) {
            setRemoveRole(supply.update_dynamic_list.emplace_back(), uniqueId);
        }
        for (const Role& role : acquisition.merged) {
            supply.update_dynamic_list.emplace_back().add_role_info.emplace() = roleInfo(run, role);
        }
        setMaxActive(supply.update_dynamic_list.emplace_back(), maxActiveRoles(run));
    }

    proto::GridFightSyncResultData& finish = notify.result_list.emplace_back();
    setFinishPending(finish.update_dynamic_list.emplace_back(), finishedPosition);
    finish.update_dynamic_list.emplace_back().lock_info.emplace();
    proto::GridFightShopSyncInfo shop;
    fillShopSync(shop, run);
    finish.update_dynamic_list.emplace_back().shop_info.emplace() = std::move(shop);
    finish.update_dynamic_list.emplace_back().level_info.emplace() = levelSync(run);

    proto::GridFightPendingAction pending;
    if (buildPending(run, pending)) {
        proto::GridFightSyncResultData& locked = notify.result_list.emplace_back();
        proto::GridFightLockInfo& lock = locked.update_dynamic_list.emplace_back().lock_info.emplace();
        lock.lock_type = proto::GridFightLockType::GridFightLockType_Gameplay;
        lock.lock_reason = proto::GridFightLockReason::GridFightLockReason_PendingAction;
        locked.update_dynamic_list.emplace_back().pending_action.emplace() = pending;
    }
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncBuyExp(const Run& run, bool levelChanged) {
    proto::GridFightSyncUpdateResultScNotify notify;
    (void)levelChanged;
    proto::GridFightSyncResultData& result = notify.result_list.emplace_back();
    result.update_source = proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcBuyExp;
    setItemValue(result.update_dynamic_list.emplace_back(), run.gold);
    proto::GridFightPlayerLevelSyncInfo& level = result.update_dynamic_list.emplace_back().player_level.emplace();
    level.level = run.level;
    level.exp = run.exp;
    level.max_level = maxLevel();
    proto::GridFightShopSyncInfo shop;
    fillShopSync(shop, run);
    result.update_dynamic_list.emplace_back().shop_info.emplace() = std::move(shop);
    setMaxActive(result.update_dynamic_list.emplace_back(), maxActiveRoles(run));
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncRecycle(const Run& run, uint32_t removedUniqueId) {
    proto::GridFightSyncUpdateResultScNotify notify;
    proto::GridFightSyncResultData& result = notify.result_list.emplace_back();
    result.update_source =
        proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcRecycleRole;
    setItemValue(result.update_dynamic_list.emplace_back(), run.gold);
    setRemoveRole(result.update_dynamic_list.emplace_back(), removedUniqueId);
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncPositions(const Run& run,
                                                       const std::vector<uint32_t>& updatedRoles) {
    proto::GridFightSyncUpdateResultScNotify notify;
    proto::GridFightSyncResultData& result = notify.result_list.emplace_back();
    for (uint32_t uniqueId : updatedRoles) {
        for (const Role& role : run.roles) {
            if (role.uniqueId == uniqueId) {
                result.update_dynamic_list.emplace_back().update_role_info.emplace() =
                    roleInfo(run, role);
            }
        }
    }
    setMaxActive(result.update_dynamic_list.emplace_back(), maxActiveRoles(run));
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncBattleEnd(const Run& run, const BattleResult& battle) {
    proto::GridFightSyncUpdateResultScNotify notify;
    proto::GridFightSyncResultData& result = notify.result_list.emplace_back();
    result.update_source =
        proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcBattleEnd;
    result.effect_param_list.push_back(run.chapterId);
    result.effect_param_list.push_back(run.sectionId);
    result.update_dynamic_list.emplace_back().damage_stat.emplace();
    proto::GridFightLineupHpSyncInfo& hp = result.update_dynamic_list.emplace_back().lineup_hp.emplace();
    hp.current_hp = run.hp;
    hp.max_hp = run.maxHp;
    setKeepWin(result.update_dynamic_list.emplace_back(), run.keepWinCount);
    setItemValue(result.update_dynamic_list.emplace_back(), run.gold);
    proto::GridFightPlayerLevelSyncInfo& level = result.update_dynamic_list.emplace_back().player_level.emplace();
    level.level = run.level;
    level.exp = run.exp;
    level.max_level = maxLevel();
    proto::GridFightShopSyncInfo shop;
    fillShopSync(shop, run);
    result.update_dynamic_list.emplace_back().shop_info.emplace() = std::move(shop);
    result.update_dynamic_list.emplace_back().level_info.emplace() = levelSync(run);
    setMaxActive(result.update_dynamic_list.emplace_back(), maxActiveRoles(run));
    if (!battle.equipmentDrops.empty()) {
        setAddEquipment(result.update_dynamic_list.emplace_back(), battle.equipmentDrops);
    }
    for (const ForgeItem& forge : battle.forgeDrops) {
        setAddForge(result.update_dynamic_list.emplace_back(), forge);
    }
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncRoute(const Run& run) {
    proto::GridFightSyncUpdateResultScNotify notify;
    proto::GridFightSyncResultData& route = notify.result_list.emplace_back();
    route.update_dynamic_list.emplace_back().level_info.emplace() = levelSync(run);
    proto::GridFightPendingAction pending;
    if (buildPending(run, pending)) {
        proto::GridFightSyncResultData& locked = notify.result_list.emplace_back();
        proto::GridFightLockInfo& lock = locked.update_dynamic_list.emplace_back().lock_info.emplace();
        lock.lock_type = proto::GridFightLockType::GridFightLockType_Gameplay;
        lock.lock_reason = proto::GridFightLockReason::GridFightLockReason_PendingAction;
        locked.update_dynamic_list.emplace_back().pending_action.emplace() = pending;
    }
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncDress(const Run& run, const EquipResult& dress) {
    proto::GridFightSyncUpdateResultScNotify notify;
    if (!dress.success) return notify;

    if (dress.autoCrafted) {
        proto::GridFightSyncResultData& craft = notify.result_list.emplace_back();
        craft.update_source =
            proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcCraftEquip;
        for (const Equipment& equipment : dress.removedEquipment) {
            setRemoveEquipment(craft.update_dynamic_list.emplace_back(), {equipment});
        }
        setAddEquipment(craft.update_dynamic_list.emplace_back(), dress.addedEquipment);
    }

    proto::GridFightSyncResultData& result = notify.result_list.emplace_back();
    result.update_source =
        proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcDressEquip;
    for (uint32_t uniqueId : dress.updatedRoles) {
        for (const Role& role : run.roles) {
            if (role.uniqueId != uniqueId) continue;
            result.update_dynamic_list.emplace_back().update_role_info.emplace() =
                roleInfo(run, role);
        }
    }
    if (dress.maxActiveChanged) {
        setMaxActive(result.update_dynamic_list.emplace_back(), maxActiveRoles(run));
    }
    notify.result_list.emplace_back();
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncCraft(const Run& run, const CraftResult& craft) {
    proto::GridFightSyncUpdateResultScNotify notify;
    if (!craft.success) return notify;
    proto::GridFightSyncResultData& result = notify.result_list.emplace_back();
    result.update_source =
        proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcCraftEquip;
    for (const Equipment& equipment : craft.removedEquipment) {
        setRemoveEquipment(result.update_dynamic_list.emplace_back(), {equipment});
    }
    setAddEquipment(result.update_dynamic_list.emplace_back(), craft.addedEquipment);
    notify.result_list.emplace_back();
    return notify;
}

proto::GridFightSyncUpdateResultScNotify syncForge(const Run& run, const ForgeResult& forge) {
    proto::GridFightSyncUpdateResultScNotify notify;
    if (!forge.success) return notify;
    proto::GridFightSyncResultData& result = notify.result_list.emplace_back();
    result.update_source =
        proto::GridFightUpdateSrcType::GridFightUpdateSrcType_KGridFightSrcUseForge;
    setRemoveForge(result.update_dynamic_list.emplace_back(), forge.removedForge);
    setAddEquipment(result.update_dynamic_list.emplace_back(), forge.addedEquipment);
    notify.result_list.emplace_back();
    return notify;
}

proto::GridFightEndBattleStageNotify endBattleNotify(const Run& run, const BattleResult& result) {
    const GridFight& tables = GridFight::get();
    proto::GridFightEndBattleStageNotify notify;
    notify.interest_gold = result.interestGold;
    notify.keep_win_gold = result.keepWinGold;
    notify.section_id = run.sectionId;
    notify.chapter_id = run.chapterId;
    notify.is_perfect_finish = result.won;
    notify.progress_percent = result.won ? 100 : 0;
    notify.keep_win_count = run.keepWinCount;
    notify.damage_statistics.emplace();
    notify.route_id = run.routeId;
    notify.lineup_hp_before = result.hpBefore;
    notify.dead_line_percent = 40;
    notify.basic_gold = result.basicGold;
    notify.max_lineup_hp = run.maxHp;
    notify.previous_keep_win_count = run.keepWinCount > 0 ? run.keepWinCount - 1 : 0;
    notify.lineup_hp_after = result.hpAfter;
    proto::GridFightLevelUpdateInfo& update = notify.level_update_info.emplace();
    update.added_exp = tables.constant("GridFight_GainExpWhenWaveEnd", 2);
    update.previous_level_info.emplace().level = result.levelBefore;
    update.previous_level_info->exp = result.expBefore;
    update.previous_level_info->max_exp =
        tables.playerLevel(result.levelBefore) != nullptr
            ? tables.playerLevel(result.levelBefore)->levelUpExp
            : 0;
    update.current_level_info.emplace().level = run.level;
    update.current_level_info->exp = run.exp;
    update.current_level_info->max_exp =
        tables.playerLevel(run.level) != nullptr ? tables.playerLevel(run.level)->levelUpExp : 0;
    proto::GridFightHpModifyInfo& hp = notify.hp_modify_list.emplace_back();
    hp.previous_hp = static_cast<int32_t>(result.hpBefore);
    hp.current_hp = static_cast<int32_t>(result.hpAfter);
    hp.change_value = result.hpBefore >= result.hpAfter ? result.hpBefore - result.hpAfter
                                                        : result.hpAfter - result.hpBefore;
    hp.reason = proto::GridFightUpdateGlobalHpReason::GridFightUpdateGlobalHpReason_KUpdateGlobalHpNone;
    return notify;
}

proto::GridFightSettleNotify settleNotify(const Run& run, proto::GridFightSettleReason reason) {
    const GridFight& tables = GridFight::get();
    proto::GridFightSettleNotify notify;
    notify.division_id = run.divisionId;
    if (const data::GridFightDivision* highest = tables.highestDivision()) {
        notify.highest_division_id = highest->id;
    }
    notify.season_exp = tables.constant("GridFight_ExtraSeasonExp_Limit", 0);
    proto::GridFightFinishInfo& finish = notify.finish_info.emplace();
    finish.reason = reason;
    finish.is_overlock = run.overlock;
    finish.settle_rank = reason == proto::GridFightSettleReason::GridFightSettleReason_Victory
                             ? tables.settleRank(run.hp)
                             : 0;
    finish.context_data.emplace().initial_equipment_id_list =
        tables.constantList("GridFight_PhainonEquipPreset");
    finish.avatar_info.emplace();
    for (const Role& role : run.roles) {
        finish.avatar_info->grid_fight_avatar_list.push_back(role.roleId);
    }
    std::sort(finish.avatar_info->grid_fight_avatar_list.begin(),
              finish.avatar_info->grid_fight_avatar_list.end());
    finish.avatar_info->grid_fight_avatar_list.erase(
        std::unique(finish.avatar_info->grid_fight_avatar_list.begin(),
                    finish.avatar_info->grid_fight_avatar_list.end()),
        finish.avatar_info->grid_fight_avatar_list.end());
    finish.boss_info.emplace();
    finish.basic.emplace();
    finish.basic->route_id = run.routeId;
    finish.basic->chapter_id = run.chapterId;
    finish.basic->section_id = run.sectionId;
    finish.basic->division_id = run.divisionId;
    finish.basic->lineup_hp = run.hp;
    finish.basic->max_lineup_hp = run.maxHp;
    finish.basic->battles_finished = run.battlesFinished;
    if (run.selectedPortal != 0) {
        finish.portal_buff_info_list.emplace_back().portal_buff_id = run.selectedPortal;
    }
    for (const Role& role : run.roles) {
        finish.grid_game_role_list.push_back(roleInfo(run, role));
    }
    return notify;
}

proto::SceneBattleInfo buildBattle(Player& player, Run& run) {
    std::vector<Role> active;
    for (const Role& role : run.roles) {
        if (activePosition(role.position)) active.push_back(role);
    }
    std::sort(active.begin(), active.end(), [](const Role& a, const Role& b) {
        return a.position != b.position ? a.position < b.position : a.uniqueId < b.uniqueId;
    });
    std::vector<Role> foreground;
    for (const Role& role : active) {
        if (role.position <= kForegroundEnd) foreground.push_back(role);
    }
    if (foreground.empty()) {
        for (const Role& role : active) {
            if (foreground.size() >= 4) break;
            foreground.push_back(role);
        }
    }

    BattleRequest request;
    for (const Role& role : foreground) {
        const GridFightRole* row = GridFight::get().role(role.roleId);
        if (row != nullptr) request.party.push_back(row->avatarId);
    }
    request.stageIds = {run.plan.stageId};
    proto::SceneBattleInfo info = battle::create(player, request);
    if (info.battle_avatar_list.empty()) return info;

    info.monster_wave_list.clear();
    proto::SceneMonsterWave& wave = info.monster_wave_list.emplace_back();
    wave.battle_wave_id = 1;
    wave.battle_stage_id = run.plan.stageId;
    wave.monster_param.emplace();
    wave.monster_param->level = 90;
    for (uint32_t monsterId : run.plan.monsters) {
        proto::SceneMonster& monster = wave.monster_list.emplace_back();
        monster.monster_id = monsterId;
    }
    info.stage_id = run.plan.stageId;
    info.monster_wave_length = 1;

    proto::GridFightInfo& grid = info.battle_grid_fight_data.emplace();
    grid.battle_wave_id = 1;
    grid.grid_fight_lineup_hp = run.hp;
    grid.max_active_role_count = maxActiveRoles(run);
    grid.penalty_bonus_rule_id = run.plan.penaltyRuleId;
    grid.enemy_difficulty_level = run.divisionId;
    grid.season = run.season;
    grid.division_id = run.divisionId;
    grid.active_role_count = static_cast<uint32_t>(active.size());
    grid.is_overlock = run.overlock;
    const GridFightNode* node = nodeAt(run);
    proto::GridFightNodeInfo& nodeInfo = grid.node_info.emplace();
    nodeInfo.route_id = run.routeId;
    nodeInfo.chapter_id = run.chapterId;
    nodeInfo.section_id = run.sectionId;
    nodeInfo.node_type = nodeTypeOf(node);
    if (run.selectedPortal != 0) {
        grid.grid_fight_portal_buff_list.emplace_back().portal_buff_id = run.selectedPortal;
    }

    Roster roster = player.roster();
    for (const Role& role : active) {
        grid.grid_game_role_list.push_back(battleRoleInfo(run, role));
    }
    uint32_t backgroundIndex = 0;
    for (const Role& role : active) {
        if (role.position >= kForegroundStart && role.position <= kForegroundEnd) continue;
        const GridFightRole* row = GridFight::get().role(role.roleId);
        if (row == nullptr) continue;
        proto::BattleAvatar avatar = roster.toBattleAvatar(row->avatarId, 4 + backgroundIndex, info.buff_list);
        grid.background_avatar_list.push_back(std::move(avatar));
        ++backgroundIndex;
    }

    run.battleId = info.battle_id;
    run.battleLevelBefore = run.level;
    logging::info("gridfight", "starting battle {} at CHAPTER {} SECTION {} with {} monsters",
                  info.battle_id, run.chapterId, run.sectionId, run.plan.monsters.size());
    return info;
}

bool finishBattle(net::Session& session, Player& player, const proto::PVEBattleResultCsReq& req) {
    Run* run = find(player.uid());
    if (run == nullptr || run->phase != Phase::InBattle || run->battleId != req.battle_id) {
        return false;
    }
    bool won = req.end_status == proto::BattleEndStatus::BATTLE_END_WIN;
    BattleResult result = resolveBattle(*run, req.battle_id, won);
    if (!result.valid) return false;

    proto::GridFightSyncUpdateResultScNotify sync = syncBattleEnd(*run, result);
    session.send(cmd::GridFightSyncUpdateResultScNotify, sync);
    proto::GridFightEndBattleStageNotify end = endBattleNotify(*run, result);
    session.send(cmd::GridFightEndBattleStageNotify, end);

    if (result.settled) {
        proto::GridFightSyncKeepWinCntNotify keep;
        keep.keep_win_count = run->keepWinCount;
        session.send(cmd::GridFightSyncKeepWinCntNotify, keep);
        proto::GridFightSettleReason reason =
            result.defeated ? proto::GridFightSettleReason::GridFightSettleReason_Defeat
                            : proto::GridFightSettleReason::GridFightSettleReason_Victory;
        proto::GridFightSettleNotify settle = settleNotify(*run, reason);
        session.send(cmd::GridFightSettleNotify, settle);
        logging::info("gridfight", "uid {} settled run {}: reason {}", player.uid(), run->uniqueId,
                      static_cast<int>(reason));
        clear(player.uid());
    } else if (result.routeAdvanced) {
        session.send(cmd::GridFightSyncUpdateResultScNotify, syncRoute(*run));
    } else {
        session.send(cmd::GridFightSyncUpdateResultScNotify,
                     syncPendingAdvance(*run, 0, true));
    }
    return true;
}
}
}

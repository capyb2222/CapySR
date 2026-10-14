#include "game/grid_fight.h"

#include <algorithm>
#include <unordered_map>

#include "core/logger.h"
#include "core/util.h"
#include "data/grid_fight.h"

namespace game {
namespace grid_fight {
namespace {

std::unordered_map<uint32_t, Run> runs;
uint32_t nextUniqueId = 1;

// `count` distinct picks, fewer when the pool is smaller.
std::vector<uint32_t> pick(std::vector<uint32_t> pool, size_t count) {
    std::vector<uint32_t> out;
    while (!pool.empty() && out.size() < count) {
        size_t index = util::randomRange(0, static_cast<uint32_t>(pool.size() - 1));
        out.push_back(pool[index]);
        pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(index));
    }
    return out;
}

proto::GridFightPendingAction pendingAction(const Run& run) {
    proto::GridFightPendingAction pending;
    pending.queue_position = run.queuePosition;
    if (run.phase == Phase::SelectingPortal) {
        proto::GridFightPortalBuffActionInfo& portal = pending.portal_action.emplace();
        portal.free_reroll_count = 1;
        portal.select_count = 1;
        portal.portal_id_list = run.portalOffer;
    }
    return pending;
}

proto::GridFightGameInfo basicInfo(const Run& run, bool locked) {
    const data::GridFight& tables = data::GridFight::get();
    proto::GridFightGameInfo info;
    proto::GridFightGameBasicInfo& basic = info.basic_info.emplace();
    basic.lineup_hp = run.hp;
    basic.max_lineup_hp = run.maxHp;
    basic.gold = run.gold;
    basic.player_level = run.level;
    basic.level_exp = run.exp;
    basic.max_avatar_count = tables.constant("GridFight_Bench_AvatarNum");
    basic.bench_overflow_size = tables.constant("GridFight_Bench_OverFlow_AvatarNum");
    basic.buy_exp_cost = tables.constant("GridFight_LevelUpGold");
    basic.max_interest_gold = tables.constant("GridFight_GainInterestMax");
    basic.deposit_per_interest = tables.constant("GridFight_DepositPerInterest");
    basic.off_field_max_count = tables.constant("GridFight_Back_AvatarMaxNum");
    if (const data::GridFightPlayerLevel* level = tables.playerLevel(run.level)) {
        basic.max_active_role_count = level->maxRoles;
    }
    basic.current_task_info.emplace();
    proto::GridFightLockInfo& lock = basic.lock_info.emplace();
    if (locked) {
        lock.lock_type = proto::GridFightLockType::GridFightLockType_Gameplay;
        lock.lock_reason = proto::GridFightLockReason::GridFightLockReason_PendingAction;
    }
    basic.module_id_list.push_back(tables.contentModuleId());
    return info;
}

proto::GridFightGameInfo shopInfo(const Run& run) {
    const data::GridFight& tables = data::GridFight::get();
    proto::GridFightGameInfo info;
    proto::GridFightGameShopInfo& shop = info.shop_info.emplace();
    shop.refresh_cost = tables.constant("GridFight_LotteryRefreshGold");
    proto::GridFightRarityWeightInfo& weights = shop.rarity_weight_info.emplace();
    if (const data::GridFightPlayerLevel* level = tables.playerLevel(run.level)) {
        for (uint32_t i = 0; i < 5; ++i) {
            proto::GridFightRarityWeightEntry& entry = weights.entry_list.emplace_back();
            entry.rarity = i + 1;
            entry.weight = level->rarityWeights[i];
        }
    }
    for (const data::GridFightRole& role : tables.roles()) {
        if (role.seasonId == run.season && role.inPool) shop.role_pool_list.push_back(role.id);
    }
    return info;
}

proto::GridFightGameInfo levelInfo(const Run& run) {
    proto::GridFightGameInfo info;
    proto::GridFightLevelInfo& level = info.level_info.emplace();
    level.route_id = run.routeId;
    level.chapter_id = run.chapterId;
    level.section_id = run.sectionId;
    level.section_progress_info.emplace();
    level.boss_info.emplace();
    level.battle_statistics_info.emplace().damage_statistics.emplace();
    for (uint32_t campId : run.campIds) level.camp_info_list.emplace_back().camp_id = campId;
    return info;
}

}  // namespace

Run* find(uint32_t uid) {
    auto it = runs.find(uid);
    return it != runs.end() ? &it->second : nullptr;
}

void clear(uint32_t uid) { runs.erase(uid); }

Run* start(uint32_t uid, uint32_t season, uint32_t divisionId, uint32_t tutorialProgressId,
           bool overlock) {
    const data::GridFight& tables = data::GridFight::get();
    const data::GridFightDivision* division = tables.division(divisionId);
    if (season != tables.season() || division == nullptr || division->seasonId != season) {
        logging::warn("gridfight", "uid {} asked for season {} rank {}, which is not on offer", uid,
                      season, divisionId);
        return nullptr;
    }
    uint32_t routeId = tables.routeFor(*division);
    const std::vector<data::GridFightNode>* route = tables.route(routeId);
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
    run.level = tables.constant("GridFight_LotteryShopStartLevel", 1);
    run.portalOffer = pick(tables.portals(), 3);

    // One camp per chapter, out of the ones the season lets a run roll.
    std::vector<uint32_t> camps;
    for (uint32_t id : tables.camps()) {
        const data::GridFightCamp* camp = tables.camp(id);
        if (camp != nullptr && camp->random && !camp->monsters.empty()) camps.push_back(id);
    }
    run.campIds = pick(camps, route->back().chapterId);

    logging::info("gridfight", "uid {} started run {}: season {} rank {} route {} ({} nodes)", uid,
                  run.uniqueId, season, divisionId, run.routeId, route->size());
    return &(runs[uid] = std::move(run));
}

proto::GridFightCurrentInfo currentInfo(const Run& run) {
    const data::GridFight& tables = data::GridFight::get();
    proto::GridFightCurrentInfo info;
    info.season = run.season;
    info.division_id = run.divisionId;
    info.unique_id = run.uniqueId;
    info.is_overlock = run.overlock;
    info.tutorial_progress_id = run.tutorialProgressId;
    info.game_data.emplace();
    info.context_data.emplace().initial_equipment_id_list =
        tables.constantList("GridFight_PhainonEquipPreset");

    bool pending = run.phase != Phase::Preparing;
    if (pending) info.pending_action.emplace() = pendingAction(run);

    info.game_info_list.push_back(basicInfo(run, pending));
    info.game_info_list.emplace_back().team_info.emplace();
    info.game_info_list.emplace_back().items_info.emplace();
    info.game_info_list.push_back(shopInfo(run));
    info.game_info_list.emplace_back().orb_info.emplace();
    info.game_info_list.push_back(levelInfo(run));
    info.game_info_list.emplace_back().augment_info.emplace();
    info.game_info_list.emplace_back().trait_info.emplace();
    info.game_info_list.emplace_back().context_value_info.emplace();
    info.game_info_list.emplace_back().pray_quest_info.emplace();
    return info;
}

}  // namespace grid_fight
}  // namespace game

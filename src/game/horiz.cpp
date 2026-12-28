#include "game/horiz.h"

#include <algorithm>
#include <ctime>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "core/config.h"
#include "core/logger.h"
#include "core/util.h"
#include "data/challenge_horiz.h"
#include "game/battle.h"
#include "game/challenge.h"
#include "game/handlers.h"
#include "game/inventory.h"
#include "game/lineup.h"
#include "game/player.h"
#include "net/cmd_ids.h"
#include "net/session.h"

namespace game {
namespace {
using Ids = std::vector<uint32_t>;

constexpr uint32_t kStartEnhance = 0;

bool contains(const Ids& ids, uint32_t id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

bool containsAll(const Ids& ids, const Ids& wanted) {
    return std::all_of(wanted.begin(), wanted.end(),
                       [&](uint32_t id) { return contains(ids, id); });
}

bool hasDuplicates(const Ids& ids) {
    return std::set<uint32_t>(ids.begin(), ids.end()).size() != ids.size();
}

bool sameMembers(Ids a, Ids b) {
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());
    return a == b;
}

uint32_t pathOf(const Player& player, uint32_t avatarId) {
    return player.roster().resolvePath(data::Tables::get().baseAvatarId(avatarId));
}

data::HorizDuty dutyOf(const Player& player, uint32_t avatarId) {
    return data::ChallengeHoriz::get().duty(pathOf(player, avatarId));
}

const data::HorizMap* mapOf(const HorizRun& run) {
    return run.active ? data::ChallengeHoriz::get().map(run.mapId) : nullptr;
}

const data::HorizNode* nodeOf(const Player& player) {
    const HorizArena& arena = player.horizArena();
    const data::HorizMap* map = mapOf(player.horiz().run);
    return arena.active && map != nullptr ? map->node(arena.nodeId) : nullptr;
}

const data::HorizStage* stageOf(const Player& player) {
    const data::HorizNode* node = nodeOf(player);
    return node != nullptr ? data::ChallengeHoriz::get().stage(node->challengeId) : nullptr;
}

const data::HorizGroup* currentGroup() {
    std::time_t now = static_cast<std::time_t>(util::nowSec());
    char text[32] = {};
    std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    return data::ChallengeHoriz::get().currentGroup(text);
}

proto::AvatarIdentifier identifier(uint32_t avatarId) {
    proto::AvatarIdentifier out;
    out.id = avatarId;
    out.avatar_type = avatarTypeOf(avatarId);
    return out;
}

std::vector<proto::AvatarIdentifier> identifiers(const Ids& ids) {
    std::vector<proto::AvatarIdentifier> out;
    for (uint32_t id : ids) out.push_back(identifier(id));
    return out;
}

HorizStars starsOf(const HorizRecords& records) {
    HorizStars stars;
    for (const auto& [nodeId, record] : records) {
        stars.regular += record.regularMet ? 1 : 0;
        stars.color += record.colorMet ? 1 : 0;
    }
    return stars;
}

const HorizGroupHistory* historyOf(const Player& player, uint32_t groupId) {
    auto it = player.horiz().groups.find(groupId);
    return it == player.horiz().groups.end() ? nullptr : &it->second;
}

HorizStars bestStars(const Player& player, uint32_t groupId) {
    HorizStars best;
    const HorizGroupHistory* history = historyOf(player, groupId);
    if (history == nullptr) return best;
    for (const auto& [mapId, map] : history->maps) {
        HorizStars stars = starsOf(map.records);
        best.regular = std::max(best.regular, stars.regular);
        best.color = std::max(best.color, stars.color);
    }
    return best;
}

void recordBest(Player& player) {
    const HorizRun& run = player.horiz().run;
    HorizMapHistory& history = player.horiz().groups[run.groupId].maps[run.mapId];
    HorizStars have = starsOf(history.records);
    HorizStars got = starsOf(run.records);
    if (std::pair(got.regular, got.color) >= std::pair(have.regular, have.color)) {
        history.records = run.records;
    }
}

uint32_t enhanceLevel(const Player& player, uint32_t avatarId) {
    const HorizRun& run = player.horiz().run;
    auto level = static_cast<uint32_t>(
        std::count(run.startEnhances.begin(), run.startEnhances.end(), avatarId));
    for (const auto& [nodeId, record] : run.records) {
        level += record.enhancedAvatar == avatarId ? 1 : 0;
    }
    return std::min(level, data::ChallengeHoriz::get().maxEnhanceLevel(dutyOf(player, avatarId)));
}

std::optional<uint32_t> owedEnhance(const HorizRun& run) {
    const data::HorizMap* map = mapOf(run);
    if (map == nullptr) return std::nullopt;

    const data::HorizRules& rules = data::ChallengeHoriz::get().rules();
    size_t extra =
        run.roster.size() > map->characterMin ? run.roster.size() - map->characterMin : 0;
    if (run.startEnhances.size() < rules.startEnhances + extra / rules.avatarsPerEnhance) {
        return kStartEnhance;
    }

    for (const auto& [nodeId, record] : run.records) {
        const data::HorizNode* node = map->node(nodeId);
        if (node != nullptr && !node->king && record.enhancedAvatar == 0) return nodeId;
    }
    return std::nullopt;
}

Ids drawCandidates(const Player& player, const Ids& previous) {
    const data::ChallengeHoriz& tables = data::ChallengeHoriz::get();
    Ids fresh;
    Ids seen;
    for (uint32_t avatarId : player.horiz().run.roster) {
        if (enhanceLevel(player, avatarId) >= tables.maxEnhanceLevel(dutyOf(player, avatarId))) {
            continue;
        }
        (contains(previous, avatarId) ? seen : fresh).push_back(avatarId);
    }
    for (Ids* pool : {&fresh, &seen}) {
        for (size_t i = pool->size(); i > 1; --i) {
            std::swap((*pool)[i - 1], (*pool)[util::randomRange(0, static_cast<uint32_t>(i - 1))]);
        }
    }
    fresh.insert(fresh.end(), seen.begin(), seen.end());
    size_t choices =
        previous.empty() ? core::Config::get().gameplay.horizEnhanceChoices : previous.size();
    if (fresh.size() > choices) fresh.resize(choices);
    return fresh;
}

void offerEnhance(Player& player) {
    HorizRun& run = player.horiz().run;
    if (!owedEnhance(run)) {
        run.candidates.clear();
    } else if (run.candidates.empty() || !containsAll(run.roster, run.candidates)) {
        run.candidates = drawCandidates(player, {});
    }
}

uint32_t checkRoster(const Player& player, const data::HorizGroup& group, const data::HorizMap& map,
                     const Ids& roster) {
    if (roster.size() < map.characterMin || roster.size() > map.characterMax) {
        return fail(proto::Retcode::RET_REQ_PARA_INVALID);
    }
    if (hasDuplicates(roster)) return fail(proto::Retcode::RET_LINEUP_AVATAR_ALREADY_IN);

    Roster owned = player.roster();
    for (uint32_t avatarId : roster) {
        if (data::Tables::get().isTrialAvatar(avatarId)) {
            if (contains(group.trialAvatars, avatarId)) continue;
            return fail(proto::Retcode::RET_CHALLENGE_LINEUP_AVATAR_TYPE_INVALID);
        }
        uint32_t pathId = pathOf(player, avatarId);
        const data::AvatarInfo* info = data::Tables::get().avatar(pathId);
        if (info == nullptr) return fail(proto::Retcode::RET_AVATAR_NOT_EXIST);
        const Avatar* avatar = owned.find(pathId);
        bool tooLow = avatar != nullptr && avatar->level < map.characterMinLevel;
        if (tooLow || !group.allows(*info)) return fail(proto::Retcode::RET_LINEUP_AVATAR_INVALID);
    }
    return 0;
}

uint32_t checkTeam(const HorizRun& run, uint32_t nodeId, const Ids& team) {
    const data::HorizMap* map = mapOf(run);
    if (map == nullptr) return fail(proto::Retcode::RET_CHALLENGE_NOT_DOING);
    if (map->node(nodeId) == nullptr) return fail(proto::Retcode::RET_CHALLENGE_NOT_EXIST);
    if (team.size() > kSquadSlots || hasDuplicates(team)) {
        return fail(proto::Retcode::RET_REQ_PARA_INVALID);
    }
    if (!containsAll(run.roster, team)) return fail(proto::Retcode::RET_LINEUP_AVATAR_NOT_EXIST);
    return 0;
}

bool unlocked(const HorizRun& run, const data::HorizMap& map, const data::HorizNode& node) {
    auto cleared = [&](uint32_t id) { return run.records.count(id) != 0; };
    Ids others = map.alternatives(node);
    if (std::any_of(others.begin(), others.end(), cleared)) return false;
    return node.previous.empty() ||
           std::any_of(node.previous.begin(), node.previous.end(), cleared);
}

Ids nodesUndoneBy(const HorizRun& run, const data::HorizNode& node) {
    Ids out;
    for (const auto& [nodeId, record] : run.records) {
        if (nodeId == node.id || (!node.king && nodeId > node.id)) out.push_back(nodeId);
    }
    return out;
}

HorizFighter fighterOf(const Player& player, uint32_t avatarId) {
    Roster roster = player.roster();
    uint32_t pathId = pathOf(player, avatarId);

    HorizFighter fighter;
    fighter.avatarId = avatarId;
    fighter.enhanceLevel = enhanceLevel(player, avatarId);
    if (const data::TrialAvatarInfo* trial = roster.trial(avatarId)) {
        fighter.level = trial->level;
        return fighter;
    }
    const Avatar* avatar = roster.find(pathId);
    fighter.level = avatar != nullptr ? avatar->level : kDefaultAvatarLevel;
    fighter.skinId = roster.skinOf(pathId);
    if (const Lightcone* lightcone = roster.lightconeOf(pathId)) fighter.lightcone = *lightcone;
    for (const Relic* relic : roster.relicsOf(pathId)) fighter.relics.push_back(*relic);
    return fighter;
}

bool sharesGear(const HorizFighter& a, const HorizFighter& b) {
    if (a.lightcone && b.lightcone && a.lightcone->internalUid == b.lightcone->internalUid &&
        a.lightcone->itemId == b.lightcone->itemId) {
        return true;
    }
    return std::any_of(a.relics.begin(), a.relics.end(), [&](const Relic& mine) {
        return std::any_of(b.relics.begin(), b.relics.end(), [&](const Relic& theirs) {
            return mine.internalUid == theirs.internalUid && mine.relicId == theirs.relicId;
        });
    });
}

Ids conflictsOf(const Player& player, const HorizRecords& records, const Ids& team) {
    std::vector<HorizFighter> fighters;
    for (uint32_t avatarId : team) fighters.push_back(fighterOf(player, avatarId));

    Ids out;
    for (const auto& [nodeId, record] : records) {
        bool taken =
            std::any_of(record.team.begin(), record.team.end(), [&](const HorizFighter& used) {
                return std::any_of(
                    fighters.begin(), fighters.end(), [&](const HorizFighter& fighter) {
                        return fighter.avatarId != used.avatarId && sharesGear(fighter, used);
                    });
            });
        if (taken) out.push_back(nodeId);
    }
    return out;
}

HorizRecords recordsAround(const HorizRun& run, const data::HorizNode& node, const Ids& team) {
    HorizRecords others = run.records;
    auto own = others.find(node.id);
    if (own == others.end()) return others;
    if (sameMembers(own->second.members(), team)) {
        others.erase(own);
    } else {
        for (uint32_t undone : nodesUndoneBy(run, node)) others.erase(undone);
    }
    return others;
}

bool deployable(const HorizRecords& others, const Ids& team) {
    uint32_t limit = data::ChallengeHoriz::get().rules().deploymentsPerAvatar;
    return std::all_of(team.begin(), team.end(), [&](uint32_t avatarId) {
        auto used = std::count_if(others.begin(), others.end(),
                                  [&](const auto& entry) { return entry.second.has(avatarId); });
        return static_cast<uint32_t>(used) < limit;
    });
}

proto::ChallengeHorizLineupAvatar lineupAvatar(const HorizFighter& fighter, uint32_t slot) {
    proto::ChallengeHorizLineupAvatar out;
    out.avatar_id = fighter.avatarId;
    out.avatar_type = static_cast<uint32_t>(avatarTypeOf(fighter.avatarId));
    out.slot = slot;
    out.level = fighter.level;
    out.skin_id = fighter.skinId;
    if (fighter.lightcone) {
        auto& equipment = out.equipment.emplace();
        equipment.unique_id = equipmentUniqueId(fighter.lightcone->internalUid);
        equipment.tid = fighter.lightcone->itemId;
        equipment.level = fighter.lightcone->level;
        equipment.promotion = fighter.lightcone->promotion;
        equipment.rank = fighter.lightcone->rank;
    }
    auto& relics = out.relic_info.emplace();
    for (const Relic& relic : fighter.relics) {
        proto::ChallengeBossRelicInfo& info = relics.avatar_relic_slot_map[relic.slot()];
        info.unique_id = relicUniqueId(relic.internalUid);
        info.tid = relic.relicId;
        info.level = relic.level;
        info.main_affix_id = relic.mainAffixId;
        for (const SubAffix& affix : relic.subAffixes) {
            proto::RelicAffix sub;
            sub.affix_id = affix.id;
            sub.cnt = affix.count;
            sub.step = affix.step;
            info.sub_affix_list.push_back(sub);
        }
    }
    return out;
}

proto::ChallengeHorizLineup lineupOf(const HorizRecord& record) {
    proto::ChallengeHorizLineup out;
    uint32_t slot = 0;
    for (const HorizFighter& fighter : record.team) {
        out.avatar_list.push_back(lineupAvatar(fighter, slot++));
    }
    return out;
}

proto::ChallengeHorizNodeRecord nodeRecord(uint32_t nodeId, const HorizRecord& record) {
    proto::ChallengeHorizNodeRecord out;
    out.node_id = nodeId;
    out.end_status = proto::BattleEndStatus::BATTLE_END_WIN;
    out.regular_target_progress = record.regularProgress;
    out.is_regular_target_finished = record.regularMet;
    out.color_target_progress = record.colorProgress;
    out.is_color_target_finished = record.colorMet;
    out.lineup = lineupOf(record);
    if (record.enhancedAvatar != 0) out.enhance_avatar = identifier(record.enhancedAvatar);
    return out;
}

proto::ChallengeHorizNodeHistory nodeHistory(uint32_t nodeId, const HorizRecord& record) {
    proto::ChallengeHorizNodeHistory out;
    out.node_id = nodeId;
    out.regular_target_progress = record.regularProgress;
    out.is_regular_target_finished = record.regularMet;
    out.color_target_progress = record.colorProgress;
    out.is_color_target_finished = record.colorMet;
    out.lineup = lineupOf(record);
    for (const HorizFighter& fighter : record.team) {
        if (fighter.enhanceLevel == 0) continue;
        proto::ChallengeHorizAvatarBuff buff;
        buff.avatar_id = fighter.avatarId;
        buff.level = fighter.enhanceLevel;
        out.avatar_buff_list.push_back(buff);
    }
    return out;
}

proto::ChallengeHorizPendingNode pendingNode(const Player& player) {
    const HorizArena& arena = player.horizArena();
    proto::ChallengeHorizPendingNode out;
    out.node_id = arena.nodeId;
    out.old_record = nodeRecord(arena.nodeId, player.horiz().run.records.at(arena.nodeId));
    out.new_record = nodeRecord(arena.nodeId, *arena.unconfirmed);
    return out;
}

void pushRun(net::Session& session, const Player& player) {
    proto::ChallengeHorizSyncScNotify notify;
    notify.run = horiz::run(player);
    notify.data_case = proto::ChallengeHorizSyncScNotify::k_run;
    session.send(cmd::ChallengeHorizSyncScNotify, notify);
}

void pushEnhance(net::Session& session, const Player& player) {
    if (player.horiz().run.candidates.empty()) return;
    proto::ChallengeHorizSyncScNotify notify;
    notify.pending_enhance = horiz::pendingEnhance(player);
    notify.data_case = proto::ChallengeHorizSyncScNotify::k_pending_enhance;
    session.send(cmd::ChallengeHorizSyncScNotify, notify);
}

void undoNodes(net::Session& session, Player& player, const Ids& nodes) {
    if (nodes.empty()) return;
    HorizRun& run = player.horiz().run;
    for (uint32_t nodeId : nodes) run.records.erase(nodeId);

    proto::ChallengeHorizSyncScNotify notify;
    notify.node_clear.emplace().node_id_list = nodes;
    notify.data_case = proto::ChallengeHorizSyncScNotify::k_node_clear;
    session.send(cmd::ChallengeHorizSyncScNotify, notify);

    Ids offered = run.candidates;
    offerEnhance(player);
    if (run.candidates != offered) pushRun(session, player);
}

void settle(net::Session& session, Player& player, uint32_t nodeId, HorizRecord record) {
    HorizRun& run = player.horiz().run;

    proto::ChallengeHorizSyncScNotify notify;
    notify.node_settle.emplace().record = nodeRecord(nodeId, record);
    notify.data_case = proto::ChallengeHorizSyncScNotify::k_node_settle;

    run.records[nodeId] = std::move(record);
    recordBest(player);
    offerEnhance(player);
    player.saveNow();

    session.send(cmd::ChallengeHorizSyncScNotify, notify);
    horiz::pushGroup(session, player, run.groupId);
    pushEnhance(session, player);
}

bool enterArena(net::Session& session, Player& player) {
    const data::HorizStage* stage = stageOf(player);
    if (stage == nullptr) return false;

    proto::EnterSceneByServerScNotify notify;
    ChallengeArena storage;
    SceneLocation before = player.location();
    player.location().floorId = 0;
    if (!scene::load(player, stage->mapEntranceId, 0, true, notify.scene.emplace(),
                     horiz::arena(player, storage))) {
        player.location() = before;
        logging::warn("horiz", "stage {}: entrance {} not found", stage->id, stage->mapEntranceId);
        return false;
    }

    proto::SyncLineupNotify sync;
    sync.lineup = horiz::lineup(player);
    session.send(cmd::SyncLineupNotify, sync);

    notify.lineup = horiz::lineup(player);
    session.send(cmd::EnterSceneByServerScNotify, notify);
    return true;
}

std::optional<uint32_t> progressOf(const proto::BattleStatistics& stats, uint32_t targetId) {
    for (const auto& [slot, targets] : stats.battle_target_info) {
        for (const proto::BattleTarget& target : targets.battle_target_list) {
            if (target.id == targetId) return target.progress;
        }
    }
    return std::nullopt;
}

HorizRecord resultOf(const Player& player, const data::HorizStage& stage,
                     const proto::PVEBattleResultCsReq& req) {
    HorizRecord record;
    for (uint32_t avatarId : player.horizArena().team) {
        record.team.push_back(fighterOf(player, avatarId));
    }
    bool won = req.end_status == proto::BattleEndStatus::BATTLE_END_WIN;

    auto judge = [&](uint32_t targetId, uint32_t& progress, bool& met) {
        const data::BattleTargetInfo* target = data::Tables::get().battleTarget(targetId);
        std::optional<uint32_t> reported = req.stt ? progressOf(*req.stt, targetId) : std::nullopt;
        if (target == nullptr || !reported) {
            logging::warn("horiz", "stage {}: no progress reported for target {}", stage.id,
                          targetId);
            return;
        }
        progress = *reported;
        met = target->met(progress) &&
              (won || target->compare == data::BattleTargetInfo::Compare::AtLeast);
    };
    judge(stage.regularTargetId, record.regularProgress, record.regularMet);
    judge(stage.colorTargetId, record.colorProgress, record.colorMet);
    return record;
}
}

bool HorizRecord::has(uint32_t avatarId) const {
    return std::any_of(team.begin(), team.end(),
                       [&](const HorizFighter& fighter) { return fighter.avatarId == avatarId; });
}

std::vector<uint32_t> HorizRecord::members() const {
    std::vector<uint32_t> out;
    for (const HorizFighter& fighter : team) out.push_back(fighter.avatarId);
    return out;
}

namespace horiz {
void dropStaleRun(Player& player) {
    HorizRun& run = player.horiz().run;
    if (!run.active || player.horizArena().active) return;

    const data::HorizGroup* group = currentGroup();
    const data::HorizMap* map = mapOf(run);
    bool current = group != nullptr && map != nullptr && group->id == run.groupId &&
                   contains(group->mapIds, run.mapId);
    bool known =
        current &&
        std::all_of(run.roster.begin(), run.roster.end(),
                    [&](uint32_t avatarId) {
                        return data::Tables::get().avatar(pathOf(player, avatarId)) != nullptr;
                    }) &&
        std::all_of(run.records.begin(), run.records.end(),
                    [&](const auto& entry) { return map->node(entry.first) != nullptr; });
    if (known) return;
    logging::info("horiz", "run on map {} of group {} no longer fits, dropped", run.mapId,
                  run.groupId);
    run = HorizRun{};
    player.saveNow();
}

proto::ChallengeHorizRun run(const Player& player) {
    const HorizRun& run = player.horiz().run;
    proto::ChallengeHorizRun out;
    out.group_id = run.groupId;
    out.map_id = run.mapId;
    out.roster_list = identifiers(run.roster);
    out.start_enhance_list = identifiers(run.startEnhances);
    for (const auto& [nodeId, team] : run.plans) {
        proto::ChallengeHorizNodePlan plan;
        plan.node_id = nodeId;
        plan.avatar_list = identifiers(team);
        out.node_plan_list.push_back(std::move(plan));
    }
    for (const auto& [nodeId, record] : run.records) {
        out.node_record_list.push_back(nodeRecord(nodeId, record));
    }
    auto& best = out.start_best.emplace();
    best.regular_star_count = run.startBest.regular;
    best.color_star_count = run.startBest.color;
    out.refresh_times = run.refreshesUsed;
    if (!run.candidates.empty()) out.pending_enhance = pendingEnhance(player);
    return out;
}

proto::ChallengeHorizPendingEnhance pendingEnhance(const Player& player) {
    const HorizRun& run = player.horiz().run;
    proto::ChallengeHorizPendingEnhance out;
    out.refresh_times = run.refreshesUsed;
    out.candidate_list = identifiers(run.candidates);
    return out;
}

proto::ChallengeHorizController controller(const Player& player) {
    const HorizRun& run = player.horiz().run;
    const data::HorizNode* node = nodeOf(player);
    proto::ChallengeHorizController out;
    out.group_id = run.groupId;
    out.map_id = run.mapId;
    out.node_id = player.horizArena().nodeId;
    out.challenge_id = node != nullptr ? node->challengeId : 0;
    if (player.horizArena().unconfirmed) out.pending_node = pendingNode(player);
    return out;
}

proto::ChallengeHorizGroupData groupData(const Player& player, uint32_t groupId) {
    const data::HorizRules& rules = data::ChallengeHoriz::get().rules();
    HorizStars best = bestStars(player, groupId);

    proto::ChallengeHorizGroupData out;
    out.group_id = groupId;
    out.regular_star_count = best.regular;
    out.color_star_count = best.color;
    out.is_limited_badge_got =
        rules.limitedBadgeStars != 0 && best.regular >= rules.limitedBadgeStars;
    out.is_permanent_badge_got =
        rules.permanentBadgeStars != 0 && best.color >= rules.permanentBadgeStars;

    const HorizGroupHistory* history = historyOf(player, groupId);
    if (history == nullptr) return out;
    out.taken_regular_star_list.assign(history->takenRegular.begin(), history->takenRegular.end());
    out.taken_color_star_list.assign(history->takenColor.begin(), history->takenColor.end());
    for (const auto& [mapId, map] : history->maps) {
        proto::ChallengeHorizMapHistory entry;
        entry.map_id = mapId;
        entry.challenge_times = map.times;
        for (const auto& [nodeId, record] : map.records) {
            entry.node_list.push_back(nodeHistory(nodeId, record));
        }
        out.map_list.push_back(std::move(entry));
    }
    return out;
}

proto::GetChallengeHorizDataScRsp overview(const Player& player) {
    const HorizProgress& progress = player.horiz();
    proto::GetChallengeHorizDataScRsp rsp;
    rsp.retcode = 0;
    if (const data::HorizGroup* group = currentGroup()) {
        rsp.group_data = groupData(player, group->id);
    }
    if (progress.run.active) rsp.run = run(player);
    if (progress.lastGroupId != 0) {
        auto& last = rsp.last_roster.emplace();
        last.group_id = progress.lastGroupId;
        last.map_id = progress.lastMapId;
        last.roster_list = identifiers(progress.lastRoster);
    }
    for (const auto& [groupId, group] : data::ChallengeHoriz::get().groups()) {
        proto::ChallengeHorizGroupData data = groupData(player, groupId);
        proto::ChallengeHorizGroupBrief brief;
        brief.group_id = groupId;
        brief.regular_star_count = data.regular_star_count;
        brief.color_star_count = data.color_star_count;
        brief.is_limited_badge_got = data.is_limited_badge_got;
        brief.is_permanent_badge_got = data.is_permanent_badge_got;
        rsp.group_brief_list.push_back(brief);
    }
    return rsp;
}

void pushGroup(net::Session& session, const Player& player, uint32_t groupId) {
    proto::ChallengeHorizSyncScNotify notify;
    notify.group_data = groupData(player, groupId);
    notify.data_case = proto::ChallengeHorizSyncScNotify::k_group_data;
    session.send(cmd::ChallengeHorizSyncScNotify, notify);
}

uint32_t start(Player& player, uint32_t groupId, uint32_t mapId,
               const std::vector<uint32_t>& roster) {
    const data::HorizGroup* group = data::ChallengeHoriz::get().group(groupId);
    const data::HorizMap* map = data::ChallengeHoriz::get().map(mapId);
    if (group == nullptr || map == nullptr || !contains(group->mapIds, mapId)) {
        return fail(proto::Retcode::RET_CHALLENGE_NOT_EXIST);
    }
    if (player.horizArena().active) return fail(proto::Retcode::RET_CHALLENGE_ALREADY);
    if (uint32_t error = checkRoster(player, *group, *map, roster)) return error;

    HorizProgress& progress = player.horiz();
    progress.run = HorizRun{};
    progress.run.active = true;
    progress.run.groupId = groupId;
    progress.run.mapId = mapId;
    progress.run.roster = roster;
    progress.run.startBest = bestStars(player, groupId);
    progress.lastGroupId = groupId;
    progress.lastMapId = mapId;
    progress.lastRoster = roster;
    offerEnhance(player);
    player.saveNow();

    logging::info("horiz", "map {} of group {} started with {} avatar(s)", mapId, groupId,
                  roster.size());
    return 0;
}

uint32_t replaceRoster(Player& player, const std::vector<uint32_t>& roster) {
    HorizProgress& progress = player.horiz();
    HorizRun& run = progress.run;
    const data::HorizGroup* group = data::ChallengeHoriz::get().group(run.groupId);
    const data::HorizMap* map = mapOf(run);
    if (group == nullptr || map == nullptr) return fail(proto::Retcode::RET_CHALLENGE_NOT_DOING);
    if (uint32_t error = checkRoster(player, *group, *map, roster)) return error;

    bool keepsUsed =
        containsAll(roster, run.startEnhances) && containsAll(roster, player.horizArena().team) &&
        std::all_of(run.records.begin(), run.records.end(), [&](const auto& entry) {
            const HorizRecord& record = entry.second;
            return containsAll(roster, record.members()) &&
                   (record.enhancedAvatar == 0 || contains(roster, record.enhancedAvatar));
        });
    if (!keepsUsed) return fail(proto::Retcode::RET_CHALLENGE_LINEUP_EDIT_FORBIDDEN);

    run.roster = roster;
    progress.lastRoster = roster;
    for (auto& [nodeId, team] : run.plans) {
        std::erase_if(team, [&](uint32_t avatarId) { return !contains(roster, avatarId); });
    }
    offerEnhance(player);
    player.saveNow();
    return 0;
}

uint32_t finish(net::Session& session, Player& player) {
    HorizRun& run = player.horiz().run;
    if (!run.active) return fail(proto::Retcode::RET_CHALLENGE_NOT_DOING);

    recordBest(player);
    ++player.horiz().groups[run.groupId].maps[run.mapId].times;

    proto::ChallengeHorizSyncScNotify notify;
    auto& finished = notify.finish_run.emplace();
    finished.group_id = run.groupId;
    finished.map_id = run.mapId;
    notify.data_case = proto::ChallengeHorizSyncScNotify::k_finish_run;

    HorizStars stars = starsOf(run.records);
    logging::info("horiz", "map {} of group {} finished with {} star(s) and {} colour star(s)",
                  run.mapId, run.groupId, stars.regular, stars.color);
    run = HorizRun{};
    player.saveNow();

    pushGroup(session, player, finished.group_id);
    session.send(cmd::ChallengeHorizSyncScNotify, notify);
    leave(session, player);
    return 0;
}

uint32_t setPlan(Player& player, uint32_t nodeId, const std::vector<uint32_t>& team) {
    HorizRun& run = player.horiz().run;
    if (uint32_t error = checkTeam(run, nodeId, team)) return error;
    if (team.empty()) {
        run.plans.erase(nodeId);
    } else {
        run.plans[nodeId] = team;
    }
    player.save();
    return 0;
}

uint32_t checkNode(const Player& player, uint32_t nodeId, const std::vector<uint32_t>& team,
                   std::vector<uint32_t>& conflicts) {
    const HorizRun& run = player.horiz().run;
    if (uint32_t error = checkTeam(run, nodeId, team)) return error;
    if (team.empty()) return fail(proto::Retcode::RET_CHALLENGE_LINEUP_EMPTY);

    const data::HorizMap& map = *mapOf(run);
    const data::HorizNode& node = *map.node(nodeId);
    if (!unlocked(run, map, node)) return fail(proto::Retcode::RET_CHALLENGE_NOT_UNLOCK);
    HorizRecords others = recordsAround(run, node, team);
    if (!deployable(others, team)) return fail(proto::Retcode::RET_LINEUP_LIMITED);
    conflicts = conflictsOf(player, others, team);
    return 0;
}

uint32_t startNode(net::Session& session, Player& player, uint32_t nodeId,
                   const std::vector<uint32_t>& team) {
    std::vector<uint32_t> conflicts;
    if (uint32_t error = checkNode(player, nodeId, team, conflicts)) return error;
    if (!conflicts.empty()) return fail(proto::Retcode::RET_CHALLENGE_LINEUP_EDIT_FORBIDDEN);

    HorizArena previous = player.horizArena();
    HorizArena arena;
    arena.active = true;
    arena.nodeId = nodeId;
    arena.team = team;
    for (uint32_t avatarId : team) {
        arena.party.push_back(data::Tables::get().baseAvatarId(avatarId));
    }
    arena.origin = previous.active ? previous.origin : player.location();
    arena.originPos = previous.active ? previous.originPos : player.position();
    player.horizArena() = std::move(arena);
    if (!enterArena(session, player)) {
        player.horizArena() = std::move(previous);
        return fail(proto::Retcode::RET_CHALLENGE_NOT_EXIST);
    }

    HorizRun& run = player.horiz().run;
    run.plans[nodeId] = team;
    auto record = run.records.find(nodeId);
    if (record != run.records.end() && !sameMembers(record->second.members(), team)) {
        undoNodes(session, player, nodesUndoneBy(run, *mapOf(run)->node(nodeId)));
    }
    player.saveNow();
    logging::info("horiz", "node {} of map {} started", nodeId, run.mapId);
    return 0;
}

uint32_t restartNode(net::Session& session, Player& player) {
    HorizArena& arena = player.horizArena();
    if (!arena.active) return fail(proto::Retcode::RET_CHALLENGE_NOT_DOING);
    arena.unconfirmed.reset();
    arena.leader = 0;
    arena.mpUsed = 0;
    return enterArena(session, player) ? 0 : fail(proto::Retcode::RET_CHALLENGE_NOT_EXIST);
}

uint32_t rollback(net::Session& session, Player& player, const std::vector<uint32_t>& nodeIds) {
    HorizRun& run = player.horiz().run;
    const data::HorizMap* map = mapOf(run);
    if (map == nullptr) return fail(proto::Retcode::RET_CHALLENGE_NOT_DOING);

    std::set<uint32_t> undone;
    for (uint32_t nodeId : nodeIds) {
        const data::HorizNode* node = map->node(nodeId);
        if (node == nullptr) return fail(proto::Retcode::RET_CHALLENGE_NOT_EXIST);
        for (uint32_t id : nodesUndoneBy(run, *node)) undone.insert(id);
    }
    if (undone.empty()) return fail(proto::Retcode::RET_CHALLENGE_NOT_EXIST);

    player.horizArena().unconfirmed.reset();
    undoNodes(session, player, Ids(undone.begin(), undone.end()));
    player.saveNow();
    logging::info("horiz", "map {} rolled back, {} node(s) undone", run.mapId, undone.size());
    return 0;
}

void confirmSettle(net::Session& session, Player& player, bool replace) {
    HorizArena& arena = player.horizArena();
    if (!arena.unconfirmed) return;
    HorizRecord record = *std::exchange(arena.unconfirmed, std::nullopt);
    if (!replace) return;
    record.enhancedAvatar = player.horiz().run.records.at(arena.nodeId).enhancedAvatar;
    settle(session, player, arena.nodeId, std::move(record));
}

uint32_t chooseEnhance(Player& player, uint32_t avatarId) {
    HorizRun& run = player.horiz().run;
    std::optional<uint32_t> owed = owedEnhance(run);
    if (!owed || !contains(run.candidates, avatarId)) {
        return fail(proto::Retcode::RET_REQ_PARA_INVALID);
    }

    if (*owed == kStartEnhance) {
        run.startEnhances.push_back(avatarId);
    } else {
        run.records[*owed].enhancedAvatar = avatarId;
    }
    run.candidates.clear();
    offerEnhance(player);
    player.saveNow();
    return 0;
}

uint32_t refreshEnhance(Player& player) {
    HorizRun& run = player.horiz().run;
    if (run.candidates.empty()) return fail(proto::Retcode::RET_CHALLENGE_NOT_DOING);
    if (run.refreshesUsed >= data::ChallengeHoriz::get().rules().enhanceRefreshes) {
        return fail(proto::Retcode::RET_REQ_PARA_INVALID);
    }
    ++run.refreshesUsed;
    run.candidates = drawCandidates(player, run.candidates);
    player.saveNow();
    return 0;
}

uint32_t takeRewards(Player& player, uint32_t groupId, uint32_t rewardLineId,
                     std::vector<proto::ChallengeHorizStarReward>& rewards,
                     std::vector<data::ItemStack>& granted) {
    const data::HorizGroup* group = data::ChallengeHoriz::get().group(groupId);
    const std::vector<data::ChallengeRewardLine>* line =
        data::ChallengeHoriz::get().rewardLine(rewardLineId);
    if (group == nullptr || line == nullptr ||
        (rewardLineId != group->regularRewardLine && rewardLineId != group->colorRewardLine)) {
        return fail(proto::Retcode::RET_CHALLENGE_STARS_NOT_EXIST);
    }

    bool regular = rewardLineId == group->regularRewardLine;
    HorizStars best = bestStars(player, groupId);
    uint32_t earned = regular ? best.regular : best.color;
    HorizGroupHistory& history = player.horiz().groups[groupId];
    std::set<uint32_t>& taken = regular ? history.takenRegular : history.takenColor;

    std::vector<data::ItemStack> all;
    for (const data::ChallengeRewardLine& step : *line) {
        if (step.stars > earned || !taken.insert(step.stars).second) continue;
        std::vector<data::ItemStack> items;
        if (const data::RewardInfo* reward = data::Tables::get().reward(step.rewardId)) {
            items = inventory::rewardItems(*reward);
        }
        proto::ChallengeHorizStarReward entry;
        entry.star_count = step.stars;
        entry.reward = inventory::itemList(items);
        rewards.push_back(std::move(entry));
        all.insert(all.end(), items.begin(), items.end());
    }
    if (rewards.empty()) return fail(proto::Retcode::RET_CHALLENGE_STARS_COUNT_NOT_MEET);

    granted = inventory::merged(all);
    inventory::grant(player, granted);
    player.saveNow();
    return 0;
}

proto::LineupInfo lineup(const Player& player) {
    const HorizArena& arena = player.horizArena();
    return challenge::extraLineup(player, arena.party,
                                  proto::ExtraLineupType::ExtraLineupType_LineupChallenge,
                                  arena.leader, arena.mpUsed);
}

const ChallengeArena* arena(const Player& player, ChallengeArena& storage) {
    const data::HorizStage* stage = stageOf(player);
    if (stage == nullptr) return nullptr;
    storage.mazeGroupId = stage->mazeGroupId;
    storage.monsters = &stage->monsters;
    storage.party = &player.horizArena().party;
    return &storage;
}

void prepareBattle(const Player& player, BattleRequest& request) {
    const data::HorizStage* stage = stageOf(player);
    if (stage == nullptr) return;
    const data::ChallengeHoriz& tables = data::ChallengeHoriz::get();
    const data::HorizGroup* group = tables.group(player.horiz().run.groupId);

    request.party = player.horizArena().party;
    request.floorBuffIds = stage->buffIds;
    request.battleType = "AA";
    request.battleTargetIds = {stage->regularTargetId, stage->colorTargetId};

    const std::vector<uint32_t>& team = player.horizArena().team;
    for (uint32_t slot = 0; slot < team.size(); ++slot) {
        data::HorizDuty duty = dutyOf(player, team[slot]);
        uint32_t fortune = 0;
        if (group != nullptr) {
            auto it = group->fortuneLevels.find(pathOf(player, team[slot]));
            if (it != group->fortuneLevels.end()) fortune = it->second;
        }
        for (uint32_t buffId : {tables.enhanceBuff(duty, enhanceLevel(player, team[slot])),
                                tables.fortuneBuff(duty, fortune)}) {
            if (buffId != 0) request.slotBuffs.push_back({slot, buffId});
        }
    }
}

bool battleFinished(net::Session& session, Player& player, const proto::PVEBattleResultCsReq& req) {
    const data::HorizStage* stage = stageOf(player);
    if (stage == nullptr) return false;
    if (req.end_status == proto::BattleEndStatus::BATTLE_END_QUIT) return true;

    HorizArena& arena = player.horizArena();
    HorizRun& run = player.horiz().run;
    if (!unlocked(run, *mapOf(run), *nodeOf(player))) {
        logging::info("horiz", "node {} of map {} is locked again, result ignored", arena.nodeId,
                      run.mapId);
        return true;
    }
    HorizRecord record = resultOf(player, *stage, req);
    if (req.end_status != proto::BattleEndStatus::BATTLE_END_WIN && !record.regularMet) {
        logging::info("horiz", "node {} of map {} lost", arena.nodeId, run.mapId);
        return true;
    }
    logging::info("horiz", "node {} of map {} cleared, progress {} and {}", arena.nodeId, run.mapId,
                  record.regularProgress, record.colorProgress);

    auto previous = run.records.find(arena.nodeId);
    if (previous == run.records.end()) {
        settle(session, player, arena.nodeId, std::move(record));
        return true;
    }
    record.enhancedAvatar = previous->second.enhancedAvatar;
    arena.unconfirmed = std::move(record);

    proto::ChallengeHorizSyncScNotify notify;
    notify.pending_node = pendingNode(player);
    notify.data_case = proto::ChallengeHorizSyncScNotify::k_pending_node;
    session.send(cmd::ChallengeHorizSyncScNotify, notify);
    return true;
}

void leave(net::Session& session, Player& player) {
    HorizArena& arena = player.horizArena();
    if (!arena.active) return;

    uint32_t entryId = arena.origin.entryId;
    Position at = arena.originPos;
    arena = HorizArena{};
    challenge::putBack(session, player, entryId, at);
}
}
}

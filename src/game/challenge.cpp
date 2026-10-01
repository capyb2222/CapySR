#include "game/challenge.h"

#include <algorithm>
#include <bit>
#include <utility>

#include "core/config.h"
#include "core/logger.h"
#include "data/excel.h"
#include "game/inventory.h"
#include "game/player.h"
#include "net/cmd_ids.h"
#include "net/session.h"

namespace game {
namespace {

// Highest floor of each mode, in the order the client numbers reward_display_type:
// Memory, Story (Pure Fiction), Boss (Apocalyptic Shadow). Hardcoded because the tables
// still carry retired seasons -- the largest Memory group has 15 floors, and claiming a
// floor the current season does not have is worse than being one behind.
constexpr std::pair<uint32_t, uint32_t> kMaxLevels[] = {{1, 12}, {2, 4}, {3, 4}};

uint32_t half(uint32_t stage) { return stage > 1 ? 1u : 0u; }

uint32_t fullStars(const data::ChallengeInfo& floor) {
    return floor.targetIds.empty() ? 0 : (uint32_t{1} << floor.targetIds.size()) - 1;
}

// The floor's stars as the history reports them: all of them under
// unlock_all_challenges, otherwise the best the player has cleared it with.
uint32_t floorStars(const Player* player, const data::ChallengeInfo& floor) {
    if (core::Config::get().gameplay.unlockAllChallenges) return fullStars(floor);
    if (player == nullptr) return 0;
    auto it = player->challengeRecords().find(floor.id);
    return it == player->challengeRecords().end() ? 0 : it->second.stars;
}

const data::ChallengeInfo* configOf(const Player& player) {
    const ChallengeRun& run = player.challenge();
    if (!run.active) return nullptr;
    return data::Tables::get().challenge(run.challengeId);
}

// A challenge team is not a squad, so the technique-point cap comes from the avatars
// standing in it rather than from the book.
uint32_t maxMp(const std::vector<uint32_t>& party) {
    uint32_t extra = 0;
    for (uint32_t avatarId : party) {
        if (raisesMazeMpCap(avatarId)) extra += 3;
    }
    return kBaseMazeMp + extra;
}

proto::ExtraLineupType lineupTypeOf(uint32_t stage) {
    return stage > 1 ? proto::ExtraLineupType::ExtraLineupType_LineupChallenge2
                     : proto::ExtraLineupType::ExtraLineupType_LineupChallenge;
}

// Keeps the run as the floor's record when it beats the one there: more stars first, then
// fewer cycles for Memory of Chaos or a higher score for the other two.
void recordClear(Player& player) {
    const data::ChallengeInfo* config = configOf(player);
    if (config == nullptr) return;
    const ChallengeRun& run = player.challenge();

    ChallengeRecord candidate;
    candidate.stars = run.stars;
    candidate.roundsUsed = config->roundLimit > run.roundsLeft ? config->roundLimit - run.roundsLeft : 0;
    candidate.score = run.totalScore();
    for (uint32_t i = 0; i < 2; ++i) {
        candidate.buffs[i] = run.buffs[i];
        candidate.teams[i] = run.party[i];
    }

    auto [it, fresh] = player.challengeRecords().try_emplace(config->id, candidate);
    if (fresh) return;
    const ChallengeRecord& best = it->second;
    int have = std::popcount(best.stars);
    int got = std::popcount(candidate.stars);
    bool better = got > have ||
                  (got == have && (config->kind == data::ChallengeKind::Memory
                                       ? candidate.roundsUsed < best.roundsUsed
                                       : candidate.score > best.score));
    if (better) it->second = candidate;
}

}  // namespace

namespace challenge {

proto::GetChallengeScRsp history(const Player* player) {
    const data::Tables& tables = data::Tables::get();
    bool cleared = core::Config::get().gameplay.unlockAllChallenges;

    proto::GetChallengeScRsp rsp;
    rsp.retcode = 0;

    for (const data::ChallengeInfo& floor : tables.challenges()) {
        proto::Challenge entry;
        entry.challenge_id = floor.id;
        entry.star = floorStars(player, floor);
        entry.taken_reward = entry.star;
        rsp.challenge_list.push_back(entry);
    }

    for (const data::ChallengeGroupInfo& season : tables.challengeGroups()) {
        proto::ChallengeGroup group;
        group.group_id = season.id;
        if (player != nullptr) {
            // Only what has actually been claimed; the rest shows as a reward to collect.
            const auto& taken = player->challengeRewardsTaken();
            auto it = taken.find(season.id);
            group.taken_stars_count_reward = it == taken.end() ? 0 : it->second;
        } else if (cleared) {
            group.taken_stars_count_reward = tables.challengeRewardStars(season.rewardLineGroupId);
        }
        rsp.challenge_group_list.push_back(group);
    }

    for (const auto& [displayType, level] : kMaxLevels) {
        proto::ChallengeHistoryMaxLevel max;
        max.reward_display_type = displayType;
        max.level = cleared ? level : 0;
        rsp.max_level_list.push_back(max);
    }
    return rsp;
}

proto::LineupInfo extraLineup(const Player& player, const std::vector<uint32_t>& party,
                              proto::ExtraLineupType type, uint32_t leader) {
    Roster roster = player.roster();

    proto::LineupInfo info;
    info.extra_lineup_type = type;
    // An extra lineup is addressed as its type plus ten, which is how the client keeps
    // it out of the six ordinary squads.
    info.index = static_cast<uint32_t>(type) + 10;
    info.max_mp = maxMp(party);
    info.mp = info.max_mp;
    info.leader_slot = leader < party.size() ? leader : 0;

    uint32_t slot = 0;
    for (uint32_t avatarId : party) {
        info.avatar_list.push_back(roster.toLineupAvatar(avatarId, slot++));
    }
    return info;
}

proto::LineupInfo lineup(const Player& player, uint32_t stage) {
    return extraLineup(player, player.challenge().party[half(stage)], lineupTypeOf(stage),
                       player.challenge().leader);
}

proto::CurChallenge current(const Player& player) {
    const ChallengeRun& run = player.challenge();
    const data::ChallengeInfo* config = configOf(player);

    proto::CurChallenge cur;
    cur.challenge_id = run.challengeId;
    cur.status = run.status;
    cur.extra_lineup_type = lineupTypeOf(run.stage);
    cur.dead_avatar_num = run.deadAvatars;
    cur.score_id = run.score[0];
    cur.score_two = run.score[1];
    // The client counts cycles used, not cycles left.
    if (config != nullptr && config->roundLimit >= run.roundsLeft) {
        cur.round_count = config->roundLimit - run.roundsLeft;
    }
    // Present but empty: the client reads through the buff info without a null check.
    cur.stage_info.emplace();
    return cur;
}

const ChallengeArena* arena(const Player& player, ChallengeArena& storage) {
    const data::ChallengeInfo* config = configOf(player);
    if (config == nullptr) return nullptr;
    uint32_t stage = player.challenge().stage;
    storage.mazeGroupId = config->stages[half(stage)].mazeGroupId;
    storage.monsters = &config->stages[half(stage)].monsters;
    storage.party = &player.challenge().party[half(stage)];
    return &storage;
}

bool enterArena(Player& player, proto::SceneInfo& out) {
    const data::ChallengeInfo* config = configOf(player);
    if (config == nullptr) return false;

    uint32_t entryId = config->mapEntranceId;
    if (player.challenge().stage > 1 && config->mapEntranceId2 != 0) {
        entryId = config->mapEntranceId2;
    }

    ChallengeArena storage;
    const ChallengeArena* filter = arena(player, storage);
    return scene::load(player, entryId, 0, true, out, filter);
}

proto::TakeChallengeRewardScRsp takeRewards(Player& player, uint32_t groupId,
                                            std::vector<data::ItemStack>& granted) {
    const data::Tables& tables = data::Tables::get();
    proto::TakeChallengeRewardScRsp rsp;
    rsp.retcode = 0;
    rsp.group_id = groupId;
    granted.clear();

    const data::ChallengeGroupInfo* season = tables.challengeGroup(groupId);
    const std::vector<data::ChallengeRewardLine>* line =
        season != nullptr ? tables.challengeRewardLine(season->rewardLineGroupId) : nullptr;
    if (line == nullptr) {
        rsp.OAKNHADPLJD.emplace();
        return rsp;
    }

    uint32_t earned = 0;
    for (const data::ChallengeInfo& floor : tables.challenges()) {
        if (floor.groupId == groupId) earned += std::popcount(floorStars(&player, floor));
    }

    uint64_t& taken = player.challengeRewardsTaken()[groupId];
    std::vector<data::ItemStack> all;
    for (const data::ChallengeRewardLine& step : *line) {
        uint64_t bit = uint64_t{1} << step.stars;
        if (step.stars > earned || (taken & bit) != 0) continue;
        taken |= bit;
        std::vector<data::ItemStack> items;
        if (const data::RewardInfo* reward = tables.reward(step.rewardId)) {
            items = inventory::rewardItems(*reward);
        }
        proto::TakenChallengeRewardInfo info;
        info.star_count = step.stars;
        info.reward.emplace() = inventory::itemList(items);
        rsp.taken_reward_list.push_back(std::move(info));
        all.insert(all.end(), items.begin(), items.end());
    }

    granted = inventory::merged(all);
    inventory::grant(player, granted);
    rsp.OAKNHADPLJD.emplace() = inventory::itemList(granted);
    return rsp;
}

proto::GetChallengeGroupStatisticsScRsp statistics(const Player& player, uint32_t groupId) {
    const data::Tables& tables = data::Tables::get();
    proto::GetChallengeGroupStatisticsScRsp rsp;
    rsp.retcode = 0;
    rsp.group_id = groupId;

    const data::ChallengeGroupInfo* season = tables.challengeGroup(groupId);
    data::ChallengeKind kind = season != nullptr ? season->kind : data::ChallengeKind::Memory;

    // The highest floor cleared, then the most stars, then the fewest cycles or best score.
    const data::ChallengeInfo* bestFloor = nullptr;
    const ChallengeRecord* best = nullptr;
    for (const data::ChallengeInfo& floor : tables.challenges()) {
        if (floor.groupId != groupId) continue;
        auto it = player.challengeRecords().find(floor.id);
        if (it == player.challengeRecords().end() || it->second.stars == 0) continue;
        const ChallengeRecord& record = it->second;
        bool better = best == nullptr || floor.floor > bestFloor->floor;
        if (!better && floor.floor == bestFloor->floor) {
            int have = std::popcount(best->stars);
            int got = std::popcount(record.stars);
            better = got > have || (got == have && (kind == data::ChallengeKind::Memory
                                                        ? record.roundsUsed < best->roundsUsed
                                                        : record.score > best->score));
        }
        if (better) {
            best = &record;
            bestFloor = &floor;
        }
    }

    Roster roster = player.roster();
    auto lineups = [&](std::vector<proto::ChallengeLineupList>& out) {
        for (const std::vector<uint32_t>& team : best->teams) {
            proto::ChallengeLineupList list;
            uint32_t index = 0;
            for (uint32_t avatarId : team) {
                proto::ChallengeAvatarInfo avatar;
                avatar.avatar_type = proto::AvatarType::AvatarType_AvatarFormalType;
                avatar.id = avatarId;
                const Avatar* source = roster.find(roster.resolvePath(avatarId));
                avatar.level = source != nullptr ? source->level : 1;
                avatar.index = index++;
                list.avatar_list.push_back(avatar);
            }
            out.push_back(std::move(list));
        }
    };

    // The oneof has to be set to the arm that matches the season, or the client reads the
    // wrong one and throws; the record inside stays absent until a floor is cleared.
    switch (kind) {
        case data::ChallengeKind::Story: {
            auto& stats = rsp.challenge_story.emplace();
            rsp.EDKOHAAMONH_case = proto::GetChallengeGroupStatisticsScRsp::k_challenge_story;
            if (best == nullptr) break;
            stats.record_id = bestFloor->id;
            auto& record = stats.PPBHLLOJNEK.emplace();
            record.level = bestFloor->floor;
            record.EEJCPNAEKLJ = static_cast<uint32_t>(std::popcount(best->stars));
            record.buff_one = best->buffs[0];
            record.buff_two = best->buffs[1];
            record.score_id = best->score;
            lineups(record.lineup_list);
            break;
        }
        case data::ChallengeKind::Boss: {
            auto& stats = rsp.challenge_boss.emplace();
            rsp.EDKOHAAMONH_case = proto::GetChallengeGroupStatisticsScRsp::k_challenge_boss;
            if (best == nullptr) break;
            stats.record_id = bestFloor->id;
            auto& record = stats.PPBHLLOJNEK.emplace();
            record.level = bestFloor->floor;
            record.EEJCPNAEKLJ = static_cast<uint32_t>(std::popcount(best->stars));
            record.buff_one = best->buffs[0];
            record.buff_two = best->buffs[1];
            record.score_id = best->score;
            lineups(record.lineup_list);
            break;
        }
        case data::ChallengeKind::Memory: {
            auto& stats = rsp.challenge_default.emplace();
            rsp.EDKOHAAMONH_case = proto::GetChallengeGroupStatisticsScRsp::k_challenge_default;
            if (best == nullptr) break;
            stats.record_id = bestFloor->id;
            auto& record = stats.PPBHLLOJNEK.emplace();
            record.level = bestFloor->floor;
            record.EEJCPNAEKLJ = static_cast<uint32_t>(std::popcount(best->stars));
            record.round_count = best->roundsUsed;
            lineups(record.lineup_list);
            break;
        }
    }
    return rsp;
}

uint32_t stars(const Player& player) {
    const data::ChallengeInfo* config = configOf(player);
    if (config == nullptr) return 0;
    const ChallengeRun& run = player.challenge();
    const data::Tables& tables = data::Tables::get();

    uint32_t mask = 0;
    for (size_t i = 0; i < config->targetIds.size(); ++i) {
        const data::ChallengeTarget* target = tables.challengeTarget(config->targetIds[i]);
        if (target == nullptr) continue;
        bool met = false;
        switch (target->kind) {
            case data::ChallengeTarget::Kind::RoundsLeft:
                met = run.roundsLeft >= target->param;
                break;
            case data::ChallengeTarget::Kind::DeadAvatar:
                met = run.deadAvatars == 0;
                break;
            case data::ChallengeTarget::Kind::TotalScore:
                met = run.totalScore() >= target->param;
                break;
        }
        if (met) mask |= uint32_t{1} << i;
    }
    return mask;
}

namespace {

void pushLineup(net::Session& session, const Player& player) {
    uint32_t stage = player.challenge().stage;

    proto::ChallengeLineupNotify swap;
    swap.extra_lineup_type = lineupTypeOf(stage);
    session.send(cmd::ChallengeLineupNotify, swap);

    proto::SyncLineupNotify sync;
    sync.lineup = lineup(player, stage);
    session.send(cmd::SyncLineupNotify, sync);
}

void settle(net::Session& session, Player& player, bool win) {
    ChallengeRun& run = player.challenge();
    run.status = win ? proto::ChallengeStatus::CHALLENGE_FINISH
                     : proto::ChallengeStatus::CHALLENGE_FAILED;
    run.stars = win ? stars(player) : 0;
    if (win) {
        recordClear(player);
        player.saveNow();
    }

    proto::ChallengeSettleNotify notify;
    notify.challenge_id = run.challengeId;
    notify.is_win = win;
    notify.star = run.stars;
    notify.challenge_score = run.score[0];
    notify.score_two = run.score[1];
    notify.cur_challenge = current(player);
    // Every reward is already reported as taken, so there is nothing to hand over.
    notify.reward.emplace();
    session.send(cmd::ChallengeSettleNotify, notify);

    logging::info("challenge", "floor {} {} with {} star(s), score {}", run.challengeId,
                  win ? "cleared" : "failed", run.stars, run.totalScore());
}

// Walks the run on to its second node and pushes the new arena.
bool advance(net::Session& session, Player& player) {
    ChallengeRun& run = player.challenge();
    ++run.stage;
    run.leader = 0;

    proto::SceneInfo scene;
    if (!enterArena(player, scene)) {
        logging::warn("challenge", "floor {} has no second arena", run.challengeId);
        --run.stage;
        return false;
    }
    pushLineup(session, player);

    proto::EnterSceneByServerScNotify notify;
    notify.scene = std::move(scene);
    notify.lineup = lineup(player, run.stage);
    session.send(cmd::EnterSceneByServerScNotify, notify);
    return true;
}

}  // namespace

bool battleFinished(net::Session& session, Player& player,
                    const proto::PVEBattleResultCsReq& req) {
    ChallengeRun& run = player.challenge();
    const data::ChallengeInfo* config = configOf(player);
    if (config == nullptr) return false;

    // Pure Fiction and Apocalyptic Shadow report a running total, so this node's share
    // is whatever is above what the earlier one banked.
    if (req.stt) {
        uint32_t total = req.stt->challenge_score;
        uint32_t before = run.totalScore();
        run.score[half(run.stage)] = total > before ? total - before : 0;
    }

    if (req.end_status != proto::BattleEndStatus::BATTLE_END_WIN) {
        // Backing out of a node is not losing the floor; the client stays put.
        if (req.end_status != proto::BattleEndStatus::BATTLE_END_QUIT) {
            settle(session, player, false);
        }
        return true;
    }

    if (req.stt) {
        for (const proto::AvatarBattleInfo& avatar : req.stt->battle_avatar_list) {
            if (avatar.avatar_status && avatar.avatar_status->left_hp == 0) ++run.deadAvatars;
        }
        // MoC counts its cycles down across the whole floor, and never below one.
        run.roundsLeft = run.roundsLeft > req.stt->round_cnt ? run.roundsLeft - req.stt->round_cnt
                                                             : 1;
    }

    // Monsters still standing means this node is not over.
    for (const SceneEntity& entity : player.sceneState().entities()) {
        if (entity.kind == EntityKind::Monster) return true;
    }

    if (run.stage >= config->stageNum) {
        settle(session, player, true);
    } else if (config->kind != data::ChallengeKind::Boss) {
        // Apocalyptic Shadow's client asks for the second node itself; the other two
        // expect the server to walk them into it.
        advance(session, player);
    }
    return true;
}

bool nextPhase(net::Session& session, Player& player, proto::SceneInfo& out) {
    ChallengeRun& run = player.challenge();
    const data::ChallengeInfo* config = configOf(player);
    if (config == nullptr || run.stage >= config->stageNum) return false;

    ++run.stage;
    run.leader = 0;
    if (!enterArena(player, out)) {
        --run.stage;
        return false;
    }
    pushLineup(session, player);
    return true;
}

void putBack(net::Session& session, Player& player, uint32_t entryId, const Position& at) {
    proto::SceneInfo scene;
    if (!scene::load(player, entryId, 0, true, scene)) {
        logging::warn("challenge", "cannot put the player back at entry {}", entryId);
        return;
    }
    // scene::load lands on an anchor; the player left from wherever they were standing.
    player.position() = at;

    proto::EnterSceneByServerScNotify notify;
    notify.scene = std::move(scene);
    notify.lineup = scene::lineupInfo(player);
    session.send(cmd::EnterSceneByServerScNotify, notify);

    proto::SyncLineupNotify sync;
    sync.lineup = scene::lineupInfo(player);
    session.send(cmd::SyncLineupNotify, sync);
    player.saveNow();
}

void leave(net::Session& session, Player& player) {
    ChallengeRun& run = player.challenge();
    if (!run.active) return;

    uint32_t entryId = run.origin.entryId;
    Position at = run.originPos;
    run = ChallengeRun{};
    putBack(session, player, entryId, at);
}

}  // namespace challenge
}  // namespace game

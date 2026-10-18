#include "game/challenge.h"

#include <algorithm>
#include <bit>
#include <utility>

#include "core/config.h"
#include "core/logger.h"
#include "data/excel.h"
#include "game/battle.h"
#include "game/inventory.h"
#include "game/player.h"
#include "net/cmd_ids.h"
#include "net/session.h"

namespace game {
namespace {
constexpr std::pair<uint32_t, uint32_t> kMaxLevels[] = {{1, 12}, {2, 4}, {3, 4}};

uint32_t half(uint32_t stage) { return stage > 1 ? 1u : 0u; }

uint32_t fullStars(const data::ChallengeInfo& floor) {
    return floor.targetIds.empty() ? 0 : (uint32_t{1} << floor.targetIds.size()) - 1;
}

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
}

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
                              proto::ExtraLineupType type, uint32_t leader, uint32_t mpUsed) {
    Roster roster = player.roster();

    proto::LineupInfo info;
    info.extra_lineup_type = type;
    info.index = static_cast<uint32_t>(type) + 10;
    info.max_mp = maxMp(party);
    info.mp = info.max_mp - std::min(mpUsed, info.max_mp);
    info.leader_slot = leader < party.size() ? leader : 0;

    uint32_t slot = 0;
    for (uint32_t avatarId : party) {
        info.avatar_list.push_back(roster.toLineupAvatar(avatarId, slot++));
    }
    return info;
}

proto::LineupInfo lineup(const Player& player, uint32_t stage) {
    const ChallengeRun& run = player.challenge();
    return extraLineup(player, run.party[half(stage)], lineupTypeOf(stage), run.leader,
                       run.mpUsed[half(stage)]);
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

    std::vector<uint32_t> blessings;
    for (uint32_t buffId : run.buffs) {
        if (buffId != 0) blessings.push_back(buffId);
    }
    auto& stage = cur.stage_info.emplace();
    if (config == nullptr) return cur;

    switch (config->kind) {
        case data::ChallengeKind::Memory:
            cur.round_count = config->roundLimit > run.roundsLeft ? config->roundLimit - run.roundsLeft : 0;
            break;
        case data::ChallengeKind::Story:
            cur.round_count = config->roundLimit;
            stage.cur_story_buffs.emplace().buff_list = blessings;
            stage.KKNBOACNCON_case = proto::ChallengeCurBuffInfo::k_cur_story_buffs;
            break;
        case data::ChallengeKind::Boss: {
            cur.round_count = config->roundLimit;
            auto& boss = stage.cur_boss_buffs.emplace();
            boss.buff_list = blessings;
            boss.challenge_boss_const = 1;
            stage.KKNBOACNCON_case = proto::ChallengeCurBuffInfo::k_cur_boss_buffs;
            break;
        }
    }
    return cur;
}

void prepareBattle(const Player& player, BattleRequest& request) {
    const data::ChallengeInfo* config = configOf(player);
    if (config == nullptr) return;
    const ChallengeRun& run = player.challenge();

    request.party = run.curParty();
    request.mazeBuffId = config->mazeBuffId;
    request.stageBuffId = run.buffs[half(run.stage)];
    request.scoreSoFar = run.totalScore();
    request.battleTargetIds = config->battleTargetIds;
    switch (config->kind) {
        case data::ChallengeKind::Memory:
            request.roundsLimit = run.roundsLeft;
            break;
        case data::ChallengeKind::Story:
            request.roundsLimit = config->roundLimit;
            request.battleType = "PF";
            break;
        case data::ChallengeKind::Boss:
            request.roundsLimit = config->roundLimit;
            request.battleType = "AS";
            break;
    }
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
                avatar.skin_id = roster.skinOf(roster.resolvePath(avatarId));
                avatar.index = index++;
                list.avatar_list.push_back(avatar);
            }
            out.push_back(std::move(list));
        }
    };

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

void scoreBattle(ChallengeRun& run, const data::ChallengeInfo& config,
                 const proto::PVEBattleResultCsReq& req) {
    if (!req.stt) return;
    const auto& stt = *req.stt;
    uint32_t& score = run.score[half(run.stage)];

    switch (config.kind) {
        case data::ChallengeKind::Memory:
            for (const proto::AvatarBattleInfo& avatar : stt.battle_avatar_list) {
                if (avatar.avatar_status && avatar.avatar_status->left_hp == 0) ++run.deadAvatars;
            }
            run.roundsLeft = run.roundsLeft > stt.round_cnt ? run.roundsLeft - stt.round_cnt : 1;
            break;
        case data::ChallengeKind::Story: {
            uint32_t before = run.totalScore() - score;
            score = stt.challenge_score > before ? stt.challenge_score - before : 0;
            break;
        }
        case data::ChallengeKind::Boss: {
            auto targets = stt.battle_target_info.find(1);
            if (targets == stt.battle_target_info.end()) break;
            score = 0;
            for (const proto::BattleTarget& target : targets->second.battle_target_list) {
                score += target.progress;
            }
            break;
        }
    }
}

void settleBossPhase(net::Session& session, const Player& player,
                     const proto::PVEBattleResultCsReq& req, bool last) {
    const ChallengeRun& run = player.challenge();
    proto::ChallengeBossPhaseSettleNotify notify;
    notify.challenge_id = run.challengeId;
    notify.phase = run.stage;
    notify.is_second_half = run.stage > 1;
    notify.is_win = last;
    notify.star = last ? stars(player) : 0;
    notify.challenge_score = run.score[0];
    notify.score_two = run.score[1];
    notify.page_type = 1;
    notify.is_reward = true;
    if (req.stt) {
        auto targets = req.stt->battle_target_info.find(1);
        if (targets != req.stt->battle_target_info.end()) {
            notify.battle_target_list = targets->second.battle_target_list;
        }
    }
    session.send(cmd::ChallengeBossPhaseSettleNotify, notify);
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
    notify.reward.emplace();
    session.send(cmd::ChallengeSettleNotify, notify);

    logging::info("challenge", "floor {} {} with {} star(s), score {}", run.challengeId,
                  win ? "cleared" : "failed", run.stars, run.totalScore());
}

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
}

bool battleFinished(net::Session& session, Player& player,
                    const proto::PVEBattleResultCsReq& req) {
    ChallengeRun& run = player.challenge();
    const data::ChallengeInfo* config = configOf(player);
    if (config == nullptr) return false;
    if (req.end_status == proto::BattleEndStatus::BATTLE_END_QUIT) return true;

    bool won = req.end_status == proto::BattleEndStatus::BATTLE_END_WIN;
    bool timedOut = req.end_status == proto::BattleEndStatus::BATTLE_END_LOSE &&
                    config->kind != data::ChallengeKind::Memory;
    if (!won && !timedOut) {
        settle(session, player, false);
        return true;
    }

    scoreBattle(run, *config, req);
    if (won) {
        for (const SceneEntity& entity : player.sceneState().entities()) {
            if (entity.kind == EntityKind::Monster) return true;
        }
    }

    bool last = run.stage >= config->stageNum;
    if (config->kind == data::ChallengeKind::Boss) settleBossPhase(session, player, req, last);
    if (last) {
        settle(session, player, true);
    } else if (config->kind != data::ChallengeKind::Boss) {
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
}
}

#include "game/battle.h"

#include <algorithm>

#include "core/config.h"
#include "core/logger.h"
#include "core/util.h"
#include "data/excel.h"
#include "game/player.h"
#include "game/scene.h"
#include "game/srtools.h"

namespace game {
namespace {
constexpr uint32_t kAllWaves = 0xFFFFFFFFu;
constexpr uint32_t kNoOwner = 0xFFFFFFFFu;
constexpr uint32_t kAmbushBuffId = 1000102;
constexpr uint32_t kIgnoreWeaknessBuffId = 1000119;
constexpr uint32_t kLeaderCheckBuffId = 1000121;
constexpr uint32_t kInvasionAttackBuffBase = 3034000;
constexpr uint32_t kInvasionSupportBuffBase = 3034010;
constexpr uint32_t kInvasionSupportLevels = 3;
constexpr uint32_t kPlaceholderRelicId = 61011;

bool ownedByLeader(uint32_t buffId) {
    return buffId == 141202 || buffId == 141403 || buffId == kLeaderCheckBuffId;
}

proto::BattleBuff makeBuff(uint32_t id, uint32_t level, uint32_t ownerIndex) {
    proto::BattleBuff buff;
    buff.id = id;
    buff.level = level;
    buff.owner_index = ownerIndex;
    buff.wave_flag = kAllWaves;
    return buff;
}

void addWave(proto::SceneBattleInfo& info, uint32_t stageId,
             const std::vector<uint32_t>& monsterIds, uint32_t level) {
    if (monsterIds.empty()) return;
    proto::SceneMonsterWave wave;
    wave.battle_wave_id = static_cast<uint32_t>(info.monster_wave_list.size()) + 1;
    wave.battle_stage_id = stageId;
    wave.monster_param.emplace().level = level;
    for (uint32_t id : monsterIds) {
        proto::SceneMonster monster;
        monster.monster_id = id;
        wave.monster_list.push_back(monster);
    }
    info.monster_wave_list.push_back(std::move(wave));
}

void addStageWaves(proto::SceneBattleInfo& info, uint32_t stageId) {
    const data::StageInfo* stage = data::Tables::get().stage(stageId);
    if (stage == nullptr) {
        logging::warn("battle", "stage {} is not in the tables", stageId);
        return;
    }
    for (const std::vector<uint32_t>& wave : stage->waves) addWave(info, stageId, wave, 0);
}

bool useSrToolsBattle(const BattleConfig& config, bool allowOverride) {
    if (config.waves.empty() || config.stageId == 0) return false;
    const std::string& source = core::Config::get().gameplay.battleSource;
    if (source == "stage") return false;
    if (source == "srtools") return true;
    return allowOverride;
}

std::vector<uint32_t> partyFor(const Player& player, const BattleRequest& request,
                               const BattleConfig& config) {
    if (!request.party.empty()) return request.party;
    if (config.customLineup.empty()) return player.lineups().curMembers();
    std::vector<uint32_t> party;
    for (const auto& [slot, avatarId] : config.customLineup) {
        if (avatarId != 0) party.push_back(avatarId);
    }
    return party;
}

void addSrToolsWaves(proto::SceneBattleInfo& info, const BattleConfig& config, uint32_t runs) {
    info.stage_id = config.stageId;
    info.rounds_limit = config.cycleCount;
    for (uint32_t run = 0; run < runs; ++run) {
        for (const std::vector<BattleMonster>& wave : config.waves) {
            std::vector<uint32_t> ids;
            uint32_t level = 1;
            for (const BattleMonster& monster : wave) {
                ids.insert(ids.end(), std::max(1u, monster.amount), monster.monsterId);
                level = std::max(level, monster.level);
            }
            addWave(info, config.stageId, ids, level);
        }
    }
    for (const BattleBuff& blessing : config.blessings) {
        proto::BattleBuff buff = makeBuff(blessing.id, blessing.level, kNoOwner);
        for (const auto& [key, value] : blessing.dynamicValues) buff.dynamic_values[key] = value;
        info.buff_list.push_back(std::move(buff));
    }
    if (config.battleType == "SU" && config.pathResonanceId != 0) {
        auto& event = info.battle_event.emplace_back();
        event.battle_event_id = config.pathResonanceId;
        auto& bar = event.status.emplace().sp_bar.emplace();
        bar.cur_sp = 10000;
        bar.max_sp = 10000;
    }
}

void addMonsterWaves(proto::SceneBattleInfo& info, const Player& player,
                     const std::vector<uint32_t>& entityIds) {
    const data::Tables& tables = data::Tables::get();
    for (uint32_t entityId : entityIds) {
        const SceneEntity* entity = player.sceneState().find(entityId);
        if (entity == nullptr || entity->kind != EntityKind::Monster) continue;
        uint32_t stageId = entity->stageId != 0
                               ? entity->stageId
                               : tables.stageForEvent(entity->eventId, player.worldLevel());
        if (info.stage_id == 0) info.stage_id = stageId;

        const data::StageInfo* stage = tables.stage(stageId);
        if (stage == nullptr || stage->waves.empty()) {
            addWave(info, stageId, {entity->configId}, 0);
            continue;
        }
        for (const std::vector<uint32_t>& wave : stage->waves) addWave(info, stageId, wave, 0);
    }
}

void addBattleTargets(proto::SceneBattleInfo& info, const std::string& battleType,
                      const std::vector<uint32_t>& targets, uint32_t progress) {
    auto add = [&](uint32_t key, uint32_t id) {
        proto::BattleTarget entry;
        entry.id = id;
        entry.progress = progress;
        info.battle_target_info[key].battle_target_list.push_back(entry);
    };
    if (battleType == "PF") {
        add(1, info.stage_id >= 30309011 ? 10003u : 10002u);
        for (uint32_t key = 2; key <= 4; ++key) info.battle_target_info[key];
        if (targets.empty()) {
            add(5, 2001);
            add(5, 2002);
        }
        for (uint32_t id : targets) add(5, id);
    } else if (battleType == "AS") {
        add(1, 90004);
        add(1, 90005);
    } else if (battleType == "AA") {
        for (uint32_t key = 1; key <= 4; ++key) info.battle_target_info[key];
        for (uint32_t id : targets) {
            const data::BattleTargetInfo* config = data::Tables::get().battleTarget(id);
            proto::BattleTarget entry;
            entry.id = id;
            entry.total_progress = config != nullptr ? config->param : 0;
            info.battle_target_info[5].battle_target_list.push_back(entry);
        }
    }
}

void addEntryBuff(proto::SceneBattleInfo& info, const Roster& roster, const BattleRequest& request,
                  uint32_t casterAvatarId, uint32_t casterIndex) {
    if (request.attackedByEntityId != 0) {
        proto::BattleBuff buff = makeBuff(kAmbushBuffId, 1, kNoOwner);
        buff.wave_flag = 1;
        info.buff_list.push_back(std::move(buff));
        return;
    }
    if (request.casterEntityId == 0) return;

    const data::AvatarInfo* caster = data::Tables::get().avatar(casterAvatarId);
    if (caster == nullptr || caster->attackBuffId == 0) return;
    if (const Avatar* source = roster.find(casterAvatarId)) {
        const auto& techniques = source->techniques;
        if (std::find(techniques.begin(), techniques.end(), kIgnoreWeaknessBuffId) != techniques.end()) return;
    }
    proto::BattleBuff buff = makeBuff(caster->attackBuffId, 1, casterIndex);
    buff.dynamic_values["SkillIndex"] = static_cast<float>(request.skillIndex + 1);
    info.buff_list.push_back(std::move(buff));
}

void addSharedBuffs(proto::SceneBattleInfo& info, const Player& player, const BattleRequest& request,
                    uint32_t leaderIndex) {
    if (request.roundsLimit != 0) info.rounds_limit = request.roundsLimit;
    for (uint32_t buffId : {request.mazeBuffId, request.stageBuffId}) {
        if (buffId != 0) info.buff_list.push_back(makeBuff(buffId, 1, kNoOwner));
    }
    for (uint32_t buffId : request.floorBuffIds) {
        if (buffId != 0) info.buff_list.push_back(makeBuff(buffId, 1, kNoOwner));
    }
    for (const SlotBuff& buff : request.slotBuffs) {
        info.buff_list.push_back(makeBuff(buff.buffId, 1, buff.slot));
    }

    const data::Tables& tables = data::Tables::get();
    if (uint32_t invasion = tables.stageInvasion(info.stage_id)) {
        for (uint32_t base : {kInvasionAttackBuffBase, kInvasionSupportBuffBase}) {
            if (base == kInvasionSupportBuffBase && invasion > kInvasionSupportLevels) continue;
            proto::BattleBuff buff = makeBuff(base + invasion, 1, leaderIndex);
            buff.target_index_list.push_back(0);
            buff.dynamic_values["SkillIndex"] = 1.0f;
            info.buff_list.push_back(std::move(buff));
        }
    }

    if (!player.globalBuffs()) return;
    for (uint32_t buffId : tables.globalMazeBuffs()) {
        bool present = std::any_of(info.buff_list.begin(), info.buff_list.end(),
                                   [&](const proto::BattleBuff& b) { return b.id == buffId; });
        if (!present) info.buff_list.push_back(makeBuff(buffId, 1, kNoOwner));
    }
}

void applyCustomStats(proto::SceneBattleInfo& info, const std::vector<SubAffix>& stats) {
    if (stats.empty()) return;
    for (proto::BattleAvatar& avatar : info.battle_avatar_list) {
        if (avatar.relic_list.empty()) {
            proto::BattleRelic filler;
            filler.id = kPlaceholderRelicId;
            filler.main_affix_id = 1;
            filler.level = 1;
            avatar.relic_list.push_back(std::move(filler));
        }
        proto::BattleRelic& relic = avatar.relic_list.front();
        for (const SubAffix& stat : stats) {
            auto it = std::find_if(relic.sub_affix_list.begin(), relic.sub_affix_list.end(),
                                   [&](const proto::RelicAffix& a) { return a.affix_id == stat.id; });
            if (it == relic.sub_affix_list.end()) {
                it = relic.sub_affix_list.emplace(relic.sub_affix_list.end());
                it->affix_id = stat.id;
            }
            it->cnt = stat.count;
            it->step = stat.step;
        }
    }
}
}

namespace battle {
proto::SceneBattleInfo create(Player& player, const BattleRequest& request) {
    Roster roster = player.roster();
    const BattleConfig& config = roster.data().battle;

    proto::SceneBattleInfo info;
    info.battle_id = player.nextBattleId();
    info.world_level = player.worldLevel();
    info.logic_random_seed = util::randomU32();

    std::vector<uint32_t> party = partyFor(player, request, config);
    if (party.empty()) {
        logging::warn("battle", "no party to fight with");
        return info;
    }

    uint32_t lastSlot = static_cast<uint32_t>(party.size() - 1);
    uint32_t leaderIndex = std::min(scene::activeLeader(player), lastSlot);
    uint32_t casterIndex = request.casterEntityId != 0 && request.casterEntityId <= party.size()
                               ? request.casterEntityId - 1
                               : leaderIndex;

    for (uint32_t index = 0; index < party.size(); ++index) {
        info.battle_avatar_list.push_back(roster.toBattleAvatar(party[index], index, info.buff_list));
    }
    for (proto::BattleBuff& buff : info.buff_list) {
        if (ownedByLeader(buff.id)) buff.owner_index = casterIndex;
    }

    bool srtools = useSrToolsBattle(config, request.allowSrToolsOverride);
    if (srtools) {
        addSrToolsWaves(info, config, std::max(1u, request.wave));
        addBattleTargets(info, config.battleType, {}, 0);
    } else if (!request.stageIds.empty()) {
        info.stage_id = request.stageIds.front();
        for (uint32_t stageId : request.stageIds) addStageWaves(info, stageId);
    } else {
        addMonsterWaves(info, player, request.monsterEntityIds);
    }

    addSharedBuffs(info, player, request, casterIndex);
    if (!request.battleType.empty()) {
        addBattleTargets(info, request.battleType, request.battleTargetIds, request.scoreSoFar);
    }
    addEntryBuff(info, roster, request, roster.resolvePath(party[casterIndex]), casterIndex);
    applyCustomStats(info, config.customStats);

    BattleContext& context = player.battle();
    context.active = true;
    context.battleId = info.battle_id;
    context.stageId = info.stage_id;
    context.cocoonId = request.cocoonId;
    context.wave = request.wave;
    context.monsterEntityIds = request.monsterEntityIds;
    context.staminaCost = srtools ? 0 : request.staminaCost;
    context.mappingInfoId = srtools ? 0 : request.mappingInfoId;
    context.worldLevel = request.worldLevel != 0 ? request.worldLevel : player.worldLevel();
    context.runs = std::max(1u, request.wave);

    logging::debug("battle", "battle {} stage {} with {} wave(s) and {} buff(s)", info.battle_id,
                   info.stage_id, info.monster_wave_list.size(), info.buff_list.size());
    return info;
}

bool srToolsTakesOver(const Player& player, const BattleRequest& request) {
    Roster roster = player.roster();
    return useSrToolsBattle(roster.data().battle, request.allowSrToolsOverride);
}
}
}

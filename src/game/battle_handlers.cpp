#include <algorithm>

#include "core/logger.h"
#include "core/util.h"
#include "data/excel.h"
#include "game/battle.h"
#include "game/challenge.h"
#include "game/grid_fight.h"
#include "game/handlers.h"
#include "game/horiz.h"
#include "game/inventory.h"
#include "game/notify.h"
#include "game/peak.h"
#include "game/player.h"
#include "game/scene.h"
#include "game/tierce.h"
#include "net/cmd_ids.h"
#include "net/handler.h"
#include "net/session.h"
#include "proto/gen/protos.h"

namespace game {
namespace {
constexpr uint32_t kBasicAttack = 0;
constexpr uint32_t kTechnique = 1;
constexpr uint32_t kFodderKillers[] = {1308, 1408, 1506, 1510};
constexpr uint32_t kMpBoxes[] = {100025, 101016, 102006, 103015, 104009, 105012, 105202};
constexpr uint32_t kMpBoxRestore = 2;
constexpr uint32_t kPropDestructed = 25;
constexpr int32_t kFieldLifeMs = 45 * 1000;
constexpr uint32_t kRetcodeEntityNotExist = 2600;

int64_t now() { return static_cast<int64_t>(util::nowSec()); }

const proto::MotionInfo* targetMotion(const proto::SceneCastSkillCsReq& req) {
    return req.target_motion.has() ? &*req.target_motion : nullptr;
}

const SceneEntity* actorOf(const Player& player, uint32_t entityId) {
    const SceneEntity* entity = player.sceneState().find(entityId);
    return entity != nullptr && entity->kind == EntityKind::Actor ? entity : nullptr;
}

bool inChallenge(const Player& player) {
    return player.challenge().active || player.peak().active || player.tierce().active ||
           player.horizArena().active;
}

bool clearsFodder(const Player& player, uint32_t skillIndex, const SceneEntity* caster) {
    if (skillIndex != kTechnique || caster == nullptr || inChallenge(player)) return false;
    return std::find(std::begin(kFodderKillers), std::end(kFodderKillers), caster->avatarId) !=
           std::end(kFodderKillers);
}

bool isMinion(uint32_t monsterId) {
    const data::Tables& tables = data::Tables::get();
    const data::MonsterInfo* monster = tables.monster(monsterId);
    if (monster == nullptr) return false;
    const std::string* rank = tables.monsterRank(monster->templateId);
    return rank != nullptr && rank->starts_with("Minion");
}

const data::TechniqueInfo* techniqueOf(const Player& player, const SceneEntity* caster) {
    if (caster == nullptr) return nullptr;
    return data::Tables::get().technique(player.roster().resolvePath(caster->avatarId));
}

void addBuffs(Player& player, std::vector<SceneBuff>& added, uint32_t entityId, uint32_t ownerAvatarId,
              const std::vector<data::TechniqueBuff>& buffs) {
    for (const data::TechniqueBuff& source : buffs) {
        SceneBuff buff;
        buff.entityId = entityId;
        buff.buffId = source.id;
        buff.ownerAvatarId = ownerAvatarId;
        buff.lifeTime = source.lifeTime;
        buff.addedMs = util::nowMs();
        player.sceneState().addBuff(buff);
        added.push_back(buff);
    }
}

std::vector<uint32_t> summonsOf(const Player& player, uint32_t unitId = 0) {
    std::vector<uint32_t> ids;
    for (const SceneEntity& entity : player.sceneState().entities()) {
        if (entity.kind == EntityKind::Summon && (unitId == 0 || entity.configId == unitId)) ids.push_back(entity.entityId);
    }
    return ids;
}

void dropSummons(net::Session& session, Player& player, const std::vector<uint32_t>& ids) {
    notify::summonsRemoved(session, player, ids);
    for (uint32_t id : ids) player.sceneState().remove(id);
}

void summon(net::Session& session, Player& player, std::vector<SceneBuff>& added, const SceneEntity& caster,
            const data::TechniqueSummon& unit, const proto::MotionInfo* at) {
    dropSummons(session, player, summonsOf(player, unit.unitId));
    const data::SummonUnitInfo* info = data::Tables::get().summonUnit(unit.unitId);
    bool attached = unit.buffId != 0 || (info != nullptr && info->attachToCaster);
    SceneEntity entity;
    entity.entityId = player.sceneState().nextSummonEntityId();
    entity.kind = EntityKind::Summon;
    entity.configId = unit.unitId;
    entity.avatarId = caster.avatarId;
    entity.attachEntityId = attached ? caster.entityId : 0;
    player.sceneState().add(entity);

    int32_t lifeMs = unit.lifeTime < 0 ? -1 : static_cast<int32_t>(unit.lifeTime * 1000.0f);
    if (unit.buffId == 0 && lifeMs < 0) lifeMs = kFieldLifeMs;
    proto::MotionInfo motion = toMotion(player.position());
    if (!attached && at != nullptr && at->pos.has()) {
        motion.pos = at->pos;
        if (at->rot.has()) motion.rot = at->rot;
    }
    notify::summonAdded(session, player, motion, entity.entityId, unit.unitId, caster.entityId,
                        entity.attachEntityId, lifeMs);
    if (unit.buffId == 0) return;

    SceneBuff buff;
    buff.entityId = caster.entityId;
    buff.buffId = unit.buffId;
    buff.ownerAvatarId = caster.avatarId;
    buff.lifeTime = unit.lifeTime;
    buff.addedMs = util::nowMs();
    buff.summonEntityId = entity.entityId;
    player.sceneState().addBuff(buff);
    added.push_back(buff);
}

void castTechnique(net::Session& session, Player& player, const SceneEntity& caster,
                   const proto::MotionInfo* at, const std::vector<uint32_t>& monsters = {}) {
    const data::TechniqueInfo* technique = techniqueOf(player, &caster);
    if (technique == nullptr) return;

    std::vector<SceneBuff> added;
    addBuffs(player, added, caster.entityId, caster.avatarId, technique->cast);
    for (const data::TechniqueSummon& unit : technique->summons) summon(session, player, added, caster, unit, at);
    for (uint32_t monster : monsters) addBuffs(player, added, monster, caster.avatarId, technique->onHit);
    notify::buffsAdded(session, added);
}

void swingAttack(net::Session& session, Player& player, const SceneEntity& caster) {
    const data::TechniqueInfo* technique = techniqueOf(player, &caster);
    if (technique == nullptr) return;

    std::vector<SceneBuff> cleared;
    std::vector<uint32_t> summons;
    for (uint32_t buffId : technique->attackClears) {
        for (const SceneBuff& buff : player.sceneState().buffs()) {
            if (buff.entityId == caster.entityId && buff.buffId == buffId && buff.summonEntityId != 0) {
                summons.push_back(buff.summonEntityId);
            }
        }
        if (player.sceneState().removeBuff(caster.entityId, buffId)) {
            cleared.push_back({.entityId = caster.entityId, .buffId = buffId});
        }
    }
    notify::buffsRemoved(session, cleared);
    dropSummons(session, player, summons);
}

bool expired(const SceneBuff& buff, uint64_t nowMs) {
    return buff.lifeTime >= 0 && buff.addedMs + static_cast<uint64_t>(buff.lifeTime * 1000.0f) <= nowMs;
}

void consumeSceneBuffs(net::Session& session, Player& player, const std::vector<uint32_t>& fought) {
    SceneState& scene = player.sceneState();
    uint64_t nowMs = util::nowMs();
    std::vector<SceneBuff> consumed;
    for (const SceneBuff& buff : scene.takeBuffs()) {
        if (expired(buff, nowMs)) continue;
        const SceneEntity* owner = scene.find(buff.entityId);
        bool inFight = owner == nullptr || owner->kind == EntityKind::Actor ||
                       std::find(fought.begin(), fought.end(), buff.entityId) != fought.end();
        if (inFight) {
            consumed.push_back(buff);
        } else {
            scene.addBuff(buff);
        }
    }
    notify::buffsRemoved(session, consumed);
    dropSummons(session, player, summonsOf(player));
}

void syncMp(net::Session& session, const Player& player, proto::SyncLineupReason reason) {
    proto::SyncLineupNotify sync;
    sync.lineup = scene::activeLineup(player);
    sync.reason_list.push_back(reason);
    session.send(cmd::SyncLineupNotify, sync);
}

void breakMpBoxes(net::Session& session, Player& player, const std::vector<uint32_t>& hit) {
    if (inChallenge(player)) return;
    uint32_t broken = 0;
    for (uint32_t id : hit) {
        SceneEntity* prop = player.sceneState().find(id);
        if (prop == nullptr || prop->kind != EntityKind::Prop || prop->state == kPropDestructed) continue;
        if (std::find(std::begin(kMpBoxes), std::end(kMpBoxes), prop->configId) == std::end(kMpBoxes)) continue;
        prop->state = kPropDestructed;
        ++broken;
    }
    if (broken == 0) return;
    LineupBook& book = player.lineups();
    book.setMp(book.mp() + broken * kMpBoxRestore);
    player.save();
    syncMp(session, player, proto::SyncLineupReason::SyncLineupReason_SyncReasonMpAddPropHit);
}

std::vector<uint32_t> struckMonsters(const Player& player, const proto::SceneCastSkillCsReq& req,
                                     uint32_t ambusher) {
    std::vector<uint32_t> monsters;
    auto collect = [&](uint32_t id) {
        const SceneEntity* entity = player.sceneState().find(id);
        if (entity == nullptr || entity->kind != EntityKind::Monster) return;
        if (std::find(monsters.begin(), monsters.end(), id) == monsters.end()) monsters.push_back(id);
    };
    if (ambusher != 0) collect(ambusher);
    for (uint32_t id : req.hit_target_entity_id_list) collect(id);
    for (uint32_t id : req.assist_monster_entity_id_list) collect(id);
    for (const proto::AssistMonsterEntityInfo& info : req.assist_monster_entity_info) {
        for (uint32_t id : info.entity_id_list) collect(id);
    }
    return monsters;
}

void reportMonsters(proto::SceneCastSkillScRsp& rsp, const std::vector<uint32_t>& entityIds,
                    proto::MonsterBattleType type) {
    for (uint32_t id : entityIds) {
        proto::HitMonsterBattleInfo hit;
        hit.target_monster_entity_id = id;
        hit.monster_battle_type = type;
        rsp.monster_battle_info.push_back(hit);
    }
}

bool affordable(Player& player, const BattleRequest& request) {
    if (request.staminaCost == 0 || battle::srToolsTakesOver(player, request)) return true;
    inventory::refreshStamina(player, now());
    return player.stamina() >= request.staminaCost;
}

void applyFarmElement(Player& player, BattleRequest& request) {
    const FarmElementActivation& active = player.farmElement();
    const std::vector<uint32_t>& ids = request.monsterEntityIds;
    if (active.entityId == 0 || std::find(ids.begin(), ids.end(), active.entityId) == ids.end()) return;

    const data::Tables& tables = data::Tables::get();
    uint32_t worldLevel = active.worldLevel != 0 ? active.worldLevel : player.worldLevel();
    const data::FarmElementInfo* element =
        tables.farmElement(tables.farmElementStage(active.elementId, worldLevel));
    if (element == nullptr) {
        logging::warn("battle", "activated farm element {} names no shadow at world level {}",
                      active.elementId, worldLevel);
        return;
    }
    request.staminaCost = element->staminaCost;
    request.mappingInfoId = element->mappingInfoId;
    request.worldLevel = element->worldLevel != 0 ? element->worldLevel : worldLevel;
    if (!affordable(player, request)) {
        logging::info("battle", "not enough stamina for shadow {}", element->id);
        request.staminaCost = 0;
        request.mappingInfoId = 0;
    }
}

proto::SceneBattleInfo startBattle(net::Session& session, Player& player, const BattleRequest& request) {
    consumeSceneBuffs(session, player, request.monsterEntityIds);
    return battle::create(player, request);
}

void onSceneCastSkill(net::Session& session, const proto::SceneCastSkillCsReq& req) {
    Player* player = playerOf(session, "SceneCastSkill");
    if (player == nullptr) return;

    proto::SceneCastSkillScRsp rsp;
    rsp.retcode = 0;
    rsp.cast_entity_id = req.cast_entity_id;

    const SceneEntity* swinger = player->sceneState().find(req.attacked_by_entity_id);
    const SceneEntity* caster = actorOf(*player, req.attacked_by_entity_id);
    uint32_t ambusher = swinger != nullptr && swinger->kind == EntityKind::Monster ? swinger->entityId : 0;
    std::vector<uint32_t> monsters = struckMonsters(*player, req, ambusher);
    breakMpBoxes(session, *player, req.hit_target_entity_id_list);

    logging::debug("battle", "cast {} by {} skill {} hit {} target(s), {} of them monsters",
                   req.cast_entity_id, req.attacked_by_entity_id, req.skill_index,
                   req.hit_target_entity_id_list.size() + req.assist_monster_entity_id_list.size(),
                   monsters.size());

    if (monsters.empty()) {
        if (caster != nullptr && req.skill_index == kTechnique) castTechnique(session, *player, *caster, targetMotion(req));
        if (caster != nullptr && req.skill_index == kBasicAttack) swingAttack(session, *player, *caster);
        session.send(cmd::SceneCastSkillScRsp, rsp);
        return;
    }

    const data::TechniqueInfo* technique = techniqueOf(*player, caster);
    if (req.skill_index == kTechnique && technique != nullptr && !technique->startsBattle) {
        castTechnique(session, *player, *caster, targetMotion(req), monsters);
        reportMonsters(rsp, monsters, proto::MonsterBattleType::MONSTER_BATTLE_TYPE_NO_BATTLE);
        session.send(cmd::SceneCastSkillScRsp, rsp);
        return;
    }

    if (clearsFodder(*player, req.skill_index, caster)) {
        bool allMinions = std::all_of(monsters.begin(), monsters.end(), [&](uint32_t entityId) {
            const SceneEntity* entity = player->sceneState().find(entityId);
            return entity != nullptr && isMinion(entity->configId);
        });
        if (allMinions) {
            reportMonsters(rsp, monsters, proto::MonsterBattleType::MONSTER_BATTLE_TYPE_DIRECT_DIE_SKIP_BATTLE);
            notify::monstersRemoved(session, *player, monsters);
            session.send(cmd::SceneCastSkillScRsp, rsp);
            return;
        }
    }

    BattleRequest request;
    request.casterEntityId = caster != nullptr ? caster->entityId : 0;
    request.attackedByEntityId = ambusher;
    request.skillIndex = req.skill_index;
    request.monsterEntityIds = monsters;
    challenge::prepareBattle(*player, request);
    tierce::prepareBattle(*player, request);
    peak::prepareBattle(*player, request);
    horiz::prepareBattle(*player, request);
    applyFarmElement(*player, request);
    rsp.battle_info = startBattle(session, *player, request);
    reportMonsters(rsp, monsters, proto::MonsterBattleType::MONSTER_BATTLE_TYPE_TRIGGER_BATTLE);
    session.send(cmd::SceneCastSkillScRsp, rsp);
}

void onSceneCastSkillCostMp(net::Session& session, const proto::SceneCastSkillCostMpCsReq& req) {
    Player* player = playerOf(session, "SceneCastSkillCostMp");
    if (player == nullptr) return;

    scene::spendMp(*player);
    player->save();
    syncMp(session, *player, proto::SyncLineupReason::SyncLineupReason_SyncReasonNone);

    proto::SceneCastSkillCostMpScRsp rsp;
    rsp.retcode = 0;
    rsp.cast_entity_id = req.cast_entity_id;
    session.send(cmd::SceneCastSkillCostMpScRsp, rsp);
}

void retreatToStart(net::Session& session, Player& player) {
    const Position& start = player.sceneState().spawn();
    player.position() = start;

    proto::SceneEntityMoveScNotify move;
    move.entry_id = player.location().entryId;
    move.motion = toMotion(start);
    session.send(cmd::SceneEntityMoveScNotify, move);
}

std::vector<uint32_t> defeated(const Player& player, const std::vector<uint32_t>& entityIds) {
    const data::Tables& tables = data::Tables::get();
    std::vector<uint32_t> out;
    for (uint32_t entityId : entityIds) {
        const SceneEntity* entity = player.sceneState().find(entityId);
        if (entity == nullptr || entity->kind != EntityKind::Monster) continue;
        if (entityId == player.farmElement().entityId) continue;
        uint32_t stage = entity->stageId != 0
                             ? entity->stageId
                             : tables.stageForEvent(entity->eventId, player.worldLevel());
        if (stage != 0 && tables.farmElement(stage) != nullptr) continue;
        out.push_back(entityId);
    }
    return out;
}

BattleRequest cocoonRequest(uint32_t cocoonId, uint32_t wave, uint32_t worldLevel) {
    BattleRequest request;
    request.cocoonId = cocoonId;
    request.wave = std::max(1u, wave);
    request.allowSrToolsOverride = true;
    request.worldLevel = worldLevel;

    const data::CocoonInfo* cocoon = data::Tables::get().cocoon(cocoonId, worldLevel);
    if (cocoon == nullptr || cocoon->stageIds.empty()) {
        logging::warn("battle", "cocoon {} has no stage at world level {}", cocoonId, worldLevel);
        return request;
    }
    request.staminaCost = cocoon->staminaCost * request.wave;
    request.mappingInfoId = cocoon->mappingInfoId;
    for (uint32_t run = 0; run < request.wave; ++run) {
        uint32_t pick = util::randomRange(0, static_cast<uint32_t>(cocoon->stageIds.size()) - 1);
        request.stageIds.push_back(cocoon->stageIds[pick]);
    }
    return request;
}

std::vector<data::ItemStack> payOut(net::Session& session, Player& player, uint32_t mappingInfoId,
                                    uint32_t worldLevel, uint32_t runs, uint32_t cost) {
    std::vector<data::ItemStack> drops;
    if (const data::MappingInfo* table = inventory::dropTable(mappingInfoId, worldLevel)) {
        for (uint32_t run = 0; run < runs; ++run) {
            std::vector<data::ItemStack> rolled = inventory::rollDrops(*table, gachaRoll);
            drops.insert(drops.end(), rolled.begin(), rolled.end());
        }
    }
    drops = inventory::merged(drops);
    inventory::chargeStamina(player, cost, now());
    inventory::grant(player, drops);
    session.send(cmd::PlayerSyncScNotify, inventory::sync(player, drops));
    session.send(cmd::StaminaInfoScNotify, inventory::staminaInfo(player));
    player.saveNow();
    return drops;
}

void onStartCocoonStage(net::Session& session, const proto::StartCocoonStageCsReq& req) {
    Player* player = playerOf(session, "StartCocoonStage");
    if (player == nullptr) return;

    proto::StartCocoonStageScRsp rsp;
    rsp.cocoon_id = req.cocoon_id;
    rsp.prop_entity_id = req.prop_entity_id;
    rsp.wave = req.wave;
    BattleRequest request = cocoonRequest(req.cocoon_id, req.wave, player->worldLevel());
    if (!affordable(*player, request)) {
        rsp.retcode = fail(proto::Retcode::RET_LACK_STAMINA);
    } else {
        rsp.retcode = 0;
        rsp.battle_info = startBattle(session, *player, request);
    }
    session.send(cmd::StartCocoonStageScRsp, rsp);
}

void onQuickStartCocoonStage(net::Session& session,
                             const proto::QuickStartCocoonStageCsReq& req) {
    Player* player = playerOf(session, "QuickStartCocoonStage");
    if (player == nullptr) return;

    uint32_t worldLevel = req.world_level != 0 ? req.world_level : player->worldLevel();
    proto::QuickStartCocoonStageScRsp rsp;
    rsp.cocoon_id = req.cocoon_id;
    rsp.wave = req.wave;
    BattleRequest request = cocoonRequest(req.cocoon_id, req.wave, worldLevel);
    if (!affordable(*player, request)) {
        rsp.retcode = fail(proto::Retcode::RET_LACK_STAMINA);
    } else {
        rsp.retcode = 0;
        auto& info = rsp.battle_info.emplace();
        info = startBattle(session, *player, request);
        info.world_level = worldLevel;
    }
    session.send(cmd::QuickStartCocoonStageScRsp, rsp);
}

void onQuickStartFarmElement(net::Session& session,
                             const proto::QuickStartFarmElementCsReq& req) {
    Player* player = playerOf(session, "QuickStartFarmElement");
    if (player == nullptr) return;

    const data::Tables& tables = data::Tables::get();
    uint32_t worldLevel = req.world_level != 0 ? req.world_level : player->worldLevel();
    BattleRequest request;
    request.worldLevel = worldLevel;
    uint32_t stageId = tables.farmElementStage(req.PAOFHFLFFHD, worldLevel);
    if (stageId != 0) request.stageIds.push_back(stageId);
    if (const data::FarmElementInfo* element = tables.farmElement(stageId)) {
        request.staminaCost = element->staminaCost;
        request.mappingInfoId = element->mappingInfoId;
    }

    proto::QuickStartFarmElementScRsp rsp;
    rsp.PAOFHFLFFHD = req.PAOFHFLFFHD;
    rsp.world_level = worldLevel;
    if (request.stageIds.empty()) {
        logging::warn("battle", "farm element {} has no stage", req.PAOFHFLFFHD);
        rsp.retcode = fail(proto::Retcode::RET_STAGE_NOT_FOUND);
    } else if (!affordable(*player, request)) {
        rsp.retcode = fail(proto::Retcode::RET_LACK_STAMINA);
    } else {
        rsp.retcode = 0;
        auto& info = rsp.battle_info.emplace();
        info = startBattle(session, *player, request);
        info.world_level = worldLevel;
    }
    session.send(cmd::QuickStartFarmElementScRsp, rsp);
}

void onSceneEnterStage(net::Session& session, const proto::SceneEnterStageCsReq& req) {
    Player* player = playerOf(session, "SceneEnterStage");
    if (player == nullptr) return;

    BattleRequest request;
    uint32_t stageId = data::Tables::get().stageForEvent(req.event_id, player->worldLevel());
    if (stageId != 0) request.stageIds.push_back(stageId);

    proto::SceneEnterStageScRsp rsp;
    rsp.retcode = 0;
    rsp.battle_info = startBattle(session, *player, request);
    session.send(cmd::SceneEnterStageScRsp, rsp);
}

void onGetCurBattleInfo(net::Session& session, const proto::GetCurBattleInfoCsReq&) {
    proto::GetCurBattleInfoScRsp rsp;
    rsp.retcode = 0;
    rsp.battle_info.emplace();
    session.send(cmd::GetCurBattleInfoScRsp, rsp);
}

void onQuitBattle(net::Session& session, const proto::QuitBattleCsReq&) {
    Player* player = playerOf(session, "QuitBattle");
    if (player == nullptr) return;

    BattleContext& context = player->battle();
    context.active = false;
    context.monsterEntityIds.clear();

    proto::QuitBattleScRsp rsp;
    rsp.retcode = 0;
    session.send(cmd::QuitBattleScRsp, rsp);
}

void onSceneReviveAfterRebattle(net::Session& session,
                                const proto::SceneReviveAfterRebattleCsReq&) {
    Player* player = playerOf(session, "SceneReviveAfterRebattle");
    if (player == nullptr) return;

    proto::SyncLineupNotify sync;
    sync.lineup = scene::activeLineup(*player);
    session.send(cmd::SyncLineupNotify, sync);

    proto::SceneReviveAfterRebattleScRsp rsp;
    rsp.retcode = 0;
    session.send(cmd::SceneReviveAfterRebattleScRsp, rsp);
}

void onReEnterLastElementStage(net::Session& session,
                               const proto::ReEnterLastElementStageCsReq& req) {
    Player* player = playerOf(session, "ReEnterLastElementStage");
    if (player == nullptr) return;

    BattleRequest request;
    if (req.stage_id != 0) request.stageIds.push_back(req.stage_id);
    if (const data::FarmElementInfo* element = data::Tables::get().farmElement(req.stage_id)) {
        request.staminaCost = element->staminaCost;
        request.mappingInfoId = element->mappingInfoId;
        request.worldLevel = element->worldLevel;
    }

    proto::ReEnterLastElementStageScRsp rsp;
    rsp.stage_id = req.stage_id;
    if (request.stageIds.empty()) {
        rsp.retcode = fail(proto::Retcode::RET_STAGE_NOT_FOUND);
    } else if (!affordable(*player, request)) {
        rsp.retcode = fail(proto::Retcode::RET_LACK_STAMINA);
    } else {
        rsp.retcode = 0;
        rsp.battle_info = startBattle(session, *player, request);
    }
    session.send(cmd::ReEnterLastElementStageScRsp, rsp);
}

void onCocoonSweep(net::Session& session, const proto::CocoonSweepCsReq& req) {
    Player* player = playerOf(session, "CocoonSweep");
    if (player == nullptr) return;

    uint32_t worldLevel = req.world_level != 0 ? req.world_level : player->worldLevel();
    const data::CocoonInfo* cocoon = data::Tables::get().cocoon(req.cocoon_id, worldLevel);
    inventory::refreshStamina(*player, now());

    proto::CocoonSweepScRsp rsp;
    rsp.cocoon_id = req.cocoon_id;
    if (cocoon == nullptr || cocoon->staminaCost == 0) {
        rsp.retcode = fail(proto::Retcode::RET_STAGE_NOT_FOUND);
    } else if (player->stamina() < cocoon->staminaCost) {
        rsp.retcode = fail(proto::Retcode::RET_LACK_STAMINA);
    } else {
        uint32_t runs = player->stamina() / cocoon->staminaCost;
        std::vector<data::ItemStack> drops = payOut(session, *player, cocoon->mappingInfoId, worldLevel,
                                                    runs, runs * cocoon->staminaCost);
        rsp.retcode = 0;
        rsp.NCEFJFOHGBI = runs;
        rsp.multiple_drop_data = inventory::itemList(drops);
    }
    session.send(cmd::CocoonSweepScRsp, rsp);
}

void onFarmElementSweep(net::Session& session, const proto::FarmElementSweepCsReq& req) {
    Player* player = playerOf(session, "FarmElementSweep");
    if (player == nullptr) return;

    const data::Tables& tables = data::Tables::get();
    uint32_t worldLevel = req.world_level != 0 ? req.world_level : player->worldLevel();
    const data::FarmElementInfo* element =
        tables.farmElement(tables.farmElementStage(req.PAOFHFLFFHD, worldLevel));
    inventory::refreshStamina(*player, now());

    proto::FarmElementSweepScRsp rsp;
    rsp.PAOFHFLFFHD = req.PAOFHFLFFHD;
    if (element == nullptr || element->staminaCost == 0) {
        rsp.retcode = fail(proto::Retcode::RET_STAGE_NOT_FOUND);
    } else if (player->stamina() < element->staminaCost) {
        rsp.retcode = fail(proto::Retcode::RET_LACK_STAMINA);
    } else {
        uint32_t runs = player->stamina() / element->staminaCost;
        uint32_t level = element->worldLevel != 0 ? element->worldLevel : worldLevel;
        std::vector<data::ItemStack> drops = payOut(session, *player, element->mappingInfoId, level,
                                                    runs, runs * element->staminaCost);
        rsp.retcode = 0;
        rsp.multiple_drop_data = inventory::itemList(drops);
    }
    session.send(cmd::FarmElementSweepScRsp, rsp);
}

void onPveBattleResult(net::Session& session, const proto::PVEBattleResultCsReq& req) {
    Player* player = playerOf(session, "PVEBattleResult");
    if (player == nullptr) return;

    BattleContext& context = player->battle();
    bool won = req.end_status == proto::BattleEndStatus::BATTLE_END_WIN && context.active &&
               context.battleId == req.battle_id;
    grid_fight::finishBattle(session, *player, req);
    if (won) notify::monstersRemoved(session, *player, defeated(*player, context.monsterEntityIds));
    std::vector<data::ItemStack> drops;
    if (won && (context.staminaCost != 0 || context.mappingInfoId != 0)) {
        drops = payOut(session, *player, context.mappingInfoId, context.worldLevel, context.runs,
                       context.staminaCost);
    }
    context.active = false;
    context.monsterEntityIds.clear();

    if (req.end_status == proto::BattleEndStatus::BATTLE_END_QUIT && inChallenge(*player)) {
        retreatToStart(session, *player);
    }
    challenge::battleFinished(session, *player, req);
    tierce::battleFinished(session, *player, req);
    peak::battleFinished(session, *player, req);
    horiz::battleFinished(session, *player, req);

    proto::PVEBattleResultScRsp rsp;
    rsp.retcode = 0;
    rsp.battle_id = req.battle_id;
    rsp.stage_id = req.stage_id;
    rsp.end_status = req.end_status;
    rsp.check_identical = true;
    if (!drops.empty()) rsp.drop_data = inventory::itemList(drops);
    session.send(cmd::PVEBattleResultScRsp, rsp);
}

void runTriggerTasks(net::Session& session, Player& player, const SceneEntity& unit,
                     const std::vector<data::TriggerTask>& tasks, const std::vector<uint32_t>& targets) {
    if (targets.empty()) return;
    SceneState& scene = player.sceneState();
    std::vector<SceneBuff> added;
    std::vector<SceneBuff> removed;
    for (const data::TriggerTask& task : tasks) {
        if (task.op == data::TriggerOp::HitProp) {
            breakMpBoxes(session, player, targets);
            continue;
        }
        for (uint32_t target : targets) {
            const SceneEntity* entity = scene.find(target);
            if (entity == nullptr || entity->kind != EntityKind::Monster) continue;
            if (task.op == data::TriggerOp::RemoveBuff) {
                SceneBuff gone;
                gone.entityId = target;
                gone.buffId = task.buffId;
                if (scene.removeBuff(target, task.buffId)) removed.push_back(gone);
                continue;
            }
            SceneBuff buff;
            buff.entityId = target;
            buff.buffId = task.buffId;
            buff.ownerAvatarId = unit.avatarId;
            buff.lifeTime = task.lifeTime > 0 ? task.lifeTime : -1.0f;
            buff.addedMs = util::nowMs();
            buff.summonEntityId = unit.attachEntityId;
            scene.addBuff(buff);
            added.push_back(buff);
        }
    }
    notify::buffsRemoved(session, removed);
    notify::buffsAdded(session, added);
}

void onRefreshTriggerByClient(net::Session& session, const proto::RefreshTriggerByClientCsReq& req) {
    proto::RefreshTriggerByClientScRsp rsp;
    rsp.trigger_entity_id = req.trigger_entity_id;
    rsp.trigger_name = req.trigger_name;

    Player* player = session.player();
    SceneEntity* unit = player == nullptr ? nullptr : player->sceneState().find(req.trigger_entity_id);
    if (unit == nullptr || unit->kind != EntityKind::Summon) {
        rsp.retcode = kRetcodeEntityNotExist;
        session.send(cmd::RefreshTriggerByClientScRsp, rsp);
        return;
    }

    proto::RefreshTriggerByClientScNotify notify;
    notify.trigger_entity_id = req.trigger_entity_id;
    notify.trigger_name = req.trigger_name;
    notify.trigger_target_id_list = req.trigger_target_id_list;
    session.send(cmd::RefreshTriggerByClientScNotify, notify);

    const data::SummonUnitInfo* info = data::Tables::get().summonUnit(unit->configId);
    const data::SummonTrigger* trigger = nullptr;
    if (info != nullptr) {
        auto it = info->triggers.find(req.trigger_name);
        if (it != info->triggers.end()) trigger = &it->second;
    }
    if (trigger != nullptr) {
        std::vector<uint32_t> inside;
        for (uint32_t id : req.trigger_target_id_list) {
            if (player->sceneState().find(id) != nullptr) inside.push_back(id);
        }
        std::vector<uint32_t>& caught = unit->caught[req.trigger_name];
        std::vector<uint32_t> entered;
        std::vector<uint32_t> left;
        for (uint32_t id : inside) {
            if (std::find(caught.begin(), caught.end(), id) == caught.end()) entered.push_back(id);
        }
        for (uint32_t id : caught) {
            if (std::find(inside.begin(), inside.end(), id) == inside.end()) left.push_back(id);
        }
        caught = inside;
        SceneEntity owner = *unit;
        logging::debug("battle", "summon {} trigger {}: {} in, {} out", owner.configId, req.trigger_name,
                       entered.size(), left.size());
        runTriggerTasks(session, *player, owner, trigger->enter, entered);
        runTriggerTasks(session, *player, owner, trigger->exit, left);
    }

    rsp.retcode = 0;
    rsp.refresh_trigger = true;
    session.send(cmd::RefreshTriggerByClientScRsp, rsp);
}
}

void registerBattleHandlers() {
    net::on<proto::SceneCastSkillCsReq>(cmd::SceneCastSkillCsReq, onSceneCastSkill);
    net::on<proto::SceneCastSkillCostMpCsReq>(cmd::SceneCastSkillCostMpCsReq,
                                              onSceneCastSkillCostMp);
    net::on<proto::StartCocoonStageCsReq>(cmd::StartCocoonStageCsReq, onStartCocoonStage);
    net::on<proto::QuickStartCocoonStageCsReq>(cmd::QuickStartCocoonStageCsReq,
                                               onQuickStartCocoonStage);
    net::on<proto::QuickStartFarmElementCsReq>(cmd::QuickStartFarmElementCsReq,
                                               onQuickStartFarmElement);
    net::on<proto::SceneEnterStageCsReq>(cmd::SceneEnterStageCsReq, onSceneEnterStage);
    net::on<proto::GetCurBattleInfoCsReq>(cmd::GetCurBattleInfoCsReq, onGetCurBattleInfo);
    net::on<proto::PVEBattleResultCsReq>(cmd::PVEBattleResultCsReq, onPveBattleResult);
    net::on<proto::QuitBattleCsReq>(cmd::QuitBattleCsReq, onQuitBattle);
    net::on<proto::SceneReviveAfterRebattleCsReq>(cmd::SceneReviveAfterRebattleCsReq,
                                                  onSceneReviveAfterRebattle);
    net::on<proto::ReEnterLastElementStageCsReq>(cmd::ReEnterLastElementStageCsReq,
                                                 onReEnterLastElementStage);
    net::on<proto::CocoonSweepCsReq>(cmd::CocoonSweepCsReq, onCocoonSweep);
    net::on<proto::FarmElementSweepCsReq>(cmd::FarmElementSweepCsReq, onFarmElementSweep);
    net::on<proto::RefreshTriggerByClientCsReq>(cmd::RefreshTriggerByClientCsReq, onRefreshTriggerByClient);
}
}

#include <algorithm>

#include "core/util.h"
#include "data/grid_fight.h"
#include "game/grid_fight.h"
#include "game/handlers.h"
#include "game/player.h"
#include "net/cmd_ids.h"
#include "net/handler.h"
#include "net/session.h"
#include "proto/gen/protos.h"

namespace game {
namespace {
proto::GridFightSystemInfo systemInfo() {
    const data::GridFight& tables = data::GridFight::get();
    proto::GridFightSystemInfo info;

    proto::GridFightStaticGameInfo& game = info.static_info.emplace();
    game.season = tables.season();
    game.sub_season = tables.subSeason();
    game.tutorial_completion = tables.tutorialCompletion();
    game.exp.emplace().exp = tables.constant("GridFight_ExtraSeasonExp_Limit");
    if (const data::GridFightDivision* division = tables.highestDivision()) {
        game.division_id = division->id;
    }
    game.season_talent.emplace().talent_id_list = tables.seasonTalents();

    proto::GridFightHandBookInfo& book = game.handbook.emplace();
    book.fill(1);
    book.monster_info->monster_id_list = tables.camps();
    for (const data::GridFightRole& role : tables.roles()) {
        if (role.seasonId == tables.season() && role.inBook) {
            book.role_info->role_id_list.push_back(role.id);
        }
    }
    book.augment_info->seen_augment_id_list = tables.augments();
    book.augment_info->unlocked_augment_id_list = tables.augments();
    book.portal_info->seen_portal_id_list = tables.portals();
    book.portal_info->unlocked_portal_id_list = tables.portals();
    book.equip_info->grid_fight_item_list = tables.equipment();

    proto::GridFightPermanentGameInfo& permanent = info.permanent_info.emplace();
    permanent.talent.emplace().talent_id_list = tables.talents();
    permanent.last_tutorial_finished_season_id = tables.season();
    uint32_t lastTutorialStage = 0;
    for (uint32_t id : tables.constantList("GridFight_TutorialStageList")) {
        lastTutorialStage = std::max(lastTutorialStage, id);
    }
    for (uint32_t season = 1; season <= tables.season(); ++season) {
        permanent.season_progress_map[season].tutorial_progress_id = lastTutorialStage;
    }
    return info;
}

grid_fight::Run* runOf(net::Session& session) {
    const Player* player = session.player();
    return player != nullptr ? grid_fight::find(player->uid()) : nullptr;
}

void onGetData(net::Session& session, const proto::GridFightGetDataCsReq&) {
    proto::GridFightGetDataScRsp rsp;
    rsp.retcode = 0;
    rsp.system_info.emplace() = systemInfo();
    if (const grid_fight::Run* run = runOf(session)) {
        rsp.current_info.emplace() = grid_fight::currentInfo(*run);
    }
    session.send(cmd::GridFightGetDataScRsp, rsp);
}

void onStartGamePlay(net::Session& session, const proto::GridFightStartGamePlayCsReq& req) {
    proto::GridFightStartGamePlayScRsp rsp;
    const Player* player = session.player();
    const grid_fight::Run* run =
        player != nullptr ? grid_fight::start(player->uid(), req.season, req.division_id,
                                              req.tutorial_progress_id, req.is_overlock)
                          : nullptr;
    if (run == nullptr) {
        rsp.retcode = fail(proto::Retcode::RET_FAIL);
    } else {
        rsp.current_info.emplace() = grid_fight::currentInfo(*run);
    }
    session.send(cmd::GridFightStartGamePlayScRsp, rsp);
}

void onResumeGamePlay(net::Session& session, const proto::GridFightResumeGamePlayCsReq& req) {
    proto::GridFightResumeGamePlayScRsp rsp;
    const grid_fight::Run* run = runOf(session);
    rsp.retcode = run != nullptr && run->uniqueId == req.unique_id ? 0 : fail(proto::Retcode::RET_FAIL);
    session.send(cmd::GridFightResumeGamePlayScRsp, rsp);
}

void onHandlePendingAction(net::Session& session, const proto::GridFightHandlePendingActionCsReq& req) {
    grid_fight::Run* run = runOf(session);
    proto::GridFightHandlePendingActionScRsp rsp;
    rsp.queue_position = req.queue_position;
    if (run == nullptr) {
        rsp.retcode = fail(proto::Retcode::RET_FAIL);
        session.send(cmd::GridFightHandlePendingActionScRsp, rsp);
        return;
    }

    std::vector<uint32_t> before;
    for (const grid_fight::Role& role : run->roles) before.push_back(role.uniqueId);

    grid_fight::PendingKind kind;
    uint32_t portalId = 0;
    bool known = true;
    if (req.portal_reroll_action.has()) {
        kind = grid_fight::PendingKind::PortalReroll;
    } else if (req.portal_select_action.has()) {
        kind = grid_fight::PendingKind::PortalSelect;
        portalId = req.portal_select_action->portal_id;
    } else if (req.round_begin_action.has()) {
        kind = grid_fight::PendingKind::RoundBegin;
    } else if (req.return_preparation_action.has()) {
        kind = grid_fight::PendingKind::ReturnPreparation;
    } else if (req.supply_reroll_action.has()) {
        kind = grid_fight::PendingKind::SupplyReroll;
    } else if (req.supply_select_action.has()) {
        kind = grid_fight::PendingKind::SupplySelect;
    } else {
        known = false;
        kind = grid_fight::PendingKind::RoundBegin;
    }

    bool handled = false;
    if (known && kind == grid_fight::PendingKind::SupplyReroll) {
        handled = grid_fight::rerollSupply(*run, req.queue_position);
    } else if (known && kind == grid_fight::PendingKind::SupplySelect) {
        const auto& indices = req.supply_select_action->select_supply_indexes;
        if (indices.size() == 1) {
            grid_fight::Acquisition acquisition =
                grid_fight::selectSupply(*run, req.queue_position, indices.front());
            if (acquisition.success) {
                handled = true;
                session.send(cmd::GridFightSyncUpdateResultScNotify,
                             grid_fight::syncSupply(*run, req.queue_position, acquisition));
            }
        }
    } else if (known) {
        handled = grid_fight::handlePending(*run, req.queue_position, kind, portalId);
    }

    if (handled) {
        if (kind == grid_fight::PendingKind::PortalSelect) {
            std::vector<grid_fight::Role> added;
            for (const grid_fight::Role& role : run->roles) {
                if (std::find(before.begin(), before.end(), role.uniqueId) == before.end()) {
                    added.push_back(role);
                }
            }
            session.send(cmd::GridFightSyncUpdateResultScNotify,
                         grid_fight::syncPortal(*run, req.queue_position, added));
        } else if (kind == grid_fight::PendingKind::PortalReroll ||
                   kind == grid_fight::PendingKind::SupplyReroll) {
            session.send(cmd::GridFightSyncUpdateResultScNotify,
                         grid_fight::syncPendingOnly(*run));
        } else {
            session.send(cmd::GridFightSyncUpdateResultScNotify,
                         grid_fight::syncPendingAdvance(*run, req.queue_position, true));
        }
    }

    rsp.retcode = handled ? 0 : fail(proto::Retcode::RET_FAIL);
    session.send(cmd::GridFightHandlePendingActionScRsp, rsp);
}

void onRefreshShop(net::Session& session, const proto::GridFightRefreshShopCsReq&) {
    proto::GridFightRefreshShopScRsp rsp;
    grid_fight::Run* run = runOf(session);
    bool ok = run != nullptr && grid_fight::refreshShop(*run, true);
    if (ok) {
        session.send(cmd::GridFightSyncUpdateResultScNotify, grid_fight::syncRefresh(*run));
    }
    rsp.retcode = ok ? 0 : fail(proto::Retcode::RET_FAIL);
    session.send(cmd::GridFightRefreshShopScRsp, rsp);
}

void onBuyGoods(net::Session& session, const proto::GridFightBuyGoodsCsReq& req) {
    proto::GridFightBuyGoodsScRsp rsp;
    grid_fight::Run* run = runOf(session);
    std::vector<uint32_t> indices = req.goods_index_list;
    if (run != nullptr && req.buy_all) {
        indices.clear();
        for (const grid_fight::ShopSlot& slot : run->shop) {
            if (!slot.soldOut) indices.push_back(slot.index);
        }
    }
    grid_fight::Acquisition acquisition =
        run != nullptr ? grid_fight::buyGoods(*run, indices) : grid_fight::Acquisition{};
    if (acquisition.success) {
        session.send(cmd::GridFightSyncUpdateResultScNotify,
                     grid_fight::syncBuy(*run, acquisition, indices));
    }
    rsp.retcode = acquisition.success ? 0 : fail(proto::Retcode::RET_FAIL);
    rsp.goods_index_list = indices;
    session.send(cmd::GridFightBuyGoodsScRsp, rsp);
}

void onBuyExp(net::Session& session, const proto::GridFightBuyExpCsReq&) {
    proto::GridFightBuyExpScRsp rsp;
    grid_fight::Run* run = runOf(session);
    uint32_t levelBefore = run != nullptr ? run->level : 0;
    bool ok = run != nullptr && grid_fight::buyExp(*run);
    if (ok) {
        session.send(cmd::GridFightSyncUpdateResultScNotify,
                     grid_fight::syncBuyExp(*run, run->level != levelBefore));
    }
    rsp.retcode = ok ? 0 : fail(proto::Retcode::RET_FAIL);
    session.send(cmd::GridFightBuyExpScRsp, rsp);
}

void onRecycleRole(net::Session& session, const proto::GridFightRecycleRoleCsReq& req) {
    proto::GridFightRecycleRoleScRsp rsp;
    grid_fight::Run* run = runOf(session);
    bool ok = run != nullptr && grid_fight::recycleRole(*run, req.unique_id);
    if (ok) {
        session.send(cmd::GridFightSyncUpdateResultScNotify,
                     grid_fight::syncRecycle(*run, req.unique_id));
    }
    rsp.retcode = ok ? 0 : fail(proto::Retcode::RET_FAIL);
    session.send(cmd::GridFightRecycleRoleScRsp, rsp);
}

void onUpdatePos(net::Session& session, const proto::GridFightUpdatePosCsReq& req) {
    proto::GridFightUpdatePosScRsp rsp;
    grid_fight::Run* run = runOf(session);
    std::vector<std::pair<uint32_t, uint32_t>> updates;
    for (const proto::GridFightPosInfo& info : req.pos_info_list) {
        updates.emplace_back(info.unique_id, info.pos);
    }
    bool ok = run != nullptr && grid_fight::updatePositions(*run, updates);
    if (ok) {
        std::vector<uint32_t> ids;
        for (const auto& [uniqueId, position] : updates) ids.push_back(uniqueId);
        session.send(cmd::GridFightSyncUpdateResultScNotify,
                     grid_fight::syncPositions(*run, ids));
    }
    rsp.retcode = ok ? 0 : fail(proto::Retcode::RET_FAIL);
    rsp.pos_info_list = req.pos_info_list;
    session.send(cmd::GridFightUpdatePosScRsp, rsp);
}

void onEquipDress(net::Session& session, const proto::GridFightEquipDressCsReq& req) {
    proto::GridFightEquipDressScRsp rsp;
    grid_fight::Run* run = runOf(session);
    grid_fight::EquipResult result;
    if (run != nullptr) {
        if (req.equipment_unique_id == 0) {
            result = grid_fight::undressEquipment(*run, req.role_unique_id);
        } else {
            result = grid_fight::dressEquipment(*run, req.role_unique_id,
                                                req.equipment_unique_id);
        }
    }
    if (result.success) {
        session.send(cmd::GridFightSyncUpdateResultScNotify,
                     grid_fight::syncDress(*run, result));
    }
    rsp.retcode = result.success ? 0 : fail(proto::Retcode::RET_FAIL);
    session.send(cmd::GridFightEquipDressScRsp, rsp);
}

void onEquipCraft(net::Session& session, const proto::GridFightEquipCraftCsReq& req) {
    proto::GridFightEquipCraftScRsp rsp;
    grid_fight::Run* run = runOf(session);
    grid_fight::CraftResult result;
    if (run != nullptr) {
        result = grid_fight::craftEquipment(*run, req.target_equipment_id,
                                            req.material_unique_id_list);
    }
    if (result.success) {
        session.send(cmd::GridFightSyncUpdateResultScNotify,
                     grid_fight::syncCraft(*run, result));
    }
    rsp.retcode = result.success ? 0 : fail(proto::Retcode::RET_FAIL);
    session.send(cmd::GridFightEquipCraftScRsp, rsp);
}

void onUseForge(net::Session& session, const proto::GridFightUseForgeCsReq& req) {
    proto::GridFightUseForgeScRsp rsp;
    grid_fight::Run* run = runOf(session);
    grid_fight::ForgeResult result;
    if (run != nullptr) {
        result = grid_fight::useForge(*run, req.unique_id, req.forge_target_index);
    }
    if (result.success) {
        session.send(cmd::GridFightSyncUpdateResultScNotify,
                     grid_fight::syncForge(*run, result));
    }
    rsp.retcode = result.success ? 0 : fail(proto::Retcode::RET_FAIL);
    session.send(cmd::GridFightUseForgeScRsp, rsp);
}

void onLockShop(net::Session& session, const proto::GridFightLockShopCsReq& req) {
    proto::GridFightLockShopScRsp rsp;
    grid_fight::Run* run = runOf(session);
    bool ok = run != nullptr && grid_fight::setShopLocked(*run, req.is_lock);
    rsp.retcode = ok ? 0 : fail(proto::Retcode::RET_FAIL);
    session.send(cmd::GridFightLockShopScRsp, rsp);
}

void onEnterBattleStage(net::Session& session, const proto::GridFightEnterBattleStageCsReq&) {
    proto::GridFightEnterBattleStageScRsp rsp;
    grid_fight::Run* run = runOf(session);
    Player* player = session.player();
    if (run == nullptr || player == nullptr || !grid_fight::enterBattle(*run)) {
        rsp.retcode = fail(proto::Retcode::RET_FAIL);
        session.send(cmd::GridFightEnterBattleStageScRsp, rsp);
        return;
    }
    proto::SceneBattleInfo battle = grid_fight::buildBattle(*player, *run);
    if (battle.battle_avatar_list.empty() || battle.monster_wave_list.empty() ||
        run->battleId == 0) {
        run->phase = grid_fight::Phase::Preparing;
        rsp.retcode = fail(proto::Retcode::RET_FAIL);
    } else {
        rsp.retcode = 0;
        rsp.battle_info.emplace() = std::move(battle);
        session.send(cmd::GridFightSyncUpdateResultScNotify, grid_fight::syncRoute(*run));
    }
    session.send(cmd::GridFightEnterBattleStageScRsp, rsp);
}

void onBackToPrepare(net::Session& session, const proto::GridFightBackToPrepareCsReq&) {
    grid_fight::Run* run = runOf(session);
    if (run == nullptr || run->phase != grid_fight::Phase::AwaitingBackToPrepare) return;
    run->phase = grid_fight::Phase::Preparing;
    session.send(cmd::GridFightSyncUpdateResultScNotify,
                 grid_fight::syncPendingAdvance(*run, 0, true));
}

void onQuitSettle(net::Session& session, const proto::GridFightQuitSettleCsReq&) {
    proto::GridFightQuitSettleScRsp rsp;
    grid_fight::Run* run = runOf(session);
    if (run == nullptr) {
        rsp.retcode = fail(proto::Retcode::RET_FAIL);
        session.send(cmd::GridFightQuitSettleScRsp, rsp);
        return;
    }
    proto::GridFightSyncKeepWinCntNotify keep;
    keep.keep_win_count = run->keepWinCount;
    session.send(cmd::GridFightSyncKeepWinCntNotify, keep);
    session.send(cmd::GridFightSettleNotify,
                 grid_fight::settleNotify(*run, proto::GridFightSettleReason::GridFightSettleReason_Quit));
    const Player* player = session.player();
    if (player != nullptr) grid_fight::clear(player->uid());
    rsp.retcode = 0;
    session.send(cmd::GridFightQuitSettleScRsp, rsp);
}

void onQuitLeaveGamePlay(net::Session& session, const proto::GridFightQuitLeaveGamePlayCsReq&) {
    proto::GridFightQuitLeaveGamePlayScRsp rsp;
    const Player* player = session.player();
    if (player != nullptr) grid_fight::clear(player->uid());
    rsp.retcode = 0;
    session.send(cmd::GridFightQuitLeaveGamePlayScRsp, rsp);
}

void onGetOrb(net::Session& session, const proto::GridFightGetOrbCsReq&) {
    proto::GridFightGetOrbScRsp rsp;
    grid_fight::Run* run = runOf(session);
    bool ok = run != nullptr && (run->phase == grid_fight::Phase::AwaitingInitialOrb ||
                                 run->phase == grid_fight::Phase::AwaitingInitialReturn);
    if (ok && run->phase == grid_fight::Phase::AwaitingInitialOrb) {
        run->phase = grid_fight::Phase::AwaitingInitialReturn;
    }
    rsp.retcode = ok ? 0 : fail(proto::Retcode::RET_FAIL);
    session.send(cmd::GridFightGetOrbScRsp, rsp);
}

void onGetFormation(net::Session& session, const proto::GridFightGetFormationCsReq&) {
    proto::GetGameFormationScRsp rsp;
    rsp.retcode = 0;
    session.send(cmd::GetGameFormationScRsp, rsp);
}

void onGetArchive(net::Session& session, const proto::GridFightGetArchiveCsReq&) {
    proto::GridFightGetArchiveScRsp rsp;
    rsp.retcode = 0;
    session.send(cmd::GridFightGetArchiveScRsp, rsp);
}

void onFinishTutorial(net::Session& session, const proto::GridFightFinishTutorialCsReq&) {
    proto::GridFightFinishTutorialScRsp rsp;
    rsp.retcode = 0;
    session.send(cmd::GridFightFinishTutorialScRsp, rsp);
}

void onCycleScoreGetData(net::Session& session, const proto::CycleScoreRewardGetDataCsReq&) {
    constexpr int64_t kWeek = 7 * 24 * 3600;
    constexpr int64_t kFirstReset = 4 * 24 * 3600 + 4 * 3600;
    int64_t now = static_cast<int64_t>(util::nowSec());
    proto::CycleScoreRewardGetDataScRsp rsp;
    rsp.retcode = 0;
    proto::CycleScoreData& cycle = rsp.cycle_score.emplace();
    cycle.start_time = now - (now - kFirstReset) % kWeek;
    cycle.end_time = now + kWeek;
    session.send(cmd::CycleScoreRewardGetDataScRsp, rsp);
}
}

void registerGridFightHandlers() {
    net::on<proto::CycleScoreRewardGetDataCsReq>(cmd::CycleScoreRewardGetDataCsReq,
                                                 onCycleScoreGetData);

    if (!data::GridFight::get().loaded()) {
        net::onSilent(cmd::GridFightGetDataCsReq);
        return;
    }
    net::on<proto::GridFightGetDataCsReq>(cmd::GridFightGetDataCsReq, onGetData);
    net::on<proto::GridFightStartGamePlayCsReq>(cmd::GridFightStartGamePlayCsReq, onStartGamePlay);
    net::on<proto::GridFightResumeGamePlayCsReq>(cmd::GridFightResumeGamePlayCsReq,
                                                 onResumeGamePlay);
    net::on<proto::GridFightHandlePendingActionCsReq>(cmd::GridFightHandlePendingActionCsReq,
                                                      onHandlePendingAction);
    net::on<proto::GridFightRefreshShopCsReq>(cmd::GridFightRefreshShopCsReq, onRefreshShop);
    net::on<proto::GridFightBuyGoodsCsReq>(cmd::GridFightBuyGoodsCsReq, onBuyGoods);
    net::on<proto::GridFightBuyExpCsReq>(cmd::GridFightBuyExpCsReq, onBuyExp);
    net::on<proto::GridFightRecycleRoleCsReq>(cmd::GridFightRecycleRoleCsReq, onRecycleRole);
    net::on<proto::GridFightUpdatePosCsReq>(cmd::GridFightUpdatePosCsReq, onUpdatePos);
    net::on<proto::GridFightEquipDressCsReq>(cmd::GridFightEquipDressCsReq, onEquipDress);
    net::on<proto::GridFightEquipCraftCsReq>(cmd::GridFightEquipCraftCsReq, onEquipCraft);
    net::on<proto::GridFightUseForgeCsReq>(cmd::GridFightUseForgeCsReq, onUseForge);
    net::on<proto::GridFightLockShopCsReq>(cmd::GridFightLockShopCsReq, onLockShop);
    net::on<proto::GridFightEnterBattleStageCsReq>(cmd::GridFightEnterBattleStageCsReq,
                                                   onEnterBattleStage);
    net::on<proto::GridFightBackToPrepareCsReq>(cmd::GridFightBackToPrepareCsReq, onBackToPrepare);
    net::on<proto::GridFightQuitSettleCsReq>(cmd::GridFightQuitSettleCsReq, onQuitSettle);
    net::on<proto::GridFightQuitLeaveGamePlayCsReq>(cmd::GridFightQuitLeaveGamePlayCsReq,
                                                    onQuitLeaveGamePlay);
    net::on<proto::GridFightGetOrbCsReq>(cmd::GridFightGetOrbCsReq, onGetOrb);
    net::on<proto::GridFightGetFormationCsReq>(cmd::GridFightGetFormationCsReq, onGetFormation);
    net::on<proto::GridFightGetArchiveCsReq>(cmd::GridFightGetArchiveCsReq, onGetArchive);
    net::on<proto::GridFightFinishTutorialCsReq>(cmd::GridFightFinishTutorialCsReq,
                                                 onFinishTutorial);
}
}

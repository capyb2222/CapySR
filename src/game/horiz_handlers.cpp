#include <vector>

#include "data/challenge_horiz.h"
#include "game/handlers.h"
#include "game/horiz.h"
#include "game/inventory.h"
#include "game/player.h"
#include "net/cmd_ids.h"
#include "net/handler.h"
#include "net/session.h"
#include "proto/gen/protos.h"

namespace game {
namespace {
uint32_t readAvatar(const proto::AvatarIdentifier& avatar, std::vector<uint32_t>& ids) {
    if (avatar.assist_uid != 0 ||
        avatar.avatar_type == proto::AvatarType::AvatarType_AvatarAssistType) {
        return fail(proto::Retcode::RET_ASSIST_NOT_EXIST);
    }
    if (avatar.id != 0) ids.push_back(avatar.id);
    return 0;
}

uint32_t readRoster(const std::vector<proto::ChallengeHorizRosterAvatar>& roster,
                    std::vector<uint32_t>& ids) {
    for (const proto::ChallengeHorizRosterAvatar& entry : roster) {
        if (!entry.avatar) continue;
        if (uint32_t error = readAvatar(*entry.avatar, ids)) return error;
    }
    return 0;
}

uint32_t readTeam(const pb::Opt<proto::ChallengeHorizNodePlan>& plan, std::vector<uint32_t>& ids) {
    if (!plan) return 0;
    for (const proto::AvatarIdentifier& avatar : plan->avatar_list) {
        if (uint32_t error = readAvatar(avatar, ids)) return error;
    }
    return 0;
}

void onGetChallengeHorizController(net::Session& session,
                                   const proto::GetChallengeHorizControllerCsReq&) {
    Player* player = playerOf(session, "GetChallengeHorizController");
    if (player == nullptr) return;

    horiz::dropStaleRun(*player);
    proto::GetChallengeHorizControllerScRsp rsp;
    rsp.retcode = 0;
    if (player->horizArena().active) rsp.controller = horiz::controller(*player);
    session.send(cmd::GetChallengeHorizControllerScRsp, rsp);
}

void onGetChallengeHorizData(net::Session& session, const proto::GetChallengeHorizDataCsReq&) {
    Player* player = playerOf(session, "GetChallengeHorizData");
    if (player == nullptr) return;

    horiz::dropStaleRun(*player);
    session.send(cmd::GetChallengeHorizDataScRsp, horiz::overview(*player));
}

void onGetChallengeHorizGroupData(net::Session& session,
                                  const proto::GetChallengeHorizGroupDataCsReq& req) {
    Player* player = playerOf(session, "GetChallengeHorizGroupData");
    if (player == nullptr) return;

    proto::GetChallengeHorizGroupDataScRsp rsp;
    rsp.uid = req.uid;
    if (req.uid != 0 && req.uid != player->uid()) {
        rsp.retcode = fail(proto::Retcode::RET_FRIEND_PLAYER_NOT_FOUND);
    } else if (data::ChallengeHoriz::get().group(req.group_id) == nullptr) {
        rsp.retcode = fail(proto::Retcode::RET_CHALLENGE_NOT_EXIST);
    } else {
        rsp.retcode = 0;
        rsp.group_data = horiz::groupData(*player, req.group_id);
    }
    session.send(cmd::GetChallengeHorizGroupDataScRsp, rsp);
}

void onStartChallengeHoriz(net::Session& session, const proto::StartChallengeHorizCsReq& req) {
    Player* player = playerOf(session, "StartChallengeHoriz");
    if (player == nullptr) return;

    proto::StartChallengeHorizScRsp rsp;
    std::vector<uint32_t> roster;
    rsp.retcode = readRoster(req.roster_list, roster);
    if (rsp.retcode == 0) rsp.retcode = horiz::start(*player, req.group_id, req.map_id, roster);
    if (rsp.retcode == 0) rsp.run = horiz::run(*player);
    session.send(cmd::StartChallengeHorizScRsp, rsp);
}

void onReplaceChallengeHorizRoster(net::Session& session,
                                   const proto::ReplaceChallengeHorizRosterCsReq& req) {
    Player* player = playerOf(session, "ReplaceChallengeHorizRoster");
    if (player == nullptr) return;

    proto::ReplaceChallengeHorizRosterScRsp rsp;
    std::vector<uint32_t> roster;
    rsp.retcode = readRoster(req.roster_list, roster);
    if (rsp.retcode == 0) rsp.retcode = horiz::replaceRoster(*player, roster);
    if (rsp.retcode == 0) rsp.run = horiz::run(*player);
    session.send(cmd::ReplaceChallengeHorizRosterScRsp, rsp);
}

void onSetChallengeHorizNodeLineup(net::Session& session,
                                   const proto::SetChallengeHorizNodeLineupCsReq& req) {
    Player* player = playerOf(session, "SetChallengeHorizNodeLineup");
    if (player == nullptr) return;

    proto::SetChallengeHorizNodeLineupScRsp rsp;
    std::vector<uint32_t> team;
    rsp.retcode = readTeam(req.plan, team);
    if (rsp.retcode == 0) {
        rsp.retcode = horiz::setPlan(*player, req.plan ? req.plan->node_id : 0, team);
    }
    session.send(cmd::SetChallengeHorizNodeLineupScRsp, rsp);
}

void onCheckChallengeHorizNodeStart(net::Session& session,
                                    const proto::CheckChallengeHorizNodeStartCsReq& req) {
    Player* player = playerOf(session, "CheckChallengeHorizNodeStart");
    if (player == nullptr) return;

    proto::CheckChallengeHorizNodeStartScRsp rsp;
    std::vector<uint32_t> team;
    rsp.retcode = readTeam(req.plan, team);
    if (rsp.retcode == 0) {
        rsp.retcode = horiz::checkNode(*player, req.node_id, team, rsp.conflict_node_id_list);
    }
    session.send(cmd::CheckChallengeHorizNodeStartScRsp, rsp);
}

void onStartChallengeHorizNode(net::Session& session,
                               const proto::StartChallengeHorizNodeCsReq& req) {
    Player* player = playerOf(session, "StartChallengeHorizNode");
    if (player == nullptr) return;

    proto::StartChallengeHorizNodeScRsp rsp;
    std::vector<uint32_t> team;
    rsp.retcode = readTeam(req.plan, team);
    if (rsp.retcode == 0) rsp.retcode = horiz::startNode(session, *player, req.node_id, team);
    if (rsp.retcode == 0) rsp.controller = horiz::controller(*player);
    session.send(cmd::StartChallengeHorizNodeScRsp, rsp);
}

void onRestartChallengeHorizNode(net::Session& session,
                                 const proto::RestartChallengeHorizNodeCsReq&) {
    Player* player = playerOf(session, "RestartChallengeHorizNode");
    if (player == nullptr) return;

    proto::RestartChallengeHorizNodeScRsp rsp;
    rsp.retcode = horiz::restartNode(session, *player);
    if (rsp.retcode == 0) rsp.run = horiz::run(*player);
    session.send(cmd::RestartChallengeHorizNodeScRsp, rsp);
}

void onLeaveChallengeHorizNode(net::Session& session, const proto::LeaveChallengeHorizNodeCsReq&) {
    Player* player = playerOf(session, "LeaveChallengeHorizNode");
    if (player == nullptr) return;

    horiz::leave(session, *player);
    proto::LeaveChallengeHorizNodeScRsp rsp;
    rsp.retcode = 0;
    session.send(cmd::LeaveChallengeHorizNodeScRsp, rsp);
}

void onRollbackChallengeHorizNode(net::Session& session,
                                  const proto::RollbackChallengeHorizNodeCsReq& req) {
    Player* player = playerOf(session, "RollbackChallengeHorizNode");
    if (player == nullptr) return;

    proto::RollbackChallengeHorizNodeScRsp rsp;
    rsp.retcode = horiz::rollback(session, *player, req.node_id_list);
    session.send(cmd::RollbackChallengeHorizNodeScRsp, rsp);
}

void onConfirmChallengeHorizNodeSettle(net::Session& session,
                                       const proto::ConfirmChallengeHorizNodeSettleCsReq& req) {
    Player* player = playerOf(session, "ConfirmChallengeHorizNodeSettle");
    if (player == nullptr) return;

    horiz::confirmSettle(session, *player, req.is_override);
    proto::ConfirmChallengeHorizNodeSettleScRsp rsp;
    rsp.retcode = 0;
    session.send(cmd::ConfirmChallengeHorizNodeSettleScRsp, rsp);
}

void onFinishChallengeHoriz(net::Session& session, const proto::FinishChallengeHorizCsReq&) {
    Player* player = playerOf(session, "FinishChallengeHoriz");
    if (player == nullptr) return;

    proto::FinishChallengeHorizScRsp rsp;
    rsp.retcode = horiz::finish(session, *player);
    session.send(cmd::FinishChallengeHorizScRsp, rsp);
}

void onChooseChallengeHorizEnhance(net::Session& session,
                                   const proto::ChooseChallengeHorizEnhanceCsReq& req) {
    Player* player = playerOf(session, "ChooseChallengeHorizEnhance");
    if (player == nullptr) return;

    proto::ChooseChallengeHorizEnhanceScRsp rsp;
    rsp.retcode = horiz::chooseEnhance(*player, req.avatar ? req.avatar->id : 0);
    if (rsp.retcode == 0) rsp.run = horiz::run(*player);
    session.send(cmd::ChooseChallengeHorizEnhanceScRsp, rsp);
}

void onRefreshChallengeHorizEnhance(net::Session& session,
                                    const proto::RefreshChallengeHorizEnhanceCsReq&) {
    Player* player = playerOf(session, "RefreshChallengeHorizEnhance");
    if (player == nullptr) return;

    proto::RefreshChallengeHorizEnhanceScRsp rsp;
    rsp.retcode = horiz::refreshEnhance(*player);
    rsp.refresh_times = player->horiz().run.refreshesUsed;
    if (rsp.retcode == 0) rsp.pending_enhance = horiz::pendingEnhance(*player);
    session.send(cmd::RefreshChallengeHorizEnhanceScRsp, rsp);
}

void onTakeChallengeHorizStarReward(net::Session& session,
                                    const proto::TakeChallengeHorizStarRewardCsReq& req) {
    Player* player = playerOf(session, "TakeChallengeHorizStarReward");
    if (player == nullptr) return;

    proto::TakeChallengeHorizStarRewardScRsp rsp;
    std::vector<data::ItemStack> granted;
    rsp.retcode = horiz::takeRewards(*player, req.group_id, req.reward_line_group_id,
                                     rsp.reward_list, granted);
    if (rsp.retcode == 0) {
        if (!granted.empty()) {
            session.send(cmd::PlayerSyncScNotify, inventory::sync(*player, granted));
        }
        horiz::pushGroup(session, *player, req.group_id);
    }
    session.send(cmd::TakeChallengeHorizStarRewardScRsp, rsp);
}

void onGetChallengeHorizAssistRecord(net::Session& session,
                                     const proto::GetChallengeHorizAssistRecordCsReq&) {
    proto::GetChallengeHorizAssistRecordScRsp rsp;
    rsp.retcode = 0;
    rsp.left_times = data::ChallengeHoriz::get().rules().assistTimes;
    session.send(cmd::GetChallengeHorizAssistRecordScRsp, rsp);
}

void onGetChallengeHorizAssistUsage(net::Session& session,
                                    const proto::GetChallengeHorizAssistUsageCsReq&) {
    proto::GetChallengeHorizAssistUsageScRsp rsp;
    rsp.retcode = 0;
    session.send(cmd::GetChallengeHorizAssistUsageScRsp, rsp);
}

void onReportChallengeHorizAssist(net::Session& session,
                                  const proto::ReportChallengeHorizAssistCsReq&) {
    proto::ReportChallengeHorizAssistScRsp rsp;
    rsp.retcode = 0;
    session.send(cmd::ReportChallengeHorizAssistScRsp, rsp);
}
}

void registerHorizHandlers() {
    net::on<proto::GetChallengeHorizControllerCsReq>(cmd::GetChallengeHorizControllerCsReq,
                                                     onGetChallengeHorizController);
    net::on<proto::GetChallengeHorizDataCsReq>(cmd::GetChallengeHorizDataCsReq,
                                               onGetChallengeHorizData);
    net::on<proto::GetChallengeHorizGroupDataCsReq>(cmd::GetChallengeHorizGroupDataCsReq,
                                                    onGetChallengeHorizGroupData);
    net::on<proto::StartChallengeHorizCsReq>(cmd::StartChallengeHorizCsReq, onStartChallengeHoriz);
    net::on<proto::ReplaceChallengeHorizRosterCsReq>(cmd::ReplaceChallengeHorizRosterCsReq,
                                                     onReplaceChallengeHorizRoster);
    net::on<proto::SetChallengeHorizNodeLineupCsReq>(cmd::SetChallengeHorizNodeLineupCsReq,
                                                     onSetChallengeHorizNodeLineup);
    net::on<proto::CheckChallengeHorizNodeStartCsReq>(cmd::CheckChallengeHorizNodeStartCsReq,
                                                      onCheckChallengeHorizNodeStart);
    net::on<proto::StartChallengeHorizNodeCsReq>(cmd::StartChallengeHorizNodeCsReq,
                                                 onStartChallengeHorizNode);
    net::on<proto::RestartChallengeHorizNodeCsReq>(cmd::RestartChallengeHorizNodeCsReq,
                                                   onRestartChallengeHorizNode);
    net::on<proto::LeaveChallengeHorizNodeCsReq>(cmd::LeaveChallengeHorizNodeCsReq,
                                                 onLeaveChallengeHorizNode);
    net::on<proto::RollbackChallengeHorizNodeCsReq>(cmd::RollbackChallengeHorizNodeCsReq,
                                                    onRollbackChallengeHorizNode);
    net::on<proto::ConfirmChallengeHorizNodeSettleCsReq>(cmd::ConfirmChallengeHorizNodeSettleCsReq,
                                                         onConfirmChallengeHorizNodeSettle);
    net::on<proto::FinishChallengeHorizCsReq>(cmd::FinishChallengeHorizCsReq,
                                              onFinishChallengeHoriz);
    net::on<proto::ChooseChallengeHorizEnhanceCsReq>(cmd::ChooseChallengeHorizEnhanceCsReq,
                                                     onChooseChallengeHorizEnhance);
    net::on<proto::RefreshChallengeHorizEnhanceCsReq>(cmd::RefreshChallengeHorizEnhanceCsReq,
                                                      onRefreshChallengeHorizEnhance);
    net::on<proto::TakeChallengeHorizStarRewardCsReq>(cmd::TakeChallengeHorizStarRewardCsReq,
                                                      onTakeChallengeHorizStarReward);
    net::on<proto::GetChallengeHorizAssistRecordCsReq>(cmd::GetChallengeHorizAssistRecordCsReq,
                                                       onGetChallengeHorizAssistRecord);
    net::on<proto::GetChallengeHorizAssistUsageCsReq>(cmd::GetChallengeHorizAssistUsageCsReq,
                                                      onGetChallengeHorizAssistUsage);
    net::on<proto::ReportChallengeHorizAssistCsReq>(cmd::ReportChallengeHorizAssistCsReq,
                                                    onReportChallengeHorizAssist);
}
}

#include "core/config.h"
#include "core/logger.h"
#include "data/excel.h"
#include "game/handlers.h"
#include "net/cmd_ids.h"
#include "net/handler.h"
#include "net/session.h"
#include "proto/gen/protos.h"

namespace game {
namespace {
std::vector<uint32_t> finishedMainMissions() {
    const core::GameplayConfig& gameplay = core::Config::get().gameplay;
    const std::vector<uint32_t>& all = data::Tables::get().mainMissions();
    if (gameplay.skipMissions.empty()) return all;
    std::vector<uint32_t> out;
    out.reserve(all.size());
    for (uint32_t id : all) {
        if (!gameplay.missionSkipped(id)) out.push_back(id);
    }
    return out;
}

void onGetMissionStatus(net::Session& session, const proto::GetMissionStatusCsReq& req) {
    proto::GetMissionStatusScRsp rsp;
    rsp.retcode = 0;
    for (uint32_t id : req.sub_mission_id_list) {
        proto::Mission mission;
        mission.id = id;
        mission.status = proto::MissionStatus::MissionStatus_MissionFinish;
        mission.progress = 1;
        rsp.sub_mission_status_list.push_back(mission);
    }
    rsp.finished_main_mission_id_list = finishedMainMissions();
    rsp.curversion_finished_main_mission_id_list = rsp.finished_main_mission_id_list;
    session.send(cmd::GetMissionStatusScRsp, rsp);
}

void onGetMissionData(net::Session& session, const proto::GetMissionDataCsReq&) {
    proto::GetMissionDataScRsp rsp;
    rsp.retcode = 0;
    rsp.finished_main_mission_id_list = finishedMainMissions();
    session.send(cmd::GetMissionDataScRsp, rsp);
}

void onGetTutorial(net::Session& session, const proto::GetTutorialCsReq&) {
    proto::GetTutorialScRsp rsp;
    rsp.retcode = 0;
    for (uint32_t id : data::Tables::get().tutorials()) {
        proto::Tutorial tutorial;
        tutorial.id = id;
        tutorial.status = proto::TutorialStatus::TutorialStatus_TutorialFinish;
        rsp.tutorial_list.push_back(tutorial);
    }
    session.send(cmd::GetTutorialScRsp, rsp);
}

void onGetTutorialGuide(net::Session& session, const proto::GetTutorialGuideCsReq&) {
    proto::GetTutorialGuideScRsp rsp;
    rsp.retcode = 0;
    for (uint32_t id : data::Tables::get().tutorialGuides()) {
        proto::TutorialGuide guide;
        guide.id = id;
        guide.status = proto::TutorialStatus::TutorialStatus_TutorialFinish;
        rsp.tutorial_guide_list.push_back(guide);
    }
    session.send(cmd::GetTutorialGuideScRsp, rsp);
}

void onGetQuestData(net::Session& session, const proto::GetQuestDataCsReq&) {
    proto::GetQuestDataScRsp rsp;
    rsp.retcode = 0;
    for (uint32_t id : data::Tables::get().quests()) {
        proto::Quest quest;
        quest.id = id;
        quest.progress = 200;
        bool finished = id >= 2200503 && id <= 2200506;
        quest.status = finished ? proto::QuestStatus::QuestStatus_QuestFinish
                                : proto::QuestStatus::QuestStatus_QuestClose;
        rsp.quest_list.push_back(quest);
    }
    session.send(cmd::GetQuestDataScRsp, rsp);
}

void onGetMainMissionCustomValue(net::Session& session,
                                 const proto::GetMainMissionCustomValueCsReq& req) {
    proto::GetMainMissionCustomValueScRsp rsp;
    rsp.retcode = 0;
    for (uint32_t id : req.main_mission_id_list) {
        proto::MainMission mission;
        mission.id = id;
        mission.status = proto::MissionStatus::MissionStatus_MissionFinish;
        rsp.main_mission_list.push_back(std::move(mission));
    }
    session.send(cmd::GetMainMissionCustomValueScRsp, rsp);
}

void onUpdateTrackMainMission(net::Session& session,
                              const proto::UpdateTrackMainMissionCsReq& req) {
    proto::UpdateTrackMainMissionScRsp rsp;
    rsp.retcode = 0;
    rsp.track_mission_id = req.track_mission_id;
    session.send(cmd::UpdateTrackMainMissionScRsp, rsp);
}

void onFinishTalkMission(net::Session& session, const proto::FinishTalkMissionCsReq& req) {
    proto::FinishTalkMissionScRsp rsp;
    rsp.retcode = 0;
    rsp.sub_mission_id = req.sub_mission_id;
    rsp.talk_str = req.talk_str;
    rsp.custom_value_list = req.custom_value_list;
    session.send(cmd::FinishTalkMissionScRsp, rsp);
}

void onUnlockTutorial(net::Session& session, const proto::UnlockTutorialCsReq& req) {
    uint32_t id = req.HPIMDINCCNN;
    logging::debug("game", "tutorial {} unlocked", id);

    proto::UnlockTutorialScRsp rsp;
    rsp.retcode = 0;
    auto& tutorial = rsp.tutorial.emplace();
    tutorial.id = id;
    tutorial.status = proto::TutorialStatus::TutorialStatus_TutorialFinish;
    session.send(cmd::UnlockTutorialScRsp, rsp);
}

void onUnlockTutorialGuide(net::Session& session, const proto::UnlockTutorialGuideCsReq& req) {
    logging::debug("game", "tutorial guide {} unlocked", req.group_id);

    proto::UnlockTutorialGuideScRsp rsp;
    rsp.retcode = 0;
    auto& guide = rsp.tutorial_guide.emplace();
    guide.id = req.group_id;
    guide.type = req.type;
    guide.status = proto::TutorialStatus::TutorialStatus_TutorialFinish;
    session.send(cmd::UnlockTutorialGuideScRsp, rsp);
}

void onFinishTutorialGuide(net::Session& session, const proto::FinishTutorialGuideCsReq& req) {
    proto::FinishTutorialGuideScRsp rsp;
    rsp.retcode = 0;
    auto& guide = rsp.tutorial_guide.emplace();
    guide.id = req.group_id;
    guide.type = req.type;
    guide.status = proto::TutorialStatus::TutorialStatus_TutorialFinish;
    rsp.reward.emplace();
    session.send(cmd::FinishTutorialGuideScRsp, rsp);
}
}

void registerMissionHandlers() {
    net::on<proto::GetMissionStatusCsReq>(cmd::GetMissionStatusCsReq, onGetMissionStatus);
    net::on<proto::GetMissionDataCsReq>(cmd::GetMissionDataCsReq, onGetMissionData);
    net::on<proto::GetTutorialCsReq>(cmd::GetTutorialCsReq, onGetTutorial);
    net::on<proto::GetTutorialGuideCsReq>(cmd::GetTutorialGuideCsReq, onGetTutorialGuide);
    net::on<proto::FinishTutorialGuideCsReq>(cmd::FinishTutorialGuideCsReq, onFinishTutorialGuide);
    net::on<proto::GetQuestDataCsReq>(cmd::GetQuestDataCsReq, onGetQuestData);
    net::on<proto::GetMainMissionCustomValueCsReq>(cmd::GetMainMissionCustomValueCsReq,
                                                   onGetMainMissionCustomValue);
    net::on<proto::UpdateTrackMainMissionCsReq>(cmd::UpdateTrackMainMissionCsReq,
                                                onUpdateTrackMainMission);
    net::on<proto::FinishTalkMissionCsReq>(cmd::FinishTalkMissionCsReq, onFinishTalkMission);
    net::on<proto::UnlockTutorialCsReq>(cmd::UnlockTutorialCsReq, onUnlockTutorial);
    net::on<proto::UnlockTutorialGuideCsReq>(cmd::UnlockTutorialGuideCsReq, onUnlockTutorialGuide);

    net::Handlers::get().muteLog(cmd::GetMissionStatusCsReq);
    net::Handlers::get().muteLog(cmd::GetMissionStatusScRsp);
}
}

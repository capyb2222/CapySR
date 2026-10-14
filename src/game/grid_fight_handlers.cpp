// Currency Wars (GridFight).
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

// Everything of the season unlocked: handbook, both talent trees, the top rank, and
// the tutorial behind us.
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

    // The tutorial counts as played, up to this season: without that the start button
    // launches the tutorial stage instead of a run.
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

// TEMP (dev): a hand-built GridFightCurrentInfo read from this file replaces the run in
// both replies, so a field layout can be tried against the client without a restart.
std::string overrideRun() {
    bool ok = false;
    std::string bytes = util::readFile("data/cw_override.bin", &ok);
    return ok ? bytes : std::string();
}

std::string lengthDelimited(uint32_t field, const std::string& body) {
    pb::Writer w;
    w.writeVarint(static_cast<uint64_t>(field) << 3 | 2);
    w.writeVarint(body.size());
    return w.take() + body;
}

void onGetData(net::Session& session, const proto::GridFightGetDataCsReq&) {
    if (std::string run = overrideRun(); !run.empty() && session.player() != nullptr &&
                                         grid_fight::find(session.player()->uid()) != nullptr) {
        proto::GridFightGetDataScRsp base;
        base.system_info.emplace() = systemInfo();
        session.sendRaw(cmd::GridFightGetDataScRsp, base.serialize() + lengthDelimited(7, run));
        return;
    }
    proto::GridFightGetDataScRsp rsp;
    rsp.retcode = 0;
    rsp.system_info.emplace() = systemInfo();
    // A run in progress rides along, which is how the client offers to resume it.
    const Player* player = session.player();
    if (const grid_fight::Run* run = player != nullptr ? grid_fight::find(player->uid()) : nullptr) {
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
    if (std::string bytes = overrideRun(); run != nullptr && !bytes.empty()) {
        session.sendRaw(cmd::GridFightStartGamePlayScRsp, lengthDelimited(8, bytes));
        return;
    }
    if (run == nullptr) {
        rsp.retcode = fail(proto::Retcode::RET_FAIL);
    } else {
        rsp.current_info.emplace() = grid_fight::currentInfo(*run);
    }
    session.send(cmd::GridFightStartGamePlayScRsp, rsp);
}

// "Continue" on a run the server no longer has (they do not survive a restart) is
// refused, so the client stops offering it.
void onResumeGamePlay(net::Session& session, const proto::GridFightResumeGamePlayCsReq& req) {
    proto::GridFightResumeGamePlayScRsp rsp;
    const Player* player = session.player();
    const grid_fight::Run* run = player != nullptr ? grid_fight::find(player->uid()) : nullptr;
    rsp.retcode = run != nullptr && run->uniqueId == req.unique_id ? 0 : fail(proto::Retcode::RET_FAIL);
    session.send(cmd::GridFightResumeGamePlayScRsp, rsp);
}

// The weekly points cycle. The Currency Wars menu counts down to its end and closes
// itself when that is already past, so an unanswered request shuts the menu at once.
void onCycleScoreGetData(net::Session& session, const proto::CycleScoreRewardGetDataCsReq&) {
    constexpr int64_t kWeek = 7 * 24 * 3600;
    constexpr int64_t kFirstReset = 4 * 24 * 3600 + 4 * 3600;  // Monday 1970-01-05 04:00 UTC
    int64_t now = static_cast<int64_t>(util::nowSec());
    proto::CycleScoreRewardGetDataScRsp rsp;
    rsp.retcode = 0;
    proto::CycleScoreData& cycle = rsp.cycle_score.emplace();
    cycle.start_time = now - (now - kFirstReset) % kWeek;
    // Nothing pushes a new cycle at the reset, so this one always has a full week left.
    cycle.end_time = now + kWeek;
    session.send(cmd::CycleScoreRewardGetDataScRsp, rsp);
}

}  // namespace

void registerGridFightHandlers() {
    net::on<proto::CycleScoreRewardGetDataCsReq>(cmd::CycleScoreRewardGetDataCsReq,
                                                 onCycleScoreGetData);

    // Without the tables the request stays unanswered, as for any mode we lack.
    if (!data::GridFight::get().loaded()) {
        net::onSilent(cmd::GridFightGetDataCsReq);
        return;
    }
    net::on<proto::GridFightGetDataCsReq>(cmd::GridFightGetDataCsReq, onGetData);
    net::on<proto::GridFightStartGamePlayCsReq>(cmd::GridFightStartGamePlayCsReq, onStartGamePlay);
    net::on<proto::GridFightResumeGamePlayCsReq>(cmd::GridFightResumeGamePlayCsReq,
                                                 onResumeGamePlay);
}

}  // namespace game

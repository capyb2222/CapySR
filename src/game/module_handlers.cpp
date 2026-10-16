#include "game/handlers.h"
#include "net/cmd_ids.h"
#include "net/handler.h"

namespace game {
namespace {
constexpr uint16_t kSilent[] = {
    cmd::GetRogueHandbookDataCsReq,
    cmd::RogueTournQueryCsReq,
    cmd::ChessRogueQueryCsReq,
    cmd::CommonRogueQueryCsReq,
    cmd::GetRogueCommonDialogueDataCsReq,
    cmd::GetChessRogueNousStoryInfoCsReq,
    cmd::RogueTournGetCurRogueCocoonInfoCsReq,
    cmd::GetRogueEndlessActivityDataCsReq,
    cmd::RogueArcadeGetInfoCsReq,
    cmd::RogueMagicQueryCsReq,
    cmd::GetAlleyInfoCsReq,
    cmd::TrainPartyGetDataCsReq,
    cmd::SocialPlayGetDataCsReq,
    cmd::ChimeraDuelGetDataCsReq,
    cmd::ChenLingGetDataCsReq,
    cmd::GetEvolveBuildQueryInfoCsReq,
    cmd::PetMarbleGetDataCsReq,
    cmd::GetDrinkMakerDataCsReq,
};

constexpr uint16_t kNoReplyExpected[] = {cmd::PlayerLogoutCsReq};
}

void registerModuleHandlers() {
    for (uint16_t cmdId : kSilent) net::onSilent(cmdId);
    for (uint16_t cmdId : kNoReplyExpected) net::onSilent(cmdId);
}
}

#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "proto/gen/protos.h"

namespace net {
class Session;
}

namespace game {
class Player;

namespace grid_fight {
enum class Phase {
    SelectingPortal,
    AwaitingInitialRound,
    AwaitingInitialOrb,
    AwaitingInitialReturn,
    Preparing,
    InBattle,
    AwaitingBattleRound,
    SelectingSupply,
    AwaitingSupplyRound,
    AwaitingBattleReturn,
    AwaitingBackToPrepare,
};

enum class PendingKind { PortalReroll, PortalSelect, RoundBegin, ReturnPreparation, SupplyReroll, SupplySelect };

struct Role {
    uint32_t uniqueId = 0;
    uint32_t roleId = 0;
    uint32_t star = 1;
    uint32_t position = 0;
    std::vector<uint32_t> equipment;
};

struct Equipment {
    uint32_t uniqueId = 0;
    uint32_t equipmentId = 0;
    uint32_t source = 0;
};

struct ForgeItem {
    uint32_t uniqueId = 0;
    uint32_t forgeItemId = 0;
    uint32_t position = 0;
    std::vector<uint32_t> choices;
};

struct ShopSlot {
    uint32_t index = 0;
    uint32_t roleId = 0;
    uint32_t price = 0;
    bool soldOut = false;
};

struct BattlePlan {
    uint32_t campId = 0;
    uint32_t stageId = 0;
    uint32_t penaltyRuleId = 0;
    uint32_t goldReward = 0;
    bool combat = false;
    bool augment = false;
    std::vector<uint32_t> monsters;
};

struct Run {
    uint32_t uniqueId = 0;
    uint32_t season = 0;
    uint32_t divisionId = 0;
    uint32_t tutorialProgressId = 0;
    bool overlock = false;

    Phase phase = Phase::SelectingPortal;
    uint32_t queuePosition = 1;

    uint32_t routeId = 0;
    uint32_t chapterId = 1;
    uint32_t sectionId = 1;
    std::vector<uint32_t> campIds;
    std::vector<uint32_t> portalOffer;
    uint32_t selectedPortal = 0;

    uint32_t hp = 0;
    uint32_t maxHp = 0;
    uint32_t gold = 0;
    uint32_t level = 1;
    uint32_t exp = 0;
    uint32_t keepWinCount = 0;
    uint32_t battlesFinished = 0;

    std::vector<Role> roles;
    std::vector<Equipment> equipment;
    std::vector<ForgeItem> forgeItems;
    std::vector<ShopSlot> shop;
    std::vector<uint32_t> supplyOffer;
    uint32_t supplyRerollCount = 0;
    bool shopLocked = false;
    uint32_t nextUniqueId = 1;

    BattlePlan plan;
    uint32_t battleId = 0;
    uint32_t battleLevelBefore = 0;
};

struct Acquisition {
    bool success = false;
    std::vector<Role> acquired;
    std::vector<uint32_t> removed;
    std::vector<Role> merged;
};

struct BattleResult {
    bool valid = false;
    bool won = false;
    bool routeAdvanced = false;
    bool settled = false;
    bool defeated = false;
    uint32_t basicGold = 0;
    uint32_t interestGold = 0;
    uint32_t keepWinGold = 0;
    uint32_t hpBefore = 0;
    uint32_t hpAfter = 0;
    uint32_t levelBefore = 0;
    uint32_t expBefore = 0;
    std::vector<Equipment> equipmentDrops;
    std::vector<ForgeItem> forgeDrops;
};

struct EquipResult {
    bool success = false;
    bool autoCrafted = false;
    bool maxActiveChanged = false;
    std::vector<Equipment> removedEquipment;
    std::vector<Equipment> addedEquipment;
    std::vector<uint32_t> updatedRoles;
};

struct CraftResult {
    bool success = false;
    std::vector<Equipment> removedEquipment;
    std::vector<Equipment> addedEquipment;
};

struct ForgeResult {
    bool success = false;
    uint32_t removedForge = 0;
    std::vector<Equipment> addedEquipment;
};

Run* find(uint32_t uid);
void clear(uint32_t uid);
Run* start(uint32_t uid, uint32_t season, uint32_t divisionId, uint32_t tutorialProgressId,
           bool overlock);

uint32_t maxActiveRoles(const Run& run);

bool handlePending(Run& run, uint32_t queuePosition, PendingKind kind, uint32_t portalId = 0);
bool refreshShop(Run& run, bool chargeGold);
Acquisition buyGoods(Run& run, const std::vector<uint32_t>& indices);
bool buyExp(Run& run);
bool recycleRole(Run& run, uint32_t uniqueId);
bool updatePositions(Run& run, const std::vector<std::pair<uint32_t, uint32_t>>& updates);
bool setShopLocked(Run& run, bool locked);
bool rerollSupply(Run& run, uint32_t queuePosition);
Acquisition selectSupply(Run& run, uint32_t queuePosition, uint32_t index);
bool enterBattle(Run& run);
BattleResult resolveBattle(Run& run, uint32_t battleId, bool won);

Equipment* addEquipment(Run& run, uint32_t equipmentId, uint32_t source = 0);
EquipResult dressEquipment(Run& run, uint32_t roleUniqueId, uint32_t equipmentUniqueId);
EquipResult undressEquipment(Run& run, uint32_t roleUniqueId);
CraftResult craftEquipment(Run& run, uint32_t targetEquipmentId,
                           const std::vector<uint32_t>& materialUniqueIds);
ForgeItem* addForgeItem(Run& run, uint32_t forgeItemId);
ForgeResult useForge(Run& run, uint32_t forgeUniqueId, uint32_t targetIndex);

proto::GridFightCurrentInfo currentInfo(const Run& run);
proto::GridFightSyncUpdateResultScNotify syncPendingAdvance(const Run& run,
                                                            uint32_t finishedPosition,
                                                            bool includeShop);
proto::GridFightSyncUpdateResultScNotify syncPendingOnly(const Run& run);
proto::GridFightSyncUpdateResultScNotify syncPortal(const Run& run, uint32_t finishedPosition,
                                                    const std::vector<Role>& addedRoles);
proto::GridFightSyncUpdateResultScNotify syncBuy(const Run& run, const Acquisition& acquisition,
                                                 const std::vector<uint32_t>& indices);
proto::GridFightSyncUpdateResultScNotify syncRefresh(const Run& run);
proto::GridFightSyncUpdateResultScNotify syncSupply(const Run& run, uint32_t finishedPosition,
                                                    const Acquisition& acquisition);
proto::GridFightSyncUpdateResultScNotify syncBuyExp(const Run& run, bool levelChanged);
proto::GridFightSyncUpdateResultScNotify syncRecycle(const Run& run, uint32_t removedUniqueId);
proto::GridFightSyncUpdateResultScNotify syncPositions(const Run& run,
                                                       const std::vector<uint32_t>& updatedRoles);
proto::GridFightSyncUpdateResultScNotify syncBattleEnd(const Run& run, const BattleResult& result);
proto::GridFightSyncUpdateResultScNotify syncRoute(const Run& run);
proto::GridFightSyncUpdateResultScNotify syncDress(const Run& run, const EquipResult& result);
proto::GridFightSyncUpdateResultScNotify syncCraft(const Run& run, const CraftResult& result);
proto::GridFightSyncUpdateResultScNotify syncForge(const Run& run, const ForgeResult& result);

proto::GridFightEndBattleStageNotify endBattleNotify(const Run& run, const BattleResult& result);
proto::GridFightSettleNotify settleNotify(const Run& run, proto::GridFightSettleReason reason);
proto::SceneBattleInfo buildBattle(Player& player, Run& run);

bool finishBattle(net::Session& session, Player& player, const proto::PVEBattleResultCsReq& req);
}
}

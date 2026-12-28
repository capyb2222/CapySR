#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "game/gacha.h"
#include "game/horiz_state.h"
#include "game/lineup.h"
#include "game/roster.h"
#include "game/scene.h"

namespace game {
struct BattleContext {
    uint32_t battleId = 0;
    uint32_t stageId = 0;
    uint32_t cocoonId = 0;
    uint32_t wave = 0;
    std::vector<uint32_t> monsterEntityIds;
    bool active = false;
    uint32_t staminaCost = 0;
    uint32_t mappingInfoId = 0;
    uint32_t worldLevel = 0;
    uint32_t runs = 1;
};

struct Inventory {
    uint32_t stamina = 240;
    uint32_t reserveStamina = 0;
    int64_t staminaUpdatedAt = 0;
    uint32_t purchasesToday = 0;
    int64_t purchaseDay = 0;
    uint32_t hcoin = 0;
    uint32_t scoin = 0;
    uint32_t mcoin = 0;
    std::map<uint32_t, uint32_t> items;
};

struct ChallengeRecord {
    uint32_t stars = 0;
    uint32_t roundsUsed = 0;
    uint32_t score = 0;
    uint32_t buffs[2] = {0, 0};
    std::vector<uint32_t> teams[2];
};

struct GoodsPurchase {
    uint32_t times = 0;
    int64_t period = 0;
};

struct FarmElementActivation {
    uint32_t entityId = 0;
    uint32_t elementId = 0;
    uint32_t worldLevel = 0;
};

struct ChallengeRun {
    bool active = false;
    uint32_t challengeId = 0;
    uint32_t stage = 1;
    proto::ChallengeStatus status = proto::ChallengeStatus::CHALLENGE_UNKNOWN;
    uint32_t roundsLeft = 0;
    uint32_t deadAvatars = 0;
    uint32_t stars = 0;
    uint32_t score[2] = {0, 0};
    uint32_t buffs[2] = {0, 0};
    std::vector<uint32_t> party[2];
    uint32_t mpUsed[2] = {0, 0};
    uint32_t leader = 0;
    SceneLocation origin;
    Position originPos;

    uint32_t totalScore() const { return score[0] + score[1]; }
    const std::vector<uint32_t>& curParty() const { return party[stage > 1 ? 1 : 0]; }
};

struct PeakRun {
    bool active = false;
    uint32_t peakId = 0;
    uint32_t groupId = 0;
    bool hard = false;
    uint32_t buffId = 0;
    std::vector<uint32_t> party;
    uint32_t entryId = 0;
    uint32_t mazeGroupId = 0;
    uint32_t mpUsed = 0;
    uint32_t leader = 0;
    SceneLocation origin;
    Position originPos;
};

struct TierceRun {
    bool active = false;
    uint32_t tierceId = 0;
    uint32_t stage = 0;
    bool singleStage = false;
    bool passed = false;
    uint32_t roundsLeft = 0;
    uint32_t deaths[3] = {0, 0, 0};
    uint32_t cycles[3] = {0, 0, 0};
    uint32_t scores[3] = {0, 0, 0};
    uint32_t endStatus[3] = {0, 0, 0};
    uint32_t buffs[3] = {0, 0, 0};
    std::vector<uint32_t> party[3];
    uint32_t mpUsed[3] = {0, 0, 0};
    uint32_t leader = 0;
    SceneLocation origin;
    Position originPos;

    uint32_t totalScore() const { return scores[0] + scores[1] + scores[2]; }
    const std::vector<uint32_t>& curParty() const { return party[stage < 3 ? stage : 2]; }
};

struct TierceProgress {
    std::vector<uint32_t> party[3];
    uint32_t buffs[3] = {0, 0, 0};
    uint32_t scores[3] = {0, 0, 0};
    uint32_t cycles[3] = {0, 0, 0};
    uint32_t deaths[3] = {0, 0, 0};
    bool cleared[3] = {false, false, false};
    bool passed = false;
    std::vector<uint32_t> targets;
};

struct PeakRecord {
    uint32_t cycles = 0;
    std::vector<uint32_t> targets;
    std::vector<uint32_t> team;
    uint32_t buffId = 0;
};

struct PeakProgress {
    std::map<uint32_t, std::vector<uint32_t>> teams;
    std::map<uint32_t, uint32_t> bossBuffs;
    std::set<uint32_t> hardGroups;
    std::map<uint32_t, PeakRecord> records;

    static uint32_t key(uint32_t peakId, bool hard) { return peakId * 2 + (hard ? 1 : 0); }
    const PeakRecord* record(uint32_t peakId, bool hard) const {
        auto it = records.find(key(peakId, hard));
        return it == records.end() ? nullptr : &it->second;
    }
};

constexpr uint32_t kMaxWorldLevel = 6;

class Player {
public:
    explicit Player(uint32_t uid);

    uint32_t uid() const { return uid_; }
    const std::string& name() const { return name_; }
    void setName(std::string value) { name_ = std::move(value); }
    const std::string& signature() const { return signature_; }
    void setSignature(std::string value) { signature_ = std::move(value); }
    uint32_t level() const { return level_; }
    uint32_t worldLevel() const { return worldLevel_; }
    void setWorldLevel(uint32_t value) { worldLevel_ = value; }
    uint32_t stamina() const { return inventory_.stamina; }
    uint32_t headIcon() const { return headIcon_; }
    void setHeadIcon(uint32_t value) { headIcon_ = value; }
    uint32_t hcoin() const { return inventory_.hcoin; }
    uint32_t scoin() const { return inventory_.scoin; }
    uint32_t mcoin() const { return inventory_.mcoin; }
    Inventory& inventory() { return inventory_; }
    const Inventory& inventory() const { return inventory_; }
    uint64_t loginRandom() const { return loginRandom_; }
    void setLoginRandom(uint64_t value) { loginRandom_ = value; }

    uint32_t gender() const;
    bool isGenderSet() const { return true; }

    LineupBook& lineups() { return lineups_; }
    const LineupBook& lineups() const { return lineups_; }
    Position& position() { return position_; }
    const Position& position() const { return position_; }
    SceneLocation& location() { return location_; }
    const SceneLocation& location() const { return location_; }
    SceneState& sceneState() { return sceneState_; }
    const SceneState& sceneState() const { return sceneState_; }
    BattleContext& battle() { return battle_; }
    const BattleContext& battle() const { return battle_; }
    ChallengeRun& challenge() { return challenge_; }
    const ChallengeRun& challenge() const { return challenge_; }
    PeakRun& peak() { return peak_; }
    const PeakRun& peak() const { return peak_; }
    TierceRun& tierce() { return tierce_; }
    const TierceRun& tierce() const { return tierce_; }
    std::map<uint32_t, TierceProgress>& tierceHistory() { return tierceHistory_; }
    const std::map<uint32_t, TierceProgress>& tierceHistory() const { return tierceHistory_; }
    HorizArena& horizArena() { return horizArena_; }
    const HorizArena& horizArena() const { return horizArena_; }
    HorizProgress& horiz() { return horiz_; }
    const HorizProgress& horiz() const { return horiz_; }
    PeakProgress& peakProgress() { return peakProgress_; }
    const PeakProgress& peakProgress() const { return peakProgress_; }
    GachaProgress& gacha() { return gacha_; }
    const GachaProgress& gacha() const { return gacha_; }
    std::map<uint32_t, ChallengeRecord>& challengeRecords() { return challengeRecords_; }
    const std::map<uint32_t, ChallengeRecord>& challengeRecords() const { return challengeRecords_; }
    std::map<uint32_t, uint64_t>& challengeRewardsTaken() { return challengeRewardsTaken_; }
    const std::map<uint32_t, uint64_t>& challengeRewardsTaken() const { return challengeRewardsTaken_; }
    std::map<uint32_t, GoodsPurchase>& goodsPurchases() { return goodsPurchases_; }
    const std::map<uint32_t, GoodsPurchase>& goodsPurchases() const { return goodsPurchases_; }
    FarmElementActivation& farmElement() { return farmElement_; }
    const FarmElementActivation& farmElement() const { return farmElement_; }

    uint32_t pamSkin() const { return pamSkin_; }
    void setPamSkin(uint32_t value) { pamSkin_ = value; }
    std::map<uint32_t, uint32_t>& avatarSkins() { return avatarSkins_; }
    const std::map<uint32_t, uint32_t>& avatarSkins() const { return avatarSkins_; }
    uint32_t music() const { return music_; }
    void setMusic(uint32_t value) { music_ = value; }

    uint32_t mainCharacter() const { return mainCharacter_; }
    void setMainCharacter(uint32_t value) { mainCharacter_ = value; }
    uint32_t marchType() const { return marchType_; }
    void setMarchType(uint32_t value) { marchType_ = value; }
    bool globalBuffs() const { return globalBuffs_; }
    void setGlobalBuffs(bool value) { globalBuffs_ = value; }

    Roster roster() const;

    uint32_t nextBattleId() { return ++battleIdCursor_; }

    void load();
    void save();
    void saveNow();
    void savePending();

private:
    uint32_t uid_;
    std::string name_;
    std::string signature_;
    uint32_t level_ = 1;
    uint32_t worldLevel_ = 0;
    uint32_t headIcon_ = 201001;
    uint64_t loginRandom_ = 0;
    Inventory inventory_;

    LineupBook lineups_;
    Position position_;
    SceneLocation location_;
    SceneState sceneState_;
    BattleContext battle_;
    ChallengeRun challenge_;
    PeakRun peak_;
    PeakProgress peakProgress_;
    TierceRun tierce_;
    std::map<uint32_t, TierceProgress> tierceHistory_;
    HorizArena horizArena_;
    HorizProgress horiz_;
    GachaProgress gacha_;
    std::map<uint32_t, ChallengeRecord> challengeRecords_;
    std::map<uint32_t, uint64_t> challengeRewardsTaken_;
    std::map<uint32_t, GoodsPurchase> goodsPurchases_;
    FarmElementActivation farmElement_;
    uint32_t pamSkin_ = 252000;
    std::map<uint32_t, uint32_t> avatarSkins_;
    uint32_t music_ = 210000;

    uint32_t mainCharacter_ = 8008;
    uint32_t marchType_ = 1224;
    bool globalBuffs_ = true;
    uint32_t battleIdCursor_ = 0;
    uint64_t lastSaveMs_ = 0;
    bool unsaved_ = false;
};
}

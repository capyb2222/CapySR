#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "data/excel.h"

namespace data {
enum class HorizDuty { None, Dps, Assist, Healer };

struct HorizNode {
    uint32_t id = 0;
    uint32_t challengeId = 0;
    bool king = false;
    std::vector<uint32_t> previous;
};

struct HorizMap {
    uint32_t id = 0;
    uint32_t characterMin = 0;
    uint32_t characterMax = 0;
    uint32_t characterMinLevel = 0;
    std::vector<HorizNode> nodes;

    const HorizNode* node(uint32_t nodeId) const;
    std::vector<uint32_t> alternatives(const HorizNode& node) const;
};

struct HorizStage {
    uint32_t id = 0;
    uint32_t mapEntranceId = 0;
    uint32_t mazeGroupId = 0;
    uint32_t regularTargetId = 0;
    uint32_t colorTargetId = 0;
    std::vector<uint32_t> buffIds;
    std::vector<ChallengeMonster> monsters;
};

struct HorizGroup {
    uint32_t id = 0;
    std::string beginTime;
    std::vector<uint32_t> mapIds;
    uint32_t regularRewardLine = 0;
    uint32_t colorRewardLine = 0;
    std::vector<std::string> bannedBaseTypes;
    std::vector<std::string> bannedDamageTypes;
    std::vector<uint32_t> trialAvatars;
    std::vector<uint32_t> specialAvatars;
    std::map<uint32_t, uint32_t> fortuneLevels;

    bool allows(const AvatarInfo& avatar) const;
};

struct HorizRules {
    uint32_t deploymentsPerAvatar = 0;
    uint32_t startEnhances = 0;
    uint32_t avatarsPerEnhance = 0;
    uint32_t enhanceRefreshes = 0;
    uint32_t assistTimes = 0;
    uint32_t limitedBadgeStars = 0;
    uint32_t permanentBadgeStars = 0;
    uint32_t contentPackageId = 0;
};

class ChallengeHoriz {
public:
    static ChallengeHoriz& get();

    bool load(const std::vector<std::string>& sources);
    bool loaded() const { return loaded_; }

    const HorizRules& rules() const { return rules_; }
    const std::map<uint32_t, HorizGroup>& groups() const { return groups_; }
    const HorizGroup* group(uint32_t id) const;
    const HorizGroup* currentGroup(std::string_view now) const;
    const HorizMap* map(uint32_t id) const;
    const HorizStage* stage(uint32_t challengeId) const;
    const std::vector<ChallengeRewardLine>* rewardLine(uint32_t id) const;

    HorizDuty duty(uint32_t avatarId) const;
    uint32_t enhanceBuff(HorizDuty duty, uint32_t level) const;
    uint32_t fortuneBuff(HorizDuty duty, uint32_t level) const;
    uint32_t maxEnhanceLevel(HorizDuty duty) const;

private:
    using BuffLevels = std::map<HorizDuty, std::map<uint32_t, uint32_t>>;

    HorizRules rules_;
    std::map<uint32_t, HorizGroup> groups_;
    std::unordered_map<uint32_t, HorizMap> maps_;
    std::unordered_map<uint32_t, HorizStage> stages_;
    std::unordered_map<uint32_t, std::vector<ChallengeRewardLine>> rewardLines_;
    std::unordered_map<uint32_t, HorizDuty> duties_;
    BuffLevels enhanceBuffs_;
    BuffLevels fortuneBuffs_;
    bool loaded_ = false;
};
}

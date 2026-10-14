#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace data {

struct GridFightRole {
    uint32_t id = 0;
    uint32_t avatarId = 0;
    uint32_t seasonId = 0;
    uint32_t rarity = 0;
    bool inPool = false;
    bool inBook = false;
    std::vector<uint32_t> traits;
};

struct GridFightDivision {
    uint32_t id = 0;
    uint32_t seasonId = 0;
    uint32_t level = 0;
    uint32_t progress = 0;
};

// One stop on a run's route.
struct GridFightNode {
    uint32_t chapterId = 0;
    uint32_t sectionId = 0;
    uint32_t templateId = 0;
    uint32_t stageId = 0;
    uint32_t goldReward = 0;
    uint32_t penaltyRuleId = 0;
    std::string type;  // Monster, CampMonster, Boss, Supply, EliteBranch
    std::vector<uint32_t> params;
};

struct GridFightPlayerLevel {
    uint32_t level = 0;
    uint32_t levelUpExp = 0;
    uint32_t maxRoles = 0;
    uint32_t rarityWeights[5] = {};
};

struct GridFightCamp {
    uint32_t id = 0;
    bool random = false;
    std::vector<uint32_t> monsters;
};

// Currency Wars tables. The season is whichever one the client's own constants name.
class GridFight {
public:
    static GridFight& get();

    bool load(const std::vector<std::string>& sources);
    bool loaded() const { return loaded_; }

    uint32_t season() const { return season_; }
    uint32_t subSeason() const { return subSeason_; }
    // The activity the mode's panel hangs off; its panel id is this / 100.
    uint32_t activityModuleId() const { return activityModuleId_; }

    uint32_t constant(std::string_view name, uint32_t fallback = 0) const;
    const std::vector<uint32_t>& constantList(std::string_view name) const;

    const GridFightRole* role(uint32_t id) const;
    const std::vector<GridFightRole>& roles() const { return roles_; }
    const GridFightDivision* division(uint32_t id) const;
    // The last rank of the current season.
    const GridFightDivision* highestDivision() const;

    // Everything of the current season, sorted.
    const std::vector<uint32_t>& camps() const { return camps_; }
    const std::vector<uint32_t>& augments() const { return augments_; }
    const std::vector<uint32_t>& portals() const { return portals_; }
    const std::vector<uint32_t>& equipment() const { return equipment_; }
    const std::vector<uint32_t>& seasonTalents() const { return seasonTalents_; }
    const std::vector<uint32_t>& talents() const { return talents_; }
    uint32_t tutorialCompletion() const { return tutorialCompletion_; }

    // The route a rank plays: season * 1000 + (rank tier - 1) * 100.
    uint32_t routeFor(const GridFightDivision& division) const;
    // Sorted by chapter, then section; null for an unknown route.
    const std::vector<GridFightNode>* route(uint32_t routeId) const;
    const GridFightPlayerLevel* playerLevel(uint32_t level) const;
    const std::vector<GridFightPlayerLevel>& playerLevels() const { return playerLevels_; }
    const GridFightCamp* camp(uint32_t id) const;
    // The module the season's content hangs off; goes out in every run's basic info.
    uint32_t contentModuleId() const { return activityModuleId_; }

private:
    std::unordered_map<std::string, std::vector<uint32_t>> constants_;
    std::vector<GridFightRole> roles_;
    std::vector<GridFightDivision> divisions_;
    std::unordered_map<uint32_t, std::vector<GridFightNode>> routes_;
    std::vector<GridFightPlayerLevel> playerLevels_;
    std::vector<GridFightCamp> campRows_;
    std::vector<uint32_t> camps_;
    std::vector<uint32_t> augments_;
    std::vector<uint32_t> portals_;
    std::vector<uint32_t> equipment_;
    std::vector<uint32_t> seasonTalents_;
    std::vector<uint32_t> talents_;
    uint32_t season_ = 0;
    uint32_t subSeason_ = 0;
    uint32_t activityModuleId_ = 0;
    uint32_t tutorialCompletion_ = 0;
    bool loaded_ = false;
};

}  // namespace data

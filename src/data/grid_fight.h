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
    uint32_t specialAvatarId = 0;
    uint32_t equipmentId = 0;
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

struct GridFightNode {
    uint32_t chapterId = 0;
    uint32_t sectionId = 0;
    uint32_t templateId = 0;
    uint32_t stageId = 0;
    uint32_t goldReward = 0;
    uint32_t penaltyRuleId = 0;
    bool isAugment = false;
    std::string type;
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

struct GridFightEquipment {
    uint32_t id = 0;
    std::string category;
    std::string type;
    std::string dressRule;
    std::string equipFunc;
    std::vector<uint32_t> dressRuleParams;
    std::vector<uint32_t> equipFuncParams;
    std::vector<uint32_t> tags;
};

struct GridFightCraft {
    uint32_t id = 0;
    uint32_t craftedId = 0;
    std::vector<uint32_t> materials;
};

struct GridFightForge {
    uint32_t id = 0;
    std::string funcType;
    std::string category;
    uint32_t equipNum = 0;
};

class GridFight {
public:
    static GridFight& get();

    bool load(const std::vector<std::string>& sources);
    bool loaded() const { return loaded_; }

    uint32_t season() const { return season_; }
    uint32_t subSeason() const { return subSeason_; }
    uint32_t activityModuleId() const { return activityModuleId_; }

    uint32_t constant(std::string_view name, uint32_t fallback = 0) const;
    const std::vector<uint32_t>& constantList(std::string_view name) const;

    const GridFightRole* role(uint32_t id) const;
    const std::vector<GridFightRole>& roles() const { return roles_; }
    const std::vector<uint32_t>& rolePool() const { return rolePool_; }
    const GridFightDivision* division(uint32_t id) const;
    const GridFightDivision* highestDivision() const;

    uint32_t buyPrice(uint32_t roleId) const;
    uint32_t sellPrice(uint32_t roleId, uint32_t star) const;
    uint32_t maxPlayerLevel() const;
    uint32_t settleRank(uint32_t lineupHp) const;

    const std::vector<uint32_t>& camps() const { return camps_; }
    const std::vector<uint32_t>& augments() const { return augments_; }
    const std::vector<uint32_t>& portals() const { return portals_; }
    const std::vector<uint32_t>& equipment() const { return equipment_; }
    const GridFightEquipment* equipmentRow(uint32_t id) const;
    const std::vector<GridFightEquipment>& equipmentRows() const { return equipmentRows_; }
    const std::vector<uint32_t>& equipmentPool() const { return equipmentPool_; }
    uint32_t craftedEquipment(uint32_t first, uint32_t second) const;
    const GridFightForge* forge(uint32_t id) const;
    const std::vector<GridFightForge>& forgeRows() const { return forgeRows_; }
    std::vector<uint32_t> forgeChoices(uint32_t forgeId) const;
    const std::vector<uint32_t>& seasonTalents() const { return seasonTalents_; }
    const std::vector<uint32_t>& talents() const { return talents_; }
    uint32_t tutorialCompletion() const { return tutorialCompletion_; }

    uint32_t routeFor(const GridFightDivision& division) const;
    uint32_t standardRouteId() const { return standardRouteId_; }
    const std::vector<GridFightNode>* route(uint32_t routeId) const;
    const GridFightPlayerLevel* playerLevel(uint32_t level) const;
    const std::vector<GridFightPlayerLevel>& playerLevels() const { return playerLevels_; }
    const GridFightCamp* camp(uint32_t id) const;
    uint32_t contentModuleId() const { return activityModuleId_; }

private:
    std::unordered_map<std::string, std::vector<uint32_t>> constants_;
    std::vector<GridFightRole> roles_;
    std::vector<uint32_t> rolePool_;
    std::vector<GridFightDivision> divisions_;
    std::unordered_map<uint32_t, std::vector<GridFightNode>> routes_;
    uint32_t standardRouteId_{0};
    std::vector<GridFightPlayerLevel> playerLevels_;
    std::vector<GridFightCamp> campRows_;
    std::vector<uint32_t> camps_;
    std::vector<uint32_t> augments_;
    std::vector<uint32_t> portals_;
    std::vector<uint32_t> equipment_;
    std::vector<GridFightEquipment> equipmentRows_;
    std::vector<uint32_t> equipmentPool_;
    std::vector<GridFightCraft> crafts_;
    std::vector<GridFightForge> forgeRows_;
    std::vector<uint32_t> seasonTalents_;
    std::vector<uint32_t> talents_;
    uint32_t season_ = 0;
    uint32_t subSeason_ = 0;
    uint32_t activityModuleId_ = 0;
    uint32_t tutorialCompletion_ = 0;
    bool loaded_ = false;
};
}

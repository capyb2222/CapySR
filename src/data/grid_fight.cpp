#include "data/grid_fight.h"

#include <algorithm>

#include <nlohmann/json.hpp>

#include "core/logger.h"
#include "core/util.h"

using nlohmann::json;

namespace data {
namespace {

uint32_t u32(const json& row, const char* key) {
    auto it = row.find(key);
    if (it == row.end() || !it->is_number()) return 0;
    double value = it->get<double>();
    return value > 0 ? static_cast<uint32_t>(value) : 0;
}

bool flag(const json& row, const char* key) {
    auto it = row.find(key);
    if (it == row.end()) return false;
    return it->is_boolean() ? it->get<bool>() : (it->is_number() && it->get<double>() != 0);
}

std::vector<uint32_t> u32List(const json& row, const char* key) {
    std::vector<uint32_t> out;
    auto it = row.find(key);
    if (it == row.end() || !it->is_array()) return out;
    for (const json& e : *it) {
        if (e.is_number() && e.get<double>() > 0) out.push_back(e.get<uint32_t>());
    }
    return out;
}

// The first source that has the table wins; these only ship with the beta data.
json readTable(const std::vector<std::string>& sources, const char* name) {
    for (const std::string& dir : sources) {
        bool ok = false;
        std::string text = util::readFile(dir + "/" + name + ".json", &ok);
        if (!ok) continue;
        try {
            json doc = json::parse(text, nullptr, true, true);
            if (doc.is_array()) return doc;
        } catch (const std::exception& e) {
            logging::warn("data", "{}/{}.json is not valid json: {}", dir, name, e.what());
        }
    }
    return json::array();
}

void sortUnique(std::vector<uint32_t>& ids) {
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
}

}  // namespace

GridFight& GridFight::get() {
    static GridFight instance;
    return instance;
}

uint32_t GridFight::constant(std::string_view name, uint32_t fallback) const {
    auto it = constants_.find(std::string(name));
    return it != constants_.end() && !it->second.empty() ? it->second.front() : fallback;
}

const std::vector<uint32_t>& GridFight::constantList(std::string_view name) const {
    static const std::vector<uint32_t> empty;
    auto it = constants_.find(std::string(name));
    return it != constants_.end() ? it->second : empty;
}

const GridFightRole* GridFight::role(uint32_t id) const {
    for (const GridFightRole& role : roles_) {
        if (role.id == id) return &role;
    }
    return nullptr;
}

const GridFightDivision* GridFight::division(uint32_t id) const {
    for (const GridFightDivision& division : divisions_) {
        if (division.id == id) return &division;
    }
    return nullptr;
}

const GridFightDivision* GridFight::highestDivision() const {
    const GridFightDivision* best = nullptr;
    for (const GridFightDivision& division : divisions_) {
        if (division.seasonId != season_) continue;
        if (best == nullptr || division.id > best->id) best = &division;
    }
    return best;
}

uint32_t GridFight::routeFor(const GridFightDivision& division) const {
    uint32_t tier = division.level > 0 ? division.level - 1 : 0;
    uint32_t routeId = division.seasonId * 1000 + tier * 100;
    if (routes_.count(routeId) != 0) return routeId;
    // Unranked and tutorial tiers have no route of their own.
    uint32_t fallback = division.seasonId * 1000;
    return routes_.count(fallback) != 0 ? fallback : 0;
}

const std::vector<GridFightNode>* GridFight::route(uint32_t routeId) const {
    auto it = routes_.find(routeId);
    return it != routes_.end() ? &it->second : nullptr;
}

const GridFightPlayerLevel* GridFight::playerLevel(uint32_t level) const {
    for (const GridFightPlayerLevel& row : playerLevels_) {
        if (row.level == level) return &row;
    }
    return nullptr;
}

const GridFightCamp* GridFight::camp(uint32_t id) const {
    for (const GridFightCamp& row : campRows_) {
        if (row.id == id) return &row;
    }
    return nullptr;
}

bool GridFight::load(const std::vector<std::string>& sources) {
    if (loaded_) return true;

    for (const char* name :
         {"GridFightConstCommon", "GridFightConstValueCommonV2", "GridFightTraitConstValueS2"}) {
        for (const json& row : readTable(sources, name)) {
            auto key = row.find("ConstValueName");
            auto value = row.find("Value");
            if (key == row.end() || value == row.end() || !key->is_string()) continue;
            std::vector<uint32_t> numbers;
            if (value->is_number()) {
                numbers.push_back(value->get<double>() > 0 ? value->get<uint32_t>() : 0);
            } else if (value->is_array()) {
                for (const json& e : *value) {
                    if (e.is_number()) numbers.push_back(e.get<double>() > 0 ? e.get<uint32_t>() : 0);
                }
            } else {
                continue;
            }
            constants_[key->get<std::string>()] = std::move(numbers);
        }
    }
    season_ = constant("GridFight_Season_ID");
    subSeason_ = constant("GridFight_Sub_Season_ID");
    if (season_ == 0) return false;

    for (const json& row : readTable(sources, "GridFightSeasonModule")) {
        if (u32(row, "SeasonID") == season_ && u32(row, "SubSeasonID") == subSeason_) {
            activityModuleId_ = u32(row, "ActivityModuleID");
        }
    }

    for (const json& row : readTable(sources, "GridFightRoleBasicInfo")) {
        GridFightRole role;
        role.id = u32(row, "ID");
        role.avatarId = u32(row, "AvatarID");
        role.seasonId = u32(row, "SeasonID");
        role.rarity = u32(row, "Rarity");
        role.inPool = flag(row, "IsInPool");
        role.inBook = flag(row, "IsInBook");
        role.traits = u32List(row, "TraitList");
        if (role.id != 0) roles_.push_back(std::move(role));
    }
    std::sort(roles_.begin(), roles_.end(),
              [](const GridFightRole& a, const GridFightRole& b) { return a.id < b.id; });

    for (const json& row : readTable(sources, "GridFightDivisionInfo")) {
        GridFightDivision division;
        division.id = u32(row, "ID");
        division.seasonId = u32(row, "SeasonID");
        division.level = u32(row, "DivisionLevel");
        division.progress = u32(row, "Progress");
        if (division.id != 0) divisions_.push_back(division);
    }

    auto ofSeason = [&](const char* table, const char* idKey, std::vector<uint32_t>& out) {
        for (const json& row : readTable(sources, table)) {
            if (u32(row, "SeasonID") == season_) out.push_back(u32(row, idKey));
        }
        sortUnique(out);
    };
    ofSeason("GridFightCampSeason", "CampID", camps_);
    ofSeason("GridFightSeasonAugment", "AugmentID", augments_);
    ofSeason("GridFightSeasonPortal", "PortalID", portals_);
    ofSeason("GridFightSeasonTalent", "ID", seasonTalents_);

    for (const json& row : readTable(sources, "GridFightEquipment")) equipment_.push_back(u32(row, "ID"));
    sortUnique(equipment_);
    for (const json& row : readTable(sources, "GridFightTalent")) talents_.push_back(u32(row, "ID"));
    sortUnique(talents_);
    for (const json& row : readTable(sources, "GridFightTutorialStageNode")) {
        tutorialCompletion_ = std::max(tutorialCompletion_, u32(row, "Unlock"));
    }

    std::unordered_map<uint32_t, GridFightNode> templates;
    for (const json& row : readTable(sources, "GridFightNodeTemplate")) {
        GridFightNode node;
        node.templateId = u32(row, "NodeTemplateID");
        node.stageId = u32(row, "StageID");
        node.goldReward = u32(row, "BasicGoldRewardNum");
        node.penaltyRuleId = u32(row, "PenaltyBonusRuleID");
        node.params = u32List(row, "ParamList");
        if (auto type = row.find("NodeType"); type != row.end() && type->is_string()) {
            node.type = type->get<std::string>();
        }
        templates[node.templateId] = std::move(node);
    }
    for (const json& row : readTable(sources, "GridFightStageRoute")) {
        auto it = templates.find(u32(row, "NodeTemplateID"));
        if (it == templates.end()) continue;
        GridFightNode node = it->second;
        node.chapterId = u32(row, "ChapterID");
        node.sectionId = u32(row, "SectionID");
        routes_[u32(row, "ID")].push_back(std::move(node));
    }
    for (auto& [id, nodes] : routes_) {
        std::sort(nodes.begin(), nodes.end(), [](const GridFightNode& a, const GridFightNode& b) {
            return a.chapterId != b.chapterId ? a.chapterId < b.chapterId : a.sectionId < b.sectionId;
        });
    }

    for (const json& row : readTable(sources, "GridFightPlayerLevel")) {
        GridFightPlayerLevel level;
        level.level = u32(row, "PlayerLevel");
        level.levelUpExp = u32(row, "LevelUpExp");
        level.maxRoles = u32(row, "AvatarMaxNumber");
        const char* weights[5] = {"Rarity1Weight", "Rarity2Weight", "Rarity3Weight",
                                  "Rarity4Weight", "Rarity5Weight"};
        for (int i = 0; i < 5; ++i) level.rarityWeights[i] = u32(row, weights[i]);
        if (level.level != 0) playerLevels_.push_back(level);
    }
    std::sort(playerLevels_.begin(), playerLevels_.end(),
              [](const GridFightPlayerLevel& a, const GridFightPlayerLevel& b) {
                  return a.level < b.level;
              });

    for (const json& row : readTable(sources, "GridFightCamp")) {
        GridFightCamp camp;
        camp.id = u32(row, "ID");
        camp.random = flag(row, "IfRandomEnabled");
        camp.monsters = u32List(row, "MonsterList");
        if (camp.id != 0) campRows_.push_back(std::move(camp));
    }

    loaded_ = true;
    logging::info("data", "currency wars season {}.{}: {} roles, {} augments, {} portals, {} equipment",
                  season_, subSeason_, roles_.size(), augments_.size(), portals_.size(),
                  equipment_.size());
    return true;
}

}  // namespace data

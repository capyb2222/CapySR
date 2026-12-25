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

const json* unwrapValue(const json& value) {
    if (!value.is_object()) return &value;
    for (const char* key : {"IntValue", "DoubleValue", "FloatValue", "StringValue", "BoolValue",
                            "ArrayValue", "MapValue"}) {
        auto it = value.find(key);
        if (it != value.end()) return &*it;
    }
    return &value;
}

std::string str(const json& row, const char* key, const char* fallback = "") {
    auto it = row.find(key);
    return it != row.end() && it->is_string() ? it->get<std::string>() : std::string(fallback);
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

std::vector<uint32_t> pickDistinct(const std::vector<uint32_t>& pool, size_t count) {
    std::vector<uint32_t> remaining = pool;
    std::vector<uint32_t> out;
    while (!remaining.empty() && out.size() < count) {
        size_t index = util::randomRange(0, static_cast<uint32_t>(remaining.size() - 1));
        out.push_back(remaining[index]);
        remaining.erase(remaining.begin() + static_cast<std::ptrdiff_t>(index));
    }
    return out;
}
}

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

uint32_t GridFight::buyPrice(uint32_t roleId) const {
    const GridFightRole* row = role(roleId);
    return row != nullptr && row->rarity != 0 ? row->rarity : 1;
}

uint32_t GridFight::sellPrice(uint32_t roleId, uint32_t star) const {
    const GridFightRole* row = role(roleId);
    uint32_t rarity = row != nullptr && row->rarity != 0 ? row->rarity : 1;
    const char* table = star >= 3   ? "GridFight_AvatarSnippetSellGoldStar3"
                        : star == 2 ? "GridFight_AvatarSnippetSellGoldStar2"
                                    : "GridFight_AvatarSnippetSellGoldStar1";
    const std::vector<uint32_t>& prices = constantList(table);
    if (prices.empty()) return rarity;
    size_t index = std::min<size_t>(rarity - 1, prices.size() - 1);
    return prices[index];
}

uint32_t GridFight::maxPlayerLevel() const {
    return playerLevels_.empty() ? 1 : playerLevels_.back().level;
}

const GridFightEquipment* GridFight::equipmentRow(uint32_t id) const {
    for (const GridFightEquipment& equipment : equipmentRows_) {
        if (equipment.id == id) return &equipment;
    }
    return nullptr;
}

uint32_t GridFight::craftedEquipment(uint32_t first, uint32_t second) const {
    for (const GridFightCraft& craft : crafts_) {
        if (craft.materials.size() != 2) continue;
        uint32_t a = craft.materials[0];
        uint32_t b = craft.materials[1];
        if ((a == first && b == second) || (a == second && b == first)) {
            return equipmentRow(craft.craftedId) != nullptr ? craft.craftedId : 0;
        }
    }
    return 0;
}

const GridFightForge* GridFight::forge(uint32_t id) const {
    for (const GridFightForge& forge : forgeRows_) {
        if (forge.id == id) return &forge;
    }
    return nullptr;
}

std::vector<uint32_t> GridFight::forgeChoices(uint32_t forgeId) const {
    const GridFightForge* row = forge(forgeId);
    if (row == nullptr || row->equipNum == 0) return {};
    std::vector<uint32_t> candidates;
    for (const GridFightEquipment& equipment : equipmentRows_) {
        if (equipment.category == row->category) candidates.push_back(equipment.id);
    }
    if (candidates.size() < row->equipNum) return {};
    return pickDistinct(candidates, row->equipNum);
}

uint32_t GridFight::settleRank(uint32_t lineupHp) const {
    uint32_t rank = 0;
    for (uint32_t threshold : constantList("GridFight_SettleRankHpConfig")) {
        if (lineupHp >= threshold) ++rank;
    }
    return rank == 0 ? 0 : rank - 1;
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
    if (standardRouteId_ != 0) return standardRouteId_;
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
            const json& resolved = *unwrapValue(*value);
            std::vector<uint32_t> numbers;
            if (resolved.is_number()) {
                numbers.push_back(resolved.get<double>() > 0 ? resolved.get<uint32_t>() : 0);
            } else if (resolved.is_array()) {
                for (const json& e : resolved) {
                    const json& item = *unwrapValue(e);
                    if (item.is_number()) {
                        numbers.push_back(item.get<double>() > 0 ? item.get<uint32_t>() : 0);
                    }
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
        role.specialAvatarId = u32(row, "SpecialAvatarID");
        role.equipmentId = u32(row, "EquipmentID");
        role.seasonId = u32(row, "SeasonID");
        role.rarity = u32(row, "Rarity");
        role.inPool = flag(row, "IsInPool");
        role.inBook = flag(row, "IsInBook");
        role.traits = u32List(row, "TraitList");
        if (role.id != 0) roles_.push_back(std::move(role));
    }
    std::sort(roles_.begin(), roles_.end(),
              [](const GridFightRole& a, const GridFightRole& b) { return a.id < b.id; });
    for (const GridFightRole& role : roles_) {
        if (role.seasonId == season_ && role.inPool) rolePool_.push_back(role.id);
    }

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

    for (const json& row : readTable(sources, "GridFightEquipment")) {
        GridFightEquipment equipment;
        equipment.id = u32(row, "ID");
        equipment.category = str(row, "EquipCategory");
        equipment.type = str(row, "EquipType", "Normal");
        equipment.dressRule = str(row, "DressRule", "DressRuleNotUnique");
        equipment.equipFunc = str(row, "EquipFunc", "None");
        equipment.dressRuleParams = u32List(row, "DressRuleParamList");
        equipment.equipFuncParams = u32List(row, "EquipFuncParamList");
        equipment.tags = u32List(row, "EquipmentTagList");
        if (equipment.id == 0) continue;
        equipmentRows_.push_back(std::move(equipment));
    }
    std::sort(equipmentRows_.begin(), equipmentRows_.end(),
              [](const GridFightEquipment& a, const GridFightEquipment& b) { return a.id < b.id; });
    for (const GridFightEquipment& equipment : equipmentRows_) {
        equipment_.push_back(equipment.id);
        bool inPool = equipment.type == "Normal" &&
                      (equipment.category == "Basic" || equipment.category == "Craftable" ||
                       equipment.category == "Radiant") &&
                      equipment.dressRule != "DressRuleAllSlotEmpty";
        if (inPool) equipmentPool_.push_back(equipment.id);
    }
    sortUnique(equipment_);
    sortUnique(equipmentPool_);

    for (const json& row : readTable(sources, "GridFightCraftConfig")) {
        GridFightCraft craft;
        craft.id = u32(row, "CraftID");
        craft.craftedId = u32(row, "CraftEquipID");
        craft.materials = u32List(row, "CostEquipList");
        if (craft.id != 0 && craft.craftedId != 0) crafts_.push_back(std::move(craft));
    }
    std::sort(crafts_.begin(), crafts_.end(),
              [](const GridFightCraft& a, const GridFightCraft& b) { return a.id < b.id; });

    for (const json& row : readTable(sources, "GridFightForge")) {
        GridFightForge forge;
        forge.id = u32(row, "ID");
        forge.funcType = str(row, "FuncType");
        forge.category = str(row, "EquipCategory");
        forge.equipNum = u32(row, "EquipNum");
        if (forge.id != 0) forgeRows_.push_back(std::move(forge));
    }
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
        node.isAugment = flag(row, "IsAugment");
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

    std::vector<uint32_t> excludedRoutes;
    for (uint32_t id : constantList("GridFight_TutorialStageList")) excludedRoutes.push_back(id * 100);
    excludedRoutes.push_back(constant("GridFight_FirstPlay_StageRouteID"));
    size_t bestNodeCount = 0;
    for (const auto& [id, nodes] : routes_) {
        if (nodes.empty() || id / 1000 != season_) continue;
        if (std::find(excludedRoutes.begin(), excludedRoutes.end(), id) != excludedRoutes.end()) continue;
        if (nodes.size() > bestNodeCount ||
            (nodes.size() == bestNodeCount && id > standardRouteId_)) {
            bestNodeCount = nodes.size();
            standardRouteId_ = id;
        }
    }
    if (standardRouteId_ == 0) {
        bestNodeCount = 0;
        for (const auto& [id, nodes] : routes_) {
            if (nodes.empty() || id / 1000 != season_) continue;
            if (nodes.size() > bestNodeCount ||
                (nodes.size() == bestNodeCount && id > standardRouteId_)) {
                bestNodeCount = nodes.size();
                standardRouteId_ = id;
            }
        }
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
}

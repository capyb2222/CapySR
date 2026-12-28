#include "data/challenge_horiz.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include <nlohmann/json.hpp>

#include "core/logger.h"
#include "core/util.h"

using nlohmann::json;

namespace data {
namespace {
constexpr uint32_t kKingNode = 3;

uint32_t u32(const json& row, const char* key) {
    auto it = row.find(key);
    return it != row.end() && it->is_number_unsigned() ? it->get<uint32_t>() : 0;
}

std::string str(const json& row, const char* key) {
    auto it = row.find(key);
    return it != row.end() && it->is_string() ? it->get<std::string>() : std::string();
}

std::vector<uint32_t> u32List(const json& row, const char* key) {
    std::vector<uint32_t> out;
    auto it = row.find(key);
    if (it == row.end() || !it->is_array()) return out;
    for (const json& entry : *it) {
        if (entry.is_number_unsigned()) out.push_back(entry.get<uint32_t>());
    }
    return out;
}

std::vector<std::string> strList(const json& row, const char* key) {
    std::vector<std::string> out;
    auto it = row.find(key);
    if (it == row.end() || !it->is_array()) return out;
    for (const json& entry : *it) {
        if (entry.is_string()) out.push_back(entry.get<std::string>());
    }
    return out;
}

std::map<uint32_t, uint32_t> u32Map(const json& row, const char* key) {
    std::map<uint32_t, uint32_t> out;
    auto it = row.find(key);
    if (it == row.end() || !it->is_object()) return out;
    for (const auto& entry : it->items()) {
        if (!entry.value().is_number_unsigned()) continue;
        out[static_cast<uint32_t>(std::strtoul(entry.key().c_str(), nullptr, 10))] =
            entry.value().get<uint32_t>();
    }
    return out;
}

HorizDuty dutyFromName(const std::string& name) {
    if (name == "DPS") return HorizDuty::Dps;
    if (name == "Assist") return HorizDuty::Assist;
    if (name == "Healer") return HorizDuty::Healer;
    return HorizDuty::None;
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

template <class Map>
const typename Map::mapped_type* findIn(const Map& map, uint32_t id) {
    auto it = map.find(id);
    return it == map.end() ? nullptr : &it->second;
}

bool contains(const std::vector<std::string>& names, const std::string& name) {
    return std::find(names.begin(), names.end(), name) != names.end();
}

std::map<std::string, uint32_t> readConstants(const std::vector<std::string>& sources) {
    std::map<std::string, uint32_t> out;
    for (const json& row : readTable(sources, "ConstValueClient")) {
        auto value = row.find("Value");
        if (value != row.end() && value->is_object()) {
            out[str(row, "ConstValueName")] = u32(*value, "IntValue");
        }
    }
    return out;
}

std::map<uint32_t, std::vector<HorizNode>> readStructures(const std::vector<std::string>& sources) {
    std::map<uint32_t, std::vector<HorizNode>> out;
    for (const json& row : readTable(sources, "ChallengeHorizStructure")) {
        HorizNode node;
        node.id = u32(row, "NodeID");
        node.king = u32(row, "NodeType") == kKingNode;
        node.previous = u32List(row, "PreNodeIDList");
        out[u32(row, "StructureID")].push_back(std::move(node));
    }
    for (auto& [id, nodes] : out) {
        std::sort(nodes.begin(), nodes.end(),
                  [](const HorizNode& a, const HorizNode& b) { return a.id < b.id; });
    }
    return out;
}

HorizStage readStage(const json& row) {
    HorizStage stage;
    stage.id = u32(row, "ID");
    stage.mapEntranceId = u32(row, "MapEntranceID");
    stage.mazeGroupId = u32(row, "MazeGroupID");
    stage.regularTargetId = u32(row, "ChallengeTargetID");
    stage.colorTargetId = u32(row, "ChallengeColorTargetID");
    stage.buffIds = u32List(row, "BuffIDList");
    std::vector<uint32_t> debuffs = u32List(row, "DebuffIDList");
    stage.buffIds.insert(stage.buffIds.end(), debuffs.begin(), debuffs.end());

    std::vector<uint32_t> configs = u32List(row, "ConfigList");
    std::vector<uint32_t> npcs = u32List(row, "NpcMonsterIDList");
    std::vector<uint32_t> events = u32List(row, "EventIDList");
    size_t count = std::min({configs.size(), npcs.size(), events.size()});
    for (size_t i = 0; i < count; ++i) stage.monsters.push_back({configs[i], npcs[i], events[i]});
    return stage;
}
}

const HorizNode* HorizMap::node(uint32_t nodeId) const {
    auto it = std::find_if(nodes.begin(), nodes.end(),
                           [&](const HorizNode& node) { return node.id == nodeId; });
    return it == nodes.end() ? nullptr : &*it;
}

std::vector<uint32_t> HorizMap::alternatives(const HorizNode& node) const {
    std::vector<uint32_t> out;
    if (node.king) return out;
    for (const HorizNode& other : nodes) {
        if (other.id != node.id && !other.king && other.previous == node.previous) {
            out.push_back(other.id);
        }
    }
    return out;
}

bool HorizGroup::allows(const AvatarInfo& avatar) const {
    if (std::find(specialAvatars.begin(), specialAvatars.end(), avatar.id) != specialAvatars.end()) {
        return true;
    }
    return !contains(bannedBaseTypes, avatar.baseType) &&
           !contains(bannedDamageTypes, avatar.damageType);
}

ChallengeHoriz& ChallengeHoriz::get() {
    static ChallengeHoriz instance;
    return instance;
}

const HorizGroup* ChallengeHoriz::group(uint32_t id) const { return findIn(groups_, id); }

const HorizGroup* ChallengeHoriz::currentGroup(std::string_view now) const {
    const HorizGroup* current = nullptr;
    for (const auto& [id, group] : groups_) {
        if (current == nullptr || group.beginTime <= now) current = &group;
    }
    return current;
}

const HorizMap* ChallengeHoriz::map(uint32_t id) const { return findIn(maps_, id); }

const HorizStage* ChallengeHoriz::stage(uint32_t challengeId) const {
    return findIn(stages_, challengeId);
}

const std::vector<ChallengeRewardLine>* ChallengeHoriz::rewardLine(uint32_t id) const {
    return findIn(rewardLines_, id);
}

HorizDuty ChallengeHoriz::duty(uint32_t avatarId) const {
    const HorizDuty* duty = findIn(duties_, avatarId);
    return duty == nullptr ? HorizDuty::None : *duty;
}

uint32_t ChallengeHoriz::enhanceBuff(HorizDuty duty, uint32_t level) const {
    auto levels = enhanceBuffs_.find(duty);
    if (levels == enhanceBuffs_.end()) return 0;
    const uint32_t* buffId = findIn(levels->second, level);
    return buffId == nullptr ? 0 : *buffId;
}

uint32_t ChallengeHoriz::fortuneBuff(HorizDuty duty, uint32_t level) const {
    auto levels = fortuneBuffs_.find(duty);
    if (levels == fortuneBuffs_.end()) return 0;
    const uint32_t* buffId = findIn(levels->second, level);
    return buffId == nullptr ? 0 : *buffId;
}

uint32_t ChallengeHoriz::maxEnhanceLevel(HorizDuty duty) const {
    auto levels = enhanceBuffs_.find(duty);
    return levels == enhanceBuffs_.end() || levels->second.empty() ? 0
                                                                   : levels->second.rbegin()->first;
}

bool ChallengeHoriz::load(const std::vector<std::string>& sources) {
    if (loaded_) return true;

    std::map<std::string, uint32_t> constants = readConstants(sources);
    auto constant = [&](const char* name) {
        return constants[std::string("ChallengeHoriz_") + name];
    };
    rules_.deploymentsPerAvatar = constant("AvatarEnergy");
    rules_.startEnhances = constant("InitBuffNum");
    rules_.avatarsPerEnhance = constant("CharacterVariable_BuffNum");
    rules_.enhanceRefreshes = constant("AvatarBuild_ResetTime");
    rules_.assistTimes = constant("FriendHelp_Max");
    rules_.limitedBadgeStars = constant("LimitedTime_BadgeID_GoldNum");
    rules_.permanentBadgeStars = constant("Permanent_BadgeID_ColorNum");
    rules_.contentPackageId = constant("EarlyAccessContent_ID");

    std::map<uint32_t, std::string> beginTimes;
    for (const json& row : readTable(sources, "ScheduleDataChallengeHoriz")) {
        beginTimes[u32(row, "ID")] = str(row, "BeginTime");
    }
    for (const json& row : readTable(sources, "ChallengeHorizGroupConfig")) {
        HorizGroup group;
        group.id = u32(row, "GroupID");
        if (group.id == 0) continue;
        group.beginTime = beginTimes[u32(row, "ScheduleDataID")];
        group.mapIds = u32List(row, "MapIDList");
        group.regularRewardLine = u32(row, "RewardLineGroupLow");
        group.colorRewardLine = u32(row, "RewardLineGroupHigh");
        group.bannedBaseTypes = strList(row, "BanAvatarBaseTypeList");
        group.bannedDamageTypes = strList(row, "BanDamageTypeList");
        group.trialAvatars = u32List(row, "TrialAvatarList");
        group.specialAvatars = u32List(row, "AvatarWhiteList");
        group.fortuneLevels = u32Map(row, "AvatarEnhanceLevelMap");
        groups_[group.id] = std::move(group);
    }

    for (const json& row : readTable(sources, "ChallengeHorizMazeConfig")) {
        HorizStage stage = readStage(row);
        if (stage.id != 0) stages_[stage.id] = std::move(stage);
    }

    std::map<uint32_t, HorizMap> limits;
    for (const json& row : readTable(sources, "ChallengeHorizHardGroup")) {
        HorizMap& limit = limits[u32(row, "HardGroupID")];
        limit.characterMin = u32(row, "CharacterMin");
        limit.characterMax = u32(row, "CharacterMax");
        limit.characterMinLevel = u32(row, "CharacterMinLevel");
    }
    std::map<uint32_t, std::vector<HorizNode>> structures = readStructures(sources);
    for (const json& row : readTable(sources, "ChallengeHorizMapData")) {
        HorizMap map = limits[u32(row, "HardGroupID")];
        map.id = u32(row, "MapID");
        map.nodes = structures[u32(row, "StructureID")];
        std::vector<uint32_t> challenges = u32List(row, "ChallengeIDList");
        if (map.id == 0 || map.nodes.empty() || map.nodes.size() != challenges.size()) {
            logging::warn("data", "ChallengeHoriz map {} has {} node(s) and {} stage(s), skipped",
                          map.id, map.nodes.size(), challenges.size());
            continue;
        }
        for (size_t i = 0; i < challenges.size(); ++i) map.nodes[i].challengeId = challenges[i];
        maps_[map.id] = std::move(map);
    }

    for (const json& row : readTable(sources, "ChallengeHorizRewardLine")) {
        rewardLines_[u32(row, "GroupID")].push_back({u32(row, "StarCount"), u32(row, "RewardID")});
    }
    for (const json& row : readTable(sources, "ChallengeHorizAvatarRecommend")) {
        duties_[u32(row, "AvatarID")] = dutyFromName(str(row, "AvatarType"));
    }
    for (auto [name, buffs] : {std::pair{"ChallengeHorizBuffData", &enhanceBuffs_},
                               std::pair{"ChallengeHorizEnhanceData", &fortuneBuffs_}}) {
        for (const json& row : readTable(sources, name)) {
            (*buffs)[dutyFromName(str(row, "AvatarTag"))][u32(row, "Level")] =
                u32(row, "MazeBuffID");
        }
    }

    loaded_ = !groups_.empty() && !maps_.empty() && rules_.deploymentsPerAvatar != 0 &&
              rules_.avatarsPerEnhance != 0;
    if (!loaded_) {
        logging::warn("data", "ChallengeHoriz tables missing, the mode is off");
        return false;
    }
    logging::debug("data", "ChallengeHoriz: {} group(s), {} map(s), {} stage(s)", groups_.size(),
                   maps_.size(), stages_.size());
    return true;
}
}

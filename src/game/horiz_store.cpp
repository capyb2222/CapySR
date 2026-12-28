#include "game/horiz_store.h"

#include <utility>

#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace game {
namespace {
const json& child(const json& j, const char* key) {
    static const json kNone;
    auto it = j.is_object() ? j.find(key) : j.end();
    return it == j.end() ? kNone : *it;
}

uint32_t u32(const json& j, const char* key) {
    const json& value = child(j, key);
    return value.is_number_unsigned() ? value.get<uint32_t>() : 0;
}

bool flag(const json& j, const char* key) {
    const json& value = child(j, key);
    return value.is_boolean() && value.get<bool>();
}

std::vector<uint32_t> ids(const json& j, const char* key) {
    std::vector<uint32_t> out;
    for (const json& entry : child(j, key)) {
        if (entry.is_number_unsigned()) out.push_back(entry.get<uint32_t>());
    }
    return out;
}

json gearJson(const HorizFighter& fighter) {
    json relics = json::array();
    for (const Relic& relic : fighter.relics) {
        json affixes = json::array();
        for (const SubAffix& affix : relic.subAffixes) {
            affixes.push_back({{"id", affix.id}, {"count", affix.count}, {"step", affix.step}});
        }
        relics.push_back({{"id", relic.relicId},
                          {"uid", relic.internalUid},
                          {"level", relic.level},
                          {"main_affix", relic.mainAffixId},
                          {"sub_affixes", affixes}});
    }
    json gear{{"relics", relics}};
    if (fighter.lightcone) {
        gear["lightcone"] = {{"id", fighter.lightcone->itemId},
                             {"uid", fighter.lightcone->internalUid},
                             {"level", fighter.lightcone->level},
                             {"promotion", fighter.lightcone->promotion},
                             {"rank", fighter.lightcone->rank}};
    }
    return gear;
}

void readGear(const json& gear, HorizFighter& fighter) {
    for (const json& entry : child(gear, "relics")) {
        Relic relic;
        relic.relicId = u32(entry, "id");
        relic.internalUid = u32(entry, "uid");
        relic.level = u32(entry, "level");
        relic.mainAffixId = u32(entry, "main_affix");
        relic.equipAvatar = fighter.avatarId;
        for (const json& affix : child(entry, "sub_affixes")) {
            relic.subAffixes.push_back({u32(affix, "id"), u32(affix, "count"), u32(affix, "step")});
        }
        fighter.relics.push_back(std::move(relic));
    }
    const json& saved = child(gear, "lightcone");
    if (!saved.is_object()) return;
    Lightcone& lightcone = fighter.lightcone.emplace();
    lightcone.itemId = u32(saved, "id");
    lightcone.internalUid = u32(saved, "uid");
    lightcone.level = u32(saved, "level");
    lightcone.promotion = u32(saved, "promotion");
    lightcone.rank = u32(saved, "rank");
    lightcone.equipAvatar = fighter.avatarId;
}

json recordsJson(const HorizRecords& records) {
    json out = json::array();
    for (const auto& [nodeId, record] : records) {
        json team = json::array();
        for (const HorizFighter& fighter : record.team) {
            team.push_back({{"avatar", fighter.avatarId},
                            {"level", fighter.level},
                            {"skin", fighter.skinId},
                            {"enhance", fighter.enhanceLevel},
                            {"gear", gearJson(fighter)}});
        }
        out.push_back({{"node", nodeId},
                       {"team", team},
                       {"regular", record.regularProgress},
                       {"regular_met", record.regularMet},
                       {"color", record.colorProgress},
                       {"color_met", record.colorMet},
                       {"enhanced", record.enhancedAvatar}});
    }
    return out;
}

HorizRecords readRecords(const json& saved) {
    HorizRecords out;
    for (const json& entry : saved) {
        HorizRecord record;
        for (const json& member : child(entry, "team")) {
            HorizFighter fighter;
            fighter.avatarId = u32(member, "avatar");
            fighter.level = u32(member, "level");
            fighter.skinId = u32(member, "skin");
            fighter.enhanceLevel = u32(member, "enhance");
            readGear(child(member, "gear"), fighter);
            if (fighter.avatarId != 0) record.team.push_back(std::move(fighter));
        }
        uint32_t nodeId = u32(entry, "node");
        if (nodeId == 0 || record.team.empty()) continue;
        record.regularProgress = u32(entry, "regular");
        record.regularMet = flag(entry, "regular_met");
        record.colorProgress = u32(entry, "color");
        record.colorMet = flag(entry, "color_met");
        record.enhancedAvatar = u32(entry, "enhanced");
        out[nodeId] = std::move(record);
    }
    return out;
}

json runJson(const HorizRun& run) {
    json plans = json::array();
    for (const auto& [nodeId, team] : run.plans) {
        plans.push_back({{"node", nodeId}, {"team", team}});
    }
    return {{"group", run.groupId},
            {"map", run.mapId},
            {"roster", run.roster},
            {"start_enhances", run.startEnhances},
            {"plans", plans},
            {"records", recordsJson(run.records)},
            {"candidates", run.candidates},
            {"refreshes_used", run.refreshesUsed},
            {"start_best", {{"regular", run.startBest.regular}, {"color", run.startBest.color}}}};
}

void readRun(const json& saved, HorizRun& run) {
    if (!saved.is_object()) return;
    run.groupId = u32(saved, "group");
    run.mapId = u32(saved, "map");
    run.roster = ids(saved, "roster");
    run.startEnhances = ids(saved, "start_enhances");
    for (const json& entry : child(saved, "plans")) {
        if (uint32_t nodeId = u32(entry, "node"); nodeId != 0) {
            run.plans[nodeId] = ids(entry, "team");
        }
    }
    run.records = readRecords(child(saved, "records"));
    run.candidates = ids(saved, "candidates");
    run.refreshesUsed = u32(saved, "refreshes_used");
    run.startBest = {u32(child(saved, "start_best"), "regular"),
                     u32(child(saved, "start_best"), "color")};
    run.active = run.groupId != 0 && run.mapId != 0 && !run.roster.empty();
}
}

void readHorizProgress(const json& saved, HorizProgress& progress) {
    readRun(child(saved, "run"), progress.run);
    const json& last = child(saved, "last");
    progress.lastGroupId = u32(last, "group");
    progress.lastMapId = u32(last, "map");
    progress.lastRoster = ids(last, "roster");

    for (const json& entry : child(saved, "groups")) {
        uint32_t groupId = u32(entry, "id");
        if (groupId == 0) continue;
        HorizGroupHistory& history = progress.groups[groupId];
        for (uint32_t stars : ids(entry, "taken_regular")) history.takenRegular.insert(stars);
        for (uint32_t stars : ids(entry, "taken_color")) history.takenColor.insert(stars);
        for (const json& map : child(entry, "maps")) {
            uint32_t mapId = u32(map, "id");
            if (mapId != 0) {
                history.maps[mapId] = {u32(map, "times"), readRecords(child(map, "records"))};
            }
        }
    }
}

json horizProgressJson(const HorizProgress& progress) {
    json groups = json::array();
    for (const auto& [groupId, history] : progress.groups) {
        json maps = json::array();
        for (const auto& [mapId, map] : history.maps) {
            maps.push_back(
                {{"id", mapId}, {"times", map.times}, {"records", recordsJson(map.records)}});
        }
        groups.push_back({{"id", groupId},
                          {"taken_regular", history.takenRegular},
                          {"taken_color", history.takenColor},
                          {"maps", maps}});
    }
    json out{{"last",
              {{"group", progress.lastGroupId},
               {"map", progress.lastMapId},
               {"roster", progress.lastRoster}}},
             {"groups", groups}};
    if (progress.run.active) out["run"] = runJson(progress.run);
    return out;
}
}

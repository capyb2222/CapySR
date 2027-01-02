#include "game/roster.h"

#include <algorithm>
#include <mutex>

#include "data/excel.h"

namespace game {
namespace {
constexpr uint64_t kFirstMetTimestamp = 1712924677;
constexpr const char* kSkillIndexKey = "SkillIndex";
constexpr const char* kFinishedRoomsKey = "FinishRoomNum";
constexpr const char* kParamKeyPrefix = "#ADF_";

uint32_t relicSlot(uint32_t relicId) { return relicId % 10; }

std::vector<uint32_t> exRanksOf(uint32_t avatarId) {
    const data::Tables& tables = data::Tables::get();
    const std::vector<uint32_t>* ranks = tables.exRanks(avatarId);
    if (ranks == nullptr) ranks = tables.exRanks(tables.baseAvatarId(avatarId));
    return ranks != nullptr ? *ranks : std::vector<uint32_t>{};
}

std::vector<proto::AvatarSkillTree> tracesOf(uint32_t avatarId, uint32_t enhancedId,
                                             const std::map<uint32_t, uint32_t>* levels) {
    std::vector<proto::AvatarSkillTree> out;
    const std::vector<data::SkillTreePoint>* tree = data::Tables::get().skillTree(avatarId);
    auto add = [&](uint32_t pointId, uint32_t level) {
        proto::AvatarSkillTree node;
        node.point_id = pointId;
        node.level = level;
        out.push_back(node);
    };
    if (levels == nullptr) {
        if (tree == nullptr) return out;
        for (const data::SkillTreePoint& point : *tree) {
            if (point.enhancedId == enhancedId) add(point.pointId, point.maxLevel);
        }
        return out;
    }
    for (const auto& [pointId, level] : *levels) {
        uint32_t wanted = pointId;
        if (tree != nullptr) {
            auto saved = std::find_if(tree->begin(), tree->end(),
                                      [&](const data::SkillTreePoint& p) { return p.pointId == pointId; });
            if (saved != tree->end() && saved->enhancedId != enhancedId) {
                auto twin = std::find_if(tree->begin(), tree->end(), [&](const data::SkillTreePoint& p) {
                    return p.enhancedId == enhancedId && p.anchorType == saved->anchorType;
                });
                if (twin == tree->end() || levels->contains(twin->pointId)) continue;
                wanted = twin->pointId;
            }
        }
        add(wanted, level);
    }
    return out;
}

void setSavedEnergy(proto::SpBarInfo& bar, const Avatar& saved) {
    const data::AvatarInfo* info = data::Tables::get().avatar(saved.avatarId);
    bar.max_sp = info != nullptr && info->usesEnergy ? info->spNeed : saved.spMax * 100;
    bar.cur_sp = std::min(saved.spValue * 100, bar.max_sp);
}

void addAbilityValues(proto::BattleBuff& buff) {
    const std::vector<double>* params = data::Tables::get().abilityBuffParams(buff.id);
    if (params == nullptr) return;
    buff.dynamic_values[kFinishedRoomsKey] = 0.0f;
    for (size_t i = 0; i < params->size(); ++i) {
        buff.dynamic_values[kParamKeyPrefix + std::to_string(i + 1)] = static_cast<float>((*params)[i]);
    }
}
}

uint32_t relicUniqueId(uint32_t internalUid) { return internalUid + 1; }

uint32_t equipmentUniqueId(uint32_t internalUid) {
    return kEquipmentUidBase + internalUid + 1;
}

uint32_t relicInternalUid(uint32_t uniqueId) { return uniqueId == 0 ? 0 : uniqueId - 1; }

uint32_t equipmentInternalUid(uint32_t uniqueId) {
    return uniqueId <= kEquipmentUidBase ? 0 : uniqueId - kEquipmentUidBase - 1;
}

proto::AvatarType avatarTypeOf(uint32_t avatarId) {
    return data::Tables::get().isTrialAvatar(avatarId) ? proto::AvatarType::AvatarType_AvatarTrialType
                                                       : proto::AvatarType::AvatarType_AvatarFormalType;
}

Roster::Roster(std::shared_ptr<const SrToolsData> data, uint32_t mainCharacter, uint32_t marchType,
               uint32_t worldLevel, std::map<uint32_t, uint32_t> skins)
    : data_(std::move(data)),
      mainCharacter_(mainCharacter),
      marchType_(marchType),
      worldLevel_(worldLevel),
      skins_(std::move(skins)) {}

uint32_t Roster::skinOf(uint32_t avatarId) const {
    auto it = skins_.find(avatarId);
    if (it == skins_.end()) it = skins_.find(data::Tables::get().baseAvatarId(avatarId));
    return it == skins_.end() ? 0 : it->second;
}

const std::vector<uint32_t>& Roster::baseAvatarIds() {
    static std::vector<uint32_t> ids;
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    if (!ids.empty()) return ids;

    const data::Tables& tables = data::Tables::get();
    for (const auto& [id, info] : tables.avatars()) {
        (void)info;
        uint32_t base = tables.baseAvatarId(id);
        if (base < 1001 || (base > 1999 && base != 8001)) continue;
        if (std::find(ids.begin(), ids.end(), base) == ids.end()) ids.push_back(base);
    }
    std::sort(ids.begin(), ids.end());
    auto pull = [](std::vector<uint32_t>& v, uint32_t id, size_t to) {
        auto it = std::find(v.begin(), v.end(), id);
        if (it == v.end() || static_cast<size_t>(it - v.begin()) == to) return;
        v.erase(it);
        v.insert(v.begin() + static_cast<long>(std::min(to, v.size())), id);
    };
    pull(ids, 8001, 0);
    pull(ids, 1001, 1);
    return ids;
}

uint32_t Roster::resolvePath(uint32_t baseId) const {
    if (baseId == 8001) return mainCharacter_ != 0 ? mainCharacter_ : 8001;
    if (baseId == 1001) return marchType_ != 0 ? marchType_ : 1001;
    if (const data::TrialAvatarInfo* info = trial(baseId)) return info->avatarId;
    return baseId;
}

const data::TrialAvatarInfo* Roster::trial(uint32_t avatarId) const {
    return data::Tables::get().trialAvatar(avatarId, worldLevel_);
}

const Avatar* Roster::find(uint32_t avatarId) const {
    auto it = data_->avatars.find(avatarId);
    return it == data_->avatars.end() ? nullptr : &it->second;
}

const Lightcone* Roster::lightconeOf(uint32_t avatarId) const {
    for (const Lightcone& lc : data_->lightcones) {
        if (lc.equipAvatar == avatarId) return &lc;
    }
    return nullptr;
}

std::vector<const Relic*> Roster::relicsOf(uint32_t avatarId) const {
    std::vector<const Relic*> out;
    if (avatarId == 0) return out;
    for (const Relic& relic : data_->relics) {
        if (relic.equipAvatar == avatarId) out.push_back(&relic);
    }
    return out;
}

proto::Avatar Roster::toAvatar(uint32_t baseId) const {
    const data::Tables& tables = data::Tables::get();
    proto::Avatar out;
    out.base_avatar_id = baseId;
    out.first_met_time_stamp = kFirstMetTimestamp;
    uint32_t pathId = resolvePath(baseId);
    out.cur_multi_path_avatar_type = tables.multiPathVariants(baseId) != nullptr ? pathId : baseId;

    const Avatar* src = find(pathId);
    if (src != nullptr) {
        out.level = src->level;
        out.promotion = src->promotion;
    } else {
        out.level = kDefaultAvatarLevel;
        out.promotion = 6;
    }
    if (const Lightcone* lc = lightconeOf(pathId)) {
        out.equipment_unique_id = equipmentUniqueId(lc->internalUid);
    }
    for (uint32_t step = 1; step <= out.promotion; ++step) {
        out.has_taken_promotion_reward_list.push_back(step);
    }
    return out;
}

proto::AvatarPathData Roster::toPathData(const Avatar& avatar) const {
    proto::AvatarPathData out;
    out.avatar_id = avatar.avatarId;
    out.rank = avatar.rank;
    out.unk_enhanced_id = avatar.enhancedId;
    out.ex_rank_id_list = exRanksOf(avatar.avatarId);
    out.dressed_skin_id = skinOf(avatar.avatarId);
    if (const Lightcone* lc = lightconeOf(avatar.avatarId)) {
        out.path_equipment_id = equipmentUniqueId(lc->internalUid);
    }
    for (const auto& [anchor, level] : avatar.skillsByAnchor) {
        proto::AvatarPathSkillTree point;
        point.point_id = anchor;
        point.level = level;
        out.avatar_path_skill_tree.push_back(point);
    }
    for (const Relic* relic : relicsOf(avatar.avatarId)) {
        proto::EquipRelic equip;
        equip.type = relicSlot(relic->relicId);
        equip.relic_unique_id = relicUniqueId(relic->internalUid);
        out.equip_relic_list.push_back(equip);
    }
    return out;
}

proto::LineupAvatar Roster::toLineupAvatar(uint32_t baseId, uint32_t slot) const {
    proto::LineupAvatar out;
    out.id = baseId;
    out.slot = slot;
    out.hp = kFullHp;
    out.satiety = 100;
    out.avatar_type = avatarTypeOf(baseId);

    uint32_t pathId = resolvePath(baseId);
    const Avatar* src = trial(baseId) == nullptr ? find(pathId) : nullptr;
    auto& bar = out.sp_bar.emplace();
    if (src != nullptr) {
        setSavedEnergy(bar, *src);
    } else if (const data::AvatarInfo* info = data::Tables::get().avatar(pathId)) {
        bar.cur_sp = info->spNeed / 2;
        bar.max_sp = info->spNeed;
    } else {
        bar.cur_sp = kFullHp / 2;
        bar.max_sp = kFullHp;
    }
    return out;
}

proto::Equipment Roster::toEquipment(const Lightcone& lightcone) const {
    proto::Equipment out;
    out.unique_id = equipmentUniqueId(lightcone.internalUid);
    out.tid = lightcone.itemId;
    out.level = lightcone.level;
    out.promotion = lightcone.promotion;
    out.rank = lightcone.rank;
    out.dress_avatar_id = lightcone.equipAvatar;
    return out;
}

proto::Relic Roster::toRelic(const Relic& relic) const {
    proto::Relic out;
    out.unique_id = relicUniqueId(relic.internalUid);
    out.tid = relic.relicId;
    out.level = relic.level;
    out.main_affix_id = relic.mainAffixId;
    out.dress_avatar_id = relic.equipAvatar;
    for (const SubAffix& affix : relic.subAffixes) {
        proto::RelicAffix sub;
        sub.affix_id = affix.id;
        sub.cnt = affix.count;
        sub.step = affix.step;
        out.sub_affix_list.push_back(sub);
    }
    return out;
}

proto::BattleAvatar Roster::toBattleAvatar(uint32_t baseId, uint32_t index,
                                           std::vector<proto::BattleBuff>& buffs) const {
    const data::Tables& tables = data::Tables::get();
    uint32_t pathId = resolvePath(baseId);
    const data::AvatarInfo* info = tables.avatar(pathId);
    const data::TrialAvatarInfo* trial = this->trial(baseId);
    const Avatar* src = trial == nullptr ? find(pathId) : nullptr;

    proto::BattleAvatar out;
    out.index = index;
    out.id = trial != nullptr ? trial->id : pathId;
    out.avatar_type = avatarTypeOf(baseId);
    out.hp = kFullHp;
    out.world_level = worldLevel_;
    out.level = src != nullptr ? src->level : kDefaultAvatarLevel;
    out.promotion = src != nullptr ? src->promotion : (info != nullptr ? info->maxPromotion : 6);
    out.rank = src != nullptr ? src->rank : (info != nullptr ? info->maxRank : 6);
    out.enhanced_id = src != nullptr ? src->enhancedId : 0;
    if (trial != nullptr) {
        out.level = trial->level;
        out.promotion = trial->promotion;
        out.rank = trial->rank;
        out.enhanced_id = trial->enhancedId;
    }
    out.ex_rank_id_list = trial != nullptr ? trial->exRankIds : exRanksOf(pathId);

    auto& bar = out.sp_bar.emplace();
    if (src != nullptr) {
        setSavedEnergy(bar, *src);
    } else {
        bar.max_sp = info != nullptr ? info->spNeed : kFullHp;
        bar.cur_sp = bar.max_sp / 2;
    }

    out.skilltree_list = tracesOf(pathId, out.enhanced_id,
                                  src != nullptr && !src->skills.empty() ? &src->skills : nullptr);

    if (trial != nullptr) {
        proto::BattleEquipment equipment;
        equipment.id = trial->equipmentId;
        equipment.level = trial->equipmentLevel;
        equipment.promotion = trial->equipmentPromotion;
        equipment.rank = trial->equipmentRank;
        if (equipment.id != 0) out.equipment_list.push_back(equipment);
    } else if (const Lightcone* lc = lightconeOf(pathId)) {
        proto::BattleEquipment equipment;
        equipment.id = lc->itemId;
        equipment.level = lc->level;
        equipment.promotion = lc->promotion;
        equipment.rank = lc->rank;
        out.equipment_list.push_back(equipment);
    }
    for (const Relic* relic : relicsOf(trial == nullptr ? pathId : 0)) {
        proto::BattleRelic battleRelic;
        battleRelic.id = relic->relicId;
        battleRelic.unique_id = relicUniqueId(relic->internalUid);
        battleRelic.level = relic->level;
        battleRelic.main_affix_id = relic->mainAffixId;
        for (const SubAffix& affix : relic->subAffixes) {
            proto::RelicAffix sub;
            sub.affix_id = affix.id;
            sub.cnt = affix.count;
            sub.step = affix.step;
            battleRelic.sub_affix_list.push_back(sub);
        }
        out.relic_list.push_back(std::move(battleRelic));
    }

    std::vector<uint32_t> techniques;
    uint32_t skillIndex = info != nullptr ? info->techniqueSkillIndex : 2;
    if (src != nullptr) {
        techniques = src->techniques;
    } else if (info != nullptr && !info->techniqueBuffs.empty()) {
        techniques = info->techniqueBuffs;
    } else if (tables.knowsAvatarBuff(pathId * 100 + 1)) {
        techniques.push_back(pathId * 100 + 1);
    }
    for (uint32_t buffId : techniques) {
        if (buffId == 0) continue;
        proto::BattleBuff buff;
        buff.id = buffId;
        buff.level = 1;
        buff.owner_index = index;
        buff.wave_flag = 0xFFFFFFFFu;
        buff.dynamic_values[kSkillIndexKey] = static_cast<float>(skillIndex);
        addAbilityValues(buff);
        buffs.push_back(std::move(buff));
    }
    return out;
}
}

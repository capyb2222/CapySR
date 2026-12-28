#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <vector>

#include "game/srtools.h"
#include "proto/gen/protos.h"

namespace data {
struct TrialAvatarInfo;
}

namespace game {
constexpr uint32_t kEquipmentUidBase = 3000;

constexpr uint32_t kFullHp = 10000;
constexpr uint32_t kDefaultAvatarLevel = 80;

uint32_t relicUniqueId(uint32_t internalUid);
uint32_t equipmentUniqueId(uint32_t internalUid);
uint32_t relicInternalUid(uint32_t uniqueId);
uint32_t equipmentInternalUid(uint32_t uniqueId);

proto::AvatarType avatarTypeOf(uint32_t avatarId);

class Roster {
public:
    Roster(std::shared_ptr<const SrToolsData> data, uint32_t mainCharacter, uint32_t marchType,
           uint32_t worldLevel, std::map<uint32_t, uint32_t> skins = {});

    const SrToolsData& data() const { return *data_; }

    static const std::vector<uint32_t>& baseAvatarIds();

    uint32_t resolvePath(uint32_t baseId) const;
    const data::TrialAvatarInfo* trial(uint32_t avatarId) const;

    const Avatar* find(uint32_t avatarId) const;
    const Lightcone* lightconeOf(uint32_t avatarId) const;
    std::vector<const Relic*> relicsOf(uint32_t avatarId) const;

    proto::Avatar toAvatar(uint32_t baseId) const;
    proto::AvatarPathData toPathData(const Avatar& avatar) const;
    proto::LineupAvatar toLineupAvatar(uint32_t baseId, uint32_t slot) const;
    proto::BattleAvatar toBattleAvatar(uint32_t baseId, uint32_t index,
                                       std::vector<proto::BattleBuff>& buffs) const;

    proto::Equipment toEquipment(const Lightcone& lightcone) const;
    proto::Relic toRelic(const Relic& relic) const;

    uint32_t mainCharacter() const { return mainCharacter_; }
    uint32_t marchType() const { return marchType_; }
    uint32_t skinOf(uint32_t avatarId) const;

private:
    std::shared_ptr<const SrToolsData> data_;
    uint32_t mainCharacter_;
    uint32_t marchType_;
    uint32_t worldLevel_;
    std::map<uint32_t, uint32_t> skins_;
};
}

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "data/excel.h"
#include "proto/gen/protos.h"

namespace game {
class Player;

struct Position {
    int32_t x = 42548;
    int32_t y = 3716;
    int32_t z = -38422;
    int32_t rotY = 325717;
};

struct SceneLocation {
    uint32_t planeId = 20101;
    uint32_t floorId = 20101001;
    uint32_t entryId = 2010101;
};

enum class EntityKind : uint8_t { Actor, Npc, Monster, Prop, Summon };

constexpr uint32_t kPropEntityIdBase = 1000;
constexpr uint32_t kNpcEntityIdBase = 20000;
constexpr uint32_t kMonsterEntityIdBase = 30000;
constexpr uint32_t kSummonEntityIdBase = 40000;

struct SceneEntity {
    uint32_t entityId = 0;
    uint32_t instId = 0;
    uint32_t groupId = 0;
    EntityKind kind = EntityKind::Prop;
    uint32_t configId = 0;
    uint32_t eventId = 0;
    uint32_t stageId = 0;
    uint32_t avatarId = 0;
    uint32_t state = 0;
    uint32_t attachEntityId = 0;
    uint32_t casterEntityId = 0;
    uint64_t expiresMs = 0;
    std::vector<uint32_t> casterBuffs;
    std::map<std::string, std::vector<uint32_t>> caught;
};

struct SceneBuff {
    uint32_t entityId = 0;
    uint32_t buffId = 0;
    uint32_t level = 1;
    uint32_t ownerAvatarId = 0;
    float lifeTime = -1.0f;
    uint64_t addedMs = 0;
    uint32_t summonEntityId = 0;
};

class SceneState {
public:
    void reset();
    void add(const SceneEntity& entity);
    void remove(uint32_t entityId);
    void removeKind(EntityKind kind);

    const SceneEntity* find(uint32_t entityId) const;
    SceneEntity* find(uint32_t entityId);
    const std::vector<SceneEntity>& entities() const { return entities_; }

    void addBuff(const SceneBuff& buff);
    bool hasBuff(uint32_t entityId, uint32_t buffId) const;
    bool removeBuff(uint32_t entityId, uint32_t buffId);
    std::vector<SceneBuff> takeBuffs();
    const std::vector<SceneBuff>& buffs() const { return buffs_; }

    bool hasPaid(uint32_t castId) const { return castId != 0 && castId == paidCast_; }
    void setPaid(uint32_t castId) { paidCast_ = castId; }

    const Position& spawn() const { return spawn_; }
    void setSpawn(const Position& at) { spawn_ = at; }

    uint32_t nextPropEntityId() { return ++propCursor_; }
    uint32_t nextNpcEntityId() { return ++npcCursor_; }
    uint32_t nextMonsterEntityId() { return ++monsterCursor_; }
    uint32_t nextSummonEntityId() { return ++summonCursor_; }

private:
    std::vector<SceneEntity> entities_;
    std::vector<SceneBuff> buffs_;
    Position spawn_;
    uint32_t paidCast_ = 0;
    uint32_t propCursor_ = kPropEntityIdBase;
    uint32_t npcCursor_ = kNpcEntityIdBase;
    uint32_t monsterCursor_ = kMonsterEntityIdBase;
    uint32_t summonCursor_ = kSummonEntityIdBase;
};

proto::MotionInfo toMotion(const Position& position);

struct ChallengeArena {
    uint32_t mazeGroupId = 0;
    const std::vector<data::ChallengeMonster>* monsters = nullptr;
    const std::vector<uint32_t>* party = nullptr;
};

namespace scene {
bool load(Player& player, uint32_t entryId, uint32_t teleportId, bool commit,
          proto::SceneInfo& out, const ChallengeArena* arena = nullptr);

proto::LineupInfo lineupInfo(const Player& player, uint32_t index);
proto::LineupInfo lineupInfo(const Player& player);
proto::LineupInfo activeLineup(const Player& player);
uint32_t activeLeader(const Player& player);
void setActiveLeader(Player& player, uint32_t slot);
void spendMp(Player& player, uint32_t points);
proto::SceneMapInfo mapInfo(const Player& player, uint32_t floorId);

proto::SceneEntityGroupInfo actorGroup(Player& player, const Position& at);
proto::SceneEntityGroupInfo actorGroup(Player& player, const Position& at,
                                       const std::vector<uint32_t>& members);
}
}

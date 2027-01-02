#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace data {
uint32_t attackBuffForElement(const std::string& damageType);

struct AvatarInfo {
    uint32_t id = 0;
    std::string damageType;
    std::string baseType;
    uint32_t spNeed = 10000;
    bool usesEnergy = false;
    uint32_t maxPromotion = 6;
    uint32_t maxRank = 6;
    uint32_t rarity = 0;
    uint32_t enhancedId = 0;
    uint32_t attackBuffId = 0;
    std::vector<uint32_t> techniqueBuffs;
    uint32_t techniqueSkillIndex = 2;
};

struct LightconeInfo {
    uint32_t id = 0;
    uint32_t rarity = 0;
};

enum class GachaType { Normal, AvatarUp, WeaponUp };

struct GachaPool {
    uint32_t id = 0;
    GachaType type = GachaType::Normal;
    uint32_t featured = 0;
    uint32_t upChance = 0;
};

struct SkillTreePoint {
    uint32_t pointId = 0;
    uint32_t avatarId = 0;
    uint32_t level = 1;
    uint32_t maxLevel = 1;
    uint32_t anchorType = 0;
    uint32_t enhancedId = 0;
    bool defaultUnlock = false;
};

struct StageInfo {
    uint32_t id = 0;
    uint32_t level = 1;
    uint32_t eliteGroup = 0;
    uint32_t hardLevelGroup = 1;
    std::vector<std::vector<uint32_t>> waves;
};

struct MonsterInfo {
    uint32_t id = 0;
    uint32_t templateId = 0;
    uint32_t eliteGroup = 0;
    uint32_t hardLevelGroup = 1;
};

struct PlaneInfo {
    uint32_t planeId = 0;
    uint32_t worldId = 0;
    uint32_t planeType = 0;
    uint32_t startFloorId = 0;
    std::vector<uint32_t> floorIds;
};

struct EntranceInfo {
    uint32_t id = 0;
    uint32_t planeId = 0;
    uint32_t floorId = 0;
    uint32_t startGroupId = 0;
    uint32_t startAnchorId = 0;
};

struct MultiPathInfo {
    uint32_t avatarId = 0;
    uint32_t baseAvatarId = 0;
    std::string gender;
};

struct CocoonInfo {
    uint32_t id = 0;
    uint32_t worldLevel = 0;
    uint32_t propId = 0;
    uint32_t staminaCost = 0;
    uint32_t mappingInfoId = 0;
    std::vector<uint32_t> stageIds;
};

struct FarmElementInfo {
    uint32_t id = 0;
    uint32_t worldLevel = 0;
    uint32_t stageId = 0;
    uint32_t staminaCost = 0;
    uint32_t mappingInfoId = 0;
};

struct ItemStack {
    uint32_t id = 0;
    uint32_t num = 0;
};

struct ItemInfo {
    uint32_t id = 0;
    std::string mainType;
    std::string subType;
    uint32_t rarity = 0;
    uint32_t purposeType = 0;
    uint32_t pileLimit = 0;
};

struct MappingInfo {
    uint32_t id = 0;
    uint32_t worldLevel = 0;
    uint32_t farmType = 0;
    std::vector<ItemStack> display;
};

struct RewardInfo {
    uint32_t id = 0;
    uint32_t hcoin = 0;
    std::vector<ItemStack> items;
};

enum class GoodsRefresh { Never, Daily, Weekly, Monthly };

struct GoodsInfo {
    uint32_t id = 0;
    uint32_t shopId = 0;
    uint32_t itemId = 0;
    uint32_t itemCount = 1;
    std::vector<ItemStack> cost;
    uint32_t limitTimes = 0;
    GoodsRefresh refresh = GoodsRefresh::Never;
};

struct ShopInfo {
    uint32_t id = 0;
    uint32_t type = 0;
    std::vector<uint32_t> goods;
};

struct MusicInfo {
    uint32_t id = 0;
    uint32_t groupId = 0;
};

struct RelicSetPiece {
    uint32_t setId = 0;
    uint32_t type = 0;
};

struct MessageGroupInfo {
    uint32_t id = 0;
    std::vector<uint32_t> sections;
};

struct ChallengeRewardLine {
    uint32_t stars = 0;
    uint32_t rewardId = 0;
};

struct StaminaRules {
    uint32_t max = 300;
    uint32_t recoverSeconds = 360;
    uint32_t reserveMax = 2400;
    uint32_t reserveRecoverSeconds = 1080;
};

struct StandardGacha {
    uint32_t gachaId = 1001;
    uint32_t ceilingNum = 0;
    std::vector<uint32_t> ceilingAvatars;
};

enum class ChallengeKind { Memory, Story, Boss };

struct ChallengeMonster {
    uint32_t configId = 0;
    uint32_t npcMonsterId = 0;
    uint32_t eventId = 0;
};

struct ChallengeStage {
    uint32_t mazeGroupId = 0;
    std::vector<ChallengeMonster> monsters;
};

struct ChallengeInfo {
    uint32_t id = 0;
    uint32_t groupId = 0;
    ChallengeKind kind = ChallengeKind::Memory;
    uint32_t floor = 0;
    uint32_t stageNum = 1;
    uint32_t mapEntranceId = 0;
    uint32_t mapEntranceId2 = 0;
    uint32_t mazeBuffId = 0;
    uint32_t roundLimit = 0;
    std::vector<uint32_t> targetIds;
    std::vector<uint32_t> battleTargetIds;
    ChallengeStage stages[2];
};

struct ChallengeTierceInfo {
    uint32_t id = 0;
    uint32_t preChallengeId = 0;
    uint32_t mapEntranceId = 0;
    uint32_t mazeGroupId = 0;
    uint32_t roundLimit = 0;
    std::vector<uint32_t> targetIds;
    std::vector<ChallengeMonster> monsters;
};

struct ChallengeTarget {
    uint32_t id = 0;
    enum class Kind { RoundsLeft, DeadAvatar, TotalScore } kind = Kind::RoundsLeft;
    uint32_t param = 0;
};

struct ChallengeGroupInfo {
    uint32_t id = 0;
    uint32_t rewardLineGroupId = 0;
    ChallengeKind kind = ChallengeKind::Memory;
};

constexpr uint32_t kPeakMarkerId = 200001;

struct PeakInfo {
    uint32_t id = 0;
    uint32_t groupId = 0;
    uint32_t mapEntranceId = 0;
    uint32_t mazeGroupId = 0;
    uint32_t npcMonsterId = 0;
    uint32_t eventId = 0;
    std::vector<uint32_t> targetIds;
    std::vector<uint32_t> tagBuffs;
    std::vector<ChallengeMonster> monsters;
    bool boss = false;
    std::vector<uint32_t> bossBuffs;
    uint32_t hardTarget = 0;
    uint32_t hardEventId = 0;
    std::vector<uint32_t> hardTagBuffs;
    std::vector<ChallengeMonster> hardMonsters;
};

struct PeakGroupInfo {
    uint32_t id = 0;
    std::vector<uint32_t> mobIds;
    uint32_t bossId = 0;
    uint32_t rewardGroupId = 0;
};

struct BattleTargetInfo {
    enum class Compare { AtMost, Below, AtLeast };

    uint32_t id = 0;
    uint32_t param = 0;
    bool countsDeaths = false;
    Compare compare = Compare::AtMost;

    bool met(uint32_t progress) const;
};

struct TrialAvatarInfo {
    uint32_t id = 0;
    uint32_t avatarId = 0;
    uint32_t level = 1;
    uint32_t promotion = 0;
    uint32_t rank = 0;
    uint32_t enhancedId = 0;
    std::vector<uint32_t> exRankIds;
    uint32_t equipmentId = 0;
    uint32_t equipmentLevel = 0;
    uint32_t equipmentPromotion = 0;
    uint32_t equipmentRank = 0;
};

struct TechniqueBuff {
    uint32_t id = 0;
    float lifeTime = -1.0f;
};

struct TechniqueSummon {
    uint32_t buffId = 0;
    uint32_t followsBuffId = 0;
    uint32_t unitId = 0;
    float lifeTime = -1.0f;
    bool attached = false;
};

struct TechniqueInfo {
    std::vector<TechniqueBuff> cast;
    std::vector<TechniqueSummon> summons;
    std::vector<uint32_t> attackClears;
    uint32_t cost = 1;
    bool startsBattle = true;
    bool toggles = false;
    bool defeatsNormals = false;
    bool paysOnHit = false;
    std::vector<std::string> endedBy;
    std::vector<TechniqueBuff> onHit;
};

enum class TriggerOp : uint8_t { AddBuff, RemoveBuff, RefreshBuff, HitProp };

struct TriggerTask {
    TriggerOp op = TriggerOp::AddBuff;
    uint32_t buffId = 0;
    float lifeTime = -1.0f;
    bool normalOnly = false;
};

struct SummonTrigger {
    std::vector<TriggerTask> enter;
    std::vector<TriggerTask> exit;
};

struct SummonUnitInfo {
    bool attachToCaster = false;
    std::string uniqueGroup;
    std::map<std::string, SummonTrigger> triggers;
};

uint32_t planeTypeFromName(const std::string& name);

uint32_t propStateFromName(const std::string& name);

struct InteractInfo {
    uint32_t id = 0;
    uint32_t srcState = 0;
    uint32_t targetState = 0;
    bool anySource = false;
};

class Tables {
public:
    static Tables& get();

    bool load(const std::vector<std::string>& sources);
    bool loaded() const { return loaded_; }
    bool loadTechniques(const std::string& path);

    const AvatarInfo* avatar(uint32_t id) const;
    const StageInfo* stage(uint32_t id) const;
    const MonsterInfo* monster(uint32_t id) const;
    const PlaneInfo* plane(uint32_t id) const;
    const EntranceInfo* entrance(uint32_t id) const;
    const CocoonInfo* cocoon(uint32_t id, uint32_t worldLevel) const;
    const std::string* monsterRank(uint32_t templateId) const;
    const MultiPathInfo* multiPath(uint32_t avatarId) const;
    const InteractInfo* interact(uint32_t interactId) const;

    uint32_t baseAvatarId(uint32_t avatarId) const;
    const std::vector<uint32_t>* multiPathVariants(uint32_t baseAvatarId) const;

    const std::vector<SkillTreePoint>* skillTree(uint32_t avatarId) const;

    uint32_t stageForEvent(uint32_t eventId, uint32_t worldLevel) const;

    uint32_t farmElementStage(uint32_t idOrStage, uint32_t worldLevel) const;
    const FarmElementInfo* farmElement(uint32_t stageId) const;

    const ItemInfo* item(uint32_t id) const;
    const MappingInfo* mappingInfo(uint32_t id, uint32_t worldLevel) const;
    const RewardInfo* reward(uint32_t id) const;
    const StaminaRules& staminaRules() const { return staminaRules_; }
    const std::vector<uint32_t>& staminaPrices() const { return staminaPrices_; }
    uint32_t staminaPerPurchase() const { return staminaPerPurchase_; }

    const ShopInfo* shop(uint32_t id) const;
    const GoodsInfo* goods(uint32_t id) const;
    const std::unordered_map<uint32_t, ShopInfo>& shops() const { return shops_; }
    std::vector<const ShopInfo*> shopsOfType(uint32_t type) const;

    const std::vector<uint32_t>& pamSkins() const { return pamSkins_; }
    const std::map<uint32_t, uint32_t>& avatarSkins() const { return avatarSkins_; }
    const std::vector<uint32_t>* exRanks(uint32_t avatarId) const;
    const std::vector<MusicInfo>& music() const { return music_; }
    const MusicInfo* musicTrack(uint32_t id) const;
    const std::vector<RelicSetPiece>& relicSetPieces() const { return relicSetPieces_; }
    const std::vector<MessageGroupInfo>* messageGroups(uint32_t contactId) const;

    const StandardGacha& standardGacha() const { return standardGacha_; }
    const std::vector<GachaPool>& gachaPools() const { return gachaPools_; }
    uint32_t gachaUpChance(GachaType type) const;

    const LightconeInfo* lightcone(uint32_t id) const;
    const std::unordered_map<uint32_t, LightconeInfo>& lightcones() const { return lightcones_; }
    bool battlePassReward(uint32_t itemId) const { return battlePassRewards_.count(itemId) != 0; }

    const std::vector<uint32_t>& globalMazeBuffs() const { return globalMazeBuffs_; }
    bool knowsAvatarBuff(uint32_t buffId) const { return avatarBuffs_.count(buffId) != 0; }
    const std::vector<double>* abilityBuffParams(uint32_t buffId) const;
    const TechniqueInfo* technique(uint32_t avatarId) const;
    const SummonUnitInfo* summonUnit(uint32_t unitId) const;

    const std::vector<uint32_t>& mainMissions() const { return mainMissions_; }
    bool knowsMainMission(uint32_t id) const { return mainMissionIds_.count(id) != 0; }
    const std::vector<uint32_t>& tutorials() const { return tutorials_; }
    const std::vector<uint32_t>& tutorialGuides() const { return tutorialGuides_; }
    const std::vector<uint32_t>& quests() const { return quests_; }

    const std::vector<ChallengeInfo>& challenges() const { return challenges_; }
    const ChallengeTierceInfo* challengeTierce(uint32_t id) const;
    const ChallengeTierceInfo* challengeTierceFor(uint32_t challengeId) const;
    const std::vector<ChallengeGroupInfo>& challengeGroups() const { return challengeGroups_; }
    const ChallengeInfo* challenge(uint32_t id) const;
    const ChallengeGroupInfo* challengeGroup(uint32_t groupId) const;
    const ChallengeTarget* challengeTarget(uint32_t id) const;
    uint64_t challengeRewardStars(uint32_t rewardLineGroupId) const;
    const std::vector<ChallengeRewardLine>* challengeRewardLine(uint32_t rewardLineGroupId) const;

    const std::vector<PeakGroupInfo>& peakGroups() const { return peakGroups_; }
    const PeakGroupInfo* peakGroup(uint32_t id) const;
    const PeakInfo* peak(uint32_t id) const;
    const std::vector<uint32_t>* peakRewards(uint32_t rewardGroupId) const;
    const BattleTargetInfo* battleTarget(uint32_t id) const;
    bool isTrialAvatar(uint32_t id) const { return trialAvatars_.count(id) != 0; }
    const TrialAvatarInfo* trialAvatar(uint32_t id, uint32_t worldLevel) const;
    uint32_t stageInvasion(uint32_t stageId) const;

    const std::unordered_map<uint32_t, AvatarInfo>& avatars() const { return avatars_; }
    const std::unordered_map<uint32_t, MonsterInfo>& monsters() const { return monsters_; }
    const std::unordered_map<uint32_t, EntranceInfo>& entrances() const { return entrances_; }

    size_t stageCount() const { return stages_.size(); }
    size_t skillPointCount() const { return skillPointCount_; }

private:
    std::unordered_map<uint32_t, AvatarInfo> avatars_;
    std::unordered_map<uint32_t, std::vector<SkillTreePoint>> skillTrees_;
    std::unordered_map<uint32_t, StageInfo> stages_;
    std::unordered_map<uint32_t, MonsterInfo> monsters_;
    std::unordered_map<uint32_t, std::string> monsterRanks_;
    std::unordered_map<uint32_t, std::vector<uint32_t>> templateNpcs_;
    std::unordered_map<uint32_t, PlaneInfo> planes_;
    std::unordered_map<uint32_t, EntranceInfo> entrances_;
    std::unordered_map<uint32_t, CocoonInfo> cocoons_;
    std::unordered_map<uint32_t, MultiPathInfo> multiPaths_;
    std::unordered_map<uint32_t, InteractInfo> interacts_;
    std::unordered_map<uint32_t, std::vector<uint32_t>> multiPathVariants_;
    std::unordered_map<uint64_t, uint32_t> planeEvents_;
    std::unordered_map<uint64_t, uint32_t> farmElements_;
    std::unordered_set<uint32_t> farmStages_;
    std::unordered_map<uint32_t, FarmElementInfo> farmElementsByStage_;
    std::unordered_map<uint32_t, ItemInfo> items_;
    std::unordered_map<uint64_t, MappingInfo> mappingInfos_;
    std::unordered_map<uint32_t, RewardInfo> rewards_;
    StaminaRules staminaRules_;
    std::vector<uint32_t> staminaPrices_;
    uint32_t staminaPerPurchase_ = 60;
    std::unordered_map<uint32_t, ShopInfo> shops_;
    std::unordered_map<uint32_t, GoodsInfo> goods_;
    std::vector<uint32_t> pamSkins_;
    std::map<uint32_t, uint32_t> avatarSkins_;
    std::unordered_map<uint32_t, std::vector<uint32_t>> exRanks_;
    std::vector<MusicInfo> music_;
    std::vector<RelicSetPiece> relicSetPieces_;
    std::unordered_map<uint32_t, std::vector<MessageGroupInfo>> messageGroups_;
    StandardGacha standardGacha_;
    std::vector<GachaPool> gachaPools_;
    uint32_t avatarUpChance_ = 50;
    uint32_t weaponUpChance_ = 75;
    std::unordered_map<uint32_t, LightconeInfo> lightcones_;
    std::unordered_set<uint32_t> battlePassRewards_;
    std::vector<uint32_t> globalMazeBuffs_;
    std::unordered_set<uint32_t> avatarBuffs_;
    std::unordered_map<uint32_t, std::vector<double>> abilityBuffParams_;
    std::unordered_map<uint32_t, TechniqueInfo> techniques_;
    std::unordered_map<uint32_t, SummonUnitInfo> summonUnits_;
    std::vector<uint32_t> mainMissions_;
    std::unordered_set<uint32_t> mainMissionIds_;
    std::vector<uint32_t> tutorials_;
    std::vector<uint32_t> tutorialGuides_;
    std::vector<uint32_t> quests_;
    std::vector<ChallengeInfo> challenges_;
    std::unordered_map<uint32_t, ChallengeTierceInfo> challengeTierces_;
    std::vector<ChallengeGroupInfo> challengeGroups_;
    std::unordered_map<uint32_t, ChallengeTarget> challengeTargets_;
    struct ChallengeExtra {
        uint32_t turnLimit = 0;
        std::vector<uint32_t> battleTargetIds;
    };
    std::unordered_map<uint32_t, ChallengeExtra> challengeExtras_;
    std::unordered_map<uint32_t, uint64_t> challengeRewardStars_;
    std::unordered_map<uint32_t, std::vector<ChallengeRewardLine>> challengeRewardLines_;
    std::vector<PeakGroupInfo> peakGroups_;
    std::unordered_map<uint32_t, PeakInfo> peaks_;
    std::unordered_map<uint32_t, std::vector<uint32_t>> peakRewards_;
    std::unordered_map<uint32_t, BattleTargetInfo> battleTargets_;
    std::unordered_map<uint32_t, std::map<uint32_t, TrialAvatarInfo>> trialAvatars_;
    std::unordered_map<uint32_t, uint32_t> stageInvasions_;
    size_t skillPointCount_ = 0;
    bool loaded_ = false;
};
}

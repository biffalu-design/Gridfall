#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

struct FGridfallVisual;

/** Each unit type has one signature ability. */
enum class EGridfallAbility : uint8
{
	None,
	FragGrenade,   // Trooper: lobs a grenade that splashes and knocks back
	Charge,        // Enforcer: dashes into melee, first hit is doubled and knocks back
	DiveBomb,      // Wasp Drone: crashes into an enemy building and explodes
	PiercingShot,  // every shot passes through everything in a line
	ShieldPulse,   // Medic Bot: recharges the shields of nearby allies

	Mark,          // marks an armored enemy; it loses armor as its armor blocks hits
	CloakedStrike, // invisible and untargetable until its first attack, which crits
	Summon,        // calls in other units (e.g. The Trio's Cyber Hound)

	ArmCannon,     // Enforcer: a heavy cannon shot on a cooldown, between normal attacks
	Flare,         // Wheels: lights up an area: no fog there, and allied shots in it are more accurate
	LayMines,      // Wheels: drops hidden mines that blow up under enemy ground units

	Burst,         // fires a burst of shots, then a long reload (Artillery Truck, Rocket Copter)
	DomeShield,    // Shield Drone: a dome that soaks up enemy projectiles fired into it; recharges once broken
	Deploy,        // Bunker: walks out, sets up for a while, then fires from several cannons and throws grenades
	Transport,     // Transporter: unloads squads at the front; its armored shell protects nearby allies
	Barrier,       // raises a barrier shield in a fight: extra armor for a few seconds (Enforcer upgrade)
	Jetpack        // jets up in a fight: much faster fire for a few seconds (Rocket Launcher upgrade)
};

/** An extra ability a unit gained from an upgrade, on top of its main one. */
struct FGridfallAbilitySlot
{
	EGridfallAbility Ability = EGridfallAbility::None;
	TMap<FString, FString> Settings;
};

/**
 * Stats for one unit type, loaded from Data/Units.csv.
 * Damage goes to the shield first, then is reduced by armor, then hits health.
 */
struct FGridfallUnitSpec
{
	FString Name;
	int32 Tier = 1;               // 0 = summoned only; 1 = available from the start; 2+ must be unlocked in the match
	FString Description;
	FString Model;                // which code-built model to use (Trooper, Bruiser, Drone, Buggy, Tank, Copter...)
	int32 SquadSize = 1;          // units that come out together each spawn
	float MaxHealth = 100.f;
	float MaxArmor = 0.f;
	float MaxShield = 0.f;
	float Damage = 10.f;          // healing amount for healers
	float AttackInterval = 1.f;   // seconds between attacks
	float Range = 500.f;          // edge-to-edge attack range
	float AggroRange = 1500.f;    // how far away it notices targets
	float MoveSpeed = 300.f;      // units per second
	float ProjectileSpeed = 0.f;  // 0 = instant hit (melee, beams)
	float SplashRadius = 0.f;
	float Accuracy = 100.f;       // % chance a projectile hits, before modifiers
	float Sight = 0.f;            // how far it sees through the fog of war (0 = AggroRange + 200)
	float HoldRange = 0.f;        // >0: keeps walking (and shooting) until this close, then holds; 0 = stops at Range
	float SquadSpacing = 0.f;     // gap between squad members (centre to centre); 0 = width + 30
	float AimTime = 0.f;          // seconds it takes to aim at a new target before it can fire
	int32 Magazine = 0;           // shots before it must reload (0 or 1 = no magazine: every shot waits AttackInterval)
	float Reload = 0.f;           // seconds to reload once the magazine is empty
	float Regen = 0.f;            // % of max health healed per second
	FString UnitClass;            // lower case: infantry, vehicle, drone... (for bonuses like BonusAccuracyVs)
	TMap<FString, float> BonusAccuracyVs; // lower-case class -> % more hit chance against it (Vehicle=50 -> x1.5)
	float MissSpread = 1.f;       // how far its misses land from the target (x the Combat.csv miss distance)
	float Evasion = 0.f;          // % chance an incoming projectile misses it anyway
	FString TargetPriority;       // lower case: "armored" = goes after armored enemies first; blank = nearest
	bool bFlying = false;
	bool bCanHitAir = false;
	bool bHealer = false;         // heals friendly units instead of attacking
	bool bCylinder = false;       // placeholder body shape
	FVector BodySize = FVector(100.f);
	EGridfallAbility Ability = EGridfallAbility::None;
	/** Everything in the AbilitySettings column, e.g. "Cooldown=8, Damage=35". Keys are lower case. */
	TMap<FString, FString> AbilitySettings;

	// Common settings, filled from AbilitySettings.
	float AbilityCooldown = 0.f;  // Cooldown
	float AbilityDamage = 0.f;    // Damage (Restore for ShieldPulse)
	float AbilityRadius = 0.f;    // Radius (Width for PiercingShot)
	float AbilityRange = 0.f;     // Range

	/** Abilities added by upgrades, each with its own settings and cooldown. */
	TArray<FGridfallAbilitySlot> ExtraAbilities;

	/** Total XP needed to reach level 1, 2, 3... Empty = this unit never levels up. */
	TArray<float> LevelXP;

	/** The generated "Level Up" card for this unit, or INDEX_NONE if it has no upgrades. */
	int32 LevelUpCardId = INDEX_NONE;
};

/** One change to a stat, e.g. "Armor+8" or "AttackInterval*0.8". */
struct FGridfallStatChange
{
	FString Stat;
	TCHAR Operation = TEXT('+'); // + - * =
	float Value = 0.f;
};

/** One upgrade a unit can get, from Data/UnitUpgrades.csv. */
struct FGridfallUnitUpgradeSpec
{
	FString Name;
	int32 UnitType = INDEX_NONE;
	int32 Level = 1;          // the unit level needed before it can be picked
	int32 SquadMember = 0;    // 0 = every squad member, 1..N = only that member
	int32 Cost = 0;           // energy
	FString Description;
	TArray<FGridfallStatChange> StatChanges;
	EGridfallAbility Ability = EGridfallAbility::None; // ability it adds, if any
	TMap<FString, FString> AbilitySettings;
	bool bReplacesAbility = false; // whole-squad upgrade whose ability replaces the unit's main one (instead of adding)
};

/** Stats for one building type, loaded from Data/Buildings.csv. */
struct FGridfallBuildingSpec
{
	FString Name;
	FString Description;
	FString Model;                 // which code-built model to use
	int32 UnitType = INDEX_NONE;   // index into the unit specs, or INDEX_NONE for a turret
	float SpawnInterval = 10.f;    // seconds between spawns
	float MaxHealth = 800.f;
	float MaxArmor = 15.f;
	float MaxShield = 0.f;
	FVector Size = FVector(400.f);
	float TurretDamage = 0.f;      // turrets only
	float TurretInterval = 1.f;
	float TurretRange = 0.f;
	float TurretProjectileSpeed = 3000.f;
	float TurretSplashRadius = 0.f;
	bool bTurretAirOnly = false;
	float TurretAccuracy = 100.f;  // % chance a turret shot hits, before modifiers
	float Sight = 1200.f;          // how far it sees through the fog of war
	float HealPerSecond = 0.f;     // repair buildings: health restored per second to your team's units and buildings nearby
	float HealRadius = 0.f;        // repair buildings: how far the repairs reach
};

enum class EGridfallCardType : uint8
{
	Building,
	Upgrade,   // permanent boost for the team (or one unit type)
	Tactic,    // timed boost for the team (or one unit type)
	Resource,
	LevelUp    // added to your hand when a unit type levels up; pick one of its upgrades
};

/** One card, loaded from Data/Cards.csv. Building cards place a building; the rest take effect when played. */
/** What a targeted spell card does where you drop it (Cards.csv SpellEffect). */
enum class EGridfallSpellEffect : uint8
{
	None,     // not a targeted spell
	Damage,   // Amount damage to enemies in Radius (per second if it has an EffectDuration)
	EMP,      // removes up to Amount shield from enemies in Radius
	Smoke,    // shots at anything inside miss Amount % more often, for EffectDuration
	Heal,     // heals your team's units and buildings in Radius by Amount per second, for EffectDuration
	Slow,     // enemies in Radius move Amount % slower, for EffectDuration
};

struct FGridfallCardSpec
{
	FString Name;
	EGridfallCardType Type = EGridfallCardType::Building;
	int32 Cost = 0;                    // energy
	int32 BuildingType = INDEX_NONE;   // building cards only
	float IncomeBonus = 0.f;           // resource cards: permanent energy per second
	float InstantEnergy = 0.f;         // resource cards: energy right away
	int32 EffectUnitType = INDEX_NONE; // upgrades/tactics: which unit it boosts, INDEX_NONE = all
	float EffectDuration = 0.f;        // tactics: seconds
	float AttackSpeedMultiplier = 1.f; // upgrades/tactics
	float DamageTakenMultiplier = 1.f; // upgrades/tactics
	int32 Tier = 1;                    // can't be drawn until its owner unlocks this tier
	float ShieldPercent = 0.f;         // tactics: every unit on the team gets this % of its max health as extra shield for EffectDuration
	bool bOneUse = false;              // removed from the deck once played (doesn't go to the discard pile)
	EGridfallSpellEffect SpellEffect = EGridfallSpellEffect::None; // targeted spells: click the card, then the map
	float Radius = 0.f;                // targeted spells: area size
	float Amount = 0.f;                // targeted spells: damage, shield removed, miss %, heal per second or slow %
	float Delay = 0.f;                 // targeted spells: seconds between casting and the effect landing
	FString Description;

	bool IsTargetedSpell() const { return SpellEffect != EGridfallSpellEffect::None; }
};

/** What a card does, for color coding: each category has its own color on cards in the hand and the deck builder. */
enum class EGridfallCardCategory : uint8
{
	Unit,     // building that spawns units (blue)
	Defense,  // turret building (orange)
	Spell,    // tactic: a timed effect (purple)
	Upgrade,  // permanent boost (green)
	Economy,  // gives energy or income (gold)
	LevelUp,  // unit level-up pick (pink)
};

/** One level of the Core, from Data/Core.csv: what it spawns and what the upgrade to it costs. */
struct FGridfallCoreLevelSpec
{
	int32 Level = 1;
	int32 Cost = 0;                 // energy to upgrade to this level (level 1 is free)
	float SpawnInterval = 20.f;     // seconds between waves
	TArray<int32> UnitTypes;        // one squad of each per wave (a name can repeat)
	FString Description;
};

/** A visual effect from Data/Effects.csv (a Niagara system), looked up by Name. */
struct FGridfallEffectSpec
{
	FString Name;
	FSoftObjectPath Asset;
	float Scale = 1.f;       // size multiplier
	float Radius = 0.f;      // explosions: the blast radius this effect looks right at, 0 = don't resize
	float Brightness = 1.f;  // multiplies the team color passed to the effect
	FString ColorParam;      // the effect's color setting that gets the team color (blank = none)
	FString ScaleParam;      // the effect's size setting, if it has one (blank = resize the whole effect)
	float Lifetime = 1.5f;   // seconds until it's removed, however long the effect itself would run
};

/** One map dressing entry from Data/Environment.csv: a ground texture, tree, rock or plant. */
struct FGridfallEnvironmentSpec
{
	FString Kind;            // Ground, Lane, Base, Hill, Tree, BorderTree, Rock, LaneStone, Grass, Plant, Flower
	FSoftObjectPath Asset;   // texture (ground kinds) or static mesh
	FSoftObjectPath Normal;  // ground kinds: normal map
	float Scale = 1.f;       // ground: texture tile size; meshes: size multiplier
	float Height = 0.f;      // meshes: if set, each mesh is sized to this height (units) before Scale's random spread
	int32 Count = 0;         // scattered meshes: how many on the whole map
	FLinearColor Tint = FLinearColor::White; // ground kinds: color multiplier
};

/**
 * A neutral camp in a side lane, loaded from Data/Neutrals.csv. It shoots
 * at both teams; the team that destroys it gets the Reward card's effect.
 */
struct FGridfallNeutralSpec
{
	FString Name;
	FString Description;
	FString Model;                 // which code-built building model to use
	int32 Lane = 0;                // 0 = Left, 1 = Middle, 2 = Right
	float Along = 0.f;             // distance from the map's centre line; >0 places one on each side
	float MaxHealth = 1000.f;
	float MaxArmor = 10.f;
	float MaxShield = 0.f;
	FVector Size = FVector(400.f, 400.f, 300.f);
	float TurretDamage = 0.f;
	float TurretInterval = 1.f;
	float TurretRange = 0.f;
	float TurretProjectileSpeed = 3000.f;
	float TurretSplashRadius = 0.f;
	float TurretAccuracy = 100.f;
	int32 RewardCardId = INDEX_NONE; // card whose effect the destroying team gets
	float RespawnTime = 0.f;         // seconds until it comes back; 0 = never
};

/**
 * Game content (units, buildings, cards, starter decks), read from the CSV
 * files in the project's Data folder. They're reloaded every time a match
 * starts, so numbers can be tuned without compiling.
 */
namespace GridfallContent
{
	/** Re-reads the Data folder. Problems found are returned, one per line. */
	GRIDFALL_API TArray<FString> Reload();

	/** A value from Data/Combat.csv, or Default if it isn't there. */
	GRIDFALL_API float GetRule(const TCHAR* Name, float Default);

	GRIDFALL_API const TArray<FGridfallUnitSpec>& GetUnitSpecs();
	GRIDFALL_API const TArray<FGridfallBuildingSpec>& GetBuildingSpecs();
	GRIDFALL_API const TArray<FGridfallCardSpec>& GetCardSpecs();
	GRIDFALL_API const TArray<FGridfallUnitUpgradeSpec>& GetUnitUpgradeSpecs();
	GRIDFALL_API const TArray<FGridfallNeutralSpec>& GetNeutralSpecs();
	GRIDFALL_API const FGridfallNeutralSpec* FindNeutral(int32 NeutralType);

	/** Core levels, in order (index 0 = level 1). Empty if Core.csv is missing. */
	GRIDFALL_API const TArray<FGridfallCoreLevelSpec>& GetCoreLevels();
	GRIDFALL_API const FGridfallCoreLevelSpec* FindCoreLevel(int32 Level);

	/** An effect row from Data/Effects.csv by name, or null (the game then uses its built-in effect). */
	GRIDFALL_API const FGridfallEffectSpec* FindEffect(const FString& Name);

	/** Every row of Data/Environment.csv that is of this Kind. */
	GRIDFALL_API TArray<const FGridfallEnvironmentSpec*> GetEnvironment(const FString& Kind);

	/** The 3D model row from Data/Models.csv for a unit, building or "Core" (by name), or null. */
	GRIDFALL_API const FGridfallVisual* FindModel(const FString& Name);

	GRIDFALL_API const FGridfallUnitSpec* FindUnit(int32 UnitType);
	GRIDFALL_API const FGridfallBuildingSpec* FindBuilding(int32 BuildingType);
	GRIDFALL_API const FGridfallCardSpec* FindCard(int32 CardId);

	/** Card ids in the Cyborg starter decks. */
	GRIDFALL_API TArray<int32> MakeStarterUnitDeck();
	GRIDFALL_API TArray<int32> MakeStarterResourceDeck();

	GRIDFALL_API FString GetCardTypeName(EGridfallCardType Type);
	/** Display name of a spell effect, e.g. "EMP". */
	GRIDFALL_API FString GetSpellEffectName(EGridfallSpellEffect Effect);
	/** The glow color a spell's area is drawn in. */
	GRIDFALL_API FLinearColor GetSpellColor(EGridfallSpellEffect Effect);

	/** Card color coding: Unit, Defense, Spell, Upgrade, Economy or Level Up. */
	GRIDFALL_API EGridfallCardCategory GetCardCategory(const FGridfallCardSpec& Card);
	GRIDFALL_API FString GetCardCategoryName(EGridfallCardCategory Category);
	/** The category's bright accent color (darken it for card backgrounds). */
	GRIDFALL_API FLinearColor GetCardCategoryColor(EGridfallCardCategory Category);
	/** Display name of an ability, e.g. "Arm Cannon". */
	GRIDFALL_API FString GetAbilityName(EGridfallAbility Ability);

	/** Upgrade ids (indexes into GetUnitUpgradeSpecs) a player could pick now for a unit type. */
	GRIDFALL_API TArray<int32> GetUpgradeChoices(int32 UnitType, int32 UnitLevel, const TArray<int32>& OwnedUpgrades);

	/** Applies one stat change (e.g. Armor+10) to a unit's stats. */
	GRIDFALL_API void ApplyStatChange(FGridfallUnitSpec& Spec, const FGridfallStatChange& Change);

	/** A number or text from a unit's AbilitySettings (e.g. "Duration"). */
	GRIDFALL_API float GetAbilitySetting(const FGridfallUnitSpec& Spec, const TCHAR* Key, float Default);
	GRIDFALL_API FString GetAbilityText(const FGridfallUnitSpec& Spec, const TCHAR* Key);

	/** A number from any settings list, e.g. an extra ability's. Keys are case-insensitive. */
	GRIDFALL_API float GetSetting(const TMap<FString, FString>& Settings, const TCHAR* Key, float Default);
	GRIDFALL_API FString GetSettingText(const TMap<FString, FString>& Settings, const TCHAR* Key);

	// ------------------------------------------------------------------
	// Sandbox stat tuning: stats you can change live, and saving them back.
	// ------------------------------------------------------------------

	/**
	 * Stats the sandbox can tune for this unit: the main stats (Health ... Squad Spacing),
	 * then every number its ability uses (Cooldown, Damage, Radius, Accuracy...).
	 */
	GRIDFALL_API int32 GetTunableStatCount(const FGridfallUnitSpec& Spec);
	/** Display name of a tunable stat. */
	GRIDFALL_API FString GetTunableStatName(const FGridfallUnitSpec& Spec, int32 Stat);
	GRIDFALL_API float GetTunableStat(const FGridfallUnitSpec& Spec, int32 Stat);
	GRIDFALL_API void SetTunableStat(FGridfallUnitSpec& Spec, int32 Stat, float Value);
	/** One click's worth of change: Direction +1 or -1. Returns the new value. */
	GRIDFALL_API float StepTunableStat(FGridfallUnitSpec& Spec, int32 Stat, int32 Direction);
	/** Copies every tunable stat (and the ability's settings, if it's the same ability) from one spec to another. */
	GRIDFALL_API void CopyTunableStats(const FGridfallUnitSpec& From, FGridfallUnitSpec& To);

	/** The live (changeable) stats of a unit type, for the sandbox. */
	GRIDFALL_API FGridfallUnitSpec* FindUnitMutable(int32 UnitType);

	/**
	 * Writes a unit type's tunable stats into its row of Data/Units.csv, keeping
	 * everything else in the file. OutMessage says what happened.
	 */
	GRIDFALL_API bool SaveUnitStats(const FGridfallUnitSpec& Spec, FString& OutMessage);

	/**
	 * Adds a row (Date, Unit, Idea, Status=New) to Data/Ideas.csv, the sandbox's idea list
	 * that Claude reads, tidies up and builds before each update.
	 */
	GRIDFALL_API bool SaveIdea(const FString& UnitName, const FString& Idea, FString& OutMessage);
	/** Ideas in Data/Ideas.csv not marked Done yet. */
	GRIDFALL_API int32 CountOpenIdeas();

	// ------------------------------------------------------------------
	// Pregame deck builder.
	// ------------------------------------------------------------------

	// Two decks, drawn from in turn: the unit deck (buildings that spawn units) and the
	// support deck (defenses, spells, upgrades and economy cards).

	/** Cards in a unit deck (Combat.csv DeckSize, default 20). */
	GRIDFALL_API int32 GetDeckSize();
	/** Cards in a support deck (Combat.csv SupportDeckSize, default 12). */
	GRIDFALL_API int32 GetSupportDeckSize();
	/** Most copies of one card a deck may hold (Combat.csv MaxCopies, default 3). */
	GRIDFALL_API int32 GetMaxCopies();
	/** True for cards that belong in the unit deck (buildings that spawn units); everything else goes in the support deck. */
	GRIDFALL_API bool IsUnitDeckCard(int32 CardId);
	/** Card ids the deck builder offers: every building, upgrade, tactic and economy card, minus neutral camp rewards. */
	GRIDFALL_API TArray<int32> GetCollectibleCards();
	/** Checks both decks against the rules. OutProblem says what's wrong. */
	GRIDFALL_API bool IsDeckValid(const TArray<int32>& UnitCards, const TArray<int32>& SupportCards, FString& OutProblem);
	/** The decks you played last (Saved/Gridfall/Deck.csv), or the Decks.csv starter decks if they aren't valid any more. */
	GRIDFALL_API void LoadSavedDeck(TArray<int32>& OutUnitCards, TArray<int32>& OutSupportCards);
	/** Remembers both decks for next time (Saved/Gridfall/Deck.csv). */
	GRIDFALL_API void SaveDeck(const TArray<int32>& UnitCards, const TArray<int32>& SupportCards);

	/** Reads Data/<FileName> as rows of cells (row 0 = the header). Empty if it can't be read. */
	GRIDFALL_API TArray<TArray<FString>> ReadDataCsv(const FString& FileName);

	/** Energy cost of the building card that spawns this unit type, or -1 if no card does (summon-only units). */
	GRIDFALL_API int32 GetUnitCardCost(int32 UnitType);

	/** Replaces a unit's ability and fills in its common settings (Cooldown, Damage...). */
	GRIDFALL_API void SetAbility(FGridfallUnitSpec& Spec, EGridfallAbility Ability, const TMap<FString, FString>& Settings);

	constexpr float CoreMaxHealth = 5000.f;
	constexpr float CoreArmor = 25.f;
	constexpr float CoreShield = 600.f;

	// Defense rules.
	constexpr float MinDamageFraction = 0.15f;   // armor never blocks more than 85% of a hit
	constexpr float ArmorStripFactor = 1.f;      // a hit bigger than the armor removes the excess from the armor too (Combat.csv can override)
	constexpr float ShieldRegenDelay = 4.f;      // seconds without damage before shields recharge
	constexpr float ShieldRegenPerSecond = 0.15f; // fraction of max shield per second

	// Ability numbers that aren't per unit (the rest are in Units.csv).
	constexpr float ChargeSpeedMultiplier = 3.5f;
	constexpr float ChargeMaxSeconds = 1.2f;
	constexpr float ChargeKnockback = 900.f;

	constexpr int32 HandSize = 5;
	constexpr float StartingEnergy = 100.f;
	constexpr float BaseEnergyIncome = 3.f;     // per second
	constexpr float MaxEnergy = 1000.f;

	constexpr int32 MaxBuildingLevel = 3;
	constexpr float UpgradeCostFraction = 0.6f; // of the card's cost, per level
	constexpr float SellRefundFraction = 0.5f;  // of everything spent on the building
	constexpr float PowerPerLevel = 0.25f;      // +25% health, damage and spawn speed per level
}

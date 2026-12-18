#pragma once

#include "CoreMinimal.h"

/** Each unit type has one signature ability. */
enum class EGridfallAbility : uint8
{
	None,
	FragGrenade,   // Trooper: lobs a grenade that splashes and knocks back
	Charge,        // Bruiser: dashes into melee, first hit is doubled and knocks back
	DiveBomb,      // Wasp Drone: crashes into an enemy building and explodes
	PiercingShot,  // Railgunner: every shot passes through everything in a line
	ShieldPulse    // Medic Bot: recharges the shields of nearby allies
};

/**
 * Stats for one unit type. Placeholder numbers for tuning.
 * Damage goes to the shield first, then is reduced by armor, then hits health.
 */
struct FGridfallUnitSpec
{
	FString Name;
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
	bool bFlying = false;
	bool bCanHitAir = false;
	bool bHealer = false;         // heals friendly units instead of attacking
	bool bCylinder = false;       // placeholder body shape
	FVector BodySize = FVector(100.f);
	EGridfallAbility Ability = EGridfallAbility::None;
	float AbilityCooldown = 10.f;
};

/** Stats for one building type. */
struct FGridfallBuildingSpec
{
	FString Name;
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
};

enum class EGridfallCardType : uint8
{
	Building,
	Upgrade,
	Tactic,
	Resource
};

/** One card. Building cards place a building; the rest take effect when played. */
struct FGridfallCardSpec
{
	FString Name;
	EGridfallCardType Type;
	int32 Cost;             // energy
	int32 BuildingType;     // building cards only
	float IncomeBonus;      // resource cards: permanent energy per second
	float InstantEnergy;    // resource cards: energy right away
	FString Description;
};

/**
 * Cyborg starter content. Hard-coded for the prototype; this becomes data
 * that can be edited without code once the collection screens exist.
 */
namespace GridfallContent
{
	GRIDFALL_API const TArray<FGridfallUnitSpec>& GetUnitSpecs();
	GRIDFALL_API const TArray<FGridfallBuildingSpec>& GetBuildingSpecs();
	GRIDFALL_API const TArray<FGridfallCardSpec>& GetCardSpecs();

	GRIDFALL_API const FGridfallUnitSpec* FindUnit(int32 UnitType);
	GRIDFALL_API const FGridfallBuildingSpec* FindBuilding(int32 BuildingType);
	GRIDFALL_API const FGridfallCardSpec* FindCard(int32 CardId);

	/** Card ids in the Cyborg starter decks. */
	GRIDFALL_API TArray<int32> MakeStarterUnitDeck();
	GRIDFALL_API TArray<int32> MakeStarterResourceDeck();

	GRIDFALL_API FString GetCardTypeName(EGridfallCardType Type);

	// Unit type ids that cards refer to.
	constexpr int32 UnitTrooper = 0;

	constexpr float CoreMaxHealth = 5000.f;
	constexpr float CoreArmor = 25.f;
	constexpr float CoreShield = 600.f;

	// Defense rules.
	constexpr float MinDamageFraction = 0.15f;   // armor never blocks more than 85% of a hit
	constexpr float ArmorStripFactor = 0.5f;     // a hit bigger than the armor removes half the excess from the armor
	constexpr float ShieldRegenDelay = 4.f;      // seconds without damage before shields recharge
	constexpr float ShieldRegenPerSecond = 0.15f; // fraction of max shield per second

	// Ability numbers.
	constexpr float GrenadeDamage = 35.f;
	constexpr float GrenadeRadius = 220.f;
	constexpr float GrenadeRange = 800.f;
	constexpr float ChargeTriggerRange = 900.f;
	constexpr float ChargeSpeedMultiplier = 3.5f;
	constexpr float ChargeMaxSeconds = 1.2f;
	constexpr float ChargeKnockback = 900.f;
	constexpr float DiveTriggerRange = 700.f;
	constexpr float DiveDamage = 110.f;
	constexpr float DiveRadius = 250.f;
	constexpr float PierceWidth = 70.f;
	constexpr float ShieldPulseRadius = 450.f;
	constexpr float ShieldPulseFraction = 0.5f;

	constexpr int32 HandSize = 5;
	constexpr float StartingEnergy = 100.f;
	constexpr float BaseEnergyIncome = 3.f;     // per second
	constexpr float MaxEnergy = 1000.f;

	constexpr int32 MaxBuildingLevel = 3;
	constexpr float UpgradeCostFraction = 0.6f; // of the card's cost, per level
	constexpr float SellRefundFraction = 0.5f;  // of everything spent on the building
	constexpr float PowerPerLevel = 0.25f;      // +25% health, damage and spawn speed per level

	constexpr float OverclockDuration = 10.f;
	constexpr float OverclockAttackSpeed = 1.3f;
	constexpr float NeuralLinkAttackSpeed = 1.25f;
	constexpr float NeuralLinkDamageTaken = 0.7f;
}

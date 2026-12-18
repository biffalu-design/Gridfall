#pragma once

#include "CoreMinimal.h"

/** Stats for one unit type. Placeholder numbers for tuning. */
struct FGridfallUnitSpec
{
	FString Name;
	float MaxHealth;
	float Damage;           // healing amount for healers
	float AttackInterval;   // seconds between attacks
	float Range;            // edge-to-edge attack range
	float AggroRange;       // how far away it notices targets
	float MoveSpeed;        // units per second
	bool bFlying;
	bool bCanHitAir;
	bool bHealer;           // heals friendly units instead of attacking
	bool bCylinder;         // placeholder body shape
	FVector BodySize;
};

/** Stats for one building type. */
struct FGridfallBuildingSpec
{
	FString Name;
	int32 UnitType;         // index into the unit specs, or INDEX_NONE for a turret
	float SpawnInterval;    // seconds between spawns
	float MaxHealth;
	FVector Size;
	float TurretDamage;     // turrets only
	float TurretInterval;
	float TurretRange;
	bool bTurretAirOnly;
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

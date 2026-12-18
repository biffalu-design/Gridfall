#pragma once

#include "CoreMinimal.h"

/** Stats for one unit type. Placeholder numbers for tuning. */
struct FGridfallUnitSpec
{
	FString Name;
	float MaxHealth;
	float Damage;
	float AttackInterval;   // seconds between attacks
	float Range;            // edge-to-edge attack range
	float AggroRange;       // how far away it notices enemies
	float MoveSpeed;        // units per second
	bool bFlying;
	bool bCanHitAir;
	bool bCylinder;         // placeholder body shape
	FVector BodySize;
};

/** Stats for one building type. */
struct FGridfallBuildingSpec
{
	FString Name;
	int32 UnitType;         // index into the unit specs
	float SpawnInterval;    // seconds between spawns
	float MaxHealth;
	FVector Size;
};

/**
 * Cyborg starter content. Hard-coded for the prototype; this becomes card
 * data that designers can edit once the card system exists.
 */
namespace GridfallContent
{
	GRIDFALL_API const TArray<FGridfallUnitSpec>& GetUnitSpecs();
	GRIDFALL_API const TArray<FGridfallBuildingSpec>& GetBuildingSpecs();
	GRIDFALL_API const FGridfallUnitSpec* FindUnit(int32 UnitType);
	GRIDFALL_API const FGridfallBuildingSpec* FindBuilding(int32 BuildingType);

	constexpr float CoreMaxHealth = 5000.f;
}

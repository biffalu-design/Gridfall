#include "Core/GridfallContent.h"

const TArray<FGridfallUnitSpec>& GridfallContent::GetUnitSpecs()
{
	//  Name, Health, Damage, AttackInterval, Range, AggroRange, MoveSpeed, Flying, HitsAir, Cylinder, BodySize
	static const TArray<FGridfallUnitSpec> Specs =
	{
		{ TEXT("Trooper"),    120.f, 12.f, 0.8f, 600.f, 1500.f, 350.f, false, true,  false, FVector(70.f, 70.f, 140.f) },
		{ TEXT("Bruiser"),    420.f, 30.f, 1.2f, 120.f, 1200.f, 250.f, false, false, true,  FVector(130.f, 130.f, 170.f) },
		{ TEXT("Wasp Drone"),  80.f, 10.f, 0.6f, 400.f, 1500.f, 550.f, true,  true,  false, FVector(110.f, 110.f, 30.f) },
	};
	return Specs;
}

const TArray<FGridfallBuildingSpec>& GridfallContent::GetBuildingSpecs()
{
	//  Name, UnitType, SpawnInterval, Health, Size
	static const TArray<FGridfallBuildingSpec> Specs =
	{
		{ TEXT("Assembly Bay"), 0,  6.f,  800.f, FVector(400.f, 400.f, 250.f) },
		{ TEXT("Servo Works"),  1, 10.f, 1000.f, FVector(500.f, 500.f, 300.f) },
		{ TEXT("Drone Nest"),   2,  8.f,  700.f, FVector(400.f, 400.f, 380.f) },
	};
	return Specs;
}

const FGridfallUnitSpec* GridfallContent::FindUnit(int32 UnitType)
{
	const TArray<FGridfallUnitSpec>& Specs = GetUnitSpecs();
	return Specs.IsValidIndex(UnitType) ? &Specs[UnitType] : nullptr;
}

const FGridfallBuildingSpec* GridfallContent::FindBuilding(int32 BuildingType)
{
	const TArray<FGridfallBuildingSpec>& Specs = GetBuildingSpecs();
	return Specs.IsValidIndex(BuildingType) ? &Specs[BuildingType] : nullptr;
}

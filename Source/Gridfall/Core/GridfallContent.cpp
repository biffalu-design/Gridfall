#include "Core/GridfallContent.h"

const TArray<FGridfallUnitSpec>& GridfallContent::GetUnitSpecs()
{
	//  Name, Health, Damage, AttackInterval, Range, AggroRange, MoveSpeed, Flying, HitsAir, Healer, Cylinder, BodySize
	static const TArray<FGridfallUnitSpec> Specs =
	{
		{ TEXT("Trooper"),     120.f, 12.f, 0.8f,  600.f, 1500.f, 350.f, false, true,  false, false, FVector(70.f, 70.f, 140.f) },
		{ TEXT("Bruiser"),     420.f, 30.f, 1.2f,  120.f, 1200.f, 250.f, false, false, false, true,  FVector(130.f, 130.f, 170.f) },
		{ TEXT("Wasp Drone"),   80.f, 10.f, 0.6f,  400.f, 1500.f, 550.f, true,  true,  false, false, FVector(110.f, 110.f, 30.f) },
		{ TEXT("Railgunner"),   90.f, 70.f, 2.5f, 1100.f, 1600.f, 280.f, false, false, false, false, FVector(60.f, 60.f, 190.f) },
		{ TEXT("Medic Bot"),   150.f, 15.f, 1.0f,  350.f, 1400.f, 330.f, false, false, true,  true,  FVector(90.f, 90.f, 90.f) },
	};
	return Specs;
}

const TArray<FGridfallBuildingSpec>& GridfallContent::GetBuildingSpecs()
{
	//  Name, UnitType, SpawnInterval, Health, Size, TurretDamage, TurretInterval, TurretRange, TurretAirOnly
	static const TArray<FGridfallBuildingSpec> Specs =
	{
		{ TEXT("Assembly Bay"), 0,           6.f,  800.f, FVector(400.f, 400.f, 250.f), 0.f,  0.f,  0.f,    false },
		{ TEXT("Servo Works"),  1,          10.f, 1000.f, FVector(500.f, 500.f, 300.f), 0.f,  0.f,  0.f,    false },
		{ TEXT("Drone Nest"),   2,           8.f,  700.f, FVector(400.f, 400.f, 380.f), 0.f,  0.f,  0.f,    false },
		{ TEXT("Rail Forge"),   3,          12.f,  900.f, FVector(450.f, 450.f, 420.f), 0.f,  0.f,  0.f,    false },
		{ TEXT("Repair Spire"), 4,          11.f,  700.f, FVector(300.f, 300.f, 520.f), 0.f,  0.f,  0.f,    false },
		{ TEXT("Flak Pylon"),   INDEX_NONE,  0.f,  900.f, FVector(250.f, 250.f, 450.f), 25.f, 0.5f, 1800.f, true  },
	};
	return Specs;
}

const TArray<FGridfallCardSpec>& GridfallContent::GetCardSpecs()
{
	//  Name, Type, Cost, BuildingType, IncomeBonus, InstantEnergy, Description
	static const TArray<FGridfallCardSpec> Specs =
	{
		/* 0 */ { TEXT("Assembly Bay"),     EGridfallCardType::Building,  60, 0, 0.f, 0.f, TEXT("Spawns Troopers: cheap rifle infantry.") },
		/* 1 */ { TEXT("Servo Works"),      EGridfallCardType::Building, 120, 1, 0.f, 0.f, TEXT("Spawns Bruisers: slow armored brawlers.") },
		/* 2 */ { TEXT("Drone Nest"),       EGridfallCardType::Building, 100, 2, 0.f, 0.f, TEXT("Spawns Wasp Drones: fast flyers.") },
		/* 3 */ { TEXT("Rail Forge"),       EGridfallCardType::Building, 220, 3, 0.f, 0.f, TEXT("Spawns Railgunners: long range, fragile.") },
		/* 4 */ { TEXT("Repair Spire"),     EGridfallCardType::Building, 140, 4, 0.f, 0.f, TEXT("Spawns Medic Bots that heal allies.") },
		/* 5 */ { TEXT("Flak Pylon"),       EGridfallCardType::Building,  90, 5, 0.f, 0.f, TEXT("Turret that shoots down flyers.") },
		/* 6 */ { TEXT("Overclock"),        EGridfallCardType::Tactic,    50, INDEX_NONE, 0.f, 0.f, TEXT("Your team attacks 30% faster for 10s.") },
		/* 7 */ { TEXT("Neural Link"),      EGridfallCardType::Upgrade,  150, INDEX_NONE, 0.f, 0.f, TEXT("Your team's Troopers shoot faster and take less damage.") },
		/* 8 */ { TEXT("Power Cell"),       EGridfallCardType::Resource,   0, INDEX_NONE, 2.f, 0.f, TEXT("+2 energy per second for the rest of the match.") },
		/* 9 */ { TEXT("Capacitor Burst"),  EGridfallCardType::Resource,   0, INDEX_NONE, 0.f, 90.f, TEXT("+90 energy now.") },
		/* 10 */{ TEXT("Reactor Coupling"), EGridfallCardType::Resource,  40, INDEX_NONE, 4.f, 0.f, TEXT("+4 energy per second for the rest of the match.") },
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

const FGridfallCardSpec* GridfallContent::FindCard(int32 CardId)
{
	const TArray<FGridfallCardSpec>& Specs = GetCardSpecs();
	return Specs.IsValidIndex(CardId) ? &Specs[CardId] : nullptr;
}

namespace
{
	void AddCopies(TArray<int32>& Deck, int32 CardId, int32 Copies)
	{
		for (int32 Index = 0; Index < Copies; ++Index)
		{
			Deck.Add(CardId);
		}
	}
}

TArray<int32> GridfallContent::MakeStarterUnitDeck()
{
	// 20 cards.
	TArray<int32> Deck;
	AddCopies(Deck, 0, 3); // Assembly Bay
	AddCopies(Deck, 1, 3); // Servo Works
	AddCopies(Deck, 2, 3); // Drone Nest
	AddCopies(Deck, 3, 2); // Rail Forge
	AddCopies(Deck, 4, 2); // Repair Spire
	AddCopies(Deck, 5, 3); // Flak Pylon
	AddCopies(Deck, 6, 2); // Overclock
	AddCopies(Deck, 7, 2); // Neural Link
	return Deck;
}

TArray<int32> GridfallContent::MakeStarterResourceDeck()
{
	// 12 cards.
	TArray<int32> Deck;
	AddCopies(Deck, 8, 6);  // Power Cell
	AddCopies(Deck, 9, 4);  // Capacitor Burst
	AddCopies(Deck, 10, 2); // Reactor Coupling
	return Deck;
}

FString GridfallContent::GetCardTypeName(EGridfallCardType Type)
{
	switch (Type)
	{
	case EGridfallCardType::Building: return TEXT("Building");
	case EGridfallCardType::Upgrade:  return TEXT("Upgrade");
	case EGridfallCardType::Tactic:   return TEXT("Tactic");
	case EGridfallCardType::Resource: return TEXT("Resource");
	default:                          return TEXT("Card");
	}
}

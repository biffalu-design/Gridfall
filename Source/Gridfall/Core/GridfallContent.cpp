#include "Core/GridfallContent.h"

namespace
{
	TArray<FGridfallUnitSpec> MakeUnitSpecs()
	{
		TArray<FGridfallUnitSpec> Specs;

		FGridfallUnitSpec& Trooper = Specs.AddDefaulted_GetRef();
		Trooper.Name = TEXT("Trooper");
		Trooper.MaxHealth = 100.f; Trooper.MaxArmor = 4.f; Trooper.MaxShield = 40.f;
		Trooper.Damage = 12.f; Trooper.AttackInterval = 0.8f; Trooper.Range = 600.f; Trooper.AggroRange = 1500.f;
		Trooper.MoveSpeed = 350.f; Trooper.ProjectileSpeed = 4000.f;
		Trooper.bCanHitAir = true; Trooper.BodySize = FVector(70.f, 70.f, 140.f);
		Trooper.Ability = EGridfallAbility::FragGrenade; Trooper.AbilityCooldown = 8.f;

		FGridfallUnitSpec& Bruiser = Specs.AddDefaulted_GetRef();
		Bruiser.Name = TEXT("Bruiser");
		Bruiser.MaxHealth = 350.f; Bruiser.MaxArmor = 20.f; Bruiser.MaxShield = 60.f;
		Bruiser.Damage = 32.f; Bruiser.AttackInterval = 1.2f; Bruiser.Range = 120.f; Bruiser.AggroRange = 1200.f;
		Bruiser.MoveSpeed = 250.f; Bruiser.bCylinder = true; Bruiser.BodySize = FVector(130.f, 130.f, 170.f);
		Bruiser.Ability = EGridfallAbility::Charge; Bruiser.AbilityCooldown = 8.f;

		FGridfallUnitSpec& Drone = Specs.AddDefaulted_GetRef();
		Drone.Name = TEXT("Wasp Drone");
		Drone.MaxHealth = 70.f; Drone.MaxArmor = 0.f; Drone.MaxShield = 50.f;
		Drone.Damage = 10.f; Drone.AttackInterval = 0.6f; Drone.Range = 400.f; Drone.AggroRange = 1500.f;
		Drone.MoveSpeed = 550.f; Drone.ProjectileSpeed = 5000.f;
		Drone.bFlying = true; Drone.bCanHitAir = true; Drone.BodySize = FVector(110.f, 110.f, 30.f);
		Drone.Ability = EGridfallAbility::DiveBomb; Drone.AbilityCooldown = 0.f;

		FGridfallUnitSpec& Railgunner = Specs.AddDefaulted_GetRef();
		Railgunner.Name = TEXT("Railgunner");
		Railgunner.MaxHealth = 80.f; Railgunner.MaxArmor = 2.f; Railgunner.MaxShield = 30.f;
		Railgunner.Damage = 90.f; Railgunner.AttackInterval = 2.8f; Railgunner.Range = 1100.f; Railgunner.AggroRange = 1600.f;
		Railgunner.MoveSpeed = 280.f; Railgunner.BodySize = FVector(60.f, 60.f, 190.f);
		Railgunner.Ability = EGridfallAbility::PiercingShot; Railgunner.AbilityCooldown = 0.f;

		FGridfallUnitSpec& Medic = Specs.AddDefaulted_GetRef();
		Medic.Name = TEXT("Medic Bot");
		Medic.MaxHealth = 120.f; Medic.MaxArmor = 6.f; Medic.MaxShield = 80.f;
		Medic.Damage = 15.f; Medic.AttackInterval = 1.f; Medic.Range = 350.f; Medic.AggroRange = 1400.f;
		Medic.MoveSpeed = 330.f; Medic.bHealer = true; Medic.bCylinder = true; Medic.BodySize = FVector(90.f, 90.f, 90.f);
		Medic.Ability = EGridfallAbility::ShieldPulse; Medic.AbilityCooldown = 10.f;

		return Specs;
	}

	FGridfallBuildingSpec MakeBuilding(const TCHAR* Name, int32 UnitType, float SpawnInterval, float Health, const FVector& Size)
	{
		FGridfallBuildingSpec Spec;
		Spec.Name = Name;
		Spec.UnitType = UnitType;
		Spec.SpawnInterval = SpawnInterval;
		Spec.MaxHealth = Health;
		Spec.Size = Size;
		return Spec;
	}

	TArray<FGridfallBuildingSpec> MakeBuildingSpecs()
	{
		TArray<FGridfallBuildingSpec> Specs;
		Specs.Add(MakeBuilding(TEXT("Assembly Bay"), 0,  6.f,  800.f, FVector(400.f, 400.f, 250.f)));
		Specs.Add(MakeBuilding(TEXT("Servo Works"),  1, 10.f, 1000.f, FVector(500.f, 500.f, 300.f)));
		Specs.Add(MakeBuilding(TEXT("Drone Nest"),   2,  8.f,  700.f, FVector(400.f, 400.f, 380.f)));
		Specs.Add(MakeBuilding(TEXT("Rail Forge"),   3, 12.f,  900.f, FVector(450.f, 450.f, 420.f)));
		Specs.Add(MakeBuilding(TEXT("Repair Spire"), 4, 11.f,  700.f, FVector(300.f, 300.f, 520.f)));

		FGridfallBuildingSpec Flak = MakeBuilding(TEXT("Flak Pylon"), INDEX_NONE, 0.f, 900.f, FVector(250.f, 250.f, 450.f));
		Flak.TurretDamage = 25.f;
		Flak.TurretInterval = 0.6f;
		Flak.TurretRange = 1800.f;
		Flak.TurretProjectileSpeed = 3500.f;
		Flak.TurretSplashRadius = 180.f;
		Flak.bTurretAirOnly = true;
		Specs.Add(Flak);
		return Specs;
	}
}

const TArray<FGridfallUnitSpec>& GridfallContent::GetUnitSpecs()
{
	static const TArray<FGridfallUnitSpec> Specs = MakeUnitSpecs();
	return Specs;
}

const TArray<FGridfallBuildingSpec>& GridfallContent::GetBuildingSpecs()
{
	static const TArray<FGridfallBuildingSpec> Specs = MakeBuildingSpecs();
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

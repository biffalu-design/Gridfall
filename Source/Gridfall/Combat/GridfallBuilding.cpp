#include "Combat/GridfallBuilding.h"

#include "Combat/GridfallUnit.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameState.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

AGridfallBuilding::AGridfallBuilding()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AGridfallBuilding::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallBuilding, BuildingType);
}

void AGridfallBuilding::InitBuilding(EGridfallTeam InTeam, int32 InBuildingType, AController* InOwningController)
{
	BuildingType = InBuildingType;
	OwningController = InOwningController;

	const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
	SetTeamAndHealth(InTeam, Spec ? Spec->MaxHealth : 500.f);
	ApplySpec();
}

void AGridfallBuilding::OnRep_BuildingType()
{
	ApplySpec();
}

void AGridfallBuilding::ApplySpec()
{
	if (const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType))
	{
		SetBodyShape(false, Spec->Size, 0.f);
	}
}

void AGridfallBuilding::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!HasAuthority() || !IsAlive())
	{
		return;
	}

	const AGridfallGameState* GameState = GetWorld()->GetGameState<AGridfallGameState>();
	if (GameState && GameState->IsMatchOver())
	{
		return;
	}

	SpawnTimer -= DeltaSeconds;
	if (SpawnTimer <= 0.f)
	{
		const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
		SpawnTimer = Spec ? Spec->SpawnInterval : 10.f;
		SpawnUnit();
	}
}

void AGridfallBuilding::SpawnUnit()
{
	const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
	if (!Spec)
	{
		return;
	}

	// Units come out on the side facing the enemy.
	const float TowardEnemy = (Team == EGridfallTeam::A) ? 1.f : -1.f;
	const FVector Offset(TowardEnemy * (CollisionRadius + 100.f), FMath::FRandRange(-100.f, 100.f), 0.f);
	const FVector SpawnLocation(GetActorLocation().X + Offset.X, GetActorLocation().Y + Offset.Y, 0.f);
	const FTransform SpawnTransform(FRotator::ZeroRotator, SpawnLocation);

	AGridfallUnit* Unit = GetWorld()->SpawnActorDeferred<AGridfallUnit>(
		AGridfallUnit::StaticClass(), SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

	if (Unit)
	{
		Unit->InitUnit(Team, Spec->UnitType);
		Unit->FinishSpawning(SpawnTransform);
	}
}

#include "Combat/GridfallCore.h"

#include "Combat/GridfallUnit.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallPlayerState.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

AGridfallCore::AGridfallCore()
{
	SetBodyShape(true, FVector(700.f, 700.f, 900.f), 20.f);
	// First wave a few seconds into the match.
	WaveTimer = 5.f;
}

void AGridfallCore::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallCore, CoreLevel);
}

int32 AGridfallCore::GetUpgradeCost() const
{
	const FGridfallCoreLevelSpec* Next = GridfallContent::FindCoreLevel(CoreLevel + 1);
	return Next ? Next->Cost : -1;
}

void AGridfallCore::ApplyCoreUpgrade()
{
	if (HasAuthority() && GridfallContent::FindCoreLevel(CoreLevel + 1))
	{
		++CoreLevel;
		MulticastShowPulse(GetActorLocation() + FVector(0.f, 0.f, 20.f), CollisionRadius * 3.f, FLinearColor(1.f, 0.85f, 0.2f));
	}
}

void AGridfallCore::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!HasAuthority() || !IsAlive())
	{
		return;
	}
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	if (MatchState && (MatchState->IsMatchOver() || MatchState->IsSandbox() || MatchState->IsPregame()))
	{
		return;
	}

	WaveTimer -= DeltaSeconds;
	if (WaveTimer <= 0.f)
	{
		const FGridfallCoreLevelSpec* LevelSpec = GridfallContent::FindCoreLevel(CoreLevel);
		WaveTimer = LevelSpec ? LevelSpec->SpawnInterval : 20.f;
		SpawnWave();
	}
}

void AGridfallCore::SpawnWave()
{
	const FGridfallCoreLevelSpec* LevelSpec = GridfallContent::FindCoreLevel(CoreLevel);
	if (!LevelSpec || LevelSpec->UnitTypes.Num() == 0)
	{
		return;
	}

	// One player on the team owns the wave (earns its XP and decides its upgrades): a human if there is one.
	AGridfallPlayerState* WaveOwner = nullptr;
	if (const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>())
	{
		for (APlayerState* Player : MatchState->PlayerArray)
		{
			AGridfallPlayerState* GridfallPlayer = Cast<AGridfallPlayerState>(Player);
			if (GridfallPlayer && GridfallPlayer->GetTeam() == Team && (!WaveOwner || (WaveOwner->IsABot() && !GridfallPlayer->IsABot())))
			{
				WaveOwner = GridfallPlayer;
			}
		}
	}

	// Squads come out side by side in front of the Core and head up the middle lane.
	const int32 Count = LevelSpec->UnitTypes.Num();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Origin = GetActorLocation() + FVector((Index - (Count - 1) * 0.5f) * 260.f, 0.f, 0.f);
		AGridfallUnit::SpawnSquad(GetWorld(), Team, LevelSpec->UnitTypes[Index], 1.f, WaveOwner, Origin, CollisionRadius + 150.f, 1);
	}
}

float AGridfallCore::GetSightRange() const
{
	return GridfallContent::GetRule(TEXT("CoreSight"), 2500.f);
}

void AGridfallCore::BeginPlay()
{
	// Set before the base BeginPlay, which builds the model.
	SetModel(GridfallModels::GetCoreModel(), UGridfallVisualSettings::FindCore());
	Super::BeginPlay();
}

void AGridfallCore::OnDeath()
{
	// The Core stays on the map as a dark wreck; the game mode ends the match.
	MulticastShowExplosion(GetAimPoint(), 900.f, FLinearColor(1.f, 0.5f, 0.1f));
	if (AGridfallGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AGridfallGameMode>() : nullptr)
	{
		GameMode->OnCoreDestroyed(Team);
	}
}

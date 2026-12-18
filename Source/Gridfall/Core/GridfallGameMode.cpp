#include "Core/GridfallGameMode.h"

#include "Camera/GridfallCameraPawn.h"
#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCore.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallHUD.h"
#include "Core/GridfallPlayerController.h"
#include "Core/GridfallPlayerState.h"
#include "Map/GridfallArena.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

AGridfallGameMode::AGridfallGameMode()
{
	DefaultPawnClass = AGridfallCameraPawn::StaticClass();
	PlayerControllerClass = AGridfallPlayerController::StaticClass();
	PlayerStateClass = AGridfallPlayerState::StaticClass();
	GameStateClass = AGridfallGameState::StaticClass();
	HUDClass = AGridfallHUD::StaticClass();
}

void AGridfallGameMode::StartPlay()
{
	Super::StartPlay();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Build the test map if the level doesn't already contain one.
	for (TActorIterator<AGridfallArena> It(World); It; ++It)
	{
		Arena = *It;
		break;
	}
	if (!Arena.IsValid())
	{
		Arena = World->SpawnActor<AGridfallArena>(AGridfallArena::StaticClass(), FTransform::Identity);
	}

	// One Core per team.
	for (EGridfallTeam Team : { EGridfallTeam::A, EGridfallTeam::B })
	{
		const FTransform CoreTransform(FRotator::ZeroRotator, Arena->GetBaseCenter(Team));
		AGridfallCore* Core = World->SpawnActorDeferred<AGridfallCore>(
			AGridfallCore::StaticClass(), CoreTransform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Core)
		{
			Core->SetTeamAndHealth(Team, GridfallContent::CoreMaxHealth);
			Core->FinishSpawning(CoreTransform);
		}
	}

	GetWorldTimerManager().SetTimer(BotTimer, this, &AGridfallGameMode::RunBot, BotBuildInterval, true, 3.f);
}

void AGridfallGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	// Prototype: every human plays on Team A against the bot on Team B.
	if (AGridfallPlayerState* PlayerState = NewPlayer ? NewPlayer->GetPlayerState<AGridfallPlayerState>() : nullptr)
	{
		PlayerState->Team = EGridfallTeam::A;
	}
}

bool AGridfallGameMode::TryPlaceBuilding(AController* Placer, EGridfallTeam Team, int32 BuildingType, const FVector& Location, FString& OutReason)
{
	const AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	if (MatchState && MatchState->IsMatchOver())
	{
		OutReason = TEXT("The match is over.");
		return false;
	}

	const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
	if (!Spec || !Arena.IsValid() || Team == EGridfallTeam::None)
	{
		OutReason = TEXT("Can't build that.");
		return false;
	}

	if (!Arena->IsInBuildArea(Team, Location))
	{
		OutReason = TEXT("Place buildings inside your team's build areas.");
		return false;
	}

	const float NewRadius = FMath::Max(Spec->Size.X, Spec->Size.Y) * 0.5f;
	int32 OwnedCount = 0;
	for (TActorIterator<AGridfallBuilding> It(GetWorld()); It; ++It)
	{
		AGridfallBuilding* Existing = *It;
		if (!Existing->IsAlive())
		{
			continue;
		}
		if (Existing->GetTeam() == Team && Existing->GetOwningController() == Placer)
		{
			++OwnedCount;
		}
		if (FVector::Dist2D(Existing->GetActorLocation(), Location) < Existing->GetCollisionRadius() + NewRadius + 50.f)
		{
			OutReason = TEXT("Too close to another building.");
			return false;
		}
	}

	if (OwnedCount >= MaxBuildingsPerPlayer)
	{
		OutReason = FString::Printf(TEXT("Building limit reached (%d)."), MaxBuildingsPerPlayer);
		return false;
	}

	const FVector SpawnLocation(Location.X, Location.Y, Arena->GetBuildHeight());
	const FTransform SpawnTransform(FRotator::ZeroRotator, SpawnLocation);
	AGridfallBuilding* Building = GetWorld()->SpawnActorDeferred<AGridfallBuilding>(
		AGridfallBuilding::StaticClass(), SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Building)
	{
		OutReason = TEXT("Can't build there.");
		return false;
	}

	Building->InitBuilding(Team, BuildingType, Placer);
	Building->FinishSpawning(SpawnTransform);
	return true;
}

void AGridfallGameMode::OnCoreDestroyed(EGridfallTeam LosingTeam)
{
	AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	if (!MatchState || MatchState->IsMatchOver())
	{
		return;
	}

	MatchState->WinningTeam = GridfallTeams::GetOpponent(LosingTeam);
	GetWorldTimerManager().ClearTimer(BotTimer);
}

void AGridfallGameMode::RunBot()
{
	// Placeholder bot: drops a random building somewhere in its build areas.
	if (!Arena.IsValid())
	{
		return;
	}

	const int32 NumTypes = GridfallContent::GetBuildingSpecs().Num();
	for (int32 Attempt = 0; Attempt < 10; ++Attempt)
	{
		FString Reason;
		const FVector Spot = Arena->GetRandomBuildLocation(EGridfallTeam::B);
		if (TryPlaceBuilding(nullptr, EGridfallTeam::B, FMath::RandRange(0, NumTypes - 1), Spot, Reason))
		{
			return;
		}
	}
}

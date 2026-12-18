#include "Core/GridfallGameMode.h"

#include "Bots/GridfallBotController.h"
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

AGridfallGameMode::AGridfallGameMode()
{
	PrimaryActorTick.bCanEverTick = true;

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

	// Prototype: one bot opponent on Team B.
	SpawnBot(EGridfallTeam::B);
}

void AGridfallGameMode::SpawnBot(EGridfallTeam Team)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AGridfallBotController* Bot = GetWorld()->SpawnActor<AGridfallBotController>(AGridfallBotController::StaticClass(), FTransform::Identity, Params);
	if (!Bot)
	{
		return;
	}

	if (AGridfallPlayerState* BotState = Bot->GetPlayerState<AGridfallPlayerState>())
	{
		BotState->SetIsABot(true);
		BotState->SetPlayerName(TEXT("Bot"));
		BotState->SetupForMatch(Team);
	}
}

void AGridfallGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	// Prototype: every human plays on Team A against the bot on Team B.
	if (AGridfallPlayerState* PlayerState = NewPlayer ? NewPlayer->GetPlayerState<AGridfallPlayerState>() : nullptr)
	{
		PlayerState->SetupForMatch(EGridfallTeam::A);
	}
}

void AGridfallGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	if (!MatchState || MatchState->IsMatchOver())
	{
		return;
	}

	for (APlayerState* Player : MatchState->PlayerArray)
	{
		if (AGridfallPlayerState* GridfallPlayer = Cast<AGridfallPlayerState>(Player))
		{
			if (GridfallPlayer->GetTeam() != EGridfallTeam::None)
			{
				GridfallPlayer->TickEnergy(DeltaSeconds);
			}
		}
	}
}

bool AGridfallGameMode::TryPlayCard(AGridfallPlayerState* Player, int32 HandIndex, int32 CardId, const FVector& Location, FString& OutReason)
{
	const AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	if (MatchState && MatchState->IsMatchOver())
	{
		OutReason = TEXT("The match is over.");
		return false;
	}

	if (!Player || !Player->GetHand().IsValidIndex(HandIndex) || Player->GetHand()[HandIndex] != CardId)
	{
		OutReason = TEXT("That card isn't in your hand anymore.");
		return false;
	}

	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	if (!Card)
	{
		OutReason = TEXT("Unknown card.");
		return false;
	}

	if (Player->GetEnergy() < Card->Cost)
	{
		OutReason = FString::Printf(TEXT("Not enough energy for %s (needs %d)."), *Card->Name, Card->Cost);
		return false;
	}

	const EGridfallTeam Team = Player->GetTeam();
	const int32 TeamSlot = TeamIndex(Team);

	switch (Card->Type)
	{
	case EGridfallCardType::Building:
		if (!CanPlaceBuilding(Player, Card->BuildingType, Location, OutReason))
		{
			return false;
		}
		PlaceBuilding(Player, Card->BuildingType, CardId, Location);
		break;

	case EGridfallCardType::Tactic:
		// Overclock is the only tactic so far.
		OverclockEndTime[TeamSlot] = GetWorld()->GetTimeSeconds() + GridfallContent::OverclockDuration;
		break;

	case EGridfallCardType::Upgrade:
		// Neural Link is the only upgrade so far.
		if (bHasNeuralLink[TeamSlot])
		{
			OutReason = TEXT("Your team already has Neural Link.");
			return false;
		}
		bHasNeuralLink[TeamSlot] = true;
		break;

	case EGridfallCardType::Resource:
		Player->AddIncome(Card->IncomeBonus);
		Player->AddEnergy(Card->InstantEnergy);
		break;
	}

	Player->SpendEnergy(Card->Cost);
	Player->ConsumeHandCard(HandIndex);
	return true;
}

bool AGridfallGameMode::CanPlaceBuilding(AGridfallPlayerState* Player, int32 BuildingType, const FVector& Location, FString& OutReason) const
{
	const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
	if (!Spec || !Arena.IsValid())
	{
		OutReason = TEXT("Can't build that.");
		return false;
	}

	if (!Arena->IsInBuildArea(Player->GetTeam(), Location))
	{
		OutReason = TEXT("Place buildings inside your team's build areas.");
		return false;
	}

	const float NewRadius = FMath::Max(Spec->Size.X, Spec->Size.Y) * 0.5f;
	int32 OwnedCount = 0;
	for (TActorIterator<AGridfallBuilding> It(GetWorld()); It; ++It)
	{
		const AGridfallBuilding* Existing = *It;
		if (!Existing->IsAlive())
		{
			continue;
		}
		if (Existing->GetOwnerState() == Player)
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
		OutReason = FString::Printf(TEXT("Building limit reached (%d). Sell one first."), MaxBuildingsPerPlayer);
		return false;
	}

	return true;
}

void AGridfallGameMode::PlaceBuilding(AGridfallPlayerState* Player, int32 BuildingType, int32 CardId, const FVector& Location)
{
	const FVector SpawnLocation(Location.X, Location.Y, Arena->GetBuildHeight());
	const FTransform SpawnTransform(FRotator::ZeroRotator, SpawnLocation);
	AGridfallBuilding* Building = GetWorld()->SpawnActorDeferred<AGridfallBuilding>(
		AGridfallBuilding::StaticClass(), SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Building)
	{
		Building->InitBuilding(Player->GetTeam(), BuildingType, CardId, Player);
		Building->FinishSpawning(SpawnTransform);
	}
}

bool AGridfallGameMode::TryUpgradeBuilding(AGridfallPlayerState* Player, AGridfallBuilding* Building, FString& OutReason)
{
	const AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	if (MatchState && MatchState->IsMatchOver())
	{
		OutReason = TEXT("The match is over.");
		return false;
	}
	if (!Player || !Building || !Building->IsAlive() || Building->GetOwnerState() != Player)
	{
		OutReason = TEXT("You can only upgrade your own buildings.");
		return false;
	}

	const int32 Cost = Building->GetUpgradeCost();
	if (Cost < 0)
	{
		OutReason = TEXT("Already at max level.");
		return false;
	}
	if (Player->GetEnergy() < Cost)
	{
		OutReason = FString::Printf(TEXT("Not enough energy to upgrade (needs %d)."), Cost);
		return false;
	}

	Player->SpendEnergy(Cost);
	Building->ApplyUpgrade(Cost);
	return true;
}

bool AGridfallGameMode::TrySellBuilding(AGridfallPlayerState* Player, AGridfallBuilding* Building, FString& OutReason)
{
	const AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	if (MatchState && MatchState->IsMatchOver())
	{
		OutReason = TEXT("The match is over.");
		return false;
	}
	if (!Player || !Building || !Building->IsAlive() || Building->GetOwnerState() != Player)
	{
		OutReason = TEXT("You can only sell your own buildings.");
		return false;
	}

	Player->AddEnergy(Building->GetSellValue());
	Building->Destroy();
	return true;
}

float AGridfallGameMode::GetAttackSpeedMultiplier(EGridfallTeam Team, int32 UnitType) const
{
	float Multiplier = 1.f;
	if (GetWorld() && GetWorld()->GetTimeSeconds() < OverclockEndTime[TeamIndex(Team)])
	{
		Multiplier *= GridfallContent::OverclockAttackSpeed;
	}
	if (bHasNeuralLink[TeamIndex(Team)] && UnitType == GridfallContent::UnitTrooper)
	{
		Multiplier *= GridfallContent::NeuralLinkAttackSpeed;
	}
	return Multiplier;
}

float AGridfallGameMode::GetDamageTakenMultiplier(EGridfallTeam Team, int32 UnitType) const
{
	if (bHasNeuralLink[TeamIndex(Team)] && UnitType == GridfallContent::UnitTrooper)
	{
		return GridfallContent::NeuralLinkDamageTaken;
	}
	return 1.f;
}

void AGridfallGameMode::OnCoreDestroyed(EGridfallTeam LosingTeam)
{
	AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	if (!MatchState || MatchState->IsMatchOver())
	{
		return;
	}

	MatchState->WinningTeam = GridfallTeams::GetOpponent(LosingTeam);
}

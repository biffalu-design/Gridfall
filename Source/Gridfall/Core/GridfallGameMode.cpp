#include "Core/GridfallGameMode.h"

#include "Bots/GridfallBotController.h"
#include "Camera/GridfallCameraPawn.h"
#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCore.h"
#include "Combat/GridfallNeutral.h"
#include "Combat/GridfallUnit.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallHUD.h"
#include "Core/GridfallPlayerController.h"
#include "Core/GridfallPlayerState.h"
#include "Map/GridfallArena.h"
#include "Engine/Engine.h"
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

void AGridfallGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	// Re-read Data/*.csv before any player joins, so tuning takes effect on
	// every Play with no compile needed.
	DataProblems = GridfallContent::Reload();
	Super::InitGame(MapName, Options, ErrorMessage);
}

void AGridfallGameMode::StartPlay()
{
	if (GEngine)
	{
		for (int32 Index = DataProblems.Num() - 1; Index >= 0; --Index)
		{
			GEngine->AddOnScreenDebugMessage(-1, 30.f, FColor::Orange, DataProblems[Index]);
		}
	}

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
			Core->SetTeamAndDefenses(Team, GridfallContent::CoreMaxHealth, GridfallContent::CoreArmor, GridfallContent::CoreShield);
			Core->FinishSpawning(CoreTransform);
		}
	}

	SpawnNeutrals();

	// Prototype: one bot opponent on Team B.
	SpawnBot(EGridfallTeam::B);
}

void AGridfallGameMode::SpawnNeutrals()
{
	NeutralSpots.Reset();
	const TArray<FGridfallNeutralSpec>& Specs = GridfallContent::GetNeutralSpecs();
	for (int32 Type = 0; Type < Specs.Num(); ++Type)
	{
		const FGridfallNeutralSpec& Spec = Specs[Type];
		const float LaneX = Arena->GetLaneX(Spec.Lane);

		// Along > 0: one camp on each side of the centre line, so both teams have one equally close.
		TArray<float> Ys;
		if (Spec.Along > 0.f)
		{
			Ys = { Spec.Along, -Spec.Along };
		}
		else
		{
			Ys = { 0.f };
		}
		for (const float Y : Ys)
		{
			FNeutralSpot Spot;
			Spot.NeutralType = Type;
			Spot.Location = FVector(LaneX, Y, 0.f);
			Spot.Location.Z = Arena->GetGroundHeight(Spot.Location);
			SpawnNeutralAt(NeutralSpots.Add(Spot));
		}
	}
}

void AGridfallGameMode::SpawnNeutralAt(int32 SpotIndex)
{
	if (!NeutralSpots.IsValidIndex(SpotIndex))
	{
		return;
	}
	FNeutralSpot& Spot = NeutralSpots[SpotIndex];
	Spot.RespawnAt = -1.f;

	const FTransform SpawnTransform(FRotator::ZeroRotator, Spot.Location);
	AGridfallNeutral* Camp = GetWorld()->SpawnActorDeferred<AGridfallNeutral>(
		AGridfallNeutral::StaticClass(), SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Camp)
	{
		Camp->InitNeutral(Spot.NeutralType, SpotIndex);
		Camp->FinishSpawning(SpawnTransform);
	}
}

void AGridfallGameMode::OnNeutralDestroyed(int32 NeutralType, int32 SpotIndex, EGridfallTeam KillerTeam)
{
	const FGridfallNeutralSpec* Spec = GridfallContent::FindNeutral(NeutralType);
	if (!Spec)
	{
		return;
	}

	if ((KillerTeam == EGridfallTeam::A || KillerTeam == EGridfallTeam::B) && Spec->RewardCardId != INDEX_NONE)
	{
		GrantCardEffect(KillerTeam, Spec->RewardCardId);
		const FGridfallCardSpec* Reward = GridfallContent::FindCard(Spec->RewardCardId);
		BroadcastMessage(FString::Printf(TEXT("%s team destroyed %s: %s"),
			KillerTeam == EGridfallTeam::A ? TEXT("Blue") : TEXT("Orange"), *Spec->Name,
			Reward ? *Reward->Description : TEXT("")));
	}

	if (NeutralSpots.IsValidIndex(SpotIndex) && Spec->RespawnTime > 0.f)
	{
		NeutralSpots[SpotIndex].RespawnAt = GetWorld()->GetTimeSeconds() + Spec->RespawnTime;
	}
}

void AGridfallGameMode::GrantCardEffect(EGridfallTeam Team, int32 CardId)
{
	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	if (!Card || !MatchState)
	{
		return;
	}

	const int32 TeamSlot = TeamIndex(Team);
	switch (Card->Type)
	{
	case EGridfallCardType::Resource:
		for (APlayerState* Player : MatchState->PlayerArray)
		{
			AGridfallPlayerState* GridfallPlayer = Cast<AGridfallPlayerState>(Player);
			if (GridfallPlayer && GridfallPlayer->GetTeam() == Team)
			{
				GridfallPlayer->AddIncome(Card->IncomeBonus);
				GridfallPlayer->AddEnergy(Card->InstantEnergy);
			}
		}
		break;

	case EGridfallCardType::Tactic:
	{
		const float EndTime = GetWorld()->GetTimeSeconds() + Card->EffectDuration;
		FActiveBoost* Existing = Boosts[TeamSlot].FindByPredicate([CardId](const FActiveBoost& Boost) { return Boost.CardId == CardId; });
		if (Existing)
		{
			Existing->EndTime = EndTime;
		}
		else
		{
			Boosts[TeamSlot].Add(FActiveBoost{ CardId, EndTime });
		}
		break;
	}

	case EGridfallCardType::Upgrade:
		// Camp rewards stack: each kill adds another copy.
		Boosts[TeamSlot].Add(FActiveBoost{ CardId, -1.f });
		break;

	default:
		break;
	}
}

void AGridfallGameMode::BroadcastMessage(const FString& Message)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AGridfallPlayerController* Controller = Cast<AGridfallPlayerController>(It->Get()))
		{
			Controller->ClientShowMessage(Message);
		}
	}
}

void AGridfallGameMode::SpawnBot(EGridfallTeam Team)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AGridfallBotController* Bot = GetWorld()->SpawnActor<AGridfallBotController>(AGridfallBotController::StaticClass(), FTransform::Identity, Params);
	if (Bot)
	{
		Bot->SetupBot(Team);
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

	// Bring destroyed neutral camps back.
	const float Now = GetWorld()->GetTimeSeconds();
	for (int32 SpotIndex = 0; SpotIndex < NeutralSpots.Num(); ++SpotIndex)
	{
		if (NeutralSpots[SpotIndex].RespawnAt >= 0.f && Now >= NeutralSpots[SpotIndex].RespawnAt)
		{
			SpawnNeutralAt(SpotIndex);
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
	{
		// Playing a tactic again restarts its timer.
		const float EndTime = GetWorld()->GetTimeSeconds() + Card->EffectDuration;
		FActiveBoost* Existing = Boosts[TeamSlot].FindByPredicate([CardId](const FActiveBoost& Boost) { return Boost.CardId == CardId; });
		if (Existing)
		{
			Existing->EndTime = EndTime;
		}
		else
		{
			Boosts[TeamSlot].Add(FActiveBoost{ CardId, EndTime });
		}
		break;
	}

	case EGridfallCardType::Upgrade:
		if (Boosts[TeamSlot].ContainsByPredicate([CardId](const FActiveBoost& Boost) { return Boost.CardId == CardId; }))
		{
			OutReason = FString::Printf(TEXT("Your team already has %s."), *Card->Name);
			return false;
		}
		Boosts[TeamSlot].Add(FActiveBoost{ CardId, -1.f });
		break;

	case EGridfallCardType::Resource:
		Player->AddIncome(Card->IncomeBonus);
		Player->AddEnergy(Card->InstantEnergy);
		break;

	case EGridfallCardType::LevelUp:
		OutReason = TEXT("Pick one of the upgrades above your hand.");
		return false;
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

bool AGridfallGameMode::TryChooseUpgrade(AGridfallPlayerState* Player, int32 HandIndex, int32 CardId, int32 UpgradeId, FString& OutReason)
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
	const TArray<FGridfallUnitUpgradeSpec>& Upgrades = GridfallContent::GetUnitUpgradeSpecs();
	if (!Card || Card->Type != EGridfallCardType::LevelUp || !Upgrades.IsValidIndex(UpgradeId))
	{
		OutReason = TEXT("That isn't a valid upgrade.");
		return false;
	}

	const int32 UnitType = Card->EffectUnitType;
	const TArray<int32> Choices = GridfallContent::GetUpgradeChoices(UnitType, Player->GetUnitLevel(UnitType), Player->GetOwnedUpgrades());
	if (!Choices.Contains(UpgradeId))
	{
		OutReason = TEXT("That upgrade isn't available.");
		return false;
	}

	const FGridfallUnitUpgradeSpec& Upgrade = Upgrades[UpgradeId];
	if (Player->GetEnergy() < Upgrade.Cost)
	{
		OutReason = FString::Printf(TEXT("Not enough energy for %s (needs %d)."), *Upgrade.Name, Upgrade.Cost);
		return false;
	}

	Player->SpendEnergy(Upgrade.Cost);
	Player->AddUpgrade(UpgradeId);
	Player->ConsumeHandCard(HandIndex);

	// Units already on the field get it too.
	for (TActorIterator<AGridfallUnit> It(GetWorld()); It; ++It)
	{
		if (It->GetOwnerState() == Player && It->GetUnitType() == UnitType && It->IsAlive())
		{
			It->ApplyUnitUpgrade(Upgrade);
		}
	}
	return true;
}

template <typename VisitorType>
void AGridfallGameMode::ForEachBoost(EGridfallTeam Team, int32 UnitType, VisitorType&& Visit) const
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	for (const FActiveBoost& Boost : Boosts[TeamIndex(Team)])
	{
		const FGridfallCardSpec* Card = GridfallContent::FindCard(Boost.CardId);
		if (!Card || (Boost.EndTime >= 0.f && Now >= Boost.EndTime))
		{
			continue;
		}
		if (Card->EffectUnitType == INDEX_NONE || Card->EffectUnitType == UnitType)
		{
			Visit(*Card);
		}
	}
}

float AGridfallGameMode::GetAttackSpeedMultiplier(EGridfallTeam Team, int32 UnitType) const
{
	float Multiplier = 1.f;
	ForEachBoost(Team, UnitType, [&Multiplier](const FGridfallCardSpec& Card) { Multiplier *= Card.AttackSpeedMultiplier; });
	return Multiplier;
}

float AGridfallGameMode::GetDamageTakenMultiplier(EGridfallTeam Team, int32 UnitType) const
{
	float Multiplier = 1.f;
	ForEachBoost(Team, UnitType, [&Multiplier](const FGridfallCardSpec& Card) { Multiplier *= Card.DamageTakenMultiplier; });
	return Multiplier;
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

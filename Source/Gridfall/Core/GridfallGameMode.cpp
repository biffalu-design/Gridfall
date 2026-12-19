#include "Core/GridfallGameMode.h"

#include "Bots/GridfallBotController.h"
#include "Camera/GridfallCameraPawn.h"
#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCore.h"
#include "Combat/GridfallDeployables.h"
#include "Combat/GridfallNeutral.h"
#include "Combat/GridfallSpellZone.h"
#include "Combat/GridfallUnit.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallHUD.h"
#include "Core/GridfallPlayerController.h"
#include "Core/GridfallPlayerState.h"
#include "Map/GridfallArena.h"
#include "Map/GridfallVision.h"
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

	// 2v2: the human plays on Team A with a bot ally, against two bots on Team B.
	SpawnBot(EGridfallTeam::A, TEXT("Ally Bot"));
	SpawnBot(EGridfallTeam::B, TEXT("Enemy Bot 1"));
	SpawnBot(EGridfallTeam::B, TEXT("Enemy Bot 2"));

	// Combat.csv SkipDeckBuilder 1: start straight away with the Decks.csv starter deck.
	if (GridfallContent::GetRule(TEXT("SkipDeckBuilder"), 0.f) > 0.f)
	{
		if (AGridfallGameState* MatchState = GetGameState<AGridfallGameState>())
		{
			MatchState->bPregame = false;
		}
	}
}

bool AGridfallGameMode::SubmitDeck(AGridfallPlayerState* Player, const TArray<int32>& UnitCards, const TArray<int32>& SupportCards, FString& OutReason)
{
	AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	if (!Player || !MatchState)
	{
		return false;
	}
	if (!MatchState->IsPregame())
	{
		OutReason = TEXT("The match has already started.");
		return false;
	}
	if (!GridfallContent::IsDeckValid(UnitCards, SupportCards, OutReason))
	{
		return false;
	}
	Player->UseCustomDecks(UnitCards, SupportCards);

	// Start once every human has a deck. Bots play the Decks.csv starter deck.
	bool bAllReady = true;
	for (APlayerState* Other : MatchState->PlayerArray)
	{
		const AGridfallPlayerState* OtherPlayer = Cast<AGridfallPlayerState>(Other);
		const bool bHuman = OtherPlayer && Cast<AGridfallPlayerController>(OtherPlayer->GetOwner()) != nullptr;
		if (bHuman && !OtherPlayer->IsDeckReady())
		{
			bAllReady = false;
			break;
		}
	}
	if (bAllReady)
	{
		MatchState->bPregame = false;
		BroadcastMessage(TEXT("All decks locked in. The match begins!"));
	}
	else
	{
		OutReason = TEXT("Deck locked in. Waiting for the other players...");
	}
	return true;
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
			KillerTeam == EGridfallTeam::A ? TEXT("Cyan") : TEXT("Red"), *Spec->Name,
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
		ApplyCardShield(Team, *Card);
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

void AGridfallGameMode::ApplyCardShield(EGridfallTeam Team, const FGridfallCardSpec& Card)
{
	if (Card.ShieldPercent <= 0.f)
	{
		return;
	}
	for (TActorIterator<AGridfallUnit> It(GetWorld()); It; ++It)
	{
		if (It->GetTeam() == Team && It->IsAlive())
		{
			It->AddTemporaryShield(It->GetMaxHealth() * Card.ShieldPercent * 0.01f, Card.EffectDuration);
		}
	}
}

AGridfallCore* AGridfallGameMode::FindCore(EGridfallTeam Team) const
{
	for (TActorIterator<AGridfallCore> It(GetWorld()); It; ++It)
	{
		if (It->GetTeam() == Team && It->IsAlive())
		{
			return *It;
		}
	}
	return nullptr;
}

bool AGridfallGameMode::TrySendExpedition(AGridfallPlayerState* Player, int32 Lane, FString& OutReason)
{
	const AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	if (!Player || !Arena.IsValid() || (MatchState && (MatchState->IsMatchOver() || MatchState->IsPregame())))
	{
		OutReason = TEXT("Can't send an expedition now.");
		return false;
	}
	if (Lane != 0 && Lane != 2)
	{
		OutReason = TEXT("Expeditions go to the left or right lane.");
		return false;
	}

	Player->RefreshExpeditions();
	if (Player->GetExpeditionCount(Lane) > 0)
	{
		OutReason = TEXT("Your expedition in that lane is still out there.");
		return false;
	}

	const int32 Cost = FMath::RoundToInt(GridfallContent::GetRule(TEXT("ExpeditionCost"), 150.f));
	if (Player->GetEnergy() < Cost)
	{
		OutReason = FString::Printf(TEXT("Not enough energy for an expedition (needs %d)."), Cost);
		return false;
	}

	// One squad of each unit type the player's buildings make, at the best power level they have.
	TArray<int32> UnitTypes;
	TArray<float> PowerScales;
	for (TActorIterator<AGridfallBuilding> It(GetWorld()); It; ++It)
	{
		const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(It->GetBuildingType());
		if (It->GetOwnerState() != Player || !It->IsAlive() || !Spec || Spec->UnitType == INDEX_NONE)
		{
			continue;
		}
		const int32 Existing = UnitTypes.Find(Spec->UnitType);
		if (Existing == INDEX_NONE)
		{
			UnitTypes.Add(Spec->UnitType);
			PowerScales.Add(It->GetPowerScale());
		}
		else
		{
			PowerScales[Existing] = FMath::Max(PowerScales[Existing], It->GetPowerScale());
		}
	}

	// No unit buildings yet: send what the Core sends.
	if (UnitTypes.Num() == 0)
	{
		const AGridfallCore* Core = FindCore(Player->GetTeam());
		if (const FGridfallCoreLevelSpec* LevelSpec = GridfallContent::FindCoreLevel(Core ? Core->GetCoreLevel() : 1))
		{
			for (const int32 UnitType : LevelSpec->UnitTypes)
			{
				UnitTypes.Add(UnitType);
				PowerScales.Add(1.f);
			}
		}
	}

	const int32 MaxSquads = FMath::Max(1, FMath::RoundToInt(GridfallContent::GetRule(TEXT("ExpeditionMaxSquads"), 6.f)));
	const int32 Count = FMath::Min(UnitTypes.Num(), MaxSquads);
	if (Count == 0)
	{
		OutReason = TEXT("No units to send.");
		return false;
	}

	TArray<AGridfallUnit*> Spawned;
	const FVector Start = Arena->GetLaneStart(Player->GetTeam(), Lane);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Origin = Start + FVector((Index - (Count - 1) * 0.5f) * 300.f, 0.f, 0.f);
		AGridfallUnit::SpawnSquad(GetWorld(), Player->GetTeam(), UnitTypes[Index], PowerScales[Index], Player, Origin, 0.f, Lane, &Spawned);
	}

	TArray<TWeakObjectPtr<AGridfallUnit>>& Expedition = Player->GetExpeditionUnits(Lane);
	for (AGridfallUnit* Unit : Spawned)
	{
		Expedition.Add(Unit);
	}
	Player->RefreshExpeditions();
	Player->SpendEnergy(Cost);
	return true;
}

bool AGridfallGameMode::TryUpgradeCore(AGridfallPlayerState* Player, FString& OutReason)
{
	const AGridfallGameState* PhaseState = GetGameState<AGridfallGameState>();
	if (!Player || (PhaseState && PhaseState->IsPregame()))
	{
		OutReason = TEXT("The match hasn't started yet.");
		return false;
	}
	AGridfallCore* Core = Player ? FindCore(Player->GetTeam()) : nullptr;
	if (!Core)
	{
		OutReason = TEXT("No Core to upgrade.");
		return false;
	}
	const int32 Cost = Core->GetUpgradeCost();
	if (Cost < 0)
	{
		OutReason = TEXT("Your Core is already at max level.");
		return false;
	}
	if (Player->GetEnergy() < Cost)
	{
		OutReason = FString::Printf(TEXT("Not enough energy to upgrade the Core (needs %d)."), Cost);
		return false;
	}
	Player->SpendEnergy(Cost);
	Core->ApplyCoreUpgrade();
	return true;
}

void AGridfallGameMode::SetSandbox(bool bOn)
{
	if (AGridfallGameState* MatchState = GetGameState<AGridfallGameState>())
	{
		MatchState->bSandbox = bOn;
	}
	ClearUnits();
	BroadcastMessage(bOn ? TEXT("Sandbox on: bots, waves and buildings are paused. Pick units on the right and spawn them.")
		: TEXT("Sandbox off: the match carries on."));
}

void AGridfallGameMode::SandboxAdjustStat(int32 UnitType, int32 Stat, int32 Direction)
{
	const AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	FGridfallUnitSpec* UnitSpec = GridfallContent::FindUnitMutable(UnitType);
	if (!MatchState || !MatchState->IsSandbox() || !UnitSpec)
	{
		return;
	}
	GridfallContent::StepTunableStat(*UnitSpec, Stat, Direction);
	for (TActorIterator<AGridfallUnit> It(GetWorld()); It; ++It)
	{
		if (It->GetUnitType() == UnitType)
		{
			It->SandboxRefreshStats();
		}
	}
}

void AGridfallGameMode::SandboxSetStat(int32 UnitType, int32 Stat, float Value)
{
	const AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	FGridfallUnitSpec* UnitSpec = GridfallContent::FindUnitMutable(UnitType);
	if (!MatchState || !MatchState->IsSandbox() || !UnitSpec)
	{
		return;
	}
	GridfallContent::SetTunableStat(*UnitSpec, Stat, Value);
	for (TActorIterator<AGridfallUnit> It(GetWorld()); It; ++It)
	{
		if (It->GetUnitType() == UnitType)
		{
			It->SandboxRefreshStats();
		}
	}
}

bool AGridfallGameMode::SandboxSaveStats(int32 UnitType, FString& OutMessage)
{
	const FGridfallUnitSpec* UnitSpec = GridfallContent::FindUnit(UnitType);
	if (!UnitSpec)
	{
		OutMessage = TEXT("No such unit.");
		return false;
	}
	return GridfallContent::SaveUnitStats(*UnitSpec, OutMessage);
}

void AGridfallGameMode::ClearUnits()
{
	for (TActorIterator<AGridfallUnit> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}
	for (TActorIterator<AGridfallMine> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}
	for (TActorIterator<AGridfallFlare> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}
}

void AGridfallGameMode::SandboxSpawn(AGridfallPlayerState* Player, int32 UnitType, int32 Count, bool bEnemy, const TArray<int32>& Upgrades)
{
	const AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	if (!Player || !MatchState || !MatchState->IsSandbox() || !GridfallContent::FindUnit(UnitType))
	{
		return;
	}
	const EGridfallTeam MyTeam = Player->GetTeam() == EGridfallTeam::B ? EGridfallTeam::B : EGridfallTeam::A;
	const EGridfallTeam SpawnTeam = bEnemy ? (MyTeam == EGridfallTeam::A ? EGridfallTeam::B : EGridfallTeam::A) : MyTeam;

	// The middle lane, south of the river. Team A (south) starts at the south end of the test area.
	const float CenterY = GridfallContent::GetRule(TEXT("SandboxCenterY"), 4500.f);
	const float HalfGap = GridfallContent::GetRule(TEXT("SandboxGap"), 2400.f) * 0.5f;
	const float Side = SpawnTeam == EGridfallTeam::A ? 1.f : -1.f;
	const int32 Squads = FMath::Clamp(Count, 1, 30);
	for (int32 Index = 0; Index < Squads; ++Index)
	{
		const float Column = static_cast<float>(Index % 5) - 2.f;
		const float Row = static_cast<float>(Index / 5);
		const FVector Origin(Column * 380.f, CenterY + Side * (HalfGap + Row * 320.f), 0.f);
		// The sandbox's ticked upgrades, not the ones picked in the match.
		AGridfallUnit::SpawnSquad(GetWorld(), SpawnTeam, UnitType, 1.f, bEnemy ? nullptr : Player, Origin, 0.f, 1, nullptr, &Upgrades);
	}
}

int32 AGridfallGameMode::GetTierUnlockCost(const AGridfallPlayerState* Player)
{
	if (!Player)
	{
		return -1;
	}
	int32 MaxTier = 1;
	for (const FGridfallCardSpec& Card : GridfallContent::GetCardSpecs())
	{
		MaxTier = FMath::Max(MaxTier, Card.Tier);
	}
	const int32 NextTier = Player->GetUnlockedTier() + 1;
	if (NextTier > MaxTier)
	{
		return -1;
	}
	const float Defaults[] = { 0.f, 0.f, 250.f, 450.f, 700.f };
	const float Default = NextTier < static_cast<int32>(UE_ARRAY_COUNT(Defaults)) ? Defaults[NextTier] : 700.f + (NextTier - 4) * 300.f;
	return FMath::Max(0, FMath::RoundToInt(GridfallContent::GetRule(*FString::Printf(TEXT("Tier%dUnlockCost"), NextTier), Default)));
}

bool AGridfallGameMode::TryUnlockTier(AGridfallPlayerState* Player, FString& OutReason)
{
	const AGridfallGameState* PhaseState = GetGameState<AGridfallGameState>();
	if (!Player || (PhaseState && PhaseState->IsPregame()))
	{
		OutReason = TEXT("The match hasn't started yet.");
		return false;
	}
	const int32 Cost = GetTierUnlockCost(Player);
	if (Cost < 0)
	{
		OutReason = TEXT("Every tier is already unlocked.");
		return false;
	}
	if (Player->GetEnergy() < Cost)
	{
		OutReason = FString::Printf(TEXT("Not enough energy to unlock tier %d (needs %d)."), Player->GetUnlockedTier() + 1, Cost);
		return false;
	}
	Player->SpendEnergy(Cost);
	Player->UnlockNextTier();
	return true;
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

void AGridfallGameMode::SpawnBot(EGridfallTeam Team, const FString& BotName)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AGridfallBotController* Bot = GetWorld()->SpawnActor<AGridfallBotController>(AGridfallBotController::StaticClass(), FTransform::Identity, Params);
	if (Bot)
	{
		Bot->SetupBot(Team, BotName);
	}
}

void AGridfallGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	// Prototype: every human plays on Team A (with the ally bot) against the two bots on Team B.
	if (AGridfallPlayerState* PlayerState = NewPlayer ? NewPlayer->GetPlayerState<AGridfallPlayerState>() : nullptr)
	{
		PlayerState->SetupForMatch(EGridfallTeam::A);
	}
}

void AGridfallGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AGridfallGameState* MatchState = GetGameState<AGridfallGameState>();
	// Nothing happens while players are still building their decks.
	if (!MatchState || MatchState->IsMatchOver() || MatchState->IsPregame())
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

	for (APlayerState* Player : MatchState->PlayerArray)
	{
		if (AGridfallPlayerState* GridfallPlayer = Cast<AGridfallPlayerState>(Player))
		{
			GridfallPlayer->RefreshExpeditions();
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
	if (MatchState && MatchState->IsPregame())
	{
		OutReason = TEXT("The match hasn't started yet.");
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
		if (Card->IsTargetedSpell())
		{
			if (!Arena.IsValid() || FMath::Abs(Location.X) > Arena->GetMapSize().X * 0.5f || FMath::Abs(Location.Y) > Arena->GetMapSize().Y * 0.5f)
			{
				OutReason = TEXT("Drop spells on the battlefield.");
				return false;
			}
			CastSpell(Player, CardId, Location);
			break;
		}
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
		ApplyCardShield(Team, *Card);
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

void AGridfallGameMode::CastSpell(AGridfallPlayerState* Player, int32 CardId, const FVector& Location)
{
	FVector Ground = Location;
	Ground.Z = Arena.IsValid() ? Arena->GetGroundHeight(Location) : Location.Z;
	const FTransform SpawnTransform(FRotator::ZeroRotator, Ground);
	AGridfallSpellZone* Zone = GetWorld()->SpawnActorDeferred<AGridfallSpellZone>(
		AGridfallSpellZone::StaticClass(), SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Zone)
	{
		Zone->InitZone(Player->GetTeam(), CardId, Player);
		Zone->FinishSpawning(SpawnTransform);
	}
}

bool AGridfallGameMode::FindSpellTarget(EGridfallTeam Team, int32 CardId, FVector& OutLocation) const
{
	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	if (!Card || !Card->IsTargetedSpell())
	{
		return false;
	}
	// Heals go on your own hurt units; everything else on the biggest enemy group you can see.
	const bool bHeal = Card->SpellEffect == EGridfallSpellEffect::Heal;
	const UGridfallVisionSubsystem* Vision = UGridfallVisionSubsystem::Get(GetWorld());
	TArray<FVector> Points;
	for (TActorIterator<AGridfallUnit> It(GetWorld()); It; ++It)
	{
		const AGridfallUnit* Unit = *It;
		if (!Unit->IsAlive())
		{
			continue;
		}
		const bool bOwnSide = Unit->GetTeam() == Team;
		if (bHeal ? (bOwnSide && Unit->IsWounded()) : (!bOwnSide && Unit->GetTeam() != EGridfallTeam::None && (!Vision || Vision->CanTeamSee(Team, Unit))))
		{
			Points.Add(Unit->GetActorLocation());
		}
	}
	int32 BestCount = 0;
	for (const FVector& Candidate : Points)
	{
		int32 Count = 0;
		for (const FVector& Other : Points)
		{
			Count += FVector::Dist2D(Candidate, Other) <= Card->Radius ? 1 : 0;
		}
		if (Count > BestCount)
		{
			BestCount = Count;
			OutLocation = Candidate;
		}
	}
	// Worth a card only if it catches a few units.
	return BestCount >= FMath::Max(1, FMath::RoundToInt(GridfallContent::GetRule(TEXT("BotSpellMinTargets"), 3.f)));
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
	if (MatchState && MatchState->IsPregame())
	{
		OutReason = TEXT("The match hasn't started yet.");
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
	if (MatchState && MatchState->IsPregame())
	{
		OutReason = TEXT("The match hasn't started yet.");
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
	if (MatchState && MatchState->IsPregame())
	{
		OutReason = TEXT("The match hasn't started yet.");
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

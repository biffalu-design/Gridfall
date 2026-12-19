#include "Bots/GridfallBotController.h"

#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCore.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallPlayerState.h"
#include "Map/GridfallArena.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

AGridfallBotController::AGridfallBotController()
{
}

void AGridfallBotController::SetupBot(EGridfallTeam Team, const FString& BotName)
{
	if (!HasAuthority() || BotState)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	BotState = GetWorld()->SpawnActor<AGridfallPlayerState>(AGridfallPlayerState::StaticClass(), FTransform::Identity, Params);
	if (BotState)
	{
		BotState->SetIsABot(true);
		BotState->SetPlayerName(BotName);
		BotState->SetupForMatch(Team);
	}
}

void AGridfallBotController::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(ThinkTimer, this, &AGridfallBotController::Think, ThinkInterval, true, 2.f);
	}
}

void AGridfallBotController::Think()
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	AGridfallPlayerState* Me = BotState;
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	if (!GameMode || !Me || !GameMode->GetArena() || (MatchState && (MatchState->IsMatchOver() || MatchState->IsSandbox() || MatchState->IsPregame())))
	{
		return;
	}

	FString Reason;
	const TArray<int32> Hand = Me->GetHand(); // copy: playing a card changes the hand
	const float Energy = Me->GetEnergy();

	// 0. Level Up cards: pick a random upgrade it can afford.
	for (int32 Index = 0; Index < Hand.Num(); ++Index)
	{
		const FGridfallCardSpec* Card = GridfallContent::FindCard(Hand[Index]);
		if (Card && Card->Type == EGridfallCardType::LevelUp)
		{
			TArray<int32> Choices = GridfallContent::GetUpgradeChoices(Card->EffectUnitType, Me->GetUnitLevel(Card->EffectUnitType), Me->GetOwnedUpgrades());
			Choices.RemoveAll([Energy](int32 UpgradeId) { return GridfallContent::GetUnitUpgradeSpecs()[UpgradeId].Cost > Energy; });
			if (Choices.Num() > 0)
			{
				GameMode->TryChooseUpgrade(Me, Index, Hand[Index], Choices[FMath::RandRange(0, Choices.Num() - 1)], Reason);
				return;
			}
		}
	}

	// 0b. Now and then, send an expedition into a side lane or upgrade the Core.
	const float ExpeditionCost = GridfallContent::GetRule(TEXT("ExpeditionCost"), 150.f);
	if (Energy >= ExpeditionCost + 60.f && FMath::FRand() < 0.2f)
	{
		const int32 Lane = FMath::RandBool() ? 0 : 2;
		if (GameMode->TrySendExpedition(Me, Lane, Reason) || GameMode->TrySendExpedition(Me, 2 - Lane, Reason))
		{
			return;
		}
	}
	// Unlock the next tier when there's energy to spare, so the bot gets its bigger units too.
	const int32 TierCost = AGridfallGameMode::GetTierUnlockCost(Me);
	if (TierCost >= 0 && Energy >= TierCost + 80.f && FMath::FRand() < 0.25f && GameMode->TryUnlockTier(Me, Reason))
	{
		return;
	}
	if (const AGridfallCore* MyCore = GameMode->FindCore(Me->GetTeam()))
	{
		const int32 CoreCost = MyCore->GetUpgradeCost();
		if (CoreCost >= 0 && Energy >= CoreCost + 100.f && FMath::FRand() < 0.15f && GameMode->TryUpgradeCore(Me, Reason))
		{
			return;
		}
	}

	// 1. Resource cards first: they pay for everything else.
	for (int32 Index = 0; Index < Hand.Num(); ++Index)
	{
		const FGridfallCardSpec* Card = GridfallContent::FindCard(Hand[Index]);
		if (Card && Card->Type == EGridfallCardType::Resource && Card->Cost <= Energy)
		{
			GameMode->TryPlayCard(Me, Index, Hand[Index], FVector::ZeroVector, Reason);
			return;
		}
	}

	// 2. Sometimes upgrade a building when energy is plentiful.
	if (Energy > 350.f && FMath::FRand() < 0.3f)
	{
		for (TActorIterator<AGridfallBuilding> It(GetWorld()); It; ++It)
		{
			const int32 Cost = It->GetUpgradeCost();
			if (It->GetOwnerState() == Me && Cost >= 0 && Cost <= Energy - 100.f)
			{
				GameMode->TryUpgradeBuilding(Me, *It, Reason);
				return;
			}
		}
	}

	// 3. Play a random affordable card.
	TArray<int32> Playable;
	for (int32 Index = 0; Index < Hand.Num(); ++Index)
	{
		const FGridfallCardSpec* Card = GridfallContent::FindCard(Hand[Index]);
		if (Card && Card->Type != EGridfallCardType::Resource && Card->Type != EGridfallCardType::LevelUp && Card->Cost <= Energy)
		{
			Playable.Add(Index);
		}
	}
	if (Playable.Num() == 0)
	{
		return;
	}

	const int32 HandIndex = Playable[FMath::RandRange(0, Playable.Num() - 1)];
	const FGridfallCardSpec* Card = GridfallContent::FindCard(Hand[HandIndex]);
	if (Card && Card->IsTargetedSpell())
	{
		// Spells wait for a good target.
		FVector SpellSpot;
		if (GameMode->FindSpellTarget(Me->GetTeam(), Hand[HandIndex], SpellSpot))
		{
			GameMode->TryPlayCard(Me, HandIndex, Hand[HandIndex], SpellSpot, Reason);
		}
		return;
	}
	const int32 Attempts = (Card && Card->Type == EGridfallCardType::Building) ? 8 : 1;
	for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
	{
		const FVector Spot = GameMode->GetArena()->GetRandomBuildLocation(Me->GetTeam());
		if (GameMode->TryPlayCard(Me, HandIndex, Hand[HandIndex], Spot, Reason))
		{
			return;
		}
	}
}

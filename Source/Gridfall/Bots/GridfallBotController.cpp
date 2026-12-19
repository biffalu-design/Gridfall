#include "Bots/GridfallBotController.h"

#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCore.h"
#include "Combat/GridfallUnit.h"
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
	SetDifficulty(Difficulty);
}

const TCHAR* AGridfallBotController::GetDifficultyName(int32 Level)
{
	switch (Level)
	{
	case 0: return TEXT("Easy");
	case 2: return TEXT("Hard");
	default: return TEXT("Normal");
	}
}

float AGridfallBotController::GetDifficultySetting(int32 Level, const TCHAR* Key)
{
	const int32 Clamped = FMath::Clamp(Level, 0, 2);
	struct FDefault { const TCHAR* Key; float Values[3]; };
	static const FDefault Defaults[] = {
		{ TEXT("ThinkInterval"),    { 3.f,   1.5f, 0.75f } }, // seconds between decisions
		{ TEXT("IncomeScale"),      { 0.8f,  1.f,  1.15f } }, // times the normal energy income
		{ TEXT("SkipChance"),       { 0.35f, 0.1f, 0.f } },   // chance to do nothing on a decision
		{ TEXT("SpellMinTargets"),  { 4.f,   3.f,  2.f } },   // enemies (or hurt friends) a spell must catch
		{ TEXT("ExpeditionChance"), { 0.1f,  0.2f, 0.35f } }, // chance per decision to send an expedition
		{ TEXT("UpgradeChance"),    { 0.5f,  1.f,  1.6f } },  // times the normal chance to unlock tiers / upgrade
		{ TEXT("SmartCards"),       { 0.f,   0.f,  1.f } },   // 1 = scores its cards instead of picking at random
	};
	float Default = 1.f;
	for (const FDefault& Entry : Defaults)
	{
		if (FCString::Stricmp(Entry.Key, Key) == 0)
		{
			Default = Entry.Values[Clamped];
			break;
		}
	}
	return GridfallContent::GetRule(*FString::Printf(TEXT("Bot%s%s"), GetDifficultyName(Clamped), Key), Default);
}

void AGridfallBotController::SetDifficulty(int32 Level)
{
	Difficulty = FMath::Clamp(Level, 0, 2);
	ThinkInterval = FMath::Max(0.2f, GetDifficultySetting(Difficulty, TEXT("ThinkInterval")));
	if (BotState)
	{
		BotState->SetIncomeScale(FMath::Max(0.f, GetDifficultySetting(Difficulty, TEXT("IncomeScale"))));
	}
	if (HasActorBegunPlay() && HasAuthority())
	{
		GetWorldTimerManager().SetTimer(ThinkTimer, this, &AGridfallBotController::Think, ThinkInterval, true, FMath::Min(2.f, ThinkInterval));
	}
}

float AGridfallBotController::ScoreCard(const FGridfallCardSpec& Card, int32 EnemyFlyers) const
{
	float CardScore = Card.Cost + Card.Tier * 30.f + FMath::FRandRange(0.f, 40.f);
	const FGridfallBuildingSpec* Building = Card.Type == EGridfallCardType::Building
		? (GridfallContent::GetBuildingSpecs().IsValidIndex(Card.BuildingType) ? &GridfallContent::GetBuildingSpecs()[Card.BuildingType] : nullptr)
		: nullptr;
	if (Building)
	{
		const FGridfallUnitSpec* Unit = GridfallContent::FindUnit(Building->UnitType);
		if (Unit)
		{
			// Answer enemy aircraft with units that can shoot them down.
			if (EnemyFlyers >= 3 && Unit->bCanHitAir)
			{
				CardScore += 150.f;
			}
		}
		else
		{
			// Defenses: worth it, but armies win games.
			CardScore *= 0.8f;
		}
	}
	else if (Card.Type == EGridfallCardType::Tactic || Card.Type == EGridfallCardType::Upgrade)
	{
		CardScore *= 0.9f;
	}
	return CardScore;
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

	// Easier bots hesitate now and then.
	if (FMath::FRand() < GetDifficultySetting(Difficulty, TEXT("SkipChance")))
	{
		return;
	}
	const float UpgradeScale = FMath::Max(0.f, GetDifficultySetting(Difficulty, TEXT("UpgradeChance")));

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
	if (Energy >= ExpeditionCost + 60.f && FMath::FRand() < GetDifficultySetting(Difficulty, TEXT("ExpeditionChance")))
	{
		const int32 Lane = FMath::RandBool() ? 0 : 2;
		if (GameMode->TrySendExpedition(Me, Lane, Reason) || GameMode->TrySendExpedition(Me, 2 - Lane, Reason))
		{
			return;
		}
	}
	// Unlock the next tier when there's energy to spare, so the bot gets its bigger units too.
	const int32 TierCost = AGridfallGameMode::GetTierUnlockCost(Me);
	if (TierCost >= 0 && Energy >= TierCost + 80.f && FMath::FRand() < 0.25f * UpgradeScale && GameMode->TryUnlockTier(Me, Reason))
	{
		return;
	}
	if (const AGridfallCore* MyCore = GameMode->FindCore(Me->GetTeam()))
	{
		const int32 CoreCost = MyCore->GetUpgradeCost();
		if (CoreCost >= 0 && Energy >= CoreCost + 100.f && FMath::FRand() < 0.15f * UpgradeScale && GameMode->TryUpgradeCore(Me, Reason))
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
	if (Energy > 350.f && FMath::FRand() < 0.3f * UpgradeScale)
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

	const int32 SpellMinTargets = FMath::Max(1, FMath::RoundToInt(GetDifficultySetting(Difficulty, TEXT("SpellMinTargets"))));
	int32 HandIndex = Playable[FMath::RandRange(0, Playable.Num() - 1)];
	if (GetDifficultySetting(Difficulty, TEXT("SmartCards")) > 0.f)
	{
		// Hard: weigh every playable card and take the best one.
		int32 EnemyFlyers = 0;
		for (TActorIterator<AGridfallUnit> It(GetWorld()); It; ++It)
		{
			const FGridfallUnitSpec* UnitSpec = GridfallContent::FindUnit(It->GetUnitType());
			if (It->IsAlive() && It->GetTeam() == GridfallTeams::GetOpponent(Me->GetTeam()) && UnitSpec && UnitSpec->bFlying)
			{
				++EnemyFlyers;
			}
		}
		float BestScore = -1.f;
		for (const int32 Candidate : Playable)
		{
			const FGridfallCardSpec* CandidateCard = GridfallContent::FindCard(Hand[Candidate]);
			if (!CandidateCard)
			{
				continue;
			}
			float CardScore = ScoreCard(*CandidateCard, EnemyFlyers);
			if (CandidateCard->IsTargetedSpell())
			{
				FVector Ignored;
				// A spell with a good target right now beats almost anything; without one it waits.
				CardScore = GameMode->FindSpellTarget(Me->GetTeam(), Hand[Candidate], Ignored, SpellMinTargets) ? 400.f : -1.f;
			}
			if (CardScore > BestScore)
			{
				BestScore = CardScore;
				HandIndex = Candidate;
			}
		}
		if (BestScore < 0.f)
		{
			return;
		}
	}
	const FGridfallCardSpec* Card = GridfallContent::FindCard(Hand[HandIndex]);
	if (Card && Card->IsTargetedSpell())
	{
		// Spells wait for a good target.
		FVector SpellSpot;
		if (GameMode->FindSpellTarget(Me->GetTeam(), Hand[HandIndex], SpellSpot, SpellMinTargets))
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

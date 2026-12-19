#include "Core/GridfallPlayerState.h"

#include "Combat/GridfallUnit.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallPlayerController.h"
#include "Net/UnrealNetwork.h"

namespace
{
	void Shuffle(TArray<int32>& Cards)
	{
		for (int32 Index = Cards.Num() - 1; Index > 0; --Index)
		{
			Cards.Swap(Index, FMath::RandRange(0, Index));
		}
	}
}

void AGridfallPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallPlayerState, Team);
	DOREPLIFETIME(AGridfallPlayerState, Energy);
	DOREPLIFETIME(AGridfallPlayerState, EnergyIncome);
	DOREPLIFETIME_CONDITION(AGridfallPlayerState, Hand, COND_OwnerOnly);
	DOREPLIFETIME(AGridfallPlayerState, UnitDeckCount);
	DOREPLIFETIME(AGridfallPlayerState, UnlockedTier);
	DOREPLIFETIME(AGridfallPlayerState, ResourceDeckCount);
	DOREPLIFETIME_CONDITION(AGridfallPlayerState, bNextDrawIsUnit, COND_OwnerOnly);
	DOREPLIFETIME(AGridfallPlayerState, UnitXP);
	DOREPLIFETIME(AGridfallPlayerState, UnitLevels);
	DOREPLIFETIME(AGridfallPlayerState, OwnedUpgrades);
	DOREPLIFETIME(AGridfallPlayerState, LeftExpeditionCount);
	DOREPLIFETIME(AGridfallPlayerState, RightExpeditionCount);
	DOREPLIFETIME(AGridfallPlayerState, bDeckReady);
}

void AGridfallPlayerState::SetupForMatch(EGridfallTeam InTeam)
{
	Team = InTeam;
	// Combat.csv can override the starting energy and the flat income.
	Energy = GridfallContent::GetRule(TEXT("StartingEnergy"), GridfallContent::StartingEnergy);
	EnergyIncome = GridfallContent::GetRule(TEXT("EnergyIncome"), GridfallContent::BaseEnergyIncome);

	// The starter deck until the player locks in their own in the pregame deck builder (bots keep it).
	UnitDeck = GridfallContent::MakeStarterUnitDeck();
	ResourceDeck = GridfallContent::MakeStarterResourceDeck();
	bDeckReady = false;

	const int32 UnitCount = GridfallContent::GetUnitSpecs().Num();
	UnitXP.Init(0.f, UnitCount);
	UnitLevels.Init(0, UnitCount);
	OwnedUpgrades.Reset();

	UnlockedTier = 1;
	DealOpeningHand();
}

void AGridfallPlayerState::UseCustomDecks(const TArray<int32>& UnitCards, const TArray<int32>& SupportCards)
{
	// A fresh start: both new decks, then a new hand.
	UnitDeck = UnitCards;
	ResourceDeck = SupportCards;
	bDeckReady = true;
	DealOpeningHand();
}

void AGridfallPlayerState::BecomeSpectator()
{
	Team = EGridfallTeam::None;
	UnitDeck.Reset();
	ResourceDeck.Reset();
	UnitDiscard.Reset();
	ResourceDiscard.Reset();
	Hand.Reset();
	Energy = 0.f;
	EnergyIncome = 0.f;
	bDeckReady = true;
	UpdateCounts();
}

void AGridfallPlayerState::DealOpeningHand()
{
	UnitDiscard.Reset();
	ResourceDiscard.Reset();
	Shuffle(UnitDeck);
	Shuffle(ResourceDeck);

	Hand.Reset();
	bNextDrawIsUnit = true;
	for (int32 Index = 0; Index < GridfallContent::HandSize; ++Index)
	{
		DrawCard();
	}
	UpdateCounts();
}

void AGridfallPlayerState::TickEnergy(float DeltaSeconds)
{
	const float Before = Energy;
	Energy = FMath::Min(Energy + EnergyIncome * IncomeScale * DeltaSeconds, GridfallContent::MaxEnergy);
	EnergyEarned += Energy - Before;
}

void AGridfallPlayerState::SpendEnergy(float Amount)
{
	EnergySpent += FMath::Min(Energy, FMath::Max(0.f, Amount));
	Energy = FMath::Max(0.f, Energy - Amount);
}

void AGridfallPlayerState::AddEnergy(float Amount)
{
	const float Before = Energy;
	Energy = FMath::Min(Energy + Amount, GridfallContent::MaxEnergy);
	EnergyEarned += FMath::Max(0.f, Energy - Before);
}

bool AGridfallPlayerState::CanDraw(int32 CardId) const
{
	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	return !Card || Card->Tier <= UnlockedTier;
}

void AGridfallPlayerState::UnlockNextTier()
{
	++UnlockedTier;
	// Higher-tier cards can be drawn from now on; top the hand back up.
	for (int32 Index = 0; Index < GridfallContent::HandSize && Hand.Num() < GridfallContent::HandSize; ++Index)
	{
		DrawCard();
	}
	UpdateCounts();
}

bool AGridfallPlayerState::IsUnitCard(int32 CardId) const
{
	return GridfallContent::IsUnitDeckCard(CardId);
}

void AGridfallPlayerState::AddUnitXP(int32 UnitType, float Amount)
{
	const FGridfallUnitSpec* Unit = GridfallContent::FindUnit(UnitType);
	if (!HasAuthority() || !Unit || Amount <= 0.f || !UnitXP.IsValidIndex(UnitType))
	{
		return;
	}

	UnitXP[UnitType] += Amount;
	while (UnitLevels[UnitType] < Unit->LevelXP.Num() && UnitXP[UnitType] >= Unit->LevelXP[UnitLevels[UnitType]])
	{
		++UnitLevels[UnitType];
		if (Unit->LevelUpCardId != INDEX_NONE)
		{
			// Goes straight into the hand, even past the usual hand size.
			Hand.Add(Unit->LevelUpCardId);
		}
		if (AGridfallPlayerController* OwningController = Cast<AGridfallPlayerController>(GetOwner()))
		{
			OwningController->ClientShowMessage(FString::Printf(TEXT("%s reached level %d! A Level Up card was added to your hand."),
				*Unit->Name, UnitLevels[UnitType]));
			OwningController->ClientPlayUISound(TEXT("LevelUp"));
		}
	}
}

void AGridfallPlayerState::ConsumeHandCard(int32 HandIndex)
{
	if (!Hand.IsValidIndex(HandIndex))
	{
		return;
	}

	const int32 CardId = Hand[HandIndex];
	Hand.RemoveAt(HandIndex);

	// Level Up and one-use cards are used up; everything else goes to its discard pile.
	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	if (!Card || (Card->Type != EGridfallCardType::LevelUp && !Card->bOneUse))
	{
		(IsUnitCard(CardId) ? UnitDiscard : ResourceDiscard).Add(CardId);
	}

	DrawCard();
	UpdateCounts();
}

void AGridfallPlayerState::DrawCard()
{
	if (Hand.Num() >= GridfallContent::HandSize)
	{
		return;
	}

	// Alternate decks. If the turn's deck has nothing left at all, draw from the other one.
	const bool bDrewPreferred = bNextDrawIsUnit
		? DrawFrom(UnitDeck, UnitDiscard)
		: DrawFrom(ResourceDeck, ResourceDiscard);

	if (!bDrewPreferred)
	{
		if (bNextDrawIsUnit)
		{
			DrawFrom(ResourceDeck, ResourceDiscard);
		}
		else
		{
			DrawFrom(UnitDeck, UnitDiscard);
		}
	}

	bNextDrawIsUnit = !bNextDrawIsUnit;
}

bool AGridfallPlayerState::DrawFrom(TArray<int32>& Pile, TArray<int32>& Discard)
{
	// The top card this player is allowed to draw: cards of tiers not unlocked yet stay in the deck.
	auto FindDrawable = [this, &Pile]()
	{
		for (int32 Index = Pile.Num() - 1; Index >= 0; --Index)
		{
			if (CanDraw(Pile[Index]))
			{
				return Index;
			}
		}
		return static_cast<int32>(INDEX_NONE);
	};

	int32 Found = FindDrawable();
	if (Found == INDEX_NONE && Discard.Num() > 0)
	{
		// Shuffle the discard pile back in and look again.
		Pile.Append(Discard);
		Discard.Reset();
		Shuffle(Pile);
		Found = FindDrawable();
	}
	if (Found == INDEX_NONE)
	{
		return false;
	}

	Hand.Add(Pile[Found]);
	Pile.RemoveAt(Found);
	return true;
}

void AGridfallPlayerState::UpdateCounts()
{
	UnitDeckCount = UnitDeck.Num();
	ResourceDeckCount = ResourceDeck.Num();
}

void AGridfallPlayerState::RefreshExpeditions()
{
	for (TArray<TWeakObjectPtr<AGridfallUnit>>* Expedition : { &LeftExpedition, &RightExpedition })
	{
		Expedition->RemoveAll([](const TWeakObjectPtr<AGridfallUnit>& Unit) { return !Unit.IsValid() || !Unit->IsAlive(); });
	}
	LeftExpeditionCount = LeftExpedition.Num();
	RightExpeditionCount = RightExpedition.Num();
}

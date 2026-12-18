#include "Core/GridfallPlayerState.h"

#include "Core/GridfallContent.h"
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
	DOREPLIFETIME(AGridfallPlayerState, ResourceDeckCount);
	DOREPLIFETIME_CONDITION(AGridfallPlayerState, bNextDrawIsUnit, COND_OwnerOnly);
}

void AGridfallPlayerState::SetupForMatch(EGridfallTeam InTeam)
{
	Team = InTeam;
	Energy = GridfallContent::StartingEnergy;
	EnergyIncome = GridfallContent::BaseEnergyIncome;

	UnitDeck = GridfallContent::MakeStarterUnitDeck();
	ResourceDeck = GridfallContent::MakeStarterResourceDeck();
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
	Energy = FMath::Min(Energy + EnergyIncome * DeltaSeconds, GridfallContent::MaxEnergy);
}

void AGridfallPlayerState::SpendEnergy(float Amount)
{
	Energy = FMath::Max(0.f, Energy - Amount);
}

void AGridfallPlayerState::AddEnergy(float Amount)
{
	Energy = FMath::Min(Energy + Amount, GridfallContent::MaxEnergy);
}

bool AGridfallPlayerState::IsUnitCard(int32 CardId) const
{
	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	return Card && Card->Type != EGridfallCardType::Resource;
}

void AGridfallPlayerState::ConsumeHandCard(int32 HandIndex)
{
	if (!Hand.IsValidIndex(HandIndex))
	{
		return;
	}

	const int32 CardId = Hand[HandIndex];
	Hand.RemoveAt(HandIndex);
	(IsUnitCard(CardId) ? UnitDiscard : ResourceDiscard).Add(CardId);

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
	if (Pile.Num() == 0 && Discard.Num() > 0)
	{
		Pile = MoveTemp(Discard);
		Discard.Reset();
		Shuffle(Pile);
	}

	if (Pile.Num() == 0)
	{
		return false;
	}

	Hand.Add(Pile.Pop());
	return true;
}

void AGridfallPlayerState::UpdateCounts()
{
	UnitDeckCount = UnitDeck.Num();
	ResourceDeckCount = ResourceDeck.Num();
}

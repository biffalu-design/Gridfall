#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Core/GridfallTypes.h"
#include "GridfallPlayerState.generated.h"

/**
 * Per-player match info: team, energy, and cards. Humans and bots both have
 * one. The server owns the decks; the hand is only sent to its owner.
 */
UCLASS()
class GRIDFALL_API AGridfallPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Shuffles the starter decks and deals the opening hand. */
	void SetupForMatch(EGridfallTeam InTeam);

	/** Server only. Adds income for this frame. */
	void TickEnergy(float DeltaSeconds);

	/** Server only. Removes a card from the hand, discards it, and draws a replacement. */
	void ConsumeHandCard(int32 HandIndex);

	/** Server only. */
	void SpendEnergy(float Amount);
	void AddEnergy(float Amount);
	void AddIncome(float Amount) { EnergyIncome += Amount; }

	bool IsUnitCard(int32 CardId) const;

	EGridfallTeam GetTeam() const { return Team; }
	float GetEnergy() const { return Energy; }
	float GetEnergyIncome() const { return EnergyIncome; }
	const TArray<int32>& GetHand() const { return Hand; }
	int32 GetUnitDeckCount() const { return UnitDeckCount; }
	int32 GetResourceDeckCount() const { return ResourceDeckCount; }
	bool IsNextDrawUnit() const { return bNextDrawIsUnit; }

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	EGridfallTeam Team = EGridfallTeam::None;

private:
	void DrawCard();
	bool DrawFrom(TArray<int32>& Pile, TArray<int32>& Discard);
	void UpdateCounts();

	UPROPERTY(Replicated)
	float Energy = 0.f;

	UPROPERTY(Replicated)
	float EnergyIncome = 0.f;

	UPROPERTY(Replicated)
	TArray<int32> Hand;

	UPROPERTY(Replicated)
	int32 UnitDeckCount = 0;

	UPROPERTY(Replicated)
	int32 ResourceDeckCount = 0;

	/** Draws alternate between the unit deck and the resource deck. */
	UPROPERTY(Replicated)
	bool bNextDrawIsUnit = true;

	// Server only.
	TArray<int32> UnitDeck;
	TArray<int32> UnitDiscard;
	TArray<int32> ResourceDeck;
	TArray<int32> ResourceDiscard;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Core/GridfallTypes.h"
#include "GridfallPlayerState.generated.h"

class AGridfallUnit;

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

	/** Server only. Swaps in the decks built before the match, and deals a fresh hand from them. */
	void UseCustomDecks(const TArray<int32>& UnitCards, const TArray<int32>& SupportCards);

	/** True once this player has locked in a deck in the pregame deck builder. */
	bool IsDeckReady() const { return bDeckReady; }

	/** Server only. Watching bots play: no team, no hand, no deck to build. */
	void BecomeSpectator();

	/** Server only. Bots on Easy/Hard earn a bit less/more income (1 = normal). */
	void SetIncomeScale(float Scale) { IncomeScale = Scale; }

	/** Match totals for the end screen. */
	float GetEnergyEarned() const { return EnergyEarned; }
	float GetEnergySpent() const { return EnergySpent; }
	int32 GetCardsPlayed() const { return CardsPlayed; }
	/** Server only. */
	void NoteCardPlayed() { ++CardsPlayed; }

	/** Server only. Adds income for this frame. */
	void TickEnergy(float DeltaSeconds);

	/** Server only. Removes a card from the hand, discards it, and draws a replacement. */
	void ConsumeHandCard(int32 HandIndex);

	/** Server only. */
	void SpendEnergy(float Amount);
	void AddEnergy(float Amount);
	void AddIncome(float Amount) { EnergyIncome += Amount; }

	/** True for unit deck cards (buildings that spawn units); the rest belong to the support deck. */
	bool IsUnitCard(int32 CardId) const;

	/** Highest card tier this player can draw (starts at 1; unlock more with energy). */
	int32 GetUnlockedTier() const { return UnlockedTier; }

	/** Server only. Raises the unlocked tier by one and fills the hand back up. */
	void UnlockNextTier();

	/** Server only. Units of this type earned XP; may level up and add a Level Up card to the hand. */
	void AddUnitXP(int32 UnitType, float Amount);

	/** Server only. Records a picked upgrade. */
	void AddUpgrade(int32 UpgradeId) { OwnedUpgrades.AddUnique(UpgradeId); }

	int32 GetUnitLevel(int32 UnitType) const { return UnitLevels.IsValidIndex(UnitType) ? UnitLevels[UnitType] : 0; }
	float GetUnitXP(int32 UnitType) const { return UnitXP.IsValidIndex(UnitType) ? UnitXP[UnitType] : 0.f; }
	const TArray<int32>& GetOwnedUpgrades() const { return OwnedUpgrades; }

	EGridfallTeam GetTeam() const { return Team; }
	float GetEnergy() const { return Energy; }
	float GetEnergyIncome() const { return EnergyIncome; }
	const TArray<int32>& GetHand() const { return Hand; }
	int32 GetUnitDeckCount() const { return UnitDeckCount; }
	int32 GetResourceDeckCount() const { return ResourceDeckCount; }
	bool IsNextDrawUnit() const { return bNextDrawIsUnit; }

	/** Server only. The units of this player's expedition in a side lane (0 = left, 2 = right). */
	TArray<TWeakObjectPtr<AGridfallUnit>>& GetExpeditionUnits(int32 Lane) { return Lane == 0 ? LeftExpedition : RightExpedition; }

	/** Living units of this player's expedition in a side lane (0 = left, 2 = right). 0 = none out. */
	int32 GetExpeditionCount(int32 Lane) const { return Lane == 0 ? LeftExpeditionCount : RightExpeditionCount; }

	/** Server only. Forgets dead expedition units and updates the counts. */
	void RefreshExpeditions();

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	EGridfallTeam Team = EGridfallTeam::None;

private:
	TArray<TWeakObjectPtr<AGridfallUnit>> LeftExpedition;
	TArray<TWeakObjectPtr<AGridfallUnit>> RightExpedition;

	UPROPERTY(Replicated)
	bool bDeckReady = false;

	float IncomeScale = 1.f;
	float EnergyEarned = 0.f;
	float EnergySpent = 0.f;
	int32 CardsPlayed = 0;

	/** Deals a new opening hand (discards are emptied first). */
	void DealOpeningHand();

	UPROPERTY(Replicated)
	int32 LeftExpeditionCount = 0;

	UPROPERTY(Replicated)
	int32 RightExpeditionCount = 0;

	void DrawCard();
	bool DrawFrom(TArray<int32>& Pile, TArray<int32>& Discard);
	void UpdateCounts();

	UPROPERTY(Replicated)
	float Energy = 0.f;

	UPROPERTY(Replicated)
	int32 UnlockedTier = 1;

	bool CanDraw(int32 CardId) const;

	UPROPERTY(Replicated)
	float EnergyIncome = 0.f;

	UPROPERTY(Replicated)
	TArray<int32> Hand;

	UPROPERTY(Replicated)
	int32 UnitDeckCount = 0;

	UPROPERTY(Replicated)
	int32 ResourceDeckCount = 0;

	/** XP and level per unit type (indexed like the unit specs). */
	UPROPERTY(Replicated)
	TArray<float> UnitXP;

	UPROPERTY(Replicated)
	TArray<int32> UnitLevels;

	/** Upgrade ids this player has picked. */
	UPROPERTY(Replicated)
	TArray<int32> OwnedUpgrades;

	/** Draws alternate between the unit deck and the resource deck. */
	UPROPERTY(Replicated)
	bool bNextDrawIsUnit = true;

	// Server only.
	TArray<int32> UnitDeck;
	TArray<int32> UnitDiscard;
	TArray<int32> ResourceDeck;
	TArray<int32> ResourceDiscard;
};

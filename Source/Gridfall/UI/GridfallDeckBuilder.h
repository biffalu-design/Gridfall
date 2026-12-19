#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AGridfallPlayerController;
class SWidget;
class SWrapBox;
class SVerticalBox;

/**
 * Pregame deck builder, shown full screen before the match starts (the match
 * waits until every human has locked in a deck).
 *
 * Left: your card collection, filtered by tier. Click a card to add a copy.
 * Right: the deck. Click a row to take a copy out. Play is enabled once the
 * deck follows the rules (Combat.csv DeckSize / MaxCopies). The deck is
 * remembered in Saved/Gridfall/Deck.csv for next time.
 *
 * Local only: Play sends the finished card list to the server, which checks
 * it again before using it.
 */
class GRIDFALL_API FGridfallDeckBuilder : public TSharedFromThis<FGridfallDeckBuilder>
{
public:
	/** InStatus: a note to show at the start (e.g. why the server turned the last deck down). */
	void Open(AGridfallPlayerController* InController, const FString& InStatus = FString());
	void Close();
	bool IsOpen() const { return Root.IsValid(); }

private:
	TSharedRef<SWidget> MakeCardTile(int32 CardId);
	void RefreshCollection();
	void RefreshDeckList();

	void AddCard(int32 CardId);
	void RemoveCard(int32 CardId);
	void SetTierFilter(int32 Tier);
	void UseStarterDeck();
	void ClearDeck();
	void Submit(bool bThenSandbox);

	int32 CountOf(int32 CardId) const;
	bool IsDeckOk(FString* OutProblem = nullptr) const;
	FText GetCountText() const;
	FText GetTierSummaryText() const;
	FText GetStatusText() const;

	TWeakObjectPtr<AGridfallPlayerController> OwningController;
	TSharedPtr<SWidget> Root;
	TSharedPtr<SWrapBox> CollectionBox;
	TSharedPtr<SVerticalBox> DeckListBox;

	TArray<int32> Deck;
	int32 TierFilter = 0; // 0 = all tiers
	FString Status;
};

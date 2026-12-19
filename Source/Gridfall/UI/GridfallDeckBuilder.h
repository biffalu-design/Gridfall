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
 * waits until every human has locked in their decks).
 *
 * Left: the unit deck (buildings that spawn units). Middle: your card
 * collection, filtered by tier; click a card to add a copy to the deck it
 * belongs in. Right: the support deck (defenses, spells, upgrades, economy).
 * Click a deck row to take a copy out. Play is enabled once both decks follow
 * the rules (Combat.csv DeckSize / SupportDeckSize / MaxCopies). The decks are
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
	void RefreshDeckLists();
	void FillDeckList(SVerticalBox& List, const TArray<int32>& Cards);
	TSharedRef<SWidget> MakeDeckPanel(bool bUnitDeck);

	void AddCard(int32 CardId);
	void RemoveCard(int32 CardId);
	void SetTierFilter(int32 Tier);
	void UseStarterDeck();
	void ClearDeck();
	void Submit(bool bThenSandbox);
	/** Sit out and watch two bots fight two bots. */
	void WatchBots();
	/** 0 = Easy, 1 = Normal, 2 = Hard; remembered in GameUserSettings.ini. */
	void SetBotDifficulty(int32 Level);
	TSharedRef<SWidget> MakeBotRow();

	int32 CountOf(int32 CardId) const;
	bool IsDeckOk(FString* OutProblem = nullptr) const;
	FText GetCountText(bool bUnitDeck) const;
	FText GetSummaryText(bool bUnitDeck) const;
	FText GetStatusText() const;

	TWeakObjectPtr<AGridfallPlayerController> OwningController;
	TSharedPtr<SWidget> Root;
	TSharedPtr<SWrapBox> CollectionBox;
	TSharedPtr<SVerticalBox> UnitListBox;
	TSharedPtr<SVerticalBox> SupportListBox;

	TArray<int32> UnitCards;
	TArray<int32> SupportCards;
	int32 TierFilter = 0; // 0 = all tiers
	int32 BotDifficulty = 1;
	FString Status;
};

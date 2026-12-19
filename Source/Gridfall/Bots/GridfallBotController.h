#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Controller.h"
#include "Core/GridfallTypes.h"
#include "GridfallBotController.generated.h"

class AGridfallPlayerState;

/**
 * A computer player. It has its own player state, energy and decks, and
 * plays cards through the same game mode rules as a human. Used for testing
 * and, later, tutorials and filling empty seats.
 */
UCLASS()
class GRIDFALL_API AGridfallBotController : public AController
{
	GENERATED_BODY()

public:
	AGridfallBotController();

	/** Server only. Creates this bot's player state and joins it to a team. */
	void SetupBot(EGridfallTeam Team, const FString& BotName = TEXT("Bot"));

	AGridfallPlayerState* GetBotState() const { return BotState; }

	/**
	 * Server only. 0 = Easy, 1 = Normal, 2 = Hard. Sets how often it thinks, its income,
	 * how often it hesitates, how picky it is with spells, and whether it picks cards
	 * smartly (Hard) or at random. Numbers come from Combat.csv (BotEasyThinkInterval...).
	 */
	void SetDifficulty(int32 Level);
	int32 GetDifficulty() const { return Difficulty; }

	/** Display names for the difficulty levels. */
	static const TCHAR* GetDifficultyName(int32 Level);

	/** A difficulty setting from Combat.csv (Bot<Easy|Normal|Hard><Key>), with built-in defaults. */
	static float GetDifficultySetting(int32 Level, const TCHAR* Key);

	/** Seconds between decisions. */
	UPROPERTY(EditAnywhere, Category = "Bot")
	float ThinkInterval = 1.5f;

protected:
	virtual void BeginPlay() override;

private:
	void Think();

	/** Hard bots: how much it wants to play this card right now (higher = better). Negative = don't. */
	float ScoreCard(const struct FGridfallCardSpec& Card, int32 EnemyFlyers) const;

	int32 Difficulty = 1;

	FTimerHandle ThinkTimer;

	UPROPERTY()
	TObjectPtr<AGridfallPlayerState> BotState;
};

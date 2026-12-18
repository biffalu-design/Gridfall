#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Core/GridfallTypes.h"
#include "GridfallGameMode.generated.h"

class AGridfallArena;

/**
 * Runs a Gridfall match. Lives only on the server (or the host), which is
 * the single source of truth for everything that happens in a match.
 */
UCLASS()
class GRIDFALL_API AGridfallGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGridfallGameMode();

	virtual void StartPlay() override;
	virtual void PostLogin(APlayerController* NewPlayer) override;

	/**
	 * Places a building if the spot is legal. Placer is null for the bot.
	 * On failure, OutReason says why in words a player can read.
	 */
	bool TryPlaceBuilding(AController* Placer, EGridfallTeam Team, int32 BuildingType, const FVector& Location, FString& OutReason);

	/** Called by a Core when it is destroyed. */
	void OnCoreDestroyed(EGridfallTeam LosingTeam);

	/** Most buildings one player may have at once. */
	UPROPERTY(EditAnywhere, Category = "Match")
	int32 MaxBuildingsPerPlayer = 10;

	/** Seconds between the bot's building placements. */
	UPROPERTY(EditAnywhere, Category = "Bot")
	float BotBuildInterval = 7.f;

private:
	void RunBot();

	TWeakObjectPtr<AGridfallArena> Arena;
	FTimerHandle BotTimer;
};

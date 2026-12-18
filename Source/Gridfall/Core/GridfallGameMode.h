#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Core/GridfallTypes.h"
#include "GridfallGameMode.generated.h"

class AGridfallArena;
class AGridfallBuilding;
class AGridfallPlayerState;

/**
 * Runs a Gridfall match. Lives only on the server (or the host), which is
 * the single source of truth: every card play, upgrade and sale from humans
 * and bots alike goes through here and is checked against the rules.
 */
UCLASS()
class GRIDFALL_API AGridfallGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGridfallGameMode();

	virtual void StartPlay() override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Tick(float DeltaSeconds) override;

	/**
	 * Plays the card at HandIndex. CardId must match what is in that slot.
	 * Location is only used by building cards. On failure, OutReason says why.
	 */
	bool TryPlayCard(AGridfallPlayerState* Player, int32 HandIndex, int32 CardId, const FVector& Location, FString& OutReason);

	bool TryUpgradeBuilding(AGridfallPlayerState* Player, AGridfallBuilding* Building, FString& OutReason);
	bool TrySellBuilding(AGridfallPlayerState* Player, AGridfallBuilding* Building, FString& OutReason);

	/** Called by a Core when it is destroyed. */
	void OnCoreDestroyed(EGridfallTeam LosingTeam);

	/** Team-wide effects from Tactic and Upgrade cards. */
	float GetAttackSpeedMultiplier(EGridfallTeam Team, int32 UnitType) const;
	float GetDamageTakenMultiplier(EGridfallTeam Team, int32 UnitType) const;

	AGridfallArena* GetArena() const { return Arena.Get(); }

	/** Most buildings one player may have at once. */
	UPROPERTY(EditAnywhere, Category = "Match")
	int32 MaxBuildingsPerPlayer = 10;

private:
	bool CanPlaceBuilding(AGridfallPlayerState* Player, int32 BuildingType, const FVector& Location, FString& OutReason) const;
	void PlaceBuilding(AGridfallPlayerState* Player, int32 BuildingType, int32 CardId, const FVector& Location);
	void SpawnBot(EGridfallTeam Team);

	static int32 TeamIndex(EGridfallTeam Team) { return static_cast<int32>(Team); }

	TWeakObjectPtr<AGridfallArena> Arena;

	/** World time when each team's Overclock ends, indexed by team. */
	float OverclockEndTime[3] = { 0.f, 0.f, 0.f };
	bool bHasNeuralLink[3] = { false, false, false };
};

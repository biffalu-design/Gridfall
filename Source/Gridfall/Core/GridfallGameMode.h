#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Core/GridfallTypes.h"
#include "GridfallGameMode.generated.h"

class AGridfallArena;
class AGridfallBuilding;
class AGridfallPlayerState;
struct FGridfallCardSpec;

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

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Tick(float DeltaSeconds) override;

	/**
	 * Plays the card at HandIndex. CardId must match what is in that slot.
	 * Location is only used by building cards. On failure, OutReason says why.
	 */
	bool TryPlayCard(AGridfallPlayerState* Player, int32 HandIndex, int32 CardId, const FVector& Location, FString& OutReason);

	/** Plays a Level Up card by picking one of its upgrades (an index into the unit upgrade specs). */
	bool TryChooseUpgrade(AGridfallPlayerState* Player, int32 HandIndex, int32 CardId, int32 UpgradeId, FString& OutReason);

	bool TryUpgradeBuilding(AGridfallPlayerState* Player, AGridfallBuilding* Building, FString& OutReason);
	bool TrySellBuilding(AGridfallPlayerState* Player, AGridfallBuilding* Building, FString& OutReason);

	/**
	 * Sends an expedition into a side lane (0 = left, 2 = right): one squad of
	 * each unit type the player's buildings make (or the Core's wave if they
	 * have none). Only one expedition per lane at a time.
	 */
	bool TrySendExpedition(AGridfallPlayerState* Player, int32 Lane, FString& OutReason);

	/** Raises the player's team Core by one level (Data/Core.csv). */
	bool TryUpgradeCore(AGridfallPlayerState* Player, FString& OutReason);

	/**
	 * Unlocks the player's next card tier for energy (Combat.csv Tier2UnlockCost...),
	 * so those cards can be drawn from their deck.
	 */
	bool TryUnlockTier(AGridfallPlayerState* Player, FString& OutReason);

	/**
	 * Pregame: a human locks in the deck they built. Once every human has, the
	 * match starts. False (with OutReason) if the deck breaks the rules.
	 */
	bool SubmitDeck(AGridfallPlayerState* Player, const TArray<int32>& UnitCards, const TArray<int32>& SupportCards, FString& OutReason);

	/**
	 * Where a targeted spell would do the most good for Team right now (bots use this):
	 * the biggest visible enemy group, or your hurt units for heals. False if nothing's worth it.
	 */
	bool FindSpellTarget(EGridfallTeam Team, int32 CardId, FVector& OutLocation) const;

	/** Sandbox: turns it on or off. Either way the field is cleared of units. */
	void SetSandbox(bool bOn);

	/**
	 * Sandbox: spawns Count squads of UnitType in the middle lane, for the player's
	 * team or (bEnemy) the other team. The two sides start a little apart and close in.
	 */
	void SandboxSpawn(AGridfallPlayerState* Player, int32 UnitType, int32 Count, bool bEnemy, const TArray<int32>& Upgrades);

	/** Sandbox: one +/- click on a unit type's stat. Living units of that type change right away. */
	void SandboxAdjustStat(int32 UnitType, int32 Stat, int32 Direction);
	/** Sets a tunable stat to an exact value (typed in the sandbox). */
	void SandboxSetStat(int32 UnitType, int32 Stat, float Value);

	/** Sandbox: writes a unit type's current stats into Data/Units.csv. */
	bool SandboxSaveStats(int32 UnitType, FString& OutMessage);

	/** Removes every unit, mine and flare. */
	void ClearUnits();

	/** Energy to unlock the player's next tier, or -1 if they have every tier. */
	static int32 GetTierUnlockCost(const AGridfallPlayerState* Player);

	/** The team's Core, if it's still standing. */
	class AGridfallCore* FindCore(EGridfallTeam Team) const;

	/** Called by a Core when it is destroyed. */
	void OnCoreDestroyed(EGridfallTeam LosingTeam);

	/** Called by a neutral camp when it is destroyed: rewards the team that finished it and schedules its return. */
	void OnNeutralDestroyed(int32 NeutralType, int32 SpotIndex, EGridfallTeam KillerTeam);

	/** Team-wide effects from Tactic and Upgrade cards. */
	float GetAttackSpeedMultiplier(EGridfallTeam Team, int32 UnitType) const;
	float GetDamageTakenMultiplier(EGridfallTeam Team, int32 UnitType) const;

	AGridfallArena* GetArena() const { return Arena.Get(); }

	/** Most buildings one player may have at once. */
	UPROPERTY(EditAnywhere, Category = "Match")
	int32 MaxBuildingsPerPlayer = 10;

private:
	/** Drops a targeted spell card's area on the map. */
	void CastSpell(AGridfallPlayerState* Player, int32 CardId, const FVector& Location);
	bool CanPlaceBuilding(AGridfallPlayerState* Player, int32 BuildingType, const FVector& Location, FString& OutReason) const;
	void PlaceBuilding(AGridfallPlayerState* Player, int32 BuildingType, int32 CardId, const FVector& Location);
	void SpawnBot(EGridfallTeam Team, const FString& BotName);
	void SpawnNeutrals();
	void SpawnNeutralAt(int32 SpotIndex);

	/** Gives every player on Team the effect of a card (neutral camp rewards). */
	void GrantCardEffect(EGridfallTeam Team, int32 CardId);

	/** Shield Surge and similar: gives every living unit on a team extra shield for a while. */
	void ApplyCardShield(EGridfallTeam Team, const FGridfallCardSpec& Card);

	/** Tells every human player something. */
	void BroadcastMessage(const FString& Message);

	/** A spot that holds a neutral camp. */
	struct FNeutralSpot
	{
		int32 NeutralType = INDEX_NONE;
		FVector Location = FVector::ZeroVector;
		float RespawnAt = -1.f; // world time to bring it back; negative = not waiting
	};
	TArray<FNeutralSpot> NeutralSpots;

	static int32 TeamIndex(EGridfallTeam Team) { return static_cast<int32>(Team); }

	TWeakObjectPtr<AGridfallArena> Arena;

	/** Problems found in Data/*.csv, shown on screen when play starts. */
	TArray<FString> DataProblems;

	/** A boost from an Upgrade (permanent) or Tactic (timed) card. */
	struct FActiveBoost
	{
		int32 CardId = INDEX_NONE;
		float EndTime = -1.f; // world time it wears off; negative = permanent
	};

	/** Active boosts, indexed by team. */
	TArray<FActiveBoost> Boosts[4];

	/** Calls Visit for each boost on Team that applies to UnitType right now. */
	template <typename VisitorType>
	void ForEachBoost(EGridfallTeam Team, int32 UnitType, VisitorType&& Visit) const;
};

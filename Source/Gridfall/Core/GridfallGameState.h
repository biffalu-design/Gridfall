#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Core/GridfallTypes.h"
#include "Engine/NetSerialization.h"
#include "GridfallGameState.generated.h"

/** A neutral camp spot, for the HUD labels (name, reward, respawn countdown). */
USTRUCT()
struct FGridfallCampState
{
	GENERATED_BODY()

	UPROPERTY()
	FVector_NetQuantize Location = FVector::ZeroVector;

	UPROPERTY()
	int32 NeutralType = INDEX_NONE;

	/** Server world time the camp comes back, or -1 while it stands. */
	UPROPERTY()
	float RespawnAt = -1.f;
};

/** Match state shared with every player. */
UCLASS()
class GRIDFALL_API AGridfallGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool IsMatchOver() const { return WinningTeam != EGridfallTeam::None; }

	/** Sandbox: bots, Core waves and buildings stop; players spawn units by hand to test them. */
	bool IsSandbox() const { return bSandbox; }

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	bool bSandbox = false;

	/** Pregame: every human is still building a deck. Nothing moves, spawns or earns energy until they're all ready. */
	bool IsPregame() const { return bPregame; }

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	bool bPregame = true;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	EGridfallTeam WinningTeam = EGridfallTeam::None;

	/** End-of-match stats, one line each (filled in when the match ends). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	TArray<FString> ResultLines;

	/** Balance simulator progress shown in the sandbox panel (empty = not running). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	FString BalanceStatus;

	/** Every neutral camp spot and whether it's standing. */
	UPROPERTY(Replicated)
	TArray<FGridfallCampState> Camps;

	/** True when the human is watching bots play (both teams are bots). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	bool bSpectating = false;
};

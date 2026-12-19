#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Core/GridfallTypes.h"
#include "GridfallGameState.generated.h"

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
};

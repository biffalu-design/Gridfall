#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GridfallGameMode.generated.h"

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
};

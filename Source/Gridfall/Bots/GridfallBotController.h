#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Controller.h"
#include "GridfallBotController.generated.h"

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

	/** Seconds between decisions. */
	UPROPERTY(EditAnywhere, Category = "Bot")
	float ThinkInterval = 1.5f;

protected:
	virtual void BeginPlay() override;

private:
	void Think();

	FTimerHandle ThinkTimer;
};

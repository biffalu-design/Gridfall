#pragma once

#include "CoreMinimal.h"
#include "Combat/GridfallCombatant.h"
#include "GridfallCore.generated.h"

/** A team's Core. Destroy the enemy's to win the match. */
UCLASS()
class GRIDFALL_API AGridfallCore : public AGridfallCombatant
{
	GENERATED_BODY()

public:
	AGridfallCore();

protected:
	virtual void BeginPlay() override;
	virtual void OnDeath() override;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Core/GridfallTypes.h"
#include "GridfallPlayerState.generated.h"

/** Per-player match info that everyone can see. */
UCLASS()
class GRIDFALL_API AGridfallPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	EGridfallTeam Team = EGridfallTeam::None;
};

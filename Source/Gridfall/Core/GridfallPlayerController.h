#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GridfallPlayerController.generated.h"

/** One per player. Will later send card plays to the server. */
UCLASS()
class GRIDFALL_API AGridfallPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGridfallPlayerController();

protected:
	virtual void BeginPlay() override;
};

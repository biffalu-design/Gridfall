#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GridfallHUD.generated.h"

/** Placeholder text HUD until we build real UI screens. */
UCLASS()
class GRIDFALL_API AGridfallHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};

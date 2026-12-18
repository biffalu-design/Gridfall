#include "Core/GridfallGameMode.h"

#include "Camera/GridfallCameraPawn.h"
#include "Core/GridfallPlayerController.h"
#include "Map/GridfallArena.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"

AGridfallGameMode::AGridfallGameMode()
{
	DefaultPawnClass = AGridfallCameraPawn::StaticClass();
	PlayerControllerClass = AGridfallPlayerController::StaticClass();
}

void AGridfallGameMode::StartPlay()
{
	Super::StartPlay();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Build the test map if the level doesn't already contain one.
	bool bHasArena = false;
	for (TActorIterator<AGridfallArena> It(World); It; ++It)
	{
		bHasArena = true;
		break;
	}

	if (!bHasArena)
	{
		World->SpawnActor<AGridfallArena>(AGridfallArena::StaticClass(), FTransform::Identity);
	}

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 15.f, FColor::Cyan,
			TEXT("Gridfall prototype: WASD or arrow keys to pan, mouse wheel to zoom."));
	}
}

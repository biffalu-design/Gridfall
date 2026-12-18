#include "Combat/GridfallCore.h"

#include "Core/GridfallGameMode.h"
#include "Engine/World.h"

AGridfallCore::AGridfallCore()
{
	SetBodyShape(true, FVector(700.f, 700.f, 900.f), 20.f);
	SetModel(GridfallModels::GetCoreModel());
}

void AGridfallCore::OnDeath()
{
	// The Core stays on the map as a dark wreck; the game mode ends the match.
	MulticastShowExplosion(GetAimPoint(), 900.f, FLinearColor(1.f, 0.5f, 0.1f));
	if (AGridfallGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AGridfallGameMode>() : nullptr)
	{
		GameMode->OnCoreDestroyed(Team);
	}
}

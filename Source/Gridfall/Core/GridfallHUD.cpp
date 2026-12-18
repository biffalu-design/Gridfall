#include "Core/GridfallHUD.h"

#include "Core/GridfallContent.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallPlayerController.h"
#include "Core/GridfallPlayerState.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"

void AGridfallHUD::DrawHUD()
{
	Super::DrawHUD();

	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	if (!PC || !Canvas || !GEngine)
	{
		return;
	}

	UFont* Font = GEngine->GetMediumFont();
	UFont* BigFont = GEngine->GetLargeFont();
	float Y = 40.f;

	DrawText(TEXT("Choose a building:"), FLinearColor::White, 40.f, Y, Font);
	Y += 26.f;

	const TArray<FGridfallBuildingSpec>& Buildings = GridfallContent::GetBuildingSpecs();
	for (int32 Index = 0; Index < Buildings.Num(); ++Index)
	{
		const FGridfallBuildingSpec& Building = Buildings[Index];
		const FGridfallUnitSpec* Unit = GridfallContent::FindUnit(Building.UnitType);
		const bool bSelected = (Index == PC->GetSelectedBuilding());

		const FString Line = FString::Printf(TEXT("%s [%d] %s  (spawns a %s every %.0fs)"),
			bSelected ? TEXT(">") : TEXT(" "), Index + 1, *Building.Name,
			Unit ? *Unit->Name : TEXT("unit"), Building.SpawnInterval);

		DrawText(Line, bSelected ? FLinearColor::Yellow : FLinearColor(0.8f, 0.8f, 0.8f), 40.f, Y, Font);
		Y += 24.f;
	}

	Y += 10.f;
	DrawText(TEXT("Left click inside your blue build areas to place it.  WASD: pan   Mouse wheel: zoom"),
		FLinearColor(0.6f, 0.6f, 0.6f), 40.f, Y, Font);
	Y += 34.f;

	const FString Status = PC->GetStatusMessage();
	if (!Status.IsEmpty())
	{
		DrawText(Status, FLinearColor(0.4f, 0.9f, 1.f), 40.f, Y, Font);
	}

	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	if (MatchState && MatchState->IsMatchOver())
	{
		const AGridfallPlayerState* MyState = PC->GetPlayerState<AGridfallPlayerState>();
		const bool bWon = MyState && MyState->Team == MatchState->WinningTeam;
		const FString Result = bWon ? TEXT("VICTORY") : TEXT("DEFEAT");
		const float Scale = 4.f;

		float Width = 0.f;
		float Height = 0.f;
		GetTextSize(Result, Width, Height, BigFont, Scale);
		DrawText(Result, bWon ? FLinearColor(0.3f, 1.f, 0.4f) : FLinearColor(1.f, 0.3f, 0.2f),
			(Canvas->ClipX - Width) * 0.5f, Canvas->ClipY * 0.3f, BigFont, Scale);
	}
}

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GridfallHUD.generated.h"

/** Placeholder HUD drawn with simple shapes and text, until we build real UI screens. */
UCLASS()
class GRIDFALL_API AGridfallHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	/** Screen rectangle of a card in the hand. Shared with the player controller for clicks. */
	static FBox2D GetCardRect(int32 Index, int32 Count, const FVector2D& ViewportSize);

	/** Screen rectangle of an upgrade choice shown above the hand. */
	static FBox2D GetChoiceRect(int32 Index, int32 Count, const FVector2D& ViewportSize);

private:
	/** Darkens the parts of the map your team can't see (fog of war). */
	void DrawFog();

	void DrawCards();
	void DrawUpgradeChoices();
	void DrawUnitLevels(float Y);
	void DrawTopPanel();
	void DrawSelectedBuilding();
	void DrawResult();

	/** Draws text wrapped to a width. Returns the height used. */
	float DrawWrappedText(const FString& Text, const FLinearColor& Color, float X, float Y, float MaxWidth, class UFont* Font, float Scale);
};

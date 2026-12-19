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

	/** Clickable buttons at the bottom left. */
	static constexpr int32 ButtonExpeditionLeft = 0;
	static constexpr int32 ButtonExpeditionRight = 1;
	static constexpr int32 ButtonUpgradeCore = 2;
	static constexpr int32 ButtonUnlockTier = 3;
	static constexpr int32 ActionButtonCount = 4;

	/** Sandbox button (top right) and panel elements. */
	static constexpr int32 SandboxToggle = 0;
	static constexpr int32 SandboxYourPrev = 1;
	static constexpr int32 SandboxYourNext = 2;
	static constexpr int32 SandboxYourLess = 3;
	static constexpr int32 SandboxYourMore = 4;
	static constexpr int32 SandboxEnemyPrev = 5;
	static constexpr int32 SandboxEnemyNext = 6;
	static constexpr int32 SandboxEnemyLess = 7;
	static constexpr int32 SandboxEnemyMore = 8;
	static constexpr int32 SandboxSpawnBoth = 9;
	static constexpr int32 SandboxSpawnYours = 10;
	static constexpr int32 SandboxSpawnEnemy = 11;
	static constexpr int32 SandboxClear = 12;
	static constexpr int32 SandboxIdeas = 13;
	static constexpr int32 SandboxBalanceOne = 14; // balance simulator: your unit vs every other unit
	static constexpr int32 SandboxBalanceAll = 15; // balance simulator: every unit vs every unit
	static constexpr int32 SandboxElementCount = 16;
	static constexpr int32 SandboxPanel = 16; // the whole panel's background

	/** Sandbox stat editor: side toggle, save button, the panel, and a -/+ pair per stat. */
	static constexpr int32 StatEditSide = 0;
	static constexpr int32 StatSave = 1;
	static constexpr int32 StatPanel = 2;
	static constexpr int32 StatMinusBase = 10; // stat N: minus = 10 + 2N, plus = 11 + 2N
	static constexpr int32 StatValueBase = 5000; // stat N's value (click to type a number) = 5000 + N
	static FBox2D GetStatEditorRect(int32 Element, const FVector2D& ViewportSize, int32 StatCount);

	/** Upgrades the sandbox offers for a unit type (ids into GetUnitUpgradeSpecs), in file order. */
	static TArray<int32> GetSandboxUpgradeChoices(int32 UnitType);
	/** Screen rectangle of one upgrade toggle under the sandbox panel. YourCount = toggles in the "yours" list. */
	static FBox2D GetSandboxUpgradeRect(int32 Side, int32 Index, int32 YourCount, const FVector2D& ViewportSize);

	/** Screen rectangle of a sandbox element. Shared with the player controller for clicks. */
	static FBox2D GetSandboxRect(int32 Element, const FVector2D& ViewportSize);

	/** Screen rectangle of an action button. Shared with the player controller for clicks. */
	static FBox2D GetActionButtonRect(int32 Button, const FVector2D& ViewportSize);

	/** The two draw piles beside the hand: unit deck on the left, support deck on the right. */
	static FBox2D GetDeckPileRect(bool bUnitDeck, int32 HandCount, const FVector2D& ViewportSize);

	/** The minimap at the bottom right, sized to the map's shape. Shared with the player controller for clicks. */
	static FBox2D GetMinimapRect(const FVector2D& ViewportSize, const FVector2D& MapSize);
	/** A point on the minimap as a ground position (X, Y). */
	static FVector2D MinimapToWorld(const FVector2D& ScreenPoint, const FBox2D& MinimapRect, const FVector2D& MapSize);

	/** Screen rectangle of an upgrade choice shown above the hand. */
	static FBox2D GetChoiceRect(int32 Index, int32 Count, const FVector2D& ViewportSize);

private:
	/** Portrait and stats of the unit you clicked on (bottom middle). */
	void DrawSelectedUnit();
	/** Victory/Defeat sound once, and an alarm when your Core is being hit. */
	void UpdateSoundCues();
	bool bResultSoundPlayed = false;
	float LastCoreHealth = -1.f;
	double LastCoreAlertTime = -1000.0;
	/** Neutral camp labels in the world: name and reward, or when it comes back. */
	void DrawCampLabels();
	/** Points the portrait camera at a unit and returns its picture, or null. */
	class UTextureRenderTarget2D* UpdatePortrait(class AGridfallUnit* Unit);

	UPROPERTY(Transient)
	TObjectPtr<class ASceneCapture2D> PortraitCapture;
	UPROPERTY(Transient)
	TObjectPtr<class UTextureRenderTarget2D> PortraitTarget;

	/** Darkens the parts of the map your team can't see (fog of war). */
	void DrawFog();

	void DrawCards();
	void DrawDeckPiles();
	/** While a targeted spell card is picked: its area under the mouse. */
	void DrawSpellAim();
	/** Health (green to red), shield (blue) and armor (yellow) bars over units, buildings and Cores. */
	void DrawHealthBars();
	void DrawMinimap();
	/** Draws an empty rectangle. */
	void DrawFrame(const FLinearColor& Color, const FBox2D& Rect, float Thickness);
	void DrawActionButtons();
	void DrawSandbox();
	void DrawStatEditor();
	void DrawUpgradeChoices();
	void DrawUnitLevels(float Y);
	void DrawTopPanel();
	void DrawSelectedBuilding();
	void DrawResult();

	/** Draws text wrapped to a width. Returns the height used. */
	float DrawWrappedText(const FString& Text, const FLinearColor& Color, float X, float Y, float MaxWidth, class UFont* Font, float Scale);
};

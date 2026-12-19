#include "Core/GridfallHUD.h"

#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCore.h"
#include "Combat/GridfallNeutral.h"
#include "EngineUtils.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallPlayerController.h"
#include "Core/GridfallPlayerState.h"
#include "Core/GridfallSound.h"
#include "CanvasItem.h"
#include "Combat/GridfallUnit.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Map/GridfallArena.h"
#include "Map/GridfallVision.h"
#include "RenderUtils.h"

namespace
{
	const FVector2D CardSize(180.f, 230.f);
	constexpr float CardGap = 14.f;
	constexpr float CardBottomMargin = 20.f;
	constexpr float CardPadding = 10.f;

	/** Dark body color for a card, tinted by its category (Unit, Defense, Spell...). */
	FLinearColor CardColor(const FGridfallCardSpec& Card)
	{
		FLinearColor Body = GridfallContent::GetCardCategoryColor(GridfallContent::GetCardCategory(Card)) * 0.26f;
		Body.A = 0.93f;
		return Body;
	}
}

FBox2D AGridfallHUD::GetCardRect(int32 Index, int32 Count, const FVector2D& ViewportSize)
{
	const float TotalWidth = Count * CardSize.X + FMath::Max(0, Count - 1) * CardGap;
	const float Left = (ViewportSize.X - TotalWidth) * 0.5f + Index * (CardSize.X + CardGap);
	const float Top = ViewportSize.Y - CardBottomMargin - CardSize.Y;
	return FBox2D(FVector2D(Left, Top), FVector2D(Left + CardSize.X, Top + CardSize.Y));
}

FBox2D AGridfallHUD::GetDeckPileRect(bool bUnitDeck, int32 HandCount, const FVector2D& ViewportSize)
{
	const FVector2D PileSize(120.f, 160.f);
	const float HandWidth = HandCount * CardSize.X + FMath::Max(0, HandCount - 1) * CardGap;
	const float HandLeft = (ViewportSize.X - HandWidth) * 0.5f;
	const float Gap = 30.f;
	const float Left = bUnitDeck ? HandLeft - Gap - PileSize.X : HandLeft + HandWidth + Gap;
	const float Top = ViewportSize.Y - CardBottomMargin - PileSize.Y;
	return FBox2D(FVector2D(Left, Top), FVector2D(Left + PileSize.X, Top + PileSize.Y));
}

FBox2D AGridfallHUD::GetMinimapRect(const FVector2D& ViewportSize, const FVector2D& MapSize)
{
	const float Height = FMath::Clamp(ViewportSize.Y * 0.27f, 160.f, 320.f);
	const float Width = MapSize.Y > 0.f ? Height * static_cast<float>(MapSize.X / MapSize.Y) : Height;
	const float Right = ViewportSize.X - 20.f;
	const float Bottom = ViewportSize.Y - 20.f;
	return FBox2D(FVector2D(Right - Width, Bottom - Height), FVector2D(Right, Bottom));
}

FVector2D AGridfallHUD::MinimapToWorld(const FVector2D& ScreenPoint, const FBox2D& MinimapRect, const FVector2D& MapSize)
{
	const FVector2D Size = MinimapRect.GetSize();
	const double U = Size.X > 0.0 ? (ScreenPoint.X - MinimapRect.Min.X) / Size.X : 0.5;
	const double V = Size.Y > 0.0 ? (ScreenPoint.Y - MinimapRect.Min.Y) / Size.Y : 0.5;
	return FVector2D((U - 0.5) * MapSize.X, (V - 0.5) * MapSize.Y);
}

FBox2D AGridfallHUD::GetActionButtonRect(int32 Button, const FVector2D& ViewportSize)
{
	const FVector2D ButtonSize(270.f, 58.f);
	const float Gap = 10.f;
	const float Left = 30.f;
	const float Bottom = ViewportSize.Y - CardBottomMargin;
	const float Top = Bottom - (ActionButtonCount - Button) * (ButtonSize.Y + Gap) + Gap;
	return FBox2D(FVector2D(Left, Top), FVector2D(Left + ButtonSize.X, Top + ButtonSize.Y));
}

FBox2D AGridfallHUD::GetSandboxRect(int32 Element, const FVector2D& ViewportSize)
{
	const float Width = 330.f;
	const float Left = ViewportSize.X - Width - 24.f;
	const float Top = 80.f;
	auto Box = [](float X, float Y, float W, float H) { return FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)); };
	const float Small = 38.f;
	switch (Element)
	{
	case SandboxToggle:     return Box(ViewportSize.X - 180.f - 24.f, 24.f, 180.f, 42.f);
	case SandboxYourPrev:   return Box(Left, Top + 26.f, Small, Small);
	case SandboxYourNext:   return Box(Left + Width - Small, Top + 26.f, Small, Small);
	case SandboxYourLess:   return Box(Left, Top + 70.f, Small, Small);
	case SandboxYourMore:   return Box(Left + Width - Small, Top + 70.f, Small, Small);
	case SandboxEnemyPrev:  return Box(Left, Top + 146.f, Small, Small);
	case SandboxEnemyNext:  return Box(Left + Width - Small, Top + 146.f, Small, Small);
	case SandboxEnemyLess:  return Box(Left, Top + 190.f, Small, Small);
	case SandboxEnemyMore:  return Box(Left + Width - Small, Top + 190.f, Small, Small);
	case SandboxSpawnBoth:  return Box(Left, Top + 250.f, Width, 42.f);
	case SandboxSpawnYours: return Box(Left, Top + 300.f, Width * 0.5f - 5.f, 42.f);
	case SandboxSpawnEnemy: return Box(Left + Width * 0.5f + 5.f, Top + 300.f, Width * 0.5f - 5.f, 42.f);
	case SandboxClear:      return Box(Left, Top + 350.f, Width, 42.f);
	case SandboxIdeas:      return Box(Left, Top + 410.f, Width, 42.f);
	case SandboxBalanceOne: return Box(Left, Top + 484.f, Width * 0.5f - 5.f, 42.f);
	case SandboxBalanceAll: return Box(Left + Width * 0.5f + 5.f, Top + 484.f, Width * 0.5f - 5.f, 42.f);
	default:                return Box(Left - 12.f, Top - 12.f, Width + 24.f, 600.f); // SandboxPanel
	}
}

TArray<int32> AGridfallHUD::GetSandboxUpgradeChoices(int32 UnitType)
{
	TArray<int32> Choices;
	const TArray<FGridfallUnitUpgradeSpec>& Upgrades = GridfallContent::GetUnitUpgradeSpecs();
	for (int32 Index = 0; Index < Upgrades.Num(); ++Index)
	{
		if (Upgrades[Index].UnitType == UnitType)
		{
			Choices.Add(Index);
		}
	}
	return Choices;
}

FBox2D AGridfallHUD::GetSandboxUpgradeRect(int32 Side, int32 Index, int32 YourCount, const FVector2D& ViewportSize)
{
	// Under the sandbox panel: "Your upgrades" rows, then "Enemy upgrades" rows.
	const float Width = 330.f;
	const float Left = ViewportSize.X - Width - 24.f;
	const FBox2D Panel = GetSandboxRect(SandboxPanel, ViewportSize);
	const float RowHeight = 28.f;
	const float HeaderHeight = 24.f;
	float Y = Panel.Max.Y + 12.f + HeaderHeight;
	if (Side == 1)
	{
		Y += FMath::Max(1, YourCount) * RowHeight + 8.f + HeaderHeight;
	}
	Y += Index * RowHeight;
	return FBox2D(FVector2D(Left, Y), FVector2D(Left + Width, Y + RowHeight - 4.f));
}

FBox2D AGridfallHUD::GetStatEditorRect(int32 Element, const FVector2D& ViewportSize, int32 StatCount)
{
	// Left of the sandbox panel.
	const float Width = 300.f;
	const float Left = ViewportSize.X - 330.f - 24.f - 24.f - Width - 12.f;
	const float Top = 80.f;
	const float RowsTop = Top + 50.f;
	// Rows shrink a little when a unit has lots of ability numbers, so the Save button stays on screen.
	const float RowHeight = FMath::Clamp(static_cast<float>(ViewportSize.Y - RowsTop - 70.f) / FMath::Max(1, StatCount), 20.f, 28.f);
	auto Box = [](float X, float Y, float W, float H) { return FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)); };
	if (Element == StatEditSide)
	{
		return Box(Left, Top, Width, 38.f);
	}
	if (Element == StatSave)
	{
		return Box(Left, RowsTop + StatCount * RowHeight + 8.f, Width, 38.f);
	}
	if (Element == StatPanel)
	{
		return Box(Left - 12.f, Top - 12.f, Width + 24.f, (RowsTop - Top) + StatCount * RowHeight + 70.f);
	}
	if (Element >= StatValueBase)
	{
		// The number itself, between the name and the -/+ buttons.
		const float ValueY = RowsTop + (Element - StatValueBase) * RowHeight;
		return Box(Left + 160.f, ValueY, Width - 66.f - 160.f - 4.f, RowHeight - 4.f);
	}
	const int32 Stat = (Element - StatMinusBase) / 2;
	const bool bPlus = ((Element - StatMinusBase) % 2) == 1;
	const float Y = RowsTop + Stat * RowHeight;
	return Box(bPlus ? Left + Width - 30.f : Left + Width - 66.f, Y, 30.f, RowHeight - 4.f);
}

void AGridfallHUD::DrawStatEditor()
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const FVector2D Viewport(Canvas->ClipX, Canvas->ClipY);
	UFont* Font = GEngine->GetSmallFont();
	const int32 UnitType = PC->GetSandboxUnit(PC->GetSandboxEditSide());
	const FGridfallUnitSpec* Unit = GridfallContent::FindUnit(UnitType);
	if (!Unit)
	{
		return;
	}

	const int32 StatCount = GridfallContent::GetTunableStatCount(*Unit);
	const FBox2D Panel = GetStatEditorRect(StatPanel, Viewport, StatCount);
	DrawRect(FLinearColor(0.03f, 0.04f, 0.06f, 0.85f), Panel.Min.X, Panel.Min.Y, Panel.GetSize().X, Panel.GetSize().Y);

	const bool bEnemySide = PC->GetSandboxEditSide() == 1;
	const FBox2D SideRect = GetStatEditorRect(StatEditSide, Viewport, StatCount);
	DrawRect(bEnemySide ? FLinearColor(0.30f, 0.10f, 0.08f, 0.95f) : FLinearColor(0.08f, 0.22f, 0.30f, 0.95f),
		SideRect.Min.X, SideRect.Min.Y, SideRect.GetSize().X, SideRect.GetSize().Y);
	DrawText(FString::Printf(TEXT("Stats: %s  (%s, click to switch)"), *Unit->Name, bEnemySide ? TEXT("enemy") : TEXT("yours")),
		FLinearColor::White, SideRect.Min.X + 8.f, SideRect.Min.Y + 11.f, Font, 1.05f);

	const FLinearColor ButtonColor(0.15f, 0.25f, 0.32f, 0.95f);
	for (int32 Stat = 0; Stat < StatCount; ++Stat)
	{
		const FBox2D Minus = GetStatEditorRect(StatMinusBase + Stat * 2, Viewport, StatCount);
		const FBox2D Plus = GetStatEditorRect(StatMinusBase + Stat * 2 + 1, Viewport, StatCount);
		const float Value = GridfallContent::GetTunableStat(*Unit, Stat);
		const FString ValueText = FMath::IsNearlyEqual(Value, FMath::RoundToFloat(Value), 0.001f)
			? FString::FromInt(FMath::RoundToInt(Value)) : FString::Printf(TEXT("%.2f"), Value);
		DrawText(GridfallContent::GetTunableStatName(*Unit, Stat), FLinearColor(0.75f, 0.8f, 0.85f), SideRect.Min.X, Minus.Min.Y + 3.f, Font, 1.f);
		const FBox2D ValueBox = GetStatEditorRect(StatValueBase + Stat, Viewport, StatCount);
		DrawRect(FLinearColor(0.10f, 0.12f, 0.15f, 0.95f), ValueBox.Min.X, ValueBox.Min.Y, ValueBox.GetSize().X, ValueBox.GetSize().Y); // click to type
		DrawText(ValueText, FLinearColor::White, ValueBox.Min.X + 5.f, Minus.Min.Y + 3.f, Font, 1.05f);
		DrawRect(ButtonColor, Minus.Min.X, Minus.Min.Y, Minus.GetSize().X, Minus.GetSize().Y);
		DrawRect(ButtonColor, Plus.Min.X, Plus.Min.Y, Plus.GetSize().X, Plus.GetSize().Y);
		DrawText(TEXT("-"), FLinearColor::White, Minus.Min.X + 11.f, Minus.Min.Y + 1.f, Font, 1.2f);
		DrawText(TEXT("+"), FLinearColor::White, Plus.Min.X + 10.f, Plus.Min.Y + 1.f, Font, 1.2f);
	}

	const FBox2D Save = GetStatEditorRect(StatSave, Viewport, StatCount);
	DrawRect(FLinearColor(0.10f, 0.30f, 0.22f, 0.95f), Save.Min.X, Save.Min.Y, Save.GetSize().X, Save.GetSize().Y);
	DrawText(TEXT("Save these stats to Units.csv"), FLinearColor::White, Save.Min.X + 10.f, Save.Min.Y + 11.f, Font, 1.05f);
}

void AGridfallHUD::DrawSandbox()
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	if (!PC || !MatchState)
	{
		return;
	}
	if (MatchState->bSpectating)
	{
		return; // watching bots: no sandbox
	}
	const bool bSandbox = MatchState->IsSandbox();
	const FVector2D Viewport(Canvas->ClipX, Canvas->ClipY);
	UFont* Font = GEngine->GetSmallFont();

	auto Button = [this, &Viewport, Font](int32 Element, const FString& Label, const FLinearColor& Fill)
	{
		const FBox2D Rect = GetSandboxRect(Element, Viewport);
		DrawRect(Fill, Rect.Min.X, Rect.Min.Y, Rect.GetSize().X, Rect.GetSize().Y);
		float TextWidth = 0.f;
		float TextHeight = 0.f;
		GetTextSize(Label, TextWidth, TextHeight, Font, 1.1f);
		DrawText(Label, FLinearColor::White, Rect.GetCenter().X - TextWidth * 0.5f, Rect.GetCenter().Y - TextHeight * 0.5f, Font, 1.1f);
	};

	Button(SandboxToggle, bSandbox ? TEXT("Exit Sandbox") : TEXT("Sandbox"),
		bSandbox ? FLinearColor(0.45f, 0.18f, 0.08f, 0.92f) : FLinearColor(0.12f, 0.12f, 0.16f, 0.85f));
	if (!bSandbox)
	{
		return;
	}

	const FBox2D Panel = GetSandboxRect(SandboxPanel, Viewport);
	DrawRect(FLinearColor(0.03f, 0.04f, 0.06f, 0.85f), Panel.Min.X, Panel.Min.Y, Panel.GetSize().X, Panel.GetSize().Y);

	const TArray<FGridfallUnitSpec>& Units = GridfallContent::GetUnitSpecs();
	const FLinearColor Arrow(0.15f, 0.25f, 0.32f, 0.95f);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 Prev = Side == 0 ? SandboxYourPrev : SandboxEnemyPrev;
		const FBox2D PrevRect = GetSandboxRect(Prev, Viewport);
		const FBox2D LessRect = GetSandboxRect(Prev + 2, Viewport);
		const FLinearColor TeamColor = Side == 0 ? FLinearColor(0.3f, 0.9f, 1.f) : FLinearColor(1.f, 0.4f, 0.35f);
		DrawText(Side == 0 ? TEXT("Your unit") : TEXT("Enemy unit"), TeamColor, PrevRect.Min.X, PrevRect.Min.Y - 22.f, Font, 1.1f);

		const int32 UnitType = PC->GetSandboxUnit(Side);
		const FString UnitName = Units.IsValidIndex(UnitType)
			? FString::Printf(TEXT("%s  (T%d)"), *Units[UnitType].Name, Units[UnitType].Tier) : TEXT("-");
		Button(Prev, TEXT("<"), Arrow);
		Button(Prev + 1, TEXT(">"), Arrow);
		DrawText(UnitName, FLinearColor::White, PrevRect.Max.X + 12.f, PrevRect.Min.Y + 9.f, Font, 1.15f);

		Button(Prev + 2, TEXT("-"), Arrow);
		Button(Prev + 3, TEXT("+"), Arrow);
		const int32 SquadSize = Units.IsValidIndex(UnitType) ? Units[UnitType].SquadSize : 1;
		const int32 Count = PC->GetSandboxCount(Side);
		const FString CountText = SquadSize > 1
			? FString::Printf(TEXT("%d squads (%d units)"), Count, Count * SquadSize)
			: FString::Printf(TEXT("%d units"), Count);
		DrawText(CountText, FLinearColor(0.8f, 0.85f, 0.9f), LessRect.Max.X + 12.f, LessRect.Min.Y + 9.f, Font, 1.1f);
	}

	Button(SandboxSpawnBoth, TEXT("Spawn both sides"), FLinearColor(0.10f, 0.30f, 0.22f, 0.95f));
	Button(SandboxSpawnYours, TEXT("Spawn yours"), FLinearColor(0.08f, 0.22f, 0.30f, 0.95f));
	Button(SandboxSpawnEnemy, TEXT("Spawn enemy"), FLinearColor(0.30f, 0.10f, 0.08f, 0.95f));
	Button(SandboxClear, TEXT("Clear all units"), FLinearColor(0.22f, 0.22f, 0.24f, 0.95f));
	// Re-count the idea list every couple of seconds rather than reading the file every frame.
	static double NextIdeasCount = 0.0;
	static int32 OpenIdeas = 0;
	if (FPlatformTime::Seconds() >= NextIdeasCount)
	{
		OpenIdeas = GridfallContent::CountOpenIdeas();
		NextIdeasCount = FPlatformTime::Seconds() + 2.0;
	}
	Button(SandboxIdeas, FString::Printf(TEXT("Unit ideas... (%d waiting)"), OpenIdeas), FLinearColor(0.28f, 0.22f, 0.08f, 0.95f));

	// Balance simulator: equal-energy fights, results written to Saved/Gridfall.
	{
		const FBox2D BalanceRow = GetSandboxRect(SandboxBalanceOne, Viewport);
		DrawText(TEXT("Balance test (equal energy)"), FLinearColor(0.85f, 0.75f, 1.f), BalanceRow.Min.X, BalanceRow.Min.Y - 22.f, Font, 1.05f);
		const bool bTesting = !MatchState->BalanceStatus.IsEmpty();
		const FLinearColor TestColor(0.22f, 0.14f, 0.34f, 0.95f);
		if (bTesting)
		{
			Button(SandboxBalanceOne, TEXT("Stop test"), FLinearColor(0.45f, 0.18f, 0.08f, 0.92f));
			Button(SandboxBalanceAll, TEXT("Stop test"), FLinearColor(0.45f, 0.18f, 0.08f, 0.92f));
		}
		else
		{
			Button(SandboxBalanceOne, TEXT("Your unit vs all"), TestColor);
			Button(SandboxBalanceAll, TEXT("All vs all"), TestColor);
		}
		const FString Note = bTesting ? MatchState->BalanceStatus : FString(TEXT("Results: Saved/Gridfall/BalanceSummary.csv"));
		DrawWrappedText(Note, FLinearColor(0.75f, 0.75f, 0.8f), BalanceRow.Min.X, BalanceRow.Max.Y + 8.f, Panel.GetSize().X - 24.f, Font, 1.f);
	}

	// Upgrade toggles for each side's unit.
	const TArray<FGridfallUnitUpgradeSpec>& AllUpgrades = GridfallContent::GetUnitUpgradeSpecs();
	const int32 YourCount = GetSandboxUpgradeChoices(PC->GetSandboxUnit(0)).Num();
	const TArray<int32> EnemyChoices = GetSandboxUpgradeChoices(PC->GetSandboxUnit(1));
	{
		const FBox2D First = GetSandboxUpgradeRect(0, 0, YourCount, Viewport);
		const FBox2D Last = GetSandboxUpgradeRect(1, FMath::Max(1, EnemyChoices.Num()) - 1, YourCount, Viewport);
		DrawRect(FLinearColor(0.03f, 0.04f, 0.06f, 0.85f), First.Min.X - 12.f, First.Min.Y - 36.f,
			First.GetSize().X + 24.f, Last.Max.Y - First.Min.Y + 48.f);
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TArray<int32> Choices = GetSandboxUpgradeChoices(PC->GetSandboxUnit(Side));
		const FBox2D HeaderRow = GetSandboxUpgradeRect(Side, 0, YourCount, Viewport);
		const FLinearColor TeamColor = Side == 0 ? FLinearColor(0.3f, 0.9f, 1.f) : FLinearColor(1.f, 0.4f, 0.35f);
		DrawText(Side == 0 ? TEXT("Your upgrades (next spawn)") : TEXT("Enemy upgrades (next spawn)"), TeamColor,
			HeaderRow.Min.X, HeaderRow.Min.Y - 22.f, Font, 1.05f);
		if (Choices.Num() == 0)
		{
			DrawText(TEXT("This unit has no upgrades."), FLinearColor(0.6f, 0.6f, 0.65f), HeaderRow.Min.X, HeaderRow.Min.Y + 4.f, Font, 1.f);
			continue;
		}
		for (int32 Index = 0; Index < Choices.Num(); ++Index)
		{
			const FBox2D Row = GetSandboxUpgradeRect(Side, Index, YourCount, Viewport);
			const bool bOn = PC->GetSandboxUpgrades(Side).Contains(Choices[Index]);
			DrawRect(bOn ? FLinearColor(0.12f, 0.36f, 0.20f, 0.95f) : FLinearColor(0.14f, 0.15f, 0.18f, 0.95f),
				Row.Min.X, Row.Min.Y, Row.GetSize().X, Row.GetSize().Y);
			const FGridfallUnitUpgradeSpec& Upgrade = AllUpgrades[Choices[Index]];
			const FString Label = FString::Printf(TEXT("[%s] %s%s"), bOn ? TEXT("x") : TEXT("  "), *Upgrade.Name,
				Upgrade.SquadMember > 0 ? *FString::Printf(TEXT("  (member %d)"), Upgrade.SquadMember) : TEXT(""));
			DrawText(Label, FLinearColor::White, Row.Min.X + 8.f, Row.Min.Y + 5.f, Font, 1.05f);
		}
	}

	DrawStatEditor();
}

FBox2D AGridfallHUD::GetChoiceRect(int32 Index, int32 Count, const FVector2D& ViewportSize)
{
	const FVector2D ChoiceSize(300.f, 170.f);
	const float Gap = 18.f;
	const float TotalWidth = Count * ChoiceSize.X + FMath::Max(0, Count - 1) * Gap;
	const float Left = (ViewportSize.X - TotalWidth) * 0.5f + Index * (ChoiceSize.X + Gap);
	const float Top = ViewportSize.Y - CardBottomMargin - CardSize.Y - 60.f - ChoiceSize.Y;
	return FBox2D(FVector2D(Left, Top), FVector2D(Left + ChoiceSize.X, Top + ChoiceSize.Y));
}

void AGridfallHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas || !GEngine || !Cast<AGridfallPlayerController>(GetOwningPlayerController()))
	{
		return;
	}

	UpdateSoundCues();
	DrawFog();
	DrawCampLabels();
	DrawHealthBars();
	DrawTopPanel();
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	const bool bSandbox = MatchState && MatchState->IsSandbox();
	if (!bSandbox)
	{
		// The sandbox has no use for cards, buildings or the action buttons.
		DrawSpellAim();
		DrawCards();
		DrawDeckPiles();
		DrawActionButtons();
		DrawMinimap();
	}
	DrawSandbox();
	if (!bSandbox)
	{
		DrawUpgradeChoices();
		DrawSelectedBuilding();
	}
	DrawSelectedUnit();
	DrawResult();
}

void AGridfallHUD::DrawFog()
{
	const UGridfallVisionSubsystem* Vision = UGridfallVisionSubsystem::Get(GetWorld());
	const AGridfallArena* Arena = AGridfallArena::Find(GetWorld());
	const AGridfallPlayerState* Me = PlayerOwner ? PlayerOwner->GetPlayerState<AGridfallPlayerState>() : nullptr;
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	if (!Vision || !Arena || !Me || !Vision->HasGrid() || Me->GetTeam() == EGridfallTeam::None || (MatchState && MatchState->IsSandbox()))
	{
		return;
	}

	const EGridfallTeam MyTeam = Me->GetTeam();
	const int32 Width = Vision->GetGridWidth();
	const int32 Height = Vision->GetGridHeight();
	const float Cell = Vision->GetCellSize();
	const FVector2D Origin = Vision->GetGridOrigin();
	const int32 Columns = Width + 1;

	// Fog at each grid corner (the average of the four cells around it), so edges fade smoothly.
	TArray<float> CornerFog;
	TArray<FVector2D> CornerScreen;
	TArray<uint8> CornerValid;
	CornerFog.SetNumUninitialized(Columns * (Height + 1));
	CornerScreen.SetNumUninitialized(Columns * (Height + 1));
	CornerValid.SetNumZeroed(Columns * (Height + 1));

	for (int32 Y = 0; Y <= Height; ++Y)
	{
		for (int32 X = 0; X <= Width; ++X)
		{
			const int32 Corner = Y * Columns + X;
			CornerFog[Corner] = 0.25f * (Vision->GetFog(MyTeam, X - 1, Y - 1) + Vision->GetFog(MyTeam, X, Y - 1)
				+ Vision->GetFog(MyTeam, X - 1, Y) + Vision->GetFog(MyTeam, X, Y));
			if (CornerFog[Corner] <= 0.01f)
			{
				continue;
			}
			FVector GroundPoint(Origin.X + X * Cell, Origin.Y + Y * Cell, 0.f);
			GroundPoint.Z = Arena->GetGroundHeight(GroundPoint) + 15.f;
			FVector2D Screen;
			if (PlayerOwner->ProjectWorldLocationToScreen(GroundPoint, Screen, false))
			{
				CornerScreen[Corner] = Screen;
				CornerValid[Corner] = 1;
			}
		}
	}

	const FBox2D ScreenBox(FVector2D(-200.f, -200.f), FVector2D(Canvas->ClipX + 200.f, Canvas->ClipY + 200.f));
	const float MaxAlpha = 0.82f;
	auto CornerColor = [&](int32 Corner)
	{
		return FLinearColor(0.01f, 0.012f, 0.02f, CornerFog[Corner] * MaxAlpha);
	};

	TArray<FCanvasUVTri> Triangles;
	Triangles.Reserve(Width * Height);
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const int32 C00 = Y * Columns + X;
			const int32 C10 = C00 + 1;
			const int32 C01 = C00 + Columns;
			const int32 C11 = C01 + 1;

			// Corners with no fog weren't projected. Treat them as clear unless the whole cell is.
			const bool bAnyFog = CornerFog[C00] > 0.01f || CornerFog[C10] > 0.01f || CornerFog[C01] > 0.01f || CornerFog[C11] > 0.01f;
			if (!bAnyFog)
			{
				continue;
			}

			// Make sure every corner has a screen position.
			bool bValid = true;
			for (const int32 Corner : { C00, C10, C01, C11 })
			{
				if (!CornerValid[Corner])
				{
					FVector GroundPoint(Origin.X + (Corner % Columns) * Cell, Origin.Y + (Corner / Columns) * Cell, 0.f);
					GroundPoint.Z = Arena->GetGroundHeight(GroundPoint) + 15.f;
					FVector2D Screen;
					if (PlayerOwner->ProjectWorldLocationToScreen(GroundPoint, Screen, false))
					{
						CornerScreen[Corner] = Screen;
						CornerValid[Corner] = 1;
					}
					else
					{
						bValid = false;
					}
				}
			}
			if (!bValid)
			{
				continue;
			}

			FBox2D Bounds(ForceInit);
			Bounds += CornerScreen[C00];
			Bounds += CornerScreen[C10];
			Bounds += CornerScreen[C01];
			Bounds += CornerScreen[C11];
			if (!Bounds.Intersect(ScreenBox))
			{
				continue;
			}

			FCanvasUVTri First;
			First.V0_Pos = CornerScreen[C00]; First.V0_Color = CornerColor(C00); First.V0_UV = FVector2D(0.f, 0.f);
			First.V1_Pos = CornerScreen[C10]; First.V1_Color = CornerColor(C10); First.V1_UV = FVector2D(1.f, 0.f);
			First.V2_Pos = CornerScreen[C11]; First.V2_Color = CornerColor(C11); First.V2_UV = FVector2D(1.f, 1.f);
			Triangles.Add(First);

			FCanvasUVTri Second;
			Second.V0_Pos = CornerScreen[C00]; Second.V0_Color = CornerColor(C00); Second.V0_UV = FVector2D(0.f, 0.f);
			Second.V1_Pos = CornerScreen[C11]; Second.V1_Color = CornerColor(C11); Second.V1_UV = FVector2D(1.f, 1.f);
			Second.V2_Pos = CornerScreen[C01]; Second.V2_Color = CornerColor(C01); Second.V2_UV = FVector2D(0.f, 1.f);
			Triangles.Add(Second);
		}
	}

	if (Triangles.Num() > 0)
	{
		FCanvasTriangleItem Fog(Triangles, GWhiteTexture);
		Fog.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Fog);
	}
}

void AGridfallHUD::DrawActionButtons()
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallPlayerState* Me = PC ? PC->GetGridfallPlayerState() : nullptr;
	if (!Me || Me->GetTeam() == EGridfallTeam::None)
	{
		return;
	}

	const AGridfallCore* MyCore = nullptr;
	for (TActorIterator<AGridfallCore> It(GetWorld()); It; ++It)
	{
		if (It->GetTeam() == Me->GetTeam())
		{
			MyCore = *It;
			break;
		}
	}

	const FVector2D Viewport(Canvas->ClipX, Canvas->ClipY);
	const int32 ExpeditionCost = FMath::RoundToInt(GridfallContent::GetRule(TEXT("ExpeditionCost"), 150.f));
	UFont* Font = GEngine->GetSmallFont();

	for (int32 Button = 0; Button < ActionButtonCount; ++Button)
	{
		FString Title;
		FString Detail;
		bool bAvailable = true;
		if (Button == ButtonExpeditionLeft || Button == ButtonExpeditionRight)
		{
			const int32 Lane = (Button == ButtonExpeditionLeft) ? 0 : 2;
			const int32 Out = Me->GetExpeditionCount(Lane);
			Title = FString::Printf(TEXT("Send Expedition: %s lane"), Lane == 0 ? TEXT("Left") : TEXT("Right"));
			if (Out > 0)
			{
				Detail = FString::Printf(TEXT("Out now: %d units left"), Out);
				bAvailable = false;
			}
			else
			{
				Detail = FString::Printf(TEXT("%d energy  (%s camps)"), ExpeditionCost, Lane == 0 ? TEXT("economy") : TEXT("military"));
				bAvailable = Me->GetEnergy() >= ExpeditionCost;
			}
		}
		else if (Button == ButtonUnlockTier)
		{
			const int32 Cost = AGridfallGameMode::GetTierUnlockCost(Me);
			if (Cost < 0)
			{
				Title = FString::Printf(TEXT("Tier %d unlocked"), Me->GetUnlockedTier());
				Detail = TEXT("Every tier is unlocked");
				bAvailable = false;
			}
			else
			{
				Title = FString::Printf(TEXT("Unlock Tier %d"), Me->GetUnlockedTier() + 1);
				Detail = FString::Printf(TEXT("%d energy: draw tier %d cards"), Cost, Me->GetUnlockedTier() + 1);
				bAvailable = Me->GetEnergy() >= Cost;
			}
		}
		else
		{
			const int32 Level = MyCore ? MyCore->GetCoreLevel() : 1;
			const int32 Cost = MyCore ? MyCore->GetUpgradeCost() : -1;
			const FGridfallCoreLevelSpec* Next = GridfallContent::FindCoreLevel(Level + 1);
			Title = FString::Printf(TEXT("Upgrade Core (level %d)"), Level);
			if (Cost < 0 || !Next)
			{
				Detail = TEXT("Max level");
				bAvailable = false;
			}
			else
			{
				Detail = FString::Printf(TEXT("%d energy: %s"), Cost, *Next->Description);
				bAvailable = Me->GetEnergy() >= Cost;
			}
		}

		const FBox2D Rect = GetActionButtonRect(Button, Viewport);
		const FLinearColor Fill = bAvailable ? FLinearColor(0.10f, 0.22f, 0.30f, 0.92f) : FLinearColor(0.12f, 0.12f, 0.13f, 0.85f);
		DrawRect(Fill, Rect.Min.X, Rect.Min.Y, Rect.GetSize().X, Rect.GetSize().Y);
		DrawText(Title, bAvailable ? FLinearColor::White : FLinearColor(0.6f, 0.6f, 0.6f), Rect.Min.X + 10.f, Rect.Min.Y + 7.f, Font, 1.1f);
		DrawText(Detail, FLinearColor(0.7f, 0.85f, 0.9f), Rect.Min.X + 10.f, Rect.Min.Y + 32.f, Font, 0.95f);
	}
}

void AGridfallHUD::DrawTopPanel()
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallPlayerState* Me = PC->GetGridfallPlayerState();
	if (!Me)
	{
		return;
	}

	UFont* Font = GEngine->GetMediumFont();
	float Y = 30.f;

	if (Me->GetTeam() == EGridfallTeam::None)
	{
		// Watching bots: show every bot's energy instead of your own.
		DrawText(TEXT("Watching bots: cyan team vs red team. Move the camera as usual, or click the minimap."),
			FLinearColor(0.85f, 0.85f, 0.9f), 40.f, Y, Font, 1.2f);
		Y += 34.f;
		if (const AGameStateBase* Spectated = GetWorld()->GetGameState())
		{
			for (APlayerState* Other : Spectated->PlayerArray)
			{
				const AGridfallPlayerState* Bot = Cast<AGridfallPlayerState>(Other);
				if (Bot && Bot->GetTeam() != EGridfallTeam::None)
				{
					const bool bBlue = Bot->GetTeam() == EGridfallTeam::A;
					DrawText(FString::Printf(TEXT("%s: %d energy  (+%.1f/s)"), *Bot->GetPlayerName(), FMath::FloorToInt(Bot->GetEnergy()), Bot->GetEnergyIncome()),
						bBlue ? FLinearColor(0.3f, 0.9f, 1.f) : FLinearColor(1.f, 0.4f, 0.35f), 40.f, Y, Font, 1.1f);
					Y += 26.f;
				}
			}
		}
		const FString WatchStatus = PC->GetStatusMessage();
		if (!WatchStatus.IsEmpty())
		{
			DrawText(WatchStatus, FLinearColor(1.f, 0.9f, 0.4f), 40.f, Y + 6.f, Font, 1.2f);
		}
		return;
	}

	DrawText(FString::Printf(TEXT("Energy: %d   (+%.1f per second)"), FMath::FloorToInt(Me->GetEnergy()), Me->GetEnergyIncome()),
		FLinearColor(0.4f, 0.95f, 1.f), 40.f, Y, Font, 1.4f);
	Y += 34.f;


	DrawText(TEXT("Click a card to play it. Buildings: click the card, then your blue build area.  Click your building, then U upgrade / X sell.  Right click cancels.  Esc or F10: menu."),
		FLinearColor(0.55f, 0.55f, 0.55f), 40.f, Y, Font);
	Y += 30.f;

	const FString Status = PC->GetStatusMessage();
	if (!Status.IsEmpty())
	{
		DrawText(Status, FLinearColor(1.f, 0.9f, 0.4f), 40.f, Y, Font, 1.2f);
	}
	Y += 34.f;

	DrawUnitLevels(Y);
}

void AGridfallHUD::DrawUnitLevels(float Y)
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallPlayerState* Me = PC ? PC->GetGridfallPlayerState() : nullptr;
	if (!Me)
	{
		return;
	}

	// One line per unit type that can level and has earned something.
	UFont* Font = GEngine->GetSmallFont();
	const TArray<FGridfallUnitSpec>& Units = GridfallContent::GetUnitSpecs();
	for (int32 UnitType = 0; UnitType < Units.Num(); ++UnitType)
	{
		const FGridfallUnitSpec& Unit = Units[UnitType];
		const float XP = Me->GetUnitXP(UnitType);
		if (Unit.LevelXP.Num() == 0 || XP <= 0.f)
		{
			continue;
		}
		const int32 Level = Me->GetUnitLevel(UnitType);
		const FString Next = Unit.LevelXP.IsValidIndex(Level)
			? FString::Printf(TEXT("%d / %d XP"), FMath::FloorToInt(XP), FMath::FloorToInt(Unit.LevelXP[Level]))
			: FString(TEXT("max level"));
		DrawText(FString::Printf(TEXT("%s   level %d   %s"), *Unit.Name, Level, *Next), FLinearColor(1.f, 0.85f, 0.35f), 40.f, Y, Font);
		Y += 20.f;
	}
}

void AGridfallHUD::DrawUpgradeChoices()
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallPlayerState* Me = PC ? PC->GetGridfallPlayerState() : nullptr;
	if (!Me || PC->GetLevelUpHandIndex() == INDEX_NONE)
	{
		return;
	}

	const TArray<int32> Choices = PC->GetLevelUpChoices();
	const TArray<FGridfallUnitUpgradeSpec>& Upgrades = GridfallContent::GetUnitUpgradeSpecs();
	const FVector2D Viewport(Canvas->ClipX, Canvas->ClipY);
	UFont* Font = GEngine->GetSmallFont();
	UFont* TitleFont = GEngine->GetMediumFont();

	const FString Title = Choices.Num() > 0 ? TEXT("Pick an upgrade (right click to close)") : TEXT("No upgrades left to pick for this unit.");
	const FBox2D First = GetChoiceRect(0, FMath::Max(1, Choices.Num()), Viewport);
	DrawText(Title, FLinearColor(1.f, 0.85f, 0.35f), First.Min.X, First.Min.Y - 30.f, TitleFont);

	for (int32 Index = 0; Index < Choices.Num(); ++Index)
	{
		const FGridfallUnitUpgradeSpec& Upgrade = Upgrades[Choices[Index]];
		const FBox2D Rect = GetChoiceRect(Index, Choices.Num(), Viewport);
		const bool bAffordable = Me->GetEnergy() >= Upgrade.Cost;
		DrawRect(FLinearColor(1.f, 0.85f, 0.35f), Rect.Min.X - 2.f, Rect.Min.Y - 2.f, Rect.GetSize().X + 4.f, Rect.GetSize().Y + 4.f);
		DrawRect(FLinearColor(0.12f, 0.10f, 0.04f, 0.95f), Rect.Min.X, Rect.Min.Y, Rect.GetSize().X, Rect.GetSize().Y);

		const float X = Rect.Min.X + CardPadding;
		const float Width = Rect.GetSize().X - 2.f * CardPadding;
		float Y = Rect.Min.Y + CardPadding;
		DrawText(Upgrade.Name, FLinearColor::White, X, Y, TitleFont);
		DrawText(FString::FromInt(Upgrade.Cost), bAffordable ? FLinearColor(0.4f, 0.95f, 1.f) : FLinearColor(1.f, 0.4f, 0.3f),
			Rect.Max.X - 50.f, Y, TitleFont);
		Y += 26.f;
		DrawText(Upgrade.SquadMember > 0 ? FString::Printf(TEXT("Squad member %d"), Upgrade.SquadMember) : FString(TEXT("Whole squad")),
			FLinearColor(0.7f, 0.7f, 0.75f), X, Y, Font);
		Y += 20.f;
		DrawWrappedText(Upgrade.Description, FLinearColor(0.9f, 0.9f, 0.9f), X, Y, Width, Font, 1.f);
	}
}

void AGridfallHUD::DrawCards()
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallPlayerState* Me = PC->GetGridfallPlayerState();
	if (!Me)
	{
		return;
	}

	UFont* Font = GEngine->GetSmallFont();
	UFont* TitleFont = GEngine->GetMediumFont();
	const TArray<int32>& Hand = Me->GetHand();
	const FVector2D Viewport(Canvas->ClipX, Canvas->ClipY);

	for (int32 Index = 0; Index < Hand.Num(); ++Index)
	{
		const FGridfallCardSpec* Card = GridfallContent::FindCard(Hand[Index]);
		if (!Card)
		{
			continue;
		}

		FBox2D Rect = GetCardRect(Index, Hand.Num(), Viewport);
		const bool bSelected = (Index == PC->GetSelectedHandIndex());
		const bool bAffordable = Me->GetEnergy() >= Card->Cost;
		if (bSelected)
		{
			// Lift the picked card.
			Rect.Min.Y -= 24.f;
			Rect.Max.Y -= 24.f;
		}

		const FVector2D Pos = Rect.Min;
		const FVector2D Size = Rect.GetSize();

		// Border, then body.
		const EGridfallCardCategory Category = GridfallContent::GetCardCategory(*Card);
		const FLinearColor Accent = GridfallContent::GetCardCategoryColor(Category);
		const FLinearColor Border = bSelected ? FLinearColor::White : Accent * (bAffordable ? 0.85f : 0.45f);
		DrawRect(Border, Pos.X - 3.f, Pos.Y - 3.f, Size.X + 6.f, Size.Y + 6.f);
		FLinearColor Body = CardColor(*Card);
		if (!bAffordable)
		{
			Body = Body * 0.5f;
			Body.A = 0.92f;
		}
		DrawRect(Body, Pos.X, Pos.Y, Size.X, Size.Y);
		// Colored band along the top: the card's category at a glance.
		DrawRect(Accent * (bAffordable ? 1.f : 0.5f), Pos.X, Pos.Y, Size.X, 5.f);

		const FLinearColor TextColor = bAffordable ? FLinearColor::White : FLinearColor(0.55f, 0.55f, 0.55f);
		const float X = Pos.X + CardPadding;
		float Y = Pos.Y + CardPadding;

		// Cost badge in the corner.
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), Pos.X + Size.X - 50.f, Pos.Y + 6.f, 44.f, 26.f);
		DrawText(FString::FromInt(Card->Cost), bAffordable ? FLinearColor(0.4f, 0.95f, 1.f) : FLinearColor(1.f, 0.4f, 0.3f),
			Pos.X + Size.X - 44.f, Pos.Y + 9.f, TitleFont);

		DrawText(FString::Printf(TEXT("%d"), Index + 1), FLinearColor(0.5f, 0.5f, 0.5f), X, Y, Font);
		Y += 30.f;
		Y += DrawWrappedText(Card->Name, TextColor, X, Y, Size.X - 2.f * CardPadding, TitleFont, 1.f);
		const FString TypeLine = Card->Type == EGridfallCardType::Building
			? FString::Printf(TEXT("%s  -  Tier %d"), *GridfallContent::GetCardCategoryName(Category), Card->Tier)
			: GridfallContent::GetCardCategoryName(Category);
		DrawText(TypeLine, Accent * (bAffordable ? 1.f : 0.6f), X, Y + 2.f, Font);
		Y += 30.f;
		DrawWrappedText(Card->Description, TextColor, X, Y, Size.X - 2.f * CardPadding, Font, 1.f);
	}
}

void AGridfallHUD::DrawSelectedBuilding()
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallBuilding* Building = PC->GetSelectedBuilding();
	const FGridfallCardSpec* Card = Building ? GridfallContent::FindCard(Building->GetCardId()) : nullptr;
	if (!Card)
	{
		return;
	}

	UFont* Font = GEngine->GetMediumFont();
	const float Width = 320.f;
	const float X = Canvas->ClipX - Width - 30.f;
	float Y = 30.f;

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), X - 12.f, Y - 10.f, Width + 24.f, 130.f);
	DrawText(FString::Printf(TEXT("%s  (level %d)"), *Card->Name, Building->GetLevel()), FLinearColor::White, X, Y, Font, 1.2f);
	Y += 36.f;

	const int32 UpgradeCost = Building->GetUpgradeCost();
	DrawText(UpgradeCost >= 0 ? FString::Printf(TEXT("[U] Upgrade for %d energy"), UpgradeCost) : FString(TEXT("Max level")),
		FLinearColor(0.4f, 0.95f, 1.f), X, Y, Font);
	Y += 28.f;
	DrawText(FString::Printf(TEXT("[X] Sell for %d energy"), Building->GetSellValue()), FLinearColor(1.f, 0.75f, 0.4f), X, Y, Font);
}

void AGridfallHUD::DrawResult()
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	if (!MatchState || !MatchState->IsMatchOver())
	{
		return;
	}

	const AGridfallPlayerState* Me = PC->GetGridfallPlayerState();
	const bool bWatching = !Me || Me->GetTeam() == EGridfallTeam::None;
	const bool bWon = Me && Me->GetTeam() == MatchState->WinningTeam;
	FString Result = bWon ? TEXT("VICTORY") : TEXT("DEFEAT");
	FLinearColor ResultColor = bWon ? FLinearColor(0.3f, 1.f, 0.4f) : FLinearColor(1.f, 0.3f, 0.2f);
	if (bWatching)
	{
		const bool bBlueWon = MatchState->WinningTeam == EGridfallTeam::A;
		Result = bBlueWon ? TEXT("CYAN TEAM WINS") : TEXT("RED TEAM WINS");
		ResultColor = bBlueWon ? FLinearColor(0.3f, 0.9f, 1.f) : FLinearColor(1.f, 0.4f, 0.35f);
	}
	UFont* BigFont = GEngine->GetLargeFont();
	const float Scale = 4.f;

	float Width = 0.f;
	float Height = 0.f;
	GetTextSize(Result, Width, Height, BigFont, Scale);
	const float ResultY = Canvas->ClipY * 0.12f;
	DrawText(Result, ResultColor, (Canvas->ClipX - Width) * 0.5f, ResultY, BigFont, Scale);

	// End-of-match stats (also saved to Saved/Gridfall/MatchStats).
	const TArray<FString>& Lines = MatchState->ResultLines;
	if (Lines.Num() == 0)
	{
		return;
	}
	UFont* Font = GEngine->GetSmallFont();
	const float LineScale = 1.15f;
	float LineHeight = 0.f;
	float Ignored = 0.f;
	GetTextSize(TEXT("Ag"), Ignored, LineHeight, Font, LineScale);
	LineHeight += 4.f;
	const float PanelWidth = FMath::Min(760.f, Canvas->ClipX - 80.f);
	const float PanelLeft = (Canvas->ClipX - PanelWidth) * 0.5f;
	const float PanelTop = ResultY + Height + 24.f;
	const float MaxLines = FMath::Max(4.f, (Canvas->ClipY - PanelTop - 60.f) / LineHeight);
	const int32 Shown = FMath::Min(Lines.Num(), FMath::FloorToInt(MaxLines));
	DrawRect(FLinearColor(0.02f, 0.03f, 0.05f, 0.88f), PanelLeft, PanelTop, PanelWidth, Shown * LineHeight + 50.f);
	float Y = PanelTop + 12.f;
	for (int32 Index = 0; Index < Shown; ++Index)
	{
		const FString& Line = Lines[Index];
		FLinearColor Color(0.85f, 0.87f, 0.9f);
		if (Line.StartsWith(TEXT("Cyan")))
		{
			Color = FLinearColor(0.3f, 0.9f, 1.f);
		}
		else if (Line.StartsWith(TEXT("Red")))
		{
			Color = FLinearColor(1.f, 0.4f, 0.35f);
		}
		DrawText(Line, Color, PanelLeft + 16.f, Y, Font, LineScale);
		Y += LineHeight;
	}
	DrawText(TEXT("Saved to Saved/Gridfall/MatchStats. Press Esc to quit."), FLinearColor(0.55f, 0.55f, 0.6f), PanelLeft + 16.f, Y + 6.f, Font, 1.f);
}

float AGridfallHUD::DrawWrappedText(const FString& Text, const FLinearColor& Color, float X, float Y, float MaxWidth, UFont* Font, float Scale)
{
	TArray<FString> Words;
	Text.ParseIntoArray(Words, TEXT(" "));

	float LineHeight = 0.f;
	float Ignored = 0.f;
	GetTextSize(TEXT("Ag"), Ignored, LineHeight, Font, Scale);

	FString Line;
	float UsedHeight = 0.f;
	for (const FString& Word : Words)
	{
		const FString Candidate = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
		float CandidateWidth = 0.f;
		float CandidateHeight = 0.f;
		GetTextSize(Candidate, CandidateWidth, CandidateHeight, Font, Scale);

		if (CandidateWidth > MaxWidth && !Line.IsEmpty())
		{
			DrawText(Line, Color, X, Y + UsedHeight, Font, Scale);
			UsedHeight += LineHeight;
			Line = Word;
		}
		else
		{
			Line = Candidate;
		}
	}

	if (!Line.IsEmpty())
	{
		DrawText(Line, Color, X, Y + UsedHeight, Font, Scale);
		UsedHeight += LineHeight;
	}
	return UsedHeight;
}

UTextureRenderTarget2D* AGridfallHUD::UpdatePortrait(AGridfallUnit* Unit)
{
	if (!Unit)
	{
		if (PortraitCapture)
		{
			PortraitCapture->GetCaptureComponent2D()->bCaptureEveryFrame = false;
		}
		return nullptr;
	}
	if (!PortraitTarget)
	{
		PortraitTarget = NewObject<UTextureRenderTarget2D>(this);
		PortraitTarget->InitAutoFormat(256, 256);
		PortraitTarget->ClearColor = FLinearColor(0.02f, 0.03f, 0.05f, 1.f);
	}
	if (!PortraitCapture)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		PortraitCapture = GetWorld()->SpawnActor<ASceneCapture2D>(ASceneCapture2D::StaticClass(), FTransform::Identity, Params);
		if (!PortraitCapture)
		{
			return nullptr;
		}
		USceneCaptureComponent2D* Capture = PortraitCapture->GetCaptureComponent2D();
		Capture->TextureTarget = PortraitTarget;
		Capture->FOVAngle = 30.f;
		Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	}
	USceneCaptureComponent2D* Capture = PortraitCapture->GetCaptureComponent2D();
	Capture->ShowOnlyActors.Reset();
	Capture->ShowOnlyActors.Add(Unit);
	Capture->bCaptureEveryFrame = true;

	// Three-quarter view from the front-left, framed on the unit's body.
	const float Size = FMath::Max(Unit->GetCollisionRadius() * 2.f, Unit->GetEyeHeight());
	const FVector Center = Unit->GetActorLocation() + FVector(0.f, 0.f, Unit->GetEyeHeight() * 0.55f);
	const FVector ViewDirection = FVector(-0.55f, 0.65f, -0.5f).GetSafeNormal();
	const float Distance = Size * 2.6f + 120.f;
	PortraitCapture->SetActorLocationAndRotation(Center - ViewDirection * Distance, ViewDirection.Rotation());
	return PortraitTarget;
}

void AGridfallHUD::DrawSelectedUnit()
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	AGridfallUnit* Unit = PC ? PC->GetSelectedUnit() : nullptr;
	UTextureRenderTarget2D* Portrait = UpdatePortrait(Unit);
	if (!Unit)
	{
		return;
	}
	const FGridfallUnitSpec& Spec = Unit->GetSpec();
	UFont* Font = GEngine->GetSmallFont();
	const float PanelWidth = 520.f;
	const float PanelHeight = 182.f;
	// Sandbox (no cards): bottom middle. In a match: bottom right, above the minimap, clear of the hand.
	const AGridfallGameState* PanelState = GetWorld()->GetGameState<AGridfallGameState>();
	const AGridfallArena* PanelArena = AGridfallArena::Find(GetWorld());
	float Left = (Canvas->ClipX - PanelWidth) * 0.5f;
	float Top = Canvas->ClipY - PanelHeight - 16.f;
	if (!(PanelState && PanelState->IsSandbox()) && PanelArena)
	{
		const FBox2D Minimap = GetMinimapRect(FVector2D(Canvas->ClipX, Canvas->ClipY), PanelArena->GetMapSize());
		Left = Canvas->ClipX - PanelWidth - 20.f;
		Top = Minimap.Min.Y - PanelHeight - 12.f;
	}
	const FLinearColor TeamColor = Unit->GetTeam() == EGridfallTeam::A ? FLinearColor(0.3f, 0.9f, 1.f) : FLinearColor(1.f, 0.4f, 0.35f);
	DrawRect(FLinearColor(0.03f, 0.04f, 0.06f, 0.9f), Left, Top, PanelWidth, PanelHeight);
	DrawRect(TeamColor * 0.8f, Left, Top, PanelWidth, 3.f);

	// Portrait.
	const float PortraitSize = 160.f;
	if (Portrait)
	{
		DrawTexture(Portrait, Left + 11.f, Top + 11.f, PortraitSize, PortraitSize, 0.f, 0.f, 1.f, 1.f);
	}

	// Stats.
	const float X = Left + PortraitSize + 26.f;
	float Y = Top + 10.f;
	DrawText(FString::Printf(TEXT("%s   (Tier %d%s)"), *Spec.Name, Spec.Tier, Spec.UnitClass.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(", %s"), *Spec.UnitClass)),
		TeamColor, X, Y, Font, 1.25f);
	Y += 26.f;
	auto Line = [this, Font, X, &Y](const FString& Text)
	{
		DrawText(Text, FLinearColor(0.85f, 0.88f, 0.92f), X, Y, Font, 1.f);
		Y += 17.f;
	};
	Line(FString::Printf(TEXT("Health %d / %d    Armor %d / %d    Shield %d / %d"),
		FMath::RoundToInt(Unit->GetHealth()), FMath::RoundToInt(Unit->GetMaxHealth()),
		FMath::RoundToInt(Unit->GetArmor()), FMath::RoundToInt(Unit->GetMaxArmor()),
		FMath::RoundToInt(Unit->GetShield()), FMath::RoundToInt(Unit->GetMaxShield())));
	Line(FString::Printf(TEXT("Damage %s every %.2f s    Range %d    Accuracy %d%%"),
		*FString::SanitizeFloat(Spec.Damage), Spec.AttackInterval, FMath::RoundToInt(Spec.Range), FMath::RoundToInt(Spec.Accuracy)));
	Line(FString::Printf(TEXT("Speed %d    Sight %d    Evasion %d%%%s"), FMath::RoundToInt(Spec.MoveSpeed), FMath::RoundToInt(Spec.Sight),
		FMath::RoundToInt(Unit->GetEvasion() * 100.f), Unit->IsFlying() ? TEXT("    Flying") : TEXT("")));
	if (Spec.Magazine > 1)
	{
		Line(FString::Printf(TEXT("Magazine %d, reload %.1f s"), Spec.Magazine, Spec.Reload));
	}
	if (Spec.Ability != EGridfallAbility::None)
	{
		Line(FString::Printf(TEXT("Ability: %s"), *GridfallContent::GetAbilityName(Spec.Ability)));
	}
	if (Unit->GetUpgradeCount() > 0)
	{
		Line(FString::Printf(TEXT("Upgrades: %d"), Unit->GetUpgradeCount()));
	}
	if (!Spec.Description.IsEmpty())
	{
		DrawText(Spec.Description.Left(90) + (Spec.Description.Len() > 90 ? TEXT("...") : TEXT("")), FLinearColor(0.6f, 0.62f, 0.66f), X, Top + PanelHeight - 22.f, Font, 0.95f);
	}
}

void AGridfallHUD::UpdateSoundCues()
{
	AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	const AGridfallPlayerState* Me = PC ? PC->GetGridfallPlayerState() : nullptr;
	if (!PC || !MatchState || !Me)
	{
		return;
	}
	if (MatchState->IsMatchOver())
	{
		if (!bResultSoundPlayed)
		{
			bResultSoundPlayed = true;
			const bool bWon = Me->GetTeam() == EGridfallTeam::None || Me->GetTeam() == MatchState->WinningTeam;
			GridfallSound::PlayUI(this, bWon ? TEXT("Victory") : TEXT("Defeat"));
		}
		return;
	}
	if (Me->GetTeam() == EGridfallTeam::None || MatchState->IsSandbox())
	{
		return;
	}
	for (TActorIterator<AGridfallCore> It(GetWorld()); It; ++It)
	{
		if (It->GetTeam() != Me->GetTeam())
		{
			continue;
		}
		const float CoreHealth = It->GetHealth() + It->GetShield();
		const double Now = FPlatformTime::Seconds();
		const double Interval = GridfallContent::GetRule(TEXT("CoreAlertInterval"), 15.f);
		if (LastCoreHealth >= 0.f && CoreHealth < LastCoreHealth - 1.f && Now - LastCoreAlertTime > Interval)
		{
			LastCoreAlertTime = Now;
			GridfallSound::PlayUI(this, TEXT("CoreAlert"));
			PC->ClientShowMessage(TEXT("Your Core is under attack!"));
		}
		LastCoreHealth = CoreHealth;
		break;
	}
}

void AGridfallHUD::DrawCampLabels()
{
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	if (!MatchState || !PlayerOwner || MatchState->IsSandbox() || MatchState->Camps.Num() == 0)
	{
		return;
	}
	UFont* Font = GEngine->GetSmallFont();
	const float Now = MatchState->GetServerWorldTimeSeconds();
	for (const FGridfallCampState& Camp : MatchState->Camps)
	{
		const FGridfallNeutralSpec* Spec = GridfallContent::FindNeutral(Camp.NeutralType);
		FVector2D Screen;
		if (!Spec || !PlayerOwner->ProjectWorldLocationToScreen(FVector(Camp.Location) + FVector(0.f, 0.f, Spec->Size.Z + 250.f), Screen, true))
		{
			continue;
		}
		if (Screen.X < 0.f || Screen.Y < 0.f || Screen.X > Canvas->ClipX || Screen.Y > Canvas->ClipY)
		{
			continue;
		}
		const bool bDown = Camp.RespawnAt >= 0.f;
		const FGridfallCardSpec* Reward = GridfallContent::FindCard(Spec->RewardCardId);
		const FString Second = bDown
			? FString::Printf(TEXT("back in %ds"), FMath::Max(0, FMath::CeilToInt(Camp.RespawnAt - Now)))
			: FString::Printf(TEXT("Reward: %s"), Reward ? *Reward->Name : TEXT("-"));
		float NameWidth = 0.f;
		float LineHeight = 0.f;
		GetTextSize(Spec->Name, NameWidth, LineHeight, Font, 1.1f);
		float SecondWidth = 0.f;
		float Ignored = 0.f;
		GetTextSize(Second, SecondWidth, Ignored, Font, 1.f);
		const float BoxWidth = FMath::Max(NameWidth, SecondWidth) + 16.f;
		const float BoxLeft = Screen.X - BoxWidth * 0.5f;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), BoxLeft, Screen.Y, BoxWidth, LineHeight * 2.f + 8.f);
		const FLinearColor NameColor = bDown ? FLinearColor(0.55f, 0.55f, 0.55f) : FLinearColor(1.f, 0.85f, 0.35f);
		DrawText(Spec->Name, NameColor, Screen.X - NameWidth * 0.5f, Screen.Y + 3.f, Font, 1.1f);
		DrawText(Second, bDown ? FLinearColor(0.7f, 0.7f, 0.7f) : FLinearColor(0.85f, 0.9f, 0.95f), Screen.X - SecondWidth * 0.5f, Screen.Y + 4.f + LineHeight, Font, 1.f);
	}
}

void AGridfallHUD::DrawFrame(const FLinearColor& Color, const FBox2D& Rect, float Thickness)
{
	const FVector2D Size = Rect.GetSize();
	DrawRect(Color, Rect.Min.X, Rect.Min.Y, Size.X, Thickness);
	DrawRect(Color, Rect.Min.X, Rect.Max.Y - Thickness, Size.X, Thickness);
	DrawRect(Color, Rect.Min.X, Rect.Min.Y, Thickness, Size.Y);
	DrawRect(Color, Rect.Max.X - Thickness, Rect.Min.Y, Thickness, Size.Y);
}

void AGridfallHUD::DrawDeckPiles()
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallPlayerState* Me = PC ? PC->GetGridfallPlayerState() : nullptr;
	if (!Me || Me->GetTeam() == EGridfallTeam::None)
	{
		return;
	}
	const FVector2D Viewport(Canvas->ClipX, Canvas->ClipY);
	UFont* Font = GEngine->GetSmallFont();
	UFont* BigFont = GEngine->GetLargeFont();

	for (const bool bUnitDeck : { true, false })
	{
		const FBox2D Rect = GetDeckPileRect(bUnitDeck, Me->GetHand().Num(), Viewport);
		const FLinearColor Accent = bUnitDeck
			? GridfallContent::GetCardCategoryColor(EGridfallCardCategory::Unit)
			: GridfallContent::GetCardCategoryColor(EGridfallCardCategory::Economy);
		const int32 Count = bUnitDeck ? Me->GetUnitDeckCount() : Me->GetResourceDeckCount();
		const bool bNext = Me->IsNextDrawUnit() == bUnitDeck;

		// A small stack: two offset card backs under the top one.
		for (int32 StackIndex = 2; StackIndex >= 0; --StackIndex)
		{
			const float Offset = StackIndex * 4.f;
			FLinearColor Back = Accent * (0.12f + 0.05f * (2 - StackIndex));
			Back.A = 0.95f;
			DrawRect(Back, Rect.Min.X - Offset, Rect.Min.Y - Offset, Rect.GetSize().X, Rect.GetSize().Y);
		}
		DrawFrame(bNext ? FLinearColor::White : Accent * 0.8f, Rect, bNext ? 3.f : 2.f);
		DrawRect(Accent, Rect.Min.X, Rect.Min.Y, Rect.GetSize().X, 5.f);

		const FString Title = bUnitDeck ? TEXT("Unit deck") : TEXT("Support deck");
		float TextWidth = 0.f;
		float TextHeight = 0.f;
		GetTextSize(Title, TextWidth, TextHeight, Font, 1.f);
		DrawText(Title, Accent, Rect.GetCenter().X - TextWidth * 0.5f, Rect.Min.Y + 14.f, Font, 1.f);

		const FString CountText = FString::FromInt(Count);
		GetTextSize(CountText, TextWidth, TextHeight, BigFont, 1.f);
		DrawText(CountText, FLinearColor::White, Rect.GetCenter().X - TextWidth * 0.5f, Rect.GetCenter().Y - TextHeight * 0.5f, BigFont, 1.f);

		const FString Footer = bNext ? TEXT("draws next") : TEXT("cards left");
		GetTextSize(Footer, TextWidth, TextHeight, Font, 0.9f);
		DrawText(Footer, bNext ? FLinearColor(1.f, 0.9f, 0.4f) : FLinearColor(0.6f, 0.6f, 0.65f), Rect.GetCenter().X - TextWidth * 0.5f, Rect.Max.Y - 26.f, Font, 0.9f);
	}
}

void AGridfallHUD::DrawHealthBars()
{
	// Combat.csv HealthBars: 0 = off, 1 = damaged or selected, 2 = always, 3 = the old 3D plates (drawn by the units).
	const int32 Mode = FMath::RoundToInt(GridfallContent::GetRule(TEXT("HealthBars"), 1.f));
	if (Mode <= 0 || Mode >= 3 || !PlayerOwner)
	{
		return;
	}
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallPlayerState* Me = PC ? PC->GetGridfallPlayerState() : nullptr;
	const EGridfallTeam MyTeam = Me ? Me->GetTeam() : EGridfallTeam::None;
	const AActor* Picked = PC ? static_cast<const AActor*>(PC->GetSelectedUnit()) : nullptr;
	const AActor* PickedBuilding = PC ? static_cast<const AActor*>(PC->GetSelectedBuilding()) : nullptr;

	for (TActorIterator<AGridfallCombatant> It(GetWorld()); It; ++It)
	{
		const AGridfallCombatant* Body = *It;
		if (!Body->IsAlive() || Body->IsHidden() || Body->IsFogHidden() || (Body->IsCloaked() && Body->GetTeam() != MyTeam))
		{
			continue;
		}
		const bool bPicked = Body == Picked || Body == PickedBuilding;
		const bool bHurt = Body->GetHealth() < Body->GetMaxHealth() - 0.5f || Body->GetShield() < Body->GetMaxShield() - 0.5f
			|| Body->GetArmor() < Body->GetMaxArmor() - 0.5f;
		if (Mode == 1 && !bHurt && !bPicked)
		{
			continue;
		}

		FVector2D Screen;
		const FVector Above = Body->GetActorLocation() + FVector(0.f, 0.f, Body->GetEyeHeight() + 60.f);
		if (!PlayerOwner->ProjectWorldLocationToScreen(Above, Screen, false)
			|| Screen.X < -100.f || Screen.Y < -100.f || Screen.X > Canvas->ClipX + 100.f || Screen.Y > Canvas->ClipY + 100.f)
		{
			continue;
		}

		const bool bCore = Body->IsA<AGridfallCore>();
		const bool bStructure = bCore || Body->IsA<AGridfallBuilding>() || Body->IsA<AGridfallNeutral>();
		const float Width = bCore ? 150.f : (bStructure ? 80.f : 42.f);
		const float Height = bStructure ? 7.f : 5.f;
		const float Left = Screen.X - Width * 0.5f;
		float Y = Screen.Y;

		const float HealthFraction = FMath::Clamp(Body->GetHealthFraction(), 0.f, 1.f);
		const FLinearColor HealthColor(FMath::Clamp(2.f * (1.f - HealthFraction), 0.f, 1.f), FMath::Clamp(2.f * HealthFraction, 0.f, 1.f), 0.15f, 1.f);

		if (Body->GetMaxShield() > 0.f)
		{
			const float ShieldFraction = FMath::Clamp(Body->GetShield() / Body->GetMaxShield(), 0.f, 1.f);
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.7f), Left - 1.f, Y - 4.f, Width + 2.f, 4.f);
			DrawRect(FLinearColor(0.3f, 0.65f, 1.f, 1.f), Left, Y - 3.f, Width * ShieldFraction, 2.f);
		}
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.75f), Left - 1.f, Y - 1.f, Width + 2.f, Height + 2.f);
		DrawRect(HealthColor, Left, Y, Width * HealthFraction, Height);
		Y += Height + 1.f;
		if (Body->GetMaxArmor() > 0.f)
		{
			const float ArmorFraction = FMath::Clamp(Body->GetArmor() / Body->GetMaxArmor(), 0.f, 1.f);
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.7f), Left - 1.f, Y, Width + 2.f, 3.f);
			DrawRect(FLinearColor(1.f, 0.8f, 0.25f, 1.f), Left, Y + 0.5f, Width * ArmorFraction, 2.f);
		}
		if (bPicked)
		{
			DrawFrame(FLinearColor::White, FBox2D(FVector2D(Left - 3.f, Screen.Y - 6.f), FVector2D(Left + Width + 3.f, Y + 5.f)), 1.f);
		}
	}
}

void AGridfallHUD::DrawMinimap()
{
	const AGridfallArena* Arena = AGridfallArena::Find(GetWorld());
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallPlayerState* Me = PC ? PC->GetGridfallPlayerState() : nullptr;
	if (!Arena || !Me)
	{
		return;
	}
	const FVector2D MapSize = Arena->GetMapSize();
	const FBox2D Rect = GetMinimapRect(FVector2D(Canvas->ClipX, Canvas->ClipY), MapSize);
	const FVector2D Size = Rect.GetSize();
	auto ToMap = [&Rect, &Size, &MapSize](double WorldX, double WorldY)
	{
		return FVector2D(Rect.Min.X + (WorldX / MapSize.X + 0.5) * Size.X, Rect.Min.Y + (WorldY / MapSize.Y + 0.5) * Size.Y);
	};

	// Ground, river, lanes and build areas.
	DrawRect(FLinearColor(0.16f, 0.13f, 0.09f, 0.92f), Rect.Min.X, Rect.Min.Y, Size.X, Size.Y);
	const FVector2D RiverTop = ToMap(0.0, -1300.0);
	const FVector2D RiverBottom = ToMap(0.0, 1300.0);
	DrawRect(FLinearColor(0.08f, 0.2f, 0.24f, 0.95f), Rect.Min.X, RiverTop.Y, Size.X, RiverBottom.Y - RiverTop.Y);
	for (int32 Lane = 0; Lane < 3; ++Lane)
	{
		const FVector2D LaneTop = ToMap(Arena->GetLaneX(Lane), -MapSize.Y * 0.5);
		DrawRect(FLinearColor(0.32f, 0.27f, 0.2f, 0.9f), LaneTop.X - 2.f, Rect.Min.Y, 4.f, Size.Y);
	}
	for (const EGridfallTeam Side : { EGridfallTeam::A, EGridfallTeam::B })
	{
		const FLinearColor AreaColor = Side == EGridfallTeam::A ? FLinearColor(0.1f, 0.35f, 0.45f, 0.6f) : FLinearColor(0.45f, 0.12f, 0.1f, 0.6f);
		for (int32 Slot = 0; Slot < 3; ++Slot)
		{
			const FBox2D Area = Arena->GetBuildArea(Side, Slot);
			const FVector2D AreaMin = ToMap(Area.Min.X, Area.Min.Y);
			const FVector2D AreaMax = ToMap(Area.Max.X, Area.Max.Y);
			DrawRect(AreaColor, AreaMin.X, AreaMin.Y, AreaMax.X - AreaMin.X, AreaMax.Y - AreaMin.Y);
		}
	}

	// Weather zones (they lower accuracy; Combat.csv Weather...Accuracy).
	{
		FBox2D Zone;
		FName Weather;
		for (int32 ZoneIndex = 0; Arena->GetWeatherZone(ZoneIndex, Zone, Weather); ++ZoneIndex)
		{
			const bool bFog = Weather == FName(TEXT("Fog"));
			const FVector2D ZoneMin = ToMap(Zone.Min.X, Zone.Min.Y);
			const FVector2D ZoneMax = ToMap(Zone.Max.X, Zone.Max.Y);
			DrawRect(bFog ? FLinearColor(0.7f, 0.75f, 0.8f, 0.18f) : FLinearColor(0.5f, 0.9f, 0.2f, 0.16f),
				ZoneMin.X, ZoneMin.Y, ZoneMax.X - ZoneMin.X, ZoneMax.Y - ZoneMin.Y);
			DrawText(bFog ? TEXT("fog") : TEXT("acid"), bFog ? FLinearColor(0.85f, 0.88f, 0.9f, 0.8f) : FLinearColor(0.6f, 1.f, 0.3f, 0.8f),
				ZoneMin.X + 2.f, ZoneMin.Y + 2.f, GEngine->GetTinyFont(), 1.f);
		}
	}

	// Fog of war, a few grid cells per block.
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	const bool bSandbox = MatchState && MatchState->IsSandbox();
	const UGridfallVisionSubsystem* Vision = UGridfallVisionSubsystem::Get(GetWorld());
	const EGridfallTeam MyTeam = Me->GetTeam();
	if (Vision && Vision->HasGrid() && MyTeam != EGridfallTeam::None && !bSandbox)
	{
		const int32 Step = 2;
		const float Cell = Vision->GetCellSize();
		const FVector2D Origin = Vision->GetGridOrigin();
		for (int32 GridY = 0; GridY < Vision->GetGridHeight(); GridY += Step)
		{
			for (int32 GridX = 0; GridX < Vision->GetGridWidth(); GridX += Step)
			{
				const float Fog = Vision->GetFog(MyTeam, GridX, GridY);
				if (Fog <= 0.01f)
				{
					continue;
				}
				const FVector2D CellMin = ToMap(Origin.X + GridX * Cell, Origin.Y + GridY * Cell);
				const FVector2D CellMax = ToMap(Origin.X + (GridX + Step) * Cell, Origin.Y + (GridY + Step) * Cell);
				const float ClampedMinX = FMath::Max(static_cast<float>(CellMin.X), static_cast<float>(Rect.Min.X));
				const float ClampedMinY = FMath::Max(static_cast<float>(CellMin.Y), static_cast<float>(Rect.Min.Y));
				const float ClampedMaxX = FMath::Min(static_cast<float>(CellMax.X), static_cast<float>(Rect.Max.X));
				const float ClampedMaxY = FMath::Min(static_cast<float>(CellMax.Y), static_cast<float>(Rect.Max.Y));
				if (ClampedMaxX > ClampedMinX && ClampedMaxY > ClampedMinY)
				{
					DrawRect(FLinearColor(0.f, 0.f, 0.02f, Fog * 0.75f), ClampedMinX, ClampedMinY, ClampedMaxX - ClampedMinX, ClampedMaxY - ClampedMinY);
				}
			}
		}
	}

	// Everything your team can see: Cores, buildings, camps and units.
	for (TActorIterator<AGridfallCombatant> It(GetWorld()); It; ++It)
	{
		const AGridfallCombatant* Body = *It;
		if (!Body->IsAlive())
		{
			continue;
		}
		const bool bFriendly = Body->GetTeam() == MyTeam;
		if (!bFriendly && !bSandbox && MyTeam != EGridfallTeam::None && Vision && !Vision->CanTeamSee(MyTeam, Body))
		{
			continue;
		}
		const bool bCore = Body->IsA<AGridfallCore>();
		const bool bStructure = bCore || Body->IsA<AGridfallBuilding>() || Body->IsA<AGridfallNeutral>();
		const float Dot = bCore ? 9.f : (bStructure ? 5.f : 3.f);
		FLinearColor DotColor = FLinearColor(1.f, 0.85f, 0.3f);
		if (Body->GetTeam() == EGridfallTeam::A)
		{
			DotColor = FLinearColor(0.3f, 0.9f, 1.f);
		}
		else if (Body->GetTeam() == EGridfallTeam::B)
		{
			DotColor = FLinearColor(1.f, 0.35f, 0.3f);
		}
		const FVector Location = Body->GetActorLocation();
		const FVector2D Point = ToMap(Location.X, Location.Y);
		DrawRect(DotColor, Point.X - Dot * 0.5f, Point.Y - Dot * 0.5f, Dot, Dot);
	}

	// Where the camera is looking. Click the minimap to jump there.
	if (const APawn* Viewer = PlayerOwner ? PlayerOwner->GetPawn() : nullptr)
	{
		const FVector Focus = Viewer->GetActorLocation();
		const FVector2D Point = ToMap(Focus.X, Focus.Y);
		const FVector2D Half(Size.X * 0.16f, Size.Y * 0.08f);
		DrawFrame(FLinearColor(1.f, 1.f, 1.f, 0.85f), FBox2D(Point - Half, Point + Half), 1.f);
	}
	DrawFrame(FLinearColor(0.35f, 0.4f, 0.45f, 1.f), Rect, 2.f);
}

void AGridfallHUD::DrawSpellAim()
{
	const AGridfallPlayerController* PC = Cast<AGridfallPlayerController>(GetOwningPlayerController());
	const AGridfallPlayerState* Me = PC ? PC->GetGridfallPlayerState() : nullptr;
	if (!Me || !Me->GetHand().IsValidIndex(PC->GetSelectedHandIndex()))
	{
		return;
	}
	const FGridfallCardSpec* Card = GridfallContent::FindCard(Me->GetHand()[PC->GetSelectedHandIndex()]);
	FVector Aim;
	if (!Card || !Card->IsTargetedSpell() || !PC->GetAimLocation(Aim))
	{
		return;
	}
	const AGridfallArena* Arena = AGridfallArena::Find(GetWorld());
	const FLinearColor Color = GridfallContent::GetSpellColor(Card->SpellEffect);
	constexpr int32 Segments = 40;
	FVector2D Previous;
	bool bHavePrevious = false;
	for (int32 Step = 0; Step <= Segments; ++Step)
	{
		const float Angle = 2.f * PI * Step / Segments;
		FVector Point = Aim + FVector(FMath::Cos(Angle) * Card->Radius, FMath::Sin(Angle) * Card->Radius, 0.f);
		Point.Z = (Arena ? Arena->GetGroundHeight(Point) : Aim.Z) + 20.f;
		FVector2D Screen;
		const bool bOnScreen = PlayerOwner->ProjectWorldLocationToScreen(Point, Screen, false);
		if (bOnScreen && bHavePrevious)
		{
			DrawLine(Previous.X, Previous.Y, Screen.X, Screen.Y, Color, 2.5f);
		}
		Previous = Screen;
		bHavePrevious = bOnScreen;
	}
	FVector2D Middle;
	if (PlayerOwner->ProjectWorldLocationToScreen(Aim, Middle, false))
	{
		const FString Label = FString::Printf(TEXT("%s  (click to cast, right click cancels)"), *Card->Name);
		DrawText(Label, Color, Middle.X + 12.f, Middle.Y - 8.f, GEngine->GetSmallFont(), 1.f);
	}
}

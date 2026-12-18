#include "Core/GridfallHUD.h"

#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCore.h"
#include "EngineUtils.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallPlayerController.h"
#include "Core/GridfallPlayerState.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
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

	FLinearColor CardColor(EGridfallCardType Type)
	{
		switch (Type)
		{
		case EGridfallCardType::Building: return FLinearColor(0.10f, 0.16f, 0.28f, 0.92f);
		case EGridfallCardType::Upgrade:  return FLinearColor(0.22f, 0.12f, 0.30f, 0.92f);
		case EGridfallCardType::Tactic:   return FLinearColor(0.30f, 0.18f, 0.08f, 0.92f);
		case EGridfallCardType::Resource: return FLinearColor(0.08f, 0.26f, 0.20f, 0.92f);
		case EGridfallCardType::LevelUp:  return FLinearColor(0.36f, 0.28f, 0.04f, 0.95f);
		default:                          return FLinearColor(0.15f, 0.15f, 0.15f, 0.92f);
		}
	}
}

FBox2D AGridfallHUD::GetCardRect(int32 Index, int32 Count, const FVector2D& ViewportSize)
{
	const float TotalWidth = Count * CardSize.X + FMath::Max(0, Count - 1) * CardGap;
	const float Left = (ViewportSize.X - TotalWidth) * 0.5f + Index * (CardSize.X + CardGap);
	const float Top = ViewportSize.Y - CardBottomMargin - CardSize.Y;
	return FBox2D(FVector2D(Left, Top), FVector2D(Left + CardSize.X, Top + CardSize.Y));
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

	DrawFog();
	DrawTopPanel();
	DrawCards();
	DrawActionButtons();
	DrawUpgradeChoices();
	DrawSelectedBuilding();
	DrawResult();
}

void AGridfallHUD::DrawFog()
{
	const UGridfallVisionSubsystem* Vision = UGridfallVisionSubsystem::Get(GetWorld());
	const AGridfallArena* Arena = AGridfallArena::Find(GetWorld());
	const AGridfallPlayerState* Me = PlayerOwner ? PlayerOwner->GetPlayerState<AGridfallPlayerState>() : nullptr;
	if (!Vision || !Arena || !Me || !Vision->HasGrid() || Me->GetTeam() == EGridfallTeam::None)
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

	DrawText(FString::Printf(TEXT("Energy: %d   (+%.1f per second)"), FMath::FloorToInt(Me->GetEnergy()), Me->GetEnergyIncome()),
		FLinearColor(0.4f, 0.95f, 1.f), 40.f, Y, Font, 1.4f);
	Y += 34.f;

	DrawText(FString::Printf(TEXT("Unit deck: %d     Resource deck: %d     Next draw: %s"),
		Me->GetUnitDeckCount(), Me->GetResourceDeckCount(), Me->IsNextDrawUnit() ? TEXT("Unit") : TEXT("Resource")),
		FLinearColor(0.8f, 0.8f, 0.8f), 40.f, Y, Font);
	Y += 26.f;

	DrawText(TEXT("Click a card to play it. Buildings: click the card, then your blue build area.  Click your building, then U upgrade / X sell.  Right click cancels."),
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
		const FLinearColor Border = bSelected ? FLinearColor(1.f, 0.85f, 0.2f) : FLinearColor(0.35f, 0.35f, 0.4f);
		DrawRect(Border, Pos.X - 3.f, Pos.Y - 3.f, Size.X + 6.f, Size.Y + 6.f);
		FLinearColor Body = CardColor(Card->Type);
		if (!bAffordable)
		{
			Body = Body * 0.5f;
			Body.A = 0.92f;
		}
		DrawRect(Body, Pos.X, Pos.Y, Size.X, Size.Y);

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
			? FString::Printf(TEXT("%s  -  Tier %d"), *GridfallContent::GetCardTypeName(Card->Type), Card->Tier)
			: GridfallContent::GetCardTypeName(Card->Type);
		DrawText(TypeLine, FLinearColor(0.7f, 0.7f, 0.75f), X, Y + 2.f, Font);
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
	const bool bWon = Me && Me->GetTeam() == MatchState->WinningTeam;
	const FString Result = bWon ? TEXT("VICTORY") : TEXT("DEFEAT");
	UFont* BigFont = GEngine->GetLargeFont();
	const float Scale = 4.f;

	float Width = 0.f;
	float Height = 0.f;
	GetTextSize(Result, Width, Height, BigFont, Scale);
	DrawText(Result, bWon ? FLinearColor(0.3f, 1.f, 0.4f) : FLinearColor(1.f, 0.3f, 0.2f),
		(Canvas->ClipX - Width) * 0.5f, Canvas->ClipY * 0.3f, BigFont, Scale);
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

#include "Core/GridfallHUD.h"

#include "Combat/GridfallBuilding.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallPlayerController.h"
#include "Core/GridfallPlayerState.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"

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

	DrawTopPanel();
	DrawCards();
	DrawUpgradeChoices();
	DrawSelectedBuilding();
	DrawResult();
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
		DrawText(GridfallContent::GetCardTypeName(Card->Type), FLinearColor(0.7f, 0.7f, 0.75f), X, Y + 2.f, Font);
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

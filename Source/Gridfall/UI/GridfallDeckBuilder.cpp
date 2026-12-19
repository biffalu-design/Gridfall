#include "UI/GridfallDeckBuilder.h"

#include "Core/GridfallContent.h"
#include "Core/GridfallPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GridfallDeckBuilder"

namespace
{
	FLinearColor TierColor(int32 Tier)
	{
		switch (Tier)
		{
		case 1:  return FLinearColor(0.85f, 0.88f, 0.92f);
		case 2:  return FLinearColor(0.35f, 0.9f, 0.45f);
		case 3:  return FLinearColor(0.35f, 0.65f, 1.f);
		case 4:  return FLinearColor(0.85f, 0.5f, 1.f);
		default: return FLinearColor(1.f, 0.7f, 0.3f);
		}
	}

	/** The card's category color (Unit blue, Defense orange, Spell purple, Upgrade green, Economy gold). */
	FLinearColor CategoryColor(const FGridfallCardSpec& Card)
	{
		return GridfallContent::GetCardCategoryColor(GridfallContent::GetCardCategory(Card));
	}

	/** Button tint: the category color, softened (it multiplies the default button look). */
	FLinearColor CategoryTint(const FGridfallCardSpec& Card)
	{
		const FLinearColor Accent = CategoryColor(Card);
		return FLinearColor(0.35f + Accent.R * 0.65f, 0.35f + Accent.G * 0.65f, 0.35f + Accent.B * 0.65f, 1.f);
	}

	FString Number(float Value)
	{
		return FMath::IsNearlyEqual(Value, FMath::RoundToFloat(Value)) ? FString::FromInt(FMath::RoundToInt(Value)) : FString::Printf(TEXT("%.1f"), Value);
	}

	/** "Spawns 3 The Trio every 30 s" and a stats line, for building cards. */
	void DescribeBuilding(const FGridfallCardSpec& Card, FString& OutSpawns, FString& OutStats)
	{
		const FGridfallBuildingSpec* Building = Card.Type == EGridfallCardType::Building ? GridfallContent::FindBuilding(Card.BuildingType) : nullptr;
		if (!Building)
		{
			return;
		}
		if (const FGridfallUnitSpec* Unit = GridfallContent::FindUnit(Building->UnitType))
		{
			OutSpawns = Unit->SquadSize > 1
				? FString::Printf(TEXT("Spawns %d x %s every %s s"), Unit->SquadSize, *Unit->Name, *Number(Building->SpawnInterval))
				: FString::Printf(TEXT("Spawns %s every %s s"), *Unit->Name, *Number(Building->SpawnInterval));
			OutStats = FString::Printf(TEXT("%s HP  |  %s armor  |  %s dmg  |  range %s"),
				*Number(Unit->MaxHealth), *Number(Unit->MaxArmor), *Number(Unit->Damage), *Number(Unit->Range));
			if (Unit->bFlying)
			{
				OutStats += TEXT("  |  flying");
			}
		}
		else
		{
			OutSpawns = TEXT("Defense turret");
			OutStats = FString::Printf(TEXT("%s HP  |  %s dmg  |  range %s"),
				*Number(Building->MaxHealth), *Number(Building->TurretDamage), *Number(Building->TurretRange));
		}
	}
}

void FGridfallDeckBuilder::Open(AGridfallPlayerController* InController, const FString& InStatus)
{
	if (IsOpen() || !InController || !GEngine || !GEngine->GameViewport)
	{
		return;
	}
	OwningController = InController;
	Deck = GridfallContent::LoadSavedDeck();
	TierFilter = 0;
	Status = InStatus;

	// Widgets hold a weak pointer back, so the builder and its widgets don't keep each other alive.
	const TWeakPtr<FGridfallDeckBuilder> WeakThis = AsShared();
	auto MakeButton = [WeakThis](const FText& Label, TFunction<void(FGridfallDeckBuilder&)> Action, TAttribute<bool> Enabled = true) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ContentPadding(FMargin(16.f, 8.f))
			.IsEnabled(Enabled)
			.OnClicked_Lambda([WeakThis, Action]()
			{
				if (const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin())
				{
					Action(*Builder);
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(Label).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
			];
	};
	auto BoundText = [WeakThis](FText (FGridfallDeckBuilder::*Getter)() const)
	{
		return TAttribute<FText>::CreateLambda([WeakThis, Getter]()
		{
			const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin();
			return Builder ? ((*Builder).*Getter)() : FText::GetEmpty();
		});
	};
	const TAttribute<bool> CanPlay = TAttribute<bool>::CreateLambda([WeakThis]()
	{
		const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin();
		return Builder && Builder->IsDeckOk();
	});

	// Tier filter tabs: All, Tier 1 ... Tier 4.
	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	for (int32 Tier = 0; Tier <= 4; ++Tier)
	{
		const FText Label = Tier == 0 ? LOCTEXT("AllTiers", "All") : FText::Format(LOCTEXT("TierTab", "Tier {0}"), Tier);
		Tabs->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
		[
			MakeButton(Label, [Tier](FGridfallDeckBuilder& Builder) { Builder.SetTierFilter(Tier); })
		];
	}

	// Color key: one swatch per card category.
	TSharedRef<SHorizontalBox> Legend = SNew(SHorizontalBox);
	for (const EGridfallCardCategory Category : { EGridfallCardCategory::Unit, EGridfallCardCategory::Defense, EGridfallCardCategory::Spell,
		EGridfallCardCategory::Upgrade, EGridfallCardCategory::Economy })
	{
		const FLinearColor Swatch = GridfallContent::GetCardCategoryColor(Category);
		Legend->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(SBox).WidthOverride(14.f).HeightOverride(14.f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(Swatch)
			]
		];
		Legend->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 18.f, 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(GridfallContent::GetCardCategoryName(Category)))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
			.ColorAndOpacity(Swatch)
		];
	}

	TSharedRef<SWrapBox> NewCollection = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8.f, 8.f));
	CollectionBox = NewCollection;
	TSharedRef<SVerticalBox> NewDeckList = SNew(SVerticalBox);
	DeckListBox = NewDeckList;

	Root = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.02f, 0.025f, 0.035f, 0.97f))
		.Padding(24.f)
		[
			SNew(SVerticalBox)
			// Title
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Title", "Build your deck: Cyborgs"))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
				.ColorAndOpacity(FLinearColor(0.3f, 0.9f, 1.f))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 14.f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(FText::Format(LOCTEXT("Rules", "Pick exactly {0} cards, at most {1} copies of each. Tier 2-4 cards sit in your deck undrawn until you unlock their tier during the match, so don't load up on them. Click a card to add it; click a row in your deck to take one out."),
					GridfallContent::GetDeckSize(), GridfallContent::GetMaxCopies()))
				.ColorAndOpacity(FLinearColor(0.72f, 0.77f, 0.82f))
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SHorizontalBox)
				// Collection
				+ SHorizontalBox::Slot().FillWidth(0.7f).Padding(0.f, 0.f, 18.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
					[
						Tabs
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
					[
						Legend
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							NewCollection
						]
					]
				]
				// Deck
				+ SHorizontalBox::Slot().FillWidth(0.3f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.06f, 0.08f, 0.11f, 1.f))
					.Padding(14.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(BoundText(&FGridfallDeckBuilder::GetCountText))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
							.ColorAndOpacity(FLinearColor::White)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 10.f)
						[
							SNew(STextBlock)
							.Text(BoundText(&FGridfallDeckBuilder::GetTierSummaryText))
							.ColorAndOpacity(FLinearColor(0.65f, 0.7f, 0.75f))
						]
						+ SVerticalBox::Slot().FillHeight(1.f)
						[
							SNew(SScrollBox)
							+ SScrollBox::Slot()
							[
								NewDeckList
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f)
						[
							SNew(STextBlock)
							.AutoWrapText(true)
							.Text(BoundText(&FGridfallDeckBuilder::GetStatusText))
							.ColorAndOpacity(FLinearColor(1.f, 0.8f, 0.4f))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
							[
								MakeButton(LOCTEXT("Starter", "Starter deck"), [](FGridfallDeckBuilder& Builder) { Builder.UseStarterDeck(); })
							]
							+ SHorizontalBox::Slot().FillWidth(1.f)
							[
								MakeButton(LOCTEXT("Clear", "Clear"), [](FGridfallDeckBuilder& Builder) { Builder.ClearDeck(); })
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
						[
							MakeButton(LOCTEXT("Play", "Play"), [](FGridfallDeckBuilder& Builder) { Builder.Submit(false); }, CanPlay)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							MakeButton(LOCTEXT("Sandbox", "Play in Sandbox"), [](FGridfallDeckBuilder& Builder) { Builder.Submit(true); }, CanPlay)
						]
					]
				]
			]
		];

	RefreshCollection();
	RefreshDeckList();

	GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), 40);

	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(Root);
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InController->SetInputMode(InputMode);
}

void FGridfallDeckBuilder::Close()
{
	if (!IsOpen())
	{
		return;
	}
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Root.ToSharedRef());
	}
	Root.Reset();
	CollectionBox.Reset();
	DeckListBox.Reset();

	if (AGridfallPlayerController* Controller = OwningController.Get())
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Controller->SetInputMode(InputMode);
	}
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

TSharedRef<SWidget> FGridfallDeckBuilder::MakeCardTile(int32 CardId)
{
	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	if (!Card)
	{
		return SNullWidget::NullWidget;
	}

	FString Spawns;
	FString Stats;
	DescribeBuilding(*Card, Spawns, Stats);
	const FString TypeLine = FString::Printf(TEXT("%s  |  Tier %d"), *GridfallContent::GetCardCategoryName(GridfallContent::GetCardCategory(*Card)), Card->Tier);
	const int32 MaxCopies = GridfallContent::GetMaxCopies();

	const TWeakPtr<FGridfallDeckBuilder> WeakThis = AsShared();
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(STextBlock)
				.Text(FText::AsNumber(Card->Cost))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
				.ColorAndOpacity(FLinearColor(1.f, 0.85f, 0.3f))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(FText::FromString(Card->Name))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
				.ColorAndOpacity(FLinearColor::White)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TypeLine))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
			.ColorAndOpacity(CategoryColor(*Card))
		];
	if (!Spawns.IsEmpty())
	{
		Body->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			SNew(STextBlock).AutoWrapText(true).Text(FText::FromString(Spawns))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(FLinearColor(0.3f, 0.9f, 1.f))
		];
		Body->AddSlot().AutoHeight()
		[
			SNew(STextBlock).AutoWrapText(true).Text(FText::FromString(Stats))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(FLinearColor(0.8f, 0.8f, 0.8f))
		];
	}
	Body->AddSlot().FillHeight(1.f).Padding(0.f, 4.f, 0.f, 0.f)
	[
		SNew(STextBlock).AutoWrapText(true).Text(FText::FromString(Card->Description))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
		.ColorAndOpacity(FLinearColor(0.68f, 0.72f, 0.76f))
	];
	Body->AddSlot().AutoHeight().HAlign(HAlign_Right)
	[
		SNew(STextBlock)
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
		.Text_Lambda([WeakThis, CardId, MaxCopies]()
		{
			const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin();
			const int32 Copies = Builder ? Builder->CountOf(CardId) : 0;
			return FText::Format(LOCTEXT("InDeck", "In deck {0}/{1}"), Copies, MaxCopies);
		})
		.ColorAndOpacity_Lambda([WeakThis, CardId]()
		{
			const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin();
			const bool bInDeck = Builder && Builder->CountOf(CardId) > 0;
			return FSlateColor(bInDeck ? FLinearColor(0.4f, 1.f, 0.5f) : FLinearColor(0.5f, 0.5f, 0.5f));
		})
	];

	return SNew(SBox)
		.WidthOverride(220.f)
		.HeightOverride(200.f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(FSlateColor(CategoryTint(*Card)))
			.ContentPadding(FMargin(10.f, 8.f))
			.ToolTipText(LOCTEXT("AddTip", "Click to add a copy to your deck"))
			.OnClicked_Lambda([WeakThis, CardId]()
			{
				if (const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin())
				{
					Builder->AddCard(CardId);
				}
				return FReply::Handled();
			})
			[
				Body
			]
		];
}

void FGridfallDeckBuilder::RefreshCollection()
{
	if (!CollectionBox.IsValid())
	{
		return;
	}
	CollectionBox->ClearChildren();
	for (const int32 CardId : GridfallContent::GetCollectibleCards())
	{
		const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
		if (Card && (TierFilter == 0 || Card->Tier == TierFilter))
		{
			CollectionBox->AddSlot()
			[
				MakeCardTile(CardId)
			];
		}
	}
}

void FGridfallDeckBuilder::RefreshDeckList()
{
	if (!DeckListBox.IsValid())
	{
		return;
	}
	DeckListBox->ClearChildren();

	// One row per card, in the collection's order (tier, then cost).
	const TWeakPtr<FGridfallDeckBuilder> WeakThis = AsShared();
	for (const int32 CardId : GridfallContent::GetCollectibleCards())
	{
		const int32 Copies = CountOf(CardId);
		const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
		if (Copies <= 0 || !Card)
		{
			continue;
		}
		DeckListBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(FSlateColor(CategoryTint(*Card)))
			.ContentPadding(FMargin(8.f, 5.f))
			.ToolTipText(LOCTEXT("RemoveTip", "Click to take one copy out"))
			.OnClicked_Lambda([WeakThis, CardId]()
			{
				if (const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin())
				{
					Builder->RemoveCard(CardId);
				}
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SBox).WidthOverride(6.f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(CategoryColor(*Card))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SBox).WidthOverride(34.f)
					[
						SNew(STextBlock).Text(FText::AsNumber(Card->Cost))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
						.ColorAndOpacity(FLinearColor(1.f, 0.85f, 0.3f))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock).Text(FText::Format(LOCTEXT("TierShort", "T{0}"), Card->Tier))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					.ColorAndOpacity(TierColor(Card->Tier))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(STextBlock).Text(FText::FromString(Card->Name))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
					.ColorAndOpacity(FLinearColor::White)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(STextBlock).Text(FText::Format(LOCTEXT("Copies", "x{0}"), Copies))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(FLinearColor(0.4f, 1.f, 0.5f))
				]
			]
		];
	}
}

void FGridfallDeckBuilder::AddCard(int32 CardId)
{
	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	if (!Card)
	{
		return;
	}
	if (Deck.Num() >= GridfallContent::GetDeckSize())
	{
		Status = FString::Printf(TEXT("The deck is full (%d cards). Take a card out first."), GridfallContent::GetDeckSize());
		return;
	}
	if (CountOf(CardId) >= GridfallContent::GetMaxCopies())
	{
		Status = FString::Printf(TEXT("At most %d copies of %s."), GridfallContent::GetMaxCopies(), *Card->Name);
		return;
	}
	Deck.Add(CardId);
	Status.Reset();
	RefreshDeckList();
}

void FGridfallDeckBuilder::RemoveCard(int32 CardId)
{
	if (Deck.RemoveSingle(CardId) > 0)
	{
		Status.Reset();
		RefreshDeckList();
	}
}

void FGridfallDeckBuilder::SetTierFilter(int32 Tier)
{
	TierFilter = Tier;
	RefreshCollection();
}

void FGridfallDeckBuilder::UseStarterDeck()
{
	Deck = GridfallContent::MakeStarterUnitDeck();
	Status = TEXT("Loaded the starter deck from Data/Decks.csv.");
	RefreshDeckList();
}

void FGridfallDeckBuilder::ClearDeck()
{
	Deck.Reset();
	Status.Reset();
	RefreshDeckList();
}

void FGridfallDeckBuilder::Submit(bool bThenSandbox)
{
	FString Problem;
	if (!IsDeckOk(&Problem))
	{
		Status = Problem;
		return;
	}
	if (AGridfallPlayerController* Controller = OwningController.Get())
	{
		GridfallContent::SaveDeck(Deck);
		// The controller closes this window.
		Controller->SubmitDeck(Deck, bThenSandbox);
	}
}

int32 FGridfallDeckBuilder::CountOf(int32 CardId) const
{
	int32 Copies = 0;
	for (const int32 Id : Deck)
	{
		Copies += Id == CardId ? 1 : 0;
	}
	return Copies;
}

bool FGridfallDeckBuilder::IsDeckOk(FString* OutProblem) const
{
	FString Problem;
	const bool bOk = GridfallContent::IsDeckValid(Deck, Problem);
	if (OutProblem)
	{
		*OutProblem = Problem;
	}
	return bOk;
}

FText FGridfallDeckBuilder::GetCountText() const
{
	return FText::Format(LOCTEXT("Count", "Your deck: {0} / {1}"), Deck.Num(), GridfallContent::GetDeckSize());
}

FText FGridfallDeckBuilder::GetTierSummaryText() const
{
	int32 PerTier[5] = { 0, 0, 0, 0, 0 };
	int32 TotalCost = 0;
	for (const int32 CardId : Deck)
	{
		if (const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId))
		{
			++PerTier[FMath::Clamp(Card->Tier, 0, 4)];
			TotalCost += Card->Cost;
		}
	}
	const FString Average = Deck.Num() > 0 ? FString::FromInt(FMath::RoundToInt(static_cast<float>(TotalCost) / static_cast<float>(Deck.Num()))) : FString(TEXT("-"));
	return FText::FromString(FString::Printf(TEXT("T1 %d  |  T2 %d  |  T3 %d  |  T4 %d  |  average cost %s"),
		PerTier[1] + PerTier[0], PerTier[2], PerTier[3], PerTier[4], *Average));
}

FText FGridfallDeckBuilder::GetStatusText() const
{
	if (!Status.IsEmpty())
	{
		return FText::FromString(Status);
	}
	FString Problem;
	return IsDeckOk(&Problem) ? LOCTEXT("Ready", "Deck is ready. Press Play.") : FText::FromString(Problem);
}

#undef LOCTEXT_NAMESPACE

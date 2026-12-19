#include "UI/GridfallDeckBuilder.h"

#include "Core/GridfallContent.h"
#include "Core/GridfallPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/GridfallMenus.h"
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
	GridfallContent::LoadSavedDeck(UnitCards, SupportCards);
	TierFilter = 0;
	Status = InStatus;
	BotDifficulty = GridfallSettings::GetBotDifficulty();

	// Widgets hold a weak pointer back, so the builder and its widgets don't keep each other alive.
	const TWeakPtr<FGridfallDeckBuilder> WeakThis = AsShared();
	auto MakeButton = [WeakThis](const FText& Label, TFunction<void(FGridfallDeckBuilder&)> Action, TAttribute<bool> Enabled = true) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ContentPadding(FMargin(16.f, 8.f))
			.HAlign(HAlign_Center)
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

	Root = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.02f, 0.025f, 0.035f, 0.97f))
		.Padding(24.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Title", "Build your decks: Cyborgs"))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
				.ColorAndOpacity(FLinearColor(0.3f, 0.9f, 1.f))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 14.f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(FText::Format(LOCTEXT("Rules", "Two decks, drawn from in turn. Unit deck (left): {0} unit buildings. Support deck (right): {1} defenses, spells, upgrades and economy cards. At most {2} copies of a card. Click a card to add it to the deck it belongs in; click a deck row to take one out. Tier 2-4 cards stay undrawn until you unlock their tier in the match."),
					GridfallContent::GetDeckSize(), GridfallContent::GetSupportDeckSize(), GridfallContent::GetMaxCopies()))
				.ColorAndOpacity(FLinearColor(0.72f, 0.77f, 0.82f))
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SHorizontalBox)
				// Unit deck
				+ SHorizontalBox::Slot().FillWidth(0.22f)
				[
					MakeDeckPanel(true)
				]
				// Collection and buttons
				+ SHorizontalBox::Slot().FillWidth(0.56f).Padding(18.f, 0.f)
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
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Text_Lambda([WeakThis]()
						{
							const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin();
							return Builder ? Builder->GetStatusText() : FText::GetEmpty();
						})
						.ColorAndOpacity(FLinearColor(1.f, 0.8f, 0.4f))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
					[
						MakeBotRow()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.8f).Padding(0.f, 0.f, 6.f, 0.f)
						[
							MakeButton(LOCTEXT("Menu", "Main menu"), [](FGridfallDeckBuilder& Builder)
							{
								if (AGridfallPlayerController* Controller = Builder.OwningController.Get())
								{
									Controller->ReturnToMainMenu(); // closes this window
								}
							})
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
						[
							MakeButton(LOCTEXT("Starter", "Starter decks"), [](FGridfallDeckBuilder& Builder) { Builder.UseStarterDeck(); })
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
						[
							MakeButton(LOCTEXT("Clear", "Clear both"), [](FGridfallDeckBuilder& Builder) { Builder.ClearDeck(); })
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
						[
							MakeButton(LOCTEXT("Sandbox", "Play in Sandbox"), [](FGridfallDeckBuilder& Builder) { Builder.Submit(true); }, CanPlay)
						]
						+ SHorizontalBox::Slot().FillWidth(1.4f)
						[
							MakeButton(LOCTEXT("Play", "Play"), [](FGridfallDeckBuilder& Builder) { Builder.Submit(false); }, CanPlay)
						]
					]
				]
				// Support deck
				+ SHorizontalBox::Slot().FillWidth(0.22f)
				[
					MakeDeckPanel(false)
				]
			]
		];

	RefreshCollection();
	RefreshDeckLists();

	GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), 40);

	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(Root);
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InController->SetInputMode(InputMode);
}

TSharedRef<SWidget> FGridfallDeckBuilder::MakeDeckPanel(bool bUnitDeck)
{
	const TWeakPtr<FGridfallDeckBuilder> WeakThis = AsShared();
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	(bUnitDeck ? UnitListBox : SupportListBox) = List;

	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.06f, 0.08f, 0.11f, 1.f))
		.Padding(14.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text_Lambda([WeakThis, bUnitDeck]()
				{
					const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin();
					return Builder ? Builder->GetCountText(bUnitDeck) : FText::GetEmpty();
				})
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
				.ColorAndOpacity(bUnitDeck ? GridfallContent::GetCardCategoryColor(EGridfallCardCategory::Unit) : FLinearColor(1.f, 0.84f, 0.2f))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 10.f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text_Lambda([WeakThis, bUnitDeck]()
				{
					const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin();
					return Builder ? Builder->GetSummaryText(bUnitDeck) : FText::GetEmpty();
				})
				.ColorAndOpacity(FLinearColor(0.65f, 0.7f, 0.75f))
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					List
				]
			]
		];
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
	UnitListBox.Reset();
	SupportListBox.Reset();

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

void FGridfallDeckBuilder::RefreshDeckLists()
{
	if (UnitListBox.IsValid())
	{
		FillDeckList(*UnitListBox, UnitCards);
	}
	if (SupportListBox.IsValid())
	{
		FillDeckList(*SupportListBox, SupportCards);
	}
}

void FGridfallDeckBuilder::FillDeckList(SVerticalBox& List, const TArray<int32>& Cards)
{
	List.ClearChildren();

	// One row per card, in the collection's order (tier, then cost).
	const TWeakPtr<FGridfallDeckBuilder> WeakThis = AsShared();
	for (const int32 CardId : GridfallContent::GetCollectibleCards())
	{
		int32 Copies = 0;
		for (const int32 Id : Cards)
		{
			Copies += Id == CardId ? 1 : 0;
		}
		const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
		if (Copies <= 0 || !Card)
		{
			continue;
		}
		List.AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(FSlateColor(CategoryTint(*Card)))
			.ContentPadding(FMargin(6.f, 5.f))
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
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SBox).WidthOverride(6.f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(CategoryColor(*Card))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SBox).WidthOverride(30.f)
					[
						SNew(STextBlock).Text(FText::AsNumber(Card->Cost))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
						.ColorAndOpacity(FLinearColor(1.f, 0.85f, 0.3f))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(STextBlock).Text(FText::Format(LOCTEXT("TierShort", "T{0}"), Card->Tier))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					.ColorAndOpacity(TierColor(Card->Tier))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(STextBlock).Text(FText::FromString(Card->Name))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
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
	const bool bUnitDeck = GridfallContent::IsUnitDeckCard(CardId);
	TArray<int32>& Cards = bUnitDeck ? UnitCards : SupportCards;
	const int32 Size = bUnitDeck ? GridfallContent::GetDeckSize() : GridfallContent::GetSupportDeckSize();
	if (Cards.Num() >= Size)
	{
		Status = FString::Printf(TEXT("The %s is full (%d cards). Take a card out first."), bUnitDeck ? TEXT("unit deck") : TEXT("support deck"), Size);
		return;
	}
	if (CountOf(CardId) >= GridfallContent::GetMaxCopies())
	{
		Status = FString::Printf(TEXT("At most %d copies of %s."), GridfallContent::GetMaxCopies(), *Card->Name);
		return;
	}
	Cards.Add(CardId);
	Status.Reset();
	RefreshDeckLists();
}

void FGridfallDeckBuilder::RemoveCard(int32 CardId)
{
	if (UnitCards.RemoveSingle(CardId) > 0 || SupportCards.RemoveSingle(CardId) > 0)
	{
		Status.Reset();
		RefreshDeckLists();
	}
}

void FGridfallDeckBuilder::SetTierFilter(int32 Tier)
{
	TierFilter = Tier;
	RefreshCollection();
}

void FGridfallDeckBuilder::UseStarterDeck()
{
	UnitCards = GridfallContent::MakeStarterUnitDeck();
	SupportCards = GridfallContent::MakeStarterResourceDeck();
	Status = TEXT("Loaded the starter decks from Data/Decks.csv.");
	RefreshDeckLists();
}

void FGridfallDeckBuilder::ClearDeck()
{
	UnitCards.Reset();
	SupportCards.Reset();
	Status.Reset();
	RefreshDeckLists();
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
		GridfallContent::SaveDeck(UnitCards, SupportCards);
		Controller->SetBotDifficulty(BotDifficulty);
		// The controller closes this window.
		Controller->SubmitDeck(UnitCards, SupportCards, bThenSandbox);
	}
}

void FGridfallDeckBuilder::SetBotDifficulty(int32 Level)
{
	BotDifficulty = FMath::Clamp(Level, 0, 2);
	GridfallSettings::SetBotDifficulty(BotDifficulty);
}

void FGridfallDeckBuilder::WatchBots()
{
	if (AGridfallPlayerController* Controller = OwningController.Get())
	{
		// The controller closes this window.
		Controller->SetBotDifficulty(BotDifficulty);
		Controller->WatchBots();
	}
}

TSharedRef<SWidget> FGridfallDeckBuilder::MakeBotRow()
{
	const TWeakPtr<FGridfallDeckBuilder> WeakThis = AsShared();
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
		[
			SNew(STextBlock).Text(LOCTEXT("Bots", "Bots:")).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
		];
	const FText Names[] = { LOCTEXT("Easy", "Easy"), LOCTEXT("Normal", "Normal"), LOCTEXT("Hard", "Hard") };
	for (int32 Level = 0; Level < 3; ++Level)
	{
		Row->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(SButton)
			.ContentPadding(FMargin(10.f, 6.f))
			.HAlign(HAlign_Center)
			.ButtonColorAndOpacity_Lambda([WeakThis, Level]() -> FSlateColor
			{
				const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin();
				return FSlateColor((Builder && Builder->BotDifficulty == Level) ? FLinearColor(0.2f, 0.75f, 0.4f) : FLinearColor(0.35f, 0.35f, 0.4f));
			})
			.OnClicked_Lambda([WeakThis, Level]()
			{
				if (const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin())
				{
					Builder->SetBotDifficulty(Level);
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(Names[Level]).Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
			]
		];
	}
	Row->AddSlot().FillWidth(1.4f)
	[
		SNew(SButton)
		.ContentPadding(FMargin(10.f, 6.f))
		.HAlign(HAlign_Center)
		.ToolTipText(LOCTEXT("WatchTip", "Sit this one out: a bot takes your seat and you watch 2 bots vs 2 bots with the whole map visible."))
		.OnClicked_Lambda([WeakThis]()
		{
			if (const TSharedPtr<FGridfallDeckBuilder> Builder = WeakThis.Pin())
			{
				Builder->WatchBots();
			}
			return FReply::Handled();
		})
		[
			SNew(STextBlock).Text(LOCTEXT("Watch", "Watch bots")).Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
		]
	];
	return Row;
}

int32 FGridfallDeckBuilder::CountOf(int32 CardId) const
{
	int32 Copies = 0;
	for (const TArray<int32>* Cards : { &UnitCards, &SupportCards })
	{
		for (const int32 Id : *Cards)
		{
			Copies += Id == CardId ? 1 : 0;
		}
	}
	return Copies;
}

bool FGridfallDeckBuilder::IsDeckOk(FString* OutProblem) const
{
	FString Problem;
	const bool bOk = GridfallContent::IsDeckValid(UnitCards, SupportCards, Problem);
	if (OutProblem)
	{
		*OutProblem = Problem;
	}
	return bOk;
}

FText FGridfallDeckBuilder::GetCountText(bool bUnitDeck) const
{
	return bUnitDeck
		? FText::Format(LOCTEXT("UnitCount", "Unit deck: {0} / {1}"), UnitCards.Num(), GridfallContent::GetDeckSize())
		: FText::Format(LOCTEXT("SupportCount", "Support deck: {0} / {1}"), SupportCards.Num(), GridfallContent::GetSupportDeckSize());
}

FText FGridfallDeckBuilder::GetSummaryText(bool bUnitDeck) const
{
	const TArray<int32>& Cards = bUnitDeck ? UnitCards : SupportCards;
	int32 PerTier[5] = { 0, 0, 0, 0, 0 };
	int32 TotalCost = 0;
	for (const int32 CardId : Cards)
	{
		if (const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId))
		{
			++PerTier[FMath::Clamp(Card->Tier, 0, 4)];
			TotalCost += Card->Cost;
		}
	}
	const FString Average = Cards.Num() > 0 ? FString::FromInt(FMath::RoundToInt(static_cast<float>(TotalCost) / static_cast<float>(Cards.Num()))) : FString(TEXT("-"));
	return FText::FromString(FString::Printf(TEXT("T1 %d  |  T2 %d  |  T3 %d  |  T4 %d\naverage cost %s"),
		PerTier[1] + PerTier[0], PerTier[2], PerTier[3], PerTier[4], *Average));
}

FText FGridfallDeckBuilder::GetStatusText() const
{
	if (!Status.IsEmpty())
	{
		return FText::FromString(Status);
	}
	FString Problem;
	return IsDeckOk(&Problem) ? LOCTEXT("Ready", "Both decks are ready. Press Play.") : FText::FromString(Problem);
}

#undef LOCTEXT_NAMESPACE

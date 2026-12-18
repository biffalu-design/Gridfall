#include "UI/GridfallIdeasPanel.h"

#include "Core/GridfallContent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GridfallIdeas"

void FGridfallIdeasPanel::Open(APlayerController* InController, int32 UnitType)
{
	if (IsOpen() || !InController || !GEngine || !GEngine->GameViewport)
	{
		return;
	}
	OwningController = InController;
	PickedUnit = GridfallContent::GetUnitSpecs().IsValidIndex(UnitType) ? UnitType : INDEX_NONE;
	Status = FString::Printf(TEXT("%d ideas waiting in Data/Ideas.csv."), GridfallContent::CountOpenIdeas());

	// Widgets hold a weak pointer back, so the panel and its widgets don't keep each other alive.
	const TWeakPtr<FGridfallIdeasPanel> WeakThis = AsShared();
	auto MakeButton = [WeakThis](const FText& Label, TFunction<void(FGridfallIdeasPanel&)> Action) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ContentPadding(FMargin(14.f, 6.f))
			.OnClicked_Lambda([WeakThis, Action]()
			{
				if (const TSharedPtr<FGridfallIdeasPanel> Panel = WeakThis.Pin())
				{
					Action(*Panel);
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(Label).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
			];
	};

	TSharedRef<SMultiLineEditableTextBox> NewTextBox = SNew(SMultiLineEditableTextBox)
		.AutoWrapText(true)
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
		.HintText(LOCTEXT("Hint", "e.g. Enforcer level 2 upgrade: jump jets, so it can leap the river once every 20 s."));
	TextBox = NewTextBox;

	Root = SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(640.f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.03f, 0.04f, 0.06f, 0.96f))
				.Padding(18.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("Title", "Unit ideas"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
						.ColorAndOpacity(FLinearColor::White)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 12.f)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Text(LOCTEXT("Explain", "Write upgrade or behavior ideas in your own words. They're saved to Data/Ideas.csv; push it with GitHub Desktop and Claude will tidy them up and build them in the next update."))
						.ColorAndOpacity(FLinearColor(0.75f, 0.8f, 0.85f))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							MakeButton(LOCTEXT("Prev", "<"), [](FGridfallIdeasPanel& Panel) { Panel.CycleUnit(-1); })
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).HAlign(HAlign_Center)
						[
							SNew(STextBlock)
							.Text_Lambda([WeakThis]()
							{
								const TSharedPtr<FGridfallIdeasPanel> Panel = WeakThis.Pin();
								return Panel ? Panel->GetUnitText() : FText::GetEmpty();
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
							.ColorAndOpacity(FLinearColor(0.3f, 0.9f, 1.f))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							MakeButton(LOCTEXT("Next", ">"), [](FGridfallIdeasPanel& Panel) { Panel.CycleUnit(1); })
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox)
						.HeightOverride(200.f)
						[
							NewTextBox
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Text_Lambda([WeakThis]()
						{
							const TSharedPtr<FGridfallIdeasPanel> Panel = WeakThis.Pin();
							return Panel ? Panel->GetStatusText() : FText::GetEmpty();
						})
						.ColorAndOpacity(FLinearColor(0.85f, 0.85f, 0.6f))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							MakeButton(LOCTEXT("Save", "Save idea"), [](FGridfallIdeasPanel& Panel) { Panel.SaveIdea(); })
						]
						+ SHorizontalBox::Slot().FillWidth(1.f)
						[
							SNullWidget::NullWidget
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							MakeButton(LOCTEXT("Close", "Close"), [](FGridfallIdeasPanel& Panel) { Panel.Close(); })
						]
					]
				]
			]
		];

	GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), 50);

	// Typing goes to the text box (not the camera keys) while the window is open.
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(NewTextBox);
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InController->SetInputMode(InputMode);
}

void FGridfallIdeasPanel::Close()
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
	TextBox.Reset();

	if (APlayerController* Controller = OwningController.Get())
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

FText FGridfallIdeasPanel::GetUnitText() const
{
	const TArray<FGridfallUnitSpec>& Units = GridfallContent::GetUnitSpecs();
	return Units.IsValidIndex(PickedUnit) ? FText::FromString(Units[PickedUnit].Name) : LOCTEXT("General", "General (not one unit)");
}

FText FGridfallIdeasPanel::GetStatusText() const
{
	return FText::FromString(Status);
}

void FGridfallIdeasPanel::CycleUnit(int32 Step)
{
	// Order: General, then every unit.
	const int32 Count = GridfallContent::GetUnitSpecs().Num() + 1;
	const int32 Position = (PickedUnit + 1 + Step + Count) % Count;
	PickedUnit = Position - 1;
}

void FGridfallIdeasPanel::SaveIdea()
{
	if (!TextBox.IsValid())
	{
		return;
	}
	const TArray<FGridfallUnitSpec>& Units = GridfallContent::GetUnitSpecs();
	const FString UnitName = Units.IsValidIndex(PickedUnit) ? Units[PickedUnit].Name : FString(TEXT("General"));
	if (GridfallContent::SaveIdea(UnitName, TextBox->GetText().ToString(), Status))
	{
		TextBox->SetText(FText::GetEmpty());
	}
}

#undef LOCTEXT_NAMESPACE

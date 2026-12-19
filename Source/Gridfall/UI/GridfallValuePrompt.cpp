#include "UI/GridfallValuePrompt.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GridfallValuePrompt"

void FGridfallValuePrompt::Open(APlayerController* InController, const FString& Title, const FString& InitialText, TFunction<void(float)> InOnCommit)
{
	Close();
	if (!InController || !GEngine || !GEngine->GameViewport)
	{
		return;
	}
	OwningController = InController;
	OnCommit = MoveTemp(InOnCommit);
	Error.Reset();

	const TWeakPtr<FGridfallValuePrompt> WeakThis = AsShared();
	TSharedRef<SEditableTextBox> NewTextBox = SNew(SEditableTextBox)
		.Text(FText::FromString(InitialText))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
		.SelectAllTextWhenFocused(true)
		.ClearKeyboardFocusOnCommit(false)
		.OnTextCommitted_Lambda([WeakThis](const FText&, ETextCommit::Type CommitType)
		{
			const TSharedPtr<FGridfallValuePrompt> Prompt = WeakThis.Pin();
			if (!Prompt)
			{
				return;
			}
			if (CommitType == ETextCommit::OnEnter)
			{
				Prompt->Commit();
			}
			else if (CommitType == ETextCommit::OnCleared)
			{
				Prompt->Close(); // Escape
			}
		});
	TextBox = NewTextBox;

	auto MakeButton = [WeakThis](const FText& Label, bool bCommit) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ContentPadding(FMargin(12.f, 4.f))
			.OnClicked_Lambda([WeakThis, bCommit]()
			{
				if (const TSharedPtr<FGridfallValuePrompt> Prompt = WeakThis.Pin())
				{
					if (bCommit)
					{
						Prompt->Commit();
					}
					else
					{
						Prompt->Close();
					}
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(Label).Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
			];
	};

	Root = SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(380.f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.03f, 0.04f, 0.06f, 0.97f))
				.Padding(14.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Title))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
						.ColorAndOpacity(FLinearColor::White)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						NewTextBox
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
					[
						SNew(STextBlock)
						.Text_Lambda([WeakThis]()
						{
							const TSharedPtr<FGridfallValuePrompt> Prompt = WeakThis.Pin();
							return Prompt ? FText::FromString(Prompt->Error) : FText::GetEmpty();
						})
						.ColorAndOpacity(FLinearColor(1.f, 0.5f, 0.4f))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							MakeButton(LOCTEXT("OK", "OK"), true)
						]
						+ SHorizontalBox::Slot().FillWidth(1.f)
						[
							SNullWidget::NullWidget
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							MakeButton(LOCTEXT("Cancel", "Cancel"), false)
						]
					]
				]
			]
		];

	GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), 60);
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(NewTextBox);
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InController->SetInputMode(InputMode);
}

void FGridfallValuePrompt::Commit()
{
	if (!TextBox.IsValid())
	{
		return;
	}
	const FString Text = TextBox->GetText().ToString().TrimStartAndEnd().Replace(TEXT(","), TEXT("."));
	float Value = 0.f;
	if (Text.IsEmpty() || !LexTryParseString(Value, *Text))
	{
		Error = TEXT("Type a number, e.g. 250 or 0.75.");
		return;
	}
	if (OnCommit)
	{
		OnCommit(Value);
	}
	Close();
}

void FGridfallValuePrompt::Close()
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

#undef LOCTEXT_NAMESPACE

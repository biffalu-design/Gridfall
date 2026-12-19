#include "UI/GridfallMenus.h"

#include "Core/GridfallPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GridfallMenus"

namespace
{
	const TCHAR* SettingsSection = TEXT("Gridfall");
	const float FrameLimits[] = { 0.f, 30.f, 60.f, 120.f, 144.f, 165.f, 240.f }; // 0 = unlimited

	bool ReadBool(const TCHAR* Key, bool bDefault)
	{
		bool bValue = bDefault;
		if (GConfig)
		{
			GConfig->GetBool(SettingsSection, Key, bValue, GGameUserSettingsIni);
		}
		return bValue;
	}

	float ReadFloat(const TCHAR* Key, float Default)
	{
		float Value = Default;
		if (GConfig)
		{
			GConfig->GetFloat(SettingsSection, Key, Value, GGameUserSettingsIni);
		}
		return Value;
	}

	FLinearColor MenuBlue() { return FLinearColor(0.3f, 0.9f, 1.f); }
}

bool GridfallSettings::IsEdgeScrollOn()
{
	return ReadBool(TEXT("EdgeScroll"), true);
}

float GridfallSettings::GetCameraSpeed()
{
	return FMath::Clamp(ReadFloat(TEXT("CameraSpeed"), 1.f), 0.25f, 3.f);
}

float GridfallSettings::GetVolume()
{
	return FMath::Clamp(ReadFloat(TEXT("Volume"), 0.8f), 0.f, 1.f);
}

int32 GridfallSettings::GetBotDifficulty()
{
	int32 Level = 1;
	if (GConfig)
	{
		GConfig->GetInt(SettingsSection, TEXT("BotDifficulty"), Level, GGameUserSettingsIni);
	}
	return FMath::Clamp(Level, 0, 2);
}

void GridfallSettings::SetBotDifficulty(int32 Level)
{
	if (GConfig)
	{
		GConfig->SetInt(SettingsSection, TEXT("BotDifficulty"), FMath::Clamp(Level, 0, 2), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

TSharedRef<SWidget> FGridfallMenus::MakeButton(const FText& Label, TFunction<void(FGridfallMenus&)> Action, float Width)
{
	const TWeakPtr<FGridfallMenus> WeakThis = AsShared();
	return SNew(SBox)
		.WidthOverride(Width)
		[
			SNew(SButton)
			.ContentPadding(FMargin(16.f, 10.f))
			.HAlign(HAlign_Center)
			.OnClicked_Lambda([WeakThis, Action]()
			{
				if (const TSharedPtr<FGridfallMenus> Menus = WeakThis.Pin())
				{
					Action(*Menus);
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(Label).Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
			]
		];
}

void FGridfallMenus::ShowWidget(const TSharedRef<SWidget>& Widget, int32 ZOrder)
{
	if (!GEngine || !GEngine->GameViewport)
	{
		return;
	}
	GEngine->GameViewport->AddViewportWidgetContent(Widget, ZOrder);
	FocusWidget(Widget);
}

void FGridfallMenus::FocusWidget(const TSharedRef<SWidget>& Widget)
{
	if (AGridfallPlayerController* Controller = OwningController.Get())
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(Widget);
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Controller->SetInputMode(InputMode);
	}
}

void FGridfallMenus::HideWidget(TSharedPtr<SWidget>& Widget)
{
	if (!Widget.IsValid())
	{
		return;
	}
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	}
	Widget.Reset();
}

void FGridfallMenus::RestoreGameInput()
{
	if (IsAnyOpen())
	{
		return;
	}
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

void FGridfallMenus::OpenMainMenu(AGridfallPlayerController* InController)
{
	CloseMenu();
	if (!InController)
	{
		return;
	}
	OwningController = InController;
	bMainMenu = true;
	const TWeakPtr<FGridfallMenus> WeakThis = AsShared();

	// Bot difficulty: Easy / Normal / Hard (the same setting as in the deck builder).
	TSharedRef<SHorizontalBox> Difficulty = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
		[
			SNew(STextBlock).Text(LOCTEXT("Bots", "Bots:")).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
		];
	const FText Names[] = { LOCTEXT("Easy", "Easy"), LOCTEXT("Normal", "Normal"), LOCTEXT("Hard", "Hard") };
	for (int32 Level = 0; Level < 3; ++Level)
	{
		Difficulty->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, Level < 2 ? 6.f : 0.f, 0.f)
		[
			SNew(SButton)
			.ContentPadding(FMargin(8.f, 5.f))
			.HAlign(HAlign_Center)
			.ButtonColorAndOpacity_Lambda([Level]() -> FSlateColor
			{
				return FSlateColor(GridfallSettings::GetBotDifficulty() == Level ? FLinearColor(0.2f, 0.75f, 0.4f) : FLinearColor(0.35f, 0.35f, 0.4f));
			})
			.OnClicked_Lambda([Level]()
			{
				GridfallSettings::SetBotDifficulty(Level);
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(Names[Level]).Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
			]
		];
	}

	auto Call = [](TFunction<void(AGridfallPlayerController&)> Action)
	{
		return [Action](FGridfallMenus& Menus)
		{
			if (AGridfallPlayerController* Controller = Menus.OwningController.Get())
			{
				Action(*Controller);
			}
		};
	};

	TSharedRef<SWidget> Widget = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.015f, 0.02f, 0.03f, 0.98f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(380.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock).Text(LOCTEXT("Title", "GRIDFALL")).Font(FCoreStyle::GetDefaultFontStyle("Bold", 48)).ColorAndOpacity(MenuBlue())
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 28.f)
				[
					SNew(STextBlock).Text(LOCTEXT("Subtitle", "Cyborgs prototype")).Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
					.ColorAndOpacity(FLinearColor(0.6f, 0.65f, 0.7f))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
				[
					MakeButton(LOCTEXT("Play", "Play"), Call([](AGridfallPlayerController& Controller) { Controller.MenuPlay(false); }))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
				[
					MakeButton(LOCTEXT("DeckBuilder", "Deck builder"), Call([](AGridfallPlayerController& Controller) { Controller.MenuOpenDeckBuilder(); }))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
				[
					MakeButton(LOCTEXT("Sandbox", "Sandbox"), Call([](AGridfallPlayerController& Controller) { Controller.MenuPlay(true); }))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
				[
					MakeButton(LOCTEXT("Watch", "Watch bots"), Call([](AGridfallPlayerController& Controller) { Controller.MenuWatchBots(); }))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
				[
					MakeButton(LOCTEXT("Settings", "Settings"), [](FGridfallMenus& Menus)
					{
						if (AGridfallPlayerController* Controller = Menus.OwningController.Get())
						{
							Menus.OpenSettings(Controller, false);
						}
					})
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 22.f)
				[
					MakeButton(LOCTEXT("Quit", "Quit"), Call([](AGridfallPlayerController& Controller) { Controller.QuitGameNow(); }))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SBox).WidthOverride(320.f)
					[
						Difficulty
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 14.f, 0.f, 0.f)
				[
					SNew(SBox).WidthOverride(340.f)
					[
						SNew(STextBlock).AutoWrapText(true).Justification(ETextJustify::Center)
						.Text(LOCTEXT("Hint", "Play uses your last deck (Deck builder to change it). Sandbox: test units by hand. Watch bots: 2 bots vs 2 bots."))
						.ColorAndOpacity(FLinearColor(0.55f, 0.58f, 0.62f))
					]
				]
			]
		];
	MenuRoot = Widget;
	ShowWidget(Widget, 60);
}

void FGridfallMenus::OpenPauseMenu(AGridfallPlayerController* InController)
{
	CloseMenu();
	if (!InController)
	{
		return;
	}
	OwningController = InController;
	bMainMenu = false;

	auto Call = [](TFunction<void(AGridfallPlayerController&)> Action)
	{
		return [Action](FGridfallMenus& Menus)
		{
			if (AGridfallPlayerController* Controller = Menus.OwningController.Get())
			{
				Action(*Controller);
			}
		};
	};

	TSharedRef<SWidget> Widget = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.6f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.03f, 0.04f, 0.06f, 0.97f))
			.Padding(30.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 6.f)
				[
					SNew(STextBlock).Text(LOCTEXT("Paused", "Paused")).Font(FCoreStyle::GetDefaultFontStyle("Bold", 28)).ColorAndOpacity(MenuBlue())
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 20.f)
				[
					SNew(STextBlock)
					.Text_Lambda([WeakController = OwningController]()
					{
						const AGridfallPlayerController* Controller = WeakController.Get();
						return Controller && Controller->IsPaused()
							? LOCTEXT("PausedNote", "The match is paused.")
							: LOCTEXT("NotPausedNote", "Online match: the game keeps running.");
					})
					.ColorAndOpacity(FLinearColor(0.6f, 0.65f, 0.7f))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
				[
					MakeButton(LOCTEXT("Resume", "Resume"), Call([](AGridfallPlayerController& Controller) { Controller.ResumeGame(); }), 280.f)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
				[
					MakeButton(LOCTEXT("PauseSettings", "Settings"), [](FGridfallMenus& Menus)
					{
						if (AGridfallPlayerController* Controller = Menus.OwningController.Get())
						{
							Menus.OpenSettings(Controller, true);
						}
					}, 280.f)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
				[
					MakeButton(LOCTEXT("ToMenu", "Quit to main menu"), Call([](AGridfallPlayerController& Controller) { Controller.QuitToMainMenu(); }), 280.f)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					MakeButton(LOCTEXT("QuitGame", "Quit game"), Call([](AGridfallPlayerController& Controller) { Controller.QuitGameNow(); }), 280.f)
				]
			]
		];
	MenuRoot = Widget;
	ShowWidget(Widget, 60);
}

TSharedRef<SWidget> FGridfallMenus::MakeSettingRow(const FText& Label, TFunction<FText(const FGridfallMenus&)> GetValue, TFunction<void(FGridfallMenus&, int32)> Step)
{
	const TWeakPtr<FGridfallMenus> WeakThis = AsShared();
	auto Arrow = [WeakThis, Step](const FText& Glyph, int32 Direction) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(40.f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.OnClicked_Lambda([WeakThis, Step, Direction]()
				{
					if (const TSharedPtr<FGridfallMenus> Menus = WeakThis.Pin())
					{
						Step(*Menus, Direction);
						Menus->SettingsNote.Reset();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(Glyph).Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
				]
			];
	};
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(Label).Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			Arrow(LOCTEXT("Prev", "<"), -1)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(190.f).HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text_Lambda([WeakThis, GetValue]()
				{
					const TSharedPtr<FGridfallMenus> Menus = WeakThis.Pin();
					return Menus ? GetValue(*Menus) : FText::GetEmpty();
				})
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
				.ColorAndOpacity(MenuBlue())
			]
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			Arrow(LOCTEXT("Next", ">"), 1)
		];
}

void FGridfallMenus::LoadPendingSettings()
{
	Resolutions.Reset();
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
	UGameUserSettings* UserSettings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	const FIntPoint Current = UserSettings ? UserSettings->GetScreenResolution() : FIntPoint(1920, 1080);
	Resolutions.AddUnique(Current);
	Resolutions.Sort([](const FIntPoint& Left, const FIntPoint& Right) { return Left.X * Left.Y < Right.X * Right.Y; });
	ResolutionIndex = FMath::Max(0, Resolutions.IndexOfByKey(Current));

	WindowMode = 0;
	Quality = 3;
	bVSync = false;
	FrameLimitIndex = 0;
	if (UserSettings)
	{
		switch (UserSettings->GetFullscreenMode())
		{
		case EWindowMode::Fullscreen:         WindowMode = 0; break;
		case EWindowMode::WindowedFullscreen: WindowMode = 1; break;
		default:                              WindowMode = 2; break;
		}
		Quality = FMath::Clamp(UserSettings->GetOverallScalabilityLevel(), 0, 4);
		if (UserSettings->GetOverallScalabilityLevel() < 0)
		{
			Quality = 3; // "custom" mix: show Epic
		}
		bVSync = UserSettings->IsVSyncEnabled();
		const float Limit = UserSettings->GetFrameRateLimit();
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(FrameLimits)); ++Index)
		{
			if (FMath::IsNearlyEqual(FrameLimits[Index], Limit, 0.5f))
			{
				FrameLimitIndex = Index;
			}
		}
	}
	bEdgeScroll = GridfallSettings::IsEdgeScrollOn();
	CameraSpeed = GridfallSettings::GetCameraSpeed();
	Volume = GridfallSettings::GetVolume();
	SettingsNote.Reset();
}

void FGridfallMenus::ApplySettings()
{
	if (UGameUserSettings* UserSettings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		const EWindowMode::Type Modes[] = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };
		UserSettings->SetFullscreenMode(Modes[FMath::Clamp(WindowMode, 0, 2)]);
		if (Resolutions.IsValidIndex(ResolutionIndex))
		{
			UserSettings->SetScreenResolution(Resolutions[ResolutionIndex]);
		}
		UserSettings->SetOverallScalabilityLevel(Quality);
		UserSettings->SetVSyncEnabled(bVSync);
		UserSettings->SetFrameRateLimit(FrameLimits[FMath::Clamp(FrameLimitIndex, 0, static_cast<int32>(UE_ARRAY_COUNT(FrameLimits)) - 1)]);
		UserSettings->ApplySettings(false);
	}
	if (GConfig)
	{
		GConfig->SetBool(SettingsSection, TEXT("EdgeScroll"), bEdgeScroll, GGameUserSettingsIni);
		GConfig->SetFloat(SettingsSection, TEXT("CameraSpeed"), CameraSpeed, GGameUserSettingsIni);
		GConfig->SetFloat(SettingsSection, TEXT("Volume"), Volume, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	SettingsNote = GIsEditor
		? TEXT("Saved. Window mode and resolution only change in the packaged game, not in the editor.")
		: TEXT("Saved.");
}

void FGridfallMenus::OpenSettings(AGridfallPlayerController* InController, bool bFromPause)
{
	CloseSettings();
	if (!InController)
	{
		return;
	}
	OwningController = InController;
	bSettingsFromPause = bFromPause;
	// The settings screen replaces the pause menu; the main menu stays underneath.
	if (bFromPause)
	{
		HideWidget(MenuRoot);
	}
	LoadPendingSettings();
	const TWeakPtr<FGridfallMenus> WeakThis = AsShared();

	auto OnOff = [](bool bOn) { return bOn ? LOCTEXT("On", "On") : LOCTEXT("Off", "Off"); };
	auto Wrap = [](int32 Value, int32 Direction, int32 Count) { return Count > 0 ? (Value + Direction + Count) % Count : 0; };

	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	auto AddRow = [&Rows](const TSharedRef<SWidget>& Row)
	{
		Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Row];
	};
	AddRow(MakeSettingRow(LOCTEXT("WindowMode", "Window mode"),
		[](const FGridfallMenus& Menus)
		{
			const FText Labels[] = { LOCTEXT("Fullscreen", "Fullscreen"), LOCTEXT("Borderless", "Borderless window"), LOCTEXT("Windowed", "Window") };
			return Labels[FMath::Clamp(Menus.WindowMode, 0, 2)];
		},
		[Wrap](FGridfallMenus& Menus, int32 Direction) { Menus.WindowMode = Wrap(Menus.WindowMode, Direction, 3); }));
	AddRow(MakeSettingRow(LOCTEXT("Resolution", "Resolution"),
		[](const FGridfallMenus& Menus)
		{
			return Menus.Resolutions.IsValidIndex(Menus.ResolutionIndex)
				? FText::FromString(FString::Printf(TEXT("%d x %d"), Menus.Resolutions[Menus.ResolutionIndex].X, Menus.Resolutions[Menus.ResolutionIndex].Y))
				: LOCTEXT("Unknown", "-");
		},
		[Wrap](FGridfallMenus& Menus, int32 Direction) { Menus.ResolutionIndex = Wrap(Menus.ResolutionIndex, Direction, Menus.Resolutions.Num()); }));
	AddRow(MakeSettingRow(LOCTEXT("Quality", "Graphics quality"),
		[](const FGridfallMenus& Menus)
		{
			const FText Labels[] = { LOCTEXT("Low", "Low"), LOCTEXT("Medium", "Medium"), LOCTEXT("High", "High"), LOCTEXT("Epic", "Epic"), LOCTEXT("Cinematic", "Cinematic") };
			return Labels[FMath::Clamp(Menus.Quality, 0, 4)];
		},
		[Wrap](FGridfallMenus& Menus, int32 Direction) { Menus.Quality = Wrap(Menus.Quality, Direction, 5); }));
	AddRow(MakeSettingRow(LOCTEXT("VSync", "VSync"),
		[OnOff](const FGridfallMenus& Menus) { return OnOff(Menus.bVSync); },
		[](FGridfallMenus& Menus, int32) { Menus.bVSync = !Menus.bVSync; }));
	AddRow(MakeSettingRow(LOCTEXT("FrameLimit", "Frame rate limit"),
		[](const FGridfallMenus& Menus)
		{
			const float Limit = FrameLimits[FMath::Clamp(Menus.FrameLimitIndex, 0, static_cast<int32>(UE_ARRAY_COUNT(FrameLimits)) - 1)];
			return Limit <= 0.f ? LOCTEXT("Unlimited", "Unlimited") : FText::AsNumber(FMath::RoundToInt(Limit));
		},
		[Wrap](FGridfallMenus& Menus, int32 Direction) { Menus.FrameLimitIndex = Wrap(Menus.FrameLimitIndex, Direction, static_cast<int32>(UE_ARRAY_COUNT(FrameLimits))); }));
	AddRow(MakeSettingRow(LOCTEXT("EdgeScroll", "Edge scrolling"),
		[OnOff](const FGridfallMenus& Menus) { return OnOff(Menus.bEdgeScroll); },
		[](FGridfallMenus& Menus, int32) { Menus.bEdgeScroll = !Menus.bEdgeScroll; }));
	AddRow(MakeSettingRow(LOCTEXT("CameraSpeed", "Camera speed"),
		[](const FGridfallMenus& Menus) { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Menus.CameraSpeed * 100.f))); },
		[](FGridfallMenus& Menus, int32 Direction) { Menus.CameraSpeed = FMath::Clamp(Menus.CameraSpeed + Direction * 0.25f, 0.5f, 2.5f); }));
	AddRow(MakeSettingRow(LOCTEXT("Volume", "Volume"),
		[](const FGridfallMenus& Menus) { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Menus.Volume * 100.f))); },
		[](FGridfallMenus& Menus, int32 Direction) { Menus.Volume = FMath::Clamp(Menus.Volume + Direction * 0.1f, 0.f, 1.f); }));

	TSharedRef<SWidget> Widget = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.6f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.03f, 0.04f, 0.06f, 0.98f))
			.Padding(30.f)
			[
				SNew(SBox)
				.WidthOverride(560.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)
					[
						SNew(STextBlock).Text(LOCTEXT("SettingsTitle", "Settings")).Font(FCoreStyle::GetDefaultFontStyle("Bold", 26)).ColorAndOpacity(MenuBlue())
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						Rows
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 12.f)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Text_Lambda([WeakThis]()
						{
							const TSharedPtr<FGridfallMenus> Menus = WeakThis.Pin();
							return Menus ? FText::FromString(Menus->SettingsNote) : FText::GetEmpty();
						})
						.ColorAndOpacity(FLinearColor(1.f, 0.85f, 0.4f))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)
						[
							MakeButton(LOCTEXT("Apply", "Apply"), [](FGridfallMenus& Menus) { Menus.ApplySettings(); }, 250.f)
						]
						+ SHorizontalBox::Slot().FillWidth(1.f)
						[
							MakeButton(LOCTEXT("Back", "Back"), [](FGridfallMenus& Menus) { Menus.CloseSettings(); }, 250.f)
						]
					]
				]
			]
		];
	SettingsRoot = Widget;
	ShowWidget(Widget, 70);
}

void FGridfallMenus::CloseMenu()
{
	HideWidget(MenuRoot);
	RestoreGameInput();
}

void FGridfallMenus::CloseSettings()
{
	if (!SettingsRoot.IsValid())
	{
		return;
	}
	HideWidget(SettingsRoot);
	AGridfallPlayerController* Controller = OwningController.Get();
	if (bSettingsFromPause && Controller)
	{
		bSettingsFromPause = false;
		OpenPauseMenu(Controller);
		return;
	}
	if (MenuRoot.IsValid())
	{
		FocusWidget(MenuRoot.ToSharedRef()); // back to the main menu underneath
		return;
	}
	RestoreGameInput();
}

void FGridfallMenus::CloseAll()
{
	HideWidget(SettingsRoot);
	HideWidget(MenuRoot);
	bSettingsFromPause = false;
	RestoreGameInput();
}

#undef LOCTEXT_NAMESPACE

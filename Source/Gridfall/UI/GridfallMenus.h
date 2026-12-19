#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AGridfallPlayerController;
class SWidget;

/**
 * Player preferences kept in Saved/Config/.../GameUserSettings.ini, section [Gridfall].
 * Graphics options (window mode, resolution, quality...) live in Unreal's own GameUserSettings.
 */
namespace GridfallSettings
{
	/** Move the camera when the mouse touches the edge of the screen. */
	GRIDFALL_API bool IsEdgeScrollOn();
	/** Camera pan speed multiplier (0.5 to 2). */
	GRIDFALL_API float GetCameraSpeed();
	/** Master volume for game sounds (0 to 1). */
	GRIDFALL_API float GetVolume();
	/** Bot difficulty: 0 = Easy, 1 = Normal, 2 = Hard. Shared by the main menu and the deck builder. */
	GRIDFALL_API int32 GetBotDifficulty();
	GRIDFALL_API void SetBotDifficulty(int32 Level);
}

/**
 * The main menu (shown before each match), the pause menu (Esc or F10 in a
 * match) and the settings screen. Local only; the buttons call back into the
 * player controller.
 */
class GRIDFALL_API FGridfallMenus : public TSharedFromThis<FGridfallMenus>
{
public:
	void OpenMainMenu(AGridfallPlayerController* InController);
	void OpenPauseMenu(AGridfallPlayerController* InController);
	/** bFromPause: Back returns to the pause menu (otherwise to whatever is showing underneath). */
	void OpenSettings(AGridfallPlayerController* InController, bool bFromPause);

	/** Closes the main or pause menu (not the settings screen). */
	void CloseMenu();
	void CloseSettings();
	void CloseAll();

	bool IsMainMenuOpen() const { return MenuRoot.IsValid() && bMainMenu; }
	bool IsPauseMenuOpen() const { return MenuRoot.IsValid() && !bMainMenu; }
	bool IsSettingsOpen() const { return SettingsRoot.IsValid(); }
	bool IsAnyOpen() const { return MenuRoot.IsValid() || SettingsRoot.IsValid(); }

private:
	TSharedRef<SWidget> MakeButton(const FText& Label, TFunction<void(FGridfallMenus&)> Action, float Width = 320.f);
	TSharedRef<SWidget> MakeSettingRow(const FText& Label, TFunction<FText(const FGridfallMenus&)> GetValue, TFunction<void(FGridfallMenus&, int32)> Step);
	void ShowWidget(const TSharedRef<SWidget>& Widget, int32 ZOrder);
	void FocusWidget(const TSharedRef<SWidget>& Widget);
	void HideWidget(TSharedPtr<SWidget>& Widget);
	void RestoreGameInput();

	void LoadPendingSettings();
	void ApplySettings();

	TWeakObjectPtr<AGridfallPlayerController> OwningController;
	TSharedPtr<SWidget> MenuRoot;
	TSharedPtr<SWidget> SettingsRoot;
	bool bMainMenu = false;
	bool bSettingsFromPause = false;

	// Settings being edited (applied with Apply).
	int32 WindowMode = 0;       // 0 fullscreen, 1 borderless window, 2 window
	TArray<FIntPoint> Resolutions;
	int32 ResolutionIndex = 0;
	int32 Quality = 3;          // 0 Low ... 4 Cinematic
	bool bVSync = false;
	int32 FrameLimitIndex = 0;  // into the frame limit list
	bool bEdgeScroll = true;
	float CameraSpeed = 1.f;
	float Volume = 0.8f;
	FString SettingsNote;
};

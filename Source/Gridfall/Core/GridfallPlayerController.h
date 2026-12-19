#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Engine/NetSerialization.h"
#include "GridfallPlayerController.generated.h"

class AGridfallBuilding;
class AGridfallUnit;
class AGridfallPlayerState;
class FGridfallDeckBuilder;
class FGridfallIdeasPanel;
class FGridfallMenus;
class FGridfallValuePrompt;

/**
 * One per human player. Turns clicks into requests (play a card, upgrade or
 * sell a building) and sends them to the server, which checks the rules.
 *
 * Controls: click a card to pick it (building cards then need a click in your
 * build area; other cards play at once). Click your own building to select
 * it, then U to upgrade or X to sell. Right click cancels.
 */
UCLASS()
class GRIDFALL_API AGridfallPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGridfallPlayerController();

	virtual void PlayerTick(float DeltaTime) override;

	int32 GetSelectedHandIndex() const { return SelectedHandIndex; }

	/** Hand index of a Level Up card whose upgrade choices are showing, or INDEX_NONE. */
	int32 GetLevelUpHandIndex() const { return LevelUpHandIndex; }

	/** Upgrade ids to offer for the showing Level Up card. */
	TArray<int32> GetLevelUpChoices() const;
	AGridfallBuilding* GetSelectedBuilding() const { return SelectedBuilding.Get(); }
	/** The unit you clicked on (any team), shown with a portrait and its stats. */
	AGridfallUnit* GetSelectedUnit() const { return SelectedUnit.Get(); }
	AGridfallPlayerState* GetGridfallPlayerState() const;

	/** The ground point under the mouse (for the HUD's spell aiming ring). */
	bool GetAimLocation(FVector& OutLocation) const { return GetMouseGroundLocation(OutLocation); }

	/** Latest feedback message for the HUD, or empty if it has expired. */
	FString GetStatusMessage() const;

	UFUNCTION(Client, Reliable)
	void ClientShowMessage(const FString& Message);

	/** Plays an interface sound (Data/Sounds.csv event) for this player only. */
	UFUNCTION(Client, Unreliable)
	void ClientPlayUISound(FName Event);

	/** Pregame: sends the deck built in the deck builder (optionally going straight into the sandbox). */
	void SubmitDeck(const TArray<int32>& UnitCards, const TArray<int32>& SupportCards, bool bThenSandbox);

	/** Pregame: bot difficulty picked in the deck builder (0 = Easy, 1 = Normal, 2 = Hard). */
	void SetBotDifficulty(int32 Level);

	/** Pregame: skip playing and watch two bots fight two bots. */
	void WatchBots();

	// Main menu and pause menu buttons.
	/** Starts the match with the last deck you built (straight into the sandbox if bSandbox). */
	void MenuPlay(bool bSandbox);
	void MenuOpenDeckBuilder();
	void MenuWatchBots();
	/** From the deck builder: back to the main menu. */
	void ReturnToMainMenu();
	void ResumeGame();
	void QuitToMainMenu();
	void QuitGameNow();
	void TogglePauseMenu();

	/** Sandbox panel picks: [0] = your side, [1] = the enemy side. */
	int32 GetSandboxUnit(int32 Side) const { return SandboxUnits[Side == 0 ? 0 : 1]; }
	int32 GetSandboxCount(int32 Side) const { return SandboxCounts[Side == 0 ? 0 : 1]; }
	/** Which side's unit the stat editor is changing: 0 = yours, 1 = the enemy's. */
	int32 GetSandboxEditSide() const { return SandboxEditSide; }
	/** Upgrades ticked in the sandbox for a side's unit (ids into GetUnitUpgradeSpecs). */
	const TArray<int32>& GetSandboxUpgrades(int32 Side) const { return SandboxUpgrades[Side == 0 ? 0 : 1]; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(Server, Reliable)
	void ServerSubmitDeck(const TArray<int32>& UnitCards, const TArray<int32>& SupportCards);

	/** The server didn't accept the deck; the deck builder opens again. */
	UFUNCTION(Client, Reliable)
	void ClientDeckRejected(const FString& Reason);

	UFUNCTION(Server, Reliable)
	void ServerPlayCard(int32 HandIndex, int32 CardId, FVector_NetQuantize Location);

	UFUNCTION(Server, Reliable)
	void ServerChooseUpgrade(int32 HandIndex, int32 CardId, int32 UpgradeId);

	UFUNCTION(Server, Reliable)
	void ServerUpgradeBuilding(AGridfallBuilding* Building);

	UFUNCTION(Server, Reliable)
	void ServerSellBuilding(AGridfallBuilding* Building);

	/** Lane: 0 = left, 2 = right. */
	UFUNCTION(Server, Reliable)
	void ServerSendExpedition(int32 Lane);

	UFUNCTION(Server, Reliable)
	void ServerUpgradeCore();

	UFUNCTION(Server, Reliable)
	void ServerUnlockTier();

	UFUNCTION(Server, Reliable)
	void ServerSetSandbox(bool bOn);

	UFUNCTION(Server, Reliable)
	void ServerSandboxSpawn(int32 UnitType, int32 Count, bool bEnemy, const TArray<int32>& Upgrades);

	UFUNCTION(Server, Reliable)
	void ServerSandboxClear();

	UFUNCTION(Server, Reliable)
	void ServerSetBotDifficulty(int32 Level);

	UFUNCTION(Server, Reliable)
	void ServerWatchBots();

	/** UnitType INDEX_NONE = every unit against every unit. */
	UFUNCTION(Server, Reliable)
	void ServerStartBalanceTest(int32 UnitType);

	UFUNCTION(Server, Reliable)
	void ServerStopBalanceTest();

	UFUNCTION(Server, Reliable)
	void ServerSandboxAdjustStat(int32 UnitType, int32 Stat, int32 Direction);

	UFUNCTION(Server, Reliable)
	void ServerSandboxSetStat(int32 UnitType, int32 Stat, float Value);

	UFUNCTION(Server, Reliable)
	void ServerSandboxSaveStats(int32 UnitType);

private:
	void HandleLeftClick();

	/** Clicks on the Sandbox button and panel. Returns true if the click was used. */
	bool HandleSandboxClick();
	bool GetMouseGroundLocation(FVector& OutLocation) const;
	int32 GetCardUnderMouse() const;
	/** Same as clicking the card in that hand slot. */
	void PickHandCard(int32 HandIndex);
	int32 GetChoiceUnderMouse(int32 ChoiceCount) const;

	/** Which action button (see AGridfallHUD::GetActionButtonRect) is under the mouse, or INDEX_NONE. */
	int32 GetActionButtonUnderMouse() const;
	AGridfallBuilding* GetOwnBuildingAt(const FVector& GroundLocation) const;

	int32 SelectedHandIndex = INDEX_NONE;
	int32 LevelUpHandIndex = INDEX_NONE;
	int32 SandboxUnits[2] = { 0, 0 };
	int32 SandboxCounts[2] = { 1, 1 };
	int32 SandboxEditSide = 0;
	TArray<int32> SandboxUpgrades[2];
	/** Main menu, pause menu and settings (local only). */
	TSharedPtr<FGridfallMenus> Menus;
	/** Left the main menu for this match (picked Play, Deck builder, Sandbox or Watch bots). */
	bool bMenuDone = false;
	/** Pregame deck builder window (local only). */
	TSharedPtr<FGridfallDeckBuilder> DeckBuilder;
	/** Sent a deck and waiting for the server to start the match. */
	bool bDeckSubmitted = false;
	/** Why the server turned the last deck down (shown when the builder reopens). */
	FString DeckRejectReason;
	/** The sandbox's Unit ideas window (local only). */
	TSharedPtr<FGridfallIdeasPanel> IdeasPanel;
	/** Small box for typing an exact stat value (local only). */
	TSharedPtr<FGridfallValuePrompt> ValuePrompt;
	TWeakObjectPtr<AGridfallBuilding> SelectedBuilding;
	TWeakObjectPtr<AGridfallUnit> SelectedUnit;
	/** The visible unit under a ground point, or null. */
	AGridfallUnit* GetUnitAt(const FVector& GroundLocation) const;

	FString StatusMessage;
	float StatusMessageExpireTime = 0.f;
};

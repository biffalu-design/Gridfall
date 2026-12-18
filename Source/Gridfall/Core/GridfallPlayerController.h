#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Engine/NetSerialization.h"
#include "GridfallPlayerController.generated.h"

class AGridfallBuilding;
class AGridfallPlayerState;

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
	AGridfallPlayerState* GetGridfallPlayerState() const;

	/** Latest feedback message for the HUD, or empty if it has expired. */
	FString GetStatusMessage() const;

	UFUNCTION(Client, Reliable)
	void ClientShowMessage(const FString& Message);

protected:
	virtual void BeginPlay() override;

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

private:
	void HandleLeftClick();
	bool GetMouseGroundLocation(FVector& OutLocation) const;
	int32 GetCardUnderMouse() const;
	int32 GetChoiceUnderMouse(int32 ChoiceCount) const;

	/** Which action button (see AGridfallHUD::GetActionButtonRect) is under the mouse, or INDEX_NONE. */
	int32 GetActionButtonUnderMouse() const;
	AGridfallBuilding* GetOwnBuildingAt(const FVector& GroundLocation) const;

	int32 SelectedHandIndex = INDEX_NONE;
	int32 LevelUpHandIndex = INDEX_NONE;
	TWeakObjectPtr<AGridfallBuilding> SelectedBuilding;

	FString StatusMessage;
	float StatusMessageExpireTime = 0.f;
};

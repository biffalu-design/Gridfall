#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Engine/NetSerialization.h"
#include "GridfallPlayerController.generated.h"

/**
 * One per player. Picks which building to place and asks the server to
 * place it. The server decides whether the placement is allowed.
 */
UCLASS()
class GRIDFALL_API AGridfallPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGridfallPlayerController();

	virtual void PlayerTick(float DeltaTime) override;

	int32 GetSelectedBuilding() const { return SelectedBuilding; }

	/** Latest feedback message for the HUD, or empty if it has expired. */
	FString GetStatusMessage() const;

	UFUNCTION(Client, Reliable)
	void ClientShowMessage(const FString& Message);

protected:
	virtual void BeginPlay() override;

	UFUNCTION(Server, Reliable)
	void ServerPlaceBuilding(int32 BuildingType, FVector_NetQuantize Location);

private:
	bool GetMouseGroundLocation(FVector& OutLocation) const;

	int32 SelectedBuilding = 0;
	FString StatusMessage;
	float StatusMessageExpireTime = 0.f;
};

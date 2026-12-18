#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GridfallCameraPawn.generated.h"

class UCameraComponent;

/**
 * The player's overhead camera. Players never control units, so this pawn
 * only pans and zooms over the map.
 */
UCLASS()
class GRIDFALL_API AGridfallCameraPawn : public APawn
{
	GENERATED_BODY()

public:
	AGridfallCameraPawn();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	/** Pan speed in units per second at the default zoom. */
	UPROPERTY(EditAnywhere, Category = "Camera")
	float PanSpeed = 5000.f;

	/** Camera tilt below the horizon, in degrees. */
	UPROPERTY(EditAnywhere, Category = "Camera")
	float Pitch = 60.f;

	UPROPERTY(EditAnywhere, Category = "Camera")
	float ZoomStep = 1200.f;

	UPROPERTY(EditAnywhere, Category = "Camera")
	float MinZoom = 2500.f;

	UPROPERTY(EditAnywhere, Category = "Camera")
	float MaxZoom = 20000.f;

	UPROPERTY(EditAnywhere, Category = "Camera")
	float DefaultZoom = 15000.f;

	/** How far from the map centre the camera focus may travel (X, Y). */
	UPROPERTY(EditAnywhere, Category = "Camera")
	FVector2D PanLimit = FVector2D(10500.f, 16000.f);

private:
	void UpdateCameraOffset();

	/** Moves the focus onto our own Core once our team is known. Returns true when done. */
	bool FocusOnOwnBase();

	bool bFocusedOnBase = false;

	float CurrentZoom = 0.f;
	float TargetZoom = 0.f;
};

#include "Core/GridfallPlayerController.h"

#include "Core/GridfallContent.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallPlayerState.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"

namespace
{
	/** Height of the build pads that buildings stand on. */
	constexpr float BuildPlaneZ = 30.f;
	constexpr float MessageSeconds = 3.f;
}

AGridfallPlayerController::AGridfallPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
}

void AGridfallPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(InputMode);
	}
}

void AGridfallPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	if (!IsLocalController())
	{
		return;
	}

	const FKey NumberKeys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five };
	const int32 NumBuildings = GridfallContent::GetBuildingSpecs().Num();
	for (int32 Index = 0; Index < NumBuildings && Index < static_cast<int32>(UE_ARRAY_COUNT(NumberKeys)); ++Index)
	{
		if (WasInputKeyJustPressed(NumberKeys[Index]))
		{
			SelectedBuilding = Index;
		}
	}

	if (WasInputKeyJustPressed(EKeys::LeftMouseButton))
	{
		FVector GroundLocation;
		if (GetMouseGroundLocation(GroundLocation))
		{
			ServerPlaceBuilding(SelectedBuilding, GroundLocation);
		}
	}
}

bool AGridfallPlayerController::GetMouseGroundLocation(FVector& OutLocation) const
{
	FVector RayOrigin;
	FVector RayDirection;
	if (!DeprojectMousePositionToWorld(RayOrigin, RayDirection) || RayDirection.Z > -KINDA_SMALL_NUMBER)
	{
		return false;
	}

	// Intersect the mouse ray with the flat build plane.
	const float Distance = (BuildPlaneZ - RayOrigin.Z) / RayDirection.Z;
	OutLocation = RayOrigin + RayDirection * Distance;
	return true;
}

void AGridfallPlayerController::ServerPlaceBuilding_Implementation(int32 BuildingType, FVector_NetQuantize Location)
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	const AGridfallPlayerState* MyState = GetPlayerState<AGridfallPlayerState>();
	if (!GameMode || !MyState)
	{
		return;
	}

	FString Reason;
	if (GameMode->TryPlaceBuilding(this, MyState->Team, BuildingType, Location, Reason))
	{
		const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
		ClientShowMessage(FString::Printf(TEXT("Placed %s."), Spec ? *Spec->Name : TEXT("building")));
	}
	else
	{
		ClientShowMessage(Reason);
	}
}

void AGridfallPlayerController::ClientShowMessage_Implementation(const FString& Message)
{
	StatusMessage = Message;
	StatusMessageExpireTime = GetWorld()->GetTimeSeconds() + MessageSeconds;
}

FString AGridfallPlayerController::GetStatusMessage() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < StatusMessageExpireTime ? StatusMessage : FString();
}

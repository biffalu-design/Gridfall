#include "Core/GridfallPlayerController.h"

#include "Combat/GridfallBuilding.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallHUD.h"
#include "Core/GridfallPlayerState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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

AGridfallPlayerState* AGridfallPlayerController::GetGridfallPlayerState() const
{
	return GetPlayerState<AGridfallPlayerState>();
}

void AGridfallPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	if (!IsLocalController())
	{
		return;
	}

	// Drop a selection that no longer points at a valid card.
	const AGridfallPlayerState* Me = GetGridfallPlayerState();
	if (!Me || !Me->GetHand().IsValidIndex(SelectedHandIndex))
	{
		SelectedHandIndex = INDEX_NONE;
	}
	if (SelectedBuilding.IsValid() && !SelectedBuilding->IsAlive())
	{
		SelectedBuilding = nullptr;
	}

	if (WasInputKeyJustPressed(EKeys::LeftMouseButton))
	{
		HandleLeftClick();
	}

	if (WasInputKeyJustPressed(EKeys::RightMouseButton))
	{
		SelectedHandIndex = INDEX_NONE;
		SelectedBuilding = nullptr;
	}

	if (SelectedBuilding.IsValid())
	{
		if (WasInputKeyJustPressed(EKeys::U))
		{
			ServerUpgradeBuilding(SelectedBuilding.Get());
		}
		else if (WasInputKeyJustPressed(EKeys::X))
		{
			ServerSellBuilding(SelectedBuilding.Get());
			SelectedBuilding = nullptr;
		}
	}
}

void AGridfallPlayerController::HandleLeftClick()
{
	const AGridfallPlayerState* Me = GetGridfallPlayerState();
	if (!Me)
	{
		return;
	}
	const TArray<int32>& Hand = Me->GetHand();

	// 1. Clicked a card in the hand?
	const int32 ClickedCard = GetCardUnderMouse();
	if (Hand.IsValidIndex(ClickedCard))
	{
		SelectedBuilding = nullptr;
		const FGridfallCardSpec* Card = GridfallContent::FindCard(Hand[ClickedCard]);
		if (Card && Card->Type == EGridfallCardType::Building)
		{
			// Building cards need a spot: pick the card, place on the next click.
			SelectedHandIndex = (SelectedHandIndex == ClickedCard) ? INDEX_NONE : ClickedCard;
		}
		else
		{
			ServerPlayCard(ClickedCard, Hand[ClickedCard], FVector::ZeroVector);
			SelectedHandIndex = INDEX_NONE;
		}
		return;
	}

	FVector GroundLocation;
	if (!GetMouseGroundLocation(GroundLocation))
	{
		return;
	}

	// 2. Placing a picked building card?
	if (Hand.IsValidIndex(SelectedHandIndex))
	{
		ServerPlayCard(SelectedHandIndex, Hand[SelectedHandIndex], GroundLocation);
		SelectedHandIndex = INDEX_NONE;
		return;
	}

	// 3. Otherwise select (or deselect) one of our buildings.
	SelectedBuilding = GetOwnBuildingAt(GroundLocation);
}

int32 AGridfallPlayerController::GetCardUnderMouse() const
{
	const AGridfallPlayerState* Me = GetGridfallPlayerState();
	float MouseX = 0.f;
	float MouseY = 0.f;
	if (!Me || !GetMousePosition(MouseX, MouseY))
	{
		return INDEX_NONE;
	}

	int32 SizeX = 0;
	int32 SizeY = 0;
	GetViewportSize(SizeX, SizeY);

	const int32 Count = Me->GetHand().Num();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FBox2D Rect = AGridfallHUD::GetCardRect(Index, Count, FVector2D(SizeX, SizeY));
		if (Rect.IsInside(FVector2D(MouseX, MouseY)))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

AGridfallBuilding* AGridfallPlayerController::GetOwnBuildingAt(const FVector& GroundLocation) const
{
	const AGridfallPlayerState* Me = GetGridfallPlayerState();
	for (TActorIterator<AGridfallBuilding> It(GetWorld()); It; ++It)
	{
		if (It->GetOwnerState() == Me && It->IsAlive() &&
			FVector::Dist2D(It->GetActorLocation(), GroundLocation) <= It->GetCollisionRadius())
		{
			return *It;
		}
	}
	return nullptr;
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

void AGridfallPlayerController::ServerPlayCard_Implementation(int32 HandIndex, int32 CardId, FVector_NetQuantize Location)
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	AGridfallPlayerState* Me = GetGridfallPlayerState();
	if (!GameMode || !Me)
	{
		return;
	}

	FString Reason;
	if (GameMode->TryPlayCard(Me, HandIndex, CardId, Location, Reason))
	{
		const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
		ClientShowMessage(FString::Printf(TEXT("Played %s."), Card ? *Card->Name : TEXT("card")));
	}
	else
	{
		ClientShowMessage(Reason);
	}
}

void AGridfallPlayerController::ServerUpgradeBuilding_Implementation(AGridfallBuilding* Building)
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	FString Reason;
	if (GameMode && GameMode->TryUpgradeBuilding(GetGridfallPlayerState(), Building, Reason))
	{
		ClientShowMessage(FString::Printf(TEXT("Upgraded to level %d."), Building->GetLevel()));
	}
	else
	{
		ClientShowMessage(Reason);
	}
}

void AGridfallPlayerController::ServerSellBuilding_Implementation(AGridfallBuilding* Building)
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	const int32 Refund = Building ? Building->GetSellValue() : 0;
	FString Reason;
	if (GameMode && GameMode->TrySellBuilding(GetGridfallPlayerState(), Building, Reason))
	{
		ClientShowMessage(FString::Printf(TEXT("Sold for %d energy."), Refund));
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

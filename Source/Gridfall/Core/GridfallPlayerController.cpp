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
	if (LevelUpHandIndex != INDEX_NONE)
	{
		const FGridfallCardSpec* Card = (Me && Me->GetHand().IsValidIndex(LevelUpHandIndex)) ? GridfallContent::FindCard(Me->GetHand()[LevelUpHandIndex]) : nullptr;
		if (!Card || Card->Type != EGridfallCardType::LevelUp)
		{
			LevelUpHandIndex = INDEX_NONE;
		}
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
		LevelUpHandIndex = INDEX_NONE;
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

	// 0. Picking an upgrade from a Level Up card?
	if (Hand.IsValidIndex(LevelUpHandIndex))
	{
		const TArray<int32> Choices = GetLevelUpChoices();
		const int32 Choice = GetChoiceUnderMouse(Choices.Num());
		if (Choices.IsValidIndex(Choice))
		{
			ServerChooseUpgrade(LevelUpHandIndex, Hand[LevelUpHandIndex], Choices[Choice]);
			LevelUpHandIndex = INDEX_NONE;
			return;
		}
	}

	// 0b. Clicked one of the action buttons (expeditions, Core upgrade)?
	switch (GetActionButtonUnderMouse())
	{
	case AGridfallHUD::ButtonExpeditionLeft:
		ServerSendExpedition(0);
		return;
	case AGridfallHUD::ButtonExpeditionRight:
		ServerSendExpedition(2);
		return;
	case AGridfallHUD::ButtonUpgradeCore:
		ServerUpgradeCore();
		return;
	case AGridfallHUD::ButtonUnlockTier:
		ServerUnlockTier();
		return;
	default:
		break;
	}

	// 1. Clicked a card in the hand?
	const int32 ClickedCard = GetCardUnderMouse();
	if (Hand.IsValidIndex(ClickedCard))
	{
		SelectedBuilding = nullptr;
		const FGridfallCardSpec* Card = GridfallContent::FindCard(Hand[ClickedCard]);
		if (Card && Card->Type == EGridfallCardType::LevelUp)
		{
			// Show this card's upgrade choices above the hand.
			LevelUpHandIndex = (LevelUpHandIndex == ClickedCard) ? INDEX_NONE : ClickedCard;
			SelectedHandIndex = INDEX_NONE;
			return;
		}
		LevelUpHandIndex = INDEX_NONE;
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

TArray<int32> AGridfallPlayerController::GetLevelUpChoices() const
{
	const AGridfallPlayerState* Me = GetGridfallPlayerState();
	if (!Me || !Me->GetHand().IsValidIndex(LevelUpHandIndex))
	{
		return {};
	}
	const FGridfallCardSpec* Card = GridfallContent::FindCard(Me->GetHand()[LevelUpHandIndex]);
	if (!Card || Card->Type != EGridfallCardType::LevelUp)
	{
		return {};
	}
	return GridfallContent::GetUpgradeChoices(Card->EffectUnitType, Me->GetUnitLevel(Card->EffectUnitType), Me->GetOwnedUpgrades());
}

int32 AGridfallPlayerController::GetChoiceUnderMouse(int32 ChoiceCount) const
{
	float MouseX = 0.f;
	float MouseY = 0.f;
	if (!GetMousePosition(MouseX, MouseY))
	{
		return INDEX_NONE;
	}
	int32 SizeX = 0;
	int32 SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	for (int32 Index = 0; Index < ChoiceCount; ++Index)
	{
		if (AGridfallHUD::GetChoiceRect(Index, ChoiceCount, FVector2D(SizeX, SizeY)).IsInside(FVector2D(MouseX, MouseY)))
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

void AGridfallPlayerController::ServerChooseUpgrade_Implementation(int32 HandIndex, int32 CardId, int32 UpgradeId)
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	AGridfallPlayerState* Me = GetGridfallPlayerState();
	if (!GameMode || !Me)
	{
		return;
	}
	FString Reason;
	if (GameMode->TryChooseUpgrade(Me, HandIndex, CardId, UpgradeId, Reason))
	{
		const TArray<FGridfallUnitUpgradeSpec>& Upgrades = GridfallContent::GetUnitUpgradeSpecs();
		ClientShowMessage(FString::Printf(TEXT("Upgraded: %s."), Upgrades.IsValidIndex(UpgradeId) ? *Upgrades[UpgradeId].Name : TEXT("upgrade")));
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

int32 AGridfallPlayerController::GetActionButtonUnderMouse() const
{
	float MouseX = 0.f;
	float MouseY = 0.f;
	int32 ViewportX = 0;
	int32 ViewportY = 0;
	if (!GetMousePosition(MouseX, MouseY))
	{
		return INDEX_NONE;
	}
	GetViewportSize(ViewportX, ViewportY);
	const FVector2D Viewport(ViewportX, ViewportY);
	for (int32 Button = 0; Button < AGridfallHUD::ActionButtonCount; ++Button)
	{
		if (AGridfallHUD::GetActionButtonRect(Button, Viewport).IsInside(FVector2D(MouseX, MouseY)))
		{
			return Button;
		}
	}
	return INDEX_NONE;
}

void AGridfallPlayerController::ServerSendExpedition_Implementation(int32 Lane)
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	FString Reason;
	if (GameMode && GameMode->TrySendExpedition(GetGridfallPlayerState(), Lane, Reason))
	{
		ClientShowMessage(FString::Printf(TEXT("Expedition sent into the %s lane."), Lane == 0 ? TEXT("left") : TEXT("right")));
	}
	else
	{
		ClientShowMessage(Reason);
	}
}

void AGridfallPlayerController::ServerUpgradeCore_Implementation()
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	FString Reason;
	if (GameMode && GameMode->TryUpgradeCore(GetGridfallPlayerState(), Reason))
	{
		ClientShowMessage(TEXT("Core upgraded."));
	}
	else
	{
		ClientShowMessage(Reason);
	}
}

void AGridfallPlayerController::ServerUnlockTier_Implementation()
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	FString Reason;
	if (GameMode && GameMode->TryUnlockTier(GetGridfallPlayerState(), Reason))
	{
		ClientShowMessage(FString::Printf(TEXT("Tier %d unlocked: those cards can now be drawn from your deck."), GetGridfallPlayerState()->GetUnlockedTier()));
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

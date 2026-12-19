#include "Core/GridfallPlayerController.h"

#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallUnit.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallHUD.h"
#include "Core/GridfallPlayerState.h"
#include "Core/GridfallSound.h"
#include "Map/GridfallArena.h"
#include "UI/GridfallDeckBuilder.h"
#include "UI/GridfallIdeasPanel.h"
#include "UI/GridfallMenus.h"
#include "UI/GridfallValuePrompt.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"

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

void AGridfallPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Menus.IsValid())
	{
		Menus->CloseAll();
		Menus.Reset();
	}
	if (DeckBuilder.IsValid())
	{
		DeckBuilder->Close();
		DeckBuilder.Reset();
	}
	if (IdeasPanel.IsValid())
	{
		IdeasPanel->Close();
		IdeasPanel.Reset();
	}
	if (ValuePrompt.IsValid())
	{
		ValuePrompt->Close();
		ValuePrompt.Reset();
	}
	Super::EndPlay(EndPlayReason);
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

	// Pregame: the deck builder covers the screen until this player has locked in a deck.
	const AGridfallGameState* PhaseState = GetWorld()->GetGameState<AGridfallGameState>();
	const AGridfallPlayerState* DeckOwner = GetGridfallPlayerState();
	const bool bNeedsDeck = PhaseState && PhaseState->IsPregame() && DeckOwner && !DeckOwner->IsDeckReady() && !bDeckSubmitted;
	// Before each match: the main menu first, then (if picked) the deck builder.
	if (!Menus.IsValid())
	{
		Menus = MakeShared<FGridfallMenus>();
	}
	if (bNeedsDeck && !bMenuDone)
	{
		if (!Menus->IsMainMenuOpen() && !Menus->IsSettingsOpen())
		{
			Menus->OpenMainMenu(this);
		}
	}
	else if (Menus->IsMainMenuOpen())
	{
		Menus->CloseAll();
	}
	const bool bWantsBuilder = bNeedsDeck && bMenuDone;
	if (bWantsBuilder && !(DeckBuilder.IsValid() && DeckBuilder->IsOpen()))
	{
		if (!DeckBuilder.IsValid())
		{
			DeckBuilder = MakeShared<FGridfallDeckBuilder>();
		}
		DeckBuilder->Open(this, DeckRejectReason);
		DeckRejectReason.Reset();
	}
	else if (!bWantsBuilder && DeckBuilder.IsValid() && DeckBuilder->IsOpen())
	{
		DeckBuilder->Close();
	}
	if (PhaseState && PhaseState->IsPregame())
	{
		// No clicks or hotkeys on the match until it starts.
		return;
	}
	if (PhaseState && PhaseState->IsMatchOver() && WasInputKeyJustPressed(EKeys::Escape))
	{
		// The end screen: Esc leaves the game (or ends Play in the editor).
		QuitGameNow();
		return;
	}
	// Esc (F10 in the editor, where Esc stops Play) opens or closes the pause menu.
	if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::F10))
	{
		if (Menus->IsSettingsOpen())
		{
			Menus->CloseSettings();
		}
		else
		{
			TogglePauseMenu();
		}
		return;
	}
	if (Menus->IsAnyOpen())
	{
		// The menu has the mouse; nothing in the match reacts.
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
	if (SelectedUnit.IsValid() && !SelectedUnit->IsAlive())
	{
		SelectedUnit = nullptr;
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
		SelectedUnit = nullptr;
	}

	// Keys 1-9 pick the card in that slot of the hand (left to right), like clicking it.
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	if (!(MatchState && MatchState->IsSandbox()) && !(IdeasPanel.IsValid() && IdeasPanel->IsOpen()))
	{
		const FKey NumberKeys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
		for (int32 Slot = 0; Slot < static_cast<int32>(UE_ARRAY_COUNT(NumberKeys)); ++Slot)
		{
			if (WasInputKeyJustPressed(NumberKeys[Slot]))
			{
				PickHandCard(Slot);
				break;
			}
		}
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

	// Sandbox button and panel.
	if (HandleSandboxClick())
	{
		return;
	}

	// Minimap (bottom right, not in the sandbox): jump the camera there.
	const AGridfallGameState* ClickState = GetWorld()->GetGameState<AGridfallGameState>();
	const AGridfallArena* ClickArena = AGridfallArena::Find(GetWorld());
	float MouseX = 0.f;
	float MouseY = 0.f;
	int32 ViewX = 0;
	int32 ViewY = 0;
	GetViewportSize(ViewX, ViewY);
	if (ClickArena && GetPawn() && !(ClickState && ClickState->IsSandbox()) && GetMousePosition(MouseX, MouseY))
	{
		const FBox2D Minimap = AGridfallHUD::GetMinimapRect(FVector2D(ViewX, ViewY), ClickArena->GetMapSize());
		if (Minimap.IsInside(FVector2D(MouseX, MouseY)))
		{
			const FVector2D Ground = AGridfallHUD::MinimapToWorld(FVector2D(MouseX, MouseY), Minimap, ClickArena->GetMapSize());
			APawn* Viewer = GetPawn();
			Viewer->SetActorLocation(FVector(Ground.X, Ground.Y, Viewer->GetActorLocation().Z));
			return;
		}
	}
	// No cards, buildings or action buttons in the sandbox: a click there just selects a unit.
	if (const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>())
	{
		if (MatchState->IsSandbox())
		{
			FVector SandboxClick;
			SelectedUnit = GetMouseGroundLocation(SandboxClick) ? GetUnitAt(SandboxClick) : nullptr;
			return;
		}
	}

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
		PickHandCard(ClickedCard);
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

	// 3. Otherwise select (or deselect) one of our buildings, or any unit you can see.
	SelectedBuilding = GetOwnBuildingAt(GroundLocation);
	SelectedUnit = SelectedBuilding.IsValid() ? nullptr : GetUnitAt(GroundLocation);
}

void AGridfallPlayerController::PickHandCard(int32 HandIndex)
{
	const AGridfallPlayerState* Me = GetGridfallPlayerState();
	if (!Me || !Me->GetHand().IsValidIndex(HandIndex))
	{
		return;
	}
	GridfallSound::PlayUI(this, TEXT("UIClick"));
	const int32 CardId = Me->GetHand()[HandIndex];
	SelectedBuilding = nullptr;
	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	if (Card && Card->Type == EGridfallCardType::LevelUp)
	{
		// Show this card's upgrade choices above the hand.
		LevelUpHandIndex = (LevelUpHandIndex == HandIndex) ? INDEX_NONE : HandIndex;
		SelectedHandIndex = INDEX_NONE;
		return;
	}
	LevelUpHandIndex = INDEX_NONE;
	if (Card && (Card->Type == EGridfallCardType::Building || Card->IsTargetedSpell()))
	{
		// Building cards and targeted spells need a spot: pick the card, place on the next click.
		SelectedHandIndex = (SelectedHandIndex == HandIndex) ? INDEX_NONE : HandIndex;
	}
	else
	{
		ServerPlayCard(HandIndex, CardId, FVector::ZeroVector);
		SelectedHandIndex = INDEX_NONE;
	}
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

AGridfallUnit* AGridfallPlayerController::GetUnitAt(const FVector& GroundLocation) const
{
	AGridfallUnit* Best = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	for (TActorIterator<AGridfallUnit> It(GetWorld()); It; ++It)
	{
		if (!It->IsAlive() || It->IsHidden())
		{
			continue; // dead, or hidden by the fog of war / a cloak
		}
		const float Distance = static_cast<float>(FVector::Dist2D(It->GetActorLocation(), GroundLocation));
		if (Distance <= It->GetCollisionRadius() + 90.f && Distance < BestDistance)
		{
			Best = *It;
			BestDistance = Distance;
		}
	}
	return Best;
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
		ClientPlayUISound(Card && Card->Type == EGridfallCardType::Building ? FName(TEXT("BuildingPlaced")) : FName(TEXT("CardPlayed")));
	}
	else
	{
		ClientShowMessage(Reason);
		ClientPlayUISound(TEXT("Error"));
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
		ClientPlayUISound(TEXT("Error"));
	}
}

void AGridfallPlayerController::ServerUpgradeBuilding_Implementation(AGridfallBuilding* Building)
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	FString Reason;
	if (GameMode && GameMode->TryUpgradeBuilding(GetGridfallPlayerState(), Building, Reason))
	{
		ClientShowMessage(FString::Printf(TEXT("Upgraded to level %d."), Building->GetLevel()));
		ClientPlayUISound(TEXT("Upgrade"));
	}
	else
	{
		ClientShowMessage(Reason);
		ClientPlayUISound(TEXT("Error"));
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
		ClientPlayUISound(TEXT("Error"));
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
		ClientPlayUISound(TEXT("CardPlayed"));
	}
	else
	{
		ClientShowMessage(Reason);
		ClientPlayUISound(TEXT("Error"));
	}
}

void AGridfallPlayerController::ServerUpgradeCore_Implementation()
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	FString Reason;
	if (GameMode && GameMode->TryUpgradeCore(GetGridfallPlayerState(), Reason))
	{
		ClientShowMessage(TEXT("Core upgraded."));
		ClientPlayUISound(TEXT("Upgrade"));
	}
	else
	{
		ClientShowMessage(Reason);
		ClientPlayUISound(TEXT("Error"));
	}
}

void AGridfallPlayerController::ServerUnlockTier_Implementation()
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	FString Reason;
	if (GameMode && GameMode->TryUnlockTier(GetGridfallPlayerState(), Reason))
	{
		ClientShowMessage(FString::Printf(TEXT("Tier %d unlocked: those cards can now be drawn from your deck."), GetGridfallPlayerState()->GetUnlockedTier()));
		ClientPlayUISound(TEXT("Upgrade"));
	}
	else
	{
		ClientShowMessage(Reason);
		ClientPlayUISound(TEXT("Error"));
	}
}

bool AGridfallPlayerController::HandleSandboxClick()
{
	float MouseX = 0.f;
	float MouseY = 0.f;
	int32 ViewportX = 0;
	int32 ViewportY = 0;
	if (!GetMousePosition(MouseX, MouseY))
	{
		return false;
	}
	GetViewportSize(ViewportX, ViewportY);
	const FVector2D Viewport(ViewportX, ViewportY);
	const FVector2D Mouse(MouseX, MouseY);
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	const bool bSandbox = MatchState && MatchState->IsSandbox();
	if (MatchState && MatchState->bSpectating)
	{
		return false;
	}

	if (AGridfallHUD::GetSandboxRect(AGridfallHUD::SandboxToggle, Viewport).IsInside(Mouse))
	{
		ServerSetSandbox(!bSandbox);
		if (!bSandbox && GetPawn())
		{
			// Look at the test area in the middle lane.
			const FVector Here = GetPawn()->GetActorLocation();
			GetPawn()->SetActorLocation(FVector(0.f, GridfallContent::GetRule(TEXT("SandboxCenterY"), 4500.f), Here.Z));
		}
		return true;
	}
	if (!bSandbox)
	{
		return false;
	}

	// Upgrade toggles (below the sandbox panel).
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TArray<int32> Choices = AGridfallHUD::GetSandboxUpgradeChoices(SandboxUnits[Side]);
		const int32 YourCount = AGridfallHUD::GetSandboxUpgradeChoices(SandboxUnits[0]).Num();
		for (int32 Index = 0; Index < Choices.Num(); ++Index)
		{
			if (AGridfallHUD::GetSandboxUpgradeRect(Side, Index, YourCount, Viewport).IsInside(Mouse))
			{
				if (SandboxUpgrades[Side].Contains(Choices[Index]))
				{
					SandboxUpgrades[Side].Remove(Choices[Index]);
				}
				else
				{
					SandboxUpgrades[Side].Add(Choices[Index]);
				}
				ClientShowMessage(TEXT("Upgrades apply to units you spawn from now on."));
				return true;
			}
		}
	}

	// Stat editor (left of the sandbox panel).
	const int32 EditUnit = SandboxUnits[SandboxEditSide];
	const FGridfallUnitSpec* EditSpec = GridfallContent::FindUnit(EditUnit);
	const int32 StatCount = EditSpec ? GridfallContent::GetTunableStatCount(*EditSpec) : 0;
	if (AGridfallHUD::GetStatEditorRect(AGridfallHUD::StatEditSide, Viewport, StatCount).IsInside(Mouse))
	{
		SandboxEditSide = 1 - SandboxEditSide;
		return true;
	}
	if (AGridfallHUD::GetStatEditorRect(AGridfallHUD::StatSave, Viewport, StatCount).IsInside(Mouse))
	{
		ServerSandboxSaveStats(EditUnit);
		return true;
	}
	for (int32 Stat = 0; Stat < StatCount; ++Stat)
	{
		if (AGridfallHUD::GetStatEditorRect(AGridfallHUD::StatMinusBase + Stat * 2, Viewport, StatCount).IsInside(Mouse))
		{
			ServerSandboxAdjustStat(EditUnit, Stat, -1);
			return true;
		}
		if (AGridfallHUD::GetStatEditorRect(AGridfallHUD::StatMinusBase + Stat * 2 + 1, Viewport, StatCount).IsInside(Mouse))
		{
			ServerSandboxAdjustStat(EditUnit, Stat, 1);
			return true;
		}
		if (EditSpec && AGridfallHUD::GetStatEditorRect(AGridfallHUD::StatValueBase + Stat, Viewport, StatCount).IsInside(Mouse))
		{
			// Type an exact number.
			if (!ValuePrompt.IsValid())
			{
				ValuePrompt = MakeShared<FGridfallValuePrompt>();
			}
			const float Current = GridfallContent::GetTunableStat(*EditSpec, Stat);
			const FString CurrentText = FMath::IsNearlyEqual(Current, FMath::RoundToFloat(Current), 0.001f)
				? FString::FromInt(FMath::RoundToInt(Current)) : FString::SanitizeFloat(Current);
			const TWeakObjectPtr<AGridfallPlayerController> WeakThis(this);
			ValuePrompt->Open(this, FString::Printf(TEXT("%s: %s"), *EditSpec->Name, *GridfallContent::GetTunableStatName(*EditSpec, Stat).TrimStart()), CurrentText,
				[WeakThis, EditUnit, Stat](float Value)
				{
					if (AGridfallPlayerController* Self = WeakThis.Get())
					{
						Self->ServerSandboxSetStat(EditUnit, Stat, Value);
					}
				});
			return true;
		}
	}
	if (AGridfallHUD::GetStatEditorRect(AGridfallHUD::StatPanel, Viewport, StatCount).IsInside(Mouse))
	{
		return true;
	}

	int32 Element = INDEX_NONE;
	for (int32 Index = 1; Index < AGridfallHUD::SandboxElementCount; ++Index)
	{
		if (AGridfallHUD::GetSandboxRect(Index, Viewport).IsInside(Mouse))
		{
			Element = Index;
			break;
		}
	}
	if (Element == INDEX_NONE)
	{
		// Clicks elsewhere on the panel do nothing (and don't place cards under it).
		return AGridfallHUD::GetSandboxRect(AGridfallHUD::SandboxPanel, Viewport).IsInside(Mouse);
	}

	const int32 UnitCount = GridfallContent::GetUnitSpecs().Num();
	auto Cycle = [UnitCount](int32& Unit, int32 Step)
	{
		if (UnitCount > 0)
		{
			Unit = (Unit + Step + UnitCount) % UnitCount;
		}
	};
	switch (Element)
	{
	case AGridfallHUD::SandboxYourPrev:   Cycle(SandboxUnits[0], -1); SandboxUpgrades[0].Reset(); break;
	case AGridfallHUD::SandboxYourNext:   Cycle(SandboxUnits[0], 1); SandboxUpgrades[0].Reset(); break;
	case AGridfallHUD::SandboxYourLess:   SandboxCounts[0] = FMath::Max(1, SandboxCounts[0] - 1); break;
	case AGridfallHUD::SandboxYourMore:   SandboxCounts[0] = FMath::Min(30, SandboxCounts[0] + 1); break;
	case AGridfallHUD::SandboxEnemyPrev:  Cycle(SandboxUnits[1], -1); SandboxUpgrades[1].Reset(); break;
	case AGridfallHUD::SandboxEnemyNext:  Cycle(SandboxUnits[1], 1); SandboxUpgrades[1].Reset(); break;
	case AGridfallHUD::SandboxEnemyLess:  SandboxCounts[1] = FMath::Max(1, SandboxCounts[1] - 1); break;
	case AGridfallHUD::SandboxEnemyMore:  SandboxCounts[1] = FMath::Min(30, SandboxCounts[1] + 1); break;
	case AGridfallHUD::SandboxSpawnBoth:
		ServerSandboxSpawn(SandboxUnits[0], SandboxCounts[0], false, SandboxUpgrades[0]);
		ServerSandboxSpawn(SandboxUnits[1], SandboxCounts[1], true, SandboxUpgrades[1]);
		break;
	case AGridfallHUD::SandboxSpawnYours: ServerSandboxSpawn(SandboxUnits[0], SandboxCounts[0], false, SandboxUpgrades[0]); break;
	case AGridfallHUD::SandboxSpawnEnemy: ServerSandboxSpawn(SandboxUnits[1], SandboxCounts[1], true, SandboxUpgrades[1]); break;
	case AGridfallHUD::SandboxClear:      ServerSandboxClear(); break;
	case AGridfallHUD::SandboxBalanceOne:
	case AGridfallHUD::SandboxBalanceAll:
		if (MatchState && !MatchState->BalanceStatus.IsEmpty())
		{
			ServerStopBalanceTest();
		}
		else
		{
			ServerStartBalanceTest(Element == AGridfallHUD::SandboxBalanceOne ? SandboxUnits[0] : INDEX_NONE);
		}
		break;
	case AGridfallHUD::SandboxIdeas:
		if (!IdeasPanel.IsValid())
		{
			IdeasPanel = MakeShared<FGridfallIdeasPanel>();
		}
		IdeasPanel->Open(this, SandboxUnits[SandboxEditSide]);
		break;
	default: break;
	}
	return true;
}

void AGridfallPlayerController::ServerSetSandbox_Implementation(bool bOn)
{
	const AGridfallPlayerState* Me = GetGridfallPlayerState();
	if (!Me || Me->GetTeam() == EGridfallTeam::None)
	{
		return; // watching bots: no sandbox
	}
	if (AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>())
	{
		GameMode->SetSandbox(bOn);
	}
}

void AGridfallPlayerController::ServerSandboxSpawn_Implementation(int32 UnitType, int32 Count, bool bEnemy, const TArray<int32>& Upgrades)
{
	if (AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>())
	{
		GameMode->SandboxSpawn(GetGridfallPlayerState(), UnitType, Count, bEnemy, Upgrades);
	}
}

void AGridfallPlayerController::ServerSandboxAdjustStat_Implementation(int32 UnitType, int32 Stat, int32 Direction)
{
	if (AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>())
	{
		GameMode->SandboxAdjustStat(UnitType, Stat, Direction);
	}
}

void AGridfallPlayerController::ServerSandboxSetStat_Implementation(int32 UnitType, int32 Stat, float Value)
{
	if (AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>())
	{
		GameMode->SandboxSetStat(UnitType, Stat, Value);
	}
}

void AGridfallPlayerController::ServerSandboxSaveStats_Implementation(int32 UnitType)
{
	if (AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>())
	{
		FString Message;
		GameMode->SandboxSaveStats(UnitType, Message);
		ClientShowMessage(Message);
	}
}

void AGridfallPlayerController::ServerSandboxClear_Implementation()
{
	if (AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>())
	{
		GameMode->ClearUnits();
	}
}

void AGridfallPlayerController::ClientPlayUISound_Implementation(FName Event)
{
	GridfallSound::PlayUI(this, *Event.ToString());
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

void AGridfallPlayerController::SubmitDeck(const TArray<int32>& UnitCards, const TArray<int32>& SupportCards, bool bThenSandbox)
{
	bDeckSubmitted = true;
	if (DeckBuilder.IsValid())
	{
		DeckBuilder->Close();
	}
	ServerSubmitDeck(UnitCards, SupportCards);
	if (bThenSandbox)
	{
		// Reliable calls arrive in order, so the match has started by the time this one lands.
		ServerSetSandbox(true);
	}
}

void AGridfallPlayerController::ServerSubmitDeck_Implementation(const TArray<int32>& UnitCards, const TArray<int32>& SupportCards)
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	AGridfallPlayerState* Me = GetGridfallPlayerState();
	if (!GameMode || !Me)
	{
		return;
	}
	FString Reason;
	if (!GameMode->SubmitDeck(Me, UnitCards, SupportCards, Reason))
	{
		ClientDeckRejected(Reason);
	}
	else if (!Reason.IsEmpty())
	{
		ClientShowMessage(Reason);
	}
}

void AGridfallPlayerController::SetBotDifficulty(int32 Level)
{
	ServerSetBotDifficulty(Level);
}

void AGridfallPlayerController::WatchBots()
{
	bDeckSubmitted = true;
	if (DeckBuilder.IsValid())
	{
		DeckBuilder->Close();
	}
	ServerWatchBots();
}

void AGridfallPlayerController::ServerSetBotDifficulty_Implementation(int32 Level)
{
	AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	// Only before the match starts, so nobody changes the bots mid-game.
	if (GameMode && MatchState && MatchState->IsPregame())
	{
		GameMode->SetBotDifficulty(Level);
	}
}

void AGridfallPlayerController::ServerWatchBots_Implementation()
{
	if (AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>())
	{
		GameMode->WatchBots(GetGridfallPlayerState());
	}
}

void AGridfallPlayerController::ServerStartBalanceTest_Implementation(int32 UnitType)
{
	if (AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>())
	{
		GameMode->StartBalanceTest(UnitType);
	}
}

void AGridfallPlayerController::ServerStopBalanceTest_Implementation()
{
	if (AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>())
	{
		GameMode->StopBalanceTest(true);
	}
}

void AGridfallPlayerController::MenuPlay(bool bSandbox)
{
	bMenuDone = true;
	TArray<int32> UnitCards;
	TArray<int32> SupportCards;
	GridfallContent::LoadSavedDeck(UnitCards, SupportCards);
	SetBotDifficulty(GridfallSettings::GetBotDifficulty());
	// If the server turns the deck down, the deck builder opens with the reason.
	SubmitDeck(UnitCards, SupportCards, bSandbox);
}

void AGridfallPlayerController::MenuOpenDeckBuilder()
{
	bMenuDone = true; // the deck builder opens on the next frame
}

void AGridfallPlayerController::MenuWatchBots()
{
	bMenuDone = true;
	SetBotDifficulty(GridfallSettings::GetBotDifficulty());
	WatchBots();
}

void AGridfallPlayerController::ReturnToMainMenu()
{
	bMenuDone = false;
	if (DeckBuilder.IsValid())
	{
		DeckBuilder->Close();
	}
}

void AGridfallPlayerController::TogglePauseMenu()
{
	if (!Menus.IsValid())
	{
		return;
	}
	if (Menus->IsPauseMenuOpen())
	{
		ResumeGame();
		return;
	}
	Menus->OpenPauseMenu(this);
	// Only a local game against bots really stops; an online match keeps going.
	if (GetNetMode() == NM_Standalone)
	{
		SetPause(true);
	}
}

void AGridfallPlayerController::ResumeGame()
{
	if (Menus.IsValid())
	{
		Menus->CloseAll();
	}
	if (IsPaused())
	{
		SetPause(false);
	}
}

void AGridfallPlayerController::QuitToMainMenu()
{
	if (Menus.IsValid())
	{
		Menus->CloseAll();
	}
	if (IsPaused())
	{
		SetPause(false);
	}
	// A fresh match: the main menu shows again before it starts.
	RestartLevel();
}

void AGridfallPlayerController::QuitGameNow()
{
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

void AGridfallPlayerController::ClientDeckRejected_Implementation(const FString& Reason)
{
	bDeckSubmitted = false;
	DeckRejectReason = FString::Printf(TEXT("Deck not accepted: %s"), *Reason);
}

#include "Camera/GridfallCameraPawn.h"

#include "Camera/CameraComponent.h"
#include "Combat/GridfallCore.h"
#include "Components/SceneComponent.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallPlayerState.h"
#include "Engine/World.h"
#include "UI/GridfallMenus.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

AGridfallCameraPawn::AGridfallCameraPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->bUsePawnControlRotation = false;
	Camera->SetFieldOfView(50.f);
}

void AGridfallCameraPawn::BeginPlay()
{
	Super::BeginPlay();

	SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	// Zoom limits and edge-scroll band from Combat.csv.
	MinZoom = FMath::Max(500.f, GridfallContent::GetRule(TEXT("CameraMinZoom"), MinZoom));
	MaxZoom = FMath::Max(MinZoom + 500.f, GridfallContent::GetRule(TEXT("CameraMaxZoom"), MaxZoom));
	DefaultZoom = FMath::Clamp(DefaultZoom, MinZoom, MaxZoom);
	CurrentZoom = DefaultZoom;
	TargetZoom = DefaultZoom;
	UpdateCameraOffset();
}

void AGridfallCameraPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	if (!bFocusedOnBase)
	{
		bFocusedOnBase = FocusOnOwnBase();
	}

	// Screen up is world -Y (north), screen right is world +X.
	FVector Move = FVector::ZeroVector;
	if (PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::Up))    { Move.Y -= 1.f; }
	if (PC->IsInputKeyDown(EKeys::S) || PC->IsInputKeyDown(EKeys::Down))  { Move.Y += 1.f; }
	if (PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::Left))  { Move.X -= 1.f; }
	if (PC->IsInputKeyDown(EKeys::D) || PC->IsInputKeyDown(EKeys::Right)) { Move.X += 1.f; }

	// Edge scrolling: the mouse at the edge of the screen pans that way (Settings can turn it off).
	const AGridfallGameState* MatchState = GetWorld()->GetGameState<AGridfallGameState>();
	const bool bInMatch = MatchState && !MatchState->IsPregame();
	if (bInMatch && GridfallSettings::IsEdgeScrollOn())
	{
		float MouseX = 0.f;
		float MouseY = 0.f;
		int32 ViewX = 0;
		int32 ViewY = 0;
		PC->GetViewportSize(ViewX, ViewY);
		if (ViewX > 0 && ViewY > 0 && PC->GetMousePosition(MouseX, MouseY))
		{
			const float Band = FMath::Max(1.f, GridfallContent::GetRule(TEXT("EdgeScrollPixels"), 8.f));
			if (MouseX <= Band)              { Move.X -= 1.f; }
			if (MouseX >= ViewX - 1 - Band)  { Move.X += 1.f; }
			if (MouseY <= Band)              { Move.Y -= 1.f; }
			if (MouseY >= ViewY - 1 - Band)  { Move.Y += 1.f; }
		}
	}

	// Home: back to your own base.
	if (PC->WasInputKeyJustPressed(EKeys::Home))
	{
		FocusOnOwnBase();
	}

	if (!Move.IsNearlyZero())
	{
		// Pan faster when zoomed out so it feels the same at every height.
		const float ZoomScale = CurrentZoom / DefaultZoom;
		FVector NewLocation = GetActorLocation() + Move.GetSafeNormal() * PanSpeed * GridfallSettings::GetCameraSpeed() * ZoomScale * DeltaSeconds;
		NewLocation.X = FMath::Clamp(NewLocation.X, -PanLimit.X, PanLimit.X);
		NewLocation.Y = FMath::Clamp(NewLocation.Y, -PanLimit.Y, PanLimit.Y);
		SetActorLocation(NewLocation);
	}

	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp))
	{
		TargetZoom -= ZoomStep;
	}
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown))
	{
		TargetZoom += ZoomStep;
	}
	TargetZoom = FMath::Clamp(TargetZoom, MinZoom, MaxZoom);

	if (!FMath::IsNearlyEqual(CurrentZoom, TargetZoom, 1.f))
	{
		CurrentZoom = FMath::FInterpTo(CurrentZoom, TargetZoom, DeltaSeconds, 8.f);
		UpdateCameraOffset();
	}
}

void AGridfallCameraPawn::UpdateCameraOffset()
{
	// Sit behind (south of) the focus point and look north and down.
	const float PitchRad = FMath::DegreesToRadians(Pitch);
	Camera->SetRelativeLocation(FVector(0.f, FMath::Cos(PitchRad) * CurrentZoom, FMath::Sin(PitchRad) * CurrentZoom));
	Camera->SetRelativeRotation(FRotator(-Pitch, -90.f, 0.f));
}

bool AGridfallCameraPawn::FocusOnOwnBase()
{
	const AGridfallPlayerState* MyState = GetPlayerState<AGridfallPlayerState>();
	if (!MyState || MyState->GetTeam() == EGridfallTeam::None)
	{
		return false;
	}

	for (TActorIterator<AGridfallCore> It(GetWorld()); It; ++It)
	{
		if (It->GetTeam() == MyState->GetTeam())
		{
			const FVector CoreLocation = It->GetActorLocation();
			// Sit a little north of the Core so the base and the field ahead are both in view.
			const float Ahead = CoreLocation.Y > 0.f ? -3000.f : 3000.f;
			SetActorLocation(FVector(
				FMath::Clamp(CoreLocation.X, -PanLimit.X, PanLimit.X),
				FMath::Clamp(CoreLocation.Y + Ahead, -PanLimit.Y, PanLimit.Y),
				0.f));
			return true;
		}
	}
	return false;
}

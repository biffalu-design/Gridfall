#include "Combat/GridfallDeployables.h"

#include "Combat/GridfallCombatant.h"
#include "Combat/GridfallEffects.h"
#include "Combat/GridfallUnit.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/GridfallPlayerState.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float ShapeSize = 100.f;

	const FLinearColor FlareColor(1.f, 0.55f, 0.15f);

	void PrepareMesh(UStaticMeshComponent* Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
	}

	void Paint(UStaticMeshComponent* Mesh, UObject* Outer, const FLinearColor& Color)
	{
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, Outer);
			Material->SetVectorParameterValue(TEXT("Color"), Color);
			Mesh->SetMaterial(0, Material);
		}
	}

	EGridfallTeam LocalPlayerTeam(const UWorld* World)
	{
		const APlayerController* LocalPlayer = World ? World->GetFirstPlayerController() : nullptr;
		const AGridfallPlayerState* LocalState = LocalPlayer ? LocalPlayer->GetPlayerState<AGridfallPlayerState>() : nullptr;
		return LocalState ? LocalState->GetTeam() : EGridfallTeam::None;
	}
}

// ---------------------------------------------------------------------------
// Flare

AGridfallFlare::AGridfallFlare()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	Spark = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Spark"));
	Spark->SetupAttachment(Root);
	Spark->SetStaticMesh(SphereFinder.Object);
	Spark->SetRelativeScale3D(FVector(40.f / ShapeSize));
	PrepareMesh(Spark);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Spark);
	Light->SetLightColor(FlareColor);
	Light->SetIntensity(400000.f);
	Light->SetCastShadows(false);
}

void AGridfallFlare::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallFlare, Team);
	DOREPLIFETIME(AGridfallFlare, Radius);
	DOREPLIFETIME(AGridfallFlare, Duration);
	DOREPLIFETIME(AGridfallFlare, AccuracyBonus);
}

void AGridfallFlare::Setup(EGridfallTeam InTeam, float InRadius, float InDuration, float InAccuracyBonus)
{
	Team = InTeam;
	Radius = FMath::Max(100.f, InRadius);
	Duration = FMath::Max(0.5f, InDuration);
	AccuracyBonus = FMath::Max(0.f, InAccuracyBonus);
}

void AGridfallFlare::BeginPlay()
{
	Super::BeginPlay();
	Paint(Spark, this, FlareColor * 3.f);
	Light->SetAttenuationRadius(Radius * 1.6f);
	if (HasAuthority())
	{
		SetLifeSpan(Duration);
	}
}

void AGridfallFlare::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Drifts down and flickers as it burns out.
	Age += DeltaSeconds;
	const float Burned = FMath::Clamp(Age / Duration, 0.f, 1.f);
	Spark->SetRelativeLocation(FVector(0.f, 0.f, FMath::Lerp(900.f, 250.f, Burned)));
	const float Flicker = 0.85f + 0.15f * FMath::Sin(Age * 23.f) * FMath::Sin(Age * 7.f);
	Light->SetIntensity(400000.f * Flicker * (Burned > 0.85f ? (1.f - Burned) / 0.15f : 1.f));
}

float AGridfallFlare::GetAccuracyBonus(const UWorld* World, EGridfallTeam ShooterTeam, const FVector& From, const FVector& To)
{
	float Best = 0.f;
	if (!World)
	{
		return Best;
	}
	for (TActorIterator<AGridfallFlare> It(const_cast<UWorld*>(World)); It; ++It)
	{
		const AGridfallFlare* Flare = *It;
		if (Flare->Team != ShooterTeam)
		{
			continue;
		}
		const FVector Center = Flare->GetActorLocation();
		if (FVector::Dist2D(Center, From) <= Flare->Radius || FVector::Dist2D(Center, To) <= Flare->Radius)
		{
			Best = FMath::Max(Best, Flare->AccuracyBonus);
		}
	}
	return Best;
}

// ---------------------------------------------------------------------------
// Mine

AGridfallMine::AGridfallMine()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	Casing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Casing"));
	Casing->SetupAttachment(Root);
	Casing->SetStaticMesh(CylinderFinder.Object);
	Casing->SetRelativeLocation(FVector(0.f, 0.f, 6.f));
	Casing->SetRelativeScale3D(FVector(50.f, 50.f, 12.f) / ShapeSize);
	PrepareMesh(Casing);

	Light = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetStaticMesh(SphereFinder.Object);
	Light->SetRelativeLocation(FVector(0.f, 0.f, 14.f));
	Light->SetRelativeScale3D(FVector(12.f / ShapeSize));
	PrepareMesh(Light);
}

void AGridfallMine::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallMine, Team);
	DOREPLIFETIME(AGridfallMine, BlastRadius);
	DOREPLIFETIME(AGridfallMine, bExploded);
}

void AGridfallMine::Setup(EGridfallTeam InTeam, float InDamage, float InBlastRadius, float InTriggerRadius, AActor* InOwnerUnit)
{
	Team = InTeam;
	Damage = InDamage;
	BlastRadius = FMath::Max(50.f, InBlastRadius);
	TriggerRadius = FMath::Max(30.f, InTriggerRadius);
	OwnerUnit = InOwnerUnit;
}

void AGridfallMine::BeginPlay()
{
	Super::BeginPlay();
	Paint(Casing, this, FLinearColor(0.06f, 0.06f, 0.07f));
	Paint(Light, this, GridfallTeams::GetTeamColor(Team) * 2.f);
	UpdateLocalVisibility();
}

void AGridfallMine::UpdateLocalVisibility()
{
	// The enemy never sees mines. Done per machine; never replicated.
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const EGridfallTeam LocalTeam = LocalPlayerTeam(GetWorld());
	const bool bHide = bExploded || (LocalTeam != EGridfallTeam::None && LocalTeam != Team);
	Casing->SetHiddenInGame(bHide);
	Light->SetHiddenInGame(bHide);
}

void AGridfallMine::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateLocalVisibility();

	if (!HasAuthority() || bExploded)
	{
		return;
	}

	ArmTimeLeft -= DeltaSeconds;
	if (ArmTimeLeft > 0.f)
	{
		return;
	}

	for (TActorIterator<AGridfallUnit> It(GetWorld()); It; ++It)
	{
		const AGridfallUnit* Other = *It;
		if (Other->IsAlive() && !Other->IsFlying() && Other->GetTeam() != Team && Other->GetTeam() != EGridfallTeam::None
			&& FVector::Dist2D(Other->GetActorLocation(), GetActorLocation()) <= TriggerRadius + Other->GetCollisionRadius())
		{
			Explode();
			return;
		}
	}
}

void AGridfallMine::Explode()
{
	bExploded = true;
	GridfallCombat::ApplySplashDamage(GetWorld(), GetActorLocation(), BlastRadius, Damage, Team, false, true, 300.f, OwnerUnit.Get());
	ShowExplosion();
	UpdateLocalVisibility();
	// Linger a moment so clients get bExploded and show the blast too.
	SetLifeSpan(1.f);
}

void AGridfallMine::OnRep_Exploded()
{
	if (bExploded)
	{
		ShowExplosion();
		UpdateLocalVisibility();
	}
}

void AGridfallMine::ShowExplosion()
{
	AGridfallEffect::SpawnExplosion(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 40.f), BlastRadius, FLinearColor(1.f, 0.5f, 0.1f));
}

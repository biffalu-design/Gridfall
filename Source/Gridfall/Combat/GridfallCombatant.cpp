#include "Combat/GridfallCombatant.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float BasicShapeSize = 100.f;
	constexpr float HealthBarGap = 60.f;

	void MakeVisualOnly(UStaticMeshComponent* Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
	}
}

AGridfallCombatant::AGridfallCombatant()
{
	bReplicates = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = CubeFinder.Object;
	CylinderMesh = CylinderFinder.Object;
	ShapeMaterial = MaterialFinder.Object;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Body->SetStaticMesh(CubeMesh);
	MakeVisualOnly(Body);

	HealthBarBack = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HealthBarBack"));
	HealthBarBack->SetupAttachment(Root);
	HealthBarBack->SetStaticMesh(CubeMesh);
	HealthBarBack->SetCastShadow(false);
	MakeVisualOnly(HealthBarBack);

	HealthBarFill = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HealthBarFill"));
	HealthBarFill->SetupAttachment(Root);
	HealthBarFill->SetStaticMesh(CubeMesh);
	HealthBarFill->SetCastShadow(false);
	MakeVisualOnly(HealthBarFill);

	SetBodyShape(false, FVector(100.f), 0.f);
}

void AGridfallCombatant::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallCombatant, Team);
	DOREPLIFETIME(AGridfallCombatant, Health);
	DOREPLIFETIME(AGridfallCombatant, MaxHealth);
}

void AGridfallCombatant::BeginPlay()
{
	Super::BeginPlay();
	RefreshColors();
	UpdateHealthBar();
}

void AGridfallCombatant::SetTeamAndHealth(EGridfallTeam InTeam, float InMaxHealth)
{
	Team = InTeam;
	MaxHealth = FMath::Max(1.f, InMaxHealth);
	Health = MaxHealth;
}

void AGridfallCombatant::ReceiveCombatDamage(float Amount)
{
	if (!HasAuthority() || !IsAlive() || Amount <= 0.f)
	{
		return;
	}

	Health = FMath::Max(0.f, Health - ModifyIncomingDamage(Amount));
	UpdateHealthBar();

	if (!IsAlive())
	{
		RefreshColors();
		OnDeath();
	}
}

void AGridfallCombatant::ReceiveHealing(float Amount)
{
	if (!HasAuthority() || !IsAlive() || Amount <= 0.f)
	{
		return;
	}

	Health = FMath::Min(MaxHealth, Health + Amount);
	UpdateHealthBar();
}

void AGridfallCombatant::SetMaxHealthKeepFraction(float NewMaxHealth)
{
	const float Fraction = GetHealthFraction();
	MaxHealth = FMath::Max(1.f, NewMaxHealth);
	Health = MaxHealth * Fraction;
	UpdateHealthBar();
}

void AGridfallCombatant::MulticastShowShot_Implementation(FVector_NetQuantize From, FVector_NetQuantize To, FColor Color)
{
	// Placeholder effect until we have real visuals.
	DrawDebugLine(GetWorld(), From, To, Color, false, 0.12f, 0, 8.f);
}

void AGridfallCombatant::OnDeath()
{
	Destroy();
}

FVector AGridfallCombatant::GetAimPoint() const
{
	return GetActorLocation() + FVector(0.f, 0.f, BodyCenterHeight);
}

void AGridfallCombatant::SetBodyShape(bool bCylinder, const FVector& Size, float BaseHeight)
{
	Body->SetStaticMesh(bCylinder ? CylinderMesh : CubeMesh);
	Body->SetRelativeScale3D(Size / BasicShapeSize);
	Body->SetRelativeLocation(FVector(0.f, 0.f, BaseHeight + Size.Z * 0.5f));

	BodyCenterHeight = BaseHeight + Size.Z * 0.5f;
	BodyTopHeight = BaseHeight + Size.Z;
	CollisionRadius = FMath::Max(Size.X, Size.Y) * 0.5f;
	HealthBarWidth = FMath::Clamp(FMath::Max(Size.X, Size.Y) * 1.2f, 100.f, 800.f);

	UpdateHealthBar();
}

void AGridfallCombatant::RefreshColors()
{
	if (!ShapeMaterial)
	{
		return;
	}

	if (!BodyMaterial)
	{
		BodyMaterial = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Body->SetMaterial(0, BodyMaterial);
	}
	if (!HealthBackMaterial)
	{
		HealthBackMaterial = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		HealthBackMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.02f, 0.02f, 0.02f));
		HealthBarBack->SetMaterial(0, HealthBackMaterial);
	}
	if (!HealthFillMaterial)
	{
		HealthFillMaterial = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		HealthFillMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.1f, 1.0f, 0.2f));
		HealthBarFill->SetMaterial(0, HealthFillMaterial);
	}

	const FLinearColor BodyColor = IsAlive() ? GridfallTeams::GetTeamColor(Team) : FLinearColor(0.05f, 0.05f, 0.05f);
	BodyMaterial->SetVectorParameterValue(TEXT("Color"), BodyColor);
}

void AGridfallCombatant::UpdateHealthBar()
{
	const float Fraction = MaxHealth > 0.f ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f;
	const float BarZ = BodyTopHeight + HealthBarGap;

	// Bars run along world X, which is left-to-right on screen.
	HealthBarBack->SetRelativeLocation(FVector(0.f, 0.f, BarZ));
	HealthBarBack->SetRelativeScale3D(FVector(HealthBarWidth, 20.f, 8.f) / BasicShapeSize);

	const float FillWidth = FMath::Max(HealthBarWidth * Fraction, 1.f);
	HealthBarFill->SetRelativeLocation(FVector(-(HealthBarWidth - FillWidth) * 0.5f, 0.f, BarZ + 3.f));
	HealthBarFill->SetRelativeScale3D(FVector(FillWidth, 24.f, 10.f) / BasicShapeSize);

	HealthBarFill->SetVisibility(Fraction > 0.f);
	HealthBarBack->SetVisibility(Fraction > 0.f);

	if (HealthFillMaterial)
	{
		const FLinearColor FillColor = FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.1f, 0.05f), FLinearColor(0.1f, 1.f, 0.2f), Fraction);
		HealthFillMaterial->SetVectorParameterValue(TEXT("Color"), FillColor);
	}
}

void AGridfallCombatant::OnRep_Team()
{
	if (HasActorBegunPlay())
	{
		RefreshColors();
	}
}

void AGridfallCombatant::OnRep_Health()
{
	UpdateHealthBar();
	if (HasActorBegunPlay())
	{
		RefreshColors();
	}
}

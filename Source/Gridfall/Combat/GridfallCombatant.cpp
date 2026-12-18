#include "Combat/GridfallCombatant.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/GridfallContent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float CombatantShapeSize = 100.f;
	constexpr float BarGap = 60.f;
	constexpr float BarRowHeight = 22.f;
	constexpr float BarThickness = 8.f;
	constexpr float FlashSeconds = 0.1f;

	void MakeVisualOnly(UStaticMeshComponent* Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
	}

	UStaticMeshComponent* MakeBar(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const TCHAR* Name)
	{
		UStaticMeshComponent* Bar = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Bar->SetupAttachment(Parent);
		Bar->SetStaticMesh(Mesh);
		Bar->SetCastShadow(false);
		MakeVisualOnly(Bar);
		return Bar;
	}
}

AGridfallCombatant::AGridfallCombatant()
{
	PrimaryActorTick.bCanEverTick = true;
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

	BarBack = MakeBar(this, Root, CubeMesh, TEXT("BarBack"));
	HealthBar = MakeBar(this, Root, CubeMesh, TEXT("HealthBar"));
	ArmorBar = MakeBar(this, Root, CubeMesh, TEXT("ArmorBar"));
	ShieldBar = MakeBar(this, Root, CubeMesh, TEXT("ShieldBar"));

	SetBodyShape(false, FVector(100.f), 0.f);
}

void AGridfallCombatant::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallCombatant, Team);
	DOREPLIFETIME(AGridfallCombatant, Health);
	DOREPLIFETIME(AGridfallCombatant, MaxHealth);
	DOREPLIFETIME(AGridfallCombatant, Armor);
	DOREPLIFETIME(AGridfallCombatant, MaxArmor);
	DOREPLIFETIME(AGridfallCombatant, Shield);
	DOREPLIFETIME(AGridfallCombatant, MaxShield);
}

void AGridfallCombatant::BeginPlay()
{
	Super::BeginPlay();
	RefreshColors();
	UpdateBars();
}

void AGridfallCombatant::SetTeamAndDefenses(EGridfallTeam InTeam, float InMaxHealth, float InMaxArmor, float InMaxShield)
{
	Team = InTeam;
	MaxHealth = FMath::Max(1.f, InMaxHealth);
	Health = MaxHealth;
	MaxArmor = FMath::Max(0.f, InMaxArmor);
	Armor = MaxArmor;
	MaxShield = FMath::Max(0.f, InMaxShield);
	Shield = MaxShield;
}

void AGridfallCombatant::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Shield recharge (server).
	if (HasAuthority() && IsAlive() && Shield < MaxShield &&
		GetWorld()->GetTimeSeconds() - LastDamageTime > GridfallContent::ShieldRegenDelay)
	{
		Shield = FMath::Min(MaxShield, Shield + MaxShield * GridfallContent::ShieldRegenPerSecond * DeltaSeconds);
		UpdateBars();
	}

	// Hit flash (everyone).
	if (FlashTimeLeft > 0.f)
	{
		FlashTimeLeft -= DeltaSeconds;
		if (BodyMaterial)
		{
			const FLinearColor Base = IsAlive() ? GridfallTeams::GetTeamColor(Team) : FLinearColor(0.05f, 0.05f, 0.05f);
			const float Strength = FMath::Clamp(FlashTimeLeft / FlashSeconds, 0.f, 1.f);
			BodyMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor::LerpUsingHSV(Base, FlashColor, Strength));
		}
	}
}

void AGridfallCombatant::ReceiveCombatDamage(float Amount)
{
	if (!HasAuthority() || !IsAlive() || Amount <= 0.f)
	{
		return;
	}

	LastDamageTime = GetWorld()->GetTimeSeconds();
	float Remaining = ModifyIncomingDamage(Amount);

	// 1. Shield.
	const bool bHitShield = Shield > 0.f;
	if (bHitShield)
	{
		const float Absorbed = FMath::Min(Shield, Remaining);
		Shield -= Absorbed;
		Remaining -= Absorbed;
	}

	// 2. Armor, then 3. health.
	if (Remaining > 0.f)
	{
		float HealthDamage = Remaining;
		if (Armor > 0.f)
		{
			HealthDamage = FMath::Max(Remaining - Armor, Remaining * GridfallContent::MinDamageFraction);
			if (Remaining > Armor)
			{
				// Big hits blow armor off for good.
				Armor = FMath::Max(0.f, Armor - (Remaining - Armor) * GridfallContent::ArmorStripFactor);
			}
		}
		Health = FMath::Max(0.f, Health - HealthDamage);
	}

	StartHitFlash(Remaining > 0.f ? FLinearColor::White : FLinearColor(0.3f, 0.9f, 1.f));
	UpdateBars();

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
	UpdateBars();
}

void AGridfallCombatant::SetMaxHealthKeepFraction(float NewMaxHealth)
{
	const float Fraction = GetHealthFraction();
	MaxHealth = FMath::Max(1.f, NewMaxHealth);
	Health = MaxHealth * Fraction;
	UpdateBars();
}

void AGridfallCombatant::RestoreShield(float Fraction)
{
	if (!HasAuthority() || !IsAlive() || MaxShield <= 0.f)
	{
		return;
	}
	Shield = FMath::Min(MaxShield, Shield + MaxShield * Fraction);
	UpdateBars();
}

void AGridfallCombatant::OnDeath()
{
	MulticastShowDeath();
	Destroy();
}

void AGridfallCombatant::MulticastShowDeath_Implementation()
{
	AGridfallEffect::SpawnExplosion(GetWorld(), GetAimPoint(), FMath::Max(BodySize.X, BodySize.Y) * 0.9f, FLinearColor(1.f, 0.55f, 0.15f));
	AGridfallEffect::SpawnWreckage(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, BodyBaseHeight), BodySize,
		GridfallTeams::GetTeamColor(Team) * 0.4f, bIsFlying);
}

void AGridfallCombatant::MulticastFireProjectile_Implementation(const FGridfallShot& Shot)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AGridfallProjectile* Projectile = GetWorld()->SpawnActor<AGridfallProjectile>(AGridfallProjectile::StaticClass(), FTransform(Shot.From), Params))
	{
		Projectile->Launch(Shot);
	}
}

void AGridfallCombatant::MulticastShowBeam_Implementation(FVector_NetQuantize From, FVector_NetQuantize To, FLinearColor Color, float Width)
{
	AGridfallEffect::SpawnBeam(GetWorld(), From, To, Color, Width);
}

void AGridfallCombatant::MulticastShowExplosion_Implementation(FVector_NetQuantize Location, float Radius, FLinearColor Color)
{
	AGridfallEffect::SpawnExplosion(GetWorld(), Location, Radius, Color);
}

void AGridfallCombatant::MulticastShowPulse_Implementation(FVector_NetQuantize Location, float Radius, FLinearColor Color)
{
	AGridfallEffect::SpawnPulse(GetWorld(), Location, Radius, Color);
}

FVector AGridfallCombatant::GetAimPoint() const
{
	return GetActorLocation() + FVector(0.f, 0.f, BodyCenterHeight);
}

void AGridfallCombatant::SetBodyShape(bool bCylinder, const FVector& Size, float BaseHeight)
{
	Body->SetStaticMesh(bCylinder ? CylinderMesh : CubeMesh);
	Body->SetRelativeScale3D(Size / CombatantShapeSize);
	Body->SetRelativeLocation(FVector(0.f, 0.f, BaseHeight + Size.Z * 0.5f));

	BodySize = Size;
	BodyBaseHeight = BaseHeight;
	BodyCenterHeight = BaseHeight + Size.Z * 0.5f;
	BodyTopHeight = BaseHeight + Size.Z;
	CollisionRadius = FMath::Max(Size.X, Size.Y) * 0.5f;
	BarWidth = FMath::Clamp(FMath::Max(Size.X, Size.Y) * 1.2f, 100.f, 800.f);

	UpdateBars();
}

void AGridfallCombatant::StartHitFlash(const FLinearColor& InFlashColor)
{
	FlashColor = InFlashColor;
	FlashTimeLeft = FlashSeconds;
}

void AGridfallCombatant::RefreshColors()
{
	if (!ShapeMaterial)
	{
		return;
	}

	auto MakeMaterial = [this](UStaticMeshComponent* Mesh, const FLinearColor& Color)
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Material->SetVectorParameterValue(TEXT("Color"), Color);
		Mesh->SetMaterial(0, Material);
		return Material;
	};

	if (!BodyMaterial)
	{
		BodyMaterial = MakeMaterial(Body, FLinearColor::White);
		MakeMaterial(BarBack, FLinearColor(0.02f, 0.02f, 0.02f));
		HealthBarMaterial = MakeMaterial(HealthBar, FLinearColor(0.1f, 1.f, 0.2f));
		MakeMaterial(ArmorBar, FLinearColor(0.55f, 0.55f, 0.6f));
		MakeMaterial(ShieldBar, FLinearColor(0.2f, 0.75f, 1.f));
	}

	const FLinearColor BodyColor = IsAlive() ? GridfallTeams::GetTeamColor(Team) : FLinearColor(0.05f, 0.05f, 0.05f);
	BodyMaterial->SetVectorParameterValue(TEXT("Color"), BodyColor);
	UpdateBars();
}

void AGridfallCombatant::UpdateBars()
{
	// Rows from top to bottom: shield, armor, health. Rows with no max are hidden.
	const bool bShowShield = MaxShield > 0.f;
	const bool bShowArmor = MaxArmor > 0.f;
	const int32 Rows = 1 + (bShowShield ? 1 : 0) + (bShowArmor ? 1 : 0);
	const float BaseZ = BodyTopHeight + BarGap;
	const bool bVisible = IsAlive();

	// Bars are flat plates: width along world X (left-right on screen), rows
	// stacked along -Y, which is up the screen from the overhead camera.
	auto PlaceRow = [this, BaseZ](UStaticMeshComponent* Bar, int32 Row, float Fraction, float Thickness)
	{
		const float Width = FMath::Max(BarWidth * FMath::Clamp(Fraction, 0.f, 1.f), 1.f);
		Bar->SetRelativeLocation(FVector(-(BarWidth - Width) * 0.5f, -Row * BarRowHeight, BaseZ + 4.f));
		Bar->SetRelativeScale3D(FVector(Width, BarRowHeight - 6.f, Thickness) / CombatantShapeSize);
		Bar->SetVisibility(Fraction > 0.f);
	};

	BarBack->SetRelativeLocation(FVector(0.f, -(Rows - 1) * BarRowHeight * 0.5f, BaseZ));
	BarBack->SetRelativeScale3D(FVector(BarWidth + 8.f, Rows * BarRowHeight + 2.f, BarThickness) / CombatantShapeSize);
	BarBack->SetVisibility(bVisible);

	int32 Row = 0;
	PlaceRow(HealthBar, Row++, bVisible ? GetHealthFraction() : 0.f, BarThickness + 2.f);
	if (bShowArmor)
	{
		PlaceRow(ArmorBar, Row++, bVisible ? Armor / MaxArmor : 0.f, BarThickness + 2.f);
	}
	else
	{
		ArmorBar->SetVisibility(false);
	}
	if (bShowShield)
	{
		PlaceRow(ShieldBar, Row++, bVisible ? Shield / MaxShield : 0.f, BarThickness + 2.f);
	}
	else
	{
		ShieldBar->SetVisibility(false);
	}

	if (HealthBarMaterial)
	{
		const FLinearColor FillColor = FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.1f, 0.05f), FLinearColor(0.1f, 1.f, 0.2f), GetHealthFraction());
		HealthBarMaterial->SetVectorParameterValue(TEXT("Color"), FillColor);
	}
}

void AGridfallCombatant::OnRep_Team()
{
	if (HasActorBegunPlay())
	{
		RefreshColors();
	}
}

void AGridfallCombatant::OnRep_Health(float OldHealth)
{
	if (Health < OldHealth)
	{
		StartHitFlash(FLinearColor::White);
	}
	UpdateBars();
	if (HasActorBegunPlay() && !IsAlive())
	{
		RefreshColors();
	}
}

void AGridfallCombatant::OnRep_Shield(float OldShield)
{
	if (Shield < OldShield)
	{
		StartHitFlash(FLinearColor(0.3f, 0.9f, 1.f));
	}
	UpdateBars();
}

void AGridfallCombatant::OnRep_Armor()
{
	UpdateBars();
}

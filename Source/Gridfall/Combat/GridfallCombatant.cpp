#include "Combat/GridfallCombatant.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallSound.h"
#include "Combat/GridfallUnit.h"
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
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = CubeFinder.Object;
	CylinderMesh = CylinderFinder.Object;
	SphereMesh = SphereFinder.Object;
	ShapeMaterial = MaterialFinder.Object;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Body->SetStaticMesh(CubeMesh);
	MakeVisualOnly(Body);

	ModelRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ModelRoot"));
	ModelRoot->SetupAttachment(Root);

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
	if (bModelDirty)
	{
		BuildModel();
	}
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

	// Speed over the ground, smoothed (used by accuracy).
	if (DeltaSeconds > 0.f)
	{
		const FVector Here = GetActorLocation();
		const float Instant = bHasLastTickLocation ? FVector::Dist2D(Here, LastTickLocation) / DeltaSeconds : 0.f;
		MeasuredSpeed = FMath::FInterpTo(MeasuredSpeed, Instant, DeltaSeconds, 10.f);
		LastTickLocation = Here;
		bHasLastTickLocation = true;
	}

	// Shield recharge (server).
	if (HasAuthority() && IsAlive() && Shield < MaxShield &&
		GetWorld()->GetTimeSeconds() - LastDamageTime > GridfallContent::ShieldRegenDelay)
	{
		Shield = FMath::Min(MaxShield, Shield + MaxShield * GridfallContent::ShieldRegenPerSecond * DeltaSeconds);
		UpdateBars();
	}

	// Hit flash (everyone). The last step lands exactly on the base colors.
	if (FlashTimeLeft > 0.f)
	{
		FlashTimeLeft -= DeltaSeconds;
		const float Strength = FMath::Clamp(FlashTimeLeft / FlashSeconds, 0.f, 1.f);
		if (BodyMaterial)
		{
			const FLinearColor Base = IsAlive() ? GridfallTeams::GetTeamColor(Team) : FLinearColor(0.05f, 0.05f, 0.05f);
			BodyMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor::LerpUsingHSV(Base, FlashColor, Strength));
		}
		ApplyModelColors(Strength);
	}

	if (bModelDirty)
	{
		BuildModel();
	}
	TickModel(DeltaSeconds);
}

void AGridfallCombatant::ReceiveCombatDamage(float Amount, AActor* DamageInstigator)
{
	if (!HasAuthority() || !IsAlive() || Amount <= 0.f)
	{
		return;
	}

	LastDamageTime = GetWorld()->GetTimeSeconds();
	if (const AGridfallCombatant* Source = Cast<AGridfallCombatant>(DamageInstigator))
	{
		LastAttackerTeam = Source->GetTeam();
	}
	float Remaining = ModifyIncomingDamage(Amount);

	const float HealthBefore = Health;
	float DamageDone = 0.f;

	// 1. Shield.
	const bool bHitShield = Shield > 0.f;
	if (bHitShield)
	{
		const float Absorbed = FMath::Min(Shield, Remaining);
		Shield -= Absorbed;
		Remaining -= Absorbed;
		DamageDone += Absorbed;
	}

	// 2. Armor, then 3. health.
	if (Remaining > 0.f)
	{
		float HealthDamage = Remaining;
		if (Armor > 0.f)
		{
			// Armor blocks up to its value. Whatever gets past it also strips the same amount of
			// armor off for good: 12 damage into 9 armor = 3 health and 3 armor lost.
			const float MinFraction = FMath::Clamp(GridfallContent::GetRule(TEXT("MinDamageFraction"), GridfallContent::MinDamageFraction), 0.f, 1.f);
			HealthDamage = FMath::Max(Remaining - Armor, Remaining * MinFraction);
			if (Remaining > Armor)
			{
				const float StripFactor = FMath::Max(0.f, GridfallContent::GetRule(TEXT("ArmorStripFactor"), GridfallContent::ArmorStripFactor));
				Armor = FMath::Max(0.f, Armor - (Remaining - Armor) * StripFactor);
			}

			// Marked: armor that blocks damage gets worn away.
			if (IsMarked() && MarkPerBlocked > 0.f)
			{
				MarkBlockedSoFar += Remaining - HealthDamage;
				while (MarkBlockedSoFar >= MarkPerBlocked && Armor > 0.f)
				{
					MarkBlockedSoFar -= MarkPerBlocked;
					Armor = FMath::Max(0.f, Armor - MarkArmorLoss);
				}
			}
		}
		Health = FMath::Max(0.f, Health - HealthDamage);
		DamageDone += HealthBefore - Health;
	}

	if (AGridfallCombatant* Attacker = Cast<AGridfallCombatant>(DamageInstigator))
	{
		if (Attacker != this && DamageDone > 0.f)
		{
			Attacker->AwardExperience(DamageDone);
		}
	}
	if (DamageDone > 0.f)
	{
		if (AGridfallGameMode* StatsMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>())
		{
			StatsMode->RecordDamage(DamageInstigator, this, DamageDone, !IsAlive());
		}
	}

	StartHitFlash(Remaining > 0.f ? FLinearColor::White : FLinearColor(0.3f, 0.9f, 1.f));
	UpdateBars();
	UpdateArmorPlates(true);

	if (!IsAlive())
	{
		RefreshColors();
		OnDeath();
	}
}

float AGridfallCombatant::ReceiveHealing(float Amount, AActor* HealInstigator)
{
	if (!HasAuthority() || !IsAlive() || Amount <= 0.f)
	{
		return 0.f;
	}
	const float Before = Health;
	Health = FMath::Min(MaxHealth, Health + Amount);
	UpdateBars();

	const float Healed = Health - Before;
	AGridfallCombatant* Healer = Cast<AGridfallCombatant>(HealInstigator);
	if (Healer && Healer != this && Healed > 0.f)
	{
		Healer->AwardExperience(Healed);
	}
	return Healed;
}

float AGridfallCombatant::DrainShield(float Amount)
{
	if (!HasAuthority() || !IsAlive() || Amount <= 0.f || Shield <= 0.f)
	{
		return 0.f;
	}
	const float Removed = FMath::Min(Shield, Amount);
	Shield -= Removed;
	// Counts as being hit, so the shield waits before it starts recharging.
	LastDamageTime = GetWorld()->GetTimeSeconds();
	UpdateBars();
	return Removed;
}

void AGridfallCombatant::SetMaxHealthKeepFraction(float NewMaxHealth)
{
	const float Fraction = GetHealthFraction();
	MaxHealth = FMath::Max(1.f, NewMaxHealth);
	Health = MaxHealth * Fraction;
	UpdateBars();
}

float AGridfallCombatant::RestoreShield(float Fraction)
{
	if (!HasAuthority() || !IsAlive() || MaxShield <= 0.f)
	{
		return 0.f;
	}
	const float Before = Shield;
	Shield = FMath::Min(MaxShield, Shield + MaxShield * Fraction);
	UpdateBars();
	return Shield - Before;
}

void AGridfallCombatant::AddMaxArmorAndShield(float ArmorDelta, float ShieldDelta)
{
	if (!HasAuthority())
	{
		return;
	}
	MaxArmor = FMath::Max(0.f, MaxArmor + ArmorDelta);
	Armor = FMath::Clamp(Armor + ArmorDelta, 0.f, MaxArmor);
	MaxShield = FMath::Max(0.f, MaxShield + ShieldDelta);
	Shield = FMath::Clamp(Shield + ShieldDelta, 0.f, MaxShield);
	UpdateBars();
	UpdateArmorPlates(false);
}

void AGridfallCombatant::AddTemporaryShield(float Amount, float Duration)
{
	if (!HasAuthority() || !IsAlive() || Amount <= 0.f)
	{
		return;
	}
	// Playing it again tops it up and restarts the timer rather than stacking forever.
	const float Added = FMath::Max(0.f, Amount - TemporaryShield);
	TemporaryShield += Added;
	MaxShield += Added;
	Shield = FMath::Min(MaxShield, Shield + Amount);
	TemporaryShieldEndTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.1f, Duration);
	UpdateBars();
}

void AGridfallCombatant::AddTemporaryArmor(float Amount, float Duration)
{
	if (!HasAuthority() || !IsAlive() || Amount <= 0.f)
	{
		return;
	}
	const float Added = FMath::Max(0.f, Amount - TemporaryArmor);
	TemporaryArmor += Added;
	MaxArmor += Added;
	Armor = FMath::Min(MaxArmor, Armor + Amount);
	TemporaryArmorEndTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.1f, Duration);
	UpdateBars();
	UpdateArmorPlates(false);
}

void AGridfallCombatant::TickTemporaryDefenses()
{
	if (!HasAuthority())
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (TemporaryShield > 0.f && Now >= TemporaryShieldEndTime)
	{
		MaxShield = FMath::Max(0.f, MaxShield - TemporaryShield);
		Shield = FMath::Min(Shield, MaxShield);
		TemporaryShield = 0.f;
		UpdateBars();
	}
	if (TemporaryArmor > 0.f && Now >= TemporaryArmorEndTime)
	{
		MaxArmor = FMath::Max(0.f, MaxArmor - TemporaryArmor);
		Armor = FMath::Min(Armor, MaxArmor);
		TemporaryArmor = 0.f;
		UpdateBars();
		UpdateArmorPlates(false);
	}
}

void AGridfallCombatant::ApplyMark(float Duration, float ArmorLoss, float PerBlocked)
{
	if (!HasAuthority() || !IsAlive())
	{
		return;
	}
	MarkEndTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.1f, Duration);
	MarkArmorLoss = FMath::Max(0.f, ArmorLoss);
	MarkPerBlocked = FMath::Max(1.f, PerBlocked);
	MarkBlockedSoFar = 0.f;
}

bool AGridfallCombatant::IsMarked() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < MarkEndTime;
}

void AGridfallCombatant::OnDeath()
{
	MulticastShowDeath();
	Destroy();
}

void AGridfallCombatant::MulticastShowDeath_Implementation()
{
	GridfallSound::PlayAt(this, GetActorLocation(), { (IsA<AGridfallUnit>() ? TEXT("Death") : TEXT("BuildingDestroyed")) });
	// Imported models with a death animation leave a body that plays it.
	if (USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(VisualMesh))
	{
		if (UAnimSequence* Death = GetVisualAnimation(4))
		{
			TArray<UMaterialInterface*> CorpseMaterials;
			for (int32 Slot = 0; Slot < Skeletal->GetNumMaterials(); ++Slot)
			{
				CorpseMaterials.Add(Skeletal->GetMaterial(Slot)); // keeps the team-colored neon
			}
			AGridfallEffect::SpawnCorpse(GetWorld(), Skeletal->GetComponentTransform(), Skeletal->GetSkeletalMeshAsset(), Death, 4.f, CorpseMaterials);
			AGridfallEffect::SpawnExplosion(GetWorld(), GetAimPoint(), FMath::Max(BodySize.X, BodySize.Y) * 0.5f, FLinearColor(1.f, 0.55f, 0.15f));
			return;
		}
	}
	AGridfallEffect::SpawnExplosion(GetWorld(), GetAimPoint(), FMath::Max(BodySize.X, BodySize.Y) * 0.9f, FLinearColor(1.f, 0.55f, 0.15f));
	AGridfallEffect::SpawnWreckage(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, BodyBaseHeight), BodySize,
		GridfallTeams::GetTeamColor(Team) * 0.4f, bIsFlying);
}

void AGridfallCombatant::MulticastFireProjectile_Implementation(const FGridfallShot& Shot)
{
	NotifyFired(Shot.To, Shot.bAbility);
	GridfallSound::PlayFire(this, Shot.From, Shot.bAbility, Shot.SplashRadius > 0.f, false);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AGridfallProjectile* Projectile = GetWorld()->SpawnActor<AGridfallProjectile>(AGridfallProjectile::StaticClass(), FTransform(Shot.From), Params))
	{
		Projectile->Launch(Shot);
	}
}

void AGridfallCombatant::MulticastShowBeam_Implementation(FVector_NetQuantize From, FVector_NetQuantize To, FLinearColor Color, float Width)
{
	NotifyFired(To);
	GridfallSound::PlayFire(this, From, false, false, true);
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
	ApplyModelColors(0.f);
	UpdateBars();
}

void AGridfallCombatant::UpdateBars()
{
	// Rows from top to bottom: shield, armor, health. Rows with no max are hidden.
	const bool bShowShield = MaxShield > 0.f;
	const bool bShowArmor = MaxArmor > 0.f;
	const int32 Rows = 1 + (bShowShield ? 1 : 0) + (bShowArmor ? 1 : 0);
	const float BaseZ = BodyTopHeight + BarGap;
	// Combat.csv HealthBars 3 = these 3D plates; anything else uses the HUD's screen bars instead.
	const bool bVisible = IsAlive() && FMath::RoundToInt(GridfallContent::GetRule(TEXT("HealthBars"), 1.f)) == 3;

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
	if (!bVisible)
	{
		HealthBar->SetVisibility(false);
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
	UpdateArmorPlates(true);
}

// ----------------------------------------------------------------------
// Code-built models
// ----------------------------------------------------------------------

namespace
{
	constexpr float ModelTurnRate = 540.f;   // degrees per second
	constexpr float AimHoldSeconds = 0.8f;
	constexpr float RecoilRecoverRate = 4.f; // 1 / seconds
	constexpr float PunchAngle = 75.f;
	constexpr float MaxStepPerFrame = 400.f; // bigger jumps are teleports, not walking
	const FLinearColor Gunmetal(0.32f, 0.33f, 0.36f);
	const FLinearColor DarkMetal(0.04f, 0.04f, 0.045f);
	const FLinearColor MedicGreen(0.2f, 1.f, 0.35f);
	const FLinearColor DeadColor(0.03f, 0.03f, 0.03f);

	/** The shared metal/glow material made by Tools/CreateAssets.py, or null if it hasn't been created yet. */
	UMaterialInterface* FindSurfaceMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> Cached;
		static bool bLookedUp = false;
		if (!bLookedUp || !Cached.IsValid())
		{
			bLookedUp = true;
			Cached = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gridfall/Generated/M_GridfallSurface.M_GridfallSurface"),
				nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		return Cached.Get();
	}
}

void AGridfallCombatant::SetModel(const FGridfallModel& InModel, const FGridfallVisual* InVisual)
{
	bUseVisual = InVisual && InVisual->HasMesh();
	if (bUseVisual)
	{
		Visual = *InVisual;
	}
	if (!InModel.IsValid() && !bUseVisual)
	{
		return;
	}
	Model = InModel;
	bModelDirty = true;
	Body->SetVisibility(false);
	if (HasActorBegunPlay())
	{
		BuildModel();
	}
}

void AGridfallCombatant::SetModelScale(const FVector& Scale)
{
	ModelScale = Scale;
	ModelRoot->SetRelativeScale3D(ModelScale);
}

void AGridfallCombatant::DestroyModel()
{
	for (USceneComponent* Component : ModelComponents)
	{
		if (Component)
		{
			Component->DestroyComponent();
		}
	}
	ModelComponents.Reset();
	if (VisualMesh)
	{
		VisualMesh->DestroyComponent();
		VisualMesh = nullptr;
	}
	for (UStaticMeshComponent* Part : TeamRingParts)
	{
		if (Part)
		{
			Part->DestroyComponent();
		}
	}
	TeamRingParts.Reset();
	VisualAnimState = 0;
	AnimatedParts.Reset();
	ArmorPlateParts.Reset();
	bHasModel = false;
}

void AGridfallCombatant::BuildModel()
{
	bModelDirty = false;
	DestroyModel();

	// One material per slot, shared by every part that uses it.
	if (ModelMaterials.Num() == 0)
	{
		UMaterialInterface* Surface = FindSurfaceMaterial();
		bSurfaceMaterial = Surface != nullptr;
		UMaterialInterface* Base = Surface ? Surface : ShapeMaterial.Get();
		if (!Base)
		{
			return;
		}
		for (int32 Slot = 0; Slot < static_cast<int32>(EGridfallPartMaterial::Count); ++Slot)
		{
			ModelMaterials.Add(UMaterialInstanceDynamic::Create(Base, this));
		}
	}

	// An imported model replaces the code-built one. If it fails to load, fall back.
	if (bUseVisual && BuildVisualMesh())
	{
		bHasModel = true;
		Body->SetVisibility(false);
		ModelRoot->SetRelativeScale3D(ModelScale);
		ApplyModelColors(0.f);
		ArmorChunksLeft = MaxArmor > 0.f ? FMath::CeilToInt(Armor / MaxArmor * 4.f - 0.001f) : 0;
		TickModel(0.f);
		return;
	}

	ModelComponents.SetNum(Model.Parts.Num());
	for (int32 Index = 0; Index < Model.Parts.Num(); ++Index)
	{
		const FGridfallPart& Part = Model.Parts[Index];
		USceneComponent* Parent = ModelRoot;
		if (ModelComponents.IsValidIndex(Part.Parent) && Part.Parent < Index && ModelComponents[Part.Parent])
		{
			Parent = ModelComponents[Part.Parent];
		}

		USceneComponent* Component = nullptr;
		if (Part.Shape == EGridfallPartShape::None)
		{
			Component = NewObject<USceneComponent>(this);
		}
		else
		{
			UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
			UStaticMesh* Shape = CubeMesh;
			if (Part.Shape == EGridfallPartShape::Cylinder)
			{
				Shape = CylinderMesh;
			}
			else if (Part.Shape == EGridfallPartShape::Sphere)
			{
				Shape = SphereMesh;
			}
			Mesh->SetStaticMesh(Shape);
			MakeVisualOnly(Mesh);
			Mesh->SetMaterial(0, ModelMaterials[static_cast<int32>(Part.Material)]);
			Mesh->SetRelativeScale3D(Part.Size / CombatantShapeSize);
			Component = Mesh;
		}

		Component->SetMobility(EComponentMobility::Movable);
		Component->SetupAttachment(Parent);
		Component->SetRelativeLocationAndRotation(Part.Location, Part.Rotation);
		Component->RegisterComponent();
		ModelComponents[Index] = Component;

		if (Part.Anim != EGridfallPartAnim::None)
		{
			AnimatedParts.Add(Index);
		}
		if (Part.bArmorPlate)
		{
			ArmorPlateParts.Add(Index);
		}
	}

	bHasModel = true;
	Body->SetVisibility(false);
	ModelRoot->SetRelativeScale3D(ModelScale);
	ApplyModelColors(0.f);
	UpdateArmorPlates(false);
	TickModel(0.f);
}

FLinearColor AGridfallCombatant::GetModelColor(EGridfallPartMaterial Slot) const
{
	const FLinearColor TeamColor = GridfallTeams::GetTeamColor(Team);
	switch (Slot)
	{
	case EGridfallPartMaterial::Hull:   return FLinearColor::LerpUsingHSV(Gunmetal, TeamColor * 0.3f, 0.15f);
	case EGridfallPartMaterial::Dark:   return DarkMetal;
	case EGridfallPartMaterial::Glow:   return TeamColor;
	case EGridfallPartMaterial::Armor:  return TeamColor * 0.55f;
	case EGridfallPartMaterial::Accent: return MedicGreen;
	default:                            return FLinearColor::White;
	}
}

void AGridfallCombatant::ApplyVisualTeamGlow()
{
	// Covers the usual names: glTF/Meshy imports (EmissiveFactor, BaseColorFactor) and hand-made materials.
	const FLinearColor TeamColor = IsAlive() ? GridfallTeams::GetTeamColor(Team) : FLinearColor::Black;
	const FLinearColor GlowColor = TeamColor * Visual.GlowStrength;
	for (UMaterialInstanceDynamic* Material : VisualGlowMaterials)
	{
		if (!Material)
		{
			continue;
		}
		Material->SetVectorParameterValue(TEXT("EmissiveFactor"), GlowColor);
		Material->SetVectorParameterValue(TEXT("EmissiveColor"), GlowColor);
		Material->SetVectorParameterValue(TEXT("Emissive"), GlowColor);
		Material->SetVectorParameterValue(TEXT("GlowColor"), GlowColor);
		Material->SetVectorParameterValue(TEXT("TeamColor"), TeamColor);
		Material->SetVectorParameterValue(TEXT("BaseColorFactor"), FMath::Lerp(TeamColor, FLinearColor::White, 0.2f));
	}
}

void AGridfallCombatant::ApplyModelColors(float FlashStrength)
{
	ApplyVisualTeamGlow();
	if (ModelMaterials.Num() < static_cast<int32>(EGridfallPartMaterial::Count))
	{
		return;
	}

	const bool bAlive = IsAlive();
	for (int32 Slot = 0; Slot < ModelMaterials.Num(); ++Slot)
	{
		UMaterialInstanceDynamic* Material = ModelMaterials[Slot];
		if (!Material)
		{
			continue;
		}

		const EGridfallPartMaterial Kind = static_cast<EGridfallPartMaterial>(Slot);
		const bool bGlows = Kind == EGridfallPartMaterial::Glow || Kind == EGridfallPartMaterial::Accent;
		FLinearColor Color = bAlive ? GetModelColor(Kind) : DeadColor;

		// Only the metal flashes when hit; glows stay readable.
		if (FlashStrength > 0.f && (Kind == EGridfallPartMaterial::Hull || Kind == EGridfallPartMaterial::Armor))
		{
			Color = FLinearColor::LerpUsingHSV(Color, FlashColor, FlashStrength);
		}

		if (bSurfaceMaterial)
		{
			// Glowing parts use a dim base color plus emissive light.
			Material->SetVectorParameterValue(TEXT("Color"), bGlows ? Color * 0.2f : Color);
			Material->SetVectorParameterValue(TEXT("Emissive"), bGlows && bAlive ? Color : FLinearColor::Black);
			Material->SetScalarParameterValue(TEXT("EmissiveStrength"), bGlows && bAlive ? 6.f : 0.f);
			Material->SetScalarParameterValue(TEXT("Metallic"), bGlows ? 0.f : (Kind == EGridfallPartMaterial::Dark ? 0.6f : 0.9f));
			Material->SetScalarParameterValue(TEXT("Roughness"), bGlows ? 0.5f : (Kind == EGridfallPartMaterial::Dark ? 0.55f : 0.35f));
		}
		else
		{
			Material->SetVectorParameterValue(TEXT("Color"), Color);
		}
	}
}

void AGridfallCombatant::UpdateArmorPlates(bool bAnimateLoss)
{
	// Imported models have no separate plates: throw off chunks of armor instead.
	if (bHasModel && VisualMesh && IsAlive())
	{
		const int32 ChunksWanted = MaxArmor > 0.f ? FMath::Clamp(FMath::CeilToInt(Armor / MaxArmor * 4.f - 0.001f), 0, 4) : 0;
		for (; ArmorChunksLeft > ChunksWanted; --ArmorChunksLeft)
		{
			if (bAnimateLoss)
			{
				const FVector Outward = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal();
				const FVector Where = GetActorLocation() + Outward * CollisionRadius * 0.6f + FVector(0.f, 0.f, BodyCenterHeight);
				AGridfallEffect::SpawnDebris(GetWorld(), Where, FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f),
					BodySize * FVector(0.35f, 0.35f, 0.12f), GetModelColor(EGridfallPartMaterial::Armor), Outward);
			}
		}
		return;
	}

	if (!bHasModel || ArmorPlateParts.Num() == 0 || !IsAlive())
	{
		return;
	}

	// One plate per slice of armor. Plates come off from the end of the list.
	const int32 PlateCount = ArmorPlateParts.Num();
	const int32 PlatesWanted = MaxArmor > 0.f
		? FMath::Clamp(FMath::CeilToInt(Armor / MaxArmor * PlateCount - 0.001f), 0, PlateCount)
		: 0;

	for (int32 Index = 0; Index < PlateCount; ++Index)
	{
		USceneComponent* Plate = ModelComponents.IsValidIndex(ArmorPlateParts[Index]) ? ModelComponents[ArmorPlateParts[Index]].Get() : nullptr;
		if (!Plate)
		{
			continue;
		}
		const bool bShow = Index < PlatesWanted;
		if (!bShow && Plate->IsVisible() && bAnimateLoss)
		{
			// Blow the plate off as a tumbling piece.
			const FVector Outward = (Plate->GetComponentLocation() - GetActorLocation()).GetSafeNormal2D();
			AGridfallEffect::SpawnDebris(GetWorld(), Plate->GetComponentLocation(), Plate->GetComponentRotation(),
				Plate->GetComponentScale() * CombatantShapeSize, GetModelColor(EGridfallPartMaterial::Armor), Outward);
		}
		Plate->SetVisibility(bShow);
	}
}

void AGridfallCombatant::NotifyFired(const FVector& TargetLocation, bool bAbility)
{
	FVector ToTarget = TargetLocation - GetActorLocation();
	ToTarget.Z = 0.f;
	if (!ToTarget.IsNearlyZero())
	{
		AimYaw = ToTarget.Rotation().Yaw;
		if (bTurnsToMove)
		{
			DesiredYaw = AimYaw;
		}
	}
	AimHoldTime = AimHoldSeconds;
	RecoilAlpha = 1.f;
	bPunchLeft = !bPunchLeft;

	// Imported models: 3 = attack animation, 5 = ability animation (see AnimAttack/AnimAbility below).
	const uint8 FiringState = (bAbility && bUseVisual && !Visual.AbilityAnimation.IsNull()) ? 5 : 3;
	if (UAnimSequence* Firing = GetVisualAnimation(FiringState))
	{
		// Rapid fire doesn't restart the animation every shot; an ability shot always plays its own.
		const bool bAlreadyPlaying = AttackAnimTimeLeft > 0.f && (FiringAnimState == 5 || FiringAnimState == FiringState);
		if (!bAlreadyPlaying)
		{
			FiringAnimState = FiringState;
			AttackAnimTimeLeft = FMath::Min(Firing->GetPlayLength(), 1.5f);
			VisualAnimState = 0; // forces the restart
		}
	}
}

void AGridfallCombatant::TickModel(float DeltaSeconds)
{
	if (!bHasModel)
	{
		return;
	}

	ModelTime += DeltaSeconds;

	// Face the enemy side at first: Team A's base is at the bottom (+Y) and faces north (-Y).
	if (!bFacingSet && Team != EGridfallTeam::None)
	{
		FacingYaw = DesiredYaw = AimYaw = (Team == EGridfallTeam::A) ? -90.f : 90.f;
		bFacingSet = true;
	}

	// How far did we walk this frame?
	const FVector Location = GetActorLocation();
	float Moved = 0.f;
	if (bHasLastLocation)
	{
		FVector Delta = Location - LastModelLocation;
		Delta.Z = 0.f;
		Moved = Delta.Size();
		if (Moved > MaxStepPerFrame)
		{
			Moved = 0.f;
		}
		else if (bTurnsToMove && AimHoldTime <= 0.f && DeltaSeconds > 0.f && Moved / DeltaSeconds > 30.f)
		{
			DesiredYaw = Delta.Rotation().Yaw;
		}
	}
	LastModelLocation = Location;
	bHasLastLocation = true;

	const float Speed = DeltaSeconds > 0.f ? Moved / DeltaSeconds : 0.f;
	CurrentSpeed = FMath::FInterpTo(CurrentSpeed, Speed, DeltaSeconds, 8.f);
	WalkAmount = FMath::FInterpTo(WalkAmount, FMath::Clamp(Speed / 150.f, 0.f, 1.f), DeltaSeconds, 8.f);
	WalkPhase = FMath::Fmod(WalkPhase + Moved / FMath::Max(Model.StrideLength, 1.f) * UE_TWO_PI, UE_TWO_PI);
	AimHoldTime -= DeltaSeconds;
	RecoilAlpha = FMath::Max(0.f, RecoilAlpha - DeltaSeconds * RecoilRecoverRate);

	if (bTurnsToMove)
	{
		FacingYaw = FMath::FixedTurn(FacingYaw, DesiredYaw, ModelTurnRate * DeltaSeconds);
	}
	TurretYaw = FMath::FixedTurn(TurretYaw, FRotator::NormalizeAxis(AimYaw - FacingYaw), 300.f * DeltaSeconds);

	const float Bob = Model.bHover && IsAlive()
		? FMath::Sin(ModelTime * 2.6f + (GetUniqueID() % 97) * 0.37f) * Model.BobHeight
		: 0.f;
	ModelRoot->SetRelativeLocationAndRotation(FVector(0.f, 0.f, BodyBaseHeight + Bob), FRotator(0.f, FacingYaw, 0.f));

	if (!IsAlive())
	{
		return; // wrecks don't move
	}

	if (VisualMesh)
	{
		TickVisualAnimation(DeltaSeconds);
		return;
	}

	// Off screen: skip the limb animation (it's many component moves per unit in a big fight).
	if (GetNetMode() != NM_DedicatedServer && !WasRecentlyRendered(0.25f))
	{
		return;
	}

	// Positive pitch swings a hanging limb forward.
	const float Swing = FMath::Sin(WalkPhase) * WalkAmount;
	for (const int32 Index : AnimatedParts)
	{
		USceneComponent* Component = ModelComponents.IsValidIndex(Index) ? ModelComponents[Index].Get() : nullptr;
		if (!Component)
		{
			continue;
		}

		const FGridfallPart& Part = Model.Parts[Index];
		FVector PartLocation = Part.Location;
		FRotator PartRotation = Part.Rotation;
		switch (Part.Anim)
		{
		case EGridfallPartAnim::LegLeft:   PartRotation.Pitch += Swing * Part.Rate; break;
		case EGridfallPartAnim::LegRight:  PartRotation.Pitch -= Swing * Part.Rate; break;
		case EGridfallPartAnim::ArmLeft:   PartRotation.Pitch -= Swing * Part.Rate; break;
		case EGridfallPartAnim::ArmRight:  PartRotation.Pitch += Swing * Part.Rate; break;
		case EGridfallPartAnim::FistLeft:  PartRotation.Pitch += -Swing * Part.Rate + (bPunchLeft ? RecoilAlpha * PunchAngle : 0.f); break;
		case EGridfallPartAnim::FistRight: PartRotation.Pitch += Swing * Part.Rate + (!bPunchLeft ? RecoilAlpha * PunchAngle : 0.f); break;
		case EGridfallPartAnim::Spin:      PartRotation.Yaw += FMath::Fmod(ModelTime * Part.Rate, 360.f); break;
		case EGridfallPartAnim::Turret:    PartRotation.Yaw += TurretYaw; break;
		case EGridfallPartAnim::Recoil:    PartLocation.X -= RecoilAlpha * Part.Rate; break;
		default: break;
		}
		Component->SetRelativeLocationAndRotation(PartLocation, PartRotation);
	}
}

// ----------------------------------------------------------------------
// Imported models (Project Settings > Gridfall Visuals)
// ----------------------------------------------------------------------

namespace
{
	// Animation states for imported models.
	constexpr uint8 AnimNone = 0;
	constexpr uint8 AnimIdle = 1;
	constexpr uint8 AnimWalk = 2;
	constexpr uint8 AnimAttack = 3;
	constexpr uint8 AnimDeath = 4;
	constexpr uint8 AnimAbility = 5;
}

bool AGridfallCombatant::BuildVisualMesh()
{
	USkeletalMesh* SkeletalAsset = Visual.SkeletalMesh.LoadSynchronous();
	UStaticMesh* StaticAsset = SkeletalAsset ? nullptr : Visual.StaticMesh.LoadSynchronous();
	if (!SkeletalAsset && !StaticAsset)
	{
		return false;
	}

	UMeshComponent* Mesh = nullptr;
	if (SkeletalAsset)
	{
		USkeletalMeshComponent* Skeletal = NewObject<USkeletalMeshComponent>(this);
		Skeletal->SetSkeletalMeshAsset(SkeletalAsset);
		Skeletal->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		// Big fights: only animate what's on screen, and animate far-away models less often.
		Skeletal->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		Skeletal->bEnableUpdateRateOptimizations = true;
		Mesh = Skeletal;
	}
	else
	{
		UStaticMeshComponent* Static = NewObject<UStaticMeshComponent>(this);
		Static->SetStaticMesh(StaticAsset);
		Mesh = Static;
	}

	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetupAttachment(ModelRoot);
	// Fit Height: resize to the unit's height and stand the model's feet on the ground.
	float FinalScale = Visual.Scale;
	FVector FinalOffset = Visual.Offset;
	if (Visual.FitHeight > 0.f)
	{
		const FBoxSphereBounds MeshBounds = SkeletalAsset ? SkeletalAsset->GetBounds() : StaticAsset->GetBounds();
		const float MeshHeight = MeshBounds.BoxExtent.Z * 2.f;
		if (MeshHeight > 1.f)
		{
			FinalScale = Visual.FitHeight / MeshHeight * Visual.Scale;
			const float MeshBottom = MeshBounds.Origin.Z - MeshBounds.BoxExtent.Z;
			FinalOffset.Z -= MeshBottom * FinalScale;
		}
	}
	Mesh->SetRelativeLocationAndRotation(FinalOffset, FRotator(0.f, Visual.YawOffset, 0.f));
	Mesh->SetRelativeScale3D(FVector(FinalScale));
	Mesh->RegisterComponent();
	VisualMesh = Mesh;

	// Neon parts glow in the team color: swap those materials for adjustable copies.
	VisualGlowMaterials.Reset();
	TArray<FString> GlowWords;
	(Visual.TeamMaterials.IsEmpty() ? FString(TEXT("Glow,Neon,Team,Emissive")) : Visual.TeamMaterials).ParseIntoArray(GlowWords, TEXT(","), true);
	for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* SlotMaterial = Mesh->GetMaterial(Slot);
		if (!SlotMaterial)
		{
			continue;
		}
		const FString MaterialName = SlotMaterial->GetName();
		const bool bIsGlow = GlowWords.ContainsByPredicate([&MaterialName](const FString& Word)
		{
			return MaterialName.Contains(Word.TrimStartAndEnd());
		});
		if (bIsGlow)
		{
			UMaterialInstanceDynamic* GlowMaterial = UMaterialInstanceDynamic::Create(SlotMaterial, this);
			Mesh->SetMaterial(Slot, GlowMaterial);
			VisualGlowMaterials.Add(GlowMaterial);
		}
	}
	ApplyVisualTeamGlow();

	// Team ring: a glowing disc with a dark middle, flat on the ground.
	if (Visual.bShowTeamRing && ModelMaterials.Num() == static_cast<int32>(EGridfallPartMaterial::Count))
	{
		const float Diameter = FMath::Max(CollisionRadius * 2.4f, 80.f);
		auto AddDisc = [this](float DiscDiameter, float Z, EGridfallPartMaterial Slot)
		{
			UStaticMeshComponent* Disc = NewObject<UStaticMeshComponent>(this);
			Disc->SetStaticMesh(CylinderMesh);
			MakeVisualOnly(Disc);
			Disc->SetCastShadow(false);
			Disc->SetMobility(EComponentMobility::Movable);
			Disc->SetMaterial(0, ModelMaterials[static_cast<int32>(Slot)]);
			Disc->SetupAttachment(Root);
			Disc->SetRelativeLocation(FVector(0.f, 0.f, Z));
			Disc->SetRelativeScale3D(FVector(DiscDiameter, DiscDiameter, 2.f) / CombatantShapeSize);
			Disc->RegisterComponent();
			TeamRingParts.Add(Disc);
		};
		AddDisc(Diameter, 3.f, EGridfallPartMaterial::Glow);
		AddDisc(Diameter * 0.86f, 4.f, EGridfallPartMaterial::Dark);
	}
	return true;
}

UAnimSequence* AGridfallCombatant::GetVisualAnimation(uint8 State) const
{
	if (!bUseVisual)
	{
		return nullptr;
	}
	switch (State)
	{
	case AnimIdle:   return Visual.IdleAnimation.LoadSynchronous();
	case AnimWalk:   return Visual.WalkAnimation.LoadSynchronous();
	case AnimAttack: return Visual.AttackAnimation.LoadSynchronous();
	case AnimDeath:  return Visual.DeathAnimation.LoadSynchronous();
	case AnimAbility: return Visual.AbilityAnimation.LoadSynchronous();
	default:         return nullptr;
	}
}

void AGridfallCombatant::TickVisualAnimation(float DeltaSeconds)
{
	USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(VisualMesh);
	if (!Skeletal)
	{
		return;
	}

	AttackAnimTimeLeft -= DeltaSeconds;
	uint8 Wanted = AnimIdle;
	if (AttackAnimTimeLeft > 0.f)
	{
		Wanted = FiringAnimState == AnimAbility ? AnimAbility : AnimAttack;
	}
	else if (CurrentSpeed > 40.f && !Visual.WalkAnimation.IsNull())
	{
		Wanted = AnimWalk;
	}

	if (Wanted != VisualAnimState)
	{
		VisualAnimState = Wanted;
		if (UAnimSequence* Animation = GetVisualAnimation(Wanted))
		{
			Skeletal->PlayAnimation(Animation, Wanted != AnimAttack && Wanted != AnimAbility);
		}
	}

	// Match the walk animation to the actual speed so feet don't slide.
	float Rate = 1.f;
	if (VisualAnimState == AnimWalk && Visual.WalkAnimationSpeed > 0.f)
	{
		Rate = FMath::Clamp(CurrentSpeed / Visual.WalkAnimationSpeed, 0.3f, 3.f);
	}
	Skeletal->SetPlayRate(Rate);
}

void AGridfallCombatant::SetFogHidden(bool bHide)
{
	if (!bHide && !bFogHidden)
	{
		return;
	}

	// Uses "hidden in game", which cloaking and health bars never touch, so the two don't fight.
	// Re-applied on every vision update while hidden, because model parts can be built later.
	TArray<UPrimitiveComponent*> Parts;
	GetComponents<UPrimitiveComponent>(Parts);
	for (UPrimitiveComponent* Part : Parts)
	{
		Part->SetHiddenInGame(bHide);
	}
	bFogHidden = bHide;
}

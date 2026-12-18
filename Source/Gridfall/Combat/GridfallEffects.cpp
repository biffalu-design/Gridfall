#include "Combat/GridfallEffects.h"

#include "Combat/GridfallCombatant.h"
#include "Components/SceneComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr float EffectShapeSize = 100.f;

	UStaticMesh* LoadShape(const TCHAR* Path)
	{
		return LoadObject<UStaticMesh>(nullptr, Path);
	}

	UStaticMesh* SphereMesh()   { return LoadShape(TEXT("/Engine/BasicShapes/Sphere.Sphere")); }
	UStaticMesh* CubeShape()    { return LoadShape(TEXT("/Engine/BasicShapes/Cube.Cube")); }
	UStaticMesh* CylinderShape(){ return LoadShape(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")); }

	UMaterialInterface* ShapeMaterial()
	{
		return LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}

	void MakeVisualOnly(UStaticMeshComponent* Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
	}

	FLinearColor StyleColor(const FGridfallShot& Shot)
	{
		const FLinearColor Team = GridfallTeams::GetTeamColor(Shot.Team);
		switch (Shot.Style)
		{
		case EGridfallShotStyle::Grenade: return FLinearColor(0.15f, 0.15f, 0.15f);
		case EGridfallShotStyle::Flak:    return FLinearColor(1.f, 0.8f, 0.3f);
		default:                          return FLinearColor::LerpUsingHSV(Team, FLinearColor::White, 0.5f);
		}
	}
}

// ---------------------------------------------------------------------------
// Splash damage

void GridfallCombat::ApplySplashDamage(UWorld* World, const FVector& Center, float Radius, float Damage,
	EGridfallTeam AttackerTeam, bool bHitAir, bool bHitGround, float Knockback, AActor* DamageInstigator)
{
	if (!World || World->GetNetMode() == NM_Client || Radius <= 0.f)
	{
		return;
	}

	// Collect first: damage can destroy actors, which must not happen mid-iteration.
	TArray<AGridfallCombatant*> Victims;
	for (TActorIterator<AGridfallCombatant> It(World); It; ++It)
	{
		AGridfallCombatant* Other = *It;
		if (!Other->IsAlive() || Other->GetTeam() == AttackerTeam || Other->GetTeam() == EGridfallTeam::None)
		{
			continue;
		}
		if ((Other->IsFlying() && !bHitAir) || (!Other->IsFlying() && !bHitGround))
		{
			continue;
		}
		if (FVector::Dist2D(Other->GetActorLocation(), Center) <= Radius + Other->GetCollisionRadius() * 0.5f)
		{
			Victims.Add(Other);
		}
	}

	for (AGridfallCombatant* Victim : Victims)
	{
		if (Knockback > 0.f)
		{
			FVector Away = Victim->GetActorLocation() - Center;
			Away.Z = 0.f;
			Victim->ApplyKnockback(Away.GetSafeNormal() * Knockback);
		}
		Victim->ReceiveCombatDamage(Damage, DamageInstigator);
	}
}

// ---------------------------------------------------------------------------
// Projectile

AGridfallProjectile::AGridfallProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	MakeVisualOnly(Mesh);
}

void AGridfallProjectile::Launch(const FGridfallShot& InShot)
{
	Shot = InShot;
	Target = InShot.Target.Get();
	ShotInstigator = InShot.Instigator.Get();
	Start = InShot.From;
	Destination = InShot.To;

	const float Distance = FVector::Dist(Start, Destination);
	FlightTime = FMath::Max(0.05f, Distance / FMath::Max(100.f, Shot.Speed));
	ArcHeight = (Shot.Style == EGridfallShotStyle::Grenade) ? FMath::Clamp(Distance * 0.35f, 100.f, 400.f) : 0.f;

	const float Size = (Shot.Style == EGridfallShotStyle::Bullet) ? 18.f : 40.f;
	Mesh->SetStaticMesh(SphereMesh());
	Mesh->SetWorldScale3D(FVector(Size / EffectShapeSize));

	if (UMaterialInterface* Base = ShapeMaterial())
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetVectorParameterValue(TEXT("Color"), StyleColor(Shot));
		Mesh->SetMaterial(0, Material);
	}

	SetActorLocation(Start);
}

void AGridfallProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Follow a moving target until it dies.
	if (const AGridfallCombatant* Combatant = Cast<AGridfallCombatant>(Target.Get()))
	{
		if (Combatant->IsAlive())
		{
			Destination = Combatant->GetAimPoint();
		}
	}

	Elapsed += DeltaSeconds;
	const float Alpha = FMath::Clamp(Elapsed / FlightTime, 0.f, 1.f);
	FVector Position = FMath::Lerp(Start, Destination, Alpha);
	Position.Z += ArcHeight * 4.f * Alpha * (1.f - Alpha);
	SetActorLocation(Position);

	if (Alpha >= 1.f)
	{
		Land();
	}
}

void AGridfallProjectile::Land()
{
	UWorld* World = GetWorld();
	const bool bIsServer = World && World->GetNetMode() != NM_Client;

	if (Shot.SplashRadius > 0.f)
	{
		if (bIsServer)
		{
			GridfallCombat::ApplySplashDamage(World, Destination, Shot.SplashRadius, Shot.Damage, Shot.Team,
				Shot.bSplashHitsAir, Shot.bSplashHitsGround, Shot.Knockback, ShotInstigator.Get());
		}
		AGridfallEffect::SpawnExplosion(World, Destination, Shot.SplashRadius, StyleColor(Shot) * 1.5f);
	}
	else
	{
		if (bIsServer)
		{
			if (AGridfallCombatant* Victim = Cast<AGridfallCombatant>(Target.Get()))
			{
				if (Shot.Knockback > 0.f)
				{
					FVector Push = Destination - Start;
					Push.Z = 0.f;
					Victim->ApplyKnockback(Push.GetSafeNormal() * Shot.Knockback);
				}
				Victim->ReceiveCombatDamage(Shot.Damage, ShotInstigator.Get());
			}
		}
		AGridfallEffect::SpawnImpact(World, Destination, StyleColor(Shot));
	}

	Destroy();
}

// ---------------------------------------------------------------------------
// Effects

AGridfallEffect::AGridfallEffect()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

AGridfallEffect* AGridfallEffect::SpawnEffect(UWorld* World, const FVector& Location)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr; // nobody to see it
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<AGridfallEffect>(AGridfallEffect::StaticClass(), FTransform(Location), Params);
}

UStaticMeshComponent* AGridfallEffect::AddPart(UStaticMesh* Mesh, const FLinearColor& PartColor)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetupAttachment(Root);
	Part->SetStaticMesh(Mesh);
	MakeVisualOnly(Part);
	Part->RegisterComponent();

	if (UMaterialInterface* Base = ShapeMaterial())
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetVectorParameterValue(TEXT("Color"), PartColor);
		Part->SetMaterial(0, Material);
		PartMaterials.Add(Material);
	}

	Parts.Add(Part);
	return Part;
}

void AGridfallEffect::SpawnBeam(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& BeamColor, float Width, float InDuration)
{
	AGridfallEffect* Effect = SpawnEffect(World, (From + To) * 0.5f);
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Beam;
	Effect->Duration = InDuration;
	Effect->Radius = Width;

	UStaticMeshComponent* Part = Effect->AddPart(CylinderShape(), BeamColor);
	const FVector Direction = (To - From).GetSafeNormal();
	Effect->SetActorRotation(FRotationMatrix::MakeFromZ(Direction).Rotator());
	Part->SetRelativeScale3D(FVector(Width / EffectShapeSize, Width / EffectShapeSize, FVector::Dist(From, To) / EffectShapeSize));
}

void AGridfallEffect::SpawnExplosion(UWorld* World, const FVector& Location, float InRadius, const FLinearColor& BlastColor)
{
	AGridfallEffect* Effect = SpawnEffect(World, Location);
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Explosion;
	Effect->Duration = 0.35f;
	Effect->Radius = InRadius;
	Effect->AddPart(SphereMesh(), BlastColor)->SetRelativeScale3D(FVector(0.01f));
}

void AGridfallEffect::SpawnImpact(UWorld* World, const FVector& Location, const FLinearColor& SparkColor)
{
	AGridfallEffect* Effect = SpawnEffect(World, Location);
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Explosion;
	Effect->Duration = 0.12f;
	Effect->Radius = 45.f;
	Effect->AddPart(SphereMesh(), SparkColor)->SetRelativeScale3D(FVector(0.01f));
}

void AGridfallEffect::SpawnPulse(UWorld* World, const FVector& Location, float InRadius, const FLinearColor& PulseColor)
{
	AGridfallEffect* Effect = SpawnEffect(World, Location);
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Pulse;
	Effect->Duration = 0.45f;
	Effect->Radius = InRadius;
	Effect->AddPart(CylinderShape(), PulseColor)->SetRelativeScale3D(FVector(0.01f, 0.01f, 0.08f));
}

void AGridfallEffect::SpawnWreckage(UWorld* World, const FVector& Location, const FVector& Size, const FLinearColor& WreckColor, bool bFlying)
{
	AGridfallEffect* Effect = SpawnEffect(World, Location);
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Wreckage;
	Effect->Duration = 5.f;

	const int32 PieceCount = 6;
	const FVector PieceSize = Size * 0.4f;
	for (int32 Index = 0; Index < PieceCount; ++Index)
	{
		const FLinearColor PieceColor = (Index % 3 == 0) ? WreckColor : FLinearColor(0.05f, 0.05f, 0.06f);
		UStaticMeshComponent* Piece = Effect->AddPart(CubeShape(), PieceColor);
		const FVector Offset(FMath::FRandRange(-0.4f, 0.4f) * Size.X, FMath::FRandRange(-0.4f, 0.4f) * Size.Y, FMath::FRandRange(0.2f, 0.9f) * Size.Z);
		Piece->SetRelativeLocation(Offset);
		Piece->SetRelativeRotation(FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0.f));
		Piece->SetRelativeScale3D(PieceSize * FMath::FRandRange(0.5f, 1.f) / EffectShapeSize);

		// Let the pieces tumble.
		Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
		Piece->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Piece->SetSimulatePhysics(true);
		const FVector Fling = FVector(Offset.X, Offset.Y, 0.f).GetSafeNormal() * FMath::FRandRange(150.f, 400.f)
			+ FVector(0.f, 0.f, FMath::FRandRange(bFlying ? 0.f : 300.f, bFlying ? 150.f : 650.f));
		Piece->SetPhysicsLinearVelocity(Fling);
		Piece->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 360.f);
	}
}

void AGridfallEffect::SpawnCorpse(UWorld* World, const FTransform& MeshTransform, USkeletalMesh* Mesh, UAnimSequence* DeathAnimation, float InDuration)
{
	if (!Mesh || !DeathAnimation)
	{
		return;
	}
	AGridfallEffect* Effect = SpawnEffect(World, MeshTransform.GetLocation());
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Wreckage;
	Effect->Duration = InDuration;

	USkeletalMeshComponent* Corpse = NewObject<USkeletalMeshComponent>(Effect);
	Corpse->SetupAttachment(Effect->Root);
	Corpse->SetSkeletalMeshAsset(Mesh);
	Corpse->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Corpse->SetCanEverAffectNavigation(false);
	Corpse->RegisterComponent();
	Corpse->SetWorldTransform(MeshTransform);
	Corpse->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Corpse->PlayAnimation(DeathAnimation, false);
}

void AGridfallEffect::SpawnDebris(UWorld* World, const FVector& Location, const FRotator& Rotation, const FVector& Size, const FLinearColor& DebrisColor, const FVector& Outward)
{
	AGridfallEffect* Effect = SpawnEffect(World, Location);
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Wreckage;
	Effect->Duration = 3.f;

	UStaticMeshComponent* Piece = Effect->AddPart(CubeShape(), DebrisColor);
	Piece->SetWorldRotation(Rotation);
	// Very thin pieces can fall through the ground, so keep some thickness.
	Piece->SetRelativeScale3D(Size.ComponentMax(FVector(8.f)) / EffectShapeSize);
	Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
	Piece->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Piece->SetSimulatePhysics(true);
	Piece->SetPhysicsLinearVelocity(Outward * FMath::FRandRange(200.f, 350.f) + FVector(0.f, 0.f, FMath::FRandRange(250.f, 450.f)));
	Piece->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 400.f);
}

void AGridfallEffect::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	Age += DeltaSeconds;
	const float Alpha = FMath::Clamp(Age / Duration, 0.f, 1.f);

	switch (Kind)
	{
	case EKind::Beam:
		for (UStaticMeshComponent* Part : Parts)
		{
			FVector Scale = Part->GetRelativeScale3D();
			const float Width = Radius * (1.f - Alpha) / EffectShapeSize;
			Part->SetRelativeScale3D(FVector(Width, Width, Scale.Z));
		}
		break;

	case EKind::Explosion:
	{
		// Grow quickly, then collapse.
		const float Size = (Alpha < 0.5f) ? FMath::Lerp(0.2f, 1.f, Alpha * 2.f) : FMath::Lerp(1.f, 0.f, (Alpha - 0.5f) * 2.f);
		for (UStaticMeshComponent* Part : Parts)
		{
			Part->SetRelativeScale3D(FVector(2.f * Radius * FMath::Max(Size, 0.01f) / EffectShapeSize));
		}
		break;
	}

	case EKind::Pulse:
		for (UStaticMeshComponent* Part : Parts)
		{
			const float Diameter = 2.f * Radius * Alpha / EffectShapeSize;
			Part->SetRelativeScale3D(FVector(FMath::Max(Diameter, 0.01f), FMath::Max(Diameter, 0.01f), 0.08f * (1.f - Alpha) + 0.01f));
		}
		break;

	case EKind::Wreckage:
		// Sink away during the last second.
		if (Duration - Age < 1.f)
		{
			for (UStaticMeshComponent* Part : Parts)
			{
				Part->SetWorldScale3D(Part->GetComponentScale() * FMath::Max(0.f, 1.f - DeltaSeconds * 2.f));
			}
		}
		break;
	}

	if (Age >= Duration)
	{
		Destroy();
	}
}

#include "Combat/GridfallEffects.h"
#include "Combat/GridfallSpellZone.h"

#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCombatant.h"
#include "Combat/GridfallCore.h"
#include "Combat/GridfallDeployables.h"
#include "Combat/GridfallUnit.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallSound.h"
#include "Map/GridfallArena.h"
#include "Components/SceneComponent.h"
#include "Components/PointLightComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Texture.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"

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
	UStaticMesh* PlaneShape()   { return LoadShape(TEXT("/Engine/BasicShapes/Plane.Plane")); }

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

	/** Shots glow in the shooter's team color; heavier shots burn a little whiter. */
	FLinearColor StyleColor(const FGridfallShot& Shot)
	{
		const FLinearColor Team = GridfallTeams::GetTeamColor(Shot.Team);
		switch (Shot.Style)
		{
		case EGridfallShotStyle::Flak:    return FMath::Lerp(Team, FLinearColor::White, 0.3f);
		default:                          return FMath::Lerp(Team, FLinearColor::White, 0.12f);
		}
	}

	/** Explosions: hot white-orange core, tinted toward the shooter's color. */
	FLinearColor BlastColor(const FGridfallShot& Shot)
	{
		return FMath::Lerp(FLinearColor(1.f, 0.45f, 0.1f), GridfallTeams::GetTeamColor(Shot.Team), 0.45f);
	}

	UMaterialInterface* LoadGenerated(const TCHAR* Path, TWeakObjectPtr<UMaterialInterface>& Cache, bool& bLookedUp)
	{
		if (!bLookedUp)
		{
			bLookedUp = true;
			Cache = LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		return Cache.Get();
	}

	/** Additive glow made by Tools/CreateAssets.py (Color, Strength). Null until Update.bat has made it. */
	UMaterialInterface* GlowMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> Cache;
		static bool bLookedUp = false;
		return LoadGenerated(TEXT("/Game/Gridfall/Generated/M_GridfallGlow.M_GridfallGlow"), Cache, bLookedUp);
	}

	/** Soft translucent smoke made by Tools/CreateAssets.py (Color, Opacity). */
	UMaterialInterface* SmokeMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> Cache;
		static bool bLookedUp = false;
		return LoadGenerated(TEXT("/Game/Gridfall/Generated/M_GridfallSmoke.M_GridfallSmoke"), Cache, bLookedUp);
	}

	/** Meshy pulse bolt / muzzle sprite material made by Tools/CreateAssets.py (Mask, TeamColor, Fade...). */
	UMaterialInterface* PulseMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> Cache;
		static bool bLookedUp = false;
		return LoadGenerated(TEXT("/Game/Gridfall/Generated/M_GridfallPulse.M_GridfallPulse"), Cache, bLookedUp);
	}

	/** Meshy explosion flipbook material made by Tools/CreateAssets.py (Sheet, Frame, Tint, Brightness). */
	UMaterialInterface* FlipbookMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> Cache;
		static bool bLookedUp = false;
		return LoadGenerated(TEXT("/Game/Gridfall/Generated/M_GridfallFlipbook.M_GridfallFlipbook"), Cache, bLookedUp);
	}

	/** A texture-based effect row from Data/Effects.csv (e.g. "Pulse Bolt"), or null if missing. */
	const FGridfallEffectSpec* FindTextureEffect(const TCHAR* Name, UTexture*& OutTexture)
	{
		OutTexture = nullptr;
		const FGridfallEffectSpec* Spec = GridfallContent::FindEffect(Name);
		if (!Spec)
		{
			return nullptr;
		}
		UObject* Loaded = Spec->Asset.ResolveObject();
		OutTexture = Cast<UTexture>(Loaded ? Loaded : Spec->Asset.TryLoad());
		return OutTexture ? Spec : nullptr;
	}

	/** A pulse sprite material in a team color, or null if the Meshy VFX aren't set up. */
	UMaterialInstanceDynamic* MakePulseMaterial(UObject* Outer, const TCHAR* EffectName, const FLinearColor& PulseColor, const FGridfallEffectSpec*& OutSpec)
	{
		UTexture* Mask = nullptr;
		OutSpec = FindTextureEffect(EffectName, Mask);
		UMaterialInterface* Base = PulseMaterial();
		if (!OutSpec || !Base)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, Outer);
		Material->SetTextureParameterValue(TEXT("Mask"), Mask);
		Material->SetVectorParameterValue(TEXT("TeamColor"), PulseColor * OutSpec->Brightness);
		return Material;
	}

	/**
	 * Spawns the Niagara effect named in Data/Effects.csv (e.g. "Impact") with the team color.
	 * Returns null if there's no such row or its asset isn't on this PC: callers then use the
	 * built-in effect. SizeScale multiplies the row's Scale.
	 */
	UNiagaraComponent* SpawnNiagara(UWorld* World, const TCHAR* Name, const FVector& Location, const FRotator& Rotation,
		const FLinearColor& EffectColor, float SizeScale)
	{
		if (!World || World->GetNetMode() == NM_DedicatedServer)
		{
			return nullptr;
		}
		const FGridfallEffectSpec* Spec = GridfallContent::FindEffect(Name);
		if (!Spec)
		{
			return nullptr;
		}
		UObject* Loaded = Spec->Asset.ResolveObject();
		if (!Loaded)
		{
			Loaded = Spec->Asset.TryLoad();
		}
		UNiagaraSystem* System = Cast<UNiagaraSystem>(Loaded);
		if (!System)
		{
			return nullptr;
		}

		const float Size = Spec->Scale * SizeScale;
		const bool bSizeByParam = !Spec->ScaleParam.IsEmpty();
		UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, Location, Rotation,
			FVector(bSizeByParam ? 1.f : Size), true, false);
		if (!Effect)
		{
			return nullptr;
		}
		if (bSizeByParam)
		{
			Effect->SetVariableFloat(FName(*Spec->ScaleParam), Size);
		}
		if (!Spec->ColorParam.IsEmpty())
		{
			Effect->SetVariableLinearColor(FName(*Spec->ColorParam), EffectColor * Spec->Brightness);
		}
		Effect->Activate(true);

		// Cut it short: stop making new particles at 60% of Lifetime, then remove it at Lifetime.
		// Many of these packs leave smoke hanging around for ages, which clutters the battlefield.
		const float Lifetime = Spec->Lifetime;
		FTimerHandle StopHandle;
		World->GetTimerManager().SetTimer(StopHandle, FTimerDelegate::CreateWeakLambda(Effect, [Effect]()
		{
			Effect->Deactivate();
		}), Lifetime * 0.6f, false);
		FTimerHandle RemoveHandle;
		World->GetTimerManager().SetTimer(RemoveHandle, FTimerDelegate::CreateWeakLambda(Effect, [Effect]()
		{
			Effect->DeactivateImmediate();
			Effect->DestroyComponent();
		}), Lifetime, false);
		return Effect;
	}

	/** SizeScale for an explosion effect so it matches Radius (using the row's Radius column). */
	float ExplosionSizeFor(const TCHAR* Name, float BlastRadius)
	{
		const FGridfallEffectSpec* Spec = GridfallContent::FindEffect(Name);
		return (Spec && Spec->Radius > 0.f) ? BlastRadius / Spec->Radius : 1.f;
	}

	/** A material that glows Color * Strength, with whatever is available. Sets OutParam to the value that fades it. */
	UMaterialInstanceDynamic* MakeGlowMaterial(UObject* Outer, const FLinearColor& GlowColor, float Strength, FName& OutParam)
	{
		if (UMaterialInterface* Glow = GlowMaterial())
		{
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Glow, Outer);
			Material->SetVectorParameterValue(TEXT("Color"), GlowColor);
			Material->SetScalarParameterValue(TEXT("Strength"), Strength);
			OutParam = TEXT("Strength");
			return Material;
		}
		OutParam = NAME_None;
		if (UMaterialInterface* Base = ShapeMaterial())
		{
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, Outer);
			Material->SetVectorParameterValue(TEXT("Color"), GlowColor);
			return Material;
		}
		return nullptr;
	}
}

// ---------------------------------------------------------------------------
// Accuracy

float GridfallCombat::ComputeHitChance(const AGridfallCombatant* Shooter, const AGridfallCombatant* Target, float BaseAccuracy, float MaxRange)
{
	if (!Shooter || !Target)
	{
		return 1.f;
	}

	float Chance = FMath::Clamp(BaseAccuracy / 100.f, 0.f, 1.f);
	const FVector From = Shooter->GetActorLocation();
	const FVector To = Target->GetActorLocation();

	// Distance: the Accuracy stat is the hit chance at maximum range. The closer the target,
	// the better, up to AccuracyAtPointBlank (100%) when it's right next to the shooter.
	if (MaxRange > 0.f)
	{
		const float Edge = FMath::Max(0.f, static_cast<float>(FVector::Dist2D(From, To)) - Shooter->GetCollisionRadius() - Target->GetCollisionRadius());
		const float Closeness = 1.f - FMath::Clamp(Edge / MaxRange, 0.f, 1.f);
		const float PointBlank = FMath::Clamp(GridfallContent::GetRule(TEXT("AccuracyAtPointBlank"), 100.f) / 100.f, 0.f, 1.f);
		Chance = FMath::Lerp(Chance, FMath::Max(Chance, PointBlank), Closeness);
	}

	// Bonuses against a kind of unit (Units.csv BonusAccuracyVs, e.g. Rocket Launcher vs vehicles).
	Chance *= 1.f + Shooter->GetAccuracyBonusAgainst(Target);

	// Moving and flying targets are harder to hit.
	if (Target->GetMeasuredSpeed() > 50.f)
	{
		Chance *= GridfallContent::GetRule(TEXT("MovingTargetAccuracy"), 0.85f);
	}
	if (Target->IsFlying())
	{
		Chance *= GridfallContent::GetRule(TEXT("FlyingTargetAccuracy"), 0.9f);
	}

	UWorld* World = Shooter->GetWorld();

	// Obstructions: buildings and Cores standing in the line of fire. Flyers shoot over them.
	if (World && !Shooter->IsFlying() && !Target->IsFlying())
	{
		int32 Obstructions = 0;
		auto CountIfBlocking = [&Obstructions, Shooter, Target, &From, &To](const AGridfallCombatant* Other)
		{
			if (Other == Shooter || Other == Target || !Other->IsAlive())
			{
				return;
			}
			const FVector Center(Other->GetActorLocation().X, Other->GetActorLocation().Y, 0.f);
			const FVector Closest = FMath::ClosestPointOnSegment(Center, FVector(From.X, From.Y, 0.f), FVector(To.X, To.Y, 0.f));
			if (FVector::Dist2D(Closest, Center) < Other->GetCollisionRadius())
			{
				++Obstructions;
			}
		};
		// Only buildings and Cores block shots, so only those are checked (not every unit on the field).
		for (TActorIterator<AGridfallBuilding> It(World); It; ++It)
		{
			CountIfBlocking(*It);
		}
		for (TActorIterator<AGridfallCore> It(World); It; ++It)
		{
			CountIfBlocking(*It);
		}
		if (Obstructions > 0)
		{
			Chance *= FMath::Pow(GridfallContent::GetRule(TEXT("ObstructionAccuracy"), 0.5f), static_cast<float>(Obstructions));
		}
	}

	// Smoke spells: shots at a target inside the smoke miss more often.
	Chance *= 1.f - AGridfallSpellZone::GetSmokeMissChance(World, To);

	// Weather where the shooter or the target stands (each zone counts once).
	if (const AGridfallArena* Arena = AGridfallArena::Find(World))
	{
		const FName ShooterWeather = Arena->GetWeatherAt(From);
		const FName TargetWeather = Arena->GetWeatherAt(To);
		if (!ShooterWeather.IsNone())
		{
			Chance *= GridfallContent::GetRule(*FString::Printf(TEXT("Weather%sAccuracy"), *ShooterWeather.ToString()), 1.f);
		}
		if (!TargetWeather.IsNone() && TargetWeather != ShooterWeather)
		{
			Chance *= GridfallContent::GetRule(*FString::Printf(TEXT("Weather%sAccuracy"), *TargetWeather.ToString()), 1.f);
		}
	}

	// Terrain: shooting down from high ground helps, shooting up hurts.
	if (!Shooter->IsFlying() && !Target->IsFlying())
	{
		const float HeightGain = static_cast<float>(From.Z - To.Z);
		const float Fallback = GridfallContent::GetRule(TEXT("HighGroundPer100"), 0.05f);
		const float Per100 = HeightGain >= 0.f
			? GridfallContent::GetRule(TEXT("DownhillAccuracyPer100"), Fallback)   // shooting down: bonus
			: GridfallContent::GetRule(TEXT("UphillAccuracyPer100"), Fallback);    // shooting up: penalty
		Chance *= FMath::Max(0.1f, 1.f + Per100 * HeightGain / 100.f);
	}

	// Cover: a hill or mesa between the two (ground rising above the line of fire) blocks part of the shot.
	if (!Shooter->IsFlying() && !Target->IsFlying())
	{
		if (const AGridfallArena* CoverArena = AGridfallArena::Find(World))
		{
			const float Eye = GridfallContent::GetRule(TEXT("TerrainCoverEyeHeight"), 120.f);
			constexpr int32 Samples = 8;
			bool bCovered = false;
			for (int32 Sample = 1; Sample < Samples && !bCovered; ++Sample)
			{
				const double Alpha = static_cast<double>(Sample) / Samples;
				const FVector Point = From + (To - From) * Alpha;
				const double LineZ = From.Z + Eye + (To.Z - From.Z) * Alpha;
				bCovered = CoverArena->GetGroundHeight(Point) > LineZ;
			}
			if (bCovered)
			{
				Chance *= GridfallContent::GetRule(TEXT("TerrainCoverAccuracy"), 0.6f);
			}
		}
	}

	// Evasive targets (Units.csv Evasion) dodge some shots that would have hit.
	Chance *= 1.f - FMath::Clamp(Target->GetEvasion(), 0.f, 0.95f);

	// Flares: lit-up shooters and targets are easier to aim at.
	Chance *= 1.f + AGridfallFlare::GetAccuracyBonus(World, Shooter->GetTeam(), From, To);

	return FMath::Clamp(Chance, GridfallContent::GetRule(TEXT("MinHitChance"), 0.05f), 1.f);
}

static void ResolveAccuracyRoll(FGridfallShot& Shot, const AGridfallCombatant* Shooter, const AGridfallCombatant* Target, float BaseAccuracy, float MaxRange)
{
	// Trees soak up small-arms fire between ground units. Explosive shots (with splash) arc over them.
	if (Shooter && Target && Shot.SplashRadius <= 0.f && !Shooter->IsFlying() && !Target->IsFlying())
	{
		if (const AGridfallArena* Arena = AGridfallArena::Find(Shooter->GetWorld()))
		{
			const int32 TreeIndex = Arena->FindTreeOnLine(Shooter->GetActorLocation(), Target->GetActorLocation());
			if (TreeIndex != INDEX_NONE && FMath::FRand() < GridfallContent::GetRule(TEXT("TreeBlockChance"), 0.6f))
			{
				const FGridfallTree& Tree = Arena->GetTrees()[TreeIndex];
				Shot.Target = nullptr;
				Shot.To = Tree.Location + FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), Tree.Height * FMath::FRandRange(0.3f, 0.7f));
				return;
			}
		}
	}

	if (!Shooter || !Target || FMath::FRand() < GridfallCombat::ComputeHitChance(Shooter, Target, BaseAccuracy, MaxRange))
	{
		return;
	}

	// Miss: aim at a spot beside the target instead.
	const float Spread = Shooter->GetMissSpread(); // e.g. artillery shells land much wider
	const float Distance = Target->GetCollisionRadius() + Spread * FMath::FRandRange(
		GridfallContent::GetRule(TEXT("MissDistanceMin"), 60.f), GridfallContent::GetRule(TEXT("MissDistanceMax"), 220.f));
	const FVector Offset = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal() * Distance;
	Shot.Target = nullptr;
	if (Target->IsFlying())
	{
		// Sails past the flyer.
		const FVector Past = Target->GetAimPoint() + Offset;
		Shot.To = Shot.From + (Past - FVector(Shot.From)) * 1.4f;
	}
	else
	{
		Shot.To = FVector(Shot.To.X + Offset.X, Shot.To.Y + Offset.Y, Target->GetActorLocation().Z);
	}
}

void GridfallCombat::ResolveAccuracy(FGridfallShot& Shot, const AGridfallCombatant* Shooter, const AGridfallCombatant* Target, float BaseAccuracy, float MaxRange)
{
	ResolveAccuracyRoll(Shot, Shooter, Target, BaseAccuracy, MaxRange);
	// Shield Drone domes soak up shots fired into them from outside.
	AGridfallUnit::InterceptWithDomes(Shooter ? Shooter->GetWorld() : nullptr, Shot);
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

	// Explosions on the ground flatten trees for good.
	if (bHitGround)
	{
		if (AGridfallArena* Arena = AGridfallArena::Find(World))
		{
			Arena->DestroyTreesInRadius(Center, Radius);
		}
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

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	MakeVisualOnly(Mesh);

	Trail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Trail"));
	Trail->SetupAttachment(Root);
	MakeVisualOnly(Trail);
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

	// Bolt sizes (length along the flight, width across).
	float Length = 120.f, Width = 9.f, Strength = 16.f;
	switch (Shot.Style)
	{
	case EGridfallShotStyle::Flak:    Length = 110.f; Width = 30.f; Strength = 20.f; break;
	case EGridfallShotStyle::Grenade: Length = 26.f; Width = 26.f; Strength = 6.f; break;
	default: break;
	}
	const FLinearColor BoltColor = StyleColor(Shot);
	FName Unused;

	// Meshy pulse bolt: a flat sprite along the flight, hot core plus a team-colored halo.
	if (Shot.Style != EGridfallShotStyle::Grenade)
	{
		const FGridfallEffectSpec* PulseSpec = nullptr;
		if (UMaterialInstanceDynamic* Pulse = MakePulseMaterial(this, TEXT("Pulse Bolt"), GridfallTeams::GetTeamColor(Shot.Team), PulseSpec))
		{
			const float Thick = Shot.Style == EGridfallShotStyle::Flak ? 1.6f : 1.f;
			Mesh->SetStaticMesh(PlaneShape());
			Mesh->SetMaterial(0, Pulse);
			Mesh->SetRelativeScale3D(FVector(420.f * PulseSpec->Scale, 60.f * PulseSpec->Scale * Thick, 1.f) / EffectShapeSize);
			Trail->SetVisibility(false);

			SetActorLocation(Start);
			const FVector PulseDirection = Destination - Start;
			if (!PulseDirection.IsNearlyZero())
			{
				SetActorRotation(PulseDirection.Rotation());
			}
			AGridfallEffect::SpawnMuzzleFlash(GetWorld(), Start, BoltColor, Width * 3.f, PulseDirection.Rotation());
			return;
		}
	}

	Mesh->SetStaticMesh(SphereMesh());
	Mesh->SetRelativeScale3D(FVector(Length, Width, Width) / EffectShapeSize);
	if (Shot.Style == EGridfallShotStyle::Grenade)
	{
		// A dark shell with a faint team-colored trail.
		if (UMaterialInterface* Base = ShapeMaterial())
		{
			UMaterialInstanceDynamic* Shell = UMaterialInstanceDynamic::Create(Base, this);
			Shell->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.05f, 0.05f, 0.05f));
			Mesh->SetMaterial(0, Shell);
		}
	}
	else if (UMaterialInstanceDynamic* BoltMaterial = MakeGlowMaterial(this, FMath::Lerp(BoltColor, FLinearColor::White, 0.35f), Strength, Unused))
	{
		Mesh->SetMaterial(0, BoltMaterial);
	}

	// The streak only makes sense with the glow material (it would be a solid blob otherwise).
	if (GlowMaterial())
	{
		const float TrailLength = Length * 3.f;
		Trail->SetStaticMesh(SphereMesh());
		Trail->SetRelativeLocation(FVector(-TrailLength * 0.45f, 0.f, 0.f));
		Trail->SetRelativeScale3D(FVector(TrailLength, Width * 1.6f, Width * 1.6f) / EffectShapeSize);
		Trail->SetMaterial(0, MakeGlowMaterial(this, BoltColor, Strength * 0.3f, Unused));
	}
	else
	{
		Trail->SetVisibility(false);
	}

	SetActorLocation(Start);
	const FVector Direction = Destination - Start;
	if (!Direction.IsNearlyZero())
	{
		SetActorRotation(Direction.Rotation());
	}

	if (Shot.Style != EGridfallShotStyle::Grenade)
	{
		AGridfallEffect::SpawnMuzzleFlash(GetWorld(), Start, BoltColor, Width * 3.f, Direction.Rotation());
	}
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

	// Point along the flight path (matters for arcs and moving targets).
	const FVector Step = Position - GetActorLocation();
	if (!Step.IsNearlyZero(0.1f))
	{
		SetActorRotation(Step.Rotation());
	}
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
		AGridfallEffect::SpawnExplosion(World, Destination, Shot.SplashRadius, BlastColor(Shot));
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

int32 AGridfallEffect::LiveEffects = 0;
int32 AGridfallEffect::LiveHeavy = 0;

void AGridfallEffect::BeginPlay()
{
	Super::BeginPlay();
	++LiveEffects;
}

void AGridfallEffect::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	LiveEffects = FMath::Max(0, LiveEffects - 1);
	if (bHeavy)
	{
		LiveHeavy = FMath::Max(0, LiveHeavy - 1);
		bHeavy = false;
	}
	Super::EndPlay(EndPlayReason);
}

bool AGridfallEffect::CanAddHeavy()
{
	return LiveHeavy < FMath::Max(0, FMath::RoundToInt(GridfallContent::GetRule(TEXT("MaxWrecks"), 30.f)));
}

void AGridfallEffect::MarkHeavy()
{
	if (!bHeavy)
	{
		bHeavy = true;
		++LiveHeavy;
	}
}

AGridfallEffect* AGridfallEffect::SpawnEffect(UWorld* World, const FVector& Location)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr; // nobody to see it
	}
	// Big fights: past the cap, new effects are skipped so the frame rate holds.
	if (LiveEffects >= FMath::Max(10, FMath::RoundToInt(GridfallContent::GetRule(TEXT("MaxEffects"), 400.f))))
	{
		return nullptr;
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

AGridfallEffect::FPartAnim& AGridfallEffect::AddGlow(UStaticMesh* Mesh, const FLinearColor& GlowColor, float Strength, float Life)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetupAttachment(Root);
	Part->SetStaticMesh(Mesh);
	MakeVisualOnly(Part);
	Part->SetRelativeScale3D(FVector(0.01f));
	Part->RegisterComponent();

	FPartAnim Anim;
	UMaterialInstanceDynamic* Material = MakeGlowMaterial(this, GlowColor, Strength, Anim.Param);
	Part->SetMaterial(0, Material);
	Anim.StartStrength = Strength;
	Anim.EndStrength = 0.f;
	Anim.Life = FMath::Max(Life, 0.02f);
	Anim.bShrinkToFade = Anim.Param.IsNone();

	AnimParts.Add(Part);
	AnimMaterials.Add(Material);
	Duration = FMath::Max(Duration, Anim.Life);
	return Anims.Add_GetRef(Anim);
}

AGridfallEffect::FPartAnim& AGridfallEffect::AddSprite(UMaterialInstanceDynamic* Material, float Life)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetupAttachment(Root);
	Part->SetStaticMesh(PlaneShape());
	MakeVisualOnly(Part);
	Part->SetRelativeScale3D(FVector(0.01f));
	Part->SetMaterial(0, Material);
	Part->RegisterComponent();

	FPartAnim Anim;
	Anim.Param = NAME_None;
	Anim.StartStrength = 1.f;
	Anim.EndStrength = 0.f;
	Anim.Life = FMath::Max(Life, 0.02f);

	AnimParts.Add(Part);
	AnimMaterials.Add(Material);
	Duration = FMath::Max(Duration, Anim.Life);
	return Anims.Add_GetRef(Anim);
}

AGridfallEffect::FPartAnim& AGridfallEffect::AddSmoke(const FLinearColor& SmokeColor, float Opacity, float Life)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetupAttachment(Root);
	Part->SetStaticMesh(SphereMesh());
	MakeVisualOnly(Part);
	Part->SetRelativeScale3D(FVector(0.01f));
	Part->RegisterComponent();

	FPartAnim Anim;
	UMaterialInstanceDynamic* Material = nullptr;
	if (UMaterialInterface* Smoke = SmokeMaterial())
	{
		Material = UMaterialInstanceDynamic::Create(Smoke, this);
		Material->SetVectorParameterValue(TEXT("Color"), SmokeColor);
		Material->SetScalarParameterValue(TEXT("Opacity"), Opacity);
		Anim.Param = TEXT("Opacity");
	}
	else if (UMaterialInterface* Base = ShapeMaterial())
	{
		Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetVectorParameterValue(TEXT("Color"), SmokeColor);
		Anim.bShrinkToFade = true;
	}
	Part->SetMaterial(0, Material);
	Anim.StartStrength = Opacity;
	Anim.EndStrength = 0.f;
	Anim.Life = FMath::Max(Life, 0.02f);

	AnimParts.Add(Part);
	AnimMaterials.Add(Material);
	Duration = FMath::Max(Duration, Anim.Life);
	return Anims.Add_GetRef(Anim);
}

void AGridfallEffect::AddSparks(int32 Count, const FLinearColor& SparkColor, float Speed, float Size, float Life)
{
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FVector Direction = FMath::VRand();
		Direction.Z = FMath::Abs(Direction.Z) * 0.8f + 0.2f;
		Direction.Normalize();
		FPartAnim& Spark = AddGlow(SphereMesh(), SparkColor, 12.f, Life * FMath::FRandRange(0.6f, 1.f));
		Spark.Velocity = Direction * Speed * FMath::FRandRange(0.5f, 1.f);
		Spark.Gravity = 1600.f;
		Spark.StartScale = FVector(Size * 2.5f, Size, Size) / EffectShapeSize;
		Spark.EndScale = FVector(Size * 0.8f, Size * 0.4f, Size * 0.4f) / EffectShapeSize;
	}
}

void AGridfallEffect::AddLight(const FLinearColor& LightColor, float Intensity, float AttenuationRadius, float Life)
{
	Light = NewObject<UPointLightComponent>(this);
	Light->SetupAttachment(Root);
	Light->SetCastShadows(false);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(Intensity);
	Light->SetLightColor(LightColor);
	Light->SetAttenuationRadius(AttenuationRadius);
	Light->RegisterComponent();
	LightIntensity = Intensity;
	LightLife = FMath::Max(Life, 0.02f);
	Duration = FMath::Max(Duration, LightLife);
}

void AGridfallEffect::SpawnBeam(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& BeamColor, float Width, float InDuration)
{
	// The laser pack's beam, if it's on this PC: it runs until switched off, so switch it off after the shot.
	if (UNiagaraComponent* Laser = SpawnNiagara(World, TEXT("Beam"), From, FRotator::ZeroRotator, BeamColor, Width / 14.f))
	{
		Laser->SetVariableVec3(TEXT("LaserEnd"), To - From);
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(Laser, [Laser]()
		{
			Laser->DeactivateImmediate();
			Laser->DestroyComponent();
		}), FMath::Max(InDuration, 0.05f) + 0.1f, false);
		SpawnMuzzleFlash(World, From, BeamColor, Width * 3.f, (To - From).Rotation());
		SpawnImpact(World, To, BeamColor);
		return;
	}

	AGridfallEffect* Effect = SpawnEffect(World, (From + To) * 0.5f);
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Beam;
	Effect->Duration = 0.f;
	Effect->Radius = Width;

	const FVector Direction = (To - From).GetSafeNormal();
	Effect->SetActorRotation(FRotationMatrix::MakeFromZ(Direction).Rotator());
	const float Length = FVector::Dist(From, To) / EffectShapeSize;

	// A white-hot core inside a wider colored glow; both thin out and fade.
	FPartAnim& Core = Effect->AddGlow(CylinderShape(), FMath::Lerp(BeamColor, FLinearColor::White, 0.6f), 20.f, InDuration);
	Core.StartScale = FVector(Width * 0.4f / EffectShapeSize, Width * 0.4f / EffectShapeSize, Length);
	Core.EndScale = FVector(0.01f, 0.01f, Length);
	FPartAnim& Halo = Effect->AddGlow(CylinderShape(), BeamColor, 6.f, InDuration * 1.5f);
	Halo.StartScale = FVector(Width * 1.4f / EffectShapeSize, Width * 1.4f / EffectShapeSize, Length);
	Halo.EndScale = FVector(Width * 0.2f / EffectShapeSize, Width * 0.2f / EffectShapeSize, Length);

	SpawnMuzzleFlash(World, From, BeamColor, Width * 3.f, (To - From).Rotation());
	SpawnImpact(World, To, BeamColor);
}

void AGridfallEffect::SpawnExplosion(UWorld* World, const FVector& Location, float InRadius, const FLinearColor& BlastColor)
{
	GridfallSound::PlayAt(World, Location, { InRadius >= GridfallContent::GetRule(TEXT("BigExplosionRadius"), 350.f) ? TEXT("ExplosionBig") : TEXT("ExplosionSmall"), TEXT("Explosion") });
	AGridfallEffect* Effect = SpawnEffect(World, Location);
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Explosion;
	Effect->Duration = 0.f;
	const float R = FMath::Max(InRadius, 30.f);
	Effect->Radius = R;
	const float Diameter = 2.f * R / EffectShapeSize;

	// Meshy explosion flipbook first: fire, grit and dust drawn on a sprite facing the camera.
	bool bRealistic = false;
	UTexture* Sheet = nullptr;
	const FGridfallEffectSpec* FlipbookSpec = FindTextureEffect(TEXT("Explosion Flipbook"), Sheet);
	if (FlipbookSpec && FlipbookMaterial())
	{
		UMaterialInstanceDynamic* Fire = UMaterialInstanceDynamic::Create(FlipbookMaterial(), Effect);
		Fire->SetTextureParameterValue(TEXT("Sheet"), Sheet);
		Fire->SetScalarParameterValue(TEXT("Brightness"), 2.f * FlipbookSpec->Brightness);
		FPartAnim& Burst = Effect->AddSprite(Fire, FlipbookSpec->Lifetime);
		Burst.FlipbookFrames = 48;
		Burst.FlipbookFps = 24.f;
		const float SpriteSize = FMath::Max(R * 4.5f, 380.f) * FlipbookSpec->Scale / EffectShapeSize;
		Burst.StartScale = Burst.EndScale = FVector(SpriteSize, SpriteSize, 1.f);
		// Stand the sprite up to face the camera, with its bottom edge near the ground.
		FVector ToCamera(0.f, 1.f, 1.f);
		if (const APlayerController* Viewer = World->GetFirstPlayerController())
		{
			if (Viewer->PlayerCameraManager)
			{
				ToCamera = Viewer->PlayerCameraManager->GetCameraLocation() - Location;
			}
		}
		const FRotator Facing = FRotationMatrix::MakeFromZX(ToCamera.GetSafeNormal(), FVector::UpVector).Rotator();
		if (UStaticMeshComponent* Part = Effect->AnimParts.Last())
		{
			Part->SetWorldRotation(Facing);
			Part->SetRelativeLocation(FVector(0.f, 0.f, FMath::Max(R * 1.6f, 140.f) * FlipbookSpec->Scale));
		}

		// Around the flipbook: a ground shockwave, flying grit and hot sparks, rolling dust, light.
		FPartAnim& Shock = Effect->AddGlow(CylinderShape(), FMath::Lerp(BlastColor, FLinearColor::White, 0.3f), 3.f, 0.3f);
		Shock.StartScale = FVector(Diameter * 0.3f, Diameter * 0.3f, 0.02f);
		Shock.EndScale = FVector(Diameter * 2.2f, Diameter * 2.2f, 0.01f);
		const int32 GritCount = FMath::Clamp(FMath::RoundToInt(R / 20.f), 6, 16);
		Effect->AddSparks(GritCount, FLinearColor(0.09f, 0.075f, 0.06f), R * 4.f + 350.f, FMath::Clamp(R * 0.12f, 8.f, 24.f), 0.9f);
		Effect->AddSparks(GritCount, FLinearColor(1.f, 0.55f, 0.2f), R * 5.f + 400.f, FMath::Clamp(R * 0.06f, 4.f, 12.f), 0.6f);
		const int32 DustCount = FMath::Clamp(FMath::RoundToInt(R / 50.f), 3, 7);
		for (int32 Index = 0; Index < DustCount; ++Index)
		{
			FPartAnim& Dust = Effect->AddSmoke(FLinearColor(0.42f, 0.33f, 0.22f), 0.5f, FMath::FRandRange(1.2f, 1.8f));
			const FVector Drift = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f) * R * 1.2f;
			Dust.StartScale = FVector(Diameter * 0.4f);
			Dust.EndScale = FVector(Diameter * FMath::FRandRange(1.1f, 1.7f));
			Dust.Velocity = Drift + FVector(0.f, 0.f, R * FMath::FRandRange(0.2f, 0.5f));
		}
		Effect->AddLight(FLinearColor(1.f, 0.55f, 0.25f), FMath::Clamp(R * 8.f, 600.f, 8000.f), R * 6.f, 0.4f);
		return;
	}

	// Otherwise a realistic fire-and-smoke explosion from Data/Effects.csv (Niagara), picked by size.
	// Our team-tinted flash, shockwave and light still go on top so you can tell whose shot it was.
	const TCHAR* const Sizes[] = { TEXT("Explosion Small"), TEXT("Explosion Medium"), TEXT("Explosion Large") };
	const int32 Wanted = R < 160.f ? 0 : (R < 450.f ? 1 : 2);
	for (int32 Offset = 0; Offset < 3 && !bRealistic; ++Offset)
	{
		// Try the right size first, then the others.
		const TCHAR* Name = Sizes[(Wanted + Offset) % 3];
		bRealistic = SpawnNiagara(World, Name, Location, FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), BlastColor, ExplosionSizeFor(Name, R)) != nullptr;
	}

	// 1. Blinding white core.
	FPartAnim& Flash = Effect->AddGlow(SphereMesh(), FMath::Lerp(BlastColor, FLinearColor::White, 0.7f), 30.f, 0.18f);
	Flash.StartScale = FVector(Diameter * 0.3f);
	Flash.EndScale = FVector(Diameter * 0.9f);

	if (bRealistic)
	{
		FPartAnim& Shock = Effect->AddGlow(CylinderShape(), FMath::Lerp(BlastColor, FLinearColor::White, 0.3f), 3.f, 0.3f);
		Shock.StartScale = FVector(Diameter * 0.3f, Diameter * 0.3f, 0.02f);
		Shock.EndScale = FVector(Diameter * 2.f, Diameter * 2.f, 0.01f);
		Effect->AddLight(BlastColor, FMath::Clamp(R * 6.f, 300.f, 6000.f), R * 5.f, 0.35f);
		return;
	}

	// 2. Fireball that swells and cools.
	FPartAnim& Fireball = Effect->AddGlow(SphereMesh(), BlastColor, 10.f, 0.5f);
	Fireball.StartScale = FVector(Diameter * 0.4f);
	Fireball.EndScale = FVector(Diameter * 1.25f);
	Fireball.Velocity = FVector(0.f, 0.f, R * 0.6f);

	// 3. Shockwave across the ground.
	FPartAnim& Shock = Effect->AddGlow(CylinderShape(), FMath::Lerp(BlastColor, FLinearColor::White, 0.3f), 4.f, 0.35f);
	Shock.StartScale = FVector(Diameter * 0.3f, Diameter * 0.3f, 0.02f);
	Shock.EndScale = FVector(Diameter * 2.2f, Diameter * 2.2f, 0.01f);

	// 4. Sparks and lingering smoke, more for bigger blasts.
	const int32 SparkCount = FMath::Clamp(FMath::RoundToInt(R / 25.f), 4, 14);
	Effect->AddSparks(SparkCount, FMath::Lerp(BlastColor, FLinearColor::White, 0.4f), R * 4.f + 300.f, FMath::Clamp(R * 0.08f, 5.f, 18.f), 0.7f);

	const int32 SmokeCount = FMath::Clamp(FMath::RoundToInt(R / 60.f), 2, 6);
	for (int32 Index = 0; Index < SmokeCount; ++Index)
	{
		FPartAnim& Smoke = Effect->AddSmoke(FLinearColor(0.06f, 0.055f, 0.05f), 0.55f, FMath::FRandRange(1.2f, 2.0f));
		const FVector Drift = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f) * R * 0.5f;
		Smoke.StartScale = FVector(Diameter * 0.35f);
		Smoke.EndScale = FVector(Diameter * FMath::FRandRange(0.9f, 1.4f));
		Smoke.Velocity = Drift + FVector(0.f, 0.f, R * FMath::FRandRange(0.4f, 0.8f));
	}

	// 5. A flash of light on everything around it.
	Effect->AddLight(BlastColor, FMath::Clamp(R * 6.f, 300.f, 6000.f), R * 5.f, 0.3f);
}

void AGridfallEffect::SpawnImpact(UWorld* World, const FVector& Location, const FLinearColor& SparkColor)
{
	GridfallSound::PlayAt(World, Location, { TEXT("Impact") });
	if (SpawnNiagara(World, TEXT("Impact"), Location, FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0.f), SparkColor, 1.f))
	{
		return;
	}
	AGridfallEffect* Effect = SpawnEffect(World, Location);
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Explosion;
	Effect->Duration = 0.f;
	Effect->Radius = 45.f;

	FPartAnim& Flash = Effect->AddGlow(SphereMesh(), FMath::Lerp(SparkColor, FLinearColor::White, 0.5f), 16.f, 0.12f);
	Flash.StartScale = FVector(0.35f);
	Flash.EndScale = FVector(0.9f);
	Effect->AddSparks(3, SparkColor, 450.f, 5.f, 0.3f);
}

void AGridfallEffect::SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FLinearColor& FlashColor, float Size, const FRotator& Direction)
{
	// Meshy muzzle sprite: a star-shaped flash in the team color, gone in a blink.
	if (AGridfallEffect* Sprite = (World && World->GetNetMode() != NM_DedicatedServer && PulseMaterial()) ? SpawnEffect(World, Location) : nullptr)
	{
		const FGridfallEffectSpec* MuzzleSpec = nullptr;
		if (UMaterialInstanceDynamic* Pulse = MakePulseMaterial(Sprite, TEXT("Pulse Muzzle"), FlashColor, MuzzleSpec))
		{
			Sprite->Kind = EKind::Explosion;
			Sprite->Duration = 0.f;
			FPartAnim& Flash = Sprite->AddSprite(Pulse, MuzzleSpec->Lifetime);
			Flash.Param = TEXT("Fade");
			const float FlashSize = Size * 4.f * MuzzleSpec->Scale / EffectShapeSize;
			Flash.StartScale = FVector(FlashSize, FlashSize, 1.f);
			Flash.EndScale = Flash.StartScale * 1.2f;
			Sprite->SetActorRotation(FRotator(0.f, Direction.Yaw, 0.f));
			return;
		}
		Sprite->Destroy();
	}

	if (SpawnNiagara(World, TEXT("Muzzle Flash"), Location, Direction, FlashColor, Size / 30.f))
	{
		return;
	}
	AGridfallEffect* Effect = SpawnEffect(World, Location);
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Explosion;
	Effect->Duration = 0.f;
	FPartAnim& Flash = Effect->AddGlow(SphereMesh(), FMath::Lerp(FlashColor, FLinearColor::White, 0.5f), 14.f, 0.07f);
	Flash.StartScale = FVector(Size / EffectShapeSize);
	Flash.EndScale = FVector(Size * 0.4f / EffectShapeSize);
}

void AGridfallEffect::SpawnPulse(UWorld* World, const FVector& Location, float InRadius, const FLinearColor& PulseColor)
{
	AGridfallEffect* Effect = SpawnEffect(World, Location);
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Pulse;
	Effect->Duration = 0.f;
	Effect->Radius = InRadius;
	const float Diameter = 2.f * InRadius / EffectShapeSize;
	FPartAnim& Ring = Effect->AddGlow(CylinderShape(), PulseColor, 5.f, 0.5f);
	Ring.StartScale = FVector(0.05f, 0.05f, 0.04f);
	Ring.EndScale = FVector(Diameter, Diameter, 0.01f);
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
	// Past Combat.csv MaxWrecks, wrecks are a few still pieces that clear quickly (physics is the expensive part).
	const bool bPhysics = CanAddHeavy();
	if (bPhysics)
	{
		Effect->MarkHeavy();
	}
	else
	{
		Effect->Duration = 2.f;
	}

	const int32 PieceCount = bPhysics ? 6 : 3;
	const FVector PieceSize = Size * 0.4f;
	for (int32 Index = 0; Index < PieceCount; ++Index)
	{
		const FLinearColor PieceColor = (Index % 3 == 0) ? WreckColor : FLinearColor(0.05f, 0.05f, 0.06f);
		UStaticMeshComponent* Piece = Effect->AddPart(CubeShape(), PieceColor);
		const FVector Offset(FMath::FRandRange(-0.4f, 0.4f) * Size.X, FMath::FRandRange(-0.4f, 0.4f) * Size.Y, FMath::FRandRange(0.2f, 0.9f) * Size.Z);
		Piece->SetRelativeLocation(Offset);
		Piece->SetRelativeRotation(FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0.f));
		Piece->SetRelativeScale3D(PieceSize * FMath::FRandRange(0.5f, 1.f) / EffectShapeSize);

		if (!bPhysics)
		{
			continue;
		}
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

void AGridfallEffect::SpawnCorpse(UWorld* World, const FTransform& MeshTransform, USkeletalMesh* Mesh, UAnimSequence* DeathAnimation, float InDuration, const TArray<UMaterialInterface*>& Materials)
{
	if (!Mesh || !DeathAnimation || !CanAddHeavy())
	{
		return; // too many bodies on the field already: this one just vanishes in its explosion
	}
	AGridfallEffect* Effect = SpawnEffect(World, MeshTransform.GetLocation());
	if (!Effect)
	{
		return;
	}
	Effect->Kind = EKind::Wreckage;
	Effect->Duration = InDuration;
	Effect->MarkHeavy();

	USkeletalMeshComponent* Corpse = NewObject<USkeletalMeshComponent>(Effect);
	Corpse->SetupAttachment(Effect->Root);
	Corpse->SetSkeletalMeshAsset(Mesh);
	Corpse->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Corpse->SetCanEverAffectNavigation(false);
	Corpse->RegisterComponent();
	Corpse->SetWorldTransform(MeshTransform);
	for (int32 Index = 0; Index < Materials.Num(); ++Index)
	{
		if (Materials[Index])
		{
			Corpse->SetMaterial(Index, Materials[Index]);
		}
	}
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

	// Glow and smoke parts: grow, drift and fade, each on its own clock.
	for (int32 Index = 0; Index < Anims.Num(); ++Index)
	{
		FPartAnim& Anim = Anims[Index];
		UStaticMeshComponent* Part = AnimParts.IsValidIndex(Index) ? AnimParts[Index].Get() : nullptr;
		if (!Part || !Part->IsVisible())
		{
			continue;
		}
		const float Alpha = FMath::Clamp(Age / Anim.Life, 0.f, 1.f);
		if (Alpha >= 1.f)
		{
			Part->SetVisibility(false);
			continue;
		}
		const float Eased = 1.f - FMath::Square(1.f - Alpha); // fast start, gentle finish
		FVector Scale = FMath::Lerp(Anim.StartScale, Anim.EndScale, Eased);
		if (Anim.bShrinkToFade)
		{
			Scale *= FMath::Max(1.f - Alpha, 0.01f);
		}
		Part->SetRelativeScale3D(Scale.ComponentMax(FVector(0.001f)));

		if (!Anim.Velocity.IsNearlyZero() || Anim.Gravity > 0.f)
		{
			Part->AddRelativeLocation(Anim.Velocity * DeltaSeconds);
			Anim.Velocity.Z -= Anim.Gravity * DeltaSeconds;
			Anim.Velocity *= FMath::Max(0.f, 1.f - DeltaSeconds * 1.5f); // air drag
			if (Anim.Gravity > 0.f && !Anim.Velocity.IsNearlyZero())
			{
				Part->SetWorldRotation(Anim.Velocity.Rotation()); // sparks streak along their path
			}
		}

		if (Anim.FlipbookFrames > 0 && AnimMaterials.IsValidIndex(Index) && AnimMaterials[Index])
		{
			const float Frame = FMath::Min(static_cast<float>(Anim.FlipbookFrames - 1), FMath::FloorToFloat(Age * Anim.FlipbookFps));
			AnimMaterials[Index]->SetScalarParameterValue(TEXT("Frame"), Frame);
		}
		else if (!Anim.Param.IsNone() && AnimMaterials.IsValidIndex(Index) && AnimMaterials[Index])
		{
			// Fade on a curve so light lingers a little.
			const float Fade = FMath::Square(1.f - Alpha);
			AnimMaterials[Index]->SetScalarParameterValue(Anim.Param, FMath::Lerp(Anim.EndStrength, Anim.StartStrength, Fade));
		}
	}

	if (Light)
	{
		const float LightAlpha = FMath::Clamp(Age / LightLife, 0.f, 1.f);
		Light->SetIntensity(LightIntensity * FMath::Square(1.f - LightAlpha));
	}

	if (Kind == EKind::Wreckage && Duration - Age < 1.f)
	{
		// Sink away during the last second.
		for (UStaticMeshComponent* Part : Parts)
		{
			Part->SetWorldScale3D(Part->GetComponentScale() * FMath::Max(0.f, 1.f - DeltaSeconds * 2.f));
		}
	}

	if (Age >= Duration)
	{
		Destroy();
	}
}

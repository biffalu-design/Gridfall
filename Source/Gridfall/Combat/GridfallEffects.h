#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/GridfallTypes.h"
#include "Engine/NetSerialization.h"
#include "GridfallEffects.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class AGridfallCombatant;
class USkeletalMesh;
class UAnimSequence;
class UPointLightComponent;
class USceneComponent;

/** How a shot looks in flight. */
UENUM()
enum class EGridfallShotStyle : uint8
{
	Bullet,
	Grenade,
	Flak
};

/** Everything a client needs to show a projectile, and the server needs to resolve it. */
USTRUCT()
struct FGridfallShot
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize From = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize To = FVector::ZeroVector;
	UPROPERTY() TObjectPtr<AActor> Target = nullptr;
	/** Who fired it, so units earn XP for the damage. */
	UPROPERTY() TObjectPtr<AActor> Instigator = nullptr;
	UPROPERTY() float Speed = 3000.f;
	UPROPERTY() float Damage = 0.f;
	UPROPERTY() float SplashRadius = 0.f;
	UPROPERTY() float Knockback = 0.f;
	UPROPERTY() EGridfallTeam Team = EGridfallTeam::None;
	UPROPERTY() EGridfallShotStyle Style = EGridfallShotStyle::Bullet;
	UPROPERTY() bool bSplashHitsAir = false;
	UPROPERTY() bool bSplashHitsGround = true;
	/** Fired by the unit's signature ability, so imported models play their ability animation. */
	UPROPERTY() bool bAbility = false;
};

namespace GridfallCombat
{
	/** Server only. Damages every enemy of AttackerTeam within Radius. */
	GRIDFALL_API void ApplySplashDamage(UWorld* World, const FVector& Center, float Radius, float Damage,
		EGridfallTeam AttackerTeam, bool bHitAir, bool bHitGround, float Knockback, AActor* DamageInstigator = nullptr);

	/**
	 * Chance (0 to 1) that a projectile from Shooter hits Target. Starts from
	 * BaseAccuracy (%), then applies the rules in Data/Combat.csv: distance,
	 * moving and flying targets, obstructions, weather and high ground.
	 */
	GRIDFALL_API float ComputeHitChance(const AGridfallCombatant* Shooter, const AGridfallCombatant* Target, float BaseAccuracy, float MaxRange);

	/** Server only. Rolls to hit. On a miss the shot flies to a spot near the target and hurts no one there (unless it splashes). */
	GRIDFALL_API void ResolveAccuracy(FGridfallShot& Shot, const AGridfallCombatant* Shooter, const AGridfallCombatant* Target, float BaseAccuracy, float MaxRange);
}

/**
 * A projectile in flight. Spawned locally on every machine (never
 * replicated) from a multicast, so it costs no bandwidth. Only the server's
 * copy deals damage when it lands.
 */
UCLASS(NotPlaceable)
class GRIDFALL_API AGridfallProjectile : public AActor
{
	GENERATED_BODY()

public:
	AGridfallProjectile();

	void Launch(const FGridfallShot& InShot);
	virtual void Tick(float DeltaSeconds) override;

private:
	void Land();

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	/** The bright bolt itself. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** A longer, fainter streak behind it. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Trail;

	FGridfallShot Shot;
	TWeakObjectPtr<AActor> Target;
	TWeakObjectPtr<AActor> ShotInstigator;
	FVector Start = FVector::ZeroVector;
	FVector Destination = FVector::ZeroVector;
	float Elapsed = 0.f;
	float FlightTime = 0.1f;
	float ArcHeight = 0.f;
};

/** Short-lived visual effects: beams, explosions, pulses and wreckage. Local only. */
UCLASS(NotPlaceable)
class GRIDFALL_API AGridfallEffect : public AActor
{
	GENERATED_BODY()

public:
	AGridfallEffect();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	static void SpawnBeam(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Color, float Width, float Duration = 0.15f);
	static void SpawnExplosion(UWorld* World, const FVector& Location, float Radius, const FLinearColor& Color);
	static void SpawnPulse(UWorld* World, const FVector& Location, float Radius, const FLinearColor& Color);
	static void SpawnImpact(UWorld* World, const FVector& Location, const FLinearColor& Color);
	/** A quick flash where a shot leaves the gun. */
	static void SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FLinearColor& Color, float Size, const FRotator& Direction = FRotator::ZeroRotator);
	static void SpawnWreckage(UWorld* World, const FVector& Location, const FVector& Size, const FLinearColor& Color, bool bFlying);

	/** One tumbling piece, e.g. an armor plate blown off. Size is in units. */
	/** Leaves a copy of a dying model behind to play its death animation. */
	static void SpawnCorpse(UWorld* World, const FTransform& MeshTransform, USkeletalMesh* Mesh, UAnimSequence* DeathAnimation, float Duration,
		const TArray<UMaterialInterface*>& Materials = TArray<UMaterialInterface*>());

	static void SpawnDebris(UWorld* World, const FVector& Location, const FRotator& Rotation, const FVector& Size, const FLinearColor& Color, const FVector& Outward);

private:
	enum class EKind : uint8 { Beam, Explosion, Pulse, Wreckage };

	static AGridfallEffect* SpawnEffect(UWorld* World, const FVector& Location);

	/** A plain colored part (wreckage, debris). Not animated by Tick. */
	UStaticMeshComponent* AddPart(UStaticMesh* Mesh, const FLinearColor& Color);

	/** Animation for one glowing or smoke part: it grows/shrinks, drifts and fades over Life seconds. */
	struct FPartAnim
	{
		FVector StartScale = FVector(0.01f);
		FVector EndScale = FVector(1.f);
		FVector Velocity = FVector::ZeroVector;
		float Gravity = 0.f;
		float StartStrength = 1.f;
		float EndStrength = 0.f;
		float Life = 0.3f;
		FName Param;            // the material value that fades (glow strength or smoke opacity)
		bool bShrinkToFade = false; // no fading material available: shrink away instead
		int32 FlipbookFrames = 0;   // > 0: a flipbook sprite; its "Frame" value steps through the cells
		float FlipbookFps = 24.f;
	};

	/** A flat textured sprite (a plane) with its own material, e.g. the Meshy muzzle flash or explosion flipbook. */
	FPartAnim& AddSprite(UMaterialInstanceDynamic* Material, float Life);

	/** A glowing part (Color * Strength light, soft edges). Size in units; returns the anim to fill in. */
	FPartAnim& AddGlow(UStaticMesh* Mesh, const FLinearColor& Color, float Strength, float Life);
	FPartAnim& AddSmoke(const FLinearColor& Color, float Opacity, float Life);
	void AddSparks(int32 Count, const FLinearColor& Color, float Speed, float Size, float Life);
	void AddLight(const FLinearColor& Color, float Intensity, float AttenuationRadius, float Life);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> PartMaterials;

	/** Animated parts and their materials (same order as Anims). */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> AnimParts;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> AnimMaterials;

	TArray<FPartAnim> Anims;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> Light;

	float LightIntensity = 0.f;
	float LightLife = 0.f;

	EKind Kind = EKind::Explosion;
	/** Counted in LiveHeavy (wreckage with physics, corpses): big fights cap these (Combat.csv MaxWrecks). */
	bool bHeavy = false;

	/** Effects alive right now on this machine (Combat.csv MaxEffects caps them in big fights). */
	static int32 LiveEffects;
	static int32 LiveHeavy;
	/** True when another heavy effect (physics wreckage, a corpse) still fits under Combat.csv MaxWrecks. */
	static bool CanAddHeavy();
	void MarkHeavy();

	float Age = 0.f;
	float Duration = 0.2f;
	float Radius = 100.f;
};

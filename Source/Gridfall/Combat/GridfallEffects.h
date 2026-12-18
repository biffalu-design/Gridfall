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
	TObjectPtr<UStaticMeshComponent> Mesh;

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

	static void SpawnBeam(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Color, float Width, float Duration = 0.15f);
	static void SpawnExplosion(UWorld* World, const FVector& Location, float Radius, const FLinearColor& Color);
	static void SpawnPulse(UWorld* World, const FVector& Location, float Radius, const FLinearColor& Color);
	static void SpawnImpact(UWorld* World, const FVector& Location, const FLinearColor& Color);
	static void SpawnWreckage(UWorld* World, const FVector& Location, const FVector& Size, const FLinearColor& Color, bool bFlying);

	/** One tumbling piece, e.g. an armor plate blown off. Size is in units. */
	/** Leaves a copy of a dying model behind to play its death animation. */
	static void SpawnCorpse(UWorld* World, const FTransform& MeshTransform, USkeletalMesh* Mesh, UAnimSequence* DeathAnimation, float Duration);

	static void SpawnDebris(UWorld* World, const FVector& Location, const FRotator& Rotation, const FVector& Size, const FLinearColor& Color, const FVector& Outward);

private:
	enum class EKind : uint8 { Beam, Explosion, Pulse, Wreckage };

	static AGridfallEffect* SpawnEffect(UWorld* World, const FVector& Location);
	UStaticMeshComponent* AddPart(UStaticMesh* Mesh, const FLinearColor& Color);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> PartMaterials;

	EKind Kind = EKind::Explosion;
	float Age = 0.f;
	float Duration = 0.2f;
	float Radius = 100.f;
	FLinearColor Color = FLinearColor::White;
};

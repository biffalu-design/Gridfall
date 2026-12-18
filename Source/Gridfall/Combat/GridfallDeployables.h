#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/GridfallTypes.h"
#include "GridfallDeployables.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInterface;

/**
 * A flare fired by a scout. While it burns, its team sees everything inside
 * Radius (no fog, no line-of-sight checks), and that team's shots are more
 * accurate when the shooter or the target is inside it.
 */
UCLASS(NotPlaceable)
class GRIDFALL_API AGridfallFlare : public AActor
{
	GENERATED_BODY()

public:
	AGridfallFlare();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server only. Call between SpawnActorDeferred and FinishSpawning. */
	void Setup(EGridfallTeam InTeam, float InRadius, float InDuration, float InAccuracyBonus);

	EGridfallTeam GetTeam() const { return Team; }
	float GetRadius() const { return Radius; }

	/** Largest accuracy bonus (0.25 = +25%) a shot from Team gets from its flares. */
	static float GetAccuracyBonus(const UWorld* World, EGridfallTeam ShooterTeam, const FVector& From, const FVector& To);

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(Replicated)
	EGridfallTeam Team = EGridfallTeam::None;

	UPROPERTY(Replicated)
	float Radius = 900.f;

	UPROPERTY(Replicated)
	float Duration = 8.f;

	UPROPERTY(Replicated)
	float AccuracyBonus = 0.25f;

	float Age = 0.f;

	UPROPERTY(VisibleAnywhere, Category = "Flare")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Flare")
	TObjectPtr<UStaticMeshComponent> Spark;

	UPROPERTY(VisibleAnywhere, Category = "Flare")
	TObjectPtr<UPointLightComponent> Light;
};

/**
 * A mine dropped by a scout. Invisible to the enemy. Arms after a moment,
 * then blows up when an enemy ground unit comes close.
 */
UCLASS(NotPlaceable)
class GRIDFALL_API AGridfallMine : public AActor
{
	GENERATED_BODY()

public:
	AGridfallMine();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server only. Call between SpawnActorDeferred and FinishSpawning. */
	void Setup(EGridfallTeam InTeam, float InDamage, float InBlastRadius, float InTriggerRadius, AActor* InOwnerUnit);

protected:
	virtual void BeginPlay() override;

private:
	void Explode();
	void ShowExplosion();
	void UpdateLocalVisibility();

	UFUNCTION()
	void OnRep_Exploded();

	UPROPERTY(Replicated)
	EGridfallTeam Team = EGridfallTeam::None;

	UPROPERTY(Replicated)
	float BlastRadius = 250.f;

	UPROPERTY(ReplicatedUsing = OnRep_Exploded)
	bool bExploded = false;

	float Damage = 80.f;
	float TriggerRadius = 120.f;
	float ArmTimeLeft = 1.f;
	TWeakObjectPtr<AActor> OwnerUnit;

	UPROPERTY(VisibleAnywhere, Category = "Mine")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Mine")
	TObjectPtr<UStaticMeshComponent> Casing;

	UPROPERTY(VisibleAnywhere, Category = "Mine")
	TObjectPtr<UStaticMeshComponent> Light;
};

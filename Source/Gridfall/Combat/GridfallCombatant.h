#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/GridfallTypes.h"
#include "GridfallCombatant.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

/**
 * Anything on the map that has a team and health and can be attacked:
 * units, buildings and Cores. Health and team are decided by the server and
 * replicated to every player. Drawn with placeholder shapes for now.
 */
UCLASS(Abstract)
class GRIDFALL_API AGridfallCombatant : public AActor
{
	GENERATED_BODY()

public:
	AGridfallCombatant();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Call between SpawnActorDeferred and FinishSpawning. */
	void SetTeamAndHealth(EGridfallTeam InTeam, float InMaxHealth);

	/** Server only. */
	void ReceiveCombatDamage(float Amount);

	EGridfallTeam GetTeam() const { return Team; }
	bool IsAlive() const { return Health > 0.f; }
	bool IsFlying() const { return bIsFlying; }
	float GetCollisionRadius() const { return CollisionRadius; }

	/** Point that shots travel to and from. */
	FVector GetAimPoint() const;

protected:
	virtual void BeginPlay() override;

	/** Called on the server when health reaches zero. Destroys the actor by default. */
	virtual void OnDeath();

	/** Sets the placeholder body. Size is in units; the body's bottom sits BaseHeight above the actor. */
	void SetBodyShape(bool bCylinder, const FVector& Size, float BaseHeight);

	void RefreshColors();
	void UpdateHealthBar();

	UFUNCTION()
	void OnRep_Team();

	UFUNCTION()
	void OnRep_Health();

	UPROPERTY(ReplicatedUsing = OnRep_Team)
	EGridfallTeam Team = EGridfallTeam::None;

	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 100.f;

	UPROPERTY(Replicated)
	float MaxHealth = 100.f;

	float CollisionRadius = 50.f;
	bool bIsFlying = false;
	float BodyCenterHeight = 50.f;
	float BodyTopHeight = 100.f;
	float HealthBarWidth = 120.f;

	UPROPERTY(VisibleAnywhere, Category = "Combatant")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Combatant")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "Combatant")
	TObjectPtr<UStaticMeshComponent> HealthBarBack;

	UPROPERTY(VisibleAnywhere, Category = "Combatant")
	TObjectPtr<UStaticMeshComponent> HealthBarFill;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShapeMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HealthBackMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HealthFillMaterial;
};

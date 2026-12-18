#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/GridfallTypes.h"
#include "Combat/GridfallEffects.h"
#include "GridfallCombatant.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

/**
 * Anything on the map that has a team and can be attacked: units, buildings
 * and Cores. Defenses, decided by the server and replicated to everyone:
 *   1. Energy shield soaks damage first and recharges after a quiet spell.
 *   2. Armor reduces each hit by its value. A hit bigger than the armor
 *      blows part of it off for good.
 *   3. Health is what's left. At zero the combatant dies.
 */
UCLASS(Abstract)
class GRIDFALL_API AGridfallCombatant : public AActor
{
	GENERATED_BODY()

public:
	AGridfallCombatant();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Call between SpawnActorDeferred and FinishSpawning. */
	void SetTeamAndDefenses(EGridfallTeam InTeam, float InMaxHealth, float InMaxArmor, float InMaxShield);

	/** Server only. */
	void ReceiveCombatDamage(float Amount);

	/** Server only. Never heals above max health. */
	void ReceiveHealing(float Amount);

	/** Server only. Sets max health, keeping the same health fraction. */
	void SetMaxHealthKeepFraction(float NewMaxHealth);

	/** Server only. Recharges the shield by a fraction of its max. */
	void RestoreShield(float Fraction);

	/** Server only. Pushes the combatant; only units move. */
	virtual void ApplyKnockback(const FVector& Velocity) {}

	EGridfallTeam GetTeam() const { return Team; }
	bool IsAlive() const { return Health > 0.f; }
	bool IsWounded() const { return IsAlive() && Health < MaxHealth; }
	float GetHealthFraction() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }
	bool IsFlying() const { return bIsFlying; }
	float GetCollisionRadius() const { return CollisionRadius; }
	float GetArmor() const { return Armor; }
	float GetMaxArmor() const { return MaxArmor; }

	/** Point that shots travel to and from. */
	FVector GetAimPoint() const;

	/** Shows a projectile on every machine; the server's copy deals the damage. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastFireProjectile(const FGridfallShot& Shot);

	/** Shows an instant beam (rail shot, punch, heal) to every player. Cosmetic. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShowBeam(FVector_NetQuantize From, FVector_NetQuantize To, FLinearColor Color, float Width);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShowExplosion(FVector_NetQuantize Location, float Radius, FLinearColor Color);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShowPulse(FVector_NetQuantize Location, float Radius, FLinearColor Color);

protected:
	virtual void BeginPlay() override;

	/** Called on the server when health reaches zero. Shows wreckage and destroys the actor by default. */
	virtual void OnDeath();

	/** Lets subclasses apply effects like Neural Link. */
	virtual float ModifyIncomingDamage(float Amount) const { return Amount; }

	UFUNCTION(NetMulticast, Reliable)
	void MulticastShowDeath();

	/** Sets the placeholder body. Size is in units; the body's bottom sits BaseHeight above the actor. */
	void SetBodyShape(bool bCylinder, const FVector& Size, float BaseHeight);

	void RefreshColors();
	void UpdateBars();
	void StartHitFlash(const FLinearColor& FlashColor);

	UFUNCTION()
	void OnRep_Team();

	UFUNCTION()
	void OnRep_Health(float OldHealth);

	UFUNCTION()
	void OnRep_Shield(float OldShield);

	UFUNCTION()
	void OnRep_Armor();

	UPROPERTY(ReplicatedUsing = OnRep_Team)
	EGridfallTeam Team = EGridfallTeam::None;

	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 100.f;

	UPROPERTY(Replicated)
	float MaxHealth = 100.f;

	UPROPERTY(ReplicatedUsing = OnRep_Armor)
	float Armor = 0.f;

	UPROPERTY(Replicated)
	float MaxArmor = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_Shield)
	float Shield = 0.f;

	UPROPERTY(Replicated)
	float MaxShield = 0.f;

	float CollisionRadius = 50.f;
	bool bIsFlying = false;
	FVector BodySize = FVector(100.f);
	float BodyBaseHeight = 0.f;
	float BodyCenterHeight = 50.f;
	float BodyTopHeight = 100.f;
	float BarWidth = 120.f;

	/** Server: world time of the last hit, for shield recharge. */
	float LastDamageTime = -100.f;

	float FlashTimeLeft = 0.f;
	FLinearColor FlashColor = FLinearColor::White;

	UPROPERTY(VisibleAnywhere, Category = "Combatant")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Combatant")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "Combatant")
	TObjectPtr<UStaticMeshComponent> BarBack;

	UPROPERTY(VisibleAnywhere, Category = "Combatant")
	TObjectPtr<UStaticMeshComponent> HealthBar;

	UPROPERTY(VisibleAnywhere, Category = "Combatant")
	TObjectPtr<UStaticMeshComponent> ArmorBar;

	UPROPERTY(VisibleAnywhere, Category = "Combatant")
	TObjectPtr<UStaticMeshComponent> ShieldBar;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShapeMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HealthBarMaterial;
};

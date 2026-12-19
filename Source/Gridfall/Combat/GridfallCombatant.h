#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/GridfallTypes.h"
#include "Combat/GridfallEffects.h"
#include "Combat/GridfallModel.h"
#include "Core/GridfallVisualSettings.h"
#include "GridfallCombatant.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UMeshComponent;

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

	/** Server only. DamageInstigator (the attacker, if known) earns XP for the damage done. */
	void ReceiveCombatDamage(float Amount, AActor* DamageInstigator = nullptr);

	/** Server only. Never heals above max health. Returns the health actually restored. */
	float ReceiveHealing(float Amount, AActor* HealInstigator = nullptr);

	/** Server only. Sets max health, keeping the same health fraction. */
	void SetMaxHealthKeepFraction(float NewMaxHealth);

	/** Server only. Knocks out up to Amount of the energy shield (EMP). Returns the shield removed. */
	float DrainShield(float Amount);

	/** Server only. Recharges the shield by a fraction of its max. Returns the shield actually restored. */
	float RestoreShield(float Fraction);

	/** Server only. Adds to max armor and shield (and the current values by the same amount). */
	void AddMaxArmorAndShield(float ArmorDelta, float ShieldDelta);

	/** Extra shield on top of the normal one (e.g. Shield Surge) that goes away after Duration seconds. */
	void AddTemporaryShield(float Amount, float Duration);
	/** Extra armor for a while (e.g. the Enforcer's Barrier). */
	void AddTemporaryArmor(float Amount, float Duration);
	/** Removes temporary shield/armor whose time is up. Server only; call every tick. */
	void TickTemporaryDefenses();

	/**
	 * Server only. Marks this combatant: for every PerBlocked damage its armor
	 * blocks during Duration seconds, it loses ArmorLoss armor.
	 */
	void ApplyMark(float Duration, float ArmorLoss, float PerBlocked);
	bool IsMarked() const;

	/** Cloaked combatants can't be targeted. */
	virtual bool IsCloaked() const { return false; }

	/** Chance (0 to 1) that a projectile aimed at it misses anyway (Units.csv Evasion). */
	virtual float GetEvasion() const { return 0.f; }
	/** Unit class (lower case: infantry, vehicle, drone...); empty for buildings and Cores. */
	virtual FString GetUnitClass() const { return FString(); }
	/** Extra hit chance (as a fraction, 0.5 = x1.5) this shooter gets against Victim. */
	virtual float GetAccuracyBonusAgainst(const AGridfallCombatant* Victim) const { return 0.f; }
	/** How far this shooter's misses land from the target (1 = normal). */
	virtual float GetMissSpread() const { return 1.f; }

	/** Server only. Called on the attacker or healer with the amount it did. */
	virtual void AwardExperience(float Amount) {}

	/** Server only. Pushes the combatant; only units move. */
	virtual void ApplyKnockback(const FVector& Velocity) {}

	EGridfallTeam GetTeam() const { return Team; }
	bool IsAlive() const { return Health > 0.f; }
	bool IsWounded() const { return IsAlive() && Health < MaxHealth; }
	float GetMaxHealth() const { return MaxHealth; }
	float GetHealth() const { return Health; }
	float GetShield() const { return Shield; }
	float GetMaxShield() const { return MaxShield; }
	float GetHealthFraction() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }
	bool IsFlying() const { return bIsFlying; }
	float GetCollisionRadius() const { return CollisionRadius; }
	float GetArmor() const { return Armor; }
	float GetMaxArmor() const { return MaxArmor; }

	/** How fast it's moving right now (units per second, along the ground). */
	float GetMeasuredSpeed() const { return MeasuredSpeed; }

	/** Point that shots travel to and from. */
	FVector GetAimPoint() const;

	/** How far it sees through the fog of war. */
	virtual float GetSightRange() const { return 0.f; }
	/** Name used to find per-unit sounds in Data/Sounds.csv (Fire:<name>); empty = generic sounds. */
	virtual FString GetSoundKey() const { return FString(); }

	/** Height of its "eyes" above the actor's location, for line of sight over hills and trees. */
	float GetEyeHeight() const { return BodyTopHeight; }

	/**
	 * Local only, never replicated: hides it from this machine's player
	 * because it's in the fog of war. Separate from cloaking.
	 */
	void SetFogHidden(bool bHide);
	bool IsFogHidden() const { return bFogHidden; }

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

	/**
	 * Swaps the placeholder box for a model, built once play has begun.
	 * If Visual names a mesh (Project Settings > Gridfall Visuals), that is
	 * used; otherwise the code-built model is.
	 */
	void SetModel(const FGridfallModel& InModel, const FGridfallVisual* InVisual = nullptr);

	/** Stretches the model, e.g. taller for upgraded buildings. */
	void SetModelScale(const FVector& Scale);

	/** Units turn to face where they walk and shoot; buildings stay put. */
	bool bTurnsToMove = false;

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

	/** Temporary shield added to MaxShield, and when it runs out (server only). */
	float TemporaryShield = 0.f;
	float TemporaryShieldEndTime = 0.f;
	float TemporaryArmor = 0.f;
	float TemporaryArmorEndTime = 0.f;

	UPROPERTY(Replicated)
	float MaxShield = 0.f;

	float CollisionRadius = 50.f;
	bool bIsFlying = false;
	FVector BodySize = FVector(100.f);
	float BodyBaseHeight = 0.f;
	float BodyCenterHeight = 50.f;
	float BodyTopHeight = 100.f;
	float BarWidth = 120.f;

	/** Server: team of whoever hit it last (for neutral camp rewards). */
	EGridfallTeam LastAttackerTeam = EGridfallTeam::None;

	/** Server: world time of the last hit, for shield recharge. */
	float LastDamageTime = -100.f;

	float MeasuredSpeed = 0.f;
	bool bFogHidden = false;
	FVector LastTickLocation = FVector::ZeroVector;
	bool bHasLastTickLocation = false;

	// Server: Railgunner's Mark.
	float MarkEndTime = -1.f;
	float MarkArmorLoss = 0.f;
	float MarkPerBlocked = 1.f;
	float MarkBlockedSoFar = 0.f;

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

private:
	void BuildModel();
	void DestroyModel();
	void ApplyModelColors(float FlashStrength);
	FLinearColor GetModelColor(EGridfallPartMaterial Slot) const;
	void UpdateArmorPlates(bool bAnimateLoss);
	void TickModel(float DeltaSeconds);
	void NotifyFired(const FVector& TargetLocation, bool bAbility = false);
	bool BuildVisualMesh();
	void TickVisualAnimation(float DeltaSeconds);
	UAnimSequence* GetVisualAnimation(uint8 State) const;

	UPROPERTY(VisibleAnywhere, Category = "Combatant")
	TObjectPtr<USceneComponent> ModelRoot;

	UPROPERTY()
	TObjectPtr<UStaticMesh> SphereMesh;

	/** One component per model part (a scene component for joints). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> ModelComponents;

	/** One material per EGridfallPartMaterial slot. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ModelMaterials;

	FGridfallModel Model;

	/** A mesh from Project Settings, used instead of the code-built model. */
	FGridfallVisual Visual;
	bool bUseVisual = false;

	UPROPERTY(Transient)
	TObjectPtr<UMeshComponent> VisualMesh;

	/** The imported model's neon materials, recolored to the team color. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> VisualGlowMaterials;

	void ApplyVisualTeamGlow();

	/** Team ring parts under imported models. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> TeamRingParts;

	uint8 VisualAnimState = 0;
	uint8 FiringAnimState = 0; // attack or ability animation, while AttackAnimTimeLeft > 0
	float AttackAnimTimeLeft = 0.f;
	int32 ArmorChunksLeft = 0;
	float CurrentSpeed = 0.f;

	bool bModelDirty = false;
	bool bHasModel = false;
	bool bSurfaceMaterial = false;
	TArray<int32> AnimatedParts;
	TArray<int32> ArmorPlateParts;
	FVector ModelScale = FVector::OneVector;

	// Animation state (cosmetic, on every machine).
	bool bFacingSet = false;
	float FacingYaw = 0.f;
	float DesiredYaw = 0.f;
	float AimYaw = 0.f;
	float TurretYaw = 0.f;
	float AimHoldTime = 0.f;
	float RecoilAlpha = 0.f;
	bool bPunchLeft = false;
	float WalkPhase = 0.f;
	float WalkAmount = 0.f;
	float ModelTime = 0.f;
	bool bHasLastLocation = false;
	FVector LastModelLocation = FVector::ZeroVector;
};

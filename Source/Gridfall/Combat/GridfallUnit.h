#pragma once

#include "CoreMinimal.h"
#include "Combat/GridfallCombatant.h"
#include "Core/GridfallContent.h"
#include "GridfallUnit.generated.h"

class AGridfallPlayerState;
class UPrimitiveComponent;
class UStaticMeshComponent;
struct FGridfallShot;

/** Server-side state of one extra ability (from an upgrade). */
struct FGridfallAbilityState
{
	float Cooldown = 0.f;
	int32 UsesLeft = -1; // -1 = unlimited
};

/**
 * A fully automated unit. On the server it picks a target, walks toward it,
 * attacks (or heals, for Medic Bots) and uses its signature ability.
 * Players never control units.
 */
UCLASS()
class GRIDFALL_API AGridfallUnit : public AGridfallCombatant
{
	GENERATED_BODY()

public:
	AGridfallUnit();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void ApplyKnockback(const FVector& Velocity) override;

	/**
	 * Server only. Call between SpawnActorDeferred and FinishSpawning.
	 * PowerScale comes from building upgrades. Owner earns this unit's XP and
	 * decides its upgrades; SquadMember is 1..squad size (0 if not in a squad).
	 */
	void InitUnit(EGridfallTeam InTeam, int32 InUnitType, float InPowerScale, AGridfallPlayerState* InOwner = nullptr, int32 InSquadMember = 0,
		const TArray<int32>* UpgradeOverride = nullptr);

	/**
	 * Server only. Spawns one squad of InUnitType side by side, FrontOffset in
	 * front of Origin (toward the enemy), assigned to fight in InLane
	 * (0 left, 1 middle, 2 right). Spawned units are added to OutUnits if given.
	 */
	static void SpawnSquad(UWorld* World, EGridfallTeam InTeam, int32 InUnitType, float InPowerScale, AGridfallPlayerState* InOwner,
		const FVector& Origin, float FrontOffset, int32 InLane, TArray<AGridfallUnit*>* OutUnits = nullptr, const TArray<int32>* UpgradeOverride = nullptr);

	/** Which lane it fights in (0 left, 1 middle, 2 right). */
	void SetLane(int32 InLane) { Lane = InLane; }

	/** Sideways position in its lane while marching (0 = centre line), so units spread across the lane. */
	void SetLaneOffset(float InOffset) { LaneOffset = InOffset; bLaneOffsetSet = true; }
	int32 GetLane() const { return Lane; }

	/** Server only. Sandbox: takes the (just edited) tunable stats from its unit type, keeping its health fraction. */
	void SandboxRefreshStats();

	/** Server only. Applies a picked upgrade to this living unit (if it's for this squad member). */
	void ApplyUnitUpgrade(const FGridfallUnitUpgradeSpec& Upgrade);

	int32 GetUnitType() const { return UnitType; }
	/** Its current stats, upgrades included (on the server; clients see the base stats). */
	const FGridfallUnitSpec& GetSpec() const { return Spec; }
	int32 GetUpgradeCount() const { return AppliedUpgrades.Num(); }
	bool IsHealer() const { return bHasSpec && Spec.bHealer; }
	AGridfallPlayerState* GetOwnerState() const { return OwnerState.Get(); }

	virtual bool IsCloaked() const override { return bCloaked; }
	virtual float GetEvasion() const override;
	virtual FString GetUnitClass() const override { return bHasSpec ? Spec.UnitClass : FString(); }
	virtual float GetAccuracyBonusAgainst(const AGridfallCombatant* Victim) const override;
	virtual float GetMissSpread() const override { return bHasSpec ? Spec.MissSpread : 1.f; }

	/**
	 * Server only. If an enemy Shield Drone's dome covers where Shot lands but not
	 * where it was fired from, the dome soaks it up: the shot stops at the dome's edge.
	 */
	static void InterceptWithDomes(UWorld* World, FGridfallShot& Shot);
	virtual float GetSightRange() const override { return bHasSpec ? Spec.Sight : 0.f; }
	virtual FString GetSoundKey() const override { return bHasSpec ? Spec.Name : FString(); }
	virtual void AwardExperience(float Amount) override;

protected:
	virtual float ModifyIncomingDamage(float Amount) const override;

	/** Server: targeting, moving and fighting. */
	void TickBehavior(float DeltaSeconds);

	/** Server: with nothing to fight, walk up the unit's lane toward the enemy base. */
	void MarchAlongLane(float DeltaSeconds);

	/** Move speed right now: slower in the river and mud (flyers aren't affected). */
	float GetCurrentMoveSpeed() const;

	/** Server: keeps the unit on the ground as it walks over hills (flyers keep their height above it). */
	void SnapToGround();

	UFUNCTION()
	void OnRep_UnitType();

	/** Changes Spec for an upgrade. Returns false if it's for another squad member. */
	bool ApplyUpgradeToSpec(const FGridfallUnitUpgradeSpec& Upgrade);
	void ResetAbilityState();

	/** Makes sure every extra ability has its state; with bResetAll, starts them all fresh. */
	void SyncExtraAbilityState(bool bResetAll);

	/** Extra abilities from upgrades: each fires on its own cooldown. */
	void TickExtraAbilities(AGridfallCombatant* CurrentTarget, float EdgeDistance);

	/**
	 * Flare, LayMines and Summon, which work the same as a main ability or an
	 * extra one. Returns true if it was used.
	 */
	bool UseUtilityAbility(EGridfallAbility Ability, const TMap<FString, FString>& Settings, float& Cooldown, int32& UsesLeft,
		AGridfallCombatant* CurrentTarget, float EdgeDistance);

	static int32 GetStartingUses(EGridfallAbility Ability, const TMap<FString, FString>& Settings);

	void SummonUnits(const TMap<FString, FString>& Settings);
	void UpdateCloakVisibility();

	void ApplySpec();
	void FindTarget();
	void FindHealTarget();
	FVector ComputeSeparation() const;
	float GetAttackSpeedMultiplier() const;

	void Attack(AGridfallCombatant* Victim);

	/** Seconds until the next attack: the normal interval, or Burst's short gaps and long reload. */
	float NextAttackCooldown();
	void TickRegen(float DeltaSeconds);
	/** Fires one ArmCannon shot at a target (also each shot of a salvo). */
	void FireArmCannonShot(AGridfallCombatant* Victim);

	/** Server: Shield Drone dome recharge and the Transporter's protective shell, every frame. */
	void TickAuras(float DeltaSeconds);

	/** Shows or hides the Shield Drone's dome on this machine. */
	void UpdateDomeVisual();

	UFUNCTION()
	void OnRep_DomeUp();
	void FirePiercingShot(AGridfallCombatant* Victim, float Damage);

	/** Returns true if the ability took over this frame (so the normal move/attack is skipped). */
	bool TickAbility(float DeltaSeconds, AGridfallCombatant* CurrentTarget, float EdgeDistance);
	void Explode();

	UPROPERTY(ReplicatedUsing = OnRep_UnitType)
	int32 UnitType = INDEX_NONE;

	/** Cloaked units can't be targeted and are invisible to the other team. */
	UPROPERTY(Replicated)
	bool bCloaked = false;
	bool bHiddenByCloak = false;

	/** Parts this machine hid because the unit is cloaked, to show again later. */
	TArray<TWeakObjectPtr<UPrimitiveComponent>> CloakHiddenParts;

	/** Server only. */
	TWeakObjectPtr<AGridfallPlayerState> OwnerState;
	int32 SquadMember = 0;
	int32 SummonsLeft = 0;      // uses left of the main ability (-1 = unlimited)
	TArray<FGridfallAbilityState> ExtraAbilityState;

	FGridfallUnitSpec Spec;
	bool bHasSpec = false;
	float PowerScale = 1.f;

	TWeakObjectPtr<AGridfallCombatant> Target;
	bool bHadTarget = false;

	/** Lane it fights in (0 left, 1 middle, 2 right); set from where it spawned. */
	int32 Lane = INDEX_NONE;
	float LaneOffset = 0.f;
	bool bLaneOffsetSet = false;
	FVector MarchPoint = FVector::ZeroVector;
	TArray<TWeakObjectPtr<AGridfallUnit>> NearbyFriends;

	float RetargetTimer = 0.f;
	float AttackCooldown = 0.f;
	float AbilityCooldown = 0.f;

	/** The target it last started aiming at, and how long until it's lined up (Units.csv AimTime). */
	TWeakObjectPtr<AGridfallCombatant> AimedTarget;
	float AimTimeLeft = 0.f;
	bool IsAimed() const { return AimTimeLeft <= 0.f; }

	// Ability state (server).
	bool bCharging = false;
	float ChargeTimeLeft = 0.f;
	bool bDiving = false;

	FVector KnockbackVelocity = FVector::ZeroVector;

	// Burst: shots fired so far in the current burst.
	int32 BurstShotsFired = 0;
	int32 MagazineShotsFired = 0;
	/** Upgrade ids applied to this unit (so the sandbox can rebuild its stats). */
	TArray<int32> AppliedUpgrades;
	float RegenPending = 0.f;
	float RegenTimer = 0.f;
	float FireRateBoost = 0.f;      // Jetpack: +this fraction attack speed...
	float FireRateBoostLeft = 0.f;  // ...for this many more seconds
	bool bJetpackAirborne = false;  // flying while the Jetpack boost lasts
	int32 SalvoShotsLeft = 0;       // ArmCannon with Shots > 1: shots still to fire in this salvo
	float SalvoTimer = 0.f;

	// DomeShield (Shield Drone).
	UPROPERTY(ReplicatedUsing = OnRep_DomeUp)
	bool bDomeUp = false;
	float DomeHealth = 0.f;
	float DomeRechargeLeft = 0.f;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> DomeMesh;

	// Deploy (Bunker): 0 = on the move, 1 = setting up, 2 = deployed (stays put).
	UPROPERTY(Replicated)
	uint8 DeployState = 0;
	float DeployTimeLeft = 0.f;

	// Transport (Transporter).
	bool bUnloaded = false;
	float ShellPulseTimer = 0.f;
	float ShellVisualTimer = 0.f;

	// Protection from a nearby Transporter's shell (any unit).
	float ShellTimeLeft = 0.f;
	float ShellReduction = 0.f;
};

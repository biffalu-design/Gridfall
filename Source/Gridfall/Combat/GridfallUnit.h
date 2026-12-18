#pragma once

#include "CoreMinimal.h"
#include "Combat/GridfallCombatant.h"
#include "Core/GridfallContent.h"
#include "GridfallUnit.generated.h"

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

	/** Server only. Call between SpawnActorDeferred and FinishSpawning. PowerScale comes from building upgrades. */
	void InitUnit(EGridfallTeam InTeam, int32 InUnitType, float InPowerScale);

	int32 GetUnitType() const { return UnitType; }
	bool IsHealer() const { return bHasSpec && Spec.bHealer; }

protected:
	virtual float ModifyIncomingDamage(float Amount) const override;

	UFUNCTION()
	void OnRep_UnitType();

	void ApplySpec();
	void FindTarget();
	void FindHealTarget();
	FVector ComputeSeparation() const;
	float GetAttackSpeedMultiplier() const;

	void Attack(AGridfallCombatant* Victim);
	void FirePiercingShot(AGridfallCombatant* Victim, float Damage);

	/** Returns true if the ability took over this frame (so the normal move/attack is skipped). */
	bool TickAbility(float DeltaSeconds, AGridfallCombatant* CurrentTarget, float EdgeDistance);
	void Explode();

	UPROPERTY(ReplicatedUsing = OnRep_UnitType)
	int32 UnitType = INDEX_NONE;

	FGridfallUnitSpec Spec;
	bool bHasSpec = false;
	float PowerScale = 1.f;

	TWeakObjectPtr<AGridfallCombatant> Target;
	TArray<TWeakObjectPtr<AGridfallUnit>> NearbyFriends;

	float RetargetTimer = 0.f;
	float AttackCooldown = 0.f;
	float AbilityCooldown = 0.f;

	// Ability state (server).
	bool bCharging = false;
	float ChargeTimeLeft = 0.f;
	bool bDiving = false;

	FVector KnockbackVelocity = FVector::ZeroVector;
};

#pragma once

#include "CoreMinimal.h"
#include "Combat/GridfallCombatant.h"
#include "Core/GridfallContent.h"
#include "GridfallUnit.generated.h"

/**
 * A fully automated unit. On the server it picks a target, walks toward it
 * and attacks (or heals, for Medic Bots). Players never control units.
 */
UCLASS()
class GRIDFALL_API AGridfallUnit : public AGridfallCombatant
{
	GENERATED_BODY()

public:
	AGridfallUnit();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Call between SpawnActorDeferred and FinishSpawning. PowerScale comes from building upgrades. */
	void InitUnit(EGridfallTeam InTeam, int32 InUnitType, float InPowerScale);

	int32 GetUnitType() const { return UnitType; }

protected:
	virtual float ModifyIncomingDamage(float Amount) const override;

	UFUNCTION()
	void OnRep_UnitType();

	void ApplySpec();
	void FindTarget();
	void FindHealTarget();
	FVector ComputeSeparation() const;
	float GetAttackSpeedMultiplier() const;

	UPROPERTY(ReplicatedUsing = OnRep_UnitType)
	int32 UnitType = INDEX_NONE;

	FGridfallUnitSpec Spec;
	bool bHasSpec = false;
	float PowerScale = 1.f;

	TWeakObjectPtr<AGridfallCombatant> Target;
	TArray<TWeakObjectPtr<AGridfallUnit>> NearbyFriends;

	float RetargetTimer = 0.f;
	float AttackCooldown = 0.f;
};

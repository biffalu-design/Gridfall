#pragma once

#include "CoreMinimal.h"
#include "Combat/GridfallCombatant.h"
#include "Core/GridfallContent.h"
#include "Engine/NetSerialization.h"
#include "GridfallUnit.generated.h"

/**
 * A fully automated unit. On the server it picks a target, walks toward it
 * and attacks. Players never control units.
 */
UCLASS()
class GRIDFALL_API AGridfallUnit : public AGridfallCombatant
{
	GENERATED_BODY()

public:
	AGridfallUnit();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Call between SpawnActorDeferred and FinishSpawning. */
	void InitUnit(EGridfallTeam InTeam, int32 InUnitType);

protected:
	UFUNCTION()
	void OnRep_UnitType();

	/** Shows a shot to every player. Cosmetic only. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShowShot(FVector_NetQuantize From, FVector_NetQuantize To);

	void ApplySpec();
	void FindTarget();
	FVector ComputeSeparation() const;

	UPROPERTY(ReplicatedUsing = OnRep_UnitType)
	int32 UnitType = INDEX_NONE;

	FGridfallUnitSpec Spec;
	bool bHasSpec = false;

	TWeakObjectPtr<AGridfallCombatant> Target;
	TArray<TWeakObjectPtr<AGridfallUnit>> NearbyFriends;

	float RetargetTimer = 0.f;
	float AttackCooldown = 0.f;
};

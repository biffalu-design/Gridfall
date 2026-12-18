#pragma once

#include "CoreMinimal.h"
#include "Combat/GridfallCombatant.h"
#include "GridfallNeutral.generated.h"

/**
 * A neutral camp in a side lane (Data/Neutrals.csv). Shoots at both teams'
 * units in range. When destroyed, the team that landed the last hit gets
 * the camp's reward, and the game mode brings the camp back later.
 */
UCLASS()
class GRIDFALL_API AGridfallNeutral : public AGridfallCombatant
{
	GENERATED_BODY()

public:
	AGridfallNeutral();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Call between SpawnActorDeferred and FinishSpawning. */
	void InitNeutral(int32 InNeutralType, int32 InSpotIndex);

	int32 GetNeutralType() const { return NeutralType; }

protected:
	virtual void BeginPlay() override;
	virtual void OnDeath() override;

private:
	void ApplySpec();
	void TickTurret(float DeltaSeconds);

	UFUNCTION()
	void OnRep_NeutralType();

	UPROPERTY(ReplicatedUsing = OnRep_NeutralType)
	int32 NeutralType = INDEX_NONE;

	/** Which spot on the map it holds, so the game mode can respawn it there. */
	int32 SpotIndex = INDEX_NONE;

	bool bModelSet = false;
	float TurretCooldown = 0.f;
};

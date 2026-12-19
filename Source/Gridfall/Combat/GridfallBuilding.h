#pragma once

#include "CoreMinimal.h"
#include "Combat/GridfallCombatant.h"
#include "GridfallBuilding.generated.h"

class AGridfallPlayerState;

/**
 * A placed building. Most spawn a unit type on a timer; turrets shoot
 * instead. Can be upgraded and sold by the player who placed it.
 */
UCLASS()
class GRIDFALL_API AGridfallBuilding : public AGridfallCombatant
{
	GENERATED_BODY()

public:
	AGridfallBuilding();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float GetSightRange() const override;

	/** Server only. Call between SpawnActorDeferred and FinishSpawning. */
	void InitBuilding(EGridfallTeam InTeam, int32 InBuildingType, int32 InCardId, AGridfallPlayerState* InOwner);

	/** Server only. Raises the level by one. */
	void ApplyUpgrade(float EnergySpent);

	int32 GetBuildingType() const { return BuildingType; }
	int32 GetCardId() const { return CardId; }
	int32 GetLevel() const { return Level; }
	AGridfallPlayerState* GetOwnerState() const { return OwnerState; }

	/** Energy to reach the next level, or -1 at max level. */
	int32 GetUpgradeCost() const;

	/** Energy returned if sold now. */
	int32 GetSellValue() const;

	/** Multiplier on health, damage and spawn speed from upgrades. */
	float GetPowerScale() const;

protected:
	UFUNCTION()
	void OnRep_BuildingType();

	UFUNCTION()
	void OnRep_Level();

	void ApplySpec();
	void SpawnUnit();
	void TickTurret(float DeltaSeconds);

	UPROPERTY(ReplicatedUsing = OnRep_BuildingType)
	int32 BuildingType = INDEX_NONE;

	UPROPERTY(Replicated)
	int32 CardId = INDEX_NONE;

	UPROPERTY(ReplicatedUsing = OnRep_Level)
	int32 Level = 1;

	UPROPERTY(Replicated)
	TObjectPtr<AGridfallPlayerState> OwnerState;

	/** Server only: total energy put into this building, for the sell refund. */
	float TotalInvested = 0.f;

	/** Seconds until the next unit. The first one comes out quickly. */
	float SpawnTimer = 2.f;
	float TurretCooldown = 0.f;
	/** Repair buildings: time until the next repair tick, and until the next visible pulse. */
	float RepairTimer = 0.f;
	float RepairPulseTimer = 0.f;
	void TickRepair(float DeltaSeconds);

	/** Which building type the current model was built for. */
	int32 ModelBuildingType = INDEX_NONE;
};

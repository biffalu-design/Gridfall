#pragma once

#include "CoreMinimal.h"
#include "Combat/GridfallCombatant.h"
#include "GridfallBuilding.generated.h"

/** A placed building. Spawns its unit type on a timer until destroyed. */
UCLASS()
class GRIDFALL_API AGridfallBuilding : public AGridfallCombatant
{
	GENERATED_BODY()

public:
	AGridfallBuilding();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Call between SpawnActorDeferred and FinishSpawning. */
	void InitBuilding(EGridfallTeam InTeam, int32 InBuildingType, AController* InOwningController);

	int32 GetBuildingType() const { return BuildingType; }
	AController* GetOwningController() const { return OwningController.Get(); }

protected:
	UFUNCTION()
	void OnRep_BuildingType();

	void ApplySpec();
	void SpawnUnit();

	UPROPERTY(ReplicatedUsing = OnRep_BuildingType)
	int32 BuildingType = INDEX_NONE;

	TWeakObjectPtr<AController> OwningController;

	/** Seconds until the next unit. The first one comes out quickly. */
	float SpawnTimer = 2.f;
};

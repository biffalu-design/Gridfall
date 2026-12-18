#pragma once

#include "CoreMinimal.h"
#include "Combat/GridfallCombatant.h"
#include "GridfallCore.generated.h"

/** A team's Core. Destroy the enemy's to win the match. */
UCLASS()
class GRIDFALL_API AGridfallCore : public AGridfallCombatant
{
	GENERATED_BODY()

public:
	AGridfallCore();

	virtual float GetSightRange() const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Level from Data/Core.csv: decides what each wave spawns and how often. */
	int32 GetCoreLevel() const { return CoreLevel; }

	/** Energy to reach the next level, or -1 at max level. */
	int32 GetUpgradeCost() const;

	/** Server only. Raises the level by one. */
	void ApplyCoreUpgrade();

protected:
	virtual void BeginPlay() override;
	virtual void OnDeath() override;

private:
	/** Server: sends out a wave into the middle lane. */
	void SpawnWave();

	UPROPERTY(Replicated)
	int32 CoreLevel = 1;

	float WaveTimer = 0.f;
};

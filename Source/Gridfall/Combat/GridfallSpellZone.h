#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/GridfallTypes.h"
#include "GridfallSpellZone.generated.h"

/**
 * The area a targeted spell card lands on (Cards.csv SpellEffect, Radius,
 * Amount, Delay, EffectDuration). The server applies the effect; every
 * machine draws pulsing rings so players can see the area.
 *
 *  Damage: Amount damage to enemies inside (per second while it lasts, if it has a duration)
 *  EMP:    knocks out up to Amount shield on enemies inside
 *  Smoke:  shots at anything inside miss Amount % more often
 *  Heal:   your team's units and buildings inside heal Amount per second
 *  Slow:   enemy units inside move Amount % slower
 */
UCLASS()
class GRIDFALL_API AGridfallSpellZone : public AActor
{
	GENERATED_BODY()

public:
	AGridfallSpellZone();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server only. Call between SpawnActorDeferred and FinishSpawning. */
	void InitZone(EGridfallTeam InTeam, int32 InCardId, class AGridfallPlayerState* InCaster);

	/** Extra miss chance (0..1) for a shot at a target standing here (Smoke spells). */
	static float GetSmokeMissChance(const UWorld* World, const FVector& Location);

	/** Move speed multiplier for a unit of UnitTeam standing here (Slow spells cast by its enemies). */
	static float GetSlowMultiplier(const UWorld* World, const FVector& Location, EGridfallTeam UnitTeam);

	bool IsActive() const { return Age >= Delay && Age < Delay + FMath::Max(Duration, 0.01f); }

private:
	void ApplyOnce();
	void ApplyOverTime(float Seconds);
	void DrawArea(bool bLanding);
	bool IsInside(const AActor* Actor) const;

	UPROPERTY(Replicated)
	EGridfallTeam Team = EGridfallTeam::None;

	UPROPERTY(Replicated)
	uint8 EffectValue = 0;

	UPROPERTY(Replicated)
	float Radius = 600.f;

	UPROPERTY(Replicated)
	float Amount = 0.f;

	UPROPERTY(Replicated)
	float Delay = 0.f;

	UPROPERTY(Replicated)
	float Duration = 0.f;

	TWeakObjectPtr<class AGridfallPlayerState> Caster;
	float Age = 0.f;
	float PulseTimer = 0.f;
	float ApplyTimer = 0.f;
	bool bLanded = false;
};

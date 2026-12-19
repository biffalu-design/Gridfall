#include "Combat/GridfallSpellZone.h"

#include "Combat/GridfallCombatant.h"
#include "Combat/GridfallEffects.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallSound.h"
#include "Core/GridfallPlayerState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** How often over-time effects (heal, damage per second) are applied. */
	constexpr float ApplyInterval = 0.5f;
	/** How often the area's ring pulses on screen. */
	constexpr float PulseInterval = 0.8f;
}

AGridfallSpellZone::AGridfallSpellZone()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AGridfallSpellZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallSpellZone, Team);
	DOREPLIFETIME(AGridfallSpellZone, EffectValue);
	DOREPLIFETIME(AGridfallSpellZone, Radius);
	DOREPLIFETIME(AGridfallSpellZone, Amount);
	DOREPLIFETIME(AGridfallSpellZone, Delay);
	DOREPLIFETIME(AGridfallSpellZone, Duration);
}

void AGridfallSpellZone::InitZone(EGridfallTeam InTeam, int32 InCardId, AGridfallPlayerState* InCaster)
{
	Team = InTeam;
	Caster = InCaster;
	if (const FGridfallCardSpec* Card = GridfallContent::FindCard(InCardId))
	{
		EffectValue = static_cast<uint8>(Card->SpellEffect);
		Radius = Card->Radius;
		Amount = Card->Amount;
		Delay = Card->Delay;
		Duration = Card->EffectDuration;
	}
}

bool AGridfallSpellZone::IsInside(const AActor* Actor) const
{
	return Actor && FVector::Dist2D(Actor->GetActorLocation(), GetActorLocation()) <= Radius;
}

void AGridfallSpellZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;

	// Rings on every machine: dim while the spell is on its way, bright once it lands.
	PulseTimer -= DeltaSeconds;
	const bool bLandingNow = !bLanded && Age >= Delay;
	if (PulseTimer <= 0.f || bLandingNow)
	{
		PulseTimer = PulseInterval;
		if (Age < Delay + FMath::Max(Duration, 0.01f))
		{
			DrawArea(bLandingNow);
		}
	}

	if (bLandingNow)
	{
		bLanded = true;
		const FString SpellSound = FString::Printf(TEXT("Spell:%s"), *GridfallContent::GetSpellEffectName(static_cast<EGridfallSpellEffect>(EffectValue)));
		GridfallSound::PlayAt(this, GetActorLocation(), { *SpellSound, TEXT("Spell") });
		if (HasAuthority())
		{
			ApplyOnce();
		}
	}

	if (HasAuthority() && IsActive() && Duration > 0.f)
	{
		ApplyTimer -= DeltaSeconds;
		if (ApplyTimer <= 0.f)
		{
			ApplyTimer += ApplyInterval;
			ApplyOverTime(ApplyInterval);
		}
	}

	if (HasAuthority() && Age > Delay + Duration + 1.f)
	{
		Destroy();
	}
}

void AGridfallSpellZone::DrawArea(bool bLanding)
{
	UWorld* World = GetWorld();
	const EGridfallSpellEffect Effect = static_cast<EGridfallSpellEffect>(EffectValue);
	FLinearColor Color = GridfallContent::GetSpellColor(Effect);
	if (Age < Delay)
	{
		Color *= 0.4f; // incoming
	}
	const FVector Center = GetActorLocation() + FVector(0.f, 0.f, 20.f);
	AGridfallEffect::SpawnPulse(World, Center, Radius, Color);
	if (bLanding && (Effect == EGridfallSpellEffect::Damage || Effect == EGridfallSpellEffect::EMP))
	{
		AGridfallEffect::SpawnExplosion(World, Center, Radius, Color);
	}
}

void AGridfallSpellZone::ApplyOnce()
{
	const EGridfallSpellEffect Effect = static_cast<EGridfallSpellEffect>(EffectValue);
	if (Duration > 0.f || (Effect != EGridfallSpellEffect::Damage && Effect != EGridfallSpellEffect::EMP))
	{
		return; // over-time spells work in ApplyOverTime
	}
	for (TActorIterator<AGridfallCombatant> It(GetWorld()); It; ++It)
	{
		AGridfallCombatant* Victim = *It;
		if (!Victim->IsAlive() || Victim->GetTeam() == Team || !IsInside(Victim))
		{
			continue;
		}
		if (Effect == EGridfallSpellEffect::Damage)
		{
			Victim->ReceiveCombatDamage(Amount);
		}
		else
		{
			Victim->DrainShield(Amount);
		}
	}
}

void AGridfallSpellZone::ApplyOverTime(float Seconds)
{
	const EGridfallSpellEffect Effect = static_cast<EGridfallSpellEffect>(EffectValue);
	if (Effect != EGridfallSpellEffect::Damage && Effect != EGridfallSpellEffect::Heal && Effect != EGridfallSpellEffect::EMP)
	{
		return; // Smoke and Slow are read by the shots and units themselves
	}
	for (TActorIterator<AGridfallCombatant> It(GetWorld()); It; ++It)
	{
		AGridfallCombatant* Body = *It;
		if (!Body->IsAlive() || !IsInside(Body))
		{
			continue;
		}
		const bool bFriendly = Body->GetTeam() == Team;
		if (Effect == EGridfallSpellEffect::Heal && bFriendly)
		{
			Body->ReceiveHealing(Amount * Seconds);
		}
		else if (Effect == EGridfallSpellEffect::Damage && !bFriendly)
		{
			Body->ReceiveCombatDamage(Amount * Seconds);
		}
		else if (Effect == EGridfallSpellEffect::EMP && !bFriendly)
		{
			Body->DrainShield(Amount * Seconds);
		}
	}
}

float AGridfallSpellZone::GetSmokeMissChance(const UWorld* World, const FVector& Location)
{
	float Miss = 0.f;
	if (!World)
	{
		return Miss;
	}
	for (TActorIterator<AGridfallSpellZone> It(const_cast<UWorld*>(World)); It; ++It)
	{
		const AGridfallSpellZone* Zone = *It;
		if (static_cast<EGridfallSpellEffect>(Zone->EffectValue) == EGridfallSpellEffect::Smoke && Zone->IsActive()
			&& FVector::Dist2D(Location, Zone->GetActorLocation()) <= Zone->Radius)
		{
			Miss = FMath::Max(Miss, Zone->Amount / 100.f);
		}
	}
	return FMath::Clamp(Miss, 0.f, 0.95f);
}

float AGridfallSpellZone::GetSlowMultiplier(const UWorld* World, const FVector& Location, EGridfallTeam UnitTeam)
{
	float Slow = 0.f;
	if (!World)
	{
		return 1.f;
	}
	for (TActorIterator<AGridfallSpellZone> It(const_cast<UWorld*>(World)); It; ++It)
	{
		const AGridfallSpellZone* Zone = *It;
		if (static_cast<EGridfallSpellEffect>(Zone->EffectValue) == EGridfallSpellEffect::Slow && Zone->IsActive()
			&& Zone->Team != UnitTeam && FVector::Dist2D(Location, Zone->GetActorLocation()) <= Zone->Radius)
		{
			Slow = FMath::Max(Slow, Zone->Amount / 100.f);
		}
	}
	return 1.f - FMath::Clamp(Slow, 0.f, 0.9f);
}

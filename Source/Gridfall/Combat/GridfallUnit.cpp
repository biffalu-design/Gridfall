#include "Combat/GridfallUnit.h"

#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCore.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallGameState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr float RetargetInterval = 0.3f;
	constexpr float FlyingHeight = 450.f;
	constexpr float FriendCheckRadius = 300.f;
	constexpr float KnockbackDecay = 6.f;
}

AGridfallUnit::AGridfallUnit()
{
	SetReplicateMovement(true);
	bTurnsToMove = true;
}

void AGridfallUnit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallUnit, UnitType);
}

void AGridfallUnit::InitUnit(EGridfallTeam InTeam, int32 InUnitType, float InPowerScale)
{
	UnitType = InUnitType;
	PowerScale = FMath::Max(0.1f, InPowerScale);
	ApplySpec();

	if (bHasSpec)
	{
		SetTeamAndDefenses(InTeam, Spec.MaxHealth * PowerScale, Spec.MaxArmor * PowerScale, Spec.MaxShield * PowerScale);
		// Stagger abilities so a wave doesn't fire them all at once.
		AbilityCooldown = FMath::FRandRange(0.3f, 1.f) * Spec.AbilityCooldown;
	}
	else
	{
		SetTeamAndDefenses(InTeam, 100.f, 0.f, 0.f);
	}

	RetargetTimer = FMath::FRandRange(0.f, RetargetInterval);
}

void AGridfallUnit::OnRep_UnitType()
{
	ApplySpec();
}

void AGridfallUnit::ApplySpec()
{
	if (const FGridfallUnitSpec* Found = GridfallContent::FindUnit(UnitType))
	{
		Spec = *Found;
		bHasSpec = true;
		bIsFlying = Spec.bFlying;
		SetBodyShape(Spec.bCylinder, Spec.BodySize, Spec.bFlying ? FlyingHeight : 0.f);
		SetModel(GridfallModels::GetUnitModel(UnitType), UGridfallVisualSettings::FindUnit(UnitType));
	}
}

void AGridfallUnit::ApplyKnockback(const FVector& Velocity)
{
	if (HasAuthority() && !bIsFlying)
	{
		KnockbackVelocity += Velocity;
	}
}

void AGridfallUnit::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!HasAuthority() || !IsAlive() || !bHasSpec)
	{
		return;
	}

	const AGridfallGameState* GameState = GetWorld()->GetGameState<AGridfallGameState>();
	if (GameState && GameState->IsMatchOver())
	{
		return;
	}

	AttackCooldown -= DeltaSeconds;
	AbilityCooldown -= DeltaSeconds;
	RetargetTimer -= DeltaSeconds;

	// Knockback slides the unit and fades out.
	if (!KnockbackVelocity.IsNearlyZero(5.f))
	{
		SetActorLocation(GetActorLocation() + KnockbackVelocity * DeltaSeconds);
		KnockbackVelocity *= FMath::Max(0.f, 1.f - KnockbackDecay * DeltaSeconds);
		return; // staggered while being knocked back
	}
	KnockbackVelocity = FVector::ZeroVector;

	// Don't switch targets mid-charge or mid-dive.
	const bool bCommitted = bCharging || bDiving;
	if (!bCommitted && (RetargetTimer <= 0.f || !Target.IsValid() || !Target->IsAlive()))
	{
		if (Spec.bHealer)
		{
			FindHealTarget();
		}
		else
		{
			FindTarget();
		}
		RetargetTimer = RetargetInterval;
	}

	AGridfallCombatant* CurrentTarget = Target.Get();
	if (!CurrentTarget || !CurrentTarget->IsAlive())
	{
		bCharging = false;
		bDiving = false;
		return;
	}

	FVector ToTarget = CurrentTarget->GetActorLocation() - GetActorLocation();
	ToTarget.Z = 0.f;
	const float EdgeDistance = ToTarget.Size() - CurrentTarget->GetCollisionRadius() - CollisionRadius;

	if (TickAbility(DeltaSeconds, CurrentTarget, EdgeDistance))
	{
		return;
	}

	if (EdgeDistance > Spec.Range)
	{
		FVector Direction = ToTarget.GetSafeNormal() + ComputeSeparation();
		Direction.Z = 0.f;
		Direction = Direction.GetSafeNormal();
		SetActorLocation(GetActorLocation() + Direction * Spec.MoveSpeed * DeltaSeconds);
	}
	else if (AttackCooldown <= 0.f)
	{
		AttackCooldown = Spec.AttackInterval / GetAttackSpeedMultiplier();
		Attack(CurrentTarget);
	}
}

void AGridfallUnit::Attack(AGridfallCombatant* Victim)
{
	const float Amount = Spec.Damage * PowerScale;

	if (Spec.bHealer)
	{
		// Medics only spend a heal when someone actually needs it.
		if (Victim->IsWounded())
		{
			MulticastShowBeam(GetAimPoint(), Victim->GetAimPoint(), FLinearColor(0.2f, 1.f, 0.35f), 14.f);
			Victim->ReceiveHealing(Amount);
		}
		return;
	}

	if (Spec.Ability == EGridfallAbility::PiercingShot)
	{
		FirePiercingShot(Victim, Amount);
		return;
	}

	if (Spec.ProjectileSpeed <= 0.f)
	{
		// Melee: a short, thick flash and an immediate hit.
		MulticastShowBeam(GetAimPoint(), Victim->GetAimPoint(), FLinearColor(1.f, 0.85f, 0.5f), 40.f);
		Victim->ReceiveCombatDamage(Amount);
		return;
	}

	FGridfallShot Shot;
	Shot.From = GetAimPoint();
	Shot.To = Victim->GetAimPoint();
	Shot.Target = Victim;
	Shot.Speed = Spec.ProjectileSpeed;
	Shot.Damage = Amount;
	Shot.SplashRadius = Spec.SplashRadius;
	Shot.Team = Team;
	Shot.Style = EGridfallShotStyle::Bullet;
	MulticastFireProjectile(Shot);
}

void AGridfallUnit::FirePiercingShot(AGridfallCombatant* Victim, float Damage)
{
	// The slug flies through the target and on to the end of its range,
	// hitting every ground enemy along the line.
	const FVector Start = GetAimPoint();
	FVector Direction = Victim->GetAimPoint() - Start;
	Direction.Z = 0.f;
	Direction = Direction.GetSafeNormal();
	const FVector End = Start + Direction * (Spec.Range + CollisionRadius + 300.f);

	TArray<AGridfallCombatant*> Hits;
	for (TActorIterator<AGridfallCombatant> It(GetWorld()); It; ++It)
	{
		AGridfallCombatant* Other = *It;
		if (!Other->IsAlive() || Other->IsFlying() || Other->GetTeam() == Team || Other->GetTeam() == EGridfallTeam::None)
		{
			continue;
		}
		const FVector Closest = FMath::ClosestPointOnSegment(Other->GetActorLocation(), FVector(Start.X, Start.Y, Other->GetActorLocation().Z), FVector(End.X, End.Y, Other->GetActorLocation().Z));
		if (FVector::Dist2D(Closest, Other->GetActorLocation()) <= GridfallContent::PierceWidth + Other->GetCollisionRadius())
		{
			Hits.Add(Other);
		}
	}
	Hits.AddUnique(Victim);

	MulticastShowBeam(Start, End, FLinearColor(0.5f, 0.9f, 1.f), 22.f);
	for (AGridfallCombatant* Hit : Hits)
	{
		Hit->ReceiveCombatDamage(Damage);
	}
}

bool AGridfallUnit::TickAbility(float DeltaSeconds, AGridfallCombatant* CurrentTarget, float EdgeDistance)
{
	FVector ToTarget = CurrentTarget->GetActorLocation() - GetActorLocation();
	ToTarget.Z = 0.f;
	const FVector Direction = ToTarget.GetSafeNormal();

	switch (Spec.Ability)
	{
	case EGridfallAbility::FragGrenade:
		if (AbilityCooldown <= 0.f && !CurrentTarget->IsFlying() && EdgeDistance <= GridfallContent::GrenadeRange)
		{
			AbilityCooldown = Spec.AbilityCooldown;

			FGridfallShot Shot;
			Shot.From = GetAimPoint();
			Shot.To = CurrentTarget->GetActorLocation();
			Shot.Target = nullptr; // lands where it was thrown
			Shot.Speed = 1300.f;
			Shot.Damage = GridfallContent::GrenadeDamage * PowerScale;
			Shot.SplashRadius = GridfallContent::GrenadeRadius;
			Shot.Knockback = 350.f;
			Shot.Team = Team;
			Shot.Style = EGridfallShotStyle::Grenade;
			MulticastFireProjectile(Shot);
		}
		return false;

	case EGridfallAbility::Charge:
		if (!bCharging && AbilityCooldown <= 0.f && !CurrentTarget->IsFlying() &&
			EdgeDistance > Spec.Range && EdgeDistance < GridfallContent::ChargeTriggerRange)
		{
			bCharging = true;
			ChargeTimeLeft = GridfallContent::ChargeMaxSeconds;
			AbilityCooldown = Spec.AbilityCooldown;
		}
		if (bCharging)
		{
			ChargeTimeLeft -= DeltaSeconds;
			if (EdgeDistance <= Spec.Range)
			{
				// Slam: double damage and a big shove.
				bCharging = false;
				AttackCooldown = Spec.AttackInterval;
				MulticastShowExplosion(CurrentTarget->GetAimPoint(), 120.f, FLinearColor(1.f, 0.85f, 0.5f));
				CurrentTarget->ApplyKnockback(Direction * GridfallContent::ChargeKnockback);
				CurrentTarget->ReceiveCombatDamage(Spec.Damage * PowerScale * 2.f);
			}
			else if (ChargeTimeLeft <= 0.f)
			{
				bCharging = false;
			}
			else
			{
				SetActorLocation(GetActorLocation() + Direction * Spec.MoveSpeed * GridfallContent::ChargeSpeedMultiplier * DeltaSeconds);
			}
			return true;
		}
		return false;

	case EGridfallAbility::DiveBomb:
	{
		const bool bIsStructure = CurrentTarget->IsA<AGridfallBuilding>() || CurrentTarget->IsA<AGridfallCore>();
		if (!bDiving && bIsStructure && EdgeDistance < GridfallContent::DiveTriggerRange)
		{
			bDiving = true;
		}
		if (bDiving)
		{
			// Swoop down onto the target, then blow up.
			// The actor itself drops so everyone sees the dive (movement is replicated).
			const float Step = Spec.MoveSpeed * 1.8f * DeltaSeconds;
			FVector Location = GetActorLocation() + Direction * FMath::Min(Step, FMath::Max(0.f, ToTarget.Size()));
			Location.Z = FMath::Max(-FlyingHeight, Location.Z - 900.f * DeltaSeconds);
			SetActorLocation(Location);
			if (EdgeDistance <= 30.f || Location.Z <= -FlyingHeight + 1.f)
			{
				Explode();
			}
			return true;
		}
		return false;
	}

	case EGridfallAbility::ShieldPulse:
		if (AbilityCooldown <= 0.f)
		{
			// Only pulse if someone nearby is missing shield.
			TArray<AGridfallCombatant*> Allies;
			bool bAnyoneNeedsIt = false;
			for (TActorIterator<AGridfallUnit> It(GetWorld()); It; ++It)
			{
				AGridfallUnit* Ally = *It;
				if (Ally->IsAlive() && Ally->GetTeam() == Team &&
					FVector::Dist2D(Ally->GetActorLocation(), GetActorLocation()) <= GridfallContent::ShieldPulseRadius)
				{
					Allies.Add(Ally);
					bAnyoneNeedsIt |= Ally->Shield < Ally->MaxShield * 0.6f;
				}
			}
			if (bAnyoneNeedsIt)
			{
				AbilityCooldown = Spec.AbilityCooldown;
				MulticastShowPulse(GetActorLocation() + FVector(0.f, 0.f, 20.f), GridfallContent::ShieldPulseRadius, FLinearColor(0.2f, 0.75f, 1.f));
				for (AGridfallCombatant* Ally : Allies)
				{
					Ally->RestoreShield(GridfallContent::ShieldPulseFraction);
				}
			}
		}
		return false;

	default:
		return false;
	}
}

void AGridfallUnit::Explode()
{
	bDiving = false;
	const FVector Center(GetActorLocation().X, GetActorLocation().Y, 0.f);
	GridfallCombat::ApplySplashDamage(GetWorld(), Center, GridfallContent::DiveRadius, GridfallContent::DiveDamage * PowerScale,
		Team, false, true, 300.f);
	MulticastShowExplosion(Center + FVector(0.f, 0.f, 80.f), GridfallContent::DiveRadius, FLinearColor(1.f, 0.6f, 0.15f));

	// The drone is spent.
	Health = 0.f;
	UpdateBars();
	OnDeath();
}

void AGridfallUnit::FindTarget()
{
	AGridfallCombatant* Best = nullptr;
	float BestDistance = Spec.AggroRange;
	AGridfallCombatant* EnemyCore = nullptr;

	NearbyFriends.Reset();

	const FVector MyLocation = GetActorLocation();
	for (TActorIterator<AGridfallCombatant> It(GetWorld()); It; ++It)
	{
		AGridfallCombatant* Other = *It;
		if (Other == this || !Other->IsAlive())
		{
			continue;
		}

		const float Distance = FVector::Dist2D(Other->GetActorLocation(), MyLocation);

		if (Other->GetTeam() == Team)
		{
			AGridfallUnit* FriendUnit = Cast<AGridfallUnit>(Other);
			if (FriendUnit && FriendUnit->IsFlying() == bIsFlying && Distance < FriendCheckRadius)
			{
				NearbyFriends.Add(FriendUnit);
			}
			continue;
		}

		if (Other->GetTeam() == EGridfallTeam::None)
		{
			continue;
		}

		if (Other->IsA<AGridfallCore>())
		{
			EnemyCore = Other;
		}

		if (Other->IsFlying() && !Spec.bCanHitAir)
		{
			continue;
		}

		if (Distance < BestDistance)
		{
			Best = Other;
			BestDistance = Distance;
		}
	}

	// Nothing nearby: march on the enemy Core.
	Target = Best ? Best : EnemyCore;
}

void AGridfallUnit::FindHealTarget()
{
	// Prefer the most hurt ally in reach; otherwise tag along with the nearest ally.
	AGridfallUnit* MostHurt = nullptr;
	float LowestFraction = 1.f;
	AGridfallUnit* NearestAlly = nullptr;
	float NearestDistance = TNumericLimits<float>::Max();

	NearbyFriends.Reset();

	const FVector MyLocation = GetActorLocation();
	for (TActorIterator<AGridfallUnit> It(GetWorld()); It; ++It)
	{
		AGridfallUnit* Ally = *It;
		if (Ally == this || !Ally->IsAlive() || Ally->GetTeam() != Team)
		{
			continue;
		}

		const float Distance = FVector::Dist2D(Ally->GetActorLocation(), MyLocation);
		if (Ally->IsFlying() == bIsFlying && Distance < FriendCheckRadius)
		{
			NearbyFriends.Add(Ally);
		}

		if (Distance < Spec.AggroRange && Ally->IsWounded() && Ally->GetHealthFraction() < LowestFraction)
		{
			MostHurt = Ally;
			LowestFraction = Ally->GetHealthFraction();
		}

		// Don't follow other medics around, or they'll just chase each other.
		if (!Ally->IsHealer() && Distance < NearestDistance)
		{
			NearestAlly = Ally;
			NearestDistance = Distance;
		}
	}

	Target = MostHurt ? MostHurt : NearestAlly;
}

FVector AGridfallUnit::ComputeSeparation() const
{
	FVector Push = FVector::ZeroVector;
	const FVector MyLocation = GetActorLocation();

	for (const TWeakObjectPtr<AGridfallUnit>& FriendPtr : NearbyFriends)
	{
		const AGridfallUnit* Friend = FriendPtr.Get();
		if (!Friend)
		{
			continue;
		}

		FVector Away = MyLocation - Friend->GetActorLocation();
		Away.Z = 0.f;
		const float Distance = Away.Size();
		const float Comfortable = CollisionRadius + Friend->GetCollisionRadius() + 30.f;
		if (Distance > KINDA_SMALL_NUMBER && Distance < Comfortable)
		{
			Push += (Away / Distance) * (1.f - Distance / Comfortable);
		}
	}

	return Push;
}

float AGridfallUnit::GetAttackSpeedMultiplier() const
{
	const AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	return GameMode ? GameMode->GetAttackSpeedMultiplier(Team, UnitType) : 1.f;
}

float AGridfallUnit::ModifyIncomingDamage(float Amount) const
{
	const AGridfallGameMode* GameMode = GetWorld()->GetAuthGameMode<AGridfallGameMode>();
	return GameMode ? Amount * GameMode->GetDamageTakenMultiplier(Team, UnitType) : Amount;
}

#include "Combat/GridfallUnit.h"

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
}

AGridfallUnit::AGridfallUnit()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicateMovement(true);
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
	SetTeamAndHealth(InTeam, (bHasSpec ? Spec.MaxHealth : 100.f) * PowerScale);

	// Stagger the first think so a wave of units doesn't all retarget on one frame.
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
	RetargetTimer -= DeltaSeconds;

	if (RetargetTimer <= 0.f || !Target.IsValid() || !Target->IsAlive())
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
	if (!CurrentTarget)
	{
		return;
	}

	FVector ToTarget = CurrentTarget->GetActorLocation() - GetActorLocation();
	ToTarget.Z = 0.f;
	const float EdgeDistance = ToTarget.Size() - CurrentTarget->GetCollisionRadius() - CollisionRadius;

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
		const float Amount = Spec.Damage * PowerScale;

		if (Spec.bHealer)
		{
			// Medics only spend a "shot" when someone actually needs healing.
			if (CurrentTarget->IsWounded())
			{
				MulticastShowShot(GetAimPoint(), CurrentTarget->GetAimPoint(), FColor(60, 255, 90));
				CurrentTarget->ReceiveHealing(Amount);
			}
		}
		else
		{
			MulticastShowShot(GetAimPoint(), CurrentTarget->GetAimPoint(), GridfallTeams::GetTeamColor(Team).ToFColor(true));
			CurrentTarget->ReceiveCombatDamage(Amount);
		}
	}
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
		const bool bIsMedic = Ally->bHasSpec && Ally->Spec.bHealer;
		if (!bIsMedic && Distance < NearestDistance)
		{
			NearestAlly = Ally;
			NearestDistance = Distance;
		}
	}

	Target = MostHurt ? MostHurt : NearestAlly;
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

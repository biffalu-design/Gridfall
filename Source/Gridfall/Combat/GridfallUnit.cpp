#include "Combat/GridfallUnit.h"

#include "Combat/GridfallCore.h"
#include "Core/GridfallGameState.h"
#include "DrawDebugHelpers.h"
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

void AGridfallUnit::InitUnit(EGridfallTeam InTeam, int32 InUnitType)
{
	UnitType = InUnitType;
	ApplySpec();
	SetTeamAndHealth(InTeam, bHasSpec ? Spec.MaxHealth : 100.f);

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
		FindTarget();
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
		AttackCooldown = Spec.AttackInterval;
		MulticastShowShot(GetAimPoint(), CurrentTarget->GetAimPoint());
		CurrentTarget->ReceiveCombatDamage(Spec.Damage);
	}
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

void AGridfallUnit::MulticastShowShot_Implementation(FVector_NetQuantize From, FVector_NetQuantize To)
{
	// Placeholder effect until we have real visuals.
	DrawDebugLine(GetWorld(), From, To, GridfallTeams::GetTeamColor(Team).ToFColor(true), false, 0.12f, 0, 8.f);
}

#include "Combat/GridfallNeutral.h"

#include "Combat/GridfallEffects.h"
#include "Combat/GridfallModel.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallVisualSettings.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

AGridfallNeutral::AGridfallNeutral()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AGridfallNeutral::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallNeutral, NeutralType);
}

void AGridfallNeutral::InitNeutral(int32 InNeutralType, int32 InSpotIndex)
{
	NeutralType = InNeutralType;
	SpotIndex = InSpotIndex;
	if (const FGridfallNeutralSpec* Spec = GridfallContent::FindNeutral(NeutralType))
	{
		SetTeamAndDefenses(EGridfallTeam::Neutral, Spec->MaxHealth, Spec->MaxArmor, Spec->MaxShield);
	}
	ApplySpec();
}

void AGridfallNeutral::BeginPlay()
{
	// Set before the base BeginPlay, which builds the model.
	ApplySpec();
	Super::BeginPlay();
}

void AGridfallNeutral::OnRep_NeutralType()
{
	ApplySpec();
}

void AGridfallNeutral::ApplySpec()
{
	const FGridfallNeutralSpec* Spec = GridfallContent::FindNeutral(NeutralType);
	if (!Spec || bModelSet)
	{
		return;
	}
	bModelSet = true;
	SetBodyShape(false, Spec->Size, 0.f);
	SetModel(GridfallModels::GetBuildingModel(Spec->Model, Spec->Size));
}

void AGridfallNeutral::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!HasAuthority() || !IsAlive())
	{
		return;
	}
	const AGridfallGameState* GameState = GetWorld()->GetGameState<AGridfallGameState>();
	if (GameState && GameState->IsMatchOver())
	{
		return;
	}
	TickTurret(DeltaSeconds);
}

void AGridfallNeutral::TickTurret(float DeltaSeconds)
{
	const FGridfallNeutralSpec* Spec = GridfallContent::FindNeutral(NeutralType);
	TurretCooldown -= DeltaSeconds;
	if (!Spec || Spec->TurretDamage <= 0.f || TurretCooldown > 0.f)
	{
		return;
	}

	// Shoots the closest unit from either team.
	AGridfallCombatant* Best = nullptr;
	float BestDistance = Spec->TurretRange;
	for (TActorIterator<AGridfallCombatant> It(GetWorld()); It; ++It)
	{
		AGridfallCombatant* Other = *It;
		const EGridfallTeam OtherTeam = Other->GetTeam();
		if (!Other->IsAlive() || (OtherTeam != EGridfallTeam::A && OtherTeam != EGridfallTeam::B) || Other->IsCloaked())
		{
			continue;
		}
		const float Distance = FVector::Dist2D(Other->GetActorLocation(), GetActorLocation()) - Other->GetCollisionRadius() - CollisionRadius;
		if (Distance < BestDistance)
		{
			Best = Other;
			BestDistance = Distance;
		}
	}
	if (!Best)
	{
		return;
	}

	TurretCooldown = Spec->TurretInterval;
	FGridfallShot Shot;
	Shot.From = GetActorLocation() + FVector(0.f, 0.f, BodyTopHeight);
	Shot.To = Best->GetAimPoint();
	Shot.Target = Best;
	Shot.Speed = Spec->TurretProjectileSpeed;
	Shot.Damage = Spec->TurretDamage;
	Shot.SplashRadius = Spec->TurretSplashRadius;
	Shot.Team = Team;
	Shot.Style = Spec->TurretSplashRadius > 0.f ? EGridfallShotStyle::Grenade : EGridfallShotStyle::Bullet;
	Shot.Instigator = this;
	Shot.bSplashHitsAir = true;
	Shot.bSplashHitsGround = true;
	GridfallCombat::ResolveAccuracy(Shot, this, Best, Spec->TurretAccuracy, Spec->TurretRange);
	MulticastFireProjectile(Shot);
}

void AGridfallNeutral::OnDeath()
{
	if (AGridfallGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AGridfallGameMode>() : nullptr)
	{
		GameMode->OnNeutralDestroyed(NeutralType, SpotIndex, LastAttackerTeam);
	}
	Super::OnDeath();
}

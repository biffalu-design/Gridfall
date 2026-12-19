#include "Combat/GridfallBuilding.h"

#include "Combat/GridfallUnit.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallPlayerState.h"
#include "Map/GridfallVision.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

AGridfallBuilding::AGridfallBuilding()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AGridfallBuilding::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallBuilding, BuildingType);
	DOREPLIFETIME(AGridfallBuilding, CardId);
	DOREPLIFETIME(AGridfallBuilding, Level);
	DOREPLIFETIME(AGridfallBuilding, OwnerState);
}

void AGridfallBuilding::InitBuilding(EGridfallTeam InTeam, int32 InBuildingType, int32 InCardId, AGridfallPlayerState* InOwner)
{
	BuildingType = InBuildingType;
	CardId = InCardId;
	OwnerState = InOwner;
	Level = 1;

	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	TotalInvested = Card ? Card->Cost : 0.f;

	const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
	SetTeamAndDefenses(InTeam, Spec ? Spec->MaxHealth : 500.f, Spec ? Spec->MaxArmor : 0.f, Spec ? Spec->MaxShield : 0.f);
	ApplySpec();
}

float AGridfallBuilding::GetPowerScale() const
{
	return 1.f + GridfallContent::PowerPerLevel * (Level - 1);
}

int32 AGridfallBuilding::GetUpgradeCost() const
{
	if (Level >= GridfallContent::MaxBuildingLevel)
	{
		return -1;
	}
	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	const float BaseCost = Card ? Card->Cost : 100.f;
	return FMath::RoundToInt(BaseCost * GridfallContent::UpgradeCostFraction * Level);
}

int32 AGridfallBuilding::GetSellValue() const
{
	// Clients don't know TotalInvested, so work it out from the card and level.
	const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
	const float BaseCost = Card ? Card->Cost : 0.f;
	float Invested = BaseCost;
	for (int32 PastLevel = 1; PastLevel < Level; ++PastLevel)
	{
		Invested += BaseCost * GridfallContent::UpgradeCostFraction * PastLevel;
	}
	return FMath::RoundToInt(Invested * GridfallContent::SellRefundFraction);
}

void AGridfallBuilding::ApplyUpgrade(float EnergySpent)
{
	if (!HasAuthority() || Level >= GridfallContent::MaxBuildingLevel)
	{
		return;
	}

	++Level;
	TotalInvested += EnergySpent;
	ApplySpec();

	if (const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType))
	{
		SetMaxHealthKeepFraction(Spec->MaxHealth * GetPowerScale());
	}
}

void AGridfallBuilding::OnRep_BuildingType()
{
	ApplySpec();
}

void AGridfallBuilding::OnRep_Level()
{
	ApplySpec();
}

void AGridfallBuilding::ApplySpec()
{
	if (const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType))
	{
		// Upgraded buildings stand a little taller.
		const float HeightScale = 1.f + 0.2f * (Level - 1);
		FVector Size = Spec->Size;
		Size.Z *= HeightScale;
		SetBodyShape(false, Size, 0.f);

		if (ModelBuildingType != BuildingType)
		{
			ModelBuildingType = BuildingType;
			SetModel(GridfallModels::GetBuildingModel(Spec->Model, Spec->Size), UGridfallVisualSettings::FindBuilding(BuildingType));
		}
		SetModelScale(FVector(1.f, 1.f, HeightScale));
	}
}

void AGridfallBuilding::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!HasAuthority() || !IsAlive())
	{
		return;
	}

	const AGridfallGameState* GameState = GetWorld()->GetGameState<AGridfallGameState>();
	if (GameState && (GameState->IsMatchOver() || GameState->IsSandbox() || GameState->IsPregame()))
	{
		return;
	}

	const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
	if (!Spec)
	{
		return;
	}

	if (Spec->HealPerSecond > 0.f)
	{
		TickRepair(DeltaSeconds);
	}
	if (Spec->UnitType == INDEX_NONE)
	{
		if (Spec->TurretDamage > 0.f)
		{
			TickTurret(DeltaSeconds);
		}
		return;
	}

	SpawnTimer -= DeltaSeconds;
	if (SpawnTimer <= 0.f)
	{
		SpawnTimer = Spec->SpawnInterval / GetPowerScale();
		SpawnUnit();
	}
}

float AGridfallBuilding::GetSightRange() const
{
	const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
	return Spec ? Spec->Sight : 0.f;
}

void AGridfallBuilding::TickTurret(float DeltaSeconds)
{
	const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
	TurretCooldown -= DeltaSeconds;
	if (!Spec || TurretCooldown > 0.f)
	{
		return;
	}

	const UGridfallVisionSubsystem* Vision = UGridfallVisionSubsystem::Get(GetWorld());
	AGridfallCombatant* Best = nullptr;
	float BestDistance = Spec->TurretRange;
	for (TActorIterator<AGridfallCombatant> It(GetWorld()); It; ++It)
	{
		AGridfallCombatant* Other = *It;
		if (!Other->IsAlive() || Other->GetTeam() == Team || Other->GetTeam() == EGridfallTeam::None)
		{
			continue;
		}
		if ((Spec->bTurretAirOnly && !Other->IsFlying()) || Other->IsCloaked() || (Vision && !Vision->CanTeamSee(Team, Other)))
		{
			continue;
		}
		const float Distance = FVector::Dist2D(Other->GetActorLocation(), GetActorLocation());
		if (Distance < BestDistance)
		{
			Best = Other;
			BestDistance = Distance;
		}
	}

	if (Best)
	{
		TurretCooldown = Spec->TurretInterval;

		FGridfallShot Shot;
		Shot.From = GetActorLocation() + FVector(0.f, 0.f, BodyTopHeight);
		Shot.To = Best->GetAimPoint();
		Shot.Target = Best;
		Shot.Speed = Spec->TurretProjectileSpeed;
		Shot.Damage = Spec->TurretDamage * GetPowerScale();
		Shot.SplashRadius = Spec->TurretSplashRadius;
		Shot.Team = Team;
		// Splash turrets fire flak; the rest fire plain bolts.
		Shot.Style = Spec->TurretSplashRadius > 0.f ? EGridfallShotStyle::Flak : EGridfallShotStyle::Bullet;
		Shot.Instigator = this;
		GridfallCombat::ResolveAccuracy(Shot, this, Best, Spec->TurretAccuracy, Spec->TurretRange);
		Shot.bSplashHitsAir = true;
		Shot.bSplashHitsGround = !Spec->bTurretAirOnly;
		MulticastFireProjectile(Shot);
	}
}

void AGridfallBuilding::TickRepair(float DeltaSeconds)
{
	const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
	RepairTimer -= DeltaSeconds;
	RepairPulseTimer -= DeltaSeconds;
	if (!Spec || RepairTimer > 0.f)
	{
		return;
	}
	constexpr float RepairInterval = 0.5f;
	RepairTimer = RepairInterval;

	// Repairs your team's hurt units and buildings in range (not itself); upgrades make it stronger.
	const float Amount = Spec->HealPerSecond * RepairInterval * GetPowerScale();
	bool bRepairedAny = false;
	for (TActorIterator<AGridfallCombatant> It(GetWorld()); It; ++It)
	{
		AGridfallCombatant* Friend = *It;
		if (Friend == this || !Friend->IsWounded() || Friend->GetTeam() != Team
			|| FVector::Dist2D(Friend->GetActorLocation(), GetActorLocation()) > Spec->HealRadius)
		{
			continue;
		}
		bRepairedAny |= Friend->ReceiveHealing(Amount, this) > 0.f;
	}
	if (bRepairedAny && RepairPulseTimer <= 0.f)
	{
		RepairPulseTimer = 2.5f;
		MulticastShowPulse(GetActorLocation(), Spec->HealRadius, FLinearColor(0.3f, 1.f, 0.45f));
	}
}

void AGridfallBuilding::SpawnUnit()
{
	const FGridfallBuildingSpec* Spec = GridfallContent::FindBuilding(BuildingType);
	if (!Spec)
	{
		return;
	}

	// Regular spawns fight in the middle lane. The side lanes are reached by sending an expedition.
	AGridfallUnit::SpawnSquad(GetWorld(), Team, Spec->UnitType, GetPowerScale(), OwnerState, GetActorLocation(), CollisionRadius + 100.f, 1);
}

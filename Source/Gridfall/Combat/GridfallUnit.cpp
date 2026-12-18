#include "Combat/GridfallUnit.h"

#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCore.h"
#include "Combat/GridfallDeployables.h"
#include "Core/GridfallGameMode.h"
#include "Core/GridfallGameState.h"
#include "Core/GridfallPlayerState.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Map/GridfallArena.h"
#include "Map/GridfallVision.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr float RetargetInterval = 0.3f;
	constexpr float FlyingHeight = 450.f;
	constexpr float FriendCheckRadius = 450.f;
	// Extra room units like to keep around each other, so fights spread out instead of clumping.
	constexpr float PersonalSpace = 150.f;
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
	DOREPLIFETIME(AGridfallUnit, bCloaked);
}

void AGridfallUnit::InitUnit(EGridfallTeam InTeam, int32 InUnitType, float InPowerScale, AGridfallPlayerState* InOwner, int32 InSquadMember)
{
	UnitType = InUnitType;
	PowerScale = FMath::Max(0.1f, InPowerScale);
	OwnerState = InOwner;
	SquadMember = InSquadMember;
	ApplySpec();

	if (bHasSpec)
	{
		// Upgrades the owner has already picked.
		if (InOwner)
		{
			const TArray<FGridfallUnitUpgradeSpec>& Upgrades = GridfallContent::GetUnitUpgradeSpecs();
			for (const int32 UpgradeId : InOwner->GetOwnedUpgrades())
			{
				if (Upgrades.IsValidIndex(UpgradeId) && Upgrades[UpgradeId].UnitType == UnitType)
				{
					ApplyUpgradeToSpec(Upgrades[UpgradeId]);
				}
			}
		}

		SetTeamAndDefenses(InTeam, Spec.MaxHealth * PowerScale, Spec.MaxArmor * PowerScale, Spec.MaxShield * PowerScale);
		ResetAbilityState();
		SyncExtraAbilityState(true);
		// Stagger abilities so a wave doesn't fire them all at once.
		AbilityCooldown = FMath::FRandRange(0.3f, 1.f) * Spec.AbilityCooldown;
	}
	else
	{
		SetTeamAndDefenses(InTeam, 100.f, 0.f, 0.f);
	}

	RetargetTimer = FMath::FRandRange(0.f, RetargetInterval);
}

void AGridfallUnit::SpawnSquad(UWorld* World, EGridfallTeam InTeam, int32 InUnitType, float InPowerScale, AGridfallPlayerState* InOwner,
	const FVector& Origin, float FrontOffset, int32 InLane, TArray<AGridfallUnit*>* OutUnits)
{
	const FGridfallUnitSpec* UnitSpec = GridfallContent::FindUnit(InUnitType);
	if (!World || !UnitSpec)
	{
		return;
	}

	const int32 SquadSize = UnitSpec->SquadSize;
	const float Spacing = UnitSpec->BodySize.Y + 30.f;

	// Team A's base is at the south end (+Y) and attacks north; Team B the reverse.
	const float TowardEnemy = (InTeam == EGridfallTeam::A) ? -1.f : 1.f;
	// Each squad takes its own line up the lane, so the lane fills across its width.
	const float SquadOffset = FMath::FRandRange(-1.f, 1.f) * GridfallContent::GetRule(TEXT("LaneSpread"), 1600.f);
	for (int32 Member = 0; Member < SquadSize; ++Member)
	{
		const float Across = (Member - (SquadSize - 1) * 0.5f) * Spacing;
		const FVector SpawnLocation(
			Origin.X + Across + FMath::FRandRange(-20.f, 20.f),
			Origin.Y + TowardEnemy * (FrontOffset + (Member % 2) * 40.f),
			0.f);
		// The actor itself never turns; the model turns inside it (TickModel), so spawn unrotated.
		const FTransform SpawnTransform(FRotator::ZeroRotator, SpawnLocation);

		AGridfallUnit* Spawned = World->SpawnActorDeferred<AGridfallUnit>(
			AGridfallUnit::StaticClass(), SpawnTransform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Spawned)
		{
			Spawned->InitUnit(InTeam, InUnitType, InPowerScale, InOwner, Member + 1);
			Spawned->SetLane(InLane);
			Spawned->SetLaneOffset(SquadOffset + Across * 2.f);
			Spawned->FinishSpawning(SpawnTransform);
			if (OutUnits)
			{
				OutUnits->Add(Spawned);
			}
		}
	}
}

void AGridfallUnit::OnRep_UnitType()
{
	ApplySpec();
}

bool AGridfallUnit::ApplyUpgradeToSpec(const FGridfallUnitUpgradeSpec& Upgrade)
{
	if (Upgrade.UnitType != UnitType || (Upgrade.SquadMember != 0 && Upgrade.SquadMember != SquadMember))
	{
		return false;
	}
	for (const FGridfallStatChange& Change : Upgrade.StatChanges)
	{
		GridfallContent::ApplyStatChange(Spec, Change);
	}
	if (Upgrade.Ability != EGridfallAbility::None)
	{
		if (Upgrade.SquadMember != 0 || Spec.Ability == EGridfallAbility::None)
		{
			// A squad member's upgrade swaps out its main ability (e.g. the Trio's hound replaces a grenade).
			// A unit with no ability gets it as its main one.
			GridfallContent::SetAbility(Spec, Upgrade.Ability, Upgrade.AbilitySettings);
		}
		else
		{
			// Otherwise it's added alongside the abilities it already has.
			FGridfallAbilitySlot Slot;
			Slot.Ability = Upgrade.Ability;
			Slot.Settings = Upgrade.AbilitySettings;
			Spec.ExtraAbilities.Add(Slot);
		}
	}
	return true;
}

void AGridfallUnit::ApplyUnitUpgrade(const FGridfallUnitUpgradeSpec& Upgrade)
{
	if (!HasAuthority() || !IsAlive())
	{
		return;
	}
	const float OldArmor = Spec.MaxArmor;
	const float OldShield = Spec.MaxShield;
	const EGridfallAbility OldAbility = Spec.Ability;
	if (!ApplyUpgradeToSpec(Upgrade))
	{
		return;
	}

	SetMaxHealthKeepFraction(Spec.MaxHealth * PowerScale);
	AddMaxArmorAndShield((Spec.MaxArmor - OldArmor) * PowerScale, (Spec.MaxShield - OldShield) * PowerScale);
	if (Spec.Ability != OldAbility)
	{
		ResetAbilityState();
	}
	SyncExtraAbilityState(false);
	MulticastShowPulse(GetActorLocation() + FVector(0.f, 0.f, 10.f), CollisionRadius * 2.f, FLinearColor(1.f, 0.85f, 0.2f));
}

void AGridfallUnit::ResetAbilityState()
{
	bCharging = false;
	AbilityCooldown = 0.f;
	SummonsLeft = GetStartingUses(Spec.Ability, Spec.AbilitySettings);
	bCloaked = Spec.Ability == EGridfallAbility::CloakedStrike;
	UpdateCloakVisibility();
}

int32 AGridfallUnit::GetStartingUses(EGridfallAbility Ability, const TMap<FString, FString>& Settings)
{
	// Uses=0 means unlimited. With no Uses, summons get one and everything else is unlimited.
	const float Uses = GridfallContent::GetSetting(Settings, TEXT("Uses"), Ability == EGridfallAbility::Summon ? 1.f : 0.f);
	return Uses <= 0.f ? -1 : FMath::RoundToInt(Uses);
}

void AGridfallUnit::SyncExtraAbilityState(bool bResetAll)
{
	if (bResetAll)
	{
		ExtraAbilityState.Reset();
	}
	while (ExtraAbilityState.Num() < Spec.ExtraAbilities.Num())
	{
		const FGridfallAbilitySlot& Slot = Spec.ExtraAbilities[ExtraAbilityState.Num()];
		FGridfallAbilityState State;
		State.Cooldown = FMath::FRandRange(0.f, 0.5f) * GridfallContent::GetSetting(Slot.Settings, TEXT("Cooldown"), 0.f);
		State.UsesLeft = GetStartingUses(Slot.Ability, Slot.Settings);
		ExtraAbilityState.Add(State);
	}
}

void AGridfallUnit::TickExtraAbilities(AGridfallCombatant* CurrentTarget, float EdgeDistance)
{
	for (int32 Index = 0; Index < Spec.ExtraAbilities.Num() && Index < ExtraAbilityState.Num(); ++Index)
	{
		FGridfallAbilityState& State = ExtraAbilityState[Index];
		UseUtilityAbility(Spec.ExtraAbilities[Index].Ability, Spec.ExtraAbilities[Index].Settings, State.Cooldown, State.UsesLeft, CurrentTarget, EdgeDistance);
	}
}

bool AGridfallUnit::UseUtilityAbility(EGridfallAbility Ability, const TMap<FString, FString>& Settings, float& Cooldown, int32& UsesLeft,
	AGridfallCombatant* CurrentTarget, float EdgeDistance)
{
	if (Cooldown > 0.f || UsesLeft == 0 || (!CurrentTarget && Ability != EGridfallAbility::Flare))
	{
		return false;
	}

	// "In a fight": has an enemy to go after.
	const bool bEngaged = CurrentTarget != nullptr;
	const float CooldownSetting = GridfallContent::GetSetting(Settings, TEXT("Cooldown"), 0.f);
	UWorld* World = GetWorld();

	switch (Ability)
	{
	case EGridfallAbility::Flare:
	{
		// Fire a flare ahead, at its target or up the lane, to light up the way.
		const float MaxReach = GridfallContent::GetSetting(Settings, TEXT("Range"), 1600.f);
		FVector ToTarget = (CurrentTarget ? CurrentTarget->GetActorLocation() : MarchPoint) - GetActorLocation();
		ToTarget.Z = 0.f;
		const float Reach = CurrentTarget ? FMath::Min(ToTarget.Size(), MaxReach) : MaxReach;
		FVector Spot = GetActorLocation() + ToTarget.GetSafeNormal() * Reach;
		if (const AGridfallArena* Arena = AGridfallArena::Find(World))
		{
			Spot.Z = Arena->GetGroundHeight(Spot);
		}

		const FTransform SpawnTransform(FRotator::ZeroRotator, Spot);
		AGridfallFlare* Flare = World->SpawnActorDeferred<AGridfallFlare>(AGridfallFlare::StaticClass(), SpawnTransform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Flare)
		{
			return false;
		}
		Flare->Setup(Team,
			GridfallContent::GetSetting(Settings, TEXT("Radius"), 900.f),
			GridfallContent::GetSetting(Settings, TEXT("Duration"), 8.f),
			GridfallContent::GetSetting(Settings, TEXT("AccuracyBonus"), 25.f) / 100.f);
		Flare->FinishSpawning(SpawnTransform);
		MulticastShowBeam(GetAimPoint(), Spot + FVector(0.f, 0.f, 900.f), FLinearColor(1.f, 0.55f, 0.15f), 6.f);
		break;
	}

	case EGridfallAbility::LayMines:
	{
		if (!bEngaged)
		{
			return false;
		}
		const FTransform SpawnTransform(FRotator::ZeroRotator, GetActorLocation());
		AGridfallMine* Mine = World->SpawnActorDeferred<AGridfallMine>(AGridfallMine::StaticClass(), SpawnTransform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Mine)
		{
			return false;
		}
		Mine->Setup(Team,
			GridfallContent::GetSetting(Settings, TEXT("Damage"), 80.f) * PowerScale,
			GridfallContent::GetSetting(Settings, TEXT("Radius"), 250.f),
			GridfallContent::GetSetting(Settings, TEXT("Trigger"), 120.f),
			this);
		Mine->FinishSpawning(SpawnTransform);
		const float Lifetime = GridfallContent::GetSetting(Settings, TEXT("Lifetime"), 0.f);
		if (Lifetime > 0.f)
		{
			Mine->SetLifeSpan(Lifetime);
		}
		break;
	}

	case EGridfallAbility::Summon:
		// Call in help once the fighting starts.
		if (!bEngaged || EdgeDistance > FMath::Max(Spec.Range, 600.f))
		{
			return false;
		}
		SummonUnits(Settings);
		break;

	default:
		return false;
	}

	if (UsesLeft > 0)
	{
		--UsesLeft;
	}
	Cooldown = FMath::Max(CooldownSetting, 1.f);
	return true;
}

void AGridfallUnit::AwardExperience(float Amount)
{
	if (AGridfallPlayerState* UnitOwner = OwnerState.Get())
	{
		UnitOwner->AddUnitXP(UnitType, Amount);
	}
}

void AGridfallUnit::UpdateCloakVisibility()
{
	// Hide from players on the other team. Done per machine; never replicated.
	bool bHide = false;
	if (bCloaked && GetNetMode() != NM_DedicatedServer)
	{
		const APlayerController* LocalPlayer = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		const AGridfallPlayerState* LocalState = LocalPlayer ? LocalPlayer->GetPlayerState<AGridfallPlayerState>() : nullptr;
		bHide = !LocalState || LocalState->GetTeam() != Team;
	}
	if (bHide)
	{
		// Checked every frame: model parts can be built after the unit cloaks.
		TArray<UPrimitiveComponent*> Parts;
		GetComponents<UPrimitiveComponent>(Parts);
		for (UPrimitiveComponent* Part : Parts)
		{
			if (Part->IsVisible())
			{
				Part->SetVisibility(false);
				CloakHiddenParts.AddUnique(Part);
			}
		}
		bHiddenByCloak = true;
	}
	else if (bHiddenByCloak)
	{
		for (const TWeakObjectPtr<UPrimitiveComponent>& Part : CloakHiddenParts)
		{
			if (Part.IsValid())
			{
				Part->SetVisibility(true);
			}
		}
		CloakHiddenParts.Reset();
		bHiddenByCloak = false;
		UpdateBars();
	}
}

void AGridfallUnit::ApplySpec()
{
	if (const FGridfallUnitSpec* Found = GridfallContent::FindUnit(UnitType))
	{
		Spec = *Found;
		bHasSpec = true;
		bIsFlying = Spec.bFlying;
		SetBodyShape(Spec.bCylinder, Spec.BodySize, Spec.bFlying ? FlyingHeight : 0.f);
		SetModel(GridfallModels::GetUnitModel(Spec.Model), UGridfallVisualSettings::FindUnit(UnitType));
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

	if (bCloaked || bHiddenByCloak)
	{
		UpdateCloakVisibility();
	}

	if (!HasAuthority() || !IsAlive() || !bHasSpec)
	{
		return;
	}

	TickBehavior(DeltaSeconds);
	if (!bDiving && IsAlive())
	{
		SnapToGround();
	}
}

void AGridfallUnit::MarchAlongLane(float DeltaSeconds)
{
	const AGridfallArena* Arena = AGridfallArena::Find(GetWorld());
	if (!Arena)
	{
		return;
	}
	if (Lane == INDEX_NONE)
	{
		// A unit fights in the lane in front of the build area it came from.
		Lane = Arena->GetNearestLane(GetActorLocation());
	}

	if (!bLaneOffsetSet)
	{
		SetLaneOffset(FMath::FRandRange(-1.f, 1.f) * GridfallContent::GetRule(TEXT("LaneSpread"), 1600.f));
	}
	MarchPoint = Arena->GetLaneMarchPoint(Team, Lane, GetActorLocation(), LaneOffset);
	if (!Spec.bHealer)
	{
		TickExtraAbilities(nullptr, TNumericLimits<float>::Max());
	}

	FVector ToPoint = MarchPoint - GetActorLocation();
	ToPoint.Z = 0.f;
	if (ToPoint.Size() < 50.f)
	{
		return;
	}
	FVector Direction = ToPoint.GetSafeNormal() + ComputeSeparation();
	Direction.Z = 0.f;
	SetActorLocation(GetActorLocation() + Direction.GetSafeNormal() * GetCurrentMoveSpeed() * DeltaSeconds);
}

float AGridfallUnit::GetCurrentMoveSpeed() const
{
	if (bIsFlying)
	{
		return Spec.MoveSpeed;
	}
	const AGridfallArena* Arena = AGridfallArena::Find(GetWorld());
	return Arena ? Spec.MoveSpeed * Arena->GetMoveSpeedMultiplier(GetActorLocation()) : Spec.MoveSpeed;
}

void AGridfallUnit::SnapToGround()
{
	if (const AGridfallArena* Arena = AGridfallArena::Find(GetWorld()))
	{
		FVector Location = GetActorLocation();
		const float Ground = Arena->GetGroundHeight(Location);
		if (!FMath::IsNearlyEqual(Location.Z, Ground, 0.5f))
		{
			Location.Z = Ground;
			SetActorLocation(Location);
		}
	}
}

void AGridfallUnit::TickBehavior(float DeltaSeconds)
{
	const AGridfallGameState* GameState = GetWorld()->GetGameState<AGridfallGameState>();
	if (GameState && GameState->IsMatchOver())
	{
		return;
	}

	AttackCooldown -= DeltaSeconds;
	AbilityCooldown -= DeltaSeconds;
	RetargetTimer -= DeltaSeconds;
	for (FGridfallAbilityState& State : ExtraAbilityState)
	{
		State.Cooldown -= DeltaSeconds;
	}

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
	const bool bLostTarget = bHadTarget && (!Target.IsValid() || !Target->IsAlive());
	if (!bCommitted && (RetargetTimer <= 0.f || bLostTarget))
	{
		if (Spec.bHealer)
		{
			FindHealTarget();
		}
		else
		{
			FindTarget();
		}
		bHadTarget = Target.IsValid();
		RetargetTimer = RetargetInterval;
	}

	AGridfallCombatant* CurrentTarget = Target.Get();
	if (!CurrentTarget || !CurrentTarget->IsAlive())
	{
		bCharging = false;
		bDiving = false;
		MarchAlongLane(DeltaSeconds);
		return;
	}

	FVector ToTarget = CurrentTarget->GetActorLocation() - GetActorLocation();
	ToTarget.Z = 0.f;
	const float EdgeDistance = ToTarget.Size() - CurrentTarget->GetCollisionRadius() - CollisionRadius;

	if (!Spec.bHealer && CurrentTarget->GetTeam() != Team)
	{
		TickExtraAbilities(CurrentTarget, EdgeDistance);
	}

	if (TickAbility(DeltaSeconds, CurrentTarget, EdgeDistance))
	{
		return;
	}

	// Units with a HoldRange keep walking (and shooting) until they're that close, then hold.
	const float StopDistance = Spec.HoldRange > 0.f ? FMath::Min(Spec.HoldRange, Spec.Range) : Spec.Range;
	if (EdgeDistance > StopDistance)
	{
		FVector Direction = ToTarget.GetSafeNormal() + ComputeSeparation();
		Direction.Z = 0.f;
		Direction = Direction.GetSafeNormal();
		SetActorLocation(GetActorLocation() + Direction * GetCurrentMoveSpeed() * DeltaSeconds);
	}
	if (EdgeDistance <= Spec.Range && AttackCooldown <= 0.f)
	{
		AttackCooldown = Spec.AttackInterval / GetAttackSpeedMultiplier();
		Attack(CurrentTarget);
	}
}

void AGridfallUnit::Attack(AGridfallCombatant* Victim)
{
	float Amount = Spec.Damage * PowerScale;

	// Cloaked Strike: the first attack crits and reveals the unit.
	if (bCloaked)
	{
		Amount *= GridfallContent::GetAbilitySetting(Spec, TEXT("CritMultiplier"), 2.f);
		bCloaked = false;
		UpdateCloakVisibility();
		MulticastShowExplosion(Victim->GetAimPoint(), 90.f, FLinearColor(1.f, 0.2f, 0.6f));
	}

	if (Spec.bHealer)
	{
		// Medics only spend a heal when someone actually needs it.
		if (Victim->IsWounded())
		{
			MulticastShowBeam(GetAimPoint(), Victim->GetAimPoint(), FLinearColor(0.2f, 1.f, 0.35f), 14.f);
			Victim->ReceiveHealing(Amount, this);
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
		// Instant hit: a thin rail beam at range, a short thick flash in melee.
		const bool bRanged = Spec.Range > 300.f;
		MulticastShowBeam(GetAimPoint(), Victim->GetAimPoint(),
			bRanged ? FLinearColor(0.5f, 0.9f, 1.f) : FLinearColor(1.f, 0.85f, 0.5f), bRanged ? 18.f : 40.f);
		Victim->ReceiveCombatDamage(Amount, this);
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
	Shot.Instigator = this;
	GridfallCombat::ResolveAccuracy(Shot, this, Victim, Spec.Accuracy, Spec.Range);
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
		if (FVector::Dist2D(Closest, Other->GetActorLocation()) <= Spec.AbilityRadius + Other->GetCollisionRadius())
		{
			Hits.Add(Other);
		}
	}
	Hits.AddUnique(Victim);

	MulticastShowBeam(Start, End, FLinearColor(0.5f, 0.9f, 1.f), 22.f);
	for (AGridfallCombatant* Hit : Hits)
	{
		Hit->ReceiveCombatDamage(Damage, this);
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
		if (AbilityCooldown <= 0.f && !CurrentTarget->IsFlying() && EdgeDistance <= Spec.AbilityRange)
		{
			AbilityCooldown = Spec.AbilityCooldown;

			FGridfallShot Shot;
			Shot.From = GetAimPoint();
			Shot.To = CurrentTarget->GetActorLocation();
			Shot.Target = nullptr; // lands where it was thrown
			Shot.Speed = 1300.f;
			Shot.Damage = Spec.AbilityDamage * PowerScale;
			Shot.SplashRadius = Spec.AbilityRadius;
			Shot.Knockback = 350.f;
			Shot.Team = Team;
			Shot.Style = EGridfallShotStyle::Grenade;
			Shot.Instigator = this;
			GridfallCombat::ResolveAccuracy(Shot, this, CurrentTarget, Spec.Accuracy, Spec.AbilityRange);
			MulticastFireProjectile(Shot);
		}
		return false;

	case EGridfallAbility::Charge:
		if (!bCharging && AbilityCooldown <= 0.f && !CurrentTarget->IsFlying() &&
			EdgeDistance > Spec.Range && EdgeDistance < Spec.AbilityRange)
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
				// Slam: AbilityDamage and a big shove.
				bCharging = false;
				AttackCooldown = Spec.AttackInterval;
				MulticastShowExplosion(CurrentTarget->GetAimPoint(), 120.f, FLinearColor(1.f, 0.85f, 0.5f));
				CurrentTarget->ApplyKnockback(Direction * GridfallContent::ChargeKnockback);
				CurrentTarget->ReceiveCombatDamage(Spec.AbilityDamage * PowerScale, this);
			}
			else if (ChargeTimeLeft <= 0.f)
			{
				bCharging = false;
			}
			else
			{
				SetActorLocation(GetActorLocation() + Direction * GetCurrentMoveSpeed() * GridfallContent::ChargeSpeedMultiplier * DeltaSeconds);
			}
			return true;
		}
		return false;

	case EGridfallAbility::DiveBomb:
	{
		const bool bIsStructure = CurrentTarget->IsA<AGridfallBuilding>() || CurrentTarget->IsA<AGridfallCore>();
		const bool bAnyTarget = GridfallContent::GetAbilitySetting(Spec, TEXT("AnyTarget"), 0.f) > 0.f;
		if (!bDiving && (bIsStructure || bAnyTarget) && EdgeDistance < Spec.AbilityRange)
		{
			bDiving = true;
		}
		if (bDiving)
		{
			// Swoop down onto the target, then blow up.
			// The actor itself drops so everyone sees the dive (movement is replicated).
			const float Step = Spec.MoveSpeed * 1.8f * DeltaSeconds;
			FVector Location = GetActorLocation() + Direction * FMath::Min(Step, FMath::Max(0.f, ToTarget.Size()));
			const AGridfallArena* Arena = AGridfallArena::Find(GetWorld());
			const float Bottom = (Arena ? Arena->GetGroundHeight(Location) : 0.f) - FlyingHeight;
			Location.Z = FMath::Max(Bottom, Location.Z - 900.f * DeltaSeconds);
			SetActorLocation(Location);
			if (EdgeDistance <= 30.f || Location.Z <= Bottom + 1.f)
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
					FVector::Dist2D(Ally->GetActorLocation(), GetActorLocation()) <= Spec.AbilityRadius)
				{
					Allies.Add(Ally);
					bAnyoneNeedsIt |= Ally->Shield < Ally->MaxShield * 0.6f;
				}
			}
			if (bAnyoneNeedsIt)
			{
				AbilityCooldown = Spec.AbilityCooldown;
				MulticastShowPulse(GetActorLocation() + FVector(0.f, 0.f, 20.f), Spec.AbilityRadius, FLinearColor(0.2f, 0.75f, 1.f));
				float Restored = 0.f;
				for (AGridfallCombatant* Ally : Allies)
				{
					Restored += Ally->RestoreShield(Spec.AbilityDamage / 100.f);
				}
				AwardExperience(Restored);
			}
		}
		return false;

	case EGridfallAbility::Mark:
		// Mark an armored enemy in range; its armor wears away as it blocks hits.
		if (AbilityCooldown <= 0.f && CurrentTarget->GetArmor() > 0.f && !CurrentTarget->IsMarked() && EdgeDistance <= Spec.Range)
		{
			AbilityCooldown = Spec.AbilityCooldown;
			CurrentTarget->ApplyMark(
				GridfallContent::GetAbilitySetting(Spec, TEXT("Duration"), 8.f),
				GridfallContent::GetAbilitySetting(Spec, TEXT("ArmorLoss"), 5.f),
				GridfallContent::GetAbilitySetting(Spec, TEXT("PerBlocked"), 20.f));
			MulticastShowBeam(GetAimPoint(), CurrentTarget->GetAimPoint(), FLinearColor(1.f, 0.15f, 0.15f), 8.f);
			MulticastShowPulse(CurrentTarget->GetActorLocation() + FVector(0.f, 0.f, 15.f), CurrentTarget->GetCollisionRadius() * 2.f + 60.f, FLinearColor(1.f, 0.15f, 0.15f));
		}
		return false;

	case EGridfallAbility::Summon:
	case EGridfallAbility::Flare:
	case EGridfallAbility::LayMines:
		UseUtilityAbility(Spec.Ability, Spec.AbilitySettings, AbilityCooldown, SummonsLeft, CurrentTarget, EdgeDistance);
		return false;

	case EGridfallAbility::ArmCannon:
		// A heavy cannon shot on its own cooldown, slotted in between the normal attacks.
		if (AbilityCooldown <= 0.f && EdgeDistance <= Spec.Range && (!CurrentTarget->IsFlying() || Spec.bCanHitAir))
		{
			AbilityCooldown = FMath::Max(Spec.AbilityCooldown, 0.2f);
			AttackCooldown = FMath::Max(AttackCooldown, 0.35f);

			FGridfallShot Shot;
			Shot.From = GetAimPoint();
			Shot.To = CurrentTarget->GetAimPoint();
			Shot.Target = CurrentTarget;
			Shot.Speed = GridfallContent::GetAbilitySetting(Spec, TEXT("ProjectileSpeed"), 3000.f);
			Shot.Damage = Spec.AbilityDamage * PowerScale;
			Shot.SplashRadius = Spec.AbilityRadius;
			Shot.Knockback = GridfallContent::GetAbilitySetting(Spec, TEXT("Knockback"), 0.f);
			Shot.Team = Team;
			Shot.bAbility = true;
			Shot.Style = EGridfallShotStyle::Flak;
			Shot.Instigator = this;
			Shot.bSplashHitsAir = false;
			Shot.bSplashHitsGround = true;
			GridfallCombat::ResolveAccuracy(Shot, this, CurrentTarget, Spec.Accuracy, Spec.Range);
			MulticastFireProjectile(Shot);
		}
		return false;

	default:
		return false;
	}
}

void AGridfallUnit::SummonUnits(const TMap<FString, FString>& Settings)
{
	const FString SummonName = GridfallContent::GetSettingText(Settings, TEXT("Unit"));
	const TArray<FGridfallUnitSpec>& Units = GridfallContent::GetUnitSpecs();
	const int32 SummonType = Units.IndexOfByPredicate([&SummonName](const FGridfallUnitSpec& Unit) { return Unit.Name.Equals(SummonName, ESearchCase::IgnoreCase); });
	if (SummonType == INDEX_NONE)
	{
		return;
	}

	const int32 Count = FMath::Clamp(FMath::RoundToInt(GridfallContent::GetSetting(Settings, TEXT("Count"), 1.f)), 1, 10);
	MulticastShowPulse(GetActorLocation() + FVector(0.f, 0.f, 10.f), 160.f, GridfallTeams::GetTeamColor(Team));
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Offset = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal() * (CollisionRadius + 60.f);
		const FTransform SpawnTransform(FRotator::ZeroRotator, FVector(GetActorLocation().X, GetActorLocation().Y, 0.f) + Offset);
		AGridfallUnit* Summoned = GetWorld()->SpawnActorDeferred<AGridfallUnit>(
			AGridfallUnit::StaticClass(), SpawnTransform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Summoned)
		{
			Summoned->InitUnit(Team, SummonType, PowerScale, OwnerState.Get(), 0);
			Summoned->SetLane(Lane);
			Summoned->FinishSpawning(SpawnTransform);
		}
	}
}

void AGridfallUnit::Explode()
{
	bDiving = false;
	const FVector Center(GetActorLocation().X, GetActorLocation().Y, 0.f);
	GridfallCombat::ApplySplashDamage(GetWorld(), Center, Spec.AbilityRadius, Spec.AbilityDamage * PowerScale,
		Team, false, true, 300.f, this);
	MulticastShowExplosion(Center + FVector(0.f, 0.f, 80.f), Spec.AbilityRadius, FLinearColor(1.f, 0.6f, 0.15f));

	// The drone is spent.
	Health = 0.f;
	UpdateBars();
	OnDeath();
}

void AGridfallUnit::FindTarget()
{
	const UGridfallVisionSubsystem* Vision = UGridfallVisionSubsystem::Get(GetWorld());
	AGridfallCombatant* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();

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

		if ((Other->IsFlying() && !Spec.bCanHitAir) || Other->IsCloaked())
		{
			continue;
		}

		// Fog of war: only go after enemies the team can see.
		if (Vision && !Vision->CanTeamSee(Team, Other))
		{
			continue;
		}

		// Prefer enemies in front of you over ones off to the side, so everyone doesn't converge on one spot.
		const float Score = Distance + 0.5f * static_cast<float>(FMath::Abs(Other->GetActorLocation().X - MyLocation.X));
		if (Distance < Spec.AggroRange && Score < BestScore)
		{
			Best = Other;
			BestScore = Score;
		}
	}

	// Nothing in reach: no target, so the unit marches up its lane (see MarchAlongLane).
	Target = Best;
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
		const float Comfortable = CollisionRadius + Friend->GetCollisionRadius() + PersonalSpace;
		if (Distance > KINDA_SMALL_NUMBER && Distance < Comfortable)
		{
			Push += (Away / Distance) * (1.f - Distance / Comfortable) * 1.5f;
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

#include "Map/GridfallVision.h"

#include "Core/GridfallGameState.h"

#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCombatant.h"
#include "Combat/GridfallCore.h"
#include "Combat/GridfallDeployables.h"
#include "Core/GridfallContent.h"
#include "Core/GridfallPlayerState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Map/GridfallArena.h"

namespace
{
	/** Seconds between vision updates. */
	constexpr float VisionInterval = 0.1f;

	int32 TeamSlot(EGridfallTeam Team)
	{
		return Team == EGridfallTeam::A ? 0 : (Team == EGridfallTeam::B ? 1 : INDEX_NONE);
	}

	bool IsStructure(const AActor* Actor)
	{
		return Actor && (Actor->IsA<AGridfallBuilding>() || Actor->IsA<AGridfallCore>());
	}
}

UGridfallVisionSubsystem* UGridfallVisionSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UGridfallVisionSubsystem>() : nullptr;
}

bool UGridfallVisionSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UGridfallVisionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGridfallVisionSubsystem, STATGROUP_Tickables);
}

UGridfallVisionSubsystem::FTeamVision* UGridfallVisionSubsystem::GetTeamVision(EGridfallTeam Team)
{
	const int32 Slot = TeamSlot(Team);
	return Slot == INDEX_NONE ? nullptr : &Teams[Slot];
}

const UGridfallVisionSubsystem::FTeamVision* UGridfallVisionSubsystem::GetTeamVision(EGridfallTeam Team) const
{
	const int32 Slot = TeamSlot(Team);
	return Slot == INDEX_NONE ? nullptr : &Teams[Slot];
}

bool UGridfallVisionSubsystem::EnsureGrid()
{
	if (HasGrid() && Arena.IsValid())
	{
		return true;
	}

	AGridfallArena* Found = AGridfallArena::Find(GetWorld());
	if (!Found)
	{
		return false;
	}
	Arena = Found;

	GridWidth = FMath::CeilToInt(Found->MapSize.X / CellSize);
	GridHeight = FMath::CeilToInt(Found->MapSize.Y / CellSize);
	Origin = FVector2D(-GridWidth * CellSize * 0.5f, -GridHeight * CellSize * 0.5f);

	const int32 Count = GridWidth * GridHeight;
	for (FTeamVision& Vision : Teams)
	{
		Vision.Visible.Init(0, Count);
		Vision.Explored.Init(0, Count);
		Vision.SeenStructures.Reset();
	}
	bTerrainDirty = true;
	return true;
}

void UGridfallVisionSubsystem::RebuildTerrain()
{
	const AGridfallArena* Map = Arena.Get();
	if (!Map)
	{
		return;
	}

	const int32 Count = GridWidth * GridHeight;
	CellGround.SetNumZeroed(Count);
	CellTreeTop.Init(0.f, Count);

	for (int32 Y = 0; Y < GridHeight; ++Y)
	{
		for (int32 X = 0; X < GridWidth; ++X)
		{
			const FVector Center(Origin.X + (X + 0.5f) * CellSize, Origin.Y + (Y + 0.5f) * CellSize, 0.f);
			CellGround[Y * GridWidth + X] = Map->GetGroundHeight(Center);
		}
	}

	const TArray<FGridfallTree>& Trees = Map->GetTrees();
	for (int32 Index = 0; Index < Trees.Num(); ++Index)
	{
		const int32 Cell = Map->IsTreeStanding(Index) ? CellIndexAt(Trees[Index].Location) : INDEX_NONE;
		if (Cell != INDEX_NONE)
		{
			CellTreeTop[Cell] = FMath::Max(CellTreeTop[Cell], Trees[Index].Location.Z + Trees[Index].Height);
		}
	}

	bTerrainDirty = false;
}

int32 UGridfallVisionSubsystem::CellIndexAt(const FVector& Location) const
{
	const int32 X = FMath::FloorToInt((Location.X - Origin.X) / CellSize);
	const int32 Y = FMath::FloorToInt((Location.Y - Origin.Y) / CellSize);
	if (X < 0 || Y < 0 || X >= GridWidth || Y >= GridHeight)
	{
		return INDEX_NONE;
	}
	return Y * GridWidth + X;
}

void UGridfallVisionSubsystem::Tick(float DeltaTime)
{
	UpdateTimer -= DeltaTime;
	if (UpdateTimer > 0.f)
	{
		return;
	}
	UpdateTimer = VisionInterval;

	if (!EnsureGrid())
	{
		return;
	}
	if (bTerrainDirty)
	{
		RebuildTerrain();
	}

	ComputeTeam(EGridfallTeam::A);
	ComputeTeam(EGridfallTeam::B);
	UpdateLocalHiding();
}

void UGridfallVisionSubsystem::ComputeTeam(EGridfallTeam Team)
{
	FTeamVision* Vision = GetTeamVision(Team);
	if (!Vision)
	{
		return;
	}

	FMemory::Memzero(Vision->Visible.GetData(), Vision->Visible.Num());

	// Big fights: many viewers stand in the same cell (a squad, a blob of units). One of each
	// kind (same cell, same sight, ground or air) is enough, so the rest are skipped.
	TSet<uint64> DoneViewers;
	for (TActorIterator<AGridfallCombatant> It(GetWorld()); It; ++It)
	{
		const AGridfallCombatant* Viewer = *It;
		if (Viewer->GetTeam() == Team && Viewer->IsAlive())
		{
			const int32 ViewerCell = CellIndexAt(Viewer->GetActorLocation());
			const uint64 Key = (static_cast<uint64>(static_cast<uint32>(ViewerCell)) << 32)
				| (static_cast<uint64>(static_cast<uint32>(FMath::RoundToInt(Viewer->GetSightRange() / 50.f))) << 1)
				| (Viewer->IsFlying() ? 1ull : 0ull);
			bool bAlreadyDone = false;
			DoneViewers.Add(Key, &bAlreadyDone);
			if (!bAlreadyDone)
			{
				RevealAround(*Vision, Viewer);
			}
		}
	}

	// Flares light up everything around them, hills and trees or not.
	for (TActorIterator<AGridfallFlare> It(GetWorld()); It; ++It)
	{
		if (It->GetTeam() == Team)
		{
			RevealCircle(*Vision, It->GetActorLocation(), It->GetRadius());
		}
	}

	for (int32 Index = 0; Index < Vision->Visible.Num(); ++Index)
	{
		Vision->Explored[Index] |= Vision->Visible[Index];
	}

	// Remember enemy buildings once they've been seen.
	for (TActorIterator<AGridfallCombatant> It(GetWorld()); It; ++It)
	{
		const AGridfallCombatant* Other = *It;
		if (Other->GetTeam() != Team && IsStructure(Other) && IsVisibleTo(Team, Other->GetActorLocation()))
		{
			Vision->SeenStructures.Add(TWeakObjectPtr<const AActor>(Other));
		}
	}
}

void UGridfallVisionSubsystem::RevealAround(FTeamVision& Vision, const AGridfallCombatant* Viewer)
{
	const FVector Location = Viewer->GetActorLocation();
	const float Ground = CellGround.IsValidIndex(CellIndexAt(Location)) ? CellGround[CellIndexAt(Location)] : 0.f;

	// High ground sees further.
	float Sight = Viewer->GetSightRange();
	Sight *= 1.f + FMath::Max(0.f, Ground) / 100.f * GridfallContent::GetRule(TEXT("HighGroundSightPer100"), 0.08f);
	if (Sight <= 0.f)
	{
		return;
	}

	const FVector Eye(Location.X, Location.Y, FMath::Max(Location.Z, Ground) + Viewer->GetEyeHeight());
	const bool bFlying = Viewer->IsFlying();

	const int32 MinX = FMath::Max(0, FMath::FloorToInt((Location.X - Sight - Origin.X) / CellSize));
	const int32 MaxX = FMath::Min(GridWidth - 1, FMath::FloorToInt((Location.X + Sight - Origin.X) / CellSize));
	const int32 MinY = FMath::Max(0, FMath::FloorToInt((Location.Y - Sight - Origin.Y) / CellSize));
	const int32 MaxY = FMath::Min(GridHeight - 1, FMath::FloorToInt((Location.Y + Sight - Origin.Y) / CellSize));
	const float SightSquared = Sight * Sight;

	for (int32 Y = MinY; Y <= MaxY; ++Y)
	{
		for (int32 X = MinX; X <= MaxX; ++X)
		{
			const int32 Cell = Y * GridWidth + X;
			if (Vision.Visible[Cell])
			{
				continue;
			}
			const FVector Spot(Origin.X + (X + 0.5f) * CellSize, Origin.Y + (Y + 0.5f) * CellSize, CellGround[Cell] + 60.f);
			if (FVector::DistSquared2D(Spot, Location) > SightSquared)
			{
				continue;
			}
			if (HasLineOfSight(Eye, Spot, bFlying))
			{
				Vision.Visible[Cell] = 1;
			}
		}
	}
}

void UGridfallVisionSubsystem::RevealCircle(FTeamVision& Vision, const FVector& Center, float Radius)
{
	const int32 MinX = FMath::Max(0, FMath::FloorToInt((Center.X - Radius - Origin.X) / CellSize));
	const int32 MaxX = FMath::Min(GridWidth - 1, FMath::FloorToInt((Center.X + Radius - Origin.X) / CellSize));
	const int32 MinY = FMath::Max(0, FMath::FloorToInt((Center.Y - Radius - Origin.Y) / CellSize));
	const int32 MaxY = FMath::Min(GridHeight - 1, FMath::FloorToInt((Center.Y + Radius - Origin.Y) / CellSize));
	for (int32 Y = MinY; Y <= MaxY; ++Y)
	{
		for (int32 X = MinX; X <= MaxX; ++X)
		{
			const FVector Spot(Origin.X + (X + 0.5f) * CellSize, Origin.Y + (Y + 0.5f) * CellSize, 0.f);
			if (FVector::Dist2D(Spot, Center) <= Radius)
			{
				Vision.Visible[Y * GridWidth + X] = 1;
			}
		}
	}
}

bool UGridfallVisionSubsystem::HasLineOfSight(const FVector& Eye, const FVector& Spot, bool bViewerFlying) const
{
	const float Distance = FVector::Dist2D(Eye, Spot);
	const int32 Steps = FMath::FloorToInt(Distance / (CellSize * 0.5f));
	const int32 EyeCell = CellIndexAt(Eye);
	const int32 SpotCell = CellIndexAt(Spot);

	for (int32 Step = 1; Step < Steps; ++Step)
	{
		const float Alpha = static_cast<float>(Step) / Steps;
		const FVector Sample = FMath::Lerp(Eye, Spot, Alpha);
		const int32 Cell = CellIndexAt(Sample);
		if (Cell == INDEX_NONE || Cell == EyeCell || Cell == SpotCell)
		{
			continue;
		}

		// A hill rises above the line of sight.
		if (CellGround[Cell] > Sample.Z)
		{
			return false;
		}

		// Trees block ground units' sight; you can see into the edge of a grove but not through it.
		if (!bViewerFlying && CellTreeTop[Cell] > Sample.Z)
		{
			return false;
		}
	}
	return true;
}

bool UGridfallVisionSubsystem::IsVisibleTo(EGridfallTeam Team, const FVector& Location) const
{
	const FTeamVision* Vision = GetTeamVision(Team);
	const int32 Cell = HasGrid() ? CellIndexAt(Location) : INDEX_NONE;
	if (!Vision || !Vision->Visible.IsValidIndex(Cell))
	{
		// No fog information yet (or off the map): don't hide anything.
		return true;
	}
	return Vision->Visible[Cell] != 0;
}

bool UGridfallVisionSubsystem::CanTeamSee(EGridfallTeam Team, const AGridfallCombatant* Target) const
{
	if (!Target)
	{
		return false;
	}
	// Your own side, Cores and neutral camps are always known.
	if (Target->GetTeam() == Team || Target->GetTeam() == EGridfallTeam::Neutral || Target->IsA<AGridfallCore>())
	{
		return true;
	}
	if (const FTeamVision* Vision = GetTeamVision(Team))
	{
		if (IsStructure(Target) && Vision->SeenStructures.Contains(TWeakObjectPtr<const AActor>(Target)))
		{
			return true;
		}
	}
	return IsVisibleTo(Team, Target->GetActorLocation());
}

float UGridfallVisionSubsystem::GetFog(EGridfallTeam Team, int32 X, int32 Y) const
{
	const FTeamVision* Vision = GetTeamVision(Team);
	X = FMath::Clamp(X, 0, GridWidth - 1);
	Y = FMath::Clamp(Y, 0, GridHeight - 1);
	const int32 Cell = Y * GridWidth + X;
	if (!Vision || !Vision->Visible.IsValidIndex(Cell))
	{
		return 0.f;
	}
	if (Vision->Visible[Cell])
	{
		return 0.f;
	}
	return Vision->Explored[Cell] ? ExploredFog : 1.f;
}

void UGridfallVisionSubsystem::UpdateLocalHiding()
{
	UWorld* CurrentWorld = GetWorld();
	if (!CurrentWorld || CurrentWorld->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const APlayerController* LocalPlayer = CurrentWorld->GetFirstPlayerController();
	const AGridfallPlayerState* LocalState = LocalPlayer ? LocalPlayer->GetPlayerState<AGridfallPlayerState>() : nullptr;
	const EGridfallTeam LocalTeam = LocalState ? LocalState->GetTeam() : EGridfallTeam::None;
	// Sandbox: everything is visible so you can watch the fight.
	const AGridfallGameState* MatchState = CurrentWorld->GetGameState<AGridfallGameState>();
	const bool bSandbox = MatchState && MatchState->IsSandbox();

	for (TActorIterator<AGridfallCombatant> It(CurrentWorld); It; ++It)
	{
		AGridfallCombatant* Other = *It;
		const bool bEnemy = LocalTeam != EGridfallTeam::None && Other->GetTeam() != LocalTeam && Other->GetTeam() != EGridfallTeam::None;
		Other->SetFogHidden(bEnemy && !bSandbox && !CanTeamSee(LocalTeam, Other));
	}
}

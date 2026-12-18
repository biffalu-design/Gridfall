#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Core/GridfallTypes.h"
#include "GridfallVision.generated.h"

class AActor;
class AGridfallArena;
class AGridfallCombatant;

/**
 * Fog of war. Splits the map into square cells and works out, several times
 * a second, which cells each team can see: every unit, building and Core
 * sees out to its sight range, unless a hill or a stand of trees is in the
 * way. Standing on a hill sees further.
 *
 * Runs on every machine. The server uses it so units only target what their
 * team can see; each player's machine uses it to hide enemies in the fog
 * and to darken the ground (drawn by the HUD).
 */
UCLASS()
class GRIDFALL_API UGridfallVisionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UGridfallVisionSubsystem* Get(const UWorld* World);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** True if Team can see Target right now. Cores are always known; enemy buildings stay known once seen. */
	bool CanTeamSee(EGridfallTeam Team, const AGridfallCombatant* Target) const;

	/** True if the spot is inside Team's sight right now. */
	bool IsVisibleTo(EGridfallTeam Team, const FVector& Location) const;

	/** Hills or trees changed (a tree was destroyed): rebuild the terrain grid. */
	void MarkTerrainChanged() { bTerrainDirty = true; }

	// Grid access for drawing the fog.
	bool HasGrid() const { return GridWidth > 0 && GridHeight > 0; }
	int32 GetGridWidth() const { return GridWidth; }
	int32 GetGridHeight() const { return GridHeight; }
	float GetCellSize() const { return CellSize; }
	FVector2D GetGridOrigin() const { return Origin; }

	/** How dark a cell is for Team: 0 = in sight, ExploredFog = seen before, 1 = never seen. */
	float GetFog(EGridfallTeam Team, int32 X, int32 Y) const;

	static constexpr float ExploredFog = 0.6f;

private:
	struct FTeamVision
	{
		TArray<uint8> Visible;
		TArray<uint8> Explored;
		TSet<TWeakObjectPtr<const AActor>> SeenStructures;
	};

	bool EnsureGrid();
	void RebuildTerrain();
	void ComputeTeam(EGridfallTeam Team);
	void RevealAround(FTeamVision& Vision, const AGridfallCombatant* Viewer);
	void RevealCircle(FTeamVision& Vision, const FVector& Center, float Radius);
	bool HasLineOfSight(const FVector& Eye, const FVector& Spot, bool bViewerFlying) const;
	void UpdateLocalHiding();

	int32 CellIndexAt(const FVector& Location) const;
	FTeamVision* GetTeamVision(EGridfallTeam Team);
	const FTeamVision* GetTeamVision(EGridfallTeam Team) const;

	TWeakObjectPtr<AGridfallArena> Arena;

	int32 GridWidth = 0;
	int32 GridHeight = 0;
	float CellSize = 400.f;
	FVector2D Origin = FVector2D::ZeroVector;

	/** Ground height at each cell's centre. */
	TArray<float> CellGround;

	/** Height of the tallest standing tree in each cell (0 = no trees). */
	TArray<float> CellTreeTop;

	FTeamVision Teams[2];

	float UpdateTimer = 0.f;
	bool bTerrainDirty = true;
};

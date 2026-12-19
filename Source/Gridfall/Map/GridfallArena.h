#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/GridfallTypes.h"
#include "GridfallArena.generated.h"

class UStaticMesh;
class UMaterialInterface;
class UStaticMeshComponent;
class UDirectionalLightComponent;
class USkyLightComponent;
class USkyAtmosphereComponent;
class UExponentialHeightFogComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
struct FGridfallEnvironmentSpec;

/** A round hill. Its surface is the top half of an ellipsoid. */
struct FGridfallHill
{
	FVector2D Center = FVector2D::ZeroVector;
	float Radius = 1000.f;
	float Height = 300.f;
};

/** A tree. Blocks sight and small-arms fire; explosions destroy it for good. */
struct FGridfallTree
{
	FVector Location = FVector::ZeroVector;  // base of the trunk, on the ground
	float Radius = 130.f;                    // crown radius
	float Height = 520.f;
	TWeakObjectPtr<UStaticMeshComponent> Trunk;   // placeholder trunk, or the stump once destroyed
	TWeakObjectPtr<UStaticMeshComponent> Crown;   // placeholder crown
	TWeakObjectPtr<UStaticMeshComponent> Model;   // a real tree model from Data/Environment.csv
};

/**
 * The first map, Fracture Basin, built at runtime. Gameplay shapes (hills,
 * lanes, bases) come from code; textures, trees, rocks and plants come from
 * Data/Environment.csv, falling back to plain shapes if a pack is missing.
 *
 * Layout (top of screen is north, world -Y). The map runs top to bottom:
 *   Team A base at the south end (+Y), Team B base at the north end (-Y).
 *   Three lanes: Left (neutral camps with economy rewards), Middle (player
 *   vs player) and Right (neutral camps with military rewards), separated
 *   by hills and trees. Each base has a build area at the back of each lane.
 */
UCLASS()
class GRIDFALL_API AGridfallArena : public AActor
{
	GENERATED_BODY()

public:
	AGridfallArena();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The arena in this world, on any machine (server or client). */
	static AGridfallArena* Find(const UWorld* World);

	/** Height of the ground (hills included) at a spot. */
	float GetGroundHeight(const FVector& Location) const;

	/** 0..1: how deep in the river a spot is (1 = in the water). */
	float GetRiverAmount(const FVector2D& Point) const;

	/** 0..1: how muddy a spot is. */
	float GetMudAmount(const FVector2D& Point) const;

	/** Ground units' speed multiplier here: slower wading through the river or mud (Combat.csv). */
	float GetMoveSpeedMultiplier(const FVector& Location) const;

	const TArray<FGridfallTree>& GetTrees() const { return Trees; }
	bool IsTreeStanding(int32 Index) const { return Trees.IsValidIndex(Index) && !(DestroyedTrees.IsValidIndex(Index) && DestroyedTrees[Index]); }

	/**
	 * The first standing tree whose crown the 2D line From -> To passes
	 * through, ignoring trees right next to either end. INDEX_NONE if none.
	 */
	int32 FindTreeOnLine(const FVector& From, const FVector& To) const;

	/** Server only. Permanently destroys every tree within Radius of Center. */
	void DestroyTreesInRadius(const FVector& Center, float Radius);

	/** Centre of a team's base, on the ground. */
	FVector GetBaseCenter(EGridfallTeam Team) const;

	/** True if a building centred here would sit inside one of the team's build areas. */
	bool IsInBuildArea(EGridfallTeam Team, const FVector& Location) const;

	/** A random spot inside one of the team's build areas. */
	FVector GetRandomBuildLocation(EGridfallTeam Team) const;

	/**
	 * Which weather zone a spot is in: "Fog" (middle of the left lane),
	 * "AcidRain" (middle of the right lane) or NAME_None. Used by combat accuracy.
	 */
	FName GetWeatherAt(const FVector& Location) const;

	/** The weather zones (for the minimap): 0 = fog, 1 = acid rain. False past the last one. */
	bool GetWeatherZone(int32 Index, FBox2D& OutArea, FName& OutWeather) const;

	/** Lanes: 0 = Left (economy camps), 1 = Middle (player vs player), 2 = Right (military camps). */
	float GetLaneX(int32 Lane) const;
	int32 GetNearestLane(const FVector& Location) const;

	/** Middle of a team's build area at the back of a lane: where expeditions set off from. */
	FVector GetLaneStart(EGridfallTeam Team, int32 Lane) const;

	/** Where a unit with nothing to fight should walk next: up its lane, then at the enemy Core. */
	FVector GetLaneMarchPoint(EGridfallTeam Team, int32 Lane, const FVector& Location, float LateralOffset = 0.f) const;

	/** Height of the build pads' top surface. */
	float GetBuildHeight() const { return BuildHeight; }

	/** Playable area: X = width (left-right), Y = length (top-bottom), centred on the origin. */
	FVector2D GetMapSize() const { return MapSize; }

	/** Build areas: one per lane (0 left, 1 middle, 2 right) for each team. */
	FBox2D GetBuildArea(EGridfallTeam Team, int32 Slot) const;

	/** Map size in Unreal units (1 unit = 1 cm). */
	UPROPERTY(EditAnywhere, Category = "Arena")
	FVector2D MapSize = FVector2D(21000.f, 32000.f);

	UPROPERTY(EditAnywhere, Category = "Arena")
	FLinearColor RelayColor = FLinearColor(0.10f, 0.85f, 0.55f);

protected:
	virtual void BeginPlay() override;

private:
	void BuildBlockout();
	void BuildBase(EGridfallTeam Team);
	void BuildHills();
	void BuildTrees();
	void BuildWater();

	/**
	 * One continuous sculpted ground mesh for the whole map and the mountains around it,
	 * painted sand / lane / rock / base by the terrain material (Data/Environment.csv Terrain* rows).
	 */
	void BuildTerrain();

	/** The terrain's layer weights at a spot: R lane, G rock, B base floor (sand where all are 0). */
	FLinearColor GetTerrainPaint(const FVector2D& Point, float Slope) const;

	/** Gentle desert dunes, kept flat on lanes and bases so the battle lines stay clean. */
	float GetDuneHeight(const FVector2D& Point) const;

	/** Mountains rising outside the playable area. */
	float GetMountainHeight(const FVector2D& Point) const;

	/** Grass, plants, flowers, rocks and the forest around the map, from Data/Environment.csv. Looks only. */
	void BuildScatter();
	void BuildLaneRoads(float LaneLength);

	/** Spreads Count copies of a mesh over spots chosen by Pick (which returns false to skip a try). */
	void ScatterMesh(const FGridfallEnvironmentSpec& Spec, FRandomStream& Random, bool bCastShadows,
		TFunctionRef<bool(FRandomStream&, FVector2D&)> Pick);

	/** True on open ground: not on a lane, a base or right next to them. */
	bool IsOpenGround(const FVector2D& Point, float Margin) const;

	/** Old road down each lane: X = asphalt weight, Y = gravel shoulder weight (0..1). Painted into the terrain's second UV channel. */
	FVector2D GetRoadPaint(const FVector2D& Point) const;

	/** Road cracks, faded lane paint and dust drifts (Data/Environment.csv Decal* rows). */
	void BuildDecals();

	/**
	 * The textured ground material for a kind of surface in Data/Environment.csv (Ground, Lane,
	 * Base, Hill), tinted. Null if the textures or Update.bat's ground material are missing.
	 */
	UMaterialInstanceDynamic* MakeGroundMaterial(const TCHAR* Kind, const FLinearColor& Tint);

	/** Puts the ground material on a shape, if there is one. */
	void ApplyGround(UStaticMeshComponent* Shape, const TCHAR* Kind, const FLinearColor& Tint = FLinearColor::White);

	/** Shows destroyed trees as stumps. */
	void RefreshTrees();

	UFUNCTION()
	void OnRep_DestroyedTrees();

	TArray<FGridfallHill> Hills;

	/** Mud patches: X, Y, radius. Mirrored north-south. */
	TArray<FVector> MudPatches;
	TArray<FGridfallTree> Trees;

	/** One entry per tree, 1 once it has been destroyed. */
	UPROPERTY(ReplicatedUsing = OnRep_DestroyedTrees)
	TArray<uint8> DestroyedTrees;

	static constexpr float BuildHeight = 30.f;


	/** Adds a coloured box whose bottom sits at Location.Z. Size is in units. */
	UStaticMeshComponent* AddBox(const FVector& Location, const FVector& Size, const FLinearColor& Color);

	/** Adds a coloured cylinder whose bottom sits at Location.Z. */
	UStaticMeshComponent* AddCylinder(const FVector& Location, float Diameter, float Height, const FLinearColor& Color);

	UStaticMeshComponent* AddShape(UStaticMesh* Mesh, const FVector& Location, const FVector& Size, const FLinearColor& Color);

	UPROPERTY(VisibleAnywhere, Category = "Arena")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Arena")
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY(VisibleAnywhere, Category = "Arena")
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY(VisibleAnywhere, Category = "Arena")
	TObjectPtr<USkyAtmosphereComponent> SkyAtmosphere;

	UPROPERTY(VisibleAnywhere, Category = "Arena")
	TObjectPtr<UExponentialHeightFogComponent> HeightFog;

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Terrain;

	/** One instanced component per scattered mesh (thousands of copies, drawn cheaply). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> ScatterComponents;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> SphereMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> ConeMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ShapeMaterial;
};

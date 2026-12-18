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
	TWeakObjectPtr<UStaticMeshComponent> Trunk;
	TWeakObjectPtr<UStaticMeshComponent> Crown;
};

/**
 * Placeholder blockout of the first map, Fracture Basin, built from basic
 * shapes at runtime. It will be replaced by a real level once we have art.
 *
 * Layout (top of screen is north, world -Y). The map runs top to bottom:
 *   Team A base at the south end (+Y), Team B base at the north end (-Y).
 *   West and East Relays (energy), central Uplink (faster spawns),
 *   and one Outpost (vision) in front of each base.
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
	 * Which weather zone a spot is in: "Fog" (west ridge), "AcidRain"
	 * (east flats) or NAME_None. Used by combat accuracy.
	 */
	FName GetWeatherAt(const FVector& Location) const;

	/** Height of the build pads' top surface. */
	float GetBuildHeight() const { return BuildHeight; }

	/** Map size in Unreal units (1 unit = 1 cm). */
	UPROPERTY(EditAnywhere, Category = "Arena")
	FVector2D MapSize = FVector2D(10800.f, 40000.f);

	UPROPERTY(EditAnywhere, Category = "Arena")
	FLinearColor RelayColor = FLinearColor(0.10f, 0.85f, 0.55f);

protected:
	virtual void BeginPlay() override;

private:
	void BuildBlockout();
	void BuildBase(EGridfallTeam Team);
	void BuildHills();
	void BuildTrees();

	/** Shows destroyed trees as stumps. */
	void RefreshTrees();

	UFUNCTION()
	void OnRep_DestroyedTrees();

	TArray<FGridfallHill> Hills;
	TArray<FGridfallTree> Trees;

	/** One entry per tree, 1 once it has been destroyed. */
	UPROPERTY(ReplicatedUsing = OnRep_DestroyedTrees)
	TArray<uint8> DestroyedTrees;

	/** Build areas: one per player, two per team, west and east of the Core. */
	FBox2D GetBuildArea(EGridfallTeam Team, int32 Slot) const;

	static constexpr float BuildHeight = 30.f;

	/** How much of the map's width each weather band (west and east) covers. */
	static constexpr float WeatherZoneFraction = 0.23f;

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

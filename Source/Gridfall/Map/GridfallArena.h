#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GridfallArena.generated.h"

class UStaticMesh;
class UMaterialInterface;
class UStaticMeshComponent;
class UDirectionalLightComponent;
class USkyLightComponent;
class USkyAtmosphereComponent;

/**
 * Placeholder blockout of the first map, Fracture Basin, built from basic
 * shapes at runtime. It will be replaced by a real level once we have art.
 *
 * Layout (top of screen is north, world -Y):
 *   Team A base on the west (-X), Team B base on the east (+X).
 *   North and South Relays (energy), central Uplink (faster spawns),
 *   and one Outpost (vision) in front of each base.
 */
UCLASS()
class GRIDFALL_API AGridfallArena : public AActor
{
	GENERATED_BODY()

public:
	AGridfallArena();

	/** Map size in Unreal units (1 unit = 1 cm). */
	UPROPERTY(EditAnywhere, Category = "Arena")
	FVector2D MapSize = FVector2D(20000.f, 10800.f);

	UPROPERTY(EditAnywhere, Category = "Arena")
	FLinearColor TeamAColor = FLinearColor(0.10f, 0.35f, 1.00f);

	UPROPERTY(EditAnywhere, Category = "Arena")
	FLinearColor TeamBColor = FLinearColor(1.00f, 0.35f, 0.10f);

	UPROPERTY(EditAnywhere, Category = "Arena")
	FLinearColor RelayColor = FLinearColor(0.10f, 0.85f, 0.55f);

protected:
	virtual void BeginPlay() override;

private:
	void BuildBlockout();
	void BuildBase(float CenterX, const FLinearColor& Color);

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
	TObjectPtr<UMaterialInterface> ShapeMaterial;
};

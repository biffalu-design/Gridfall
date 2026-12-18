#pragma once

#include "CoreMinimal.h"

/**
 * Placeholder robot and building models, built in code from basic shapes
 * (cubes, cylinders, spheres). Each combatant turns a model description
 * into mesh components at runtime and animates the joints.
 *
 * Coordinates: X is forward (the way the model faces), Y is sideways and
 * Z is up. Z = 0 is the model's base. Sizes and positions are in Unreal
 * units (1 = 1 cm).
 */

enum class EGridfallPartShape : uint8
{
	None,      // an invisible joint that other parts hang from
	Cube,
	Cylinder,  // axis along Z
	Sphere
};

/** Which shared material a part uses. */
enum class EGridfallPartMaterial : uint8
{
	Hull,    // gunmetal with a hint of team color
	Dark,    // near-black joints, legs, barrels
	Glow,    // glowing team color
	Armor,   // team-colored armor plates
	Accent,  // glowing green (medics)
	Count
};

/** How a joint moves. Only joints (Shape None) should animate. */
enum class EGridfallPartAnim : uint8
{
	None,
	LegLeft,    // swings while walking; Rate = swing angle
	LegRight,
	ArmLeft,    // swings opposite the legs; Rate = swing angle
	ArmRight,
	FistLeft,   // swings like an arm and punches when attacking
	FistRight,
	Spin,       // spins around Z; Rate = degrees per second
	Turret,     // turns to face the last target
	Recoil      // kicks backward along X when firing; Rate = distance
};

struct FGridfallPart
{
	EGridfallPartShape Shape = EGridfallPartShape::Cube;
	EGridfallPartMaterial Material = EGridfallPartMaterial::Hull;
	EGridfallPartAnim Anim = EGridfallPartAnim::None;

	/** Index of the joint or part this hangs from, or INDEX_NONE for the model root. */
	int32 Parent = INDEX_NONE;

	/** Center of the shape (or the joint's pivot), relative to the parent. */
	FVector Location = FVector::ZeroVector;
	FVector Size = FVector(100.f);
	FRotator Rotation = FRotator::ZeroRotator;
	float Rate = 0.f;

	/** Armor plates break off one by one as armor is lost. */
	bool bArmorPlate = false;
};

struct FGridfallModel
{
	TArray<FGridfallPart> Parts;

	/** Floats and bobs gently (drones, medics). */
	bool bHover = false;
	float BobHeight = 0.f;

	/** Distance covered by one full walk cycle. */
	float StrideLength = 120.f;

	bool IsValid() const { return Parts.Num() > 0; }
};

namespace GridfallModels
{
	/** ModelName is the Model column in Units.csv / Buildings.csv. Unknown names give an empty model (plain box). */
	GRIDFALL_API FGridfallModel GetUnitModel(const FString& ModelName);
	GRIDFALL_API FGridfallModel GetBuildingModel(const FString& ModelName, const FVector& Size);
	GRIDFALL_API FGridfallModel GetCoreModel();
}

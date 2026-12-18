#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GridfallVisualSettings.generated.h"

class UAnimSequence;
class USkeletalMesh;
class UStaticMesh;

/**
 * Which 3D model a unit, building or Core uses. Leave the meshes empty to
 * keep the code-built placeholder. Swapping in a Fab, AI-made or artist
 * model later is only a change here, no code.
 */
USTRUCT(BlueprintType)
struct FGridfallVisual
{
	GENERATED_BODY()

	/** Which unit or building this row is for (just a label). */
	UPROPERTY(VisibleAnywhere, Category = "Visual")
	FString Name;

	/** An animated (rigged) model. Use this for units. */
	UPROPERTY(EditAnywhere, Category = "Visual")
	TSoftObjectPtr<USkeletalMesh> SkeletalMesh;

	/** A model with no animation. Used only if Skeletal Mesh is empty. Good for buildings. */
	UPROPERTY(EditAnywhere, Category = "Visual")
	TSoftObjectPtr<UStaticMesh> StaticMesh;

	UPROPERTY(EditAnywhere, Category = "Visual|Animation")
	TSoftObjectPtr<UAnimSequence> IdleAnimation;

	UPROPERTY(EditAnywhere, Category = "Visual|Animation")
	TSoftObjectPtr<UAnimSequence> WalkAnimation;

	UPROPERTY(EditAnywhere, Category = "Visual|Animation")
	TSoftObjectPtr<UAnimSequence> AttackAnimation;

	/** Played instead of Attack when the unit uses its signature ability (e.g. the Enforcer's Arm Cannon). Optional. */
	UPROPERTY(EditAnywhere, Category = "Visual|Animation")
	TSoftObjectPtr<UAnimSequence> AbilityAnimation;

	UPROPERTY(EditAnywhere, Category = "Visual|Animation")
	TSoftObjectPtr<UAnimSequence> DeathAnimation;

	/** How fast the walk animation moves its feet (units per second). 0 plays it at normal speed. */
	UPROPERTY(EditAnywhere, Category = "Visual|Animation", meta = (ClampMin = "0"))
	float WalkAnimationSpeed = 0.f;

	/** Size multiplier (applied after Fit Height). */
	UPROPERTY(EditAnywhere, Category = "Visual|Placement", meta = (ClampMin = "0.01"))
	float Scale = 1.f;

	/** If above 0, the model is resized to this height and its feet are put on the ground. */
	UPROPERTY(EditAnywhere, Category = "Visual|Placement", meta = (ClampMin = "0"))
	float FitHeight = 0.f;

	/** Turns the model so its front faces the way it walks. Most Unreal characters need -90. */
	UPROPERTY(EditAnywhere, Category = "Visual|Placement")
	float YawOffset = 0.f;

	/** Moves the model, e.g. up if it sinks into the ground. */
	UPROPERTY(EditAnywhere, Category = "Visual|Placement")
	FVector Offset = FVector::ZeroVector;

	/**
	 * Materials whose name contains any of these words (comma-separated) are the model's
	 * neon parts and glow in the owner's team color. Blank = Glow, Neon, Team, Emissive.
	 */
	UPROPERTY(EditAnywhere, Category = "Visual|Team Color")
	FString TeamMaterials;

	/** How bright the team-colored neon glows. */
	UPROPERTY(EditAnywhere, Category = "Visual|Team Color", meta = (ClampMin = "0"))
	float GlowStrength = 3.f;

	/** A glowing team-colored ring on the ground, so you can tell sides apart. */
	UPROPERTY(EditAnywhere, Category = "Visual|Placement")
	bool bShowTeamRing = true;

	bool HasMesh() const { return !SkeletalMesh.IsNull() || !StaticMesh.IsNull(); }
};

/**
 * Project Settings > Game > Gridfall Visuals. A row here wins over Data/Models.csv;
 * leave it empty to use Models.csv (the normal way). Saved to Config/DefaultGame.ini.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Gridfall Visuals"))
class GRIDFALL_API UGridfallVisualSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UGridfallVisualSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** One row per unit, in the same order as the game's unit list. */
	UPROPERTY(Config, EditAnywhere, EditFixedSize, Category = "Models", meta = (TitleProperty = "Name"))
	TArray<FGridfallVisual> Units;

	/** One row per building. */
	UPROPERTY(Config, EditAnywhere, EditFixedSize, Category = "Models", meta = (TitleProperty = "Name"))
	TArray<FGridfallVisual> Buildings;

	UPROPERTY(Config, EditAnywhere, Category = "Models")
	FGridfallVisual Core;

	/** Null when the row has no mesh, meaning: use the code-built model. */
	static const FGridfallVisual* FindUnit(int32 UnitType);
	static const FGridfallVisual* FindBuilding(int32 BuildingType);
	static const FGridfallVisual* FindCore();

	virtual void PostInitProperties() override;

private:
	/** Makes sure there's exactly one labeled row per unit and building. */
	void SyncRows();
};

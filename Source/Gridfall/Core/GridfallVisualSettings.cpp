#include "Core/GridfallVisualSettings.h"

#include "Core/GridfallContent.h"

namespace
{
	const FGridfallVisual* WithMesh(const FGridfallVisual* Visual)
	{
		return (Visual && Visual->HasMesh()) ? Visual : nullptr;
	}
}

UGridfallVisualSettings::UGridfallVisualSettings()
{
	SyncRows();
}

void UGridfallVisualSettings::PostInitProperties()
{
	Super::PostInitProperties();
	// Config may hold rows from an older unit list; keep it lined up.
	SyncRows();
}

void UGridfallVisualSettings::SyncRows()
{
	const TArray<FGridfallUnitSpec>& UnitSpecs = GridfallContent::GetUnitSpecs();
	Units.SetNum(UnitSpecs.Num());
	for (int32 Index = 0; Index < UnitSpecs.Num(); ++Index)
	{
		Units[Index].Name = UnitSpecs[Index].Name;
	}

	const TArray<FGridfallBuildingSpec>& BuildingSpecs = GridfallContent::GetBuildingSpecs();
	Buildings.SetNum(BuildingSpecs.Num());
	for (int32 Index = 0; Index < BuildingSpecs.Num(); ++Index)
	{
		Buildings[Index].Name = BuildingSpecs[Index].Name;
	}

	Core.Name = TEXT("Core");
}

const FGridfallVisual* UGridfallVisualSettings::FindUnit(int32 UnitType)
{
	const UGridfallVisualSettings* Settings = GetDefault<UGridfallVisualSettings>();
	return Settings->Units.IsValidIndex(UnitType) ? WithMesh(&Settings->Units[UnitType]) : nullptr;
}

const FGridfallVisual* UGridfallVisualSettings::FindBuilding(int32 BuildingType)
{
	const UGridfallVisualSettings* Settings = GetDefault<UGridfallVisualSettings>();
	return Settings->Buildings.IsValidIndex(BuildingType) ? WithMesh(&Settings->Buildings[BuildingType]) : nullptr;
}

const FGridfallVisual* UGridfallVisualSettings::FindCore()
{
	return WithMesh(&GetDefault<UGridfallVisualSettings>()->Core);
}

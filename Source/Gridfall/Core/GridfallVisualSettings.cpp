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

// A filled-in Project Settings row wins; otherwise the row in Data/Models.csv.
const FGridfallVisual* UGridfallVisualSettings::FindUnit(int32 UnitType)
{
	const UGridfallVisualSettings* Settings = GetDefault<UGridfallVisualSettings>();
	if (const FGridfallVisual* Row = Settings->Units.IsValidIndex(UnitType) ? WithMesh(&Settings->Units[UnitType]) : nullptr)
	{
		return Row;
	}
	const TArray<FGridfallUnitSpec>& Specs = GridfallContent::GetUnitSpecs();
	return Specs.IsValidIndex(UnitType) ? WithMesh(GridfallContent::FindModel(Specs[UnitType].Name)) : nullptr;
}

const FGridfallVisual* UGridfallVisualSettings::FindBuilding(int32 BuildingType)
{
	const UGridfallVisualSettings* Settings = GetDefault<UGridfallVisualSettings>();
	if (const FGridfallVisual* Row = Settings->Buildings.IsValidIndex(BuildingType) ? WithMesh(&Settings->Buildings[BuildingType]) : nullptr)
	{
		return Row;
	}
	const TArray<FGridfallBuildingSpec>& Specs = GridfallContent::GetBuildingSpecs();
	return Specs.IsValidIndex(BuildingType) ? WithMesh(GridfallContent::FindModel(Specs[BuildingType].Name)) : nullptr;
}

const FGridfallVisual* UGridfallVisualSettings::FindCore()
{
	if (const FGridfallVisual* Row = WithMesh(&GetDefault<UGridfallVisualSettings>()->Core))
	{
		return Row;
	}
	return WithMesh(GridfallContent::FindModel(TEXT("Core")));
}

#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "UObject/WeakObjectPtrTemplates.h"

class APlayerController;
class SWidget;
class SMultiLineEditableTextBox;

/**
 * Sandbox "Unit ideas" window: pick a unit (or General), type an idea, Save.
 * Each idea becomes a row in Data/Ideas.csv, which Claude reads, tidies up
 * and builds before each update. Local only; nothing goes over the network.
 */
class GRIDFALL_API FGridfallIdeasPanel : public TSharedFromThis<FGridfallIdeasPanel>
{
public:
	/** Opens the window over the game view, with UnitType picked (INDEX_NONE = General). */
	void Open(APlayerController* InController, int32 UnitType);
	void Close();
	bool IsOpen() const { return Root.IsValid(); }

private:
	FText GetUnitText() const;
	FText GetStatusText() const;
	void CycleUnit(int32 Step);
	void SaveIdea();

	TWeakObjectPtr<APlayerController> OwningController;
	TSharedPtr<SWidget> Root;
	TSharedPtr<SMultiLineEditableTextBox> TextBox;
	int32 PickedUnit = INDEX_NONE; // INDEX_NONE = General
	FString Status;
};

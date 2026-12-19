#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "UObject/WeakObjectPtrTemplates.h"

class APlayerController;
class SWidget;
class SEditableTextBox;

/**
 * A small "type a number" box over the game view. Enter (or OK) commits,
 * Escape (or Cancel) closes. Used by the sandbox stat editor.
 */
class GRIDFALL_API FGridfallValuePrompt : public TSharedFromThis<FGridfallValuePrompt>
{
public:
	void Open(APlayerController* InController, const FString& Title, const FString& InitialText, TFunction<void(float)> InOnCommit);
	void Close();
	bool IsOpen() const { return Root.IsValid(); }

private:
	void Commit();

	TWeakObjectPtr<APlayerController> OwningController;
	TSharedPtr<SWidget> Root;
	TSharedPtr<SEditableTextBox> TextBox;
	TFunction<void(float)> OnCommit;
	FString Error;
};

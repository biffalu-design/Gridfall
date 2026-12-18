#pragma once

#include "CoreMinimal.h"
#include "GridfallTypes.generated.h"

UENUM(BlueprintType)
enum class EGridfallTeam : uint8
{
	None,
	A,
	B
};

namespace GridfallTeams
{
	GRIDFALL_API FLinearColor GetTeamColor(EGridfallTeam Team);
	GRIDFALL_API EGridfallTeam GetOpponent(EGridfallTeam Team);
}

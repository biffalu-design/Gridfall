#include "Core/GridfallTypes.h"

FLinearColor GridfallTeams::GetTeamColor(EGridfallTeam Team)
{
	switch (Team)
	{
	case EGridfallTeam::A: return FLinearColor(0.00f, 0.75f, 1.00f); // cyan
	case EGridfallTeam::B: return FLinearColor(1.00f, 0.10f, 0.08f); // red
	case EGridfallTeam::Neutral: return FLinearColor(0.85f, 0.75f, 0.20f);
	default:               return FLinearColor(0.5f, 0.5f, 0.5f);
	}
}

EGridfallTeam GridfallTeams::GetOpponent(EGridfallTeam Team)
{
	switch (Team)
	{
	case EGridfallTeam::A: return EGridfallTeam::B;
	case EGridfallTeam::B: return EGridfallTeam::A;
	default:               return EGridfallTeam::None;
	}
}

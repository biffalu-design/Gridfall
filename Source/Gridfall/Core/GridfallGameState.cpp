#include "Core/GridfallGameState.h"

#include "Net/UnrealNetwork.h"

void AGridfallGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallGameState, WinningTeam);
	DOREPLIFETIME(AGridfallGameState, bSandbox);
	DOREPLIFETIME(AGridfallGameState, bPregame);
	DOREPLIFETIME(AGridfallGameState, ResultLines);
	DOREPLIFETIME(AGridfallGameState, BalanceStatus);
	DOREPLIFETIME(AGridfallGameState, bSpectating);
	DOREPLIFETIME(AGridfallGameState, Camps);
}

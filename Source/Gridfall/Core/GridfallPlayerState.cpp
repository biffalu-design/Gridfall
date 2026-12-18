#include "Core/GridfallPlayerState.h"

#include "Net/UnrealNetwork.h"

void AGridfallPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallPlayerState, Team);
}

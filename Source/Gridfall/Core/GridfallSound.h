#pragma once

#include "CoreMinimal.h"
#include <initializer_list>

class AGridfallCombatant;
class UObject;

/**
 * Sound effects, set up in Data/Sounds.csv: one row per event (Fire, Explosion,
 * UI_Click...), naming a sound in /Game/Gridfall/Sounds (imported from the
 * repo's Sounds/*.wav by Update.bat) or a full asset path.
 *
 * Sounds in the world get quieter the farther they are from where the camera
 * is looking, and each event is limited to a few plays per second so big
 * fights don't turn into noise. Local only: nothing here is replicated.
 */
namespace GridfallSound
{
	/** Forgets the loaded table so the next sound re-reads Data/Sounds.csv (every Play). */
	GRIDFALL_API void Reload();

	/**
	 * Plays an event at a spot on the map. Tries each name in order and uses the first
	 * that Sounds.csv has (e.g. "Fire:Tank", then "FireSplash", then "Fire").
	 */
	GRIDFALL_API void PlayAt(const UObject* WorldContext, const FVector& Location, std::initializer_list<const TCHAR*> Events);

	/** A weapon firing: picks Fire:<Unit>(:Ability), then FireAbility / FireSplash / FireTurret / FireBeam / Fire. */
	GRIDFALL_API void PlayFire(const AGridfallCombatant* Shooter, const FVector& Location, bool bAbility, bool bSplash, bool bBeam);

	/** Interface sounds (full volume, wherever the camera is). */
	GRIDFALL_API void PlayUI(const UObject* WorldContext, const TCHAR* Event);
}

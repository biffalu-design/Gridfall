#include "Core/GridfallSound.h"

#include "Combat/GridfallBuilding.h"
#include "Combat/GridfallCombatant.h"
#include "Combat/GridfallCore.h"
#include "Core/GridfallContent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "UI/GridfallMenus.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	struct FSoundRow
	{
		TStrongObjectPtr<USoundBase> Sound;
		float Volume = 1.f;
		float PitchVariance = 0.f; // +/- fraction, e.g. 0.08
		int32 MaxPerSecond = 8;
		TArray<double> RecentPlays; // real time, for the per-second limit
	};

	struct FSoundTable
	{
		bool bLoaded = false;
		TMap<FString, FSoundRow> Rows; // lower-case event name
		TArray<double> RecentWorldPlays;
	};

	FSoundTable& Table()
	{
		static FSoundTable Instance;
		return Instance;
	}

	void LoadTable()
	{
		FSoundTable& Sounds = Table();
		if (Sounds.bLoaded)
		{
			return;
		}
		Sounds.bLoaded = true;
		Sounds.Rows.Reset();
		// Let go of the sounds before the engine shuts down (the table is a static).
		static bool bExitHooked = false;
		if (!bExitHooked)
		{
			bExitHooked = true;
			FCoreDelegates::OnPreExit.AddStatic(&GridfallSound::Reload);
		}

		const TArray<TArray<FString>> Rows = GridfallContent::ReadDataCsv(TEXT("Sounds.csv"));
		if (Rows.Num() < 2)
		{
			return;
		}
		TMap<FString, int32> Columns;
		for (int32 Column = 0; Column < Rows[0].Num(); ++Column)
		{
			Columns.Add(Rows[0][Column].TrimStartAndEnd().ToLower(), Column);
		}
		auto Cell = [&Columns](const TArray<FString>& Row, const TCHAR* Name) -> FString
		{
			const int32* Column = Columns.Find(FString(Name).ToLower());
			return (Column && Row.IsValidIndex(*Column)) ? Row[*Column].TrimStartAndEnd() : FString();
		};
		for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
		{
			const TArray<FString>& Row = Rows[RowIndex];
			const FString Event = Cell(Row, TEXT("Event"));
			const FString SoundName = Cell(Row, TEXT("Sound"));
			if (Event.IsEmpty() || Event.StartsWith(TEXT("#")) || SoundName.IsEmpty())
			{
				continue;
			}
			// A short name means one of ours in /Game/Gridfall/Sounds; otherwise a full asset path.
			FString Path = SoundName.StartsWith(TEXT("/")) ? SoundName : FString::Printf(TEXT("/Game/Gridfall/Sounds/%s"), *SoundName);
			if (!Path.Contains(TEXT(".")))
			{
				Path += TEXT(".") + FPaths::GetBaseFilename(Path);
			}
			USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Sound)
			{
				continue; // not imported yet (run Update.bat) or a typo
			}
			FSoundRow& Entry = Sounds.Rows.Add(Event.ToLower());
			Entry.Sound.Reset(Sound);
			const FString VolumeText = Cell(Row, TEXT("Volume"));
			const FString PitchText = Cell(Row, TEXT("PitchVariance"));
			const FString MaxText = Cell(Row, TEXT("MaxPerSecond"));
			Entry.Volume = VolumeText.IsEmpty() ? 1.f : FCString::Atof(*VolumeText);
			Entry.PitchVariance = PitchText.IsEmpty() ? 0.f : FMath::Clamp(FCString::Atof(*PitchText), 0.f, 0.5f);
			Entry.MaxPerSecond = MaxText.IsEmpty() ? 8 : FMath::Max(1, FCString::Atoi(*MaxText));
		}
	}

	/** True (and counts it) if the limit allows another play right now. */
	bool TakeSlot(TArray<double>& Recent, int32 MaxPerSecond, double Now)
	{
		Recent.RemoveAll([Now](double When) { return Now - When > 1.0; });
		if (Recent.Num() >= MaxPerSecond)
		{
			return false;
		}
		Recent.Add(Now);
		return true;
	}

	FSoundRow* FindRow(const FString& Event)
	{
		LoadTable();
		return Table().Rows.Find(Event.ToLower());
	}

	bool IsQuietWorld(const UWorld* World)
	{
		return !World || World->GetNetMode() == NM_DedicatedServer || GridfallSettings::GetVolume() <= 0.f;
	}

	/** Plays a row: 2D, at Volume (already scaled for distance), if its per-second limit allows. */
	void PlayRow(const UObject* WorldContext, FSoundRow& Row, float Volume)
	{
		const double Now = FPlatformTime::Seconds();
		if (Volume <= 0.01f || !TakeSlot(Row.RecentPlays, Row.MaxPerSecond, Now))
		{
			return;
		}
		const float Pitch = 1.f + FMath::FRandRange(-Row.PitchVariance, Row.PitchVariance);
		UGameplayStatics::PlaySound2D(WorldContext, Row.Sound.Get(), Volume * Row.Volume * GridfallSettings::GetVolume(), Pitch);
	}

	/** How loud a sound at Location is for the local player: full near the camera's focus, silent far away. */
	float GetDistanceVolume(const UWorld* World, const FVector& Location)
	{
		const APlayerController* Local = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Viewer = Local ? Local->GetPawn() : nullptr;
		if (!Viewer)
		{
			return 1.f;
		}
		const float Audible = FMath::Max(1000.f, GridfallContent::GetRule(TEXT("SoundAudibleRadius"), 9000.f));
		const float Distance = static_cast<float>(FVector::Dist2D(Location, Viewer->GetActorLocation()));
		const float Closeness = FMath::Clamp(1.f - Distance / Audible, 0.f, 1.f);
		return Closeness * Closeness;
	}
}

void GridfallSound::Reload()
{
	Table().bLoaded = false;
	Table().Rows.Reset();
}

void GridfallSound::PlayAt(const UObject* WorldContext, const FVector& Location, std::initializer_list<const TCHAR*> Events)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (IsQuietWorld(World))
	{
		return;
	}
	for (const TCHAR* Event : Events)
	{
		if (!Event)
		{
			continue;
		}
		if (FSoundRow* Row = FindRow(Event))
		{
			const float Volume = GetDistanceVolume(World, Location);
			if (Volume <= 0.01f)
			{
				return;
			}
			// All world sounds together are capped too (Combat.csv MaxSoundsPerSecond).
			const int32 MaxWorld = FMath::Max(1, FMath::RoundToInt(GridfallContent::GetRule(TEXT("MaxSoundsPerSecond"), 30.f)));
			if (!TakeSlot(Table().RecentWorldPlays, MaxWorld, FPlatformTime::Seconds()))
			{
				return;
			}
			PlayRow(WorldContext, *Row, Volume);
			return;
		}
	}
}

void GridfallSound::PlayFire(const AGridfallCombatant* Shooter, const FVector& Location, bool bAbility, bool bSplash, bool bBeam)
{
	if (!Shooter)
	{
		return;
	}
	const FString Key = Shooter->GetSoundKey();
	const FString Specific = Key.IsEmpty() ? FString() : FString::Printf(TEXT("Fire:%s"), *Key);
	const FString SpecificAbility = Key.IsEmpty() ? FString() : FString::Printf(TEXT("Fire:%s:Ability"), *Key);
	const bool bStructure = Shooter->IsA<AGridfallBuilding>() || Shooter->IsA<AGridfallCore>();
	const TCHAR* Generic = bAbility ? TEXT("FireAbility")
		: bBeam ? TEXT("FireBeam")
		: bStructure ? TEXT("FireTurret")
		: bSplash ? TEXT("FireSplash")
		: TEXT("Fire");
	const TCHAR* NoEvent = nullptr;
	PlayAt(Shooter, Location, {
		(bAbility && !SpecificAbility.IsEmpty()) ? *SpecificAbility : NoEvent,
		bAbility ? TEXT("FireAbility") : NoEvent,
		Specific.IsEmpty() ? NoEvent : *Specific,
		Generic,
		TEXT("Fire") });
}

void GridfallSound::PlayUI(const UObject* WorldContext, const TCHAR* Event)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (IsQuietWorld(World) || !Event)
	{
		return;
	}
	if (FSoundRow* Row = FindRow(Event))
	{
		PlayRow(WorldContext, *Row, 1.f);
	}
}

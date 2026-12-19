#include "Core/GridfallContent.h"

#include "Core/GridfallVisualSettings.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

namespace
{
	/** Everything loaded from the Data folder. */
	struct FContentStore
	{
		TArray<FGridfallUnitSpec> Units;
		TArray<FGridfallBuildingSpec> Buildings;
		TArray<FGridfallCardSpec> Cards;
		TArray<FGridfallUnitUpgradeSpec> Upgrades;
		TArray<FGridfallNeutralSpec> Neutrals;
		TArray<FGridfallCoreLevelSpec> CoreLevels;
		TMap<FString, FGridfallVisual> Models; // key: lower-case unit/building name, or "core"
		TMap<FString, FGridfallEffectSpec> Effects; // key: lower-case name
		TArray<FGridfallEnvironmentSpec> Environment;
		TMap<FString, float> Rules;
		TArray<int32> UnitDeck;
		TArray<int32> ResourceDeck;
		bool bLoaded = false;
	};

	FContentStore& Store()
	{
		static FContentStore Instance;
		return Instance;
	}

	// ------------------------------------------------------------------
	// CSV reading. Handles quoted fields (with commas or line breaks
	// inside) and Excel's semicolon-separated variant.
	// ------------------------------------------------------------------

	TArray<TArray<FString>> ParseCsv(const FString& Text)
	{
		TArray<TArray<FString>> Rows;

		// Excel in some regions saves with semicolons.
		int32 FirstLineEnd = INDEX_NONE;
		Text.FindChar(TEXT('\n'), FirstLineEnd);
		const FString FirstLine = FirstLineEnd == INDEX_NONE ? Text : Text.Left(FirstLineEnd);
		int32 Unused = 0;
		const TCHAR Separator = (!FirstLine.FindChar(TEXT(','), Unused) && FirstLine.FindChar(TEXT(';'), Unused)) ? TEXT(';') : TEXT(',');

		TArray<FString> Row;
		FString Field;
		bool bInQuotes = false;
		for (int32 Index = 0; Index < Text.Len(); ++Index)
		{
			const TCHAR Char = Text[Index];
			if (bInQuotes)
			{
				if (Char == TEXT('"'))
				{
					if (Index + 1 < Text.Len() && Text[Index + 1] == TEXT('"'))
					{
						Field.AppendChar(TEXT('"'));
						++Index;
					}
					else
					{
						bInQuotes = false;
					}
				}
				else
				{
					Field.AppendChar(Char);
				}
			}
			else if (Char == TEXT('"'))
			{
				bInQuotes = true;
			}
			else if (Char == Separator)
			{
				Row.Add(Field.TrimStartAndEnd());
				Field.Reset();
			}
			else if (Char == TEXT('\n'))
			{
				Row.Add(Field.TrimStartAndEnd());
				Field.Reset();
				Rows.Add(MoveTemp(Row));
				Row.Reset();
			}
			else if (Char != TEXT('\r'))
			{
				Field.AppendChar(Char);
			}
		}
		if (!Field.IsEmpty() || Row.Num() > 0)
		{
			Row.Add(Field.TrimStartAndEnd());
			Rows.Add(MoveTemp(Row));
		}
		return Rows;
	}

	/** One CSV file, with columns looked up by header name (any order, any case). */
	class FCsvTable
	{
	public:
		FCsvTable(const FString& InFileName, TArray<FString>& InErrors)
			: FileName(InFileName), Errors(InErrors)
		{
			const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"), FileName);
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *Path))
			{
				Errors.Add(FString::Printf(TEXT("Couldn't open Data/%s. Is it open in Excel with a lock, or missing?"), *FileName));
				return;
			}

			TArray<TArray<FString>> All = ParseCsv(Text);
			if (All.Num() == 0)
			{
				Errors.Add(FString::Printf(TEXT("Data/%s is empty."), *FileName));
				return;
			}
			for (int32 Column = 0; Column < All[0].Num(); ++Column)
			{
				Columns.Add(All[0][Column].ToLower(), Column);
			}
			for (int32 RowIndex = 1; RowIndex < All.Num(); ++RowIndex)
			{
				// Skip blank rows and rows starting with # (comments).
				const TArray<FString>& Row = All[RowIndex];
				bool bBlank = true;
				for (const FString& Cell : Row)
				{
					bBlank &= Cell.IsEmpty();
				}
				if (bBlank || (Row.Num() > 0 && Row[0].StartsWith(TEXT("#"))))
				{
					continue;
				}
				Rows.Add(Row);
				RowNumbers.Add(RowIndex + 1);
			}
		}

		int32 Num() const { return Rows.Num(); }

		FString Text(int32 Row, const TCHAR* Column) const
		{
			const int32* Index = Columns.Find(FString(Column).ToLower());
			return (Index && Rows[Row].IsValidIndex(*Index)) ? Rows[Row][*Index] : FString();
		}

		float Number(int32 Row, const TCHAR* Column, float Default) const
		{
			const FString Cell = Text(Row, Column);
			if (Cell.IsEmpty())
			{
				return Default;
			}
			float Value = Default;
			if (!LexTryParseString(Value, *Cell))
			{
				Problem(Row, FString::Printf(TEXT("%s should be a number but is \"%s\""), Column, *Cell));
				return Default;
			}
			return Value;
		}

		int32 Integer(int32 Row, const TCHAR* Column, int32 Default) const
		{
			return FMath::RoundToInt(Number(Row, Column, static_cast<float>(Default)));
		}

		bool Flag(int32 Row, const TCHAR* Column, bool Default) const
		{
			const FString Cell = Text(Row, Column).ToLower();
			if (Cell.IsEmpty())
			{
				return Default;
			}
			if (Cell == TEXT("yes") || Cell == TEXT("y") || Cell == TEXT("true") || Cell == TEXT("1") || Cell == TEXT("x"))
			{
				return true;
			}
			if (Cell == TEXT("no") || Cell == TEXT("n") || Cell == TEXT("false") || Cell == TEXT("0"))
			{
				return false;
			}
			Problem(Row, FString::Printf(TEXT("%s should be yes or no but is \"%s\""), Column, *Cell));
			return Default;
		}

		void Problem(int32 Row, const FString& Message) const
		{
			Errors.Add(FString::Printf(TEXT("Data/%s row %d: %s"), *FileName, RowNumbers[Row], *Message));
		}

	private:
		FString FileName;
		TArray<FString>& Errors;
		TMap<FString, int32> Columns;
		TArray<TArray<FString>> Rows;
		TArray<int32> RowNumbers;
	};

	template <typename SpecType>
	int32 FindByName(const TArray<SpecType>& Specs, const FString& Name)
	{
		for (int32 Index = 0; Index < Specs.Num(); ++Index)
		{
			if (Specs[Index].Name.Equals(Name, ESearchCase::IgnoreCase))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	bool ParseAbility(const FString& Text, EGridfallAbility& Out)
	{
		static const TPair<const TCHAR*, EGridfallAbility> Names[] =
		{
			{ TEXT("none"), EGridfallAbility::None },
			{ TEXT("fraggrenade"), EGridfallAbility::FragGrenade },
			{ TEXT("charge"), EGridfallAbility::Charge },
			{ TEXT("divebomb"), EGridfallAbility::DiveBomb },
			{ TEXT("piercingshot"), EGridfallAbility::PiercingShot },
			{ TEXT("shieldpulse"), EGridfallAbility::ShieldPulse },
			{ TEXT("mark"), EGridfallAbility::Mark },
			{ TEXT("cloakedstrike"), EGridfallAbility::CloakedStrike },
			{ TEXT("summon"), EGridfallAbility::Summon },
			{ TEXT("armcannon"), EGridfallAbility::ArmCannon },
			{ TEXT("flare"), EGridfallAbility::Flare },
			{ TEXT("laymines"), EGridfallAbility::LayMines },
			{ TEXT("mines"), EGridfallAbility::LayMines },
			{ TEXT("burst"), EGridfallAbility::Burst },
			{ TEXT("domeshield"), EGridfallAbility::DomeShield },
			{ TEXT("dome"), EGridfallAbility::DomeShield },
			{ TEXT("deploy"), EGridfallAbility::Deploy },
			{ TEXT("transport"), EGridfallAbility::Transport },
			{ TEXT("barrier"), EGridfallAbility::Barrier },
			{ TEXT("jetpack"), EGridfallAbility::Jetpack },
		};
		const FString Key = Text.Replace(TEXT(" "), TEXT("")).ToLower();
		if (Key.IsEmpty())
		{
			Out = EGridfallAbility::None;
			return true;
		}
		for (const TPair<const TCHAR*, EGridfallAbility>& Entry : Names)
		{
			if (Key == Entry.Key)
			{
				Out = Entry.Value;
				return true;
			}
		}
		return false;
	}

	/** "Cooldown=8, Damage=35" -> { cooldown: 8, damage: 35 }. Returns false on a malformed piece. */
	bool ParseSettings(const FString& Text, TMap<FString, FString>& Out, FString& OutBadPiece)
	{
		TArray<FString> Pieces;
		Text.Replace(TEXT(";"), TEXT(",")).ParseIntoArray(Pieces, TEXT(","), true);
		for (const FString& RawPiece : Pieces)
		{
			const FString Piece = RawPiece.TrimStartAndEnd();
			FString Key, Value;
			if (Piece.IsEmpty())
			{
				continue;
			}
			if (!Piece.Split(TEXT("="), &Key, &Value))
			{
				OutBadPiece = Piece;
				return false;
			}
			Out.Add(Key.TrimStartAndEnd().Replace(TEXT(" "), TEXT("")).ToLower(), Value.TrimStartAndEnd());
		}
		return true;
	}

	float SettingNumber(const TMap<FString, FString>& Settings, const TCHAR* Key, float Default)
	{
		const FString* Text = Settings.Find(FString(Key).ToLower());
		float Value = Default;
		return (Text && LexTryParseString(Value, **Text)) ? Value : Default;
	}

	const TCHAR* const UpgradableStats[] =
	{
		TEXT("Health"), TEXT("Armor"), TEXT("Shield"), TEXT("Damage"), TEXT("AttackInterval"), TEXT("Range"),
		TEXT("AggroRange"), TEXT("MoveSpeed"), TEXT("ProjectileSpeed"), TEXT("SplashRadius"), TEXT("Sight"),
		TEXT("Accuracy"), TEXT("Evasion"), TEXT("SquadSize"), TEXT("Magazine"), TEXT("Reload"), TEXT("Regen"), TEXT("AimTime")
	};

	/** "Armor+8, AttackInterval*0.8" -> stat changes. Returns false and the bad piece on error. */
	bool ParseStatChanges(const FString& Text, TArray<FGridfallStatChange>& Out, FString& OutBadPiece)
	{
		TArray<FString> Pieces;
		Text.Replace(TEXT(";"), TEXT(",")).ParseIntoArray(Pieces, TEXT(","), true);
		for (const FString& RawPiece : Pieces)
		{
			const FString Piece = RawPiece.Replace(TEXT(" "), TEXT(""));
			if (Piece.IsEmpty())
			{
				continue;
			}
			int32 OpIndex = INDEX_NONE;
			for (int32 Index = 1; Index < Piece.Len(); ++Index)
			{
				const TCHAR Char = Piece[Index];
				if (Char == TEXT('+') || Char == TEXT('-') || Char == TEXT('*') || Char == TEXT('='))
				{
					OpIndex = Index;
					break;
				}
			}
			FGridfallStatChange Change;
			if (OpIndex == INDEX_NONE || !LexTryParseString(Change.Value, *Piece.Mid(OpIndex + 1)))
			{
				OutBadPiece = Piece;
				return false;
			}
			Change.Stat = Piece.Left(OpIndex);
			Change.Operation = Piece[OpIndex];
			bool bKnown = false;
			for (const TCHAR* Stat : UpgradableStats)
			{
				if (Change.Stat.Equals(Stat, ESearchCase::IgnoreCase))
				{
					Change.Stat = Stat;
					bKnown = true;
				}
			}
			if (!bKnown)
			{
				OutBadPiece = Piece;
				return false;
			}
			Out.Add(Change);
		}
		return true;
	}

	bool ParseCardType(const FString& Text, EGridfallCardType& Out)
	{
		const FString Key = Text.ToLower();
		if (Key == TEXT("building")) { Out = EGridfallCardType::Building; return true; }
		if (Key == TEXT("upgrade"))  { Out = EGridfallCardType::Upgrade; return true; }
		if (Key == TEXT("tactic") || Key == TEXT("spell")) { Out = EGridfallCardType::Tactic; return true; }
		if (Key == TEXT("resource")) { Out = EGridfallCardType::Resource; return true; }
		return false;
	}

	bool ParseSpellEffect(const FString& Text, EGridfallSpellEffect& Out)
	{
		const FString Key = Text.TrimStartAndEnd().ToLower();
		if (Key.IsEmpty())                          { Out = EGridfallSpellEffect::None; return true; }
		if (Key == TEXT("damage"))                  { Out = EGridfallSpellEffect::Damage; return true; }
		if (Key == TEXT("emp"))                     { Out = EGridfallSpellEffect::EMP; return true; }
		if (Key == TEXT("smoke"))                   { Out = EGridfallSpellEffect::Smoke; return true; }
		if (Key == TEXT("heal"))                    { Out = EGridfallSpellEffect::Heal; return true; }
		if (Key == TEXT("slow"))                    { Out = EGridfallSpellEffect::Slow; return true; }
		return false;
	}

	void LoadUnits(FContentStore& Content, TArray<FString>& Errors)
	{
		FCsvTable Table(TEXT("Units.csv"), Errors);
		for (int32 Row = 0; Row < Table.Num(); ++Row)
		{
			FGridfallUnitSpec Spec;
			Spec.Name = Table.Text(Row, TEXT("Name"));
			if (Spec.Name.IsEmpty())
			{
				Table.Problem(Row, TEXT("has no Name, skipped"));
				continue;
			}
			if (FindByName(Content.Units, Spec.Name) != INDEX_NONE)
			{
				Table.Problem(Row, FString::Printf(TEXT("there are two units called %s"), *Spec.Name));
				continue;
			}
			Spec.Tier = FMath::Clamp(Table.Integer(Row, TEXT("Tier"), 1), 0, 9);
			Spec.Description = Table.Text(Row, TEXT("Description"));
			Spec.Model = Table.Text(Row, TEXT("Model"));
			Spec.SquadSize = FMath::Clamp(Table.Integer(Row, TEXT("SquadSize"), 1), 1, 20);
			Spec.MaxHealth = FMath::Max(1.f, Table.Number(Row, TEXT("Health"), Spec.MaxHealth));
			Spec.MaxArmor = FMath::Max(0.f, Table.Number(Row, TEXT("Armor"), Spec.MaxArmor));
			Spec.MaxShield = FMath::Max(0.f, Table.Number(Row, TEXT("Shield"), Spec.MaxShield));
			Spec.Damage = Table.Number(Row, TEXT("Damage"), Spec.Damage);
			Spec.AttackInterval = FMath::Max(0.05f, Table.Number(Row, TEXT("AttackInterval"), Spec.AttackInterval));
			Spec.Range = Table.Number(Row, TEXT("Range"), Spec.Range);
			Spec.AggroRange = Table.Number(Row, TEXT("AggroRange"), Spec.AggroRange);
			Spec.MoveSpeed = Table.Number(Row, TEXT("MoveSpeed"), Spec.MoveSpeed);
			Spec.ProjectileSpeed = FMath::Max(0.f, Table.Number(Row, TEXT("ProjectileSpeed"), Spec.ProjectileSpeed));
			Spec.SplashRadius = FMath::Max(0.f, Table.Number(Row, TEXT("SplashRadius"), Spec.SplashRadius));
			Spec.Accuracy = FMath::Clamp(Table.Number(Row, TEXT("Accuracy"), 100.f), 0.f, 100.f);
			Spec.Sight = FMath::Max(0.f, Table.Number(Row, TEXT("Sight"), 0.f));
			if (Spec.Sight <= 0.f)
			{
				Spec.Sight = FMath::Max(Spec.AggroRange, Spec.Range) + 200.f;
			}
			Spec.HoldRange = FMath::Max(0.f, Table.Number(Row, TEXT("HoldRange"), 0.f));
			Spec.SquadSpacing = FMath::Max(0.f, Table.Number(Row, TEXT("SquadSpacing"), 0.f));
			Spec.AimTime = FMath::Max(0.f, Table.Number(Row, TEXT("AimTime"), 0.f));
			Spec.Magazine = FMath::Max(0, Table.Integer(Row, TEXT("Magazine"), 0));
			Spec.Reload = FMath::Max(0.f, Table.Number(Row, TEXT("Reload"), 0.f));
			Spec.Regen = FMath::Max(0.f, Table.Number(Row, TEXT("Regen"), 0.f));
			Spec.UnitClass = Table.Text(Row, TEXT("Class")).Replace(TEXT(" "), TEXT("")).ToLower();
			Spec.MissSpread = FMath::Max(0.f, Table.Number(Row, TEXT("MissSpread"), 1.f));
			{
				TMap<FString, FString> Bonus;
				FString BadBonus;
				if (!ParseSettings(Table.Text(Row, TEXT("BonusAccuracyVs")), Bonus, BadBonus))
				{
					Table.Problem(Row, FString::Printf(TEXT("BonusAccuracyVs piece \"%s\" should look like Vehicle=50"), *BadBonus));
				}
				for (const TPair<FString, FString>& Entry : Bonus)
				{
					float Value = 0.f;
					if (LexTryParseString(Value, *Entry.Value))
					{
						Spec.BonusAccuracyVs.Add(Entry.Key, Value);
					}
				}
			}
			Spec.Evasion = FMath::Clamp(Table.Number(Row, TEXT("Evasion"), 0.f), 0.f, 95.f);
			Spec.TargetPriority = Table.Text(Row, TEXT("TargetPriority")).Replace(TEXT(" "), TEXT("")).ToLower();
			Spec.bFlying = Table.Flag(Row, TEXT("Flying"), false);
			Spec.bCanHitAir = Table.Flag(Row, TEXT("CanHitAir"), false);
			Spec.bHealer = Table.Flag(Row, TEXT("Healer"), false);
			FString BadPiece;
			if (!ParseSettings(Table.Text(Row, TEXT("AbilitySettings")), Spec.AbilitySettings, BadPiece))
			{
				Table.Problem(Row, FString::Printf(TEXT("AbilitySettings piece \"%s\" should look like Name=Number"), *BadPiece));
			}

			TArray<FString> LevelPieces;
			Table.Text(Row, TEXT("LevelXP")).Replace(TEXT(";"), TEXT(",")).ParseIntoArray(LevelPieces, TEXT(","), true);
			for (const FString& Piece : LevelPieces)
			{
				float Needed = 0.f;
				if (!LexTryParseString(Needed, *Piece.TrimStartAndEnd()) || Needed <= 0.f)
				{
					Table.Problem(Row, FString::Printf(TEXT("LevelXP should be numbers like 200, 600, 1200, but has \"%s\""), *Piece));
					break;
				}
				if (Spec.LevelXP.Num() > 0 && Needed <= Spec.LevelXP.Last())
				{
					Table.Problem(Row, TEXT("LevelXP numbers must go up (they're the total XP for each level)"));
					break;
				}
				Spec.LevelXP.Add(Needed);
			}
			const float Width = FMath::Max(10.f, Table.Number(Row, TEXT("Width"), 80.f));
			const float Height = FMath::Max(10.f, Table.Number(Row, TEXT("Height"), 120.f));
			Spec.BodySize = FVector(Width, Width, Height);

			const FString AbilityText = Table.Text(Row, TEXT("Ability"));
			EGridfallAbility Ability = EGridfallAbility::None;
			if (!ParseAbility(AbilityText, Ability))
			{
				Table.Problem(Row, FString::Printf(TEXT("unknown Ability \"%s\" (see Data/README.md for the list)"), *AbilityText));
				Ability = EGridfallAbility::None;
			}
			const TMap<FString, FString> Settings = Spec.AbilitySettings;
			GridfallContent::SetAbility(Spec, Ability, Settings);
			Content.Units.Add(Spec);
		}
	}

	void LoadBuildings(FContentStore& Content, TArray<FString>& Errors)
	{
		FCsvTable Table(TEXT("Buildings.csv"), Errors);
		for (int32 Row = 0; Row < Table.Num(); ++Row)
		{
			FGridfallBuildingSpec Spec;
			Spec.Name = Table.Text(Row, TEXT("Name"));
			if (Spec.Name.IsEmpty())
			{
				Table.Problem(Row, TEXT("has no Name, skipped"));
				continue;
			}
			Spec.Description = Table.Text(Row, TEXT("Description"));
			Spec.Model = Table.Text(Row, TEXT("Model"));

			const FString UnitName = Table.Text(Row, TEXT("Unit"));
			Spec.UnitType = UnitName.IsEmpty() ? INDEX_NONE : FindByName(Content.Units, UnitName);
			if (!UnitName.IsEmpty() && Spec.UnitType == INDEX_NONE)
			{
				Table.Problem(Row, FString::Printf(TEXT("Unit \"%s\" isn't in Units.csv"), *UnitName));
			}

			Spec.SpawnInterval = FMath::Max(0.5f, Table.Number(Row, TEXT("SpawnInterval"), Spec.SpawnInterval));
			Spec.MaxHealth = FMath::Max(1.f, Table.Number(Row, TEXT("Health"), Spec.MaxHealth));
			Spec.MaxArmor = FMath::Max(0.f, Table.Number(Row, TEXT("Armor"), Spec.MaxArmor));
			Spec.MaxShield = FMath::Max(0.f, Table.Number(Row, TEXT("Shield"), Spec.MaxShield));
			const float Width = FMath::Max(50.f, Table.Number(Row, TEXT("Width"), 400.f));
			const float Height = FMath::Max(50.f, Table.Number(Row, TEXT("Height"), 300.f));
			Spec.Size = FVector(Width, Width, Height);
			Spec.TurretDamage = Table.Number(Row, TEXT("TurretDamage"), 0.f);
			Spec.TurretInterval = FMath::Max(0.05f, Table.Number(Row, TEXT("TurretInterval"), Spec.TurretInterval));
			Spec.TurretRange = Table.Number(Row, TEXT("TurretRange"), 0.f);
			Spec.TurretProjectileSpeed = FMath::Max(100.f, Table.Number(Row, TEXT("TurretProjectileSpeed"), Spec.TurretProjectileSpeed));
			Spec.TurretSplashRadius = FMath::Max(0.f, Table.Number(Row, TEXT("TurretSplashRadius"), 0.f));
			Spec.bTurretAirOnly = Table.Flag(Row, TEXT("TurretAirOnly"), false);
			Spec.TurretAccuracy = FMath::Clamp(Table.Number(Row, TEXT("TurretAccuracy"), 100.f), 0.f, 100.f);
			// A turret always sees at least as far as it shoots.
			Spec.Sight = FMath::Max(Table.Number(Row, TEXT("Sight"), Spec.Sight), Spec.TurretRange > 0.f ? Spec.TurretRange + 200.f : 0.f);
			Spec.HealPerSecond = FMath::Max(0.f, Table.Number(Row, TEXT("HealPerSecond"), 0.f));
			Spec.HealRadius = FMath::Max(0.f, Table.Number(Row, TEXT("HealRadius"), 0.f));

			if (Spec.UnitType == INDEX_NONE && Spec.TurretDamage <= 0.f && Spec.HealPerSecond <= 0.f)
			{
				Table.Problem(Row, TEXT("has no Unit, TurretDamage or HealPerSecond, so it won't do anything"));
			}
			Content.Buildings.Add(Spec);
		}
	}

	void LoadCards(FContentStore& Content, TArray<FString>& Errors)
	{
		FCsvTable Table(TEXT("Cards.csv"), Errors);
		for (int32 Row = 0; Row < Table.Num(); ++Row)
		{
			FGridfallCardSpec Spec;
			Spec.Name = Table.Text(Row, TEXT("Name"));
			if (Spec.Name.IsEmpty())
			{
				Table.Problem(Row, TEXT("has no Name, skipped"));
				continue;
			}
			const FString TypeText = Table.Text(Row, TEXT("Type"));
			if (!ParseCardType(TypeText, Spec.Type))
			{
				Table.Problem(Row, FString::Printf(TEXT("unknown Type \"%s\" (use Building, Upgrade, Tactic or Resource), skipped"), *TypeText));
				continue;
			}
			if (!Table.Text(Row, TEXT("Building")).IsEmpty() && Spec.Type != EGridfallCardType::Building)
			{
				// A card that names a building is always a building card (guards against an Excel fill-down).
				Table.Problem(Row, FString::Printf(TEXT("names a Building but its Type is \"%s\"; treated as Building"), *TypeText));
				Spec.Type = EGridfallCardType::Building;
			}
			Spec.Cost = FMath::Max(0, Table.Integer(Row, TEXT("Cost"), 0));
			Spec.IncomeBonus = Table.Number(Row, TEXT("IncomeBonus"), 0.f);
			Spec.InstantEnergy = Table.Number(Row, TEXT("InstantEnergy"), 0.f);
			Spec.EffectDuration = FMath::Max(0.f, Table.Number(Row, TEXT("EffectDuration"), 0.f));
			Spec.AttackSpeedMultiplier = FMath::Max(0.05f, Table.Number(Row, TEXT("AttackSpeedMultiplier"), 1.f));
			Spec.DamageTakenMultiplier = FMath::Max(0.f, Table.Number(Row, TEXT("DamageTakenMultiplier"), 1.f));
			Spec.ShieldPercent = FMath::Max(0.f, Table.Number(Row, TEXT("ShieldPercent"), 0.f));
			Spec.bOneUse = Table.Flag(Row, TEXT("OneUse"), false);
			Spec.Description = Table.Text(Row, TEXT("Description"));
			const FString SpellText = Table.Text(Row, TEXT("SpellEffect"));
			if (!ParseSpellEffect(SpellText, Spec.SpellEffect))
			{
				Table.Problem(Row, FString::Printf(TEXT("SpellEffect should be Damage, EMP, Smoke, Heal or Slow, not \"%s\""), *SpellText));
			}
			Spec.Radius = FMath::Max(0.f, Table.Number(Row, TEXT("Radius"), 0.f));
			Spec.Amount = FMath::Max(0.f, Table.Number(Row, TEXT("Amount"), 0.f));
			Spec.Delay = FMath::Max(0.f, Table.Number(Row, TEXT("Delay"), 0.f));
			if (Spec.IsTargetedSpell())
			{
				// Targeted spells are tactics you drop on the map.
				Spec.Type = EGridfallCardType::Tactic;
				if (Spec.Radius <= 0.f)
				{
					Spec.Radius = 600.f;
					Table.Problem(Row, TEXT("is a spell with no Radius; using 600"));
				}
			}

			const FString BuildingName = Table.Text(Row, TEXT("Building"));
			if (Spec.Type == EGridfallCardType::Building)
			{
				Spec.BuildingType = FindByName(Content.Buildings, BuildingName);
				if (Spec.BuildingType == INDEX_NONE)
				{
					Table.Problem(Row, FString::Printf(TEXT("Building \"%s\" isn't in Buildings.csv, skipped"), *BuildingName));
					continue;
				}
				// A building card is the tier of the unit its building spawns (turrets: tier 1).
				const int32 SpawnedUnit = Content.Buildings[Spec.BuildingType].UnitType;
				if (Content.Units.IsValidIndex(SpawnedUnit))
				{
					Spec.Tier = FMath::Max(1, Content.Units[SpawnedUnit].Tier);
				}
			}
			// The Tier column, if filled in, wins.
			Spec.Tier = FMath::Clamp(Table.Integer(Row, TEXT("Tier"), Spec.Tier), 1, 9);

			const FString EffectUnit = Table.Text(Row, TEXT("EffectUnit"));
			if (!EffectUnit.IsEmpty())
			{
				Spec.EffectUnitType = FindByName(Content.Units, EffectUnit);
				if (Spec.EffectUnitType == INDEX_NONE)
				{
					Table.Problem(Row, FString::Printf(TEXT("EffectUnit \"%s\" isn't in Units.csv"), *EffectUnit));
				}
			}
			if (Spec.Type == EGridfallCardType::Tactic && Spec.EffectDuration <= 0.f && !Spec.IsTargetedSpell())
			{
				Table.Problem(Row, TEXT("is a Tactic with no EffectDuration, so it does nothing"));
			}
			Content.Cards.Add(Spec);
		}
	}

	void LoadUpgrades(FContentStore& Content, TArray<FString>& Errors)
	{
		FCsvTable Table(TEXT("UnitUpgrades.csv"), Errors);
		for (int32 Row = 0; Row < Table.Num(); ++Row)
		{
			FGridfallUnitUpgradeSpec Spec;
			Spec.Name = Table.Text(Row, TEXT("Upgrade"));
			const FString UnitName = Table.Text(Row, TEXT("Unit"));
			Spec.UnitType = FindByName(Content.Units, UnitName);
			if (Spec.UnitType == INDEX_NONE)
			{
				Table.Problem(Row, FString::Printf(TEXT("Unit \"%s\" isn't in Units.csv, skipped"), *UnitName));
				continue;
			}
			if (Spec.Name.IsEmpty())
			{
				Table.Problem(Row, TEXT("has no Upgrade name, skipped"));
				continue;
			}
			Spec.Level = FMath::Max(1, Table.Integer(Row, TEXT("Level"), 1));
			if (Spec.Level > Content.Units[Spec.UnitType].LevelXP.Num())
			{
				Table.Problem(Row, FString::Printf(TEXT("needs level %d, but %s's LevelXP only has %d levels"),
					Spec.Level, *UnitName, Content.Units[Spec.UnitType].LevelXP.Num()));
			}
			Spec.SquadMember = FMath::Max(0, Table.Integer(Row, TEXT("SquadMember"), 0));
			if (Spec.SquadMember > Content.Units[Spec.UnitType].SquadSize)
			{
				Table.Problem(Row, FString::Printf(TEXT("SquadMember %d, but %s only has %d per squad"), Spec.SquadMember, *UnitName, Content.Units[Spec.UnitType].SquadSize));
			}
			Spec.Cost = FMath::Max(0, Table.Integer(Row, TEXT("Cost"), 0));
			Spec.Description = Table.Text(Row, TEXT("Description"));

			FString BadPiece;
			if (!ParseStatChanges(Table.Text(Row, TEXT("StatChanges")), Spec.StatChanges, BadPiece))
			{
				Table.Problem(Row, FString::Printf(TEXT("StatChanges piece \"%s\" should look like Armor+8 (a stat name, + - * or =, a number)"), *BadPiece));
			}
			const FString AbilityText = Table.Text(Row, TEXT("Ability"));
			if (!ParseAbility(AbilityText, Spec.Ability))
			{
				Table.Problem(Row, FString::Printf(TEXT("unknown Ability \"%s\""), *AbilityText));
			}
			if (!ParseSettings(Table.Text(Row, TEXT("AbilitySettings")), Spec.AbilitySettings, BadPiece))
			{
				Table.Problem(Row, FString::Printf(TEXT("AbilitySettings piece \"%s\" should look like Name=Number"), *BadPiece));
			}
			Spec.bReplacesAbility = Table.Flag(Row, TEXT("ReplaceAbility"), false);
			Content.Upgrades.Add(Spec);
		}
	}

	void LoadNeutrals(FContentStore& Content, TArray<FString>& Errors)
	{
		FCsvTable Table(TEXT("Neutrals.csv"), Errors);
		for (int32 Row = 0; Row < Table.Num(); ++Row)
		{
			FGridfallNeutralSpec Spec;
			Spec.Name = Table.Text(Row, TEXT("Name"));
			if (Spec.Name.IsEmpty())
			{
				continue;
			}
			Spec.Description = Table.Text(Row, TEXT("Description"));
			Spec.Model = Table.Text(Row, TEXT("Model"));

			const FString LaneText = Table.Text(Row, TEXT("Lane")).ToLower();
			if (LaneText == TEXT("left"))         Spec.Lane = 0;
			else if (LaneText == TEXT("middle"))  Spec.Lane = 1;
			else if (LaneText == TEXT("right"))   Spec.Lane = 2;
			else
			{
				Table.Problem(Row, FString::Printf(TEXT("Lane should be Left, Middle or Right, not \"%s\""), *LaneText));
				continue;
			}
			Spec.Along = FMath::Max(0.f, Table.Number(Row, TEXT("Along"), 0.f));
			Spec.MaxHealth = FMath::Max(1.f, Table.Number(Row, TEXT("Health"), Spec.MaxHealth));
			Spec.MaxArmor = FMath::Max(0.f, Table.Number(Row, TEXT("Armor"), Spec.MaxArmor));
			Spec.MaxShield = FMath::Max(0.f, Table.Number(Row, TEXT("Shield"), Spec.MaxShield));
			const float Width = FMath::Max(50.f, Table.Number(Row, TEXT("Width"), 400.f));
			const float Height = FMath::Max(50.f, Table.Number(Row, TEXT("Height"), 300.f));
			Spec.Size = FVector(Width, Width, Height);
			Spec.TurretDamage = Table.Number(Row, TEXT("TurretDamage"), 0.f);
			Spec.TurretInterval = FMath::Max(0.05f, Table.Number(Row, TEXT("TurretInterval"), Spec.TurretInterval));
			Spec.TurretRange = Table.Number(Row, TEXT("TurretRange"), 0.f);
			Spec.TurretProjectileSpeed = FMath::Max(100.f, Table.Number(Row, TEXT("TurretProjectileSpeed"), Spec.TurretProjectileSpeed));
			Spec.TurretSplashRadius = FMath::Max(0.f, Table.Number(Row, TEXT("TurretSplashRadius"), 0.f));
			Spec.TurretAccuracy = FMath::Clamp(Table.Number(Row, TEXT("TurretAccuracy"), 100.f), 0.f, 100.f);
			Spec.RespawnTime = FMath::Max(0.f, Table.Number(Row, TEXT("RespawnTime"), 0.f));

			const FString RewardName = Table.Text(Row, TEXT("Reward"));
			Spec.RewardCardId = FindByName(Content.Cards, RewardName);
			if (!RewardName.IsEmpty() && Spec.RewardCardId == INDEX_NONE)
			{
				Table.Problem(Row, FString::Printf(TEXT("Reward \"%s\" isn't in Cards.csv"), *RewardName));
			}
			else if (Spec.RewardCardId != INDEX_NONE && Content.Cards[Spec.RewardCardId].Type == EGridfallCardType::Building)
			{
				Table.Problem(Row, TEXT("Reward can't be a building card"));
				Spec.RewardCardId = INDEX_NONE;
			}
			Content.Neutrals.Add(Spec);
		}
	}

	void LoadCoreLevels(FContentStore& Content, TArray<FString>& Errors)
	{
		FCsvTable Table(TEXT("Core.csv"), Errors);
		for (int32 Row = 0; Row < Table.Num(); ++Row)
		{
			FGridfallCoreLevelSpec Spec;
			Spec.Level = Table.Integer(Row, TEXT("Level"), Content.CoreLevels.Num() + 1);
			if (Spec.Level != Content.CoreLevels.Num() + 1)
			{
				Table.Problem(Row, FString::Printf(TEXT("levels must go 1, 2, 3... in order; expected %d"), Content.CoreLevels.Num() + 1));
				continue;
			}
			Spec.Cost = FMath::Max(0, Table.Integer(Row, TEXT("Cost"), 0));
			Spec.SpawnInterval = FMath::Max(1.f, Table.Number(Row, TEXT("SpawnInterval"), Spec.SpawnInterval));
			Spec.Description = Table.Text(Row, TEXT("Description"));

			TArray<FString> Names;
			Table.Text(Row, TEXT("Units")).Replace(TEXT(";"), TEXT(",")).ParseIntoArray(Names, TEXT(","), true);
			for (const FString& RawName : Names)
			{
				const FString UnitName = RawName.TrimStartAndEnd();
				const int32 UnitType = FindByName(Content.Units, UnitName);
				if (UnitType == INDEX_NONE)
				{
					Table.Problem(Row, FString::Printf(TEXT("Unit \"%s\" isn't in Units.csv"), *UnitName));
				}
				else
				{
					Spec.UnitTypes.Add(UnitType);
				}
			}
			Content.CoreLevels.Add(Spec);
		}
	}

	void LoadRules(FContentStore& Content, TArray<FString>& Errors)
	{
		FCsvTable Table(TEXT("Combat.csv"), Errors);
		for (int32 Row = 0; Row < Table.Num(); ++Row)
		{
			const FString Name = Table.Text(Row, TEXT("Rule"));
			if (!Name.IsEmpty())
			{
				Content.Rules.Add(Name.ToLower(), Table.Number(Row, TEXT("Value"), 0.f));
			}
		}
	}

	void LoadDecks(FContentStore& Content, TArray<FString>& Errors)
	{
		FCsvTable Table(TEXT("Decks.csv"), Errors);
		for (int32 Row = 0; Row < Table.Num(); ++Row)
		{
			const FString DeckName = Table.Text(Row, TEXT("Deck")).ToLower();
			const FString CardName = Table.Text(Row, TEXT("Card"));
			const int32 Copies = FMath::Clamp(Table.Integer(Row, TEXT("Copies"), 1), 0, 60);
			const int32 CardId = FindByName(Content.Cards, CardName);
			if (CardId == INDEX_NONE)
			{
				Table.Problem(Row, FString::Printf(TEXT("Card \"%s\" isn't in Cards.csv"), *CardName));
				continue;
			}

			TArray<int32>* Deck = nullptr;
			if (DeckName == TEXT("unit"))
			{
				Deck = &Content.UnitDeck;
			}
			else if (DeckName == TEXT("support") || DeckName == TEXT("resource"))
			{
				Deck = &Content.ResourceDeck;
			}
			else
			{
				Table.Problem(Row, FString::Printf(TEXT("Deck should be Unit or Support, not \"%s\""), *DeckName));
				continue;
			}
			for (int32 Copy = 0; Copy < Copies; ++Copy)
			{
				Deck->Add(CardId);
			}
		}
	}

	/**
	 * Turns what someone typed in Models.csv into a full Unreal asset path.
	 * Accepts "/Game/Gridfall/Units/Enforcer/SK_Enforcer", "Gridfall/Units/Enforcer/SK_Enforcer",
	 * "Content/Gridfall/...", backslashes, and a trailing ".uasset".
	 */
	FString ToAssetPath(FString Text)
	{
		Text.TrimStartAndEndInline();
		Text.ReplaceInline(TEXT("\\"), TEXT("/"));
		Text.RemoveFromEnd(TEXT(".uasset"));
		if (Text.IsEmpty())
		{
			return Text;
		}
		if (Text.StartsWith(TEXT("Content/")))
		{
			Text = TEXT("/Game/") + Text.Mid(8);
		}
		else if (!Text.StartsWith(TEXT("/")))
		{
			Text = TEXT("/Game/") + Text;
		}
		// "/Game/A/B" -> "/Game/A/B.B" (package path + object name).
		const FString LastPart = FPaths::GetCleanFilename(Text);
		if (!LastPart.Contains(TEXT(".")))
		{
			Text += TEXT(".") + LastPart;
		}
		return Text;
	}

	/**
	 * Reads an asset path from a cell and checks the asset exists, so a typo or a pack that
	 * isn't on this PC shows on screen instead of silently falling back. Empty cell = null.
	 */
	FSoftObjectPath CheckedAsset(const FCsvTable& Table, int32 Row, const TCHAR* Column, bool& bMissing)
	{
		const FString Path = ToAssetPath(Table.Text(Row, Column));
		if (Path.IsEmpty())
		{
			return FSoftObjectPath();
		}
		const FString Package = FPackageName::ObjectPathToPackageName(Path);
		// Skipped during engine start-up (settings load the data very early); checked on every Play.
		if (!GIsInitialLoad && !FPackageName::DoesPackageExist(Package))
		{
			Table.Problem(Row, FString::Printf(TEXT("%s: can't find %s in Content. Is the pack on this PC?"), Column, *Package));
			bMissing = true;
			return FSoftObjectPath();
		}
		return FSoftObjectPath(Path);
	}

	void LoadEffects(FContentStore& Content, TArray<FString>& Errors)
	{
		FCsvTable Table(TEXT("Effects.csv"), Errors);
		for (int32 Row = 0; Row < Table.Num(); ++Row)
		{
			FGridfallEffectSpec Spec;
			Spec.Name = Table.Text(Row, TEXT("Name"));
			if (Spec.Name.IsEmpty())
			{
				continue;
			}
			bool bMissing = false;
			Spec.Asset = CheckedAsset(Table, Row, TEXT("Asset"), bMissing);
			if (Spec.Asset.IsNull())
			{
				continue; // blank or missing: the built-in effect is used
			}
			Spec.Scale = FMath::Max(0.01f, Table.Number(Row, TEXT("Scale"), 1.f));
			Spec.Radius = FMath::Max(0.f, Table.Number(Row, TEXT("Radius"), 0.f));
			Spec.Brightness = FMath::Max(0.f, Table.Number(Row, TEXT("Brightness"), 1.f));
			Spec.ColorParam = Table.Text(Row, TEXT("ColorParam")).TrimStartAndEnd();
			Spec.ScaleParam = Table.Text(Row, TEXT("ScaleParam")).TrimStartAndEnd();
			Spec.Lifetime = FMath::Clamp(Table.Number(Row, TEXT("Lifetime"), 1.5f), 0.1f, 30.f);
			Content.Effects.Add(Spec.Name.ToLower(), Spec);
		}
	}

	void LoadEnvironment(FContentStore& Content, TArray<FString>& Errors)
	{
		FCsvTable Table(TEXT("Environment.csv"), Errors);
		for (int32 Row = 0; Row < Table.Num(); ++Row)
		{
			FGridfallEnvironmentSpec Spec;
			Spec.Kind = Table.Text(Row, TEXT("Kind")).TrimStartAndEnd();
			if (Spec.Kind.IsEmpty())
			{
				continue;
			}
			bool bMissing = false;
			Spec.Asset = CheckedAsset(Table, Row, TEXT("Asset"), bMissing);
			Spec.Normal = CheckedAsset(Table, Row, TEXT("Normal"), bMissing);
			if (Spec.Asset.IsNull())
			{
				continue;
			}
			Spec.Scale = FMath::Max(0.01f, Table.Number(Row, TEXT("Scale"), 1.f));
			Spec.Height = FMath::Max(0.f, Table.Number(Row, TEXT("Height"), 0.f));
			Spec.Count = FMath::Clamp(Table.Integer(Row, TEXT("Count"), 0), 0, 50000);
			// Tint: "R G B" from 0 to 1 (e.g. "1 0.9 0.8"). Blank = no change.
			TArray<FString> TintParts;
			Table.Text(Row, TEXT("Tint")).ParseIntoArrayWS(TintParts);
			if (TintParts.Num() == 3)
			{
				Spec.Tint = FLinearColor(FCString::Atof(*TintParts[0]), FCString::Atof(*TintParts[1]), FCString::Atof(*TintParts[2]));
			}
			Content.Environment.Add(Spec);
		}
	}

	void LoadModels(FContentStore& Content, TArray<FString>& Errors)
	{
		FCsvTable Table(TEXT("Models.csv"), Errors);
		for (int32 Row = 0; Row < Table.Num(); ++Row)
		{
			const FString Name = Table.Text(Row, TEXT("Name"));
			if (Name.IsEmpty())
			{
				continue;
			}
			const int32 UnitType = FindByName(Content.Units, Name);
			const int32 BuildingType = FindByName(Content.Buildings, Name);
			const bool bIsCore = Name.Equals(TEXT("Core"), ESearchCase::IgnoreCase);
			if (UnitType == INDEX_NONE && BuildingType == INDEX_NONE && !bIsCore)
			{
				Table.Problem(Row, FString::Printf(TEXT("\"%s\" isn't a unit, building or Core"), *Name));
				continue;
			}

			bool bMissing = false;
			auto Asset = [&](const TCHAR* Column) -> FSoftObjectPath
			{
				return CheckedAsset(Table, Row, Column, bMissing);
			};

			FGridfallVisual Visual;
			Visual.Name = Name;
			const FSoftObjectPath Mesh = Asset(TEXT("Mesh"));
			if (Mesh.IsNull())
			{
				if (!bMissing)
				{
					Table.Problem(Row, TEXT("has no Mesh, so it keeps the placeholder model"));
				}
				continue;
			}
			// Either kind of mesh works; the game tries skeletal (animated) first.
			Visual.SkeletalMesh = TSoftObjectPtr<USkeletalMesh>(Mesh);
			Visual.StaticMesh = TSoftObjectPtr<UStaticMesh>(Mesh);
			Visual.IdleAnimation = TSoftObjectPtr<UAnimSequence>(Asset(TEXT("Idle")));
			Visual.WalkAnimation = TSoftObjectPtr<UAnimSequence>(Asset(TEXT("Walk")));
			Visual.AttackAnimation = TSoftObjectPtr<UAnimSequence>(Asset(TEXT("Attack")));
			Visual.AbilityAnimation = TSoftObjectPtr<UAnimSequence>(Asset(TEXT("Ability")));
			Visual.DeathAnimation = TSoftObjectPtr<UAnimSequence>(Asset(TEXT("Death")));

			// Height: blank = the unit's/building's Height from its own sheet, 0 = keep the model's own size.
			float DefaultHeight = 0.f;
			if (UnitType != INDEX_NONE)
			{
				DefaultHeight = Content.Units[UnitType].BodySize.Z;
			}
			else if (BuildingType != INDEX_NONE)
			{
				DefaultHeight = Content.Buildings[BuildingType].Size.Z;
			}
			Visual.FitHeight = FMath::Max(0.f, Table.Number(Row, TEXT("Height"), DefaultHeight));
			Visual.Scale = FMath::Max(0.01f, Table.Number(Row, TEXT("Scale"), 1.f));
			Visual.YawOffset = Table.Number(Row, TEXT("Yaw"), 0.f);
			Visual.Offset = FVector(0.f, 0.f, Table.Number(Row, TEXT("OffsetZ"), 0.f));
			Visual.WalkAnimationSpeed = FMath::Max(0.f, Table.Number(Row, TEXT("WalkAnimSpeed"), 0.f));
			Visual.bShowTeamRing = Table.Flag(Row, TEXT("TeamRing"), true);
			Visual.TeamMaterials = Table.Text(Row, TEXT("TeamMaterials"));
			Visual.GlowStrength = FMath::Max(0.f, Table.Number(Row, TEXT("GlowStrength"), Visual.GlowStrength));
			Content.Models.Add(Name.ToLower(), Visual);
		}
	}

	const FContentStore& LoadedStore()
	{
		FContentStore& Content = Store();
		if (!Content.bLoaded)
		{
			GridfallContent::Reload();
		}
		return Content;
	}
}

TArray<FString> GridfallContent::Reload()
{
	FContentStore Fresh;
	TArray<FString> Errors;
	LoadUnits(Fresh, Errors);
	LoadBuildings(Fresh, Errors);
	LoadCards(Fresh, Errors);
	LoadUpgrades(Fresh, Errors);

	// One generated Level Up card per unit that has upgrades.
	for (int32 UnitType = 0; UnitType < Fresh.Units.Num(); ++UnitType)
	{
		FGridfallUnitSpec& Unit = Fresh.Units[UnitType];
		const bool bHasUpgrades = Fresh.Upgrades.ContainsByPredicate([UnitType](const FGridfallUnitUpgradeSpec& Upgrade) { return Upgrade.UnitType == UnitType; });
		if (!bHasUpgrades)
		{
			continue;
		}
		FGridfallCardSpec Card;
		Card.Name = FString::Printf(TEXT("Level Up: %s"), *Unit.Name);
		Card.Type = EGridfallCardType::LevelUp;
		Card.EffectUnitType = UnitType;
		Card.Description = FString::Printf(TEXT("Your %s leveled up. Play to pick an upgrade."), *Unit.Name);
		Unit.LevelUpCardId = Fresh.Cards.Add(Card);
	}
	LoadDecks(Fresh, Errors);
	LoadNeutrals(Fresh, Errors);
	LoadCoreLevels(Fresh, Errors);
	LoadRules(Fresh, Errors);
	LoadModels(Fresh, Errors);
	LoadEffects(Fresh, Errors);
	LoadEnvironment(Fresh, Errors);
	Fresh.bLoaded = true;
	Store() = MoveTemp(Fresh);

	for (const FString& Error : Errors)
	{
		UE_LOG(LogTemp, Warning, TEXT("Gridfall data: %s"), *Error);
	}
	return Errors;
}

float GridfallContent::GetRule(const TCHAR* Name, float Default)
{
	const float* Value = LoadedStore().Rules.Find(FString(Name).ToLower());
	return Value ? *Value : Default;
}

const TArray<FGridfallUnitSpec>& GridfallContent::GetUnitSpecs()
{
	return LoadedStore().Units;
}

const TArray<FGridfallBuildingSpec>& GridfallContent::GetBuildingSpecs()
{
	return LoadedStore().Buildings;
}

const TArray<FGridfallCardSpec>& GridfallContent::GetCardSpecs()
{
	return LoadedStore().Cards;
}

const TArray<FGridfallUnitUpgradeSpec>& GridfallContent::GetUnitUpgradeSpecs()
{
	return LoadedStore().Upgrades;
}

const FGridfallEffectSpec* GridfallContent::FindEffect(const FString& Name)
{
	return LoadedStore().Effects.Find(Name.ToLower());
}

TArray<const FGridfallEnvironmentSpec*> GridfallContent::GetEnvironment(const FString& Kind)
{
	TArray<const FGridfallEnvironmentSpec*> Matches;
	for (const FGridfallEnvironmentSpec& Spec : LoadedStore().Environment)
	{
		if (Spec.Kind.Equals(Kind, ESearchCase::IgnoreCase))
		{
			Matches.Add(&Spec);
		}
	}
	return Matches;
}

const FGridfallVisual* GridfallContent::FindModel(const FString& Name)
{
	return LoadedStore().Models.Find(Name.ToLower());
}

const TArray<FGridfallNeutralSpec>& GridfallContent::GetNeutralSpecs()
{
	return LoadedStore().Neutrals;
}

const FGridfallNeutralSpec* GridfallContent::FindNeutral(int32 NeutralType)
{
	const TArray<FGridfallNeutralSpec>& Specs = GetNeutralSpecs();
	return Specs.IsValidIndex(NeutralType) ? &Specs[NeutralType] : nullptr;
}

const TArray<FGridfallCoreLevelSpec>& GridfallContent::GetCoreLevels()
{
	return LoadedStore().CoreLevels;
}

const FGridfallCoreLevelSpec* GridfallContent::FindCoreLevel(int32 Level)
{
	const TArray<FGridfallCoreLevelSpec>& Levels = GetCoreLevels();
	return Levels.IsValidIndex(Level - 1) ? &Levels[Level - 1] : nullptr;
}

const FGridfallUnitSpec* GridfallContent::FindUnit(int32 UnitType)
{
	const TArray<FGridfallUnitSpec>& Specs = GetUnitSpecs();
	return Specs.IsValidIndex(UnitType) ? &Specs[UnitType] : nullptr;
}

const FGridfallBuildingSpec* GridfallContent::FindBuilding(int32 BuildingType)
{
	const TArray<FGridfallBuildingSpec>& Specs = GetBuildingSpecs();
	return Specs.IsValidIndex(BuildingType) ? &Specs[BuildingType] : nullptr;
}

const FGridfallCardSpec* GridfallContent::FindCard(int32 CardId)
{
	const TArray<FGridfallCardSpec>& Specs = GetCardSpecs();
	return Specs.IsValidIndex(CardId) ? &Specs[CardId] : nullptr;
}

TArray<int32> GridfallContent::MakeStarterUnitDeck()
{
	return LoadedStore().UnitDeck;
}

TArray<int32> GridfallContent::MakeStarterResourceDeck()
{
	return LoadedStore().ResourceDeck;
}

FString GridfallContent::GetCardTypeName(EGridfallCardType Type)
{
	switch (Type)
	{
	case EGridfallCardType::Building: return TEXT("Building");
	case EGridfallCardType::Upgrade:  return TEXT("Upgrade");
	case EGridfallCardType::Tactic:   return TEXT("Tactic");
	case EGridfallCardType::Resource: return TEXT("Resource");
	case EGridfallCardType::LevelUp:  return TEXT("Level Up");
	default:                          return TEXT("Card");
	}
}

FString GridfallContent::GetSpellEffectName(EGridfallSpellEffect Effect)
{
	switch (Effect)
	{
	case EGridfallSpellEffect::Damage: return TEXT("Damage");
	case EGridfallSpellEffect::EMP:    return TEXT("EMP");
	case EGridfallSpellEffect::Smoke:  return TEXT("Smoke");
	case EGridfallSpellEffect::Heal:   return TEXT("Heal");
	case EGridfallSpellEffect::Slow:   return TEXT("Slow");
	default:                           return FString();
	}
}

FLinearColor GridfallContent::GetSpellColor(EGridfallSpellEffect Effect)
{
	switch (Effect)
	{
	case EGridfallSpellEffect::Damage: return FLinearColor(1.f, 0.45f, 0.1f);
	case EGridfallSpellEffect::EMP:    return FLinearColor(0.3f, 0.65f, 1.f);
	case EGridfallSpellEffect::Smoke:  return FLinearColor(0.6f, 0.62f, 0.66f);
	case EGridfallSpellEffect::Heal:   return FLinearColor(0.3f, 1.f, 0.45f);
	case EGridfallSpellEffect::Slow:   return FLinearColor(0.75f, 0.4f, 1.f);
	default:                           return FLinearColor::White;
	}
}

EGridfallCardCategory GridfallContent::GetCardCategory(const FGridfallCardSpec& Card)
{
	switch (Card.Type)
	{
	case EGridfallCardType::Building:
	{
		const FGridfallBuildingSpec* Building = FindBuilding(Card.BuildingType);
		return Building && Building->UnitType == INDEX_NONE ? EGridfallCardCategory::Defense : EGridfallCardCategory::Unit;
	}
	case EGridfallCardType::Resource: return EGridfallCardCategory::Economy;
	case EGridfallCardType::LevelUp:  return EGridfallCardCategory::LevelUp;
	default:
		// Any other card that hands out energy counts as economy.
		if (Card.InstantEnergy > 0.f || Card.IncomeBonus > 0.f)
		{
			return EGridfallCardCategory::Economy;
		}
		return Card.Type == EGridfallCardType::Upgrade ? EGridfallCardCategory::Upgrade : EGridfallCardCategory::Spell;
	}
}

FString GridfallContent::GetCardCategoryName(EGridfallCardCategory Category)
{
	switch (Category)
	{
	case EGridfallCardCategory::Unit:    return TEXT("Unit");
	case EGridfallCardCategory::Defense: return TEXT("Defense");
	case EGridfallCardCategory::Spell:   return TEXT("Spell");
	case EGridfallCardCategory::Upgrade: return TEXT("Upgrade");
	case EGridfallCardCategory::Economy: return TEXT("Economy");
	default:                             return TEXT("Level Up");
	}
}

FLinearColor GridfallContent::GetCardCategoryColor(EGridfallCardCategory Category)
{
	switch (Category)
	{
	case EGridfallCardCategory::Unit:    return FLinearColor(0.25f, 0.55f, 1.f);
	case EGridfallCardCategory::Defense: return FLinearColor(1.f, 0.55f, 0.15f);
	case EGridfallCardCategory::Spell:   return FLinearColor(0.72f, 0.38f, 1.f);
	case EGridfallCardCategory::Upgrade: return FLinearColor(0.3f, 0.9f, 0.4f);
	case EGridfallCardCategory::Economy: return FLinearColor(1.f, 0.84f, 0.2f);
	default:                             return FLinearColor(1.f, 0.45f, 0.75f);
	}
}

FString GridfallContent::GetAbilityName(EGridfallAbility Ability)
{
	switch (Ability)
	{
	case EGridfallAbility::FragGrenade:   return TEXT("Frag Grenade");
	case EGridfallAbility::Charge:        return TEXT("Charge");
	case EGridfallAbility::DiveBomb:      return TEXT("Dive Bomb");
	case EGridfallAbility::PiercingShot:  return TEXT("Piercing Shot");
	case EGridfallAbility::ShieldPulse:   return TEXT("Shield Pulse");
	case EGridfallAbility::Mark:          return TEXT("Mark");
	case EGridfallAbility::CloakedStrike: return TEXT("Cloaked Strike");
	case EGridfallAbility::Summon:        return TEXT("Summon");
	case EGridfallAbility::ArmCannon:     return TEXT("Arm Cannon");
	case EGridfallAbility::Flare:         return TEXT("Flare");
	case EGridfallAbility::LayMines:      return TEXT("Mines");
	case EGridfallAbility::Burst:         return TEXT("Burst");
	case EGridfallAbility::DomeShield:    return TEXT("Dome Shield");
	case EGridfallAbility::Deploy:        return TEXT("Deploy");
	case EGridfallAbility::Transport:     return TEXT("Transport");
	case EGridfallAbility::Barrier:       return TEXT("Barrier");
	case EGridfallAbility::Jetpack:       return TEXT("Jetpack");
	default:                              return TEXT("None");
	}
}

TArray<int32> GridfallContent::GetUpgradeChoices(int32 UnitType, int32 UnitLevel, const TArray<int32>& OwnedUpgrades)
{
	TArray<int32> Choices;
	const TArray<FGridfallUnitUpgradeSpec>& Upgrades = GetUnitUpgradeSpecs();
	for (int32 Index = 0; Index < Upgrades.Num(); ++Index)
	{
		if (Upgrades[Index].UnitType == UnitType && Upgrades[Index].Level <= UnitLevel && !OwnedUpgrades.Contains(Index))
		{
			Choices.Add(Index);
		}
	}
	return Choices;
}

void GridfallContent::ApplyStatChange(FGridfallUnitSpec& Spec, const FGridfallStatChange& Change)
{
	float* Stat = nullptr;
	if (Change.Stat == TEXT("Health"))               Stat = &Spec.MaxHealth;
	else if (Change.Stat == TEXT("Armor"))           Stat = &Spec.MaxArmor;
	else if (Change.Stat == TEXT("Shield"))          Stat = &Spec.MaxShield;
	else if (Change.Stat == TEXT("Damage"))          Stat = &Spec.Damage;
	else if (Change.Stat == TEXT("AttackInterval"))  Stat = &Spec.AttackInterval;
	else if (Change.Stat == TEXT("Range"))           Stat = &Spec.Range;
	else if (Change.Stat == TEXT("AggroRange"))      Stat = &Spec.AggroRange;
	else if (Change.Stat == TEXT("MoveSpeed"))       Stat = &Spec.MoveSpeed;
	else if (Change.Stat == TEXT("ProjectileSpeed")) Stat = &Spec.ProjectileSpeed;
	else if (Change.Stat == TEXT("SplashRadius"))    Stat = &Spec.SplashRadius;
	else if (Change.Stat == TEXT("Sight"))           Stat = &Spec.Sight;
	else if (Change.Stat == TEXT("Accuracy"))        Stat = &Spec.Accuracy;
	else if (Change.Stat == TEXT("Evasion"))         Stat = &Spec.Evasion;
	else if (Change.Stat == TEXT("Reload"))          Stat = &Spec.Reload;
	else if (Change.Stat == TEXT("Regen"))           Stat = &Spec.Regen;
	else if (Change.Stat == TEXT("AimTime"))         Stat = &Spec.AimTime;

	// Whole-number stats go through a float and back.
	float WholeNumber = 0.f;
	int32* WholeStat = nullptr;
	if (Change.Stat == TEXT("SquadSize"))     WholeStat = &Spec.SquadSize;
	else if (Change.Stat == TEXT("Magazine")) WholeStat = &Spec.Magazine;
	if (WholeStat)
	{
		WholeNumber = static_cast<float>(*WholeStat);
		Stat = &WholeNumber;
	}
	if (!Stat)
	{
		return;
	}

	switch (Change.Operation)
	{
	case TEXT('+'): *Stat += Change.Value; break;
	case TEXT('-'): *Stat -= Change.Value; break;
	case TEXT('*'): *Stat *= Change.Value; break;
	case TEXT('='): *Stat = Change.Value; break;
	default: break;
	}
	if (WholeStat)
	{
		*WholeStat = FMath::Max(0, FMath::RoundToInt(WholeNumber));
	}

	// Keep things sane.
	Spec.MaxHealth = FMath::Max(1.f, Spec.MaxHealth);
	Spec.MaxArmor = FMath::Max(0.f, Spec.MaxArmor);
	Spec.MaxShield = FMath::Max(0.f, Spec.MaxShield);
	Spec.AttackInterval = FMath::Max(0.05f, Spec.AttackInterval);
	Spec.ProjectileSpeed = FMath::Max(0.f, Spec.ProjectileSpeed);
	Spec.SplashRadius = FMath::Max(0.f, Spec.SplashRadius);
	Spec.SquadSize = FMath::Max(1, Spec.SquadSize);
	Spec.Accuracy = FMath::Clamp(Spec.Accuracy, 0.f, 100.f);
	Spec.Evasion = FMath::Clamp(Spec.Evasion, 0.f, 95.f);
	Spec.Reload = FMath::Max(0.f, Spec.Reload);
	Spec.Regen = FMath::Max(0.f, Spec.Regen);
	Spec.AimTime = FMath::Max(0.f, Spec.AimTime);
}

void GridfallContent::SetAbility(FGridfallUnitSpec& Spec, EGridfallAbility Ability, const TMap<FString, FString>& Settings)
{
	Spec.Ability = Ability;
	Spec.AbilitySettings = Settings;
	Spec.AbilityCooldown = FMath::Max(0.f, SettingNumber(Settings, TEXT("Cooldown"), 0.f));
	Spec.AbilityDamage = SettingNumber(Settings, TEXT("Damage"), SettingNumber(Settings, TEXT("Restore"), 0.f));
	Spec.AbilityRadius = SettingNumber(Settings, TEXT("Radius"), SettingNumber(Settings, TEXT("Width"), 0.f));
	Spec.AbilityRange = SettingNumber(Settings, TEXT("Range"), 0.f);
}

float GridfallContent::GetAbilitySetting(const FGridfallUnitSpec& Spec, const TCHAR* Key, float Default)
{
	return SettingNumber(Spec.AbilitySettings, Key, Default);
}

float GridfallContent::GetSetting(const TMap<FString, FString>& Settings, const TCHAR* Key, float Default)
{
	return SettingNumber(Settings, Key, Default);
}

FString GridfallContent::GetSettingText(const TMap<FString, FString>& Settings, const TCHAR* Key)
{
	const FString* Text = Settings.Find(FString(Key).ToLower());
	return Text ? *Text : FString();
}

FString GridfallContent::GetAbilityText(const FGridfallUnitSpec& Spec, const TCHAR* Key)
{
	const FString* Text = Spec.AbilitySettings.Find(FString(Key).ToLower());
	return Text ? *Text : FString();
}

// ---------------------------------------------------------------------------
// Sandbox stat tuning

namespace
{
	struct FTunableStat
	{
		const TCHAR* Name;     // shown in the sandbox
		const TCHAR* Column;   // Units.csv column, or the AbilitySettings key for ability stats
		bool bAbility;         // lives in AbilitySettings
		float Step;            // one click
		bool bPercent;         // Step is a fraction of the current value (at least 1)
		float Min;
		float Max;
	};

	const FTunableStat TunableStats[] =
	{
		{ TEXT("Health"),          TEXT("Health"),         false, 0.1f,  true,  1.f,   100000.f },
		{ TEXT("Armor"),           TEXT("Armor"),          false, 1.f,   false, 0.f,   500.f },
		{ TEXT("Shield"),          TEXT("Shield"),         false, 10.f,  false, 0.f,   100000.f },
		{ TEXT("Damage"),          TEXT("Damage"),         false, 0.1f,  true,  0.f,   100000.f },
		{ TEXT("Attack Interval"), TEXT("AttackInterval"), false, 0.05f, false, 0.05f, 60.f },
		{ TEXT("Range"),           TEXT("Range"),          false, 50.f,  false, 30.f,  10000.f },
		{ TEXT("Aggro Range"),     TEXT("AggroRange"),     false, 100.f, false, 100.f, 10000.f },
		{ TEXT("Move Speed"),      TEXT("MoveSpeed"),      false, 20.f,  false, 0.f,   3000.f },
		{ TEXT("Accuracy %"),      TEXT("Accuracy"),       false, 5.f,   false, 0.f,   100.f },
		{ TEXT("Splash Radius"),   TEXT("SplashRadius"),   false, 20.f,  false, 0.f,   3000.f },
		{ TEXT("Evasion %"),       TEXT("Evasion"),        false, 5.f,   false, 0.f,   95.f },
		{ TEXT("Sight"),           TEXT("Sight"),          false, 100.f, false, 100.f, 10000.f },
		{ TEXT("Stop Range"),      TEXT("HoldRange"),      false, 25.f,  false, 0.f,   10000.f },
		{ TEXT("Squad Spacing"),   TEXT("SquadSpacing"),   false, 10.f,  false, 0.f,   2000.f },
		{ TEXT("Aim Time"),        TEXT("AimTime"),        false, 0.1f,  false, 0.f,   10.f },
		{ TEXT("Magazine"),        TEXT("Magazine"),       false, 1.f,   false, 0.f,   200.f },
		{ TEXT("Reload"),          TEXT("Reload"),         false, 0.25f, false, 0.f,   60.f },
		{ TEXT("Regen %/s"),       TEXT("Regen"),          false, 0.5f,  false, 0.f,   50.f },
		{ TEXT("Card Cost"),       TEXT("CardCost"),       false, 5.f,   false, 0.f,   5000.f },  // the building card that spawns it (Cards.csv)
	};
	constexpr int32 CoreStatCount = UE_ARRAY_COUNT(TunableStats);
	constexpr int32 CardCostStat = 18;

	/** The building card whose building spawns this unit, or null (summoned-only units). */
	FGridfallCardSpec* FindSpawningCard(const FGridfallUnitSpec& Spec)
	{
		GridfallContent::GetUnitSpecs(); // makes sure the Data folder is loaded
		FContentStore& Content = Store();
		const int32 UnitIndex = FindByName(Content.Units, Spec.Name);
		if (UnitIndex == INDEX_NONE)
		{
			return nullptr;
		}
		for (FGridfallCardSpec& Card : Content.Cards)
		{
			if (Card.Type == EGridfallCardType::Building && Content.Buildings.IsValidIndex(Card.BuildingType)
				&& Content.Buildings[Card.BuildingType].UnitType == UnitIndex)
			{
				return &Card;
			}
		}
		return nullptr;
	}

	// Defaults the game code uses when a setting is missing, so the sandbox shows the real number.
	constexpr float DefaultUnitAccuracy = -1.f;   // the unit's Accuracy
	constexpr float DefaultUnitRange = -2.f;      // the unit's Range
	constexpr float DefaultUnitRangePlus = -3.f;  // the unit's Range + 300

	struct FAbilityKeyDefault
	{
		const TCHAR* Key;
		float Default;
	};

	TArray<FAbilityKeyDefault> GetAbilityKeyDefaults(EGridfallAbility Ability)
	{
		switch (Ability)
		{
		case EGridfallAbility::ArmCannon:
			return { { TEXT("Cooldown"), 0.f }, { TEXT("Damage"), 0.f }, { TEXT("Radius"), 0.f }, { TEXT("Accuracy"), DefaultUnitAccuracy },
				{ TEXT("ProjectileSpeed"), 3000.f }, { TEXT("Knockback"), 0.f }, { TEXT("Shots"), 1.f }, { TEXT("ShotDelay"), 0.15f } };
		case EGridfallAbility::FragGrenade:
			return { { TEXT("Cooldown"), 0.f }, { TEXT("Damage"), 0.f }, { TEXT("Radius"), 0.f }, { TEXT("Range"), 0.f }, { TEXT("Accuracy"), DefaultUnitAccuracy } };
		case EGridfallAbility::Deploy:
			return { { TEXT("SetupTime"), 60.f }, { TEXT("DeployRange"), DefaultUnitRangePlus }, { TEXT("Barrels"), 1.f },
				{ TEXT("GrenadeCooldown"), 6.f }, { TEXT("GrenadeDamage"), 60.f }, { TEXT("GrenadeRadius"), 180.f },
				{ TEXT("GrenadeRange"), DefaultUnitRange }, { TEXT("GrenadeAccuracy"), DefaultUnitAccuracy } };
		case EGridfallAbility::Burst:
			return { { TEXT("Shots"), 4.f }, { TEXT("ShotDelay"), 0.3f }, { TEXT("Reload"), 10.f } };
		case EGridfallAbility::DomeShield:
			return { { TEXT("Radius"), 650.f }, { TEXT("Capacity"), 600.f }, { TEXT("Recharge"), 15.f } };
		case EGridfallAbility::Transport:
			return { { TEXT("Squads"), 2.f }, { TEXT("UnloadRange"), 1400.f }, { TEXT("ShellRadius"), 600.f }, { TEXT("ShellReduction"), 30.f } };
		case EGridfallAbility::DiveBomb:
			return { { TEXT("Damage"), 0.f }, { TEXT("Radius"), 0.f }, { TEXT("Range"), 0.f } };
		case EGridfallAbility::Mark:
			return { { TEXT("Cooldown"), 0.f }, { TEXT("Duration"), 8.f }, { TEXT("ArmorLoss"), 5.f }, { TEXT("PerBlocked"), 20.f } };
		case EGridfallAbility::CloakedStrike:
			return { { TEXT("CritMultiplier"), 2.f } };
		case EGridfallAbility::ShieldPulse:
			return { { TEXT("Cooldown"), 0.f }, { TEXT("Restore"), 0.f }, { TEXT("Radius"), 0.f } };
		case EGridfallAbility::Summon:
			return { { TEXT("Cooldown"), 0.f }, { TEXT("Count"), 0.f }, { TEXT("Uses"), 0.f } };
		case EGridfallAbility::Flare:
			return { { TEXT("Cooldown"), 0.f }, { TEXT("Range"), 1600.f }, { TEXT("Radius"), 900.f }, { TEXT("Duration"), 0.f }, { TEXT("AccuracyBonus"), 25.f } };
		case EGridfallAbility::LayMines:
			return { { TEXT("Cooldown"), 0.f }, { TEXT("Damage"), 0.f }, { TEXT("Radius"), 250.f }, { TEXT("Trigger"), 120.f }, { TEXT("Uses"), 0.f }, { TEXT("Lifetime"), 0.f } };
		case EGridfallAbility::Charge:
			return { { TEXT("Cooldown"), 0.f }, { TEXT("Damage"), 0.f } };
		case EGridfallAbility::Barrier:
			return { { TEXT("Cooldown"), 12.f }, { TEXT("Armor"), 10.f }, { TEXT("Duration"), 5.f } };
		case EGridfallAbility::Jetpack:
			return { { TEXT("Cooldown"), 20.f }, { TEXT("Duration"), 6.f }, { TEXT("FireRate"), 75.f } };
		default:
			return {};
		}
	}

	bool IsNumberText(const FString& Text)
	{
		float Unused = 0.f;
		return !Text.IsEmpty() && LexTryParseString(Unused, *Text);
	}

	/** An ability number the sandbox can tune: the unit's own ability (UpgradeId INDEX_NONE) or one of its upgrades'. */
	struct FTunableKey
	{
		int32 UpgradeId = INDEX_NONE;
		FString Key;
	};

	/** An ability's known keys, then any other numbers in its settings. */
	TArray<FString> GetSettingKeys(EGridfallAbility Ability, const TMap<FString, FString>& Settings)
	{
		TArray<FString> Keys;
		for (const FAbilityKeyDefault& Entry : GetAbilityKeyDefaults(Ability))
		{
			Keys.Add(Entry.Key);
		}
		TArray<FString> Extra;
		for (const TPair<FString, FString>& Setting : Settings)
		{
			if (!IsNumberText(Setting.Value))
			{
				continue; // e.g. Unit=Cyber Hound
			}
			const bool bKnown = Keys.ContainsByPredicate([&Setting](const FString& Key) { return Key.Equals(Setting.Key, ESearchCase::IgnoreCase); });
			if (!bKnown)
			{
				Extra.Add(Setting.Key);
			}
		}
		Extra.Sort();
		Keys.Append(Extra);
		return Keys;
	}

	/** Every ability number the sandbox shows for a unit: its own ability's, then each upgrade ability's. */
	TArray<FTunableKey> GetAbilityTunableKeys(const FGridfallUnitSpec& Spec)
	{
		TArray<FTunableKey> Keys;
		if (Spec.Ability != EGridfallAbility::None)
		{
			for (const FString& Key : GetSettingKeys(Spec.Ability, Spec.AbilitySettings))
			{
				Keys.Add(FTunableKey{ INDEX_NONE, Key });
			}
		}
		FContentStore& Content = Store();
		const int32 UnitIndex = FindByName(Content.Units, Spec.Name);
		for (int32 UpgradeId = 0; UpgradeId < Content.Upgrades.Num(); ++UpgradeId)
		{
			const FGridfallUnitUpgradeSpec& Upgrade = Content.Upgrades[UpgradeId];
			if (Upgrade.UnitType == UnitIndex && UnitIndex != INDEX_NONE && Upgrade.Ability != EGridfallAbility::None)
			{
				for (const FString& Key : GetSettingKeys(Upgrade.Ability, Upgrade.AbilitySettings))
				{
					Keys.Add(FTunableKey{ UpgradeId, Key });
				}
			}
		}
		return Keys;
	}

	float GetAbilityKeyDefault(const FGridfallUnitSpec& Spec, EGridfallAbility Ability, const FString& Key)
	{
		for (const FAbilityKeyDefault& Entry : GetAbilityKeyDefaults(Ability))
		{
			if (Key.Equals(Entry.Key, ESearchCase::IgnoreCase))
			{
				if (Entry.Default == DefaultUnitAccuracy)  return Spec.Accuracy;
				if (Entry.Default == DefaultUnitRange)     return Spec.Range;
				if (Entry.Default == DefaultUnitRangePlus) return Spec.Range + 300.f;
				return Entry.Default;
			}
		}
		return 0.f;
	}

	/** The settings a tunable key lives in (the unit's own, or its upgrade's in the live store). */
	TMap<FString, FString>* FindKeySettings(FGridfallUnitSpec& Spec, const FTunableKey& Key)
	{
		if (Key.UpgradeId == INDEX_NONE)
		{
			return &Spec.AbilitySettings;
		}
		FContentStore& Content = Store();
		return Content.Upgrades.IsValidIndex(Key.UpgradeId) ? &Content.Upgrades[Key.UpgradeId].AbilitySettings : nullptr;
	}

	EGridfallAbility KeyAbility(const FGridfallUnitSpec& Spec, const FTunableKey& Key)
	{
		if (Key.UpgradeId == INDEX_NONE)
		{
			return Spec.Ability;
		}
		const FContentStore& Content = Store();
		return Content.Upgrades.IsValidIndex(Key.UpgradeId) ? Content.Upgrades[Key.UpgradeId].Ability : EGridfallAbility::None;
	}

	/** "GrenadeRadius" -> "Grenade Radius". */
	FString PrettyKey(const FString& Key)
	{
		FString Out;
		for (int32 Index = 0; Index < Key.Len(); ++Index)
		{
			const TCHAR Char = Key[Index];
			if (Index == 0)
			{
				Out.AppendChar(FChar::ToUpper(Char));
				continue;
			}
			if (FChar::IsUpper(Char) && !FChar::IsUpper(Key[Index - 1]))
			{
				Out.AppendChar(TEXT(' '));
			}
			Out.AppendChar(Char);
		}
		if (Key.EndsWith(TEXT("Accuracy"), ESearchCase::IgnoreCase) || Key.EndsWith(TEXT("Reduction"), ESearchCase::IgnoreCase)
			|| Key.EndsWith(TEXT("Bonus"), ESearchCase::IgnoreCase) || Key.EndsWith(TEXT("FireRate"), ESearchCase::IgnoreCase))
		{
			Out += TEXT(" %");
		}
		return Out;
	}

	/** How much one click changes an ability number, and its limits. */
	void GetAbilityKeyStep(const FString& Key, float& OutStep, bool& bOutPercent, float& OutMin, float& OutMax)
	{
		auto Has = [&Key](const TCHAR* Part) { return Key.Contains(Part, ESearchCase::IgnoreCase); };
		bOutPercent = false;
		OutMin = 0.f;
		OutMax = 100000.f;
		if (Has(TEXT("Accuracy")) || Has(TEXT("Reduction")) || Has(TEXT("Bonus")) || Has(TEXT("FireRate")))
		{
			OutStep = 5.f;
			OutMax = Has(TEXT("FireRate")) ? 500.f : 100.f;
		}
		else if (Has(TEXT("Delay")) || Has(TEXT("Multiplier")))
		{
			OutStep = 0.05f;
		}
		else if (Has(TEXT("Cooldown")) || Has(TEXT("Duration")) || Has(TEXT("Reload")) || Has(TEXT("Time")) || Has(TEXT("Recharge")) || Has(TEXT("Lifetime")))
		{
			OutStep = 0.5f;
		}
		else if (Has(TEXT("Shots")) || Has(TEXT("Barrels")) || Has(TEXT("Squads")) || Has(TEXT("Count")) || Has(TEXT("Uses")) || Has(TEXT("ArmorLoss")) || Key.Equals(TEXT("Armor"), ESearchCase::IgnoreCase))
		{
			OutStep = 1.f;
		}
		else if (Has(TEXT("Radius")) || Has(TEXT("Trigger")) || Has(TEXT("Width")) || Has(TEXT("PerBlocked")))
		{
			OutStep = 25.f;
		}
		else if (Has(TEXT("Range")) || Has(TEXT("Speed")) || Has(TEXT("Knockback")))
		{
			OutStep = 100.f;
		}
		else
		{
			OutStep = 0.1f; // Damage, Capacity, Restore...: 10% of the current value
			bOutPercent = true;
		}
	}

	FString FormatStatNumber(float Value)
	{
		if (FMath::IsNearlyEqual(Value, FMath::RoundToFloat(Value), 0.001f))
		{
			return FString::FromInt(FMath::RoundToInt(Value));
		}
		FString Text = FString::Printf(TEXT("%.3f"), Value);
		while (Text.EndsWith(TEXT("0")))
		{
			Text.LeftChopInline(1);
		}
		if (Text.EndsWith(TEXT(".")))
		{
			Text.LeftChopInline(1);
		}
		return Text;
	}

	FString CsvEscape(const FString& Cell)
	{
		int32 Unused = 0;
		if (Cell.FindChar(TEXT(','), Unused) || Cell.FindChar(TEXT('"'), Unused) || Cell.FindChar(TEXT('\n'), Unused) || Cell.FindChar(TEXT(';'), Unused))
		{
			return TEXT("\"") + Cell.Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"");
		}
		return Cell;
	}

	/** Sets Key=Value inside an AbilitySettings cell, keeping the other pieces as written. */
	FString SetSettingInCell(const FString& Cell, const FString& Key, const FString& Value)
	{
		TArray<FString> Pieces;
		Cell.ParseIntoArray(Pieces, TEXT(","), true);
		bool bFound = false;
		for (FString& Piece : Pieces)
		{
			FString Left;
			FString Right;
			if (Piece.Split(TEXT("="), &Left, &Right) && Left.TrimStartAndEnd().Equals(Key, ESearchCase::IgnoreCase))
			{
				Piece = Left.TrimStartAndEnd() + TEXT("=") + Value;
				bFound = true;
			}
			else
			{
				Piece = Piece.TrimStartAndEnd();
			}
		}
		if (!bFound)
		{
			Pieces.Add(Key + TEXT("=") + Value);
		}
		return FString::Join(Pieces, TEXT(", "));
	}
}

int32 GridfallContent::GetTunableStatCount(const FGridfallUnitSpec& Spec)
{
	return CoreStatCount + GetAbilityTunableKeys(Spec).Num();
}

FString GridfallContent::GetTunableStatName(const FGridfallUnitSpec& Spec, int32 Stat)
{
	if (Stat >= 0 && Stat < CoreStatCount)
	{
		return TunableStats[Stat].Name;
	}
	const TArray<FTunableKey> Keys = GetAbilityTunableKeys(Spec);
	const int32 KeyIndex = Stat - CoreStatCount;
	if (!Keys.IsValidIndex(KeyIndex))
	{
		return FString();
	}
	const FTunableKey& Key = Keys[KeyIndex];
	if (Key.UpgradeId != INDEX_NONE && Store().Upgrades.IsValidIndex(Key.UpgradeId))
	{
		return TEXT("  ") + Store().Upgrades[Key.UpgradeId].Name + TEXT(": ") + PrettyKey(Key.Key);
	}
	return TEXT("  ") + PrettyKey(Key.Key);
}

float GridfallContent::GetTunableStat(const FGridfallUnitSpec& Spec, int32 Stat)
{
	switch (Stat)
	{
	case 0:  return Spec.MaxHealth;
	case 1:  return Spec.MaxArmor;
	case 2:  return Spec.MaxShield;
	case 3:  return Spec.Damage;
	case 4:  return Spec.AttackInterval;
	case 5:  return Spec.Range;
	case 6:  return Spec.AggroRange;
	case 7:  return Spec.MoveSpeed;
	case 8:  return Spec.Accuracy;
	case 9:  return Spec.SplashRadius;
	case 10: return Spec.Evasion;
	case 11: return Spec.Sight;
	case 12: return Spec.HoldRange;
	case 13: return Spec.SquadSpacing;
	case 14: return Spec.AimTime;
	case 15: return static_cast<float>(Spec.Magazine);
	case 16: return Spec.Reload;
	case 17: return Spec.Regen;
	case 18: { const FGridfallCardSpec* Card = FindSpawningCard(Spec); return Card ? static_cast<float>(Card->Cost) : 0.f; }
	default: break;
	}
	const TArray<FTunableKey> Keys = GetAbilityTunableKeys(Spec);
	const int32 KeyIndex = Stat - CoreStatCount;
	if (!Keys.IsValidIndex(KeyIndex))
	{
		return 0.f;
	}
	const FTunableKey& Key = Keys[KeyIndex];
	const float Default = GetAbilityKeyDefault(Spec, KeyAbility(Spec, Key), Key.Key);
	if (Key.UpgradeId == INDEX_NONE)
	{
		return SettingNumber(Spec.AbilitySettings, *Key.Key, Default);
	}
	const FContentStore& Content = Store();
	return Content.Upgrades.IsValidIndex(Key.UpgradeId) ? SettingNumber(Content.Upgrades[Key.UpgradeId].AbilitySettings, *Key.Key, Default) : 0.f;
}

void GridfallContent::SetTunableStat(FGridfallUnitSpec& Spec, int32 Stat, float Value)
{
	if (Stat >= 0 && Stat < CoreStatCount)
	{
		const FTunableStat& Info = TunableStats[Stat];
		Value = FMath::Clamp(Value, Info.Min, Info.Max);
		switch (Stat)
		{
		case 0:  Spec.MaxHealth = Value; break;
		case 1:  Spec.MaxArmor = Value; break;
		case 2:  Spec.MaxShield = Value; break;
		case 3:  Spec.Damage = Value; break;
		case 4:  Spec.AttackInterval = Value; break;
		case 5:  Spec.Range = Value; break;
		case 6:  Spec.AggroRange = Value; break;
		case 7:  Spec.MoveSpeed = Value; break;
		case 8:  Spec.Accuracy = Value; break;
		case 9:  Spec.SplashRadius = Value; break;
		case 10: Spec.Evasion = Value; break;
		case 11: Spec.Sight = Value; break;
		case 12: Spec.HoldRange = Value; break;
		case 13: Spec.SquadSpacing = Value; break;
		case 14: Spec.AimTime = Value; break;
		case 15: Spec.Magazine = FMath::RoundToInt(Value); break;
		case 16: Spec.Reload = Value; break;
		case 17: Spec.Regen = Value; break;
		case 18: if (FGridfallCardSpec* Card = FindSpawningCard(Spec)) { Card->Cost = FMath::RoundToInt(Value); } break;
		default: break;
		}
		return;
	}

	const TArray<FTunableKey> Keys = GetAbilityTunableKeys(Spec);
	const int32 KeyIndex = Stat - CoreStatCount;
	if (!Keys.IsValidIndex(KeyIndex))
	{
		return;
	}
	const FTunableKey& Key = Keys[KeyIndex];
	float StepSize = 0.f;
	bool bPercent = false;
	float MinValue = 0.f;
	float MaxValue = 0.f;
	GetAbilityKeyStep(Key.Key, StepSize, bPercent, MinValue, MaxValue);
	Value = FMath::Clamp(Value, MinValue, MaxValue);

	if (Key.UpgradeId == INDEX_NONE)
	{
		// Write it into the settings, then re-read the common numbers (Cooldown, Damage, Radius, Range).
		TMap<FString, FString> Settings = Spec.AbilitySettings;
		Settings.Add(Key.Key.ToLower(), FormatStatNumber(Value));
		SetAbility(Spec, Spec.Ability, Settings);
	}
	else if (TMap<FString, FString>* UpgradeSettings = FindKeySettings(Spec, Key))
	{
		// An upgrade's ability: change the upgrade itself; units pick it up when they're refreshed.
		UpgradeSettings->Add(Key.Key.ToLower(), FormatStatNumber(Value));
	}
}

float GridfallContent::StepTunableStat(FGridfallUnitSpec& Spec, int32 Stat, int32 Direction)
{
	if (Stat < 0 || Stat >= GetTunableStatCount(Spec))
	{
		return 0.f;
	}
	float StepSize = 0.f;
	bool bPercent = false;
	if (Stat < CoreStatCount)
	{
		StepSize = TunableStats[Stat].Step;
		bPercent = TunableStats[Stat].bPercent;
	}
	else
	{
		float MinValue = 0.f;
		float MaxValue = 0.f;
		GetAbilityKeyStep(GetAbilityTunableKeys(Spec)[Stat - CoreStatCount].Key, StepSize, bPercent, MinValue, MaxValue);
	}
	const float Current = GetTunableStat(Spec, Stat);
	if (bPercent)
	{
		StepSize = FMath::Max(1.f, FMath::RoundToFloat(FMath::Abs(Current) * StepSize));
	}
	SetTunableStat(Spec, Stat, Current + StepSize * static_cast<float>(FMath::Sign(Direction)));
	return GetTunableStat(Spec, Stat);
}

void GridfallContent::CopyTunableStats(const FGridfallUnitSpec& From, FGridfallUnitSpec& To)
{
	for (int32 Stat = 0; Stat < CoreStatCount; ++Stat)
	{
		if (Stat != CardCostStat) // the card cost isn't per unit
		{
			SetTunableStat(To, Stat, GetTunableStat(From, Stat));
		}
	}
	if (From.Ability == To.Ability)
	{
		SetAbility(To, From.Ability, From.AbilitySettings);
	}
}

FGridfallUnitSpec* GridfallContent::FindUnitMutable(int32 UnitType)
{
	GetUnitSpecs(); // makes sure the Data folder is loaded
	TArray<FGridfallUnitSpec>& Specs = Store().Units;
	return Specs.IsValidIndex(UnitType) ? &Specs[UnitType] : nullptr;
}

bool GridfallContent::SaveUnitStats(const FGridfallUnitSpec& Spec, FString& OutMessage)
{
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"), TEXT("Units.csv"));
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutMessage = TEXT("Couldn't open Data/Units.csv.");
		return false;
	}
	TArray<TArray<FString>> Rows = ParseCsv(Text);
	if (Rows.Num() == 0)
	{
		OutMessage = TEXT("Data/Units.csv is empty.");
		return false;
	}

	// Columns by name (adds any that are missing, e.g. Evasion in an older file).
	TArray<FString>& Header = Rows[0];
	auto ColumnIndex = [&Header](const FString& Name)
	{
		for (int32 Index = 0; Index < Header.Num(); ++Index)
		{
			if (Header[Index].Equals(Name, ESearchCase::IgnoreCase))
			{
				return Index;
			}
		}
		return Header.Add(Name);
	};
	const int32 NameColumn = ColumnIndex(TEXT("Name"));
	int32 RowIndex = INDEX_NONE;
	for (int32 Index = 1; Index < Rows.Num(); ++Index)
	{
		if (Rows[Index].IsValidIndex(NameColumn) && Rows[Index][NameColumn].Equals(Spec.Name, ESearchCase::IgnoreCase))
		{
			RowIndex = Index;
			break;
		}
	}
	if (RowIndex == INDEX_NONE)
	{
		OutMessage = FString::Printf(TEXT("%s isn't in Data/Units.csv."), *Spec.Name);
		return false;
	}

	TArray<FString>& UnitRow = Rows[RowIndex];
	auto CellAt = [&UnitRow](int32 Column) -> FString&
	{
		while (UnitRow.Num() <= Column)
		{
			UnitRow.Add(FString());
		}
		return UnitRow[Column];
	};
	for (int32 Stat = 0; Stat < CoreStatCount; ++Stat)
	{
		if (Stat == CardCostStat)
		{
			continue; // saved to Cards.csv below
		}
		const int32 Column = ColumnIndex(TunableStats[Stat].Column);
		CellAt(Column) = FormatStatNumber(GetTunableStat(Spec, Stat));
	}
	// Ability numbers: only the ones the unit's settings actually have (so defaults stay defaults).
	const int32 SettingsColumn = ColumnIndex(TEXT("AbilitySettings"));
	bool bUpgradesChanged = false;
	for (const FTunableKey& Key : GetAbilityTunableKeys(Spec))
	{
		if (Key.UpgradeId != INDEX_NONE)
		{
			bUpgradesChanged = true; // saved to UnitUpgrades.csv below
			continue;
		}
		const FString* Value = Spec.AbilitySettings.Find(Key.Key.ToLower());
		if (Value && IsNumberText(*Value))
		{
			CellAt(SettingsColumn) = SetSettingInCell(CellAt(SettingsColumn), Key.Key, *Value);
		}
	}

	FString Out;
	for (const TArray<FString>& Row : Rows)
	{
		TArray<FString> Cells;
		for (const FString& Cell : Row)
		{
			Cells.Add(CsvEscape(Cell));
		}
		Out += FString::Join(Cells, TEXT(",")) + TEXT("\r\n");
	}
	if (!FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutMessage = TEXT("Couldn't write Data/Units.csv. Close it in Excel and try again.");
		return false;
	}
	OutMessage = FString::Printf(TEXT("Saved %s's stats to Data/Units.csv."), *Spec.Name);

	// The building card's cost lives in Cards.csv.
	if (const FGridfallCardSpec* Card = FindSpawningCard(Spec))
	{
		const FString CardsPath = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"), TEXT("Cards.csv"));
		FString CardsText;
		bool bSaved = false;
		if (FFileHelper::LoadFileToString(CardsText, *CardsPath))
		{
			TArray<TArray<FString>> CardRows = ParseCsv(CardsText);
			if (CardRows.Num() > 0)
			{
				const int32 NameCol = CardRows[0].IndexOfByPredicate([](const FString& Cell) { return Cell.Equals(TEXT("Name"), ESearchCase::IgnoreCase); });
				const int32 CostCol = CardRows[0].IndexOfByPredicate([](const FString& Cell) { return Cell.Equals(TEXT("Cost"), ESearchCase::IgnoreCase); });
				for (int32 Index = 1; Index < CardRows.Num() && NameCol != INDEX_NONE && CostCol != INDEX_NONE; ++Index)
				{
					TArray<FString>& CardRow = CardRows[Index];
					if (CardRow.IsValidIndex(NameCol) && CardRow[NameCol].Equals(Card->Name, ESearchCase::IgnoreCase))
					{
						while (CardRow.Num() <= CostCol)
						{
							CardRow.Add(FString());
						}
						CardRow[CostCol] = FString::FromInt(Card->Cost);
						bSaved = true;
						break;
					}
				}
			}
			if (bSaved)
			{
				FString CardsOut;
				for (const TArray<FString>& CardRow : CardRows)
				{
					TArray<FString> Cells;
					for (const FString& Cell : CardRow)
					{
						Cells.Add(CsvEscape(Cell));
					}
					CardsOut += FString::Join(Cells, TEXT(",")) + TEXT("\r\n");
				}
				bSaved = FFileHelper::SaveStringToFile(CardsOut, *CardsPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			}
		}
		OutMessage += bSaved
			? FString::Printf(TEXT(" %s card cost %d saved to Cards.csv."), *Card->Name, Card->Cost)
			: FString::Printf(TEXT(" Couldn't save the %s card cost to Cards.csv (close it in Excel?)."), *Card->Name);
	}

	// Upgrade abilities' numbers live in UnitUpgrades.csv.
	if (bUpgradesChanged)
	{
		const FString UpgradesPath = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"), TEXT("UnitUpgrades.csv"));
		FString UpgradesText;
		bool bSaved = false;
		if (FFileHelper::LoadFileToString(UpgradesText, *UpgradesPath))
		{
			TArray<TArray<FString>> UpgradeRows = ParseCsv(UpgradesText);
			if (UpgradeRows.Num() > 0)
			{
				auto Find = [&UpgradeRows](const TCHAR* Name)
				{
					return UpgradeRows[0].IndexOfByPredicate([Name](const FString& Cell) { return Cell.Equals(Name, ESearchCase::IgnoreCase); });
				};
				const int32 UnitCol = Find(TEXT("Unit"));
				const int32 NameCol = Find(TEXT("Upgrade"));
				const int32 SettingsCol = Find(TEXT("AbilitySettings"));
				const FContentStore& Content = Store();
				for (int32 Index = 1; Index < UpgradeRows.Num() && UnitCol != INDEX_NONE && NameCol != INDEX_NONE && SettingsCol != INDEX_NONE; ++Index)
				{
					TArray<FString>& UpgradeRow = UpgradeRows[Index];
					if (!UpgradeRow.IsValidIndex(UnitCol) || !UpgradeRow.IsValidIndex(NameCol) || !UpgradeRow[UnitCol].Equals(Spec.Name, ESearchCase::IgnoreCase))
					{
						continue;
					}
					const FGridfallUnitUpgradeSpec* Upgrade = Content.Upgrades.FindByPredicate([&UpgradeRow, NameCol, &Spec](const FGridfallUnitUpgradeSpec& Candidate)
					{
						return Candidate.Name.Equals(UpgradeRow[NameCol], ESearchCase::IgnoreCase) && Candidate.UnitType != INDEX_NONE
							&& GridfallContent::FindUnit(Candidate.UnitType) && GridfallContent::FindUnit(Candidate.UnitType)->Name.Equals(Spec.Name, ESearchCase::IgnoreCase);
					});
					if (!Upgrade || Upgrade->Ability == EGridfallAbility::None)
					{
						continue;
					}
					while (UpgradeRow.Num() <= SettingsCol)
					{
						UpgradeRow.Add(FString());
					}
					for (const TPair<FString, FString>& Setting : Upgrade->AbilitySettings)
					{
						if (IsNumberText(Setting.Value))
						{
							// Keep the spelling already in the cell; new keys use the code's spelling.
							FString KeyName = Setting.Key;
							for (const FString& Known : GetSettingKeys(Upgrade->Ability, Upgrade->AbilitySettings))
							{
								if (Known.Equals(Setting.Key, ESearchCase::IgnoreCase))
								{
									KeyName = Known;
								}
							}
							UpgradeRow[SettingsCol] = SetSettingInCell(UpgradeRow[SettingsCol], KeyName, Setting.Value);
						}
					}
					bSaved = true;
				}
			}
			if (bSaved)
			{
				FString UpgradesOut;
				for (const TArray<FString>& UpgradeRow : UpgradeRows)
				{
					TArray<FString> Cells;
					for (const FString& Cell : UpgradeRow)
					{
						Cells.Add(CsvEscape(Cell));
					}
					UpgradesOut += FString::Join(Cells, TEXT(",")) + TEXT("\r\n");
				}
				bSaved = FFileHelper::SaveStringToFile(UpgradesOut, *UpgradesPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			}
		}
		OutMessage += bSaved ? TEXT(" Upgrade abilities saved to UnitUpgrades.csv.") : TEXT(" Couldn't save UnitUpgrades.csv (close it in Excel?).");
	}
	return true;
}

// ---------------------------------------------------------------------------
// Sandbox idea list (Data/Ideas.csv)

namespace
{
	FString IdeasPath()
	{
		return FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"), TEXT("Ideas.csv"));
	}
}

bool GridfallContent::SaveIdea(const FString& UnitName, const FString& Idea, FString& OutMessage)
{
	// One line per idea so it reads well in Excel.
	FString Clean = Idea.Replace(TEXT("\r\n"), TEXT(" / ")).Replace(TEXT("\n"), TEXT(" / ")).Replace(TEXT("\r"), TEXT(" / ")).TrimStartAndEnd();
	if (Clean.IsEmpty())
	{
		OutMessage = TEXT("Type an idea first.");
		return false;
	}

	const FString Path = IdeasPath();
	FString Existing;
	const bool bHadFile = FFileHelper::LoadFileToString(Existing, *Path) && !Existing.TrimStartAndEnd().IsEmpty();
	FString Out;
	if (!bHadFile)
	{
		Out = TEXT("Date,Unit,Idea,Status\r\n");
	}
	else if (!Existing.EndsWith(TEXT("\n")))
	{
		Out = TEXT("\r\n");
	}
	const FString Date = FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M"));
	Out += FString::Join(TArray<FString>{ CsvEscape(Date), CsvEscape(UnitName), CsvEscape(Clean), TEXT("New") }, TEXT(",")) + TEXT("\r\n");

	const uint32 WriteFlags = bHadFile ? static_cast<uint32>(FILEWRITE_Append) : 0u;
	if (!FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), WriteFlags))
	{
		OutMessage = TEXT("Couldn't write Data/Ideas.csv. Close it in Excel and try again.");
		return false;
	}
	OutMessage = FString::Printf(TEXT("Saved. %d ideas waiting in Data/Ideas.csv."), CountOpenIdeas());
	return true;
}

int32 GridfallContent::CountOpenIdeas()
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *IdeasPath()))
	{
		return 0;
	}
	const TArray<TArray<FString>> Rows = ParseCsv(Text);
	if (Rows.Num() == 0)
	{
		return 0;
	}
	const int32 StatusColumn = Rows[0].IndexOfByPredicate([](const FString& Cell) { return Cell.Equals(TEXT("Status"), ESearchCase::IgnoreCase); });
	int32 Count = 0;
	for (int32 Index = 1; Index < Rows.Num(); ++Index)
	{
		const TArray<FString>& Row = Rows[Index];
		if (Row.Num() == 0 || (Row.Num() == 1 && Row[0].TrimStartAndEnd().IsEmpty()))
		{
			continue;
		}
		const bool bDone = Row.IsValidIndex(StatusColumn) && Row[StatusColumn].TrimStartAndEnd().StartsWith(TEXT("Done"), ESearchCase::IgnoreCase);
		if (!bDone)
		{
			++Count;
		}
	}
	return Count;
}

// ----------------------------------------------------------------------
// Pregame deck builder
// ----------------------------------------------------------------------

namespace
{
	FString SavedDeckPath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Gridfall"), TEXT("Deck.csv"));
	}
}

int32 GridfallContent::GetDeckSize()
{
	return FMath::Clamp(FMath::RoundToInt(GetRule(TEXT("DeckSize"), 20.f)), 5, 60);
}

int32 GridfallContent::GetSupportDeckSize()
{
	return FMath::Clamp(FMath::RoundToInt(GetRule(TEXT("SupportDeckSize"), 12.f)), 0, 60);
}

int32 GridfallContent::GetMaxCopies()
{
	return FMath::Clamp(FMath::RoundToInt(GetRule(TEXT("MaxCopies"), 3.f)), 1, 60);
}

bool GridfallContent::IsUnitDeckCard(int32 CardId)
{
	const FGridfallCardSpec* Card = FindCard(CardId);
	return Card && GetCardCategory(*Card) == EGridfallCardCategory::Unit;
}

TArray<int32> GridfallContent::GetCollectibleCards()
{
	TSet<int32> Rewards;
	for (const FGridfallNeutralSpec& Camp : GetNeutralSpecs())
	{
		if (Camp.RewardCardId != INDEX_NONE)
		{
			Rewards.Add(Camp.RewardCardId);
		}
	}

	TArray<int32> Result;
	const TArray<FGridfallCardSpec>& Cards = GetCardSpecs();
	for (int32 CardId = 0; CardId < Cards.Num(); ++CardId)
	{
		if (Cards[CardId].Type != EGridfallCardType::LevelUp && !Rewards.Contains(CardId))
		{
			Result.Add(CardId);
		}
	}

	// Cheapest tier first, then by cost, then by name: the order the builder shows them in.
	Result.Sort([&Cards](int32 Left, int32 Right)
	{
		const FGridfallCardSpec& A = Cards[Left];
		const FGridfallCardSpec& B = Cards[Right];
		if (A.Tier != B.Tier)
		{
			return A.Tier < B.Tier;
		}
		if (A.Cost != B.Cost)
		{
			return A.Cost < B.Cost;
		}
		return A.Name < B.Name;
	});
	return Result;
}

namespace
{
	/** One deck's rules: exact size, only cards of its kind, copy limit. */
	bool CheckOneDeck(const TArray<int32>& Cards, bool bUnitDeck, const TArray<int32>& Collectible, FString& OutProblem)
	{
		const TCHAR* DeckName = bUnitDeck ? TEXT("unit deck") : TEXT("support deck");
		const int32 Size = bUnitDeck ? GridfallContent::GetDeckSize() : GridfallContent::GetSupportDeckSize();
		if (Cards.Num() != Size)
		{
			OutProblem = FString::Printf(TEXT("The %s needs exactly %d cards (it has %d)."), DeckName, Size, Cards.Num());
			return false;
		}
		const int32 MaxCopies = GridfallContent::GetMaxCopies();
		TMap<int32, int32> Counts;
		for (const int32 CardId : Cards)
		{
			const FGridfallCardSpec* Card = GridfallContent::FindCard(CardId);
			if (!Card || !Collectible.Contains(CardId) || GridfallContent::IsUnitDeckCard(CardId) != bUnitDeck)
			{
				OutProblem = Card ? FString::Printf(TEXT("%s can't go in the %s."), *Card->Name, DeckName) : FString(TEXT("A deck has a card that doesn't exist."));
				return false;
			}
			int32& Count = Counts.FindOrAdd(CardId);
			if (++Count > MaxCopies)
			{
				OutProblem = FString::Printf(TEXT("At most %d copies of %s."), MaxCopies, *Card->Name);
				return false;
			}
		}
		return true;
	}
}

bool GridfallContent::IsDeckValid(const TArray<int32>& UnitCards, const TArray<int32>& SupportCards, FString& OutProblem)
{
	const TArray<int32> Collectible = GetCollectibleCards();
	if (!CheckOneDeck(UnitCards, true, Collectible, OutProblem) || !CheckOneDeck(SupportCards, false, Collectible, OutProblem))
	{
		return false;
	}
	bool bHasStarter = false;
	for (const int32 CardId : UnitCards)
	{
		const FGridfallCardSpec* Card = FindCard(CardId);
		if (Card && Card->Tier <= 1)
		{
			bHasStarter = true;
			break;
		}
	}
	if (!bHasStarter)
	{
		OutProblem = TEXT("The unit deck needs at least one Tier 1 building, or you'd have nothing to play at the start.");
		return false;
	}
	OutProblem.Reset();
	return true;
}

void GridfallContent::LoadSavedDeck(TArray<int32>& OutUnitCards, TArray<int32>& OutSupportCards)
{
	OutUnitCards.Reset();
	OutSupportCards.Reset();
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *SavedDeckPath()))
	{
		const TArray<TArray<FString>> Rows = ParseCsv(Text);
		for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
		{
			const TArray<FString>& Cells = Rows[RowIndex];
			if (Cells.Num() < 3)
			{
				continue; // older one-deck files had 2 columns; they fall back to the starter decks
			}
			const bool bUnitRow = Cells[0].TrimStartAndEnd().Equals(TEXT("Unit"), ESearchCase::IgnoreCase);
			const int32 CardId = FindByName(GetCardSpecs(), Cells[1].TrimStartAndEnd());
			const int32 Copies = FMath::Clamp(FCString::Atoi(*Cells[2]), 0, 60);
			for (int32 Copy = 0; CardId != INDEX_NONE && Copy < Copies; ++Copy)
			{
				(bUnitRow ? OutUnitCards : OutSupportCards).Add(CardId);
			}
		}
	}

	FString Problem;
	if (!IsDeckValid(OutUnitCards, OutSupportCards, Problem))
	{
		// Cards or rules changed since it was saved (or there's no saved deck): start from the starter decks.
		OutUnitCards = MakeStarterUnitDeck();
		OutSupportCards = MakeStarterResourceDeck();
	}
}

void GridfallContent::SaveDeck(const TArray<int32>& UnitCards, const TArray<int32>& SupportCards)
{
	FString Out = TEXT("Deck,Card,Copies\r\n");
	auto WriteDeck = [&Out](const TCHAR* DeckName, const TArray<int32>& Cards)
	{
		TArray<int32> Order;
		TMap<int32, int32> Counts;
		for (const int32 CardId : Cards)
		{
			if (!Counts.Contains(CardId))
			{
				Order.Add(CardId);
			}
			++Counts.FindOrAdd(CardId);
		}
		for (const int32 CardId : Order)
		{
			if (const FGridfallCardSpec* Card = FindCard(CardId))
			{
				Out += FString::Printf(TEXT("%s,%s,%d\r\n"), DeckName, *CsvEscape(Card->Name), Counts[CardId]);
			}
		}
	};
	WriteDeck(TEXT("Unit"), UnitCards);
	WriteDeck(TEXT("Support"), SupportCards);
	FFileHelper::SaveStringToFile(Out, *SavedDeckPath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

int32 GridfallContent::GetUnitCardCost(int32 UnitType)
{
	const FGridfallUnitSpec* Spec = FindUnit(UnitType);
	const FGridfallCardSpec* Card = Spec ? FindSpawningCard(*Spec) : nullptr;
	return Card ? Card->Cost : -1;
}

TArray<TArray<FString>> GridfallContent::ReadDataCsv(const FString& FileName)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"), FileName)))
	{
		return {};
	}
	return ParseCsv(Text);
}

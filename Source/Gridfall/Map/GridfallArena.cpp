#include "Map/GridfallArena.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Map/GridfallVision.h"
#include "Net/UnrealNetwork.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Engine basic shapes are 100 units across, centred on their pivot.
	constexpr float BasicShapeSize = 100.f;

	// Bases sit at the north and south ends. Each player gets a big build
	// area on one side of their Core (west or east).
	constexpr float BaseInsetFromEdge = 2600.f;
	constexpr float BuildAreaOffsetX = 2700.f;
	const FVector2D BuildAreaSize(3800.f, 3400.f);

	/** Weather bands stop this far from each end, so bases stay clear. */
	constexpr float WeatherBaseClearance = 5500.f;

	/** Keeps buildings from hanging over the edge of a build area. */
	constexpr float BuildAreaMargin = 150.f;
}

AGridfallArena::AGridfallArena()
{
	PrimaryActorTick.bCanEverTick = false;

	// Every machine builds the same map from code; only destroyed trees need replicating.
	bReplicates = true;
	bAlwaysRelevant = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Root);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetRelativeRotation(FRotator(-45.f, -60.f, 0.f));
	Sun->SetAtmosphereSunLight(true);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;

	SkyAtmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SkyAtmosphere"));
	SkyAtmosphere->SetupAttachment(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeFinder(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	CubeMesh = CubeFinder.Object;
	CylinderMesh = CylinderFinder.Object;
	SphereMesh = SphereFinder.Object;
	ConeMesh = ConeFinder.Object;
	ShapeMaterial = MaterialFinder.Object;
}

void AGridfallArena::BeginPlay()
{
	Super::BeginPlay();
	BuildBlockout();
}

void AGridfallArena::BuildBlockout()
{
	if (!CubeMesh || !CylinderMesh || !SphereMesh || !ConeMesh || !ShapeMaterial)
	{
		UE_LOG(LogTemp, Error, TEXT("GridfallArena: engine basic shapes not found."));
		return;
	}

	const float HalfX = MapSize.X * 0.5f;
	const float HalfY = MapSize.Y * 0.5f;

	// Ground, with its top surface at Z = 0.
	AddBox(FVector(0.f, 0.f, -100.f), FVector(MapSize.X, MapSize.Y, 100.f), FLinearColor(0.18f, 0.19f, 0.21f));

	// Weather zones along the sides: western ridge (fog) and eastern flats (acid rain).
	const float ZoneWidth = MapSize.X * WeatherZoneFraction;
	const float ZoneLength = MapSize.Y - WeatherBaseClearance * 2.f;
	AddBox(FVector(-HalfX + ZoneWidth * 0.5f, 0.f, 0.f), FVector(ZoneWidth, ZoneLength, 2.f), FLinearColor(0.26f, 0.27f, 0.30f));
	AddBox(FVector( HalfX - ZoneWidth * 0.5f, 0.f, 0.f), FVector(ZoneWidth, ZoneLength, 2.f), FLinearColor(0.22f, 0.24f, 0.18f));

	// Team bases at the south (Team A) and north (Team B) ends. Cores are spawned by the game mode.
	BuildBase(EGridfallTeam::A);
	BuildBase(EGridfallTeam::B);

	// Relay Stations.
	const float RelayX = HalfX - 1300.f;
	const float OutpostY = MapSize.Y * 0.195f;
	AddCylinder(FVector(-RelayX, 0.f, 0.f), 800.f, 150.f, RelayColor);   // West Relay
	AddCylinder(FVector( RelayX, 0.f, 0.f), 800.f, 150.f, RelayColor);   // East Relay
	AddCylinder(FVector(0.f, 0.f, 0.f), 1200.f, 250.f, RelayColor);      // Uplink
	AddCylinder(FVector(0.f,  OutpostY, 0.f), 600.f, 120.f, RelayColor); // Team A Outpost
	AddCylinder(FVector(0.f, -OutpostY, 0.f), 600.f, 120.f, RelayColor); // Team B Outpost

	BuildHills();
	BuildTrees();
}

void AGridfallArena::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridfallArena, DestroyedTrees);
}

AGridfallArena* AGridfallArena::Find(const UWorld* World)
{
	static TWeakObjectPtr<AGridfallArena> Cached;
	if (Cached.IsValid() && Cached->GetWorld() == World)
	{
		return Cached.Get();
	}
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AGridfallArena> It(const_cast<UWorld*>(World)); It; ++It)
	{
		Cached = *It;
		return *It;
	}
	return nullptr;
}

void AGridfallArena::BuildHills()
{
	// Test hills, mirrored through the map centre so both sides are fair.
	// Center X, Center Y, Radius, Height.
	const FVector4f Layout[] =
	{
		FVector4f(-2600.f,  4500.f, 1800.f, 450.f),
		FVector4f( 3000.f, 10500.f, 1500.f, 380.f),
		FVector4f( 1200.f,  1800.f, 1200.f, 300.f),
		FVector4f(-3500.f, 12800.f, 1000.f, 260.f),
	};

	Hills.Reset();
	for (const FVector4f& Entry : Layout)
	{
		for (const float Mirror : { 1.f, -1.f })
		{
			FGridfallHill Hill;
			Hill.Center = FVector2D(Entry.X * Mirror, Entry.Y * Mirror);
			Hill.Radius = Entry.Z;
			Hill.Height = Entry.W;
			Hills.Add(Hill);

			// A sphere squashed into a mound, centred on the ground so only its top half shows.
			AddShape(SphereMesh, FVector(Hill.Center.X, Hill.Center.Y, 0.f),
				FVector(Hill.Radius * 2.f, Hill.Radius * 2.f, Hill.Height * 2.f), FLinearColor(0.24f, 0.25f, 0.22f));
		}
	}
}

void AGridfallArena::BuildTrees()
{
	// Groves: Center X, Center Y, Radius, tree count. Mirrored like the hills.
	const FVector4f Groves[] =
	{
		FVector4f( 1800.f,  5600.f, 900.f, 14.f),
		FVector4f(-3700.f,  8600.f, 800.f, 12.f),
		FVector4f( -600.f, 12400.f, 650.f,  9.f),
		FVector4f( 3700.f,  1300.f, 700.f,  9.f),
		FVector4f(-1900.f,  -600.f, 500.f,  6.f),
	};

	// Fixed seed: every machine must grow the same trees.
	FRandomStream Random(1234);
	Trees.Reset();
	for (const FVector4f& Grove : Groves)
	{
		const int32 Count = FMath::RoundToInt(Grove.W);
		TArray<FVector2D> Spots;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// Spread trees out a bit so they don't overlap.
			FVector2D Spot = FVector2D::ZeroVector;
			for (int32 Attempt = 0; Attempt < 12; ++Attempt)
			{
				const float Angle = Random.FRandRange(0.f, 2.f * PI);
				const float Distance = Grove.Z * FMath::Sqrt(Random.FRand());
				Spot = FVector2D(Grove.X + FMath::Cos(Angle) * Distance, Grove.Y + FMath::Sin(Angle) * Distance);
				bool bCrowded = false;
				for (const FVector2D& Other : Spots)
				{
					bCrowded |= FVector2D::Distance(Other, Spot) < 200.f;
				}
				if (!bCrowded)
				{
					break;
				}
			}
			Spots.Add(Spot);
		}

		for (const float Mirror : { 1.f, -1.f })
		{
			for (const FVector2D& Spot : Spots)
			{
				FGridfallTree Tree;
				Tree.Location = FVector(Spot.X * Mirror, Spot.Y * Mirror, 0.f);
				Tree.Location.Z = GetGroundHeight(Tree.Location);
				Tree.Height = Random.FRandRange(440.f, 600.f);
				Tree.Radius = Tree.Height * 0.25f;
				Tree.Trunk = AddCylinder(Tree.Location, 45.f, Tree.Height * 0.35f, FLinearColor(0.20f, 0.16f, 0.13f));
				Tree.Crown = AddShape(ConeMesh, Tree.Location + FVector(0.f, 0.f, Tree.Height * 0.25f + Tree.Height * 0.375f),
					FVector(Tree.Radius * 2.f, Tree.Radius * 2.f, Tree.Height * 0.75f), FLinearColor(0.10f, 0.22f, 0.13f));
				Trees.Add(Tree);
			}
		}
	}

	if (HasAuthority())
	{
		DestroyedTrees.Init(0, Trees.Num());
	}
	RefreshTrees();
}

float AGridfallArena::GetGroundHeight(const FVector& Location) const
{
	float Height = 0.f;
	for (const FGridfallHill& Hill : Hills)
	{
		const float Distance = FVector2D::Distance(FVector2D(Location.X, Location.Y), Hill.Center);
		if (Distance < Hill.Radius)
		{
			const float Fraction = Distance / Hill.Radius;
			Height = FMath::Max(Height, Hill.Height * FMath::Sqrt(1.f - Fraction * Fraction));
		}
	}
	return Height;
}

int32 AGridfallArena::FindTreeOnLine(const FVector& From, const FVector& To) const
{
	const FVector2D Start(From.X, From.Y);
	const FVector2D End(To.X, To.Y);
	const float Length = FVector2D::Distance(Start, End);
	if (Length < KINDA_SMALL_NUMBER)
	{
		return INDEX_NONE;
	}

	int32 Best = INDEX_NONE;
	float BestAlong = TNumericLimits<float>::Max();
	for (int32 Index = 0; Index < Trees.Num(); ++Index)
	{
		if (!IsTreeStanding(Index))
		{
			continue;
		}
		const FVector2D Center(Trees[Index].Location.X, Trees[Index].Location.Y);
		const float Along = FVector2D::DotProduct(Center - Start, (End - Start) / Length);
		// Trees right beside the shooter or the target don't count.
		if (Along < 120.f || Along > Length - 120.f)
		{
			continue;
		}
		const FVector2D Closest = Start + (End - Start) / Length * Along;
		if (FVector2D::Distance(Closest, Center) < Trees[Index].Radius && Along < BestAlong)
		{
			Best = Index;
			BestAlong = Along;
		}
	}
	return Best;
}

void AGridfallArena::DestroyTreesInRadius(const FVector& Center, float Radius)
{
	if (!HasAuthority() || Radius <= 0.f)
	{
		return;
	}

	bool bChanged = false;
	for (int32 Index = 0; Index < Trees.Num() && Index < DestroyedTrees.Num(); ++Index)
	{
		if (!DestroyedTrees[Index] && FVector::Dist2D(Trees[Index].Location, Center) <= Radius + Trees[Index].Radius * 0.5f)
		{
			DestroyedTrees[Index] = 1;
			bChanged = true;
		}
	}
	if (bChanged)
	{
		RefreshTrees();
	}
}

void AGridfallArena::OnRep_DestroyedTrees()
{
	RefreshTrees();
}

void AGridfallArena::RefreshTrees()
{
	for (int32 Index = 0; Index < Trees.Num(); ++Index)
	{
		const bool bStanding = IsTreeStanding(Index);
		if (UStaticMeshComponent* Crown = Trees[Index].Crown.Get())
		{
			Crown->SetVisibility(bStanding);
		}
		if (UStaticMeshComponent* Trunk = Trees[Index].Trunk.Get())
		{
			// A destroyed tree leaves a short charred stump.
			const float StumpHeight = bStanding ? Trees[Index].Height * 0.35f : 40.f;
			Trunk->SetRelativeLocation(Trees[Index].Location + FVector(0.f, 0.f, StumpHeight * 0.5f));
			Trunk->SetRelativeScale3D(FVector(45.f, 45.f, StumpHeight) / BasicShapeSize);
		}
	}

	if (UGridfallVisionSubsystem* Vision = UGridfallVisionSubsystem::Get(GetWorld()))
	{
		Vision->MarkTerrainChanged();
	}
}

void AGridfallArena::BuildBase(EGridfallTeam Team)
{
	const FLinearColor Color = GridfallTeams::GetTeamColor(Team);
	const FVector Center = GetBaseCenter(Team);

	// Base floor.
	AddBox(Center, FVector(BuildAreaOffsetX * 2.f + BuildAreaSize.X + 400.f, BuildAreaSize.Y + 600.f, 20.f), Color * 0.35f);

	// One build area per player (two players per team).
	for (int32 Slot = 0; Slot < 2; ++Slot)
	{
		const FBox2D Area = GetBuildArea(Team, Slot);
		const FVector2D AreaCenter = Area.GetCenter();
		const FVector2D AreaSize = Area.GetSize();
		AddBox(FVector(AreaCenter.X, AreaCenter.Y, 20.f), FVector(AreaSize.X, AreaSize.Y, BuildHeight - 20.f), Color * 0.6f);
	}
}

FName AGridfallArena::GetWeatherAt(const FVector& Location) const
{
	const float HalfX = MapSize.X * 0.5f;
	const float HalfY = MapSize.Y * 0.5f;
	if (FMath::Abs(Location.Y) > HalfY - WeatherBaseClearance)
	{
		return NAME_None;
	}
	const float ZoneWidth = MapSize.X * WeatherZoneFraction;
	if (Location.X < -HalfX + ZoneWidth)
	{
		return TEXT("Fog");
	}
	if (Location.X > HalfX - ZoneWidth)
	{
		return TEXT("AcidRain");
	}
	return NAME_None;
}

FVector AGridfallArena::GetBaseCenter(EGridfallTeam Team) const
{
	// Team A is at the south end (bottom of the screen), Team B at the north end.
	const float BaseY = MapSize.Y * 0.5f - BaseInsetFromEdge;
	return FVector(0.f, Team == EGridfallTeam::A ? BaseY : -BaseY, 0.f);
}

FBox2D AGridfallArena::GetBuildArea(EGridfallTeam Team, int32 Slot) const
{
	const FVector Base = GetBaseCenter(Team);
	const FVector2D Center(Base.X + (Slot == 0 ? -BuildAreaOffsetX : BuildAreaOffsetX), Base.Y);
	return FBox2D(Center - BuildAreaSize * 0.5f, Center + BuildAreaSize * 0.5f);
}

bool AGridfallArena::IsInBuildArea(EGridfallTeam Team, const FVector& Location) const
{
	const FVector2D Point(Location.X, Location.Y);
	for (int32 Slot = 0; Slot < 2; ++Slot)
	{
		const FBox2D Area = GetBuildArea(Team, Slot).ExpandBy(-BuildAreaMargin);
		if (Area.IsInside(Point))
		{
			return true;
		}
	}
	return false;
}

FVector AGridfallArena::GetRandomBuildLocation(EGridfallTeam Team) const
{
	const FBox2D Area = GetBuildArea(Team, FMath::RandRange(0, 1)).ExpandBy(-BuildAreaMargin - 100.f);
	return FVector(FMath::FRandRange(Area.Min.X, Area.Max.X), FMath::FRandRange(Area.Min.Y, Area.Max.Y), BuildHeight);
}

UStaticMeshComponent* AGridfallArena::AddBox(const FVector& Location, const FVector& Size, const FLinearColor& Color)
{
	return AddShape(CubeMesh, Location + FVector(0.f, 0.f, Size.Z * 0.5f), Size, Color);
}

UStaticMeshComponent* AGridfallArena::AddCylinder(const FVector& Location, float Diameter, float Height, const FLinearColor& Color)
{
	return AddShape(CylinderMesh, Location + FVector(0.f, 0.f, Height * 0.5f), FVector(Diameter, Diameter, Height), Color);
}

UStaticMeshComponent* AGridfallArena::AddShape(UStaticMesh* Mesh, const FVector& Location, const FVector& Size, const FLinearColor& Color)
{
	UStaticMeshComponent* Shape = NewObject<UStaticMeshComponent>(this);
	Shape->SetMobility(EComponentMobility::Movable);
	Shape->SetupAttachment(Root);
	Shape->SetStaticMesh(Mesh);
	Shape->SetRelativeLocation(Location);
	Shape->SetRelativeScale3D(Size / BasicShapeSize);
	Shape->RegisterComponent();

	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
	Material->SetVectorParameterValue(TEXT("Color"), Color);
	Shape->SetMaterial(0, Material);

	return Shape;
}

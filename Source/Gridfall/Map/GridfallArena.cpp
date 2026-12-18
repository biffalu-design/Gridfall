#include "Map/GridfallArena.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	CubeMesh = CubeFinder.Object;
	CylinderMesh = CylinderFinder.Object;
	ShapeMaterial = MaterialFinder.Object;
}

void AGridfallArena::BeginPlay()
{
	Super::BeginPlay();
	BuildBlockout();
}

void AGridfallArena::BuildBlockout()
{
	if (!CubeMesh || !CylinderMesh || !ShapeMaterial)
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

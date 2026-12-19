#include "Map/GridfallArena.h"

#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Core/GridfallContent.h"
#include "Engine/Texture.h"
#include "ProceduralMeshComponent.h"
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

	// Three lanes run from base to base: Left (economy camps), Middle (player
	// vs player) and Right (military camps). Lane centres along X:
	const float LaneCenters[] = { -7000.f, 0.f, 7000.f };
	constexpr float LaneWidth = 4200.f;

	// Each base has one build area at the back of each lane, and the Core behind them.
	constexpr float CoreInsetFromEdge = 1800.f;
	constexpr float BuildAreaInsetFromEdge = 4400.f;
	const FVector2D BuildAreaSize(4000.f, 3000.f);

	/** Where a base's lanes start: units walk the lane until they pass the enemy's front line. */
	constexpr float FrontLineInsetFromEdge = 6600.f;

	/** Keeps buildings from hanging over the edge of a build area. */
	constexpr float BuildAreaMargin = 150.f;

	/** Weather covers the side lanes, away from the bases. */
	constexpr float WeatherHalfLength = 7000.f;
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
	Sun->SetRelativeRotation(FRotator(-50.f, -60.f, 0.f));
	Sun->SetLightColor(FLinearColor(1.f, 0.92f, 0.8f)); // hot, slightly golden desert sun
	Sun->SetAtmosphereSunLight(true);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;

	SkyAtmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SkyAtmosphere"));
	SkyAtmosphere->SetupAttachment(Root);

	// A light haze for depth; thin enough not to wash out the overhead view.
	HeightFog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("HeightFog"));
	HeightFog->SetupAttachment(Root);
	HeightFog->SetFogDensity(0.0006f);
	HeightFog->SetFogHeightFalloff(0.05f);
	HeightFog->SetFogInscatteringColor(FLinearColor(0.75f, 0.62f, 0.45f)); // warm desert dust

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

namespace
{
	// The river runs east-west across the middle of the map (Y = 0), winding between the lanes
	// but crossing each lane exactly at the centre line, so neither team is closer to it.
	constexpr float RiverHalfWidth = 380.f;
	constexpr float RiverBankWidth = 260.f;
	constexpr float RiverDepth = 70.f;
	constexpr float WaterLevel = -28.f;

	float RiverCenterY(float X)
	{
		return 420.f * FMath::Sin(X * UE_TWO_PI / 7000.f);
	}

	/** How far the old road down a lane wanders off the lane's centre line at a point along it. */
	float RoadWander(int32 LaneIndex, float AlongY)
	{
		return FMath::PerlinNoise1D(AlongY * 0.0004f + LaneIndex * 17.f) * 120.f;
	}
}

void AGridfallArena::BuildBlockout()
{
	if (!CubeMesh || !CylinderMesh || !SphereMesh || !ConeMesh || !ShapeMaterial)
	{
		UE_LOG(LogTemp, Error, TEXT("GridfallArena: engine basic shapes not found."));
		return;
	}

	// Invisible flat ground at Z = 0, only so tumbling wreckage has something to land on.
	if (UStaticMeshComponent* Floor = AddBox(FVector(0.f, 0.f, -100.f), FVector(MapSize.X + 4000.f, MapSize.Y + 4000.f, 100.f), FLinearColor::Black))
	{
		Floor->SetHiddenInGame(true);
	}

	// Hills first: the terrain, trees and props all sit on them.
	BuildHills();
	BuildTerrain();

	// Team bases at the south (Team A) and north (Team B) ends. Cores are spawned by the game mode.
	BuildBase(EGridfallTeam::A);
	BuildBase(EGridfallTeam::B);

	BuildWater();
	BuildTrees();
	BuildScatter();
	BuildDecals();
}

void AGridfallArena::BuildDecals()
{
	UMaterialInterface* DecalBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gridfall/Generated/M_GridfallDecal.M_GridfallDecal"),
		nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!DecalBase)
	{
		return;
	}
	const float LaneHalfLength = (MapSize.Y - (BuildAreaInsetFromEdge - BuildAreaSize.Y * 0.5f) * 2.f) * 0.5f;
	FRandomStream Random(2468); // looks only

	auto PlaceDecal = [this](UMaterialInstanceDynamic* Material, const FVector2D& Spot, float Size, float Yaw)
	{
		UDecalComponent* Decal = NewObject<UDecalComponent>(this);
		Decal->SetupAttachment(Root);
		Decal->SetDecalMaterial(Material);
		// Projects straight down; X is the projection depth.
		Decal->DecalSize = FVector(250.f, Size * 0.5f, Size * 0.5f);
		const float Ground = GetGroundHeight(FVector(Spot.X, Spot.Y, 0.f));
		Decal->SetRelativeLocationAndRotation(FVector(Spot.X, Spot.Y, Ground), FRotator(-90.f, Yaw, 0.f));
		Decal->RegisterComponent();
	};

	for (const TCHAR* Kind : { TEXT("DecalCrack"), TEXT("DecalPaint"), TEXT("DecalDust") })
	{
		for (const FGridfallEnvironmentSpec* Spec : GridfallContent::GetEnvironment(Kind))
		{
			UTexture* Texture = Cast<UTexture>(Spec->Asset.TryLoad());
			if (!Texture)
			{
				continue;
			}
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(DecalBase, this);
			Material->SetTextureParameterValue(TEXT("Decal"), Texture);
			Material->SetVectorParameterValue(TEXT("Tint"), Spec->Tint);
			const float Size = FMath::Max(Spec->Scale, 50.f);
			const FString KindName(Kind);

			if (KindName == TEXT("DecalPaint"))
			{
				// Faded centre-line dashes down each road, with gaps where it has worn away.
				const float Spacing = Size * 1.4f;
				for (int32 LaneIndex = 0; LaneIndex < 3; ++LaneIndex)
				{
					for (float AlongY = -LaneHalfLength; AlongY < LaneHalfLength; AlongY += Spacing)
					{
						const FVector2D Spot(LaneCenters[LaneIndex] + RoadWander(LaneIndex, AlongY), AlongY);
						if (GetRoadPaint(Spot).X > 0.7f && GetRiverAmount(Spot) < 0.05f && Random.FRand() < 0.6f)
						{
							PlaceDecal(Material, Spot, Size * Random.FRandRange(0.85f, 1.1f), 90.f + Random.FRandRange(-3.f, 3.f)); // stripe down the lane
						}
					}
				}
				continue;
			}

			// Cracks on the asphalt; dust drifts on the shoulders and the rest of the lane.
			const bool bCrack = KindName == TEXT("DecalCrack");
			int32 Placed = 0;
			for (int32 Try = 0; Try < Spec->Count * 30 && Placed < Spec->Count; ++Try)
			{
				const int32 LaneIndex = Random.RandRange(0, 2);
				const FVector2D Spot(LaneCenters[LaneIndex] + Random.FRandRange(-LaneWidth * 0.5f, LaneWidth * 0.5f),
					Random.FRandRange(-LaneHalfLength, LaneHalfLength));
				const FVector2D Paint = GetRoadPaint(Spot);
				const bool bFits = bCrack ? Paint.X > 0.6f : (Paint.Y > 0.3f || Random.FRand() < 0.25f);
				if (!bFits || GetRiverAmount(Spot) > 0.05f)
				{
					continue;
				}
				PlaceDecal(Material, Spot, Size * Random.FRandRange(0.7f, 1.4f), Random.FRandRange(0.f, 360.f));
				++Placed;
			}
		}
	}
}

void AGridfallArena::BuildWater()
{
	// One flat sheet of water at water level across the river band; the terrain hides it
	// everywhere except the river channel, which dips below it.
	UStaticMeshComponent* Water = AddBox(FVector(0.f, 0.f, WaterLevel - 4.f), FVector(MapSize.X, 2600.f, 4.f), FLinearColor(0.05f, 0.11f, 0.12f));
	if (!Water)
	{
		return;
	}
	Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Water->SetCastShadow(false);

	// Data/Environment.csv "Water": a water material from a pack, if there is one.
	const TArray<const FGridfallEnvironmentSpec*> Specs = GridfallContent::GetEnvironment(TEXT("Water"));
	if (UMaterialInterface* Material = Specs.Num() > 0 ? Cast<UMaterialInterface>(Specs[0]->Asset.TryLoad()) : nullptr)
	{
		Water->SetMaterial(0, Material);
		return;
	}
	if (UMaterialInterface* Surface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gridfall/Generated/M_GridfallSurface.M_GridfallSurface"),
		nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		UMaterialInstanceDynamic* Glossy = UMaterialInstanceDynamic::Create(Surface, this);
		Glossy->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.03f, 0.08f, 0.09f));
		Glossy->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		Glossy->SetScalarParameterValue(TEXT("Roughness"), 0.05f);
		Water->SetMaterial(0, Glossy);
	}
}

float AGridfallArena::GetLaneX(int32 Lane) const
{
	return LaneCenters[FMath::Clamp(Lane, 0, 2)];
}

int32 AGridfallArena::GetNearestLane(const FVector& Location) const
{
	int32 Best = 1;
	for (int32 Lane = 0; Lane < 3; ++Lane)
	{
		if (FMath::Abs(Location.X - LaneCenters[Lane]) < FMath::Abs(Location.X - LaneCenters[Best]))
		{
			Best = Lane;
		}
	}
	return Best;
}

FVector AGridfallArena::GetLaneStart(EGridfallTeam Team, int32 Lane) const
{
	const FVector2D Center = GetBuildArea(Team, FMath::Clamp(Lane, 0, 2)).GetCenter();
	return FVector(Center.X, Center.Y, 0.f);
}

FVector AGridfallArena::GetLaneMarchPoint(EGridfallTeam Team, int32 Lane, const FVector& Location, float LateralOffset) const
{
	// Team A starts at the bottom (+Y) and marches north (-Y); Team B the other way.
	const float Forward = (Team == EGridfallTeam::A) ? -1.f : 1.f;
	const float EnemyFront = Forward * (MapSize.Y * 0.5f - FrontLineInsetFromEdge);
	if ((EnemyFront - Location.Y) * Forward > 300.f)
	{
		// Walk up the lane along the unit's own line across it.
		const float Offset = FMath::Clamp(LateralOffset, -LaneWidth * 0.42f, LaneWidth * 0.42f);
		return FVector(GetLaneX(Lane) + Offset, Location.Y + Forward * 800.f, 0.f);
	}
	// Past the enemy's front line: head for their Core.
	return GetBaseCenter(GridfallTeams::GetOpponent(Team));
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
	// Desert mesas, mirrored north-south so both teams get the same map.
	// Most sit in the rough ground between lanes; a couple give high ground in the middle lane.
	// Center X, Center Y, Radius, Height.
	const FVector4f Layout[] =
	{
		FVector4f(-3500.f, 3000.f, 1300.f, 420.f),
		FVector4f( 3500.f, 3000.f, 1300.f, 420.f),
		FVector4f(-3500.f, 7600.f, 1000.f, 320.f),
		FVector4f( 3500.f, 7600.f, 1000.f, 320.f),
		FVector4f(  900.f, 4600.f,  800.f, 220.f),
		FVector4f(-9800.f, 1500.f, 1100.f, 380.f),
		FVector4f( 9800.f, 1500.f, 1100.f, 380.f),
	};

	// Mud: X, Y, radius. Mostly on the river banks where the lanes cross, plus a few in the open.
	const FVector3f Mud[] =
	{
		FVector3f(    0.f, 1150.f, 650.f),
		FVector3f(-7000.f, 1050.f, 600.f),
		FVector3f( 7000.f, 1050.f, 600.f),
		FVector3f( 1300.f, 4300.f, 480.f),
		FVector3f(-1500.f, 9000.f, 450.f),
		FVector3f(-5200.f, 6200.f, 500.f),
	};
	MudPatches.Reset();
	for (const FVector3f& Entry : Mud)
	{
		MudPatches.Add(FVector(Entry.X, Entry.Y, Entry.Z));
		MudPatches.Add(FVector(Entry.X, -Entry.Y, Entry.Z));
	}

	Hills.Reset();
	for (const FVector4f& Entry : Layout)
	{
		for (const float Mirror : { 1.f, -1.f })
		{
			FGridfallHill Hill;
			Hill.Center = FVector2D(Entry.X, Entry.Y * Mirror);
			Hill.Radius = Entry.Z;
			Hill.Height = Entry.W;
			Hills.Add(Hill);

			// Invisible, for wreckage to bounce off; the terrain mesh is what you see.
			if (UStaticMeshComponent* Collider = AddShape(SphereMesh, FVector(Hill.Center.X, Hill.Center.Y, 0.f),
				FVector(Hill.Radius * 1.6f, Hill.Radius * 1.6f, Hill.Height * 2.f), FLinearColor::Black))
			{
				Collider->SetHiddenInGame(true);
			}
		}
	}
}

float AGridfallArena::GetDuneHeight(const FVector2D& Point) const
{
	// How far from the nearest lane edge or base: dunes fade in over 600 units.
	float Clearance = TNumericLimits<float>::Max();
	for (const float LaneX : LaneCenters)
	{
		Clearance = FMath::Min(Clearance, FMath::Abs(Point.X - LaneX) - LaneWidth * 0.5f);
	}
	const float FloorFront = MapSize.Y * 0.5f - BuildAreaInsetFromEdge - BuildAreaSize.Y * 0.5f - 300.f;
	Clearance = FMath::Min(Clearance, FloorFront - FMath::Abs(Point.Y));
	const float Fade = FMath::SmoothStep(0.f, 600.f, Clearance);
	if (Fade <= 0.f)
	{
		return 0.f;
	}
	// Long wind-blown ripples plus some lumpiness. Mirrored like the rest of the map.
	const FVector2D P(Point.X, FMath::Abs(Point.Y));
	const float Ripples = FMath::PerlinNoise2D(FVector2D(P.X * 0.00035f, P.Y * 0.0011f));
	const float Lumps = FMath::PerlinNoise2D(P * 0.0009f + FVector2D(31.7f, 12.3f));
	return Fade * FMath::Max(0.f, 40.f + Ripples * 45.f + Lumps * 25.f);
}

float AGridfallArena::GetMountainHeight(const FVector2D& Point) const
{
	// Distance outside the playable rectangle.
	const FVector2D Half = MapSize * 0.5f;
	const float OutX = FMath::Max(0.f, FMath::Abs(Point.X) - Half.X);
	const float OutY = FMath::Max(0.f, FMath::Abs(Point.Y) - Half.Y);
	const float Outside = FMath::Sqrt(OutX * OutX + OutY * OutY);
	if (Outside <= 0.f)
	{
		return 0.f;
	}
	// Rocky ridges that start just past the edge and climb into mountains.
	const float Rise = FMath::SmoothStep(200.f, 4500.f, Outside);
	const float Ridges = 1.f - FMath::Abs(FMath::PerlinNoise2D(Point * 0.00025f));
	const float Detail = FMath::PerlinNoise2D(Point * 0.0012f + FVector2D(7.1f, 3.9f));
	return Rise * (900.f + Ridges * 1400.f + Detail * 160.f);
}

FVector2D AGridfallArena::GetRoadPaint(const FVector2D& Point) const
{
	const float RoadHalfWidth = GridfallContent::GetRule(TEXT("RoadWidth"), 1300.f) * 0.5f;
	const float LaneHalfLength = (MapSize.Y - (BuildAreaInsetFromEdge - BuildAreaSize.Y * 0.5f) * 2.f) * 0.5f;
	const float AlongY = static_cast<float>(Point.Y);
	if (FMath::Abs(AlongY) > LaneHalfLength + 400.f)
	{
		return FVector2D::ZeroVector;
	}
	float Road = 0.f;
	float Shoulder = 0.f;
	for (int32 LaneIndex = 0; LaneIndex < 3; ++LaneIndex)
	{
		// A slight wander, and now and then a stretch where the asphalt has gone completely.
		const float Wander = RoadWander(LaneIndex, AlongY);
		const float Across = FMath::Abs(static_cast<float>(Point.X) - LaneCenters[LaneIndex] - Wander);
		const float Gap = FMath::SmoothStep(-0.45f, -0.25f, FMath::PerlinNoise1D(AlongY * 0.00055f + LaneIndex * 5.3f));
		const float LaneRoad = (1.f - FMath::SmoothStep(RoadHalfWidth - 120.f, RoadHalfWidth + 120.f, Across)) * Gap;
		// Gravel shoulders along the road's edges and along the lane's own edges.
		const float RoadShoulder = 1.f - FMath::SmoothStep(0.f, 320.f, FMath::Abs(Across - RoadHalfWidth - 150.f));
		const float LaneShoulder = 1.f - FMath::SmoothStep(0.f, 260.f, FMath::Abs(Across - LaneWidth * 0.5f + 80.f));
		Road = FMath::Max(Road, LaneRoad);
		Shoulder = FMath::Max(Shoulder, FMath::Max(RoadShoulder * Gap, LaneShoulder));
	}
	// Fade out where the lanes run into the bases.
	const float EndFade = 1.f - FMath::SmoothStep(LaneHalfLength - 200.f, LaneHalfLength + 400.f, FMath::Abs(AlongY));
	return FVector2D(Road * EndFade, Shoulder * (1.f - Road) * EndFade);
}

FLinearColor AGridfallArena::GetTerrainPaint(const FVector2D& Point, float Slope) const
{
	// Lanes: packed dirt with ragged edges.
	float Lane = 0.f;
	const float LaneHalfLength = (MapSize.Y - (BuildAreaInsetFromEdge - BuildAreaSize.Y * 0.5f) * 2.f) * 0.5f;
	const float Wobble = FMath::PerlinNoise2D(Point * 0.004f) * 180.f;
	for (const float LaneX : LaneCenters)
	{
		const float Edge = LaneWidth * 0.5f + Wobble - FMath::Abs(Point.X - LaneX);
		Lane = FMath::Max(Lane, FMath::SmoothStep(-150.f, 150.f, Edge) * (FMath::Abs(Point.Y) <= LaneHalfLength + 600.f ? 1.f : 0.f));
	}

	// Base floors: across the whole width at each end of the map.
	const float FloorFront = MapSize.Y * 0.5f - BuildAreaInsetFromEdge - BuildAreaSize.Y * 0.5f - 300.f;
	const bool bInsideX = FMath::Abs(Point.X) < MapSize.X * 0.5f - 200.f;
	const float Base = bInsideX ? FMath::SmoothStep(-100.f, 200.f, static_cast<float>(FMath::Abs(Point.Y)) - FloorFront + Wobble * 0.5f) *
		(FMath::Abs(Point.Y) < MapSize.Y * 0.5f - 100.f ? 1.f : 0.f) : 0.f;

	// Rock on steep slopes (mesa sides, mountains), with a little noise so it isn't a clean line.
	const float Rock = FMath::Clamp(FMath::SmoothStep(0.18f, 0.45f, Slope) + FMath::PerlinNoise2D(Point * 0.002f) * 0.15f, 0.f, 1.f);

	// Alpha: 1 = normal ground, 0 = mud (mud patches and the river bed).
	const float Wet = FMath::Max(GetMudAmount(Point), GetRiverAmount(Point));
	return FLinearColor(Lane * (1.f - Base), Rock, Base, 1.f - Wet);
}

void AGridfallArena::BuildTerrain()
{
	// A grid over the map plus a wide border of mountains.
	constexpr float Spacing = 160.f;
	constexpr float Border = 9000.f;
	const FVector2D Min = -MapSize * 0.5f - FVector2D(Border);
	const int32 CountX = FMath::CeilToInt((MapSize.X + Border * 2.f) / Spacing) + 1;
	const int32 CountY = FMath::CeilToInt((MapSize.Y + Border * 2.f) / Spacing) + 1;

	auto HeightAt = [this](float X, float Y)
	{
		return GetGroundHeight(FVector(X, Y, 0.f));
	};

	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FVector2D> RoadUVs;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	Vertices.Reserve(CountX * CountY);
	Normals.Reserve(CountX * CountY);
	UVs.Reserve(CountX * CountY);
	Colors.Reserve(CountX * CountY);
	Tangents.Reserve(CountX * CountY);

	for (int32 IndexY = 0; IndexY < CountY; ++IndexY)
	{
		for (int32 IndexX = 0; IndexX < CountX; ++IndexX)
		{
			const float X = Min.X + IndexX * Spacing;
			const float Y = Min.Y + IndexY * Spacing;
			const float Z = HeightAt(X, Y);
			Vertices.Add(FVector(X, Y, Z));

			// Normal from the slope of the height function.
			const float DX = HeightAt(X + Spacing, Y) - HeightAt(X - Spacing, Y);
			const float DY = HeightAt(X, Y + Spacing) - HeightAt(X, Y - Spacing);
			const FVector Normal = FVector(-DX, -DY, 2.f * Spacing).GetSafeNormal();
			Normals.Add(Normal);
			Tangents.Add(FProcMeshTangent(FVector(2.f * Spacing, 0.f, DX).GetSafeNormal(), false));
			UVs.Add(FVector2D(X, Y) / 100.f);
			RoadUVs.Add(GetRoadPaint(FVector2D(X, Y)));
			Colors.Add(GetTerrainPaint(FVector2D(X, Y), 1.f - Normal.Z));
		}
	}

	TArray<int32> Triangles;
	Triangles.Reserve((CountX - 1) * (CountY - 1) * 6);
	for (int32 IndexY = 0; IndexY < CountY - 1; ++IndexY)
	{
		for (int32 IndexX = 0; IndexX < CountX - 1; ++IndexX)
		{
			const int32 A = IndexY * CountX + IndexX;
			const int32 B = A + 1;
			const int32 C = A + CountX;
			const int32 D = C + 1;
			// Winding decides which way a triangle faces; the back is invisible. Unreal's face normal
			// is (P1 - P2) x (P0 - P2), so A -> C (y+1) -> B (x+1) faces up (A -> B -> C faced down,
			// which hid the whole terrain from the overhead camera).
			Triangles.Append({ A, C, B, B, C, D });
		}
	}

	Terrain = NewObject<UProceduralMeshComponent>(this, TEXT("Terrain"));
	Terrain->SetupAttachment(Root);
	Terrain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Terrain->SetCanEverAffectNavigation(false);
	Terrain->bUseAsyncCooking = true;
	Terrain->RegisterComponent();
	const TArray<FVector2D> NoUVs;
	Terrain->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, RoadUVs, NoUVs, NoUVs, Colors, Tangents, false);

	// The layered terrain material from Update.bat, with this map's textures.
	UMaterialInterface* TerrainBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gridfall/Generated/M_GridfallTerrain.M_GridfallTerrain"),
		nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!TerrainBase)
	{
		UMaterialInstanceDynamic* Plain = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Plain->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.42f, 0.33f, 0.22f));
		Terrain->SetMaterial(0, Plain);
		return;
	}
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(TerrainBase, this);
	const TCHAR* const TerrainLayers[] = { TEXT("Sand"), TEXT("Lane"), TEXT("Rock"), TEXT("Base"), TEXT("Mud"), TEXT("Road"), TEXT("Shoulder") };
	// Plain colors used when a layer's texture is missing.
	const FLinearColor FallbackColors[] =
	{
		FLinearColor(0.62f, 0.48f, 0.32f), FLinearColor(0.45f, 0.38f, 0.30f),
		FLinearColor(0.48f, 0.36f, 0.27f), FLinearColor(0.40f, 0.40f, 0.40f),
		FLinearColor(0.16f, 0.11f, 0.07f), FLinearColor(0.12f, 0.12f, 0.12f),
		FLinearColor(0.50f, 0.42f, 0.33f),
	};
	for (int32 LayerIndex = 0; LayerIndex < UE_ARRAY_COUNT(TerrainLayers); ++LayerIndex)
	{
		const FString Layer = TerrainLayers[LayerIndex];
		const TArray<const FGridfallEnvironmentSpec*> Specs = GridfallContent::GetEnvironment(TEXT("Terrain") + Layer);
		UTexture* Albedo = Specs.Num() > 0 ? Cast<UTexture>(Specs[0]->Asset.TryLoad()) : nullptr;
		if (!Albedo)
		{
			Material->SetVectorParameterValue(FName(Layer + TEXT("Tint")), FallbackColors[LayerIndex]);
			continue;
		}
		Material->SetTextureParameterValue(FName(Layer + TEXT("Albedo")), Albedo);
		Material->SetVectorParameterValue(FName(Layer + TEXT("Tint")), Specs[0]->Tint);
		if (UTexture* Normal = Cast<UTexture>(Specs[0]->Normal.TryLoad()))
		{
			Material->SetTextureParameterValue(FName(Layer + TEXT("Normal")), Normal);
		}
		Material->SetScalarParameterValue(FName(Layer + TEXT("Tile")), FMath::Max(Specs[0]->Scale, 50.f));
	}
	Terrain->SetMaterial(0, Material);
}

void AGridfallArena::BuildTrees()
{
	// Groves: Center X, Center Y, Radius, tree count. Mirrored north-south like the hills.
	const FVector4f Groves[] =
	{
		// Semi-desert: small, loose clumps rather than forests.
		FVector4f(-3500.f,  800.f, 900.f, 6.f),
		FVector4f( 3500.f,  800.f, 900.f, 6.f),
		FVector4f(-3500.f, 5300.f, 800.f, 5.f),
		FVector4f( 3500.f, 5300.f, 800.f, 5.f),
		FVector4f(-1300.f, 7000.f, 500.f, 3.f),
		FVector4f( 1500.f, 1800.f, 450.f, 3.f),
		FVector4f(-7000.f, 3400.f, 600.f, 4.f),
		FVector4f( 7000.f, 3400.f, 600.f, 4.f),
		FVector4f(-9900.f, 5600.f, 650.f, 4.f),
		FVector4f( 9900.f, 5600.f, 650.f, 4.f),
		// Clusters right in the middle lane, where the fighting happens, to block shots and sight.
		FVector4f(-1300.f, 2800.f, 450.f, 4.f),
		FVector4f( 1350.f, 5800.f, 450.f, 4.f),
		FVector4f(-1250.f, 8600.f, 400.f, 3.f),
		FVector4f( 1500.f, 2300.f, 350.f, 3.f),
	};

	// Real tree models, if the pack is on this PC.
	TArray<UStaticMesh*> TreeMeshes;
	TArray<float> TreeScales;
	for (const FGridfallEnvironmentSpec* Spec : GridfallContent::GetEnvironment(TEXT("Tree")))
	{
		if (UStaticMesh* Mesh = Cast<UStaticMesh>(Spec->Asset.TryLoad()))
		{
			TreeMeshes.Add(Mesh);
			TreeScales.Add(Spec->Scale);
		}
	}
	FRandomStream ModelRandom(4321); // separate stream, so the trees' positions never change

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
					bCrowded |= FVector2D::Distance(Other, Spot) < 320.f;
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
				Tree.Location = FVector(Spot.X, Spot.Y * Mirror, 0.f);
				Tree.Location.Z = GetGroundHeight(Tree.Location);
				Tree.Height = Random.FRandRange(440.f, 600.f);
				Tree.Radius = Tree.Height * 0.25f;
				Tree.Trunk = AddCylinder(Tree.Location, 45.f, Tree.Height * 0.35f, FLinearColor(0.20f, 0.16f, 0.13f));
				if (TreeMeshes.Num() > 0)
				{
					// A real spruce, sized to the tree's height and stood on the ground.
					const int32 Pick = ModelRandom.RandRange(0, TreeMeshes.Num() - 1);
					UStaticMesh* TreeMesh = TreeMeshes[Pick];
					const FBoxSphereBounds Bounds = TreeMesh->GetBounds();
					const float MeshHeight = FMath::Max(Bounds.BoxExtent.Z * 2.f, 1.f);
					const float Scale = Tree.Height / MeshHeight * TreeScales[Pick] * ModelRandom.FRandRange(0.9f, 1.2f);
					UStaticMeshComponent* TreeModel = NewObject<UStaticMeshComponent>(this);
					TreeModel->SetMobility(EComponentMobility::Movable);
					TreeModel->SetupAttachment(Root);
					TreeModel->SetStaticMesh(TreeMesh);
					TreeModel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					TreeModel->SetCanEverAffectNavigation(false);
					TreeModel->SetRelativeLocation(Tree.Location - FVector(0.f, 0.f, (Bounds.Origin.Z - Bounds.BoxExtent.Z) * Scale));
					TreeModel->SetRelativeRotation(FRotator(0.f, ModelRandom.FRandRange(0.f, 360.f), 0.f));
					TreeModel->SetRelativeScale3D(FVector(Scale));
					TreeModel->RegisterComponent();
					Tree.Model = TreeModel;
				}
				else
				{
					Tree.Crown = AddShape(ConeMesh, Tree.Location + FVector(0.f, 0.f, Tree.Height * 0.25f + Tree.Height * 0.375f),
						FVector(Tree.Radius * 2.f, Tree.Radius * 2.f, Tree.Height * 0.75f), FLinearColor(0.10f, 0.22f, 0.13f));
				}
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


float AGridfallArena::GetRiverAmount(const FVector2D& Point) const
{
	const float Across = FMath::Abs(static_cast<float>(Point.Y) - RiverCenterY(static_cast<float>(Point.X)));
	return 1.f - FMath::SmoothStep(RiverHalfWidth, RiverHalfWidth + RiverBankWidth, Across);
}

float AGridfallArena::GetMudAmount(const FVector2D& Point) const
{
	float Mud = 0.f;
	for (const FVector& Patch : MudPatches)
	{
		const float Distance = static_cast<float>(FVector2D::Distance(Point, FVector2D(Patch.X, Patch.Y)));
		// Ragged edges so it doesn't look like a circle.
		const float Edge = static_cast<float>(Patch.Z) * (1.f + 0.3f * FMath::PerlinNoise2D(Point * 0.004f + FVector2D(Patch.X, Patch.Y) * 0.001f));
		Mud = FMath::Max(Mud, 1.f - FMath::SmoothStep(Edge * 0.75f, Edge, Distance));
	}
	return Mud;
}

float AGridfallArena::GetMoveSpeedMultiplier(const FVector& Location) const
{
	const FVector2D Point(Location.X, Location.Y);
	float Multiplier = 1.f;
	if (GetRiverAmount(Point) > 0.5f)
	{
		Multiplier = FMath::Min(Multiplier, GridfallContent::GetRule(TEXT("RiverMoveSpeed"), 0.5f));
	}
	if (GetMudAmount(Point) > 0.5f)
	{
		Multiplier = FMath::Min(Multiplier, GridfallContent::GetRule(TEXT("MudMoveSpeed"), 0.6f));
	}
	return FMath::Clamp(Multiplier, 0.05f, 1.f);
}

float AGridfallArena::GetGroundHeight(const FVector& Location) const
{
	const FVector2D Point(Location.X, Location.Y);
	float Height = 0.f;
	for (const FGridfallHill& Hill : Hills)
	{
		const float Distance = FVector2D::Distance(Point, Hill.Center);
		if (Distance < Hill.Radius)
		{
			// A mesa: a flat top over the inner half, then steep rocky sides.
			const float Fraction = Distance / Hill.Radius;
			Height = FMath::Max(Height, Hill.Height * (1.f - FMath::SmoothStep(0.5f, 1.f, Fraction)));
		}
	}
	// The river cuts a shallow channel (through dunes and mesa edges alike), inside the map only.
	const float River = GetRiverAmount(Point) * (1.f - FMath::SmoothStep(static_cast<float>(MapSize.X) * 0.5f - 800.f, static_cast<float>(MapSize.X) * 0.5f, static_cast<float>(FMath::Abs(Point.X))));
	const float Ground = Height + GetDuneHeight(Point) + GetMountainHeight(Point);
	return FMath::Lerp(Ground, -RiverDepth, River);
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
		const bool bHasModel = Trees[Index].Model.IsValid();
		if (UStaticMeshComponent* Crown = Trees[Index].Crown.Get())
		{
			Crown->SetVisibility(bStanding);
		}
		if (UStaticMeshComponent* TreeModel = Trees[Index].Model.Get())
		{
			TreeModel->SetVisibility(bStanding);
		}
		if (UStaticMeshComponent* Trunk = Trees[Index].Trunk.Get())
		{
			// The real model has its own trunk; the cylinder only shows as the stump.
			Trunk->SetVisibility(!bStanding || !bHasModel);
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

bool AGridfallArena::IsOpenGround(const FVector2D& Point, float Margin) const
{
	if (FMath::Abs(Point.X) > MapSize.X * 0.5f - 100.f || FMath::Abs(Point.Y) > MapSize.Y * 0.5f - 100.f)
	{
		return false;
	}
	// Bases (and a little in front of them).
	const float FloorFront = MapSize.Y * 0.5f - BuildAreaInsetFromEdge - BuildAreaSize.Y * 0.5f - 300.f;
	if (FMath::Abs(Point.Y) > FloorFront - Margin)
	{
		return false;
	}
	for (const float LaneX : LaneCenters)
	{
		if (FMath::Abs(Point.X - LaneX) < LaneWidth * 0.5f + Margin)
		{
			return false;
		}
	}
	return GetRiverAmount(Point) < 0.05f && GetMudAmount(Point) < 0.3f;
}

UMaterialInstanceDynamic* AGridfallArena::MakeGroundMaterial(const TCHAR* Kind, const FLinearColor& Tint)
{
	static TWeakObjectPtr<UMaterialInterface> GroundBase;
	if (!GroundBase.IsValid())
	{
		GroundBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gridfall/Generated/M_GridfallGround.M_GridfallGround"),
			nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	const TArray<const FGridfallEnvironmentSpec*> Specs = GridfallContent::GetEnvironment(Kind);
	if (!GroundBase.IsValid() || Specs.Num() == 0)
	{
		return nullptr;
	}
	UTexture* Albedo = Cast<UTexture>(Specs[0]->Asset.TryLoad());
	if (!Albedo)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(GroundBase.Get(), this);
	Material->SetTextureParameterValue(TEXT("Albedo"), Albedo);
	if (UTexture* Normal = Cast<UTexture>(Specs[0]->Normal.TryLoad()))
	{
		Material->SetTextureParameterValue(TEXT("Normal"), Normal);
	}
	Material->SetScalarParameterValue(TEXT("TileSize"), FMath::Max(Specs[0]->Scale, 50.f));
	Material->SetVectorParameterValue(TEXT("Tint"), Tint * Specs[0]->Tint);
	return Material;
}

void AGridfallArena::ApplyGround(UStaticMeshComponent* Shape, const TCHAR* Kind, const FLinearColor& Tint)
{
	if (Shape)
	{
		if (UMaterialInstanceDynamic* Material = MakeGroundMaterial(Kind, Tint))
		{
			Shape->SetMaterial(0, Material);
		}
	}
}

void AGridfallArena::ScatterMesh(const FGridfallEnvironmentSpec& Spec, FRandomStream& Random, bool bCastShadows,
	TFunctionRef<bool(FRandomStream&, FVector2D&)> Pick)
{
	UStaticMesh* Mesh = Cast<UStaticMesh>(Spec.Asset.TryLoad());
	if (!Mesh || Spec.Count <= 0)
	{
		return;
	}

	// Height column: size the mesh to that many units tall, whatever scale its pack used.
	float BaseScale = Spec.Scale;
	if (Spec.Height > 0.f)
	{
		const float MeshHeight = FMath::Max(Mesh->GetBounds().BoxExtent.Z * 2.f, 1.f);
		BaseScale = Spec.Height / MeshHeight;
	}

	TArray<FTransform> Instances;
	Instances.Reserve(Spec.Count);
	for (int32 Try = 0; Try < Spec.Count * 4 && Instances.Num() < Spec.Count; ++Try)
	{
		FVector2D Spot;
		if (!Pick(Random, Spot))
		{
			continue;
		}
		const FVector Location(Spot.X, Spot.Y, GetGroundHeight(FVector(Spot.X, Spot.Y, 0.f)));
		const FRotator Rotation(0.f, Random.FRandRange(0.f, 360.f), 0.f);
		Instances.Add(FTransform(Rotation, Location, FVector(BaseScale * Random.FRandRange(0.7f, 1.3f))));
	}
	if (Instances.Num() == 0)
	{
		return;
	}

	UHierarchicalInstancedStaticMeshComponent* Scatter = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
	Scatter->SetMobility(EComponentMobility::Movable);
	Scatter->SetupAttachment(Root);
	Scatter->SetStaticMesh(Mesh);
	Scatter->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Scatter->SetCanEverAffectNavigation(false);
	Scatter->SetCastShadow(bCastShadows);
	Scatter->RegisterComponent();
	Scatter->AddInstances(Instances, false);
	ScatterComponents.Add(Scatter);
}

void AGridfallArena::BuildScatter()
{
	// Looks only, so it doesn't need to match between machines; a fixed seed keeps it tidy anyway.
	FRandomStream Random(5678);
	const FVector2D Half = MapSize * 0.5f;

	auto Anywhere = [this, Half](FRandomStream& Rand, FVector2D& Out)
	{
		Out = FVector2D(Rand.FRandRange(-Half.X, Half.X), Rand.FRandRange(-Half.Y, Half.Y));
		return IsOpenGround(Out, 150.f);
	};

	// Grass and low plants everywhere off the lanes.
	for (const TCHAR* Kind : { TEXT("Grass"), TEXT("Plant") })
	{
		for (const FGridfallEnvironmentSpec* Spec : GridfallContent::GetEnvironment(Kind))
		{
			ScatterMesh(*Spec, Random, false, Anywhere);
		}
	}

	// Wildflowers in patches.
	TArray<FVector2D> Patches;
	for (int32 Index = 0; Index < 60; ++Index)
	{
		FVector2D Spot;
		if (Anywhere(Random, Spot))
		{
			Patches.Add(Spot);
		}
	}
	for (const FGridfallEnvironmentSpec* Spec : GridfallContent::GetEnvironment(TEXT("Flower")))
	{
		ScatterMesh(*Spec, Random, false, [this, &Patches](FRandomStream& Rand, FVector2D& Out)
		{
			if (Patches.Num() == 0)
			{
				return false;
			}
			const FVector2D Center = Patches[Rand.RandRange(0, Patches.Num() - 1)];
			Out = Center + FVector2D(Rand.FRandRange(-1.f, 1.f), Rand.FRandRange(-1.f, 1.f)) * 450.f;
			return IsOpenGround(Out, 150.f);
		});
	}

	// Rocks: half on the rims of hills, half in the rough ground between lanes.
	for (const FGridfallEnvironmentSpec* Spec : GridfallContent::GetEnvironment(TEXT("Rock")))
	{
		ScatterMesh(*Spec, Random, true, [this, &Anywhere](FRandomStream& Rand, FVector2D& Out)
		{
			if (Hills.Num() > 0 && Rand.FRand() < 0.5f)
			{
				const FGridfallHill& Hill = Hills[Rand.RandRange(0, Hills.Num() - 1)];
				const float Angle = Rand.FRandRange(0.f, 2.f * PI);
				Out = Hill.Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Hill.Radius * Rand.FRandRange(0.5f, 1.1f);
				return IsOpenGround(Out, 300.f);
			}
			return Anywhere(Rand, Out) && IsOpenGround(Out, 300.f);
		});
	}

	// Stones and pebbles along both edges of each lane.
	const float LaneLength = MapSize.Y - (BuildAreaInsetFromEdge - BuildAreaSize.Y * 0.5f) * 2.f;
	for (const FGridfallEnvironmentSpec* Spec : GridfallContent::GetEnvironment(TEXT("LaneStone")))
	{
		ScatterMesh(*Spec, Random, true, [LaneLength](FRandomStream& Rand, FVector2D& Out)
		{
			const float LaneX = LaneCenters[Rand.RandRange(0, 2)];
			const float EdgeSide = Rand.FRand() < 0.5f ? -1.f : 1.f;
			Out = FVector2D(LaneX + EdgeSide * (LaneWidth * 0.5f + Rand.FRandRange(-120.f, 260.f)), Rand.FRandRange(-LaneLength * 0.5f, LaneLength * 0.5f));
			return true;
		});
	}

	// A few shrubs and rocks inside the lanes, kept off the middle so the fighting stays readable.
	for (const FGridfallEnvironmentSpec* Spec : GridfallContent::GetEnvironment(TEXT("LaneShrub")))
	{
		ScatterMesh(*Spec, Random, true, [LaneLength](FRandomStream& Rand, FVector2D& Out)
		{
			const float LaneX = LaneCenters[Rand.RandRange(0, 2)];
			const float Side = Rand.FRand() < 0.5f ? -1.f : 1.f;
			Out = FVector2D(LaneX + Side * Rand.FRandRange(LaneWidth * 0.2f, LaneWidth * 0.48f), Rand.FRandRange(-LaneLength * 0.5f, LaneLength * 0.5f));
			return true;
		});
	}

	BuildLaneRoads(LaneLength);

	// Trees and boulders on the ridges and mountains all around the outside of the map.
	for (const TCHAR* Kind : { TEXT("BorderTree"), TEXT("MountainRock") })
	for (const FGridfallEnvironmentSpec* Spec : GridfallContent::GetEnvironment(Kind))
	{
		ScatterMesh(*Spec, Random, true, [Half](FRandomStream& Rand, FVector2D& Out)
		{
			const float Depth = Rand.FRandRange(300.f, 6000.f);
			switch (Rand.RandRange(0, 3))
			{
			case 0:  Out = FVector2D(-Half.X - Depth, Rand.FRandRange(-Half.Y - 6000.f, Half.Y + 6000.f)); break;
			case 1:  Out = FVector2D(Half.X + Depth, Rand.FRandRange(-Half.Y - 6000.f, Half.Y + 6000.f)); break;
			case 2:  Out = FVector2D(Rand.FRandRange(-Half.X, Half.X), -Half.Y - Depth); break;
			default: Out = FVector2D(Rand.FRandRange(-Half.X, Half.X), Half.Y + Depth); break;
			}
			return true;
		});
	}
}

void AGridfallArena::BuildLaneRoads(float LaneLength)
{
	// An old, broken road down the middle of each lane: pieces laid end to end with gaps,
	// a little crooked. Height column = road width in units.
	TArray<UStaticMesh*> Meshes;
	TArray<float> Widths;
	for (const FGridfallEnvironmentSpec* Spec : GridfallContent::GetEnvironment(TEXT("LaneRoad")))
	{
		if (UStaticMesh* Mesh = Cast<UStaticMesh>(Spec->Asset.TryLoad()))
		{
			Meshes.Add(Mesh);
			Widths.Add(Spec->Height > 0.f ? Spec->Height : 1200.f);
		}
	}
	if (Meshes.Num() == 0)
	{
		return;
	}

	FRandomStream Random(9012);
	TArray<TArray<FTransform>> Instances;
	Instances.SetNum(Meshes.Num());
	for (const float LaneX : LaneCenters)
	{
		float Y = -LaneLength * 0.5f;
		while (Y < LaneLength * 0.5f)
		{
			const int32 Pick = Random.RandRange(0, Meshes.Num() - 1);
			// The road's stripes run along the mesh's X axis; turn it so X points down the lane (world Y).
			const FVector Extent = Meshes[Pick]->GetBounds().BoxExtent;
			const float Scale = Widths[Pick] / FMath::Max(static_cast<float>(Extent.Y) * 2.f, 1.f);
			const float PieceLength = FMath::Max(static_cast<float>(Extent.X) * 2.f * Scale, 200.f);
			if (Random.FRand() < 0.7f)
			{
				const FVector2D Spot(LaneX + Random.FRandRange(-60.f, 60.f), Y + PieceLength * 0.5f);
				const FVector Location(Spot.X, Spot.Y, GetGroundHeight(FVector(Spot.X, Spot.Y, 0.f)) + 3.f);
				const float Yaw = 90.f + Random.FRandRange(-3.f, 3.f) + (Random.FRand() < 0.5f ? 180.f : 0.f);
				Instances[Pick].Add(FTransform(FRotator(0.f, Yaw, 0.f), Location, FVector(Scale)));
			}
			Y += PieceLength + (Random.FRand() < 0.35f ? Random.FRandRange(150.f, 900.f) : 0.f);
		}
	}

	for (int32 Index = 0; Index < Meshes.Num(); ++Index)
	{
		if (Instances[Index].Num() == 0)
		{
			continue;
		}
		// Plain components, not instanced: pack road materials often aren't set up for instancing
		// (Unreal then draws them with its grey default material).
		for (const FTransform& Piece : Instances[Index])
		{
			UStaticMeshComponent* Road = NewObject<UStaticMeshComponent>(this);
			Road->SetMobility(EComponentMobility::Movable);
			Road->SetupAttachment(Root);
			Road->SetStaticMesh(Meshes[Index]);
			Road->SetRelativeTransform(Piece);
			Road->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Road->SetCanEverAffectNavigation(false);
			Road->SetCastShadow(false);
			Road->RegisterComponent();
		}
	}
}

void AGridfallArena::BuildBase(EGridfallTeam Team)
{
	const FLinearColor Color = GridfallTeams::GetTeamColor(Team);

	// The base floor itself is painted onto the terrain. Build areas are raised pads with glowing team edges.
	UMaterialInterface* Surface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gridfall/Generated/M_GridfallSurface.M_GridfallSurface"),
		nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInstanceDynamic* EdgeGlow = nullptr;
	if (Surface)
	{
		EdgeGlow = UMaterialInstanceDynamic::Create(Surface, this);
		EdgeGlow->SetVectorParameterValue(TEXT("Color"), Color * 0.2f);
		EdgeGlow->SetVectorParameterValue(TEXT("Emissive"), Color);
		EdgeGlow->SetScalarParameterValue(TEXT("EmissiveStrength"), 8.f);
		EdgeGlow->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		EdgeGlow->SetScalarParameterValue(TEXT("Roughness"), 0.5f);
	}

	// One build area per lane. A building's units fight in the lane in front of it.
	constexpr float EdgeWidth = 40.f;
	constexpr float EdgeHeight = 6.f;
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		const FBox2D Area = GetBuildArea(Team, Slot);
		const FVector2D AreaCenter = Area.GetCenter();
		const FVector2D AreaSize = Area.GetSize();
		ApplyGround(AddBox(FVector(AreaCenter.X, AreaCenter.Y, 0.f), FVector(AreaSize.X, AreaSize.Y, BuildHeight), Color * 0.6f),
			TEXT("Pad"), FMath::Lerp(FLinearColor::White, Color, 0.12f));

		// Four light strips around the rim.
		const FVector Top(AreaCenter.X, AreaCenter.Y, BuildHeight);
		const FVector Strips[4][2] =
		{
			{ Top + FVector(0.f, -AreaSize.Y * 0.5f + EdgeWidth * 0.5f, 0.f), FVector(AreaSize.X, EdgeWidth, EdgeHeight) },
			{ Top + FVector(0.f,  AreaSize.Y * 0.5f - EdgeWidth * 0.5f, 0.f), FVector(AreaSize.X, EdgeWidth, EdgeHeight) },
			{ Top + FVector(-AreaSize.X * 0.5f + EdgeWidth * 0.5f, 0.f, 0.f), FVector(EdgeWidth, AreaSize.Y, EdgeHeight) },
			{ Top + FVector( AreaSize.X * 0.5f - EdgeWidth * 0.5f, 0.f, 0.f), FVector(EdgeWidth, AreaSize.Y, EdgeHeight) },
		};
		for (const auto& Strip : Strips)
		{
			UStaticMeshComponent* Edge = AddBox(Strip[0], Strip[1], Color);
			if (Edge && EdgeGlow)
			{
				Edge->SetMaterial(0, EdgeGlow);
			}
			if (Edge)
			{
				Edge->SetCastShadow(false);
			}
		}
	}
}

FName AGridfallArena::GetWeatherAt(const FVector& Location) const
{
	if (FMath::Abs(Location.Y) > WeatherHalfLength)
	{
		return NAME_None;
	}
	if (FMath::Abs(Location.X - LaneCenters[0]) <= LaneWidth * 0.5f)
	{
		return TEXT("Fog");
	}
	if (FMath::Abs(Location.X - LaneCenters[2]) <= LaneWidth * 0.5f)
	{
		return TEXT("AcidRain");
	}
	return NAME_None;
}

bool AGridfallArena::GetWeatherZone(int32 Index, FBox2D& OutArea, FName& OutWeather) const
{
	if (Index < 0 || Index > 1)
	{
		return false;
	}
	const float CenterX = LaneCenters[Index == 0 ? 0 : 2];
	OutArea = FBox2D(FVector2D(CenterX - LaneWidth * 0.5f, -WeatherHalfLength), FVector2D(CenterX + LaneWidth * 0.5f, WeatherHalfLength));
	OutWeather = Index == 0 ? FName(TEXT("Fog")) : FName(TEXT("AcidRain"));
	return true;
}

FVector AGridfallArena::GetBaseCenter(EGridfallTeam Team) const
{
	// Team A is at the south end (bottom of the screen), Team B at the north end.
	const float CoreY = MapSize.Y * 0.5f - CoreInsetFromEdge;
	return FVector(0.f, Team == EGridfallTeam::A ? CoreY : -CoreY, 0.f);
}

FBox2D AGridfallArena::GetBuildArea(EGridfallTeam Team, int32 Slot) const
{
	const float AreaY = MapSize.Y * 0.5f - BuildAreaInsetFromEdge;
	const FVector2D Center(GetLaneX(Slot), Team == EGridfallTeam::A ? AreaY : -AreaY);
	return FBox2D(Center - BuildAreaSize * 0.5f, Center + BuildAreaSize * 0.5f);
}

bool AGridfallArena::IsInBuildArea(EGridfallTeam Team, const FVector& Location) const
{
	const FVector2D Point(Location.X, Location.Y);
	for (int32 Slot = 0; Slot < 3; ++Slot)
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
	const FBox2D Area = GetBuildArea(Team, FMath::RandRange(0, 2)).ExpandBy(-BuildAreaMargin - 100.f);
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

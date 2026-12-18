#include "Map/GridfallArena.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Core/GridfallContent.h"
#include "Engine/Texture.h"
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
	HeightFog->SetFogDensity(0.0015f);
	HeightFog->SetFogHeightFalloff(0.05f);
	HeightFog->SetFogInscatteringColor(FLinearColor(0.45f, 0.55f, 0.7f));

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

	// Ground, with its top surface at Z = 0, plus a wide skirt under the forest around the map.
	ApplyGround(AddBox(FVector(0.f, 0.f, -110.f), FVector(MapSize.X + 16000.f, MapSize.Y + 16000.f, 100.f), FLinearColor(0.12f, 0.14f, 0.11f)),
		TEXT("Ground"), FLinearColor(0.8f, 0.8f, 0.8f));
	ApplyGround(AddBox(FVector(0.f, 0.f, -100.f), FVector(MapSize.X, MapSize.Y, 100.f), FLinearColor(0.16f, 0.17f, 0.17f)), TEXT("Ground"));

	// Lane floors, so the three lanes read clearly.
	const float LaneLength = MapSize.Y - (BuildAreaInsetFromEdge - BuildAreaSize.Y * 0.5f) * 2.f;
	for (int32 Lane = 0; Lane < 3; ++Lane)
	{
		ApplyGround(AddBox(FVector(LaneCenters[Lane], 0.f, 0.f), FVector(LaneWidth, LaneLength, 2.f), FLinearColor(0.22f, 0.23f, 0.24f)), TEXT("Lane"));
	}

	// Weather over the middle of the side lanes: fog on the left (cold and grey), acid rain on the right (sickly yellow).
	ApplyGround(AddBox(FVector(LaneCenters[0], 0.f, 2.f), FVector(LaneWidth, WeatherHalfLength * 2.f, 2.f), FLinearColor(0.27f, 0.28f, 0.31f)),
		TEXT("Lane"), FLinearColor(0.75f, 0.82f, 0.95f));
	ApplyGround(AddBox(FVector(LaneCenters[2], 0.f, 2.f), FVector(LaneWidth, WeatherHalfLength * 2.f, 2.f), FLinearColor(0.23f, 0.25f, 0.18f)),
		TEXT("Lane"), FLinearColor(0.95f, 1.f, 0.55f));

	// Team bases at the south (Team A) and north (Team B) ends. Cores are spawned by the game mode.
	BuildBase(EGridfallTeam::A);
	BuildBase(EGridfallTeam::B);

	BuildHills();
	BuildTrees();
	BuildScatter();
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

FVector AGridfallArena::GetLaneMarchPoint(EGridfallTeam Team, int32 Lane, const FVector& Location) const
{
	// Team A starts at the bottom (+Y) and marches north (-Y); Team B the other way.
	const float Forward = (Team == EGridfallTeam::A) ? -1.f : 1.f;
	const float EnemyFront = Forward * (MapSize.Y * 0.5f - FrontLineInsetFromEdge);
	if ((EnemyFront - Location.Y) * Forward > 300.f)
	{
		// Walk up the lane, drifting back to its centre line.
		return FVector(GetLaneX(Lane), Location.Y + Forward * 800.f, 0.f);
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
	// Test hills, mirrored north-south so both teams get the same map.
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

			// A sphere squashed into a mound, centred on the ground so only its top half shows.
			ApplyGround(AddShape(SphereMesh, FVector(Hill.Center.X, Hill.Center.Y, 0.f),
				FVector(Hill.Radius * 2.f, Hill.Radius * 2.f, Hill.Height * 2.f), FLinearColor(0.24f, 0.25f, 0.22f)), TEXT("Hill"));
		}
	}
}

void AGridfallArena::BuildTrees()
{
	// Groves: Center X, Center Y, Radius, tree count. Mirrored north-south like the hills.
	const FVector4f Groves[] =
	{
		FVector4f(-3500.f,  800.f, 700.f, 10.f),
		FVector4f( 3500.f,  800.f, 700.f, 10.f),
		FVector4f(-3500.f, 5300.f, 650.f,  9.f),
		FVector4f( 3500.f, 5300.f, 650.f,  9.f),
		FVector4f(-1300.f, 7000.f, 450.f,  5.f),
		FVector4f( 1500.f, 1800.f, 400.f,  4.f),
		FVector4f(-7000.f, 3400.f, 500.f,  6.f),
		FVector4f( 7000.f, 3400.f, 500.f,  6.f),
		FVector4f(-9900.f, 5600.f, 550.f,  6.f),
		FVector4f( 9900.f, 5600.f, 550.f,  6.f),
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
	return true;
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
	Material->SetVectorParameterValue(TEXT("Tint"), Tint);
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
		Instances.Add(FTransform(Rotation, Location, FVector(Spec.Scale * Random.FRandRange(0.7f, 1.3f))));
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

	// A forest all around the outside of the map.
	for (const FGridfallEnvironmentSpec* Spec : GridfallContent::GetEnvironment(TEXT("BorderTree")))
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

void AGridfallArena::BuildBase(EGridfallTeam Team)
{
	const FLinearColor Color = GridfallTeams::GetTeamColor(Team);
	const float Side = (Team == EGridfallTeam::A) ? 1.f : -1.f;
	const float FloorFront = MapSize.Y * 0.5f - BuildAreaInsetFromEdge - BuildAreaSize.Y * 0.5f - 300.f;
	const float FloorDepth = MapSize.Y * 0.5f - FloorFront;

	// Base floor across the whole width.
	ApplyGround(AddBox(FVector(0.f, Side * (FloorFront + FloorDepth * 0.5f), 0.f), FVector(MapSize.X - 400.f, FloorDepth, 20.f), Color * 0.3f),
		TEXT("Base"), FMath::Lerp(FLinearColor::White, Color, 0.15f));

	// One build area per lane. A building's units fight in the lane in front of it.
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		const FBox2D Area = GetBuildArea(Team, Slot);
		const FVector2D AreaCenter = Area.GetCenter();
		const FVector2D AreaSize = Area.GetSize();
		ApplyGround(AddBox(FVector(AreaCenter.X, AreaCenter.Y, 20.f), FVector(AreaSize.X, AreaSize.Y, BuildHeight - 20.f), Color * 0.6f),
			TEXT("Base"), FMath::Lerp(FLinearColor::White, Color, 0.55f));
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

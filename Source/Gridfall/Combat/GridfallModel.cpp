#include "Combat/GridfallModel.h"

namespace
{
	using EMat = EGridfallPartMaterial;
	using EAnim = EGridfallPartAnim;

	/** Small helper for writing models compactly. */
	struct FModelBuilder
	{
		FGridfallModel Model;

		int32 AddShape(EGridfallPartShape Shape, EMat Material, const FVector& Center, const FVector& Size, int32 Parent, const FRotator& Rotation)
		{
			FGridfallPart Part;
			Part.Shape = Shape;
			Part.Material = Material;
			Part.Location = Center;
			Part.Size = Size;
			Part.Parent = Parent;
			Part.Rotation = Rotation;
			return Model.Parts.Add(Part);
		}

		int32 Box(EMat Material, const FVector& Center, const FVector& Size, int32 Parent = INDEX_NONE, const FRotator& Rotation = FRotator::ZeroRotator)
		{
			return AddShape(EGridfallPartShape::Cube, Material, Center, Size, Parent, Rotation);
		}

		int32 Cyl(EMat Material, const FVector& Center, const FVector& Size, int32 Parent = INDEX_NONE, const FRotator& Rotation = FRotator::ZeroRotator)
		{
			return AddShape(EGridfallPartShape::Cylinder, Material, Center, Size, Parent, Rotation);
		}

		int32 Ball(EMat Material, const FVector& Center, const FVector& Size, int32 Parent = INDEX_NONE)
		{
			return AddShape(EGridfallPartShape::Sphere, Material, Center, Size, Parent, FRotator::ZeroRotator);
		}

		/** A plate that breaks off as armor is lost. */
		int32 Plate(const FVector& Center, const FVector& Size, int32 Parent = INDEX_NONE, const FRotator& Rotation = FRotator::ZeroRotator)
		{
			const int32 Index = Box(EMat::Armor, Center, Size, Parent, Rotation);
			Model.Parts[Index].bArmorPlate = true;
			return Index;
		}

		int32 Joint(EAnim Anim, const FVector& Pivot, int32 Parent = INDEX_NONE, float Rate = 0.f)
		{
			FGridfallPart Part;
			Part.Shape = EGridfallPartShape::None;
			Part.Anim = Anim;
			Part.Location = Pivot;
			Part.Parent = Parent;
			Part.Rate = Rate;
			return Model.Parts.Add(Part);
		}
	};

	FVector Polar(float Radius, float AngleDegrees, float Z)
	{
		const float Radians = FMath::DegreesToRadians(AngleDegrees);
		return FVector(FMath::Cos(Radians) * Radius, FMath::Sin(Radians) * Radius, Z);
	}

	// ------------------------------------------------------------------
	// Units
	// ------------------------------------------------------------------

	/** Trooper: light two-legged walker with a rifle at the hip. */
	FGridfallModel MakeTrooper()
	{
		FModelBuilder B;
		B.Model.StrideLength = 110.f;

		for (const float Side : { -1.f, 1.f })
		{
			const int32 Hip = B.Joint(Side < 0.f ? EAnim::LegLeft : EAnim::LegRight, FVector(0.f, 15.f * Side, 62.f), INDEX_NONE, 30.f);
			B.Box(EMat::Dark, FVector(0.f, 0.f, -28.f), FVector(16.f, 13.f, 58.f), Hip);
			B.Box(EMat::Hull, FVector(2.f, 0.f, -30.f), FVector(14.f, 15.f, 14.f), Hip);  // knee
			B.Box(EMat::Hull, FVector(5.f, 0.f, -58.f), FVector(28.f, 18.f, 8.f), Hip);   // foot
		}

		B.Box(EMat::Dark, FVector(0.f, 0.f, 66.f), FVector(24.f, 40.f, 14.f));   // pelvis
		B.Box(EMat::Hull, FVector(0.f, 0.f, 92.f), FVector(32.f, 44.f, 38.f));   // torso
		B.Box(EMat::Hull, FVector(3.f, 0.f, 121.f), FVector(22.f, 22.f, 18.f));  // head
		B.Box(EMat::Glow, FVector(14.5f, 0.f, 123.f), FVector(3.f, 17.f, 5.f));  // visor
		B.Box(EMat::Dark, FVector(-21.f, 0.f, 96.f), FVector(12.f, 30.f, 28.f)); // power pack
		B.Box(EMat::Glow, FVector(-27.5f, 0.f, 98.f), FVector(2.f, 18.f, 4.f));

		B.Plate(FVector(18.f, 0.f, 94.f), FVector(6.f, 38.f, 28.f));            // chest
		B.Plate(FVector(0.f, -29.f, 112.f), FVector(24.f, 16.f, 9.f));          // shoulders
		B.Plate(FVector(0.f, 29.f, 112.f), FVector(24.f, 16.f, 9.f));

		// Left arm swings; right arm holds the rifle steady.
		const int32 LeftArm = B.Joint(EAnim::ArmLeft, FVector(0.f, -29.f, 106.f), INDEX_NONE, 20.f);
		B.Box(EMat::Hull, FVector(0.f, 0.f, -17.f), FVector(11.f, 11.f, 34.f), LeftArm);
		B.Box(EMat::Hull, FVector(0.f, 29.f, 89.f), FVector(11.f, 11.f, 34.f));

		const int32 Rifle = B.Joint(EAnim::Recoil, FVector(8.f, 29.f, 78.f), INDEX_NONE, 7.f);
		B.Box(EMat::Dark, FVector(18.f, 0.f, 0.f), FVector(46.f, 7.f, 10.f), Rifle);
		B.Box(EMat::Glow, FVector(18.f, 0.f, 6.f), FVector(30.f, 2.f, 2.f), Rifle);
		B.Box(EMat::Dark, FVector(4.f, 0.f, -8.f), FVector(6.f, 5.f, 10.f), Rifle);
		return B.Model;
	}

	/** Bruiser: hulking armored mech with big fists. */
	FGridfallModel MakeBruiser()
	{
		FModelBuilder B;
		B.Model.StrideLength = 150.f;

		for (const float Side : { -1.f, 1.f })
		{
			const int32 Hip = B.Joint(Side < 0.f ? EAnim::LegLeft : EAnim::LegRight, FVector(0.f, 32.f * Side, 66.f), INDEX_NONE, 22.f);
			B.Box(EMat::Dark, FVector(0.f, 0.f, -30.f), FVector(32.f, 30.f, 60.f), Hip);
			B.Box(EMat::Hull, FVector(4.f, 0.f, -32.f), FVector(30.f, 34.f, 20.f), Hip);  // knee guard
			B.Box(EMat::Hull, FVector(8.f, 0.f, -60.f), FVector(52.f, 40.f, 12.f), Hip);  // foot
		}

		B.Box(EMat::Dark, FVector(0.f, 0.f, 72.f), FVector(50.f, 70.f, 20.f));     // pelvis
		B.Box(EMat::Hull, FVector(4.f, 0.f, 112.f), FVector(84.f, 100.f, 66.f));   // torso
		B.Box(EMat::Dark, FVector(38.f, 0.f, 140.f), FVector(28.f, 34.f, 22.f));   // head
		B.Box(EMat::Glow, FVector(52.5f, 0.f, 142.f), FVector(3.f, 26.f, 6.f));    // visor
		B.Box(EMat::Dark, FVector(-44.f, 0.f, 112.f), FVector(12.f, 70.f, 44.f));  // reactor
		B.Box(EMat::Glow, FVector(-50.5f, 0.f, 118.f), FVector(2.f, 56.f, 6.f));
		B.Box(EMat::Glow, FVector(-50.5f, 0.f, 104.f), FVector(2.f, 56.f, 6.f));

		B.Plate(FVector(50.f, 0.f, 110.f), FVector(12.f, 90.f, 50.f));             // front
		B.Plate(FVector(0.f, 0.f, 150.f), FVector(70.f, 90.f, 10.f));              // top

		for (const float Side : { -1.f, 1.f })
		{
			const int32 Shoulder = B.Joint(Side < 0.f ? EAnim::FistLeft : EAnim::FistRight, FVector(0.f, 62.f * Side, 128.f), INDEX_NONE, 18.f);
			B.Plate(FVector(0.f, 8.f * Side, 12.f), FVector(48.f, 30.f, 24.f), Shoulder);   // shoulder pad
			B.Box(EMat::Hull, FVector(0.f, 0.f, -30.f), FVector(28.f, 28.f, 52.f), Shoulder); // arm
			B.Box(EMat::Dark, FVector(4.f, 0.f, -66.f), FVector(42.f, 40.f, 34.f), Shoulder); // fist
			B.Box(EMat::Glow, FVector(25.5f, 0.f, -66.f), FVector(2.f, 30.f, 8.f), Shoulder); // knuckles
		}
		return B.Model;
	}

	/** Wasp Drone: flat quad-rotor flyer with a glowing stinger. */
	FGridfallModel MakeDrone()
	{
		FModelBuilder B;
		B.Model.bHover = true;
		B.Model.BobHeight = 10.f;

		B.Box(EMat::Hull, FVector(0.f, 0.f, 14.f), FVector(52.f, 40.f, 20.f));   // body
		B.Box(EMat::Dark, FVector(32.f, 0.f, 12.f), FVector(16.f, 28.f, 14.f));  // nose
		B.Box(EMat::Glow, FVector(40.5f, 0.f, 13.f), FVector(2.f, 18.f, 5.f));   // eye
		B.Box(EMat::Dark, FVector(-30.f, 0.f, 10.f), FVector(16.f, 20.f, 10.f)); // tail
		B.Ball(EMat::Glow, FVector(0.f, 0.f, 2.f), FVector(16.f));                // stinger
		B.Box(EMat::Dark, FVector(0.f, 0.f, 20.f), FVector(120.f, 7.f, 5.f), INDEX_NONE, FRotator(0.f, 45.f, 0.f));
		B.Box(EMat::Dark, FVector(0.f, 0.f, 20.f), FVector(120.f, 7.f, 5.f), INDEX_NONE, FRotator(0.f, -45.f, 0.f));

		int32 Index = 0;
		for (const float X : { -40.f, 40.f })
		{
			for (const float Y : { -40.f, 40.f })
			{
				B.Cyl(EMat::Glow, FVector(X, Y, 24.f), FVector(8.f, 8.f, 6.f));
				const int32 Rotor = B.Joint(EAnim::Spin, FVector(X, Y, 28.f), INDEX_NONE, (Index++ % 2 == 0) ? 1100.f : -1100.f);
				B.Box(EMat::Dark, FVector::ZeroVector, FVector(48.f, 5.f, 2.f), Rotor);
				B.Box(EMat::Dark, FVector::ZeroVector, FVector(48.f, 5.f, 2.f), Rotor, FRotator(0.f, 90.f, 0.f));
			}
		}
		return B.Model;
	}

	/** Wheels: low four-wheeled scout buggy with a sensor mast and a small blaster turret. */
	FGridfallModel MakeBuggy()
	{
		FModelBuilder B;

		for (const float X : { -36.f, 36.f })
		{
			for (const float Y : { -33.f, 33.f })
			{
				B.Cyl(EMat::Dark, FVector(X, Y, 17.f), FVector(34.f, 34.f, 12.f), INDEX_NONE, FRotator(0.f, 0.f, 90.f)); // wheel
				B.Cyl(EMat::Hull, FVector(X, Y * 1.2f, 17.f), FVector(14.f, 14.f, 2.f), INDEX_NONE, FRotator(0.f, 0.f, 90.f)); // hub
			}
		}
		B.Box(EMat::Hull, FVector(0.f, 0.f, 32.f), FVector(104.f, 54.f, 18.f));    // chassis
		B.Box(EMat::Dark, FVector(46.f, 0.f, 28.f), FVector(16.f, 50.f, 12.f));    // front bumper
		B.Box(EMat::Glow, FVector(54.5f, 0.f, 33.f), FVector(2.f, 38.f, 4.f));     // headlights
		B.Plate(FVector(14.f, 0.f, 45.f), FVector(48.f, 46.f, 8.f));               // hood plate
		B.Box(EMat::Dark, FVector(-18.f, 0.f, 52.f), FVector(34.f, 40.f, 18.f));   // cab
		B.Box(EMat::Glow, FVector(-1.f, 0.f, 55.f), FVector(2.f, 30.f, 6.f));      // windshield
		B.Cyl(EMat::Dark, FVector(-40.f, 14.f, 78.f), FVector(4.f, 4.f, 50.f));    // sensor mast
		B.Ball(EMat::Glow, FVector(-40.f, 14.f, 105.f), FVector(12.f));            // sensor

		const int32 Turret = B.Joint(EAnim::Turret, FVector(-18.f, 0.f, 62.f));
		B.Box(EMat::Hull, FVector(0.f, 0.f, 4.f), FVector(18.f, 16.f, 10.f), Turret);
		B.Box(EMat::Dark, FVector(22.f, 0.f, 5.f), FVector(32.f, 5.f, 5.f), Turret); // blaster barrel
		return B.Model;
	}

	/** Wheels on both sides of a vehicle body. */
	void AddWheels(FModelBuilder& B, const TArray<float>& Xs, float HalfWidth, float Diameter)
	{
		for (const float X : Xs)
		{
			for (const float Side : { -1.f, 1.f })
			{
				B.Cyl(EMat::Dark, FVector(X, HalfWidth * Side, Diameter * 0.5f), FVector(Diameter, Diameter, 16.f), INDEX_NONE, FRotator(0.f, 0.f, 90.f));
				B.Cyl(EMat::Hull, FVector(X, (HalfWidth + 9.f) * Side, Diameter * 0.5f), FVector(Diameter * 0.4f, Diameter * 0.4f, 2.f), INDEX_NONE, FRotator(0.f, 0.f, 90.f));
			}
		}
	}

	/** Rocket Launcher: two-legged walker carrying a boxy rocket pod on its back. */
	FGridfallModel MakeRocketWalker()
	{
		FModelBuilder B;
		B.Model.StrideLength = 120.f;
		for (const float Side : { -1.f, 1.f })
		{
			const int32 Hip = B.Joint(Side < 0.f ? EAnim::LegLeft : EAnim::LegRight, FVector(0.f, 18.f * Side, 66.f), INDEX_NONE, 26.f);
			B.Box(EMat::Dark, FVector(0.f, 0.f, -30.f), FVector(18.f, 14.f, 62.f), Hip);
			B.Box(EMat::Hull, FVector(6.f, 0.f, -62.f), FVector(30.f, 18.f, 8.f), Hip);
		}
		B.Box(EMat::Hull, FVector(0.f, 0.f, 86.f), FVector(46.f, 50.f, 34.f));   // body
		B.Box(EMat::Glow, FVector(23.5f, 0.f, 92.f), FVector(2.f, 30.f, 5.f));   // visor
		B.Plate(FVector(26.f, 0.f, 80.f), FVector(6.f, 44.f, 20.f));
		const int32 Pod = B.Joint(EAnim::Recoil, FVector(-6.f, 0.f, 124.f), INDEX_NONE, 10.f);
		B.Box(EMat::Hull, FVector(0.f, 0.f, 0.f), FVector(56.f, 54.f, 34.f), Pod, FRotator(15.f, 0.f, 0.f)); // rocket pod
		for (const float Y : { -16.f, 0.f, 16.f })
		{
			for (const float Z : { -8.f, 8.f })
			{
				B.Cyl(EMat::Glow, FVector(29.f, Y, Z), FVector(10.f, 10.f, 3.f), Pod, FRotator(-75.f, 0.f, 0.f)); // tube mouths
			}
		}
		return B.Model;
	}

	/** Assault Truck: fast six-wheeled truck with a rotary laser minigun. */
	FGridfallModel MakeAssaultTruck()
	{
		FModelBuilder B;
		AddWheels(B, { -48.f, 0.f, 48.f }, 52.f, 38.f);
		B.Box(EMat::Hull, FVector(0.f, 0.f, 42.f), FVector(150.f, 92.f, 24.f));   // chassis
		B.Box(EMat::Dark, FVector(44.f, 0.f, 64.f), FVector(52.f, 84.f, 28.f));   // cab
		B.Box(EMat::Glow, FVector(70.5f, 0.f, 68.f), FVector(2.f, 66.f, 8.f));    // windshield
		B.Plate(FVector(-24.f, 0.f, 58.f), FVector(80.f, 86.f, 8.f));             // bed armor
		B.Plate(FVector(74.f, 0.f, 42.f), FVector(8.f, 88.f, 20.f));              // bumper
		const int32 Turret = B.Joint(EAnim::Turret, FVector(-24.f, 0.f, 74.f));
		B.Cyl(EMat::Hull, FVector(0.f, 0.f, 6.f), FVector(40.f, 40.f, 14.f), Turret);
		const int32 Gun = B.Joint(EAnim::Spin, FVector(34.f, 0.f, 16.f), Turret, 0.f);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FVector Offset = FVector(0.f, 0.f, 0.f) + Polar(6.f, Index * 90.f, 0.f);
			B.Box(EMat::Dark, FVector(10.f, Offset.Y, Offset.X), FVector(52.f, 5.f, 5.f), Gun);
		}
		B.Box(EMat::Glow, FVector(37.f, 0.f, 0.f), FVector(3.f, 16.f, 16.f), Gun);
		return B.Model;
	}

	/** Artillery Truck: long truck with a big angled howitzer. */
	FGridfallModel MakeArtilleryTruck()
	{
		FModelBuilder B;
		AddWheels(B, { -56.f, -14.f, 50.f }, 58.f, 40.f);
		B.Box(EMat::Hull, FVector(0.f, 0.f, 44.f), FVector(170.f, 104.f, 24.f));
		B.Box(EMat::Dark, FVector(62.f, 0.f, 68.f), FVector(44.f, 92.f, 30.f));   // cab
		B.Box(EMat::Glow, FVector(84.5f, 0.f, 72.f), FVector(2.f, 70.f, 8.f));
		B.Plate(FVector(62.f, 0.f, 86.f), FVector(40.f, 88.f, 6.f));
		B.Box(EMat::Dark, FVector(-30.f, 0.f, 64.f), FVector(70.f, 80.f, 18.f));  // gun mount
		const int32 Turret = B.Joint(EAnim::Turret, FVector(-30.f, 0.f, 80.f));
		B.Box(EMat::Hull, FVector(0.f, 0.f, 8.f), FVector(50.f, 54.f, 24.f), Turret);
		const int32 Barrel = B.Joint(EAnim::Recoil, FVector(10.f, 0.f, 18.f), Turret, 18.f);
		B.Box(EMat::Dark, FVector(50.f, 0.f, 30.f), FVector(120.f, 14.f, 14.f), Barrel, FRotator(30.f, 0.f, 0.f));
		B.Box(EMat::Glow, FVector(102.f, 0.f, 60.f), FVector(8.f, 18.f, 18.f), Barrel, FRotator(30.f, 0.f, 0.f));
		return B.Model;
	}

	/** Tank: tracked hull, heavy cannon turret and a machine gun. */
	FGridfallModel MakeTank()
	{
		FModelBuilder B;
		for (const float Side : { -1.f, 1.f })
		{
			B.Box(EMat::Dark, FVector(0.f, 70.f * Side, 26.f), FVector(210.f, 36.f, 46.f));   // track
			B.Plate(FVector(0.f, 82.f * Side, 40.f), FVector(180.f, 12.f, 28.f));            // side skirt
		}
		B.Box(EMat::Hull, FVector(0.f, 0.f, 52.f), FVector(200.f, 110.f, 40.f));   // hull
		B.Plate(FVector(96.f, 0.f, 54.f), FVector(16.f, 104.f, 34.f), INDEX_NONE, FRotator(-30.f, 0.f, 0.f)); // glacis
		B.Box(EMat::Glow, FVector(-101.f, 0.f, 56.f), FVector(2.f, 80.f, 8.f));    // engine glow
		const int32 Turret = B.Joint(EAnim::Turret, FVector(-10.f, 0.f, 74.f));
		B.Box(EMat::Hull, FVector(0.f, 0.f, 18.f), FVector(100.f, 86.f, 36.f), Turret);
		B.Plate(FVector(8.f, 0.f, 38.f), FVector(80.f, 80.f, 6.f), Turret);
		B.Box(EMat::Glow, FVector(-30.f, 30.f, 40.f), FVector(10.f, 10.f, 10.f), Turret); // sensor
		const int32 Cannon = B.Joint(EAnim::Recoil, FVector(50.f, 0.f, 18.f), Turret, 16.f);
		B.Cyl(EMat::Dark, FVector(60.f, 0.f, 0.f), FVector(18.f, 18.f, 120.f), Cannon, FRotator(-90.f, 0.f, 0.f));
		B.Cyl(EMat::Hull, FVector(118.f, 0.f, 0.f), FVector(26.f, 26.f, 18.f), Cannon, FRotator(-90.f, 0.f, 0.f)); // muzzle brake
		B.Box(EMat::Dark, FVector(10.f, -32.f, 44.f), FVector(40.f, 6.f, 6.f), Turret);  // machine gun
		return B.Model;
	}

	/** Copter: a gunship with a spinning main rotor and weapon pods (rockets or blasters). */
	FGridfallModel MakeCopter(bool bRockets)
	{
		FModelBuilder B;
		B.Model.bHover = true;
		B.Model.BobHeight = 12.f;
		B.Box(EMat::Hull, FVector(10.f, 0.f, 26.f), FVector(90.f, 46.f, 40.f));   // cabin
		B.Box(EMat::Glow, FVector(56.f, 0.f, 32.f), FVector(4.f, 34.f, 16.f));    // canopy
		B.Box(EMat::Hull, FVector(-70.f, 0.f, 32.f), FVector(80.f, 14.f, 14.f));  // tail boom
		B.Box(EMat::Dark, FVector(-108.f, 0.f, 44.f), FVector(16.f, 4.f, 30.f));  // tail fin
		B.Plate(FVector(14.f, 0.f, 48.f), FVector(60.f, 40.f, 6.f));
		for (const float Side : { -1.f, 1.f })
		{
			B.Box(EMat::Dark, FVector(10.f, 34.f * Side, 18.f), FVector(20.f, 30.f, 5.f));     // stub wing
			if (bRockets)
			{
				B.Cyl(EMat::Hull, FVector(14.f, 52.f * Side, 12.f), FVector(16.f, 16.f, 44.f), INDEX_NONE, FRotator(-90.f, 0.f, 0.f));
				B.Cyl(EMat::Glow, FVector(37.f, 52.f * Side, 12.f), FVector(12.f, 12.f, 2.f), INDEX_NONE, FRotator(-90.f, 0.f, 0.f));
			}
			else
			{
				B.Box(EMat::Dark, FVector(26.f, 52.f * Side, 12.f), FVector(46.f, 6.f, 6.f));
				B.Box(EMat::Glow, FVector(50.f, 52.f * Side, 12.f), FVector(3.f, 8.f, 8.f));
			}
		}
		B.Cyl(EMat::Dark, FVector(10.f, 0.f, 52.f), FVector(10.f, 10.f, 14.f));
		const int32 Rotor = B.Joint(EAnim::Spin, FVector(10.f, 0.f, 60.f), INDEX_NONE, 900.f);
		B.Box(EMat::Dark, FVector::ZeroVector, FVector(180.f, 8.f, 2.f), Rotor);
		B.Box(EMat::Dark, FVector::ZeroVector, FVector(180.f, 8.f, 2.f), Rotor, FRotator(0.f, 90.f, 0.f));
		const int32 TailRotor = B.Joint(EAnim::Spin, FVector(-108.f, 8.f, 48.f), INDEX_NONE, 1400.f);
		B.Box(EMat::Dark, FVector::ZeroVector, FVector(30.f, 3.f, 2.f), TailRotor);
		return B.Model;
	}

	/** Bunker: low armored box on treads with three cannon ports. */
	FGridfallModel MakeBunker()
	{
		FModelBuilder B;
		for (const float Side : { -1.f, 1.f })
		{
			B.Box(EMat::Dark, FVector(0.f, 92.f * Side, 18.f), FVector(200.f, 30.f, 34.f));
		}
		B.Box(EMat::Hull, FVector(0.f, 0.f, 56.f), FVector(200.f, 170.f, 60.f));
		B.Box(EMat::Dark, FVector(0.f, 0.f, 92.f), FVector(150.f, 130.f, 14.f));
		B.Plate(FVector(102.f, 0.f, 58.f), FVector(10.f, 160.f, 50.f));
		B.Plate(FVector(0.f, 0.f, 102.f), FVector(130.f, 120.f, 8.f));
		B.Box(EMat::Glow, FVector(108.f, 0.f, 78.f), FVector(2.f, 140.f, 5.f));    // vision slit
		const int32 Guns = B.Joint(EAnim::Turret, FVector(60.f, 0.f, 56.f));
		for (const float Y : { -45.f, 0.f, 45.f })
		{
			B.Box(EMat::Dark, FVector(64.f, Y, 0.f), FVector(70.f, 10.f, 10.f), Guns);
			B.Box(EMat::Glow, FVector(100.f, Y, 0.f), FVector(4.f, 12.f, 12.f), Guns);
		}
		return B.Model;
	}

	/** Shield Drone: hovering emitter core with a spinning ring of dome projectors. */
	FGridfallModel MakeShieldDrone()
	{
		FModelBuilder B;
		B.Model.bHover = true;
		B.Model.BobHeight = 8.f;
		B.Ball(EMat::Hull, FVector(0.f, 0.f, 70.f), FVector(70.f));
		B.Ball(EMat::Glow, FVector(0.f, 0.f, 112.f), FVector(30.f));            // emitter
		B.Plate(FVector(0.f, 0.f, 50.f), FVector(60.f, 60.f, 10.f));
		const int32 Ring = B.Joint(EAnim::Spin, FVector(0.f, 0.f, 70.f), INDEX_NONE, 60.f);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const float Angle = Index * 90.f;
			B.Box(EMat::Dark, Polar(56.f, Angle, 0.f), FVector(18.f, 18.f, 40.f), Ring, FRotator(0.f, Angle, 0.f));
			B.Box(EMat::Glow, Polar(66.f, Angle, 0.f), FVector(4.f, 12.f, 26.f), Ring, FRotator(0.f, Angle, 0.f));
		}
		return B.Model;
	}

	/** Transporter: big armored carrier with a rear ramp and two light cannons. */
	FGridfallModel MakeTransporter()
	{
		FModelBuilder B;
		AddWheels(B, { -80.f, -26.f, 26.f, 80.f }, 82.f, 50.f);
		B.Box(EMat::Hull, FVector(0.f, 0.f, 74.f), FVector(250.f, 150.f, 70.f));   // troop bay
		B.Box(EMat::Dark, FVector(110.f, 0.f, 64.f), FVector(40.f, 140.f, 50.f));  // nose
		B.Box(EMat::Glow, FVector(131.f, 0.f, 78.f), FVector(2.f, 100.f, 8.f));
		B.Box(EMat::Dark, FVector(-130.f, 0.f, 60.f), FVector(12.f, 110.f, 60.f)); // rear ramp
		for (const float Side : { -1.f, 1.f })
		{
			B.Plate(FVector(0.f, 80.f * Side, 76.f), FVector(220.f, 10.f, 56.f));
		}
		B.Plate(FVector(0.f, 0.f, 114.f), FVector(220.f, 140.f, 10.f));
		const int32 Turret = B.Joint(EAnim::Turret, FVector(40.f, 0.f, 124.f));
		B.Box(EMat::Hull, FVector(0.f, 0.f, 8.f), FVector(46.f, 60.f, 18.f), Turret);
		for (const float Y : { -16.f, 16.f })
		{
			B.Box(EMat::Dark, FVector(40.f, Y, 10.f), FVector(50.f, 7.f, 7.f), Turret);
		}
		return B.Model;
	}

	/** Railgunner: tall three-legged strider carrying a long rail gun. */
	FGridfallModel MakeRailgunner()
	{
		FModelBuilder B;
		B.Model.StrideLength = 130.f;

		for (const float Side : { -1.f, 1.f })
		{
			const int32 Hip = B.Joint(Side < 0.f ? EAnim::LegLeft : EAnim::LegRight, FVector(0.f, 14.f * Side, 108.f), INDEX_NONE, 20.f);
			B.Box(EMat::Dark, FVector(0.f, 14.f * Side, 0.f), FVector(10.f, 28.f, 9.f), Hip);     // thigh
			B.Box(EMat::Dark, FVector(0.f, 28.f * Side, -52.f), FVector(9.f, 9.f, 104.f), Hip);   // shin
			B.Box(EMat::Hull, FVector(4.f, 28.f * Side, -104.f), FVector(20.f, 14.f, 6.f), Hip);  // foot
		}
		// Rear leg stays planted.
		B.Box(EMat::Dark, FVector(-30.f, 0.f, 108.f), FVector(30.f, 9.f, 9.f));
		B.Box(EMat::Dark, FVector(-44.f, 0.f, 56.f), FVector(9.f, 9.f, 104.f));
		B.Box(EMat::Hull, FVector(-44.f, 0.f, 4.f), FVector(14.f, 20.f, 6.f));

		B.Box(EMat::Hull, FVector(0.f, 0.f, 118.f), FVector(40.f, 34.f, 30.f));   // body
		B.Box(EMat::Hull, FVector(-4.f, 0.f, 142.f), FVector(18.f, 22.f, 14.f));  // sensor head
		B.Box(EMat::Glow, FVector(5.5f, 0.f, 144.f), FVector(2.f, 14.f, 4.f));
		B.Cyl(EMat::Glow, FVector(-22.f, 0.f, 124.f), FVector(12.f, 12.f, 20.f)); // capacitor
		B.Plate(FVector(21.f, 0.f, 112.f), FVector(5.f, 30.f, 20.f));

		const int32 Gun = B.Joint(EAnim::Recoil, FVector(12.f, 0.f, 128.f), INDEX_NONE, 14.f);
		B.Box(EMat::Hull, FVector(4.f, 0.f, 0.f), FVector(18.f, 16.f, 16.f), Gun);    // breech
		B.Box(EMat::Dark, FVector(42.f, 0.f, 0.f), FVector(84.f, 10.f, 10.f), Gun);   // barrel
		B.Box(EMat::Glow, FVector(40.f, -7.f, 0.f), FVector(76.f, 3.f, 3.f), Gun);    // rails
		B.Box(EMat::Glow, FVector(40.f, 7.f, 0.f), FVector(76.f, 3.f, 3.f), Gun);
		return B.Model;
	}

	/** Medic Bot: hovering sphere with an orbiting ring of green emitters. */
	FGridfallModel MakeMedic()
	{
		FModelBuilder B;
		B.Model.bHover = true;
		B.Model.BobHeight = 8.f;

		B.Ball(EMat::Hull, FVector(0.f, 0.f, 58.f), FVector(58.f));
		B.Box(EMat::Glow, FVector(27.f, 0.f, 62.f), FVector(6.f, 22.f, 7.f));     // eye
		B.Cyl(EMat::Dark, FVector(0.f, 0.f, 32.f), FVector(26.f, 26.f, 10.f));    // thruster
		B.Cyl(EMat::Glow, FVector(0.f, 0.f, 26.f), FVector(34.f, 34.f, 4.f));
		B.Box(EMat::Accent, FVector(0.f, 0.f, 89.f), FVector(24.f, 7.f, 4.f));    // cross
		B.Box(EMat::Accent, FVector(0.f, 0.f, 89.f), FVector(7.f, 24.f, 4.f));
		B.Plate(FVector(0.f, -28.f, 58.f), FVector(30.f, 6.f, 30.f));
		B.Plate(FVector(0.f, 28.f, 58.f), FVector(30.f, 6.f, 30.f));

		const int32 Ring = B.Joint(EAnim::Spin, FVector(0.f, 0.f, 58.f), INDEX_NONE, 120.f);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const float Angle = Index * 90.f + 45.f;
			B.Box(EMat::Accent, Polar(44.f, Angle, 0.f), FVector(12.f, 12.f, 6.f), Ring, FRotator(0.f, Angle, 0.f));
		}
		return B.Model;
	}

	// ------------------------------------------------------------------
	// Buildings
	// ------------------------------------------------------------------

	/** Shared building shape: base slab, main block, roof, glow band and four armor plates. Returns the roof height. */
	float AddBuildingShell(FModelBuilder& B, float Width, float Height, float& OutBlockWidth)
	{
		const float BlockWidth = Width * 0.84f;
		const float BlockHeight = Height * 0.72f;
		const float BlockTop = 16.f + BlockHeight;
		const float RoofHeight = Height * 0.06f;

		B.Box(EMat::Dark, FVector(0.f, 0.f, 8.f), FVector(Width * 1.05f, Width * 1.05f, 16.f));
		B.Box(EMat::Hull, FVector(0.f, 0.f, 16.f + BlockHeight * 0.5f), FVector(BlockWidth, BlockWidth, BlockHeight));
		B.Box(EMat::Glow, FVector(0.f, 0.f, BlockTop - 14.f), FVector(BlockWidth + 4.f, BlockWidth + 4.f, 6.f));
		B.Box(EMat::Dark, FVector(0.f, 0.f, BlockTop + RoofHeight * 0.5f), FVector(BlockWidth * 0.9f, BlockWidth * 0.9f, RoofHeight));

		const float PlateOut = BlockWidth * 0.5f + 5.f;
		const float PlateZ = 16.f + BlockHeight * 0.42f;
		const FVector PlateSize(10.f, BlockWidth * 0.6f, BlockHeight * 0.45f);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const float Angle = Index * 90.f;
			B.Plate(Polar(PlateOut, Angle, PlateZ), PlateSize, INDEX_NONE, FRotator(0.f, Angle, 0.f));
		}

		OutBlockWidth = BlockWidth;
		return BlockTop + RoofHeight;
	}

	/** A doorway on the front (+X) face, framed in glow. */
	void AddDoor(FModelBuilder& B, float BlockWidth, float Height, float DoorWidthFraction)
	{
		const float Front = BlockWidth * 0.5f + 12.f;
		const float DoorHeight = Height * 0.32f;
		B.Box(EMat::Dark, FVector(Front, 0.f, 16.f + DoorHeight * 0.5f), FVector(6.f, BlockWidth * DoorWidthFraction, DoorHeight));
		B.Box(EMat::Glow, FVector(Front + 1.f, 0.f, 16.f + DoorHeight + 4.f), FVector(4.f, BlockWidth * DoorWidthFraction + 10.f, 5.f));
	}

	FGridfallModel MakeAssemblyBay(const FVector& Size)
	{
		FModelBuilder B;
		float BlockWidth = 0.f;
		const float Top = AddBuildingShell(B, Size.X, Size.Z, BlockWidth);
		AddDoor(B, BlockWidth, Size.Z, 0.42f);
		for (const float Y : { -1.f, 1.f })
		{
			B.Cyl(EMat::Dark, FVector(-BlockWidth * 0.25f, Y * BlockWidth * 0.25f, Top + 30.f), FVector(40.f, 40.f, 60.f));
			B.Cyl(EMat::Glow, FVector(-BlockWidth * 0.25f, Y * BlockWidth * 0.25f, Top + 62.f), FVector(42.f, 42.f, 4.f));
		}
		return B.Model;
	}

	FGridfallModel MakeServoWorks(const FVector& Size)
	{
		FModelBuilder B;
		float BlockWidth = 0.f;
		const float Top = AddBuildingShell(B, Size.X, Size.Z, BlockWidth);
		AddDoor(B, BlockWidth, Size.Z, 0.6f);

		// A big gear turning slowly on the roof.
		const int32 Gear = B.Joint(EAnim::Spin, FVector(0.f, 0.f, Top + 12.f), INDEX_NONE, 35.f);
		const float GearWidth = BlockWidth * 0.55f;
		B.Cyl(EMat::Dark, FVector::ZeroVector, FVector(GearWidth, GearWidth, 16.f), Gear);
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const float Angle = Index * 45.f;
			B.Box(EMat::Dark, Polar(GearWidth * 0.5f + 10.f, Angle, 0.f), FVector(26.f, 24.f, 16.f), Gear, FRotator(0.f, Angle, 0.f));
		}
		B.Cyl(EMat::Glow, FVector(0.f, 0.f, 10.f), FVector(GearWidth * 0.3f, GearWidth * 0.3f, 6.f), Gear);

		// Pistons on the sides.
		for (const float Y : { -1.f, 1.f })
		{
			B.Box(EMat::Dark, FVector(-BlockWidth * 0.2f, Y * (BlockWidth * 0.5f + 22.f), Size.Z * 0.3f), FVector(40.f, 24.f, Size.Z * 0.5f));
		}
		return B.Model;
	}

	FGridfallModel MakeDroneNest(const FVector& Size)
	{
		FModelBuilder B;
		float BlockWidth = 0.f;
		const float Top = AddBuildingShell(B, Size.X, Size.Z, BlockWidth);
		AddDoor(B, BlockWidth, Size.Z, 0.5f);

		// Landing pad with a glowing ring.
		B.Cyl(EMat::Dark, FVector(0.f, 0.f, Top + 6.f), FVector(BlockWidth * 0.95f, BlockWidth * 0.95f, 12.f));
		B.Cyl(EMat::Glow, FVector(0.f, 0.f, Top + 13.f), FVector(BlockWidth * 0.62f, BlockWidth * 0.62f, 3.f));
		B.Cyl(EMat::Dark, FVector(0.f, 0.f, Top + 14.f), FVector(BlockWidth * 0.52f, BlockWidth * 0.52f, 4.f));

		// Antenna with a spinning sweep.
		const FVector MastBase(-BlockWidth * 0.38f, -BlockWidth * 0.38f, Top);
		B.Box(EMat::Dark, MastBase + FVector(0.f, 0.f, 70.f), FVector(10.f, 10.f, 140.f));
		const int32 Sweep = B.Joint(EAnim::Spin, MastBase + FVector(0.f, 0.f, 142.f), INDEX_NONE, 180.f);
		B.Box(EMat::Hull, FVector(14.f, 0.f, 0.f), FVector(60.f, 6.f, 4.f), Sweep);
		B.Box(EMat::Glow, FVector(44.f, 0.f, 0.f), FVector(6.f, 8.f, 6.f), Sweep);
		return B.Model;
	}

	FGridfallModel MakeRailForge(const FVector& Size)
	{
		FModelBuilder B;
		float BlockWidth = 0.f;
		const float Top = AddBuildingShell(B, Size.X, Size.Z, BlockWidth);
		AddDoor(B, BlockWidth, Size.Z, 0.36f);

		// Two long rails pointing forward, wrapped in coils.
		const float RailZ = Top + 30.f;
		for (const float Y : { -1.f, 1.f })
		{
			B.Box(EMat::Hull, FVector(BlockWidth * 0.15f, Y * BlockWidth * 0.18f, RailZ), FVector(BlockWidth * 1.1f, 16.f, 16.f));
		}
		B.Box(EMat::Glow, FVector(BlockWidth * 0.15f, 0.f, RailZ), FVector(BlockWidth * 1.05f, BlockWidth * 0.22f, 4.f));
		for (const float X : { -0.25f, 0.05f, 0.35f })
		{
			B.Cyl(EMat::Dark, FVector(BlockWidth * X, 0.f, RailZ), FVector(50.f, 50.f, BlockWidth * 0.5f), INDEX_NONE, FRotator(0.f, 0.f, 90.f));
		}
		return B.Model;
	}

	FGridfallModel MakeRepairSpire(const FVector& Size)
	{
		FModelBuilder B;
		float BlockWidth = 0.f;
		const float Top = AddBuildingShell(B, Size.X, Size.Z, BlockWidth);
		AddDoor(B, BlockWidth, Size.Z, 0.4f);

		B.Cyl(EMat::Hull, FVector(0.f, 0.f, Top + 40.f), FVector(60.f, 60.f, 80.f));
		B.Ball(EMat::Accent, FVector(0.f, 0.f, Top + 110.f), FVector(70.f));
		const int32 Ring = B.Joint(EAnim::Spin, FVector(0.f, 0.f, Top + 110.f), INDEX_NONE, 60.f);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const float Angle = Index * 120.f;
			B.Box(EMat::Hull, Polar(62.f, Angle, 0.f), FVector(16.f, 16.f, 44.f), Ring, FRotator(0.f, Angle, 0.f));
		}

		// Green cross on the front face.
		const float Front = BlockWidth * 0.5f + 12.f;
		B.Box(EMat::Accent, FVector(Front, 0.f, Size.Z * 0.6f), FVector(4.f, 60.f, 16.f));
		B.Box(EMat::Accent, FVector(Front, 0.f, Size.Z * 0.6f), FVector(4.f, 16.f, 60.f));
		return B.Model;
	}

	FGridfallModel MakeFlakPylon(const FVector& Size)
	{
		FModelBuilder B;
		float BlockWidth = 0.f;
		const float Top = AddBuildingShell(B, Size.X, Size.Z, BlockWidth);

		// Turret head that tracks its target, with twin recoiling barrels.
		const int32 Turret = B.Joint(EAnim::Turret, FVector(0.f, 0.f, Top + 6.f));
		B.Cyl(EMat::Dark, FVector(0.f, 0.f, 6.f), FVector(100.f, 100.f, 12.f), Turret);
		B.Box(EMat::Hull, FVector(0.f, 0.f, 36.f), FVector(110.f, 90.f, 50.f), Turret);
		B.Box(EMat::Glow, FVector(-56.f, 0.f, 40.f), FVector(3.f, 60.f, 10.f), Turret);
		const int32 Barrels = B.Joint(EAnim::Recoil, FVector(40.f, 0.f, 40.f), Turret, 14.f);
		for (const float Y : { -22.f, 22.f })
		{
			B.Box(EMat::Dark, FVector(50.f, Y, 0.f), FVector(100.f, 12.f, 12.f), Barrels);
			B.Box(EMat::Glow, FVector(101.f, Y, 0.f), FVector(4.f, 10.f, 10.f), Barrels);
		}
		return B.Model;
	}
}

FGridfallModel GridfallModels::GetUnitModel(const FString& ModelName)
{
	const FString Key = ModelName.Replace(TEXT(" "), TEXT("")).ToLower();
	if (Key == TEXT("trooper"))    return MakeTrooper();
	if (Key == TEXT("bruiser"))    return MakeBruiser();
	if (Key == TEXT("drone"))      return MakeDrone();
	if (Key == TEXT("railgunner")) return MakeRailgunner();
	if (Key == TEXT("medic"))      return MakeMedic();
	if (Key == TEXT("buggy"))      return MakeBuggy();
	if (Key == TEXT("rocketwalker")) return MakeRocketWalker();
	if (Key == TEXT("assaulttruck")) return MakeAssaultTruck();
	if (Key == TEXT("artillerytruck")) return MakeArtilleryTruck();
	if (Key == TEXT("tank"))       return MakeTank();
	if (Key == TEXT("rocketcopter")) return MakeCopter(true);
	if (Key == TEXT("gunnercopter") || Key == TEXT("copter")) return MakeCopter(false);
	if (Key == TEXT("bunker"))     return MakeBunker();
	if (Key == TEXT("shielddrone")) return MakeShieldDrone();
	if (Key == TEXT("transporter")) return MakeTransporter();
	return FGridfallModel();
}

FGridfallModel GridfallModels::GetBuildingModel(const FString& ModelName, const FVector& Size)
{
	const FString Key = ModelName.Replace(TEXT(" "), TEXT("")).ToLower();
	if (Key == TEXT("assemblybay"))  return MakeAssemblyBay(Size);
	if (Key == TEXT("servoworks"))   return MakeServoWorks(Size);
	if (Key == TEXT("dronenest"))    return MakeDroneNest(Size);
	if (Key == TEXT("railforge"))    return MakeRailForge(Size);
	if (Key == TEXT("repairspire"))  return MakeRepairSpire(Size);
	if (Key == TEXT("flakpylon"))    return MakeFlakPylon(Size);
	return FGridfallModel();
}

FGridfallModel GridfallModels::GetCoreModel()
{
	// Sits on the Core's 20-unit base; about 880 tall, 820 wide.
	FModelBuilder B;
	B.Cyl(EMat::Dark, FVector(0.f, 0.f, 40.f), FVector(820.f, 820.f, 80.f));
	B.Cyl(EMat::Hull, FVector(0.f, 0.f, 230.f), FVector(660.f, 660.f, 300.f));
	B.Cyl(EMat::Glow, FVector(0.f, 0.f, 360.f), FVector(668.f, 668.f, 14.f));
	B.Cyl(EMat::Hull, FVector(0.f, 0.f, 508.f), FVector(480.f, 480.f, 256.f));
	B.Cyl(EMat::Glow, FVector(0.f, 0.f, 600.f), FVector(488.f, 488.f, 12.f));
	B.Cyl(EMat::Dark, FVector(0.f, 0.f, 650.f), FVector(380.f, 380.f, 30.f));
	B.Ball(EMat::Glow, FVector(0.f, 0.f, 760.f), FVector(240.f));

	for (int32 Index = 0; Index < 4; ++Index)
	{
		const float Angle = Index * 90.f + 45.f;
		B.Box(EMat::Dark, Polar(165.f, Angle, 730.f), FVector(36.f, 36.f, 160.f));
		B.Box(EMat::Glow, Polar(165.f, Angle, 815.f), FVector(40.f, 40.f, 10.f));
	}

	const int32 Ring = B.Joint(EAnim::Spin, FVector(0.f, 0.f, 760.f), INDEX_NONE, 25.f);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const float Angle = Index * 90.f;
		B.Box(EMat::Hull, Polar(240.f, Angle, 0.f), FVector(40.f, 70.f, 120.f), Ring, FRotator(0.f, Angle, 0.f));
	}

	for (int32 Index = 0; Index < 6; ++Index)
	{
		const float Angle = Index * 60.f + 30.f;
		B.Plate(Polar(338.f, Angle, 230.f), FVector(30.f, 230.f, 200.f), INDEX_NONE, FRotator(0.f, Angle, 0.f));
	}
	return B.Model;
}

#include "FSLapVehiclePawn.h"

#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "FSLapSave.h"
#include "FSLapTerrain.h"
#include "Misc/Paths.h"
#include "GameFramework/PlayerController.h"
#include "HoMoLapAdtm.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"

#include "Algo/BinarySearch.h"
#include "Algo/Reverse.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float MetersToCentimeters = 100.0f;
	constexpr float HubHeight = 20.0f;   // the body mesh has the ground at z = 0, the wheel meshes their hub
	// the main menu's ways to drive; setup, settings and quit follow them
	struct FMenuEntry { HoMoLap::Mode Mode; int32 Unused; const TCHAR* Name; const TCHAR* Note; bool bSil = false; };
	const FMenuEntry MenuModes[] = {
		{ HoMoLap::Mode::Sim, 0, TEXT("HOT LAP"), TEXT("Team data and FS Rules penalties.") },
		{ HoMoLap::Mode::Sim, 0, TEXT("SIL (VCU)"), TEXT("A hot lap on the ADTM with a VCU driving the four motors:\nthe car's firmware through the team's SIL. Start tools\\sil\\run.bat first."), true },
		{ HoMoLap::Mode::Arcade, 0, TEXT("ARCADE"), TEXT("More grip and power on the FSG track.\nHandbrake to slide. No penalties.") },
		{ HoMoLap::Mode::City, 0, TEXT("ERLANGEN"), TEXT("The whole city, 77 km2, with its real hills, buildings\nand roads, and traffic. A timed circuit runs east of the\nold town. Terrain and buildings (c) Bayerische Vermessungs-\nverwaltung, CC BY 4.0; map (c) OpenStreetMap contributors.") },
		{ HoMoLap::Mode::Free, 0, TEXT("FREE ROAM"), TEXT("Open paddock with skidpad and acceleration strip.\n0-100 km/h and 75 m timed.") },
	};
	const TCHAR* const MenuTail[][2] = {
		{ TEXT("TRACK"), TEXT("Hot lap, SIL and arcade drive here.\nLEFT / RIGHT or ENTER: the next track.") },
		{ TEXT("SETUP"), TEXT("Change the aero package, mass, power, tyres,\nbrakes and chassis.") },
		{ TEXT("SETTINGS"), TEXT("Display, sound and the keys.") },
		{ TEXT("QUIT"), TEXT("Close FS Lap.") },
	};
	const FVector SteeringWheelPosition(32.7, 0, 52);   // cm from the mid-axle ground point: the team's wheel where the CAD has it (data\car\steering_wheel.json)
	const TCHAR* const SaveSlot = TEXT("FSLap");
	const FVector HoodCamera(42, 0, 82), NoseCamera(182, 0, 34);   // cm from the mid-axle ground point; the front axle is at x = 76.5, and the nose camera is ahead of the front wing
	const FVector DriverEye(-12, 0, 80);              // the headrest cushion ends at x = -35 cm and is centred at z = 73 cm
	constexpr float SteeringWheelTilt = -11.8f, SteeringWheelTravel = 140;   // tilt: the CAD's column angle
	constexpr float CarLock = 110;   // the car's steering wheel at full lock (°), the ADTM's constant: Wheel rotation maps 1:1 onto it
	constexpr int32 MaxSkids = 1500, MaxPuffs = 48;
	constexpr int32 MenuTrackRow = UE_ARRAY_COUNT(MenuModes);   // the row after the modes
	constexpr int32 MenuSetupRow = MenuTrackRow + 1;
	constexpr int32 MenuRows = MenuTrackRow + UE_ARRAY_COUNT(MenuTail);   // the modes, track, setup, settings, quit

	// the motor loops from the test-day recordings (tools\make_sound_loops.py), each with the value of the upper gear tone it was cut at
	struct FMotorLoop { const TCHAR* Asset; float ToneHz; };
	const FMotorLoop MotorLoops[] = { { TEXT("A_MotorLow"), 800 }, { TEXT("A_MotorMid"), 1930 }, { TEXT("A_MotorHigh"), 3860 } };
	// shortcut: the gear tooth counts are not in any of our data, so the upper tone is assumed to be 15 times the motor's revolutions per second; replace it once the real count is known.
	constexpr float MotorToneOrder = 15;

	// the setup editor: hotlap.setups fields, in the units of the web game's editor
	// bOnAdtm false: the ADTM has no such value to set (HoMoLapAdtm.cpp passes the others on)
	struct FSetupField { double HoMoLap::Setup::* Value; const TCHAR* Label; const TCHAR* Unit; double Min, Max, Step, Factor; int32 Decimals; bool bOnAdtm = true; };
	const FSetupField SetupFields[] = {
		{ &HoMoLap::Setup::ClA, TEXT("Downforce ClA"), TEXT("m2"), 0, 10, 0.05, 1, 2 },
		{ &HoMoLap::Setup::CdA, TEXT("Drag CdA"), TEXT("m2"), 0.6, 3, 0.05, 1, 2 },
		{ &HoMoLap::Setup::bal, TEXT("Aero balance, front"), TEXT("%"), 0.3, 0.7, 0.01, 100, 0 },
		{ &HoMoLap::Setup::mCar, TEXT("Car mass"), TEXT("kg"), 140, 280, 1, 1, 0 },
		{ &HoMoLap::Setup::mDrv, TEXT("Driver mass"), TEXT("kg"), 50, 110, 1, 1, 0 },
		{ &HoMoLap::Setup::wf, TEXT("Weight on the front axle"), TEXT("%"), 0.4, 0.6, 0.005, 100, 1 },
		{ &HoMoLap::Setup::h, TEXT("CoG height"), TEXT("mm"), 0.2, 0.4, 0.001, 1000, 0 },
		{ &HoMoLap::Setup::Pmax, TEXT("System power limit"), TEXT("kW"), 20, 120, 1, 1, 0 },
		{ &HoMoLap::Setup::Tm, TEXT("Motor torque, each of 4"), TEXT("N m"), 8, 30, 0.5, 1, 1 },
		{ &HoMoLap::Setup::G, TEXT("Gear ratio"), TEXT(": 1"), 8, 18, 0.05, 1, 2 },
		{ &HoMoLap::Setup::mu0, TEXT("Peak mu at 600 N"), TEXT(""), 1, 2, 0.01, 1, 2 },
		{ &HoMoLap::Setup::muExp, TEXT("Load sensitivity exponent"), TEXT(""), -0.3, 0, 0.01, 1, 2, false },
		{ &HoMoLap::Setup::ap, TEXT("Peak slip angle"), TEXT("deg"), 4, 12, 0.1, 1, 1, false },
		{ &HoMoLap::Setup::brakeFront, TEXT("Brake balance, front"), TEXT("%"), 0.5, 0.85, 0.01, 100, 0 },
		{ &HoMoLap::Setup::Fb, TEXT("Maximum brake force"), TEXT("N"), 4000, 14000, 100, 1, 0 },
		{ &HoMoLap::Setup::driveShift, TEXT("Drive torque, shift to the front"), TEXT("%"), -0.6, 0.6, 0.05, 100, 0, false },
		{ &HoMoLap::Setup::rollFront, TEXT("Roll stiffness, front"), TEXT("%"), 0.3, 0.8, 0.01, 100, 0 },
		{ &HoMoLap::Setup::tv, TEXT("Torque-vectoring authority"), TEXT("%"), 0, 2, 0.05, 100, 0, false },
		{ &HoMoLap::Setup::delMax, TEXT("Steering lock"), TEXT("deg"), 15, 35, 0.5, 1, 1 },
	};
	struct FAeroPreset { const TCHAR* Name; double ClA, CdA, Bal; };
	const FAeroPreset AeroPresets[] = {
		{ TEXT("Tau 2026, LTS vehicle file"), 5.40, 1.70, 0.50 },
		{ TEXT("Tau 2026, vehicle-params"), 4.90, 1.40, 0.55 },
		{ TEXT("Upsilon 2027, CFD baseline 1011"), 5.64, 1.90, 0.50 },
		{ TEXT("Upsilon 2027, CFD best V4_K"), 6.94, 1.96, 0.45 },
		{ TEXT("Tau 2026, no downforce"), 0.00, 1.70, 0.50 },
	};

	// three.js fields of view are vertical, Unreal's are horizontal; shortcut: assumes a 16:9 window.
	float HorizontalFov(float VerticalDegrees)
	{
		return FMath::RadiansToDegrees(2 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(VerticalDegrees) / 2) * 16.0f / 9.0f));
	}
}

AFSLapVehiclePawn::AFSLapVehiclePawn()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessPlayer = EAutoReceiveInput::Player0;

	VehicleRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VehicleRoot"));
	RootComponent = VehicleRoot;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(VehicleRoot);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BodyAsset(
		TEXT("/Game/FS/Generated/Car/SM_Body/StaticMeshes/SM_Body.SM_Body"));
	if (BodyAsset.Succeeded())
	{
		Body->SetStaticMesh(BodyAsset.Object);
	}

	auto setupWheel = [this](UStaticMeshComponent*& Wheel, const TCHAR* Name, const TCHAR* AssetPath, const FVector& Position)
	{
		Wheel = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Wheel->SetupAttachment(VehicleRoot);
		Wheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Wheel->SetStaticMesh(ConstructorHelpers::FObjectFinder<UStaticMesh>(AssetPath).Object);
		Wheel->SetRelativeLocation(Position);
	};
	setupWheel(WheelFL, TEXT("WheelFL"), TEXT("/Game/FS/Generated/Car/SM_Wheel_FL/StaticMeshes/SM_Wheel_FL.SM_Wheel_FL"), FVector(76.5f, -62.0f, HubHeight));
	setupWheel(WheelFR, TEXT("WheelFR"), TEXT("/Game/FS/Generated/Car/SM_Wheel_FR/StaticMeshes/SM_Wheel_FR.SM_Wheel_FR"), FVector(76.5f, 62.0f, HubHeight));
	setupWheel(WheelRL, TEXT("WheelRL"), TEXT("/Game/FS/Generated/Car/SM_Wheel_RL/StaticMeshes/SM_Wheel_RL.SM_Wheel_RL"), FVector(-76.5f, -60.0f, HubHeight));
	setupWheel(WheelRR, TEXT("WheelRR"), TEXT("/Game/FS/Generated/Car/SM_Wheel_RR/StaticMeshes/SM_Wheel_RR.SM_Wheel_RR"), FVector(-76.5f, 60.0f, HubHeight));

	// The mechanical parts from the team CAD (tools\cad_to_ue.py): suspension and the rest fixed to the body, uprights, calipers
	// and motors at each wheel centre turning with the steering, discs and hubs spinning with the wheel.
	const auto setupCad = [this](const TCHAR* Name, USceneComponent* Parent, const FVector& Position)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Parent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetRelativeLocation(Position);
		const FString Asset = FString::Printf(TEXT("/Game/FS/Generated/Car/SM_%s/StaticMeshes/SM_%s.SM_%s"), Name, Name, Name);
		Part->SetStaticMesh(ConstructorHelpers::FObjectFinder<UStaticMesh>(*Asset).Object);
		return Part;
	};
	setupCad(TEXT("Cad_Body"), Body, FVector::ZeroVector);
	CadHubFL = setupCad(TEXT("Cad_Hub_FL"), VehicleRoot, WheelFL->GetRelativeLocation());
	CadHubFR = setupCad(TEXT("Cad_Hub_FR"), VehicleRoot, WheelFR->GetRelativeLocation());
	setupCad(TEXT("Cad_Hub_RL"), VehicleRoot, WheelRL->GetRelativeLocation());
	setupCad(TEXT("Cad_Hub_RR"), VehicleRoot, WheelRR->GetRelativeLocation());
	setupCad(TEXT("Cad_Spin_FL"), WheelFL, FVector::ZeroVector);
	setupCad(TEXT("Cad_Spin_FR"), WheelFR, FVector::ZeroVector);
	setupCad(TEXT("Cad_Spin_RL"), WheelRL, FVector::ZeroVector);
	setupCad(TEXT("Cad_Spin_RR"), WheelRR, FVector::ZeroVector);

	SteeringWheel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SteeringWheel"));
	SteeringWheel->SetupAttachment(Body);
	SteeringWheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SteeringWheel->SetRelativeLocation(SteeringWheelPosition);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SteeringWheelAsset(
		TEXT("/Game/FS/Generated/Car/SM_Cad_SteeringWheel/StaticMeshes/SM_Cad_SteeringWheel.SM_Cad_SteeringWheel"));   // the team's wheel (tools\cad_to_ue.py)
	if (SteeringWheelAsset.Succeeded())
	{
		SteeringWheel->SetStaticMesh(SteeringWheelAsset.Object);
	}

	// the camera is placed in world space every frame (UpdateCamera)
	ChaseCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ChaseCamera"));
	ChaseCamera->SetupAttachment(VehicleRoot);
	ChaseCamera->SetUsingAbsoluteLocation(true);
	ChaseCamera->SetUsingAbsoluteRotation(true);
	ChaseCamera->FieldOfView = 90;
	ChaseCamera->PostProcessSettings.bOverride_MotionBlurAmount = true;
	ChaseCamera->PostProcessSettings.MotionBlurAmount = 0.0f;   // off: even a little smeared the spinning tyres, which looked faded and flickering
	FPostProcessSettings& Look = ChaseCamera->PostProcessSettings;
	Look.bOverride_BloomIntensity = Look.bOverride_AutoExposureBias = Look.bOverride_AutoExposureSpeedUp = Look.bOverride_AutoExposureSpeedDown = Look.bOverride_ColorSaturation = Look.bOverride_ColorContrast = true;
	Look.BloomIntensity = 0.35f;
	Look.AutoExposureBias = -0.15f;                               // the concrete was washing out
	Look.AutoExposureSpeedUp = Look.AutoExposureSpeedDown = 1.0f;   // slow, so the picture doesn't pump between sky and tarmac
	Look.ColorSaturation = FVector4(1.08, 1.08, 1.08, 1);
	Look.ColorContrast = FVector4(1.06, 1.06, 1.06, 1);

	SetActorEnableCollision(false);
}

void AFSLapVehiclePawn::BeginPlay()
{
	Super::BeginPlay();
	Track = HoMoLap::MakeFsgTrack();
	StoredLtsT = Track.ltsT; StoredLtsS = Track.ltsS; StoredLtsLap = Track.ltsLap; StoredLtsScale = Track.ltsScale;
	StoredLtsSplit[0] = Track.ltsSplit[0]; StoredLtsSplit[1] = Track.ltsSplit[1];
	CityTrack = HoMoLap::MakeCityTrack(TCHAR_TO_UTF8(*FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("FS/Data/Erlangen.bin"))));
	if (CityTrack.N == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("FS Lap: no Erlangen data (Content/FS/Data/Erlangen.bin); the city can't be driven"));
	}
	for (int i = 1; i < HoMoLap::EventTrackCount(); ++i)
	{
		Others.push_back(HoMoLap::MakeEventTrack(i));
	}
	LoadBests();
	ApplySavedSettings();
	// shortcut: while another Unreal holds the map file it can't be re-saved without its old ground actor; this is harmless once it has none.
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		It->SetActorHiddenInGame(true);
	}
	SpawnScenery();
	MakeSounds();
	MakeTraffic();
	EnterMenu();
}

USceneComponent* AFSLapVehiclePawn::MakeGhost(AActor* Holder, const TCHAR* MaterialPath)
{
	USceneComponent* Ghost = NewObject<USceneComponent>(Holder);
	Ghost->SetupAttachment(Holder->GetRootComponent());
	Ghost->RegisterComponent();
	Holder->AddInstanceComponent(Ghost);
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
	for (UStaticMeshComponent* Source : { Body, WheelFL, WheelFR, WheelRL, WheelRR })
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Holder);
		Part->SetStaticMesh(Source->GetStaticMesh());
		Part->SetForceDisableNanite(true);   // Nanite can't draw translucent materials
		Part->SetCastShadow(false);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetRelativeLocation(Source->GetRelativeLocation());
		for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
		{
			Part->SetMaterial(Slot, Material);
		}
		Part->SetupAttachment(Ghost);
		Part->RegisterComponent();
		Holder->AddInstanceComponent(Part);
	}
	Ghost->SetVisibility(false, true);
	return Ghost;
}

void AFSLapVehiclePawn::SpawnScenery()
{
	AActor* Holder = GetWorld()->SpawnActor<AActor>();
	USceneComponent* HolderRoot = NewObject<USceneComponent>(Holder);
	Holder->SetRootComponent(HolderRoot);
	HolderRoot->RegisterComponent();
	const auto MakeSet = [&](const TCHAR* Path)
	{
		UInstancedStaticMeshComponent* Set = NewObject<UInstancedStaticMeshComponent>(Holder);
		Set->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Path));
		Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Set->SetupAttachment(HolderRoot);
		Set->RegisterComponent();
		Holder->AddInstanceComponent(Set);
		return Set;
	};
	UInstancedStaticMeshComponent* Blue = MakeSet(TEXT("/Game/FS/Generated/Track/cone_b/StaticMeshes/cone_b.cone_b"));
	UInstancedStaticMeshComponent* Yellow = MakeSet(TEXT("/Game/FS/Generated/Track/cone_y/StaticMeshes/cone_y.cone_y"));
	UInstancedStaticMeshComponent* Orange = MakeSet(TEXT("/Game/FS/Generated/Track/cone_o/StaticMeshes/cone_o.cone_o"));
	Cones.Reset();
	for (int32 OnMap = 0; OnMap < GetMapCount(); ++OnMap)
	{
		const std::vector<HoMoLap::Cone>& TrackCones = MapTrack(OnMap).cones;
		for (int32 i = 0; i < static_cast<int32>(TrackCones.size()); ++i)
		{
			const HoMoLap::Cone& Cone = TrackCones[i];
			UInstancedStaticMeshComponent* Set = Cone.col == 'b' ? Blue : (Cone.col == 'y' ? Yellow : Orange);
			const FVector Location(Cone.x * MetersToCentimeters, Cone.y * MetersToCentimeters, MapTrack(OnMap).HeightAt(Cone.x, Cone.y) * MetersToCentimeters);
			const FTransform Upright(FRotator::ZeroRotator, Location, Cone.big ? FVector(1.25f, 1.25f, 1.55f) : FVector::OneVector);
			Cones.Add({ Set, Set->AddInstance(Upright, /*bWorldSpace=*/true), Upright, 0, OnMap, i });
		}
	}

	const auto MakeMesh = [&](const TCHAR* Path)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Holder);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Path));
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetupAttachment(HolderRoot);
		Mesh->RegisterComponent();
		Holder->AddInstanceComponent(Mesh);
		return Mesh;
	};
	Ground = MakeMesh(TEXT("/Game/FS/Generated/Track/ground/StaticMeshes/ground.ground"));
	Paddock = MakeMesh(TEXT("/Game/FS/Generated/Track/paddock/StaticMeshes/paddock.paddock"));
	// flat ground casts no shadow: its road and lines sit millimetres above the ground around them, and their thin shadows made them look lifted
	Ground->SetCastShadow(false);
	Paddock->SetCastShadow(false);
	for (const HoMoLap::Track& Other : Others)
	{
		const FString Name = FString(TEXT("ground_")) + UTF8_TO_TCHAR(Other.id);
		UStaticMeshComponent* OtherGround = MakeMesh(*FString::Printf(TEXT("/Game/FS/Generated/Track/%s/StaticMeshes/%s.%s"), *Name, *Name, *Name));
		OtherGround->SetCastShadow(false);
		OtherGrounds.Add(OtherGround);
	}
	// the city, all of Erlangen (tools\erlangen_to_ue.py): its ground drawn from the physics' height grid, the buildings,
	// bridges and the boundary's barrier in 500 m tiles, the road surfaces in the same tiles drawn only near the car, where
	// the ground is finest (FFSLapTerrain), and the trees and lamps
	const TCHAR* const UnitBox = TEXT("/Game/FS/Generated/City/SM_CityPole/StaticMeshes/SM_CityPole.SM_CityPole");
	const TCHAR* const Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const auto Tinted = [&](const TCHAR* MeshPath, const TCHAR* MaterialPath)
	{
		UInstancedStaticMeshComponent* Set = MakeSet(MeshPath);
		Set->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, MaterialPath));
		return Set;
	};
	const auto AddPoles = [](UInstancedStaticMeshComponent* Set, const std::vector<HoMoLap::CityPole>& Poles, int32 Every = 1, int32 Offset = 0, const HoMoLap::Track* Ground = nullptr)
	{
		TArray<FTransform> Placed;
		for (int32 i = Offset; i < static_cast<int32>(Poles.size()); i += Every)
		{
			const HoMoLap::CityPole& Pole = Poles[i];
			Placed.Add(FTransform(FRotator::ZeroRotator, FVector(Pole.x, Pole.y, Pole.z + (Ground ? Ground->HeightAt(Pole.x, Pole.y) : 0.0)) * MetersToCentimeters, FVector(Pole.sx, Pole.sy, Pole.sz)));
		}
		Set->AddInstances(Placed, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
	};
	const auto AddTops = [](UInstancedStaticMeshComponent* Set, const std::vector<HoMoLap::CitySphere>& Tops, const HoMoLap::Track* Ground = nullptr)
	{
		TArray<FTransform> Placed;
		for (const HoMoLap::CitySphere& Top : Tops)
		{
			Placed.Add(FTransform(FRotator::ZeroRotator, FVector(Top.x, Top.y, Top.z + (Ground ? Ground->HeightAt(Top.x, Top.y) : 0.0)) * MetersToCentimeters, FVector(Top.r * 2)));
		}
		Set->AddInstances(Placed, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
	};
	const auto AddBoxes = [](UInstancedStaticMeshComponent* Set, const std::vector<HoMoLap::CityBox>& Boxes, const HoMoLap::Track* Ground = nullptr)
	{
		for (const HoMoLap::CityBox& Box : Boxes)
		{
			Set->AddInstance(FTransform(FRotator::ZeroRotator, FVector(Box.x, Box.y, Ground ? Ground->HeightAt(Box.x, Box.y) : 0.0) * MetersToCentimeters, FVector(Box.hx * 2, Box.hy * 2, Box.h)), /*bWorldSpace=*/true);
		}
	};
	const TCHAR* const Leaf = TEXT("/Game/FS/Generated/Materials/MI_CityLeaf.MI_CityLeaf");
	CityParts.Reset();
	if (CityTrack.N > 0)
	{
		CityGround.Init(Holder, HolderRoot, CityTrack, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/FS/Generated/Materials/M_Terrain.M_Terrain")));
		const std::vector<int>& Tiles = CityTrack.meshTiles;
		for (size_t k = 0; k + 3 < Tiles.size(); k += 4)
		{
			for (int32 Kind = 0; Kind < 2; ++Kind)
			{
				if (!Tiles[k + 2 + Kind])
				{
					continue;
				}
				const FString Name = FString::Printf(TEXT("SM_Erl_%s_%d_%d"), Kind ? TEXT("R") : TEXT("B"), Tiles[k], Tiles[k + 1]);
				UStaticMeshComponent* Tile = MakeMesh(*FString::Printf(TEXT("/Game/FS/Generated/Erlangen/%s/StaticMeshes/%s.%s"), *Name, *Name, *Name));
				if (Kind)
				{
					Tile->SetCastShadow(false);       // flat on the ground
					Tile->SetCullDistance(45000);     // within the ground's finest kilometre (FFSLapTerrain), whatever the tile's size
				}
				CityParts.Add(Tile);
			}
		}
		// trees and lamps in 500 m cells, each set dropped as a whole beyond 800 m: one set of 340,000 instances made the
		// renderer (shadows, Lumen's surface cache) handle them all every frame, at 27 fps with stalls of up to 0.4 s
		TMap<FIntPoint, TPair<std::vector<HoMoLap::CityPole>, std::vector<HoMoLap::CitySphere>>> Cells;
		const auto CellOf = [](double X, double Y) { return FIntPoint(FMath::FloorToInt32(X / 500), FMath::FloorToInt32(Y / 500)); };
		for (const HoMoLap::CityPole& Pole : CityTrack.poles)
		{
			Cells.FindOrAdd(CellOf(Pole.x, Pole.y)).Key.push_back(Pole);
		}
		for (const HoMoLap::CitySphere& Top : CityTrack.treeTops)
		{
			Cells.FindOrAdd(CellOf(Top.x, Top.y)).Value.push_back(Top);
		}
		for (const auto& Cell : Cells)
		{
			UInstancedStaticMeshComponent* Poles = MakeSet(UnitBox);
			AddPoles(Poles, Cell.Value.Key, 1, 0, &CityTrack);
			UInstancedStaticMeshComponent* Trees = Tinted(Sphere, Leaf);
			AddTops(Trees, Cell.Value.Value, &CityTrack);
			for (UInstancedStaticMeshComponent* Set : { Poles, Trees })
			{
				Set->SetCullDistances(70000, 80000);   // thin poles and tree balls vanish into the haze long before this
				Set->SetCullDistance(80000 + 36000);   // the whole cell, once its nearest instance is that far
				Set->bAffectDistanceFieldLighting = false;
				Set->bAffectDynamicIndirectLighting = false;   // balls on sticks: not worth Lumen's surface cache
				Set->MarkRenderStateDirty();
				CityParts.Add(Set);
			}
		}
	}

	// the FSG paddock uses the same pieces with the materials that already exist; each FSG track has its own around it
	const auto MakePaddock = [&](const HoMoLap::Track& Around)
	{
		UInstancedStaticMeshComponent* PaddockPoles = MakeSet(UnitBox);
		AddPoles(PaddockPoles, Around.poles, 1, 0, &Around);
		UInstancedStaticMeshComponent* PaddockTrees = Tinted(Sphere, Leaf);
		AddTops(PaddockTrees, Around.treeTops, &Around);
		UInstancedStaticMeshComponent* PaddockBoxes = Tinted(UnitBox, TEXT("/Game/FS/Generated/Materials/MI_White.MI_White"));
		AddBoxes(PaddockBoxes, Around.buildings, &Around);
		UInstancedStaticMeshComponent* PaddockFence = MakeSet(TEXT("/Game/FS/Generated/City/SM_CityBarrier/StaticMeshes/SM_CityBarrier.SM_CityBarrier"));
		AddBoxes(PaddockFence, Around.barriers, &Around);
		TArray<UInstancedStaticMeshComponent*> Sets = { PaddockPoles, PaddockTrees, PaddockBoxes, PaddockFence };
		static const TCHAR* const CanopyColours[] = { TEXT("MI_Barrier.MI_Barrier"), TEXT("MI_ConeBlue.MI_ConeBlue"), TEXT("MI_ConeYellow.MI_ConeYellow"), TEXT("MI_White.MI_White") };
		for (int32 Colour = 0; Colour < UE_ARRAY_COUNT(CanopyColours); ++Colour)
		{
			UInstancedStaticMeshComponent* Canopies = Tinted(UnitBox, *(FString(TEXT("/Game/FS/Generated/Materials/")) + CanopyColours[Colour]));
			AddPoles(Canopies, Around.canopies, UE_ARRAY_COUNT(CanopyColours), Colour, &Around);
			Sets.Add(Canopies);
		}
		return Sets;
	};
	PaddockSets = MakePaddock(Track);
	for (const HoMoLap::Track& Other : Others)
	{
		OtherPaddocks.Add(MakePaddock(Other));
	}
	for (const TCHAR* Colour : { TEXT("MI_White.MI_White"), TEXT("MI_ConeBlue.MI_ConeBlue"), TEXT("MI_Barrier.MI_Barrier"), TEXT("MI_ConeYellow.MI_ConeYellow"), TEXT("MI_Black.MI_Black") })
	{
		TrafficSets.Add(Tinted(UnitBox, *(FString(TEXT("/Game/FS/Generated/Materials/")) + Colour)));   // visibility follows the active city in SpawnTrafficInstances
	}

	// skid marks and smoke are pools of instances that get reused; an unused one is scaled to nothing
	const FTransform Unused(FRotator::ZeroRotator, FVector::ZeroVector, FVector::ZeroVector);
	Skids = MakeSet(TEXT("/Game/FS/Generated/Track/skid/StaticMeshes/skid.skid"));
	Skids->SetCastShadow(false);
	for (int32 i = 0; i < MaxSkids; ++i)
	{
		Skids->AddInstance(Unused, /*bWorldSpace=*/true);
	}
	Smoke = MakeSet(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Smoke->SetNumCustomDataFloats(1);
	Smoke->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/FS/Generated/Materials/M_Smoke.M_Smoke")));
	Smoke->SetCastShadow(false);
	for (int32 i = 0; i < MaxPuffs; ++i)
	{
		Smoke->AddInstance(Unused, /*bWorldSpace=*/true);
	}
	Puffs.SetNum(MaxPuffs);

	GhostBest = MakeGhost(Holder, TEXT("/Game/FS/Generated/Materials/MI_GhostBest.MI_GhostBest"));
	GhostLts = MakeGhost(Holder, TEXT("/Game/FS/Generated/Materials/MI_GhostLts.MI_GhostLts"));
}

void AFSLapVehiclePawn::RestartSimulation(HoMoLap::Mode NewMode)
{
	RaceMode = NewMode;
	Simulation = MakeUnique<HoMoLap::Simulation>(ActiveTrack(), Setup, RaceMode);
	Adtm = UsesAdtm(RaceMode) ? HoMoLap::MakeAdtm(Setup) : nullptr;
	Simulation->external = Adtm.get();
	Simulation->motorTorques = bSil && Adtm ? SilTorque : nullptr;   // no ADTM built: the SIL mode drives as a plain hot lap
	CurrentKey = MakeBestKey();
	WheelRotation = 0;
	FixedAccumulator = 0;
	SeenLaps = 0;
	BodyPitch = BodyRoll = BodyPitchRate = BodyRollRate = 0;
	bCameraSnap = true;
	ClearEffects();
	const bool bCity = RaceMode == HoMoLap::Mode::City;
	CityGround.SetVisible(bCity);
	if (bCity)
	{
		CityGround.Update(FVector(Simulation->c.x, Simulation->c.y, 0) * MetersToCentimeters, /*bAll=*/true);
	}
	Ground->SetVisibility(!bCity && Map == 0);
	for (int32 i = 0; i < OtherGrounds.Num(); ++i)
	{
		OtherGrounds[i]->SetVisibility(!bCity && Map == i + 1);
		for (UInstancedStaticMeshComponent* Set : OtherPaddocks[i])
		{
			Set->SetVisibility(!bCity && Map == i + 1);
		}
	}
	ChaseCamera->PostProcessSettings.AutoExposureBias = bCity ? -0.55f : -0.15f;   // the shaded street canyons pull the auto exposure up, which burns out the sunlit road
	ChaseCamera->PostProcessSettings.bOverride_IndirectLightingIntensity = true;
	ChaseCamera->PostProcessSettings.IndirectLightingIntensity = bCity ? 1.5f : 1.0f;
	for (TActorIterator<ADirectionalLight> Sun(GetWorld()); Sun; ++Sun)
	{
		Sun->SetActorRotation(FRotator(bCity ? -72 : -40, 35, 0));   // a high sun in the city, or the tall blocks leave whole streets in shade
	}
	Paddock->SetVisibility(RaceMode == HoMoLap::Mode::Free);
	for (USceneComponent* Part : CityParts)
	{
		Part->SetVisibility(bCity);
	}
	SpawnTrafficInstances();
	for (UInstancedStaticMeshComponent* Set : PaddockSets)
	{
		Set->SetVisibility((RaceMode == HoMoLap::Mode::Sim || RaceMode == HoMoLap::Mode::Arcade) && Map == 0);
	}
	UpdateCones();
	UpdateVisuals();
}

void AFSLapVehiclePawn::StartRace(HoMoLap::Mode NewMode, int32 NewMap, bool bNewSil)
{
	if (NewMode == HoMoLap::Mode::City && CityTrack.N == 0)
	{
		return;   // no Erlangen data: stay in the menu (logged at start)
	}
	bSil = bNewSil && NewMode == HoMoLap::Mode::Sim;
	bSil ? (void)Sil.Open() : Sil.Close();
	static const TCHAR* const ModeNames[] = { TEXT("hotlap"), TEXT("arcade"), TEXT("free"), TEXT("city") };   // HoMoLap::Mode order
	Map = NewMode == HoMoLap::Mode::Sim || NewMode == HoMoLap::Mode::Arcade ? NewMap : 0;   // the city and free roam have their own (set before ReferenceJson)
	FString LogMode = bSil ? TEXT("sil") : ModeNames[static_cast<int32>(NewMode)];
	if (Map > 0)
	{
		LogMode += FString(TEXT("_")) + UTF8_TO_TCHAR(MapTrack(Map).id);
	}
	Log.End(*Simulation);
	if (!bParty || IsPartySaved(NewMode))
	{
		Log.Begin(*LogMode, SetupJson(), ReferenceJson(), KernelName(NewMode), Driver);
	}
	RestartSimulation(NewMode);
	CountdownTime = 0;
	CountdownHold = FMath::FRandRange(0.5f, 1.3f);
	Flow = NewMode == HoMoLap::Mode::Free ? EFSLapFlow::Race : EFSLapFlow::Countdown;
}

void AFSLapVehiclePawn::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Simulation)
	{
		Log.End(*Simulation);
	}
	Log.WaitUntilWritten();
	Super::EndPlay(Reason);
}

void AFSLapVehiclePawn::EnterMenu()
{
	if (Simulation)
	{
		Log.End(*Simulation);
	}
	Map = ChosenMap;
	bSil = false;
	Sil.Close();
	RestartSimulation(HoMoLap::Mode::Sim);
	Simulation->PlaceAt(ActiveTrack().LEN * 0.35);
	Flow = EFSLapFlow::Menu;
	UpdateVisuals();
}

void AFSLapVehiclePawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateKeyCapture();
	UpdateDriverPrompt();
	FFSLapLts::FLap LtsLap;
	if (Lts.Poll(LtsLap))
	{
		ApplyLts(LtsLap);
	}
	const int32 Ffb = SaveData ? SaveData->ForceFeedback : 0;
	bWheelLive = SaveData && Wheel.Read(SaveData->WheelName, WheelAxes, Ffb != 0 && SaveData->WheelCal.Num() >= 9 ? static_cast<int32>(SaveData->WheelCal[0]) : -1);
	WheelSteer = WheelThrottle = WheelBrake = 0;
	if (IsWheelSetUp())
	{
		const auto Axis = [this](int32 Which)
		{
			const float* Cal = &SaveData->WheelCal[Which * 3];   // axis, at rest, at full; axis -1: no pedal
			if (Cal[0] < 0)
			{
				return 0.0f;
			}
			return FMath::Clamp((WheelAxes[FMath::Clamp(static_cast<int32>(Cal[0]), 0, WheelAxes.Num() - 1)] - Cal[1]) / (Cal[2] - Cal[1]), -1.0f, 1.0f);
		};
		const auto Pedal = [](float Value) { return Value > 0.03f ? Value : 0.0f; };
		WheelSteer = Axis(0);
		if (SaveData->WheelRotation > 0)   // 1:1: the axis spans the wheel's whole rotation; the calibration gives the centre and the direction
		{
			const float* Cal = &SaveData->WheelCal[0];
			const float Turned = (WheelAxes[FMath::Clamp(static_cast<int32>(Cal[0]), 0, WheelAxes.Num() - 1)] - Cal[1]) * FMath::Sign(Cal[2] - Cal[1]);
			WheelSteer = FMath::Clamp(Turned * SaveData->WheelRotation / 2 / CarLock, -1.0f, 1.0f);
		}
		WheelThrottle = Pedal(Axis(1));
		WheelBrake = Pedal(Axis(2));
	}
	if (TestWheelButton >= 0)   // the key test's pretend wheel: nothing but this button held
	{
		TArray<float> Pretend;
		Pretend.SetNumZeroed(FFSLapWheel::AxisCount + FFSLapWheel::Buttons);
		Pretend[FMath::Clamp(TestWheelButton, 0, Pretend.Num() - 1)] = 1;
		UpdateWheelButtons(Pretend);
	}
	else
	{
		UpdateWheelButtons(bWheelLive ? WheelAxes : TArray<float>());
	}
	// a steering wheel drives without the assist unless the driver switched it on (owner, 2026-12-15); never changed during a run
	if (!bAssistChosen && !bTestRun && (Flow == EFSLapFlow::Menu || Flow == EFSLapFlow::Setup))
	{
		bDriverAssist = !IsWheelSetUp();
	}
	// force feedback: the vehicle model's steering torque while the driver steers (none in menus and replays, nor in a test
	// run: nobody holds the wheel then)
	float ForceWanted = 0;
	if (Ffb != 0 && IsWheelSetUp() && Simulation && !bTestRun && Flow == EFSLapFlow::Race && !bFrozen && !bAutopilot)
	{
		const float* Cal = &SaveData->WheelCal[0];
		// 100 %: the largest torque on the ADTM's AI hot lap (25.5 Nm) is the wheel's strongest force; + of steerT is to the right
		// The model's torque fades to nothing past the front tyres' grip and then turns round (Tau has almost no mechanical
		// trail), which felt like a dead wheel up to full lock (a team driver, 2026-12-15): 2 mm of trail at the steering
		// wheel, for the feel only, keeps it pulling to the centre. steerT itself stays the model's.
		const double Torque = Simulation->c.steerT - 0.002 * Simulation->c.FyfP;
		ForceWanted = FMath::Clamp(Torque / 25.5, -1.0, 1.0) * Ffb / 100.0f * FMath::Sign(Cal[2] - Cal[1]);
	}
	if (ForceTestTime > 0)   // the wheel setup's test: 15 % one way for 0.6 s, then the other way, whatever the vehicle model
	{
		ForceTestTime = Flow == EFSLapFlow::Wheel ? ForceTestTime - DeltaSeconds : 0;
		ForceWanted = ForceTestTime > 0.7f ? 0.15f : ForceTestTime > 0.1f ? -0.15f : 0.0f;
	}
	WheelForce += FMath::Clamp(ForceWanted - WheelForce, -5 * DeltaSeconds, 5 * DeltaSeconds);   // never a jolt: full force takes 0.2 s
	Wheel.SetForce(WheelForce);
	if (!Simulation)
	{
		return;
	}
	UpdateCones();
	UpdateGhosts();
	if (!bFrozen)
	{
		if (Flow == EFSLapFlow::Countdown)
		{
			CountdownTime += DeltaSeconds;
			if (CountdownTime >= 3.0f + CountdownHold)
			{
				Flow = EFSLapFlow::Race;
			}
		}
		else if (Flow == EFSLapFlow::Replay)
		{
			UpdateReplay(DeltaSeconds);
		}
		else if (Flow != EFSLapFlow::Paused && Flow != EFSLapFlow::Setup && Flow != EFSLapFlow::Wheel && Flow != EFSLapFlow::Settings && Flow != EFSLapFlow::Driver)
		{
			FixedAccumulator = FMath::Min(FixedAccumulator + DeltaSeconds, 0.1);
			while (FixedAccumulator >= HoMoLap::DT)
			{
				Simulate();
				FixedAccumulator -= HoMoLap::DT;
			}
			CaptureBest();
			UpdateVisuals();
			UpdateEffects(DeltaSeconds);
		}
	}
	if (bSil && Simulation)   // the VCU runs on through the countdown and pause; the car stands then
	{
		Sil.Exchange(Simulation->c, Simulation->clock, Simulation->c.st * CarLock, Setup.G, Flow == EFSLapFlow::Race);
	}
	UpdateCamera(DeltaSeconds);
	UpdateSound(DeltaSeconds);
	UpdateTraffic(DeltaSeconds);
	if (RaceMode == HoMoLap::Mode::City)
	{
		const APlayerCameraManager* View = UGameplayStatics::GetPlayerCameraManager(this, 0);
		CityGround.Update(View ? View->GetCameraLocation() : GetActorLocation());
	}
}

void AFSLapVehiclePawn::MakeTraffic()
{
	// shortcut: box-shaped cars that follow fixed paths with no junction logic, until the game has real traffic and car models
	// Erlangen's main roads (Track::roadX/Y/Z, joined end to end), cut where they come near the timed circuit; each piece
	// is driven there and back on the right-hand side, so it is a closed loop
	const HoMoLap::Track& T = CityTrack;
	if (T.N == 0)
	{
		return;
	}
	const double Clear = T.HALF + 9.0, Lane = 2.2;
	TArray<FVector> Run;
	const auto Finish = [&]()
	{
		double Length = 0;
		for (int32 i = 1; i < Run.Num(); ++i)
		{
			Length += FVector2D::Distance(FVector2D(Run[i - 1]), FVector2D(Run[i]));
		}
		if (Length >= 150)
		{
			FTrafficPath Path;
			for (int32 Leg = 0; Leg < 2; ++Leg)   // there on the right, back on the other side
			{
				for (int32 k = 0; k < Run.Num(); ++k)
				{
					const int32 i = Leg ? Run.Num() - 1 - k : k;
					const int32 Prev = FMath::Max(Leg ? i + 1 : i - 1, 0), Next = FMath::Min(Leg ? i - 1 : i + 1, Run.Num() - 1);
					const FVector2D A(Run[FMath::Clamp(Prev, 0, Run.Num() - 1)]), B(Run[FMath::Clamp(Next, 0, Run.Num() - 1)]);
					const FVector2D Along = (B - A).GetSafeNormal(), Right(-Along.Y, Along.X);   // y points south: (-y, x) is to the driver's right
					Path.P.Add(FVector2D(Run[i]) + Right * Lane);
					Path.Z.Add(Run[i].Z);
				}
			}
			Path.S.Add(0);
			for (int32 i = 1; i < Path.P.Num(); ++i)
			{
				Path.S.Add(Path.S.Last() + FVector2D::Distance(Path.P[i - 1], Path.P[i]));
			}
			TrafficPaths.Add(MoveTemp(Path));
		}
		Run.Reset();
	};
	for (size_t i = 0; i < T.roadX.size(); ++i)
	{
		const bool bBreak = T.roadX[i] > 1e8;
		const bool bNearLap = !bBreak && T.NearestPoint(T.roadX[i], T.roadY[i]).d < Clear;
		if (bBreak || bNearLap)
		{
			Finish();
			continue;
		}
		Run.Add(FVector(T.roadX[i], T.roadY[i], T.roadZ.size() > i ? T.roadZ[i] : 0.0));
	}
	Finish();
	double Total = 0;
	for (const FTrafficPath& Path : TrafficPaths)
	{
		Total += Path.S.Last();
	}
	const double Spacing = FMath::Max(220.0, Total / 600);   // at most about 600 cars in the whole city
	TrafficWalls = CityTrack.walls.size();
	for (int32 p = 0; p < TrafficPaths.Num(); ++p)
	{
		for (double At = 40; At < TrafficPaths[p].S.Last() - 40; At += Spacing)
		{
			TrafficCars.Add({ p, At, TrafficCars.Num() % 4 });
			CityTrack.walls.push_back({ 1e9, 1e9, 1e9, 1e9 });   // out of everyone's way until the first update
		}
	}
}

void AFSLapVehiclePawn::SpawnTrafficInstances()
{
	const bool bCity = RaceMode == HoMoLap::Mode::City;
	for (UInstancedStaticMeshComponent* Set : TrafficSets)
	{
		Set->ClearInstances();
		Set->SetVisibility(bCity);
	}
	if (!bCity)
	{
		return;
	}
	const FTransform Hidden(FRotator::ZeroRotator, FVector(0, 0, -50000));
	for (FTrafficCar& Car : TrafficCars)
	{
		Car.Body = TrafficSets[Car.Set]->AddInstance(Hidden, /*bWorldSpace=*/true);
		TrafficSets[4]->AddInstance(Hidden, /*bWorldSpace=*/true);
	}
}

bool AFSLapVehiclePawn::GetTrafficCar(FVector& Location) const
{
	if (RaceMode != HoMoLap::Mode::City || TrafficCars.IsEmpty())
	{
		return false;
	}
	FTransform Where;
	const FTrafficCar& Car = TrafficCars[0];
	TrafficSets[Car.Set]->GetInstanceTransform(Car.Body, Where, /*bWorldSpace=*/true);
	Location = Where.GetLocation();
	return true;
}

void AFSLapVehiclePawn::UpdateTraffic(float DeltaSeconds)
{
	if (RaceMode != HoMoLap::Mode::City)
	{
		return;
	}
	const bool bMove = Flow == EFSLapFlow::Race && !bFrozen;
	TArray<FTrafficCar>& Cars = TrafficCars;
	for (int32 i = 0; i < Cars.Num(); ++i)
	{
		FTrafficCar& Car = Cars[i];
		const FTrafficPath& Path = TrafficPaths[Car.Path];
		const double Len = Path.S.Last();
		if (bMove)
		{
			Car.Along = FMath::Fmod(Car.Along + DeltaSeconds * 12.0 + Len, Len);   // 43 km/h
		}
		const int32 Seg = FMath::Clamp(static_cast<int32>(Algo::UpperBound(Path.S, Car.Along)) - 1, 0, Path.P.Num() - 2);
		const double T = (Car.Along - Path.S[Seg]) / FMath::Max(Path.S[Seg + 1] - Path.S[Seg], 1e-9);
		const FVector2D Direction = (Path.P[Seg + 1] - Path.P[Seg]).GetSafeNormal();
		const FVector2D Pos = Path.P[Seg] + (Path.P[Seg + 1] - Path.P[Seg]) * T;
		const double Height = Path.Z[Seg] + (Path.Z[Seg + 1] - Path.Z[Seg]) * T;
		Car.Yaw = FMath::FixedTurn(Car.Yaw, FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X)), DeltaSeconds * 180);
		const FRotator Rotation(0, Car.Yaw, 0);
		const FVector Where(Pos.X * MetersToCentimeters, Pos.Y * MetersToCentimeters, Height * MetersToCentimeters + 12);
		TrafficSets[Car.Set]->UpdateInstanceTransform(Car.Body, FTransform(Rotation, Where, FVector(4.4, 1.8, 0.75)), /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/false);
		TrafficSets[4]->UpdateInstanceTransform(i, FTransform(Rotation, Where + FVector(0, 0, 75), FVector(2.2, 1.6, 0.55)), /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/false);
		const double C = FMath::Abs(FMath::Cos(FMath::DegreesToRadians(Car.Yaw))), Sn = FMath::Abs(FMath::Sin(FMath::DegreesToRadians(Car.Yaw)));
		const double HalfX = C * 2.2 + Sn * 0.9, HalfY = Sn * 2.2 + C * 0.9;   // the drawn box's footprint, whatever the heading
		CityTrack.walls[TrafficWalls + i] = { Pos.X - HalfX, Pos.Y - HalfY, Pos.X + HalfX, Pos.Y + HalfY };
	}
	for (UInstancedStaticMeshComponent* Set : TrafficSets)
	{
		Set->MarkRenderStateDirty();
	}
}

void AFSLapVehiclePawn::MakeSounds()
{
	const auto Load = [](const TCHAR* Asset) { return LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/FS/Generated/Sound/%s.%s"), Asset, Asset)); };
	const auto Loop = [this, Load](const TCHAR* Asset)
	{
		UAudioComponent* Sound = NewObject<UAudioComponent>(this);
		Sound->SetSound(Load(Asset));
		Sound->bAllowSpatialization = false;
		Sound->SetVolumeMultiplier(0);
		Sound->RegisterComponent();
		Sound->Play();
		return Sound;
	};
	for (const FMotorLoop& Motor : MotorLoops)
	{
		MotorSounds.Add(Loop(Motor.Asset));
	}
	TyreSound = Loop(TEXT("A_Tyre"));
	WindSound = Loop(TEXT("A_Wind"));
	GrassSound = Loop(TEXT("A_Grass"));
	ConeHitSound = Load(TEXT("A_ConeHit"));
	BeepSound = Load(TEXT("A_Beep"));
}

void AFSLapVehiclePawn::UpdateSound(float DeltaSeconds)
{
	const HoMoLap::Car& Car = Simulation->c;
	const bool bReplay = Flow == EFSLapFlow::Replay;
	const bool bDriving = bReplay || (Flow == EFSLapFlow::Race && !bFrozen);
	const float Speed = bReplay ? ReplaySpeed : FMath::Abs(Car.vx);
	const double Top = Simulation->C.vMotor * (Simulation->arcade ? 1.45 : 1.0);   // arcade: a taller top speed, the motor still ends at its limit
	const float MotorShare = FMath::Min(static_cast<float>(Speed / Top), 1.0f);
	MotorTone = MotorShare * static_cast<float>(Setup.nmax) * MotorToneOrder / 60;

	// the loudness model of the web version, set so a lap peaks near a third of full scale (tools\check_sound.py); a replay has no recorded power
	const float Power = bReplay ? 0.5f : FMath::Max(FMath::Clamp(static_cast<float>(Car.power / (Simulation->C.Pmax * (Simulation->arcade ? 1.75 : 1.0))), 0.0f, 1.0f), static_cast<float>(Car.brk) * 0.45f);   // the brake term: regen makes the motors whine too
	const float Target = bDriving ? 2.1f * (0.18f + 0.62f * Power + 0.2f * MotorShare) * FMath::Min(MotorTone / 320.0f, 1.0f) : 0.0f;   // 320 Hz: the lowest pitch the engine can play the low loop at
	SoundLevel += (Target - SoundLevel) * FMath::Min(DeltaSeconds * 12, 1.0f);

	// equal-power crossfades; the loops hold the same tones, so they join without a change of pitch
	const float ToMid = FMath::SmoothStep(950.0f, 1350.0f, MotorTone) * HALF_PI, ToHigh = FMath::SmoothStep(2700.0f, 3400.0f, MotorTone) * HALF_PI;
	const float Mix[] = { FMath::Cos(ToMid), FMath::Sin(ToMid) * FMath::Cos(ToHigh), FMath::Sin(ToHigh) };
	for (int32 i = 0; i < MotorSounds.Num(); ++i)
	{
		MotorSounds[i]->SetVolumeMultiplier(SoundLevel * Mix[i]);
		MotorSounds[i]->SetPitchMultiplier(FMath::Clamp(MotorTone / MotorLoops[i].ToneHz, 0.4f, 2.0f));
	}

	const bool bSqueal = bDriving && !bReplay && (Car.slipF || Car.slipR) && !Car.grass;
	SoundSqueal += ((bSqueal ? 1.0f : 0.0f) - SoundSqueal) * FMath::Min(DeltaSeconds * 10, 1.0f);
	TyreSound->SetVolumeMultiplier(0.85f * SoundSqueal * FMath::Min(Speed / 6.0f, 1.0f));

	const float Wind = bDriving ? FMath::Min(Speed / 40.0f, 1.0f) : 0.0f;
	WindSound->SetVolumeMultiplier(0.9f * Wind * Wind);
	WindSound->SetPitchMultiplier(0.7f + 0.6f * Wind);
	SoundGrass += ((bDriving && !bReplay && Car.grass ? 1.0f : 0.0f) - SoundGrass) * FMath::Min(DeltaSeconds * 10, 1.0f);
	GrassSound->SetVolumeMultiplier(1.6f * SoundGrass * FMath::Min(Speed / 15.0f, 1.0f));

	const int32 Lights = Flow == EFSLapFlow::Countdown ? GetLights() : 0;
	if (Lights > HeardLights)
	{
		UGameplayStatics::PlaySound2D(this, BeepSound, 0.5f);
	}
	else if (HeardLights > 0 && Flow == EFSLapFlow::Race)
	{
		UGameplayStatics::PlaySound2D(this, BeepSound, 0.7f, 1.5f);   // lights out
	}
	HeardLights = Lights;
}

void AFSLapVehiclePawn::ClearEffects()
{
	const FTransform Unused(FRotator::ZeroRotator, FVector::ZeroVector, FVector::ZeroVector);
	for (int32 i = 0; i < MaxSkids; ++i)
	{
		Skids->UpdateInstanceTransform(i, Unused, /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/false);
	}
	Skids->MarkRenderStateDirty();
	for (FPuff& Puff : Puffs)
	{
		Puff.Life = 0;
	}
	for (int32 i = 0; i < 4; ++i)
	{
		bWheelSkidding[i] = false;
	}
	SkidHead = PuffHead = 0;
	bPuffsActive = true;   // one more pass hides the last of them
}

void AFSLapVehiclePawn::UpdateEffects(float DeltaSeconds)
{
	const HoMoLap::Car& Car = Simulation->c;
	const bool bFast = FMath::Abs(Car.vx) > 3 && !Car.grass;
	const double Ch = FMath::Cos(Car.h), Sh = FMath::Sin(Car.h);
	static const double WheelPositions[4][2] = { { 0.765, -0.62 }, { 0.765, 0.62 }, { -0.765, -0.60 }, { -0.765, 0.60 } };
	// the height of the surface a mark lies on, in cm: roads sit above the ground around them (tools\track_to_ue.py: road 1 cm,
	// apron 0, free-roam paddock -2 cm; tools\city_to_ue.py: circuit asphalt 4 cm, streets 0). A mark at one fixed height floated.
	const HoMoLap::Track& OnTrack = ActiveTrack();
	const auto SurfaceCm = [this, &OnTrack](const FVector2D& P)
	{
		const bool bCity = RaceMode == HoMoLap::Mode::City;
		const bool bRoad = FMath::Abs(OnTrack.NearestPoint(P.X, P.Y).lat) < OnTrack.HALF + (bCity ? 0.0 : 0.3);
		if (bCity)
		{
			return bRoad ? 4.0 : 0.0;
		}
		const double* A = OnTrack.APRON;
		const bool bOnTrackGround = P.X > A[0] && P.X < A[2] && P.Y > A[1] && P.Y < A[3];
		return OnTrack.HeightAt(P.X, P.Y) * MetersToCentimeters + (bRoad ? (OnTrack.terrain.empty() ? 1.0 : 3.0) : (bOnTrackGround || RaceMode != HoMoLap::Mode::Free ? 0.0 : -2.0));
	};
	bool bNewSkid = false;
	for (int32 W = 0; W < 4; ++W)
	{
		if (!bFast || !(W < 2 ? Car.slipF : Car.slipR))
		{
			bWheelSkidding[W] = false;
			continue;
		}
		const FVector2D Point(Car.x + WheelPositions[W][0] * Ch - WheelPositions[W][1] * Sh, Car.y + WheelPositions[W][0] * Sh + WheelPositions[W][1] * Ch);
		if (bWheelSkidding[W])
		{
			const FVector2D Step = Point - LastWheel[W];
			const double Length = Step.Size();
			if (Length > 0.02)
			{
				const FVector2D Middle = (Point + LastWheel[W]) * 0.5;
				const FTransform Mark(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(Step.Y, Step.X)), 0), FVector(Middle.X * MetersToCentimeters, Middle.Y * MetersToCentimeters, SurfaceCm(Middle) + 0.4), FVector(Length + 0.06, 0.2, 1));
				Skids->UpdateInstanceTransform(SkidHead, Mark, /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/false);
				SkidHead = (SkidHead + 1) % MaxSkids;
				bNewSkid = true;
			}
		}
		LastWheel[W] = Point;
		bWheelSkidding[W] = true;
		if (W >= 2 && FMath::FRand() < DeltaSeconds * 18)
		{
			Puffs[PuffHead] = { Point, 1.0f, 0.3f };
			PuffHead = (PuffHead + 1) % MaxPuffs;
			bPuffsActive = true;
		}
	}
	if (bNewSkid)
	{
		Skids->MarkRenderStateDirty();
	}
	if (!bPuffsActive)
	{
		return;
	}
	bool bAny = false;
	for (int32 i = 0; i < MaxPuffs; ++i)
	{
		FPuff& Puff = Puffs[i];
		Puff.Life = FMath::Max(0.0f, Puff.Life - DeltaSeconds * 1.1f);
		Puff.Radius += DeltaSeconds * 1.3f;
		bAny |= Puff.Life > 0;
		const FVector Location(Puff.Position.X * MetersToCentimeters, Puff.Position.Y * MetersToCentimeters, GroundAt(Puff.Position.X, Puff.Position.Y) * MetersToCentimeters + 25 + (1 - Puff.Life) * 60);
		Smoke->UpdateInstanceTransform(i, FTransform(FRotator::ZeroRotator, Location, FVector(Puff.Life > 0 ? Puff.Radius * 2 : 0)), /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/false);
		Smoke->SetCustomDataValue(i, 0, Puff.Life * 0.2f, /*bMarkRenderStateDirty=*/false);
	}
	Smoke->MarkRenderStateDirty();
	bPuffsActive = bAny;
}

int32 AFSLapVehiclePawn::GetSetupRowCount() const
{
	if (Flow == EFSLapFlow::Settings)
	{
		return GetSettingsRowCount();
	}
	return 7 + UE_ARRAY_COUNT(SetupFields);   // the aero package, the fields, the vehicle model, the LTS reference, the steering wheel, its rotation, force feedback, driver assist
}

FString AFSLapVehiclePawn::GetSetupRowText(int32 Row) const
{
	if (Flow == EFSLapFlow::Settings)
	{
		return GetSettingsRowText(Row);
	}
	if (Row == 0)
	{
		return FString::Printf(TEXT("Aero package: %s"), PresetIndex < 0 ? TEXT("custom") : AeroPresets[PresetIndex].Name);
	}
	if (Row == GetSetupRowCount() - 1)
	{
		return FString::Printf(TEXT("Driver assist:  %s"), bDriverAssist ? TEXT("On") : TEXT("Off"));
	}
	if (Row == GetSetupRowCount() - 6)
	{
		if (!bAdtm)
		{
			return TEXT("Vehicle model:  FS Lap (single track)");
		}
		return *HoMoLap::AdtmSource() ? TEXT("Vehicle model:  ADTM (team, dual track)") : TEXT("Vehicle model:  ADTM not built yet");
	}
	if (Row == GetSetupRowCount() - 5)
	{
		const FString Status = Lts.Status();
		const double Lap = LtsModel == 0 || LtsShown == FFSLapLts::Models[LtsModel] ? Track.ltsLap : 0;
		return FString::Printf(TEXT("LTS reference:  %s%s"), FFSLapLts::ModelLabels[LtsModel],
			*(Lts.IsBusy() || !Status.IsEmpty() ? TEXT(", ") + Status : (Lap > 0 ? FString::Printf(TEXT(", %.2f s"), Lap) : FString())));
	}
	if (Row == GetSetupRowCount() - 2)
	{
		const int32 Ffb = SaveData ? SaveData->ForceFeedback : 0;
		if (Ffb == 0)
		{
			return TEXT("Force feedback:  off");
		}
		return FString::Printf(TEXT("Force feedback:  %d %%%s%s"), FMath::Abs(Ffb), Ffb < 0 ? TEXT(", reversed") : TEXT(""),
			bWheelLive && !Wheel.HasForce() ? TEXT(", not active: see the steering wheel row") : TEXT(""));
	}
	if (Row == GetSetupRowCount() - 3)
	{
		const int32 Rotation = SaveData ? SaveData->WheelRotation : 0;
		// a wheel that turns less than the car's steering wheel stops short of the car's lock (the team event's R3 at 180°
		// reached 82 % and ran out of lock in the FSG hairpin, 2026-11-21)
		return Rotation == 0 ? FString(TEXT("Wheel rotation:  off (the car's full lock where you calibrated)"))
			: Rotation < 2 * CarLock ? FString::Printf(TEXT("Wheel rotation:  %d°, only %.0f %% of the car's lock: set the wheel to %.0f° or more"), Rotation, 100 * Rotation / (2 * CarLock), 2 * CarLock)
			: FString::Printf(TEXT("Wheel rotation:  %d°, 1:1 with the car's %.0f°"), Rotation, 2 * CarLock);
	}
	if (Row == GetSetupRowCount() - 4)
	{
		return !bWheelLive ? TEXT("Steering wheel:  none found") : FString::Printf(TEXT("Steering wheel:  %s, %s"), *Wheel.Name, IsWheelSetUp() ? TEXT("set up") : TEXT("not set up (RIGHT)"));
	}
	const FSetupField& Field = SetupFields[Row - 1];
	return FString::Printf(TEXT("%s:  %.*f %s%s"), Field.Label, Field.Decimals, Setup.*Field.Value * Field.Factor, Field.Unit,
		bAdtm && *HoMoLap::AdtmSource() && !Field.bOnAdtm ? TEXT("   (not on the ADTM)") : TEXT(""));
}

void AFSLapVehiclePawn::ChangeSetup(int32 Direction)
{
	if (SetupRow == GetSetupRowCount() - 1)
	{
		bDriverAssist = !bDriverAssist;
		bAssistChosen = true;
	}
	else if (SetupRow == GetSetupRowCount() - 6)
	{
		bAdtm = !bAdtm;  // without the generated code the row says so and the car stays FS Lap's (MakeAdtm gives null)
	}
	else if (SetupRow == GetSetupRowCount() - 5)
	{
		LtsModel = (LtsModel + Direction + UE_ARRAY_COUNT(FFSLapLts::Models)) % UE_ARRAY_COUNT(FFSLapLts::Models);
		RequestLts();
	}
	else if (SetupRow == GetSetupRowCount() - 2)
	{
		if (SaveData)
		{
			// in steps of 10 %; left of off is reversed, for a wheel driver that pushes the other way
			SaveData->ForceFeedback = FMath::Clamp(SaveData->ForceFeedback + Direction * 10, -100, 100);
			UGameplayStatics::SaveGameToSlot(SaveData, SaveSlot, 0);
		}
	}
	else if (SetupRow == GetSetupRowCount() - 3)
	{
		if (SaveData)
		{
			// the wheel's rotation as its driver sets it (Moza Pit House, Fanatec): off, 180°, the car's own 220°, then 270° to
			// 1080° in steps of 90°
			static constexpr int32 Steps[] = { 0, 180, static_cast<int32>(2 * CarLock), 270, 360, 450, 540, 630, 720, 810, 900, 990, 1080 };
			int32 At = 0;
			while (At + 1 < UE_ARRAY_COUNT(Steps) && Steps[At + 1] <= SaveData->WheelRotation) ++At;   // a saved value between steps counts as the step below it
			SaveData->WheelRotation = Steps[FMath::Clamp(At + Direction, 0, static_cast<int32>(UE_ARRAY_COUNT(Steps)) - 1)];
			UGameplayStatics::SaveGameToSlot(SaveData, SaveSlot, 0);
		}
	}
	else if (SetupRow == GetSetupRowCount() - 4)
	{
		Flow = EFSLapFlow::Wheel;
		WheelStep = 0;
		WheelMessage.Empty();
	}
	else if (SetupRow == 0)
	{
		const int32 Count = UE_ARRAY_COUNT(AeroPresets);
		PresetIndex = PresetIndex < 0 ? 0 : (PresetIndex + Direction + Count) % Count;
		Setup.ClA = AeroPresets[PresetIndex].ClA;
		Setup.CdA = AeroPresets[PresetIndex].CdA;
		Setup.bal = AeroPresets[PresetIndex].Bal;
	}
	else
	{
		const FSetupField& Field = SetupFields[SetupRow - 1];
		// snap to the grid of steps, so repeated presses can't drift
		Setup.*Field.Value = FMath::Clamp(FMath::RoundToDouble(Setup.*Field.Value / Field.Step + Direction) * Field.Step, Field.Min, Field.Max);
		if (SetupRow <= 3)
		{
			PresetIndex = -1;   // the three aero rows no longer match a package
		}
	}
}

void AFSLapVehiclePawn::MenuLeft()
{
	if (IsCapturingKey())
	{
		return;   // the key press belongs to the key row (the same in the other menu handlers)
	}
	if (Flow == EFSLapFlow::Setup)
	{
		ChangeSetup(-1);
	}
	else if (Flow == EFSLapFlow::Settings)
	{
		ChangeSettings(-1);
	}
	else if (Flow == EFSLapFlow::Menu && MenuIndex == MenuTrackRow)
	{
		ChooseMap(-1);
	}
}

void AFSLapVehiclePawn::MenuRight()
{
	if (IsCapturingKey())
	{
		return;
	}
	if (Flow == EFSLapFlow::Setup)
	{
		ChangeSetup(1);
	}
	else if (Flow == EFSLapFlow::Settings)
	{
		ChangeSettings(1);
	}
	else if (Flow == EFSLapFlow::Wheel)
	{
		ForceTestTime = 1.3f;   // RIGHT in the wheel setup: the test force (only moves a wheel whose force feedback is running)
	}
	else if (Flow == EFSLapFlow::Menu && MenuIndex == MenuTrackRow)
	{
		ChooseMap(1);
	}
}

void AFSLapVehiclePawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	check(PlayerInputComponent);
	PlayerInputComponent->BindAxis(TEXT("Throttle"), this, &AFSLapVehiclePawn::Throttle);
	PlayerInputComponent->BindAxis(TEXT("Brake"), this, &AFSLapVehiclePawn::Brake);
	PlayerInputComponent->BindAxis(TEXT("Steer"), this, &AFSLapVehiclePawn::Steer);
	PlayerInputComponent->BindAction(TEXT("Handbrake"), IE_Pressed, this, &AFSLapVehiclePawn::HandbrakePressed);
	PlayerInputComponent->BindAction(TEXT("Handbrake"), IE_Released, this, &AFSLapVehiclePawn::HandbrakeReleased);
	PlayerInputComponent->BindAction(TEXT("ResetCar"), IE_Pressed, this, &AFSLapVehiclePawn::ResetPressed);
	PlayerInputComponent->BindAction(TEXT("CameraCycle"), IE_Pressed, this, &AFSLapVehiclePawn::CycleCamera);
	PlayerInputComponent->BindAction(TEXT("MapToggle"), IE_Pressed, this, &AFSLapVehiclePawn::ToggleMap);
	PlayerInputComponent->BindAction(TEXT("MenuUp"), IE_Pressed, this, &AFSLapVehiclePawn::MenuUp);
	PlayerInputComponent->BindAction(TEXT("MenuDown"), IE_Pressed, this, &AFSLapVehiclePawn::MenuDown);
	PlayerInputComponent->BindAction(TEXT("MenuLeft"), IE_Pressed, this, &AFSLapVehiclePawn::MenuLeft);
	PlayerInputComponent->BindAction(TEXT("MenuRight"), IE_Pressed, this, &AFSLapVehiclePawn::MenuRight);
	PlayerInputComponent->BindAction(TEXT("Confirm"), IE_Pressed, this, &AFSLapVehiclePawn::Confirm);
	PlayerInputComponent->BindAction(TEXT("Pause"), IE_Pressed, this, &AFSLapVehiclePawn::TogglePause);
	PlayerInputComponent->BindAction(TEXT("BackToMenu"), IE_Pressed, this, &AFSLapVehiclePawn::BackToMenu);
	PlayerInputComponent->BindAction(TEXT("Replay"), IE_Pressed, this, &AFSLapVehiclePawn::ReplayPressed);
	ApplySavedSettings();   // the player's input exists now
}

void AFSLapVehiclePawn::Throttle(float Value)
{
	ThrottleInput = FMath::Clamp(Value, 0.0f, 1.0f);
}

void AFSLapVehiclePawn::Brake(float Value)
{
	BrakeInput = FMath::Clamp(Value, 0.0f, 1.0f);
}

void AFSLapVehiclePawn::Steer(float Value)
{
	SteerInput = FMath::Clamp(Value, -1.0f, 1.0f);
}

void AFSLapVehiclePawn::HandbrakePressed()
{
	Handbrake = true;
}

void AFSLapVehiclePawn::HandbrakeReleased()
{
	Handbrake = false;
}

void AFSLapVehiclePawn::ResetPressed()
{
	if (Flow == EFSLapFlow::Race)
	{
		Simulation->BackOnTrack();
		UpdateVisuals();
	}
	else if (Flow == EFSLapFlow::Paused)
	{
		StartRace(RaceMode, Map, bSil);
	}
	else if (Flow == EFSLapFlow::Setup)
	{
		Setup = HoMoLap::Setup{};
		bDriverAssist = true;
		bAssistChosen = false;
		PresetIndex = 0;
	}
}

void AFSLapVehiclePawn::MenuUp()
{
	if (IsCapturingKey())
	{
		return;
	}
	if (Flow == EFSLapFlow::Settings)
	{
		KeyMessage.Empty();
		SettingsRow = (SettingsRow + GetSettingsRowCount() - 1) % GetSettingsRowCount();
	}
	else if (Flow == EFSLapFlow::Menu)
	{
		MenuIndex = (MenuIndex + MenuRows - 1) % MenuRows;
	}
	else if (Flow == EFSLapFlow::Setup)
	{
		SetupRow = (SetupRow + GetSetupRowCount() - 1) % GetSetupRowCount();
	}
}

void AFSLapVehiclePawn::MenuDown()
{
	if (IsCapturingKey())
	{
		return;
	}
	if (Flow == EFSLapFlow::Settings)
	{
		KeyMessage.Empty();
		SettingsRow = (SettingsRow + 1) % GetSettingsRowCount();
	}
	else if (Flow == EFSLapFlow::Menu)
	{
		MenuIndex = (MenuIndex + 1) % MenuRows;
	}
	else if (Flow == EFSLapFlow::Setup)
	{
		SetupRow = (SetupRow + 1) % GetSetupRowCount();
	}
}

void AFSLapVehiclePawn::ReplayPressed()
{
	if (Flow == EFSLapFlow::Paused && CanReplay())
	{
		StartReplay();
	}
}

void AFSLapVehiclePawn::StartReplay()
{
	ReplayReturn = Flow;
	ReplayTime = 0;
	Flow = EFSLapFlow::Replay;
	for (USceneComponent* Ghost : { GhostBest, GhostLts })
	{
		Ghost->SetVisibility(false, true);
	}
}

void AFSLapVehiclePawn::StopReplay()
{
	Flow = ReplayReturn;
	UpdateVisuals();   // back to where the car really is
}

void AFSLapVehiclePawn::UpdateReplay(float DeltaSeconds)
{
	const std::vector<HoMoLap::GhostPoint>& Points = CurrentBest().Ghost;
	if (Points.size() < 2)
	{
		StopReplay();
		return;
	}
	ReplayTime += DeltaSeconds;
	if (ReplayTime >= Points.back().t)
	{
		ReplayTime = 0;   // it loops until you leave
	}
	const auto Next = std::upper_bound(Points.begin(), Points.end(), ReplayTime, [](double Value, const HoMoLap::GhostPoint& Point) { return Value < Point.t; });
	const size_t Index = FMath::Clamp<size_t>(Next - Points.begin(), 1, Points.size() - 1);
	const HoMoLap::GhostPoint& A = Points[Index - 1];
	const HoMoLap::GhostPoint& B = Points[Index];
	const double Step = FMath::Max(B.t - A.t, 1e-3), F = FMath::Clamp((ReplayTime - A.t) / Step, 0.0, 1.0);
	const double YawRate = FMath::UnwindRadians(B.h - A.h) / Step, Speed = FMath::Sqrt(FMath::Square(B.x - A.x) + FMath::Square(B.y - A.y)) / Step;
	ReplaySpeed = Speed;
	const double ReplayX = A.x + (B.x - A.x) * F, ReplayY = A.y + (B.y - A.y) * F;
	SetActorLocationAndRotation(FVector(ReplayX, ReplayY, GroundAt(ReplayX, ReplayY)) * MetersToCentimeters,
		GroundAttitude(ReplayX, ReplayY, A.h + FMath::UnwindRadians(B.h - A.h) * F));

	// steering and body roll are not recorded: they follow from the yaw rate
	const float Steer = FMath::RadiansToDegrees(static_cast<float>(FMath::Atan(Simulation->C.L * YawRate / FMath::Max(Speed, 2.0))));
	WheelRotation = FMath::Fmod(WheelRotation - FMath::RadiansToDegrees(static_cast<float>(Speed * DeltaSeconds / Simulation->C.R)), 360.0f);
	WheelFL->SetRelativeRotation(FRotator(WheelRotation, Steer, 0));
	WheelFR->SetRelativeRotation(FRotator(WheelRotation, Steer, 0));
	CadHubFL->SetRelativeRotation(FRotator(0, Steer, 0));
	CadHubFR->SetRelativeRotation(FRotator(0, Steer, 0));
	WheelRL->SetRelativeRotation(FRotator(WheelRotation, 0, 0));
	WheelRR->SetRelativeRotation(FRotator(WheelRotation, 0, 0));
	SteeringWheel->SetRelativeRotation(FRotator(SteeringWheelTilt, 0, FMath::Clamp(Steer / 15.0f, -1.0f, 1.0f) * SteeringWheelTravel));
	const float RollTarget = FMath::RadiansToDegrees(FMath::Clamp(-static_cast<float>(YawRate * Speed) * 0.0016f, -0.06f, 0.06f));
	BodyRollRate += (140.0f * (RollTarget - BodyRoll) - 13.0f * BodyRollRate) * FMath::Min(DeltaSeconds, 0.05f);
	BodyRoll += BodyRollRate * FMath::Min(DeltaSeconds, 0.05f);
	Body->SetRelativeRotation(FRotator(0, 0, BodyRoll));
}

void AFSLapVehiclePawn::Confirm()
{
	if (IsCapturingKey())
	{
		return;
	}
	if (Flow == EFSLapFlow::Settings)
	{
		ChangeSettings(1);   // ENTER changes here as RIGHT does; ESC goes back
		return;
	}
	if (Flow == EFSLapFlow::Replay)
	{
		StopReplay();
		return;
	}
	if (Flow == EFSLapFlow::Menu)
	{
		if (MenuIndex == MenuTrackRow)
		{
			ChooseMap(1);
		}
		else if (MenuIndex == MenuSetupRow)
		{
			Flow = EFSLapFlow::Setup;
		}
		else if (MenuIndex == MenuSetupRow + 1)
		{
			Flow = EFSLapFlow::Settings;
		}
		else if (MenuIndex == MenuSetupRow + 2)
		{
			UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(GetController()), EQuitPreference::Quit, false);
		}
		else
		{
			bParty && IsPartySaved(MenuModes[MenuIndex].Mode) ? AskDriver() : StartMenuRace();
		}
	}
	else if (Flow == EFSLapFlow::Paused)
	{
		Flow = ResumeTo;
	}
	else if (Flow == EFSLapFlow::Setup)
	{
		RequestLts();   // the setup may have changed
		EnterMenu();
	}
	else if (Flow == EFSLapFlow::Wheel)
	{
		WheelNext();
	}
}

void AFSLapVehiclePawn::StartMenuRace()
{
	StartRace(MenuModes[MenuIndex].Mode, ChosenMap, MenuModes[MenuIndex].bSil);
}

bool AFSLapVehiclePawn::IsWheelSetUp() const
{
	// a setup that took the steering as a pedal (saved before the fix in WheelNext) must be done again
	return bWheelLive && (SaveData->WheelCal.Num() == 9 || SaveData->WheelCal.Num() == 11) && Wheel.Name == SaveData->WheelName   // 11: with the two button steps
		&& SaveData->WheelCal[3] != SaveData->WheelCal[0] && SaveData->WheelCal[6] != SaveData->WheelCal[0];
}

// The same steps as HoMo-LAP's wheel setup: at rest, then whichever axis moved most is steering, throttle, brake.
void AFSLapVehiclePawn::WheelNext()
{
	WheelMessage.Empty();
	if (!bWheelLive)
	{
		return;
	}
	if (WheelStep == 0)
	{
		WheelRest = WheelAxes;
		WheelNew.Reset();
		WheelStep = 1;
		return;
	}
	// an axis already taken is skipped: a wheel without a centring spring stays turned after the steering step,
	// and the pedal steps then took the steering as throttle and brake
	const auto Taken = [this](int32 Axis) { for (int32 k = 0; k < WheelNew.Num(); k += 3) { if (static_cast<int32>(WheelNew[k]) == Axis) return true; } return false; };
	if (WheelStep >= 4)   // the two button steps: the first free button held, or none
	{
		int32 Button = -1;
		for (int32 i = WheelAxes.Num() - 1; i >= FFSLapWheel::AxisCount; --i)
		{
			Button = WheelAxes[i] > 0.5f && !Taken(i) ? i : Button;
		}
		WheelNew.Add(static_cast<float>(Button));
		if (++WheelStep < 6)
		{
			return;
		}
		SaveData->WheelName = Wheel.Name;
		SaveData->WheelCal = WheelNew;
		// the two button steps set the buttons of back on track and the camera, the same ones the settings screen shows
		WheelButtons.Init(-1, EFSLapKey::Count);   // a new wheel: the old wheel's buttons mean nothing
		WheelButtons[EFSLapKey::Reset] = static_cast<int32>(WheelNew[9]);
		WheelButtons[EFSLapKey::Camera] = static_cast<int32>(WheelNew[10]);
		ApplyKeys();   // saves them with the keys
		UGameplayStatics::SaveGameToSlot(SaveData, SaveSlot, 0);
		WheelStep = 0;
		WheelMessage = TEXT("Saved. Check the line below, then ESC.");
		return;
	}
	int32 Moved = -1;
	for (int32 i = 0; i < WheelAxes.Num(); ++i)
	{
		if (!Taken(i) && (Moved < 0 || FMath::Abs(WheelAxes[i] - WheelRest[i]) > FMath::Abs(WheelAxes[Moved] - WheelRest[Moved])))
		{
			Moved = i;
		}
	}
	if (Moved < 0 || FMath::Abs(WheelAxes[Moved] - WheelRest[Moved]) < 0.2f)
	{
		if (WheelStep == 1)
		{
			WheelMessage = TEXT("Nothing moved enough. Try again.");
			return;
		}
		Moved = -1;   // a pedal step with nothing pressed: no pedal (not connected); the keys and pad drive it
	}
	WheelNew.Append({ static_cast<float>(Moved), Moved < 0 ? 0.0f : WheelRest[Moved], Moved < 0 ? 1.0f : WheelAxes[Moved] });
	++WheelStep;
}

FString AFSLapVehiclePawn::GetWheelText() const
{
	if (!bWheelLive)
	{
		return TEXT("No steering wheel found. Plug it in; it is\nfound within 2 s. The game reads DirectInput\nwheels such as the Moza R3.");
	}
	static const TCHAR* const Steps[] = {
		TEXT("Hands off the wheel and feet off the pedals,\nthen press ENTER."),
		TEXT("Turn the wheel to the right as far as you\nwant full steering lock, hold it there\nand press ENTER.\n(With Wheel rotation set, any amount to the right:\nthe lock then comes from the rotation.)"),
		TEXT("Press the throttle pedal fully, hold it\nand press ENTER.\nOr hold a wheel button for throttle and press ENTER.\nNo pedals: just press ENTER; W and S\n(or the pad's triggers) are throttle and brake."),
		TEXT("Press the brake pedal fully, hold it\nand press ENTER.\nOr hold a wheel button for brake and press ENTER.\nNo pedals: just press ENTER."),
		TEXT("Hold the wheel button you want for\n'back on track' (the R key) and press ENTER.\nNone: just press ENTER."),
		TEXT("Hold the wheel button you want for\nthe camera (the C key) and press ENTER.\nNone: just press ENTER.") };
	FString Text = Wheel.Name + TEXT("\n\n") + (WheelMessage.IsEmpty() ? Steps[WheelStep] : *WheelMessage) + TEXT("\n\n");
	FString Held;
	for (int32 i = 0; i < WheelAxes.Num(); ++i)
	{
		if (i < FFSLapWheel::AxisCount)
		{
			Text += FString::Printf(TEXT("axis %d   %+.2f\n"), i, WheelAxes[i]);
		}
		else if (WheelAxes[i] > 0.5f)
		{
			Held += FString::Printf(TEXT(" %d"), i - FFSLapWheel::AxisCount + 1);
		}
	}
	Text += TEXT("buttons held:") + (Held.IsEmpty() ? FString(TEXT(" none")) : Held) + TEXT("\n");
	if (IsWheelSetUp())
	{
		Text += FString::Printf(TEXT("\nNow: steer %+.2f   throttle %.2f   brake %.2f"), WheelSteer, WheelThrottle, WheelBrake);
	}
	// where force feedback stands, so "nothing happens" can be told apart: unsupported, taken by another program, refused
	Text += FString::Printf(TEXT("\n\nForce feedback: %s\nSending now: %+.2f"), *Wheel.ForceReport(), WheelForce);
	return Text;
}

void AFSLapVehiclePawn::TogglePause()
{
	if (IsCapturingKey())
	{
		return;   // ESC cancels the capture (UpdateKeyCapture)
	}
	if (Flow == EFSLapFlow::Settings)
	{
		EnterMenu();
		return;
	}
	if (Flow == EFSLapFlow::Replay)
	{
		StopReplay();
	}
	else if (Flow == EFSLapFlow::Race || Flow == EFSLapFlow::Countdown)
	{
		ResumeTo = Flow;
		Flow = EFSLapFlow::Paused;
	}
	else if (Flow == EFSLapFlow::Paused)
	{
		Flow = ResumeTo;
	}
	else if (Flow == EFSLapFlow::Setup)
	{
		RequestLts();   // the setup may have changed
		EnterMenu();
	}
	else if (Flow == EFSLapFlow::Wheel)
	{
		Flow = EFSLapFlow::Setup;
	}
}

void AFSLapVehiclePawn::BackToMenu()
{
	if (Flow == EFSLapFlow::Paused)
	{
		EnterMenu();
	}
}

void AFSLapVehiclePawn::MouseHover(int32 Target)
{
	if (Flow == EFSLapFlow::Menu && Target >= 0)
	{
		MenuIndex = Target;
	}
	else if (Flow == EFSLapFlow::Setup && Target >= 0)
	{
		SetupRow = Target;
	}
	else if (Flow == EFSLapFlow::Settings && Target >= 0 && !IsCapturingKey())
	{
		SettingsRow = Target;
	}
}

// a click does what the keys do: ENTER on a menu row, RIGHT (left button) or LEFT (right button) on a setup row, ESC for back
void AFSLapVehiclePawn::MouseClick(int32 Target, bool bRightButton)
{
	MouseHover(Target);
	if (Target == MouseBack)
	{
		TogglePause();
	}
	else if (Flow == EFSLapFlow::Setup)
	{
		ChangeSetup(bRightButton ? -1 : 1);
	}
	else if (Flow == EFSLapFlow::Settings)
	{
		if (!IsCapturingKey())
		{
			ChangeSettings(bRightButton ? -1 : 1);
		}
	}
	else if (Flow == EFSLapFlow::Paused)
	{
		switch (Target)   // ENTER, R, B, M
		{
		case 0: Confirm(); break;
		case 1: ResetPressed(); break;
		case 2: ReplayPressed(); break;
		case 3: BackToMenu(); break;
		default: break;
		}
	}
	else if (Flow == EFSLapFlow::Wheel && Target == 1)
	{
		MenuRight();   // the TEST FORCE button
	}
	else if (!bRightButton)
	{
		Confirm();   // the menu row, or the wheel setup's next step
	}
}

void AFSLapVehiclePawn::CycleCamera()
{
	static constexpr int32 Next[] = { 1, 4, 3, 0, 2 };   // chase, driver (fixed), driver (moving head), hood, nose
	CameraView = Next[CameraView];
	bCameraSnap = true;
}

void AFSLapVehiclePawn::UpdateCamera(float DeltaSeconds)
{
	const HoMoLap::Car& Car = Simulation->c;
	const double Speed = std::hypot(Car.vx, Car.vy);
	float VerticalFov;
	if (Flow == EFSLapFlow::Replay)
	{
		// TV cameras: the nearest of ten roadside positions, zoomed so the car stays about the same size
		const HoMoLap::Track& OnTrack = ActiveTrack();
		const FVector Target = GetActorLocation() + FVector(0, 0, 50);
		FVector Nearest = FVector::ZeroVector;
		double NearestDistance = TNumericLimits<double>::Max();
		for (int32 i = 0; i < 10; ++i)
		{
			const HoMoLap::Pose Point = OnTrack.PoseAt(i * OnTrack.LEN / 10);
			const double Offset = (OnTrack.HALF + 3) * (i % 2 ? 1 : -1);
			const FVector Position(Point.x - FMath::Sin(Point.h) * Offset, Point.y + FMath::Cos(Point.h) * Offset, 2.4);
			const double Distance = FVector::Dist(Position * MetersToCentimeters, Target);
			if (Distance < NearestDistance)
			{
				NearestDistance = Distance;
				Nearest = Position * MetersToCentimeters;
			}
		}
		ChaseCamera->SetWorldLocationAndRotation(Nearest, (Target - Nearest).Rotation());
		ChaseCamera->SetFieldOfView(FMath::Clamp(2 * FMath::RadiansToDegrees(FMath::Atan(320.0 / FMath::Max(NearestDistance, 100.0))), 6.0, 70.0));
		bCameraSnap = true;   // the normal camera starts fresh after the replay
		return;
	}
	const APlayerController* Player = Cast<APlayerController>(GetController());
	const int32 View = !Player ? 0 : Player->IsInputKeyDown(EKeys::NumPadFour) ? 4 : Player->IsInputKeyDown(EKeys::NumPadSix) ? 6 : Player->IsInputKeyDown(EKeys::NumPadEight) ? 8 : 0;
	if (View != HeldView)
	{
		HeldView = View;
		bCameraSnap = true;   // a cut to the side view, and back to the normal camera on release
	}
	if (HeldView)
	{
		// in the car's heading frame (x forward, y right): 4.8 m to the left or right, or 5.2 m ahead looking back
		const FVector CarPoint(Car.x * MetersToCentimeters, Car.y * MetersToCentimeters, Car.z * MetersToCentimeters);
		const FVector Offset = HeldView == 8 ? FVector(520, 0, 120) : FVector(0, HeldView == 4 ? -480 : 480, 110);
		const FVector Position = CarPoint + FRotator(0, FMath::RadiansToDegrees(Car.h), 0).RotateVector(Offset);
		ChaseCamera->SetWorldLocationAndRotation(Position, (CarPoint + FVector(0, 0, 50) - Position).Rotation());
		VerticalFov = 50.0f;
	}
	else if (CameraView != 0)
	{
		FVector Eye;
		FRotator Look;
		if (CameraView == 1)
		{
			// the driver's view, fixed to the chassis on the ground: no head sway, body roll or look into the corner (the
			// team event's drivers, 2026-11-21, found the moving view annoying and need the corner's cones steady in view);
			// moved to the driver's own seat position by the settings (mm)
			Eye = DriverEye + (SaveData ? FVector(SaveData->EyeForward, 0, SaveData->EyeHeight) / 10.0 : FVector::ZeroVector);
			Look = (GetActorQuat() * FRotator(-5.0f, 0, 0).Quaternion()).Rotator();
		}
		else if (CameraView == 4)
		{
			// the driver's head as before (kept by request): pushed around by the g-forces, holding the horizon better than
			// the car does, looking a little into the corner
			Eye = DriverEye + FVector(FMath::Clamp(-Car.axp * 0.25, -3.0, 6.0), FMath::Clamp(-Car.ayp * 0.3, -6.0, 6.0), 0)
				+ (SaveData ? FVector(SaveData->EyeForward, 0, SaveData->EyeHeight) / 10.0 : FVector::ZeroVector);
			Look = FRotator(BodyPitch * 0.5f - 5.0f, FMath::RadiansToDegrees(Car.h + Car.delta * 0.18), BodyRoll * 0.5f);
		}
		else
		{
			// fixed to the car, moving with its body: above the front bulkhead (hood) or low on the nose
			Eye = CameraView == 2 ? HoodCamera : NoseCamera;
			Look = FRotator(BodyPitch - (CameraView == 2 ? 6.0f : 1.0f), FMath::RadiansToDegrees(Car.h), BodyRoll);
		}
		ChaseCamera->SetWorldLocationAndRotation((CameraView == 1 ? GetActorTransform() : Body->GetComponentTransform()).TransformPosition(Eye), Look);
		// a rig sets the angle its screen really covers (setup row Onboard view angle); otherwise it widens a little with speed
		VerticalFov = SaveData && SaveData->OnboardFov > 0 ? SaveData->OnboardFov : 60.0f + 3.0f * FMath::Clamp(static_cast<float>(Speed) / 34.0f, 0.0f, 1.0f);
	}
	else
	{
		// the web game's chase camera, with a slightly narrower view: it looks wider on a big window
		const bool bArcadeCamera = RaceMode != HoMoLap::Mode::Sim;
		const double Beta = std::atan2(Car.vy, FMath::Max(FMath::Abs(Car.vx), 1.5));
		const double YawTarget = Car.h + FMath::Clamp(Beta, -0.6, 0.6) * 0.6;
		CameraYaw = bCameraSnap ? YawTarget : CameraYaw + FMath::UnwindRadians(YawTarget - CameraYaw) * (1 - FMath::Exp(-5.0 * DeltaSeconds));
		const FVector Forward(FMath::Cos(CameraYaw), FMath::Sin(CameraYaw), 0);
		const double Distance = bArcadeCamera ? 5.0 + Speed * 0.05 : 5.4 + Speed * 0.045;
		const double Height = bArcadeCamera ? 1.75 + Speed * 0.012 : 1.9 + Speed * 0.012;
		const FVector CarPoint(Car.x * MetersToCentimeters, Car.y * MetersToCentimeters, Car.z * MetersToCentimeters);
		FVector Wanted = CarPoint - Forward * Distance * MetersToCentimeters + FVector(0, 0, Height * MetersToCentimeters);
		Wanted.Z = FMath::Max(Wanted.Z, GroundAt(Wanted.X / MetersToCentimeters, Wanted.Y / MetersToCentimeters) * MetersToCentimeters + 80);   // behind the car on a hill: never in the ground
		CameraPosition = bCameraSnap ? Wanted : FMath::Lerp(CameraPosition, Wanted, 1 - FMath::Exp(-12.0 * DeltaSeconds));
		const FVector LookAt = CarPoint + Forward * 400 + FVector(0, 0, 55);
		ChaseCamera->SetWorldLocationAndRotation(CameraPosition, (LookAt - CameraPosition).Rotation());
		VerticalFov = bArcadeCamera ? 56.0f + 7.0f * FMath::Clamp(static_cast<float>(Speed) / 48.0f, 0.0f, 1.0f) : 54.0f + 5.0f * FMath::Clamp(static_cast<float>(Speed) / 34.0f, 0.0f, 1.0f);
	}
	const float WantedFov = HorizontalFov(VerticalFov);
	ChaseCamera->SetFieldOfView(bCameraSnap ? WantedFov : FMath::FInterpTo(ChaseCamera->FieldOfView, WantedFov, DeltaSeconds, 4.0f));
	bCameraSnap = false;
}

void AFSLapVehiclePawn::Simulate()
{
	if (Simulation->motorTorques)
	{
		Sil.Torques(Simulation->c, Setup.G, HoMoLap::DT, SilTorque);
	}
	if (bAutopilot || Flow == EFSLapFlow::Menu)
	{
		Simulation->Step(nullptr);
		if (Flow == EFSLapFlow::Race)
		{
			Log.Sample(*Simulation, nullptr);
		}
		return;
	}
	HoMoLap::Input Input;
	Input.steer = SteerInput != 0 ? SteerInput : WheelSteer;   // keys and pad first, the wheel when they are idle
	Input.wheel = SteerInput == 0 && IsWheelSetUp();
	Input.direct = SaveData && SaveData->WheelRotation > 0;
	Input.thr = FMath::Max(ThrottleInput, WheelThrottle);
	Input.brk = FMath::Max(BrakeInput, WheelBrake);
	Input.hb = Handbrake;
	Input.human = true;
	Input.assist = bDriverAssist;
	Simulation->Step(&Input);
	if (Flow == EFSLapFlow::Race)
	{
		Log.Sample(*Simulation, &Input);
	}
}

int32 AFSLapVehiclePawn::GetMenuRowCount()
{
	return MenuRows;
}

const TCHAR* AFSLapVehiclePawn::GetMenuName(int32 Row)
{
	return Row < MenuTrackRow ? MenuModes[Row].Name : MenuTail[Row - MenuTrackRow][0];
}

const TCHAR* AFSLapVehiclePawn::GetMenuNote(int32 Row)
{
	return Row < MenuTrackRow ? MenuModes[Row].Note : MenuTail[Row - MenuTrackRow][1];
}

FRotator AFSLapVehiclePawn::GroundAttitude(double x, double y, double h) const
{
	double gx = 0, gy = 0;
	ActiveTrack().Slope(x, y, gx, gy, Simulation ? Simulation->c.z : HoMoLap::NoHint);
	const double Along = gx * std::cos(h) + gy * std::sin(h), Across = -gx * std::sin(h) + gy * std::cos(h);   // up ahead, up to the car's right
	return FRotator(FMath::RadiansToDegrees(std::atan(Along)), FMath::RadiansToDegrees(h), -FMath::RadiansToDegrees(std::atan(Across)));
}

int32 AFSLapVehiclePawn::GetMenuTrackRow()
{
	return MenuTrackRow;
}

int32 AFSLapVehiclePawn::FindMap(const TCHAR* Id) const
{
	for (int32 i = 0; i < GetMapCount(); ++i)
	{
		if (FCString::Strcmp(UTF8_TO_TCHAR(MapTrack(i).id), Id) == 0)
		{
			return i;
		}
	}
	return 0;
}

FString AFSLapVehiclePawn::GetMapNote(int32 i) const
{
	const FString Id = UTF8_TO_TCHAR(MapTrack(i).id);
	if (Id == TEXT("fscz"))
	{
		return TEXT("FS Czech (Most): your drawing on the satellite map, scaled by\nSigma's 2025 endurance log; the reference is Sigma's lap.");
	}
	if (Id == TEXT("fsf"))
	{
		return TEXT("FS France 2026: rebuilt from Tau's endurance log;\nthe reference is Tau's best lap there.");
	}
	return TEXT("FSG: the LTS centreline, as the site lies;\nthe reference is the LTS lap.");
}

void AFSLapVehiclePawn::ChooseMap(int32 Direction)
{
	ChosenMap = (ChosenMap + Direction + GetMapCount()) % GetMapCount();
	EnterMenu();   // the menu's background drives the chosen track
}

FString AFSLapVehiclePawn::GetLtsLabel() const
{
	if (Map > 0)
	{
		return UTF8_TO_TCHAR(ActiveTrack().refName);   // the car's own lap there, from its log
	}
	if (LtsShown.IsEmpty())
	{
		return TEXT("LTS lap");
	}
	return LtsShown == TEXT("pointMass") ? TEXT("LTS point m.") : (LtsShown == TEXT("dualTrack") ? TEXT("LTS 2-track") : TEXT("LTS 1-track"));
}

// FS Lap's setup as the LTS's parameters (config/homoLtsParameters.json of the LTS, in its units). The rest of the LTS
// vehicle (FAUmaxTauV2: tyre model, roll stiffness, powertrain map ...) stays the LTS's own; peak slip angle, brake
// force, torque vectoring and steering lock have no LTS parameter.
TArray<TPair<FString, double>> AFSLapVehiclePawn::LtsOverrides() const
{
	return {
		{ TEXT("driverMass"), Setup.mDrv }, { TEXT("carMass"), Setup.mCar }, { TEXT("cgHeight"), Setup.h * 1000 }, { TEXT("frontMassFraction"), Setup.wf * 100 },
		{ TEXT("clA"), Setup.ClA }, { TEXT("cdA"), Setup.CdA }, { TEXT("aeroBalance"), Setup.bal * 100 }, { TEXT("tireMu"), Setup.mu0 },
		{ TEXT("tireLoadSensitivity"), Setup.muExp }, { TEXT("frontRollMoment"), Setup.rollFront * 100 }, { TEXT("systemPower"), Setup.Pmax },
		{ TEXT("motorTorque"), Setup.Tm }, { TEXT("gearRatio"), Setup.G }, { TEXT("brakeBias"), Setup.brakeFront * 100 } };
}

void AFSLapVehiclePawn::RequestLts()
{
	if (LtsModel == 0)
	{
		Track.ltsT = StoredLtsT; Track.ltsS = StoredLtsS; Track.ltsLap = StoredLtsLap; Track.ltsScale = StoredLtsScale;
		Track.ltsSplit[0] = StoredLtsSplit[0]; Track.ltsSplit[1] = StoredLtsSplit[1];
		LtsShown.Empty();
		LtsAskedFor.Empty();
		Log.SetReference(ReferenceJson());
		return;
	}
	const TArray<TPair<FString, double>> Overrides = LtsOverrides();
	FString Key = FFSLapLts::Models[LtsModel];
	for (const TPair<FString, double>& O : Overrides)
	{
		Key += FString::Printf(TEXT("|%.6g"), O.Value);
	}
	if (Key != LtsAskedFor)
	{
		LtsAskedFor = Key;
		Lts.Request(LtsModel, Overrides);
	}
}

void AFSLapVehiclePawn::ApplyLts(const FFSLapLts::FLap& Lap)
{
	// the LTS lap from its own start, moved to the real start line as the stored one is (Track::refShift)
	Track.SetReference(Lap.Distance.GetData(), Lap.Time.GetData(), Lap.Distance.Num(), Lap.Length, Lap.LapTime);
	LtsShown = Lap.Model;
	Log.SetReference(ReferenceJson());
}

FString AFSLapVehiclePawn::KernelName(HoMoLap::Mode Mode) const
{
	return UsesAdtm(Mode) && *HoMoLap::AdtmSource() ? FString(TEXT("ADTM (MATLAB Coder), RK4 600 Hz: ")) + UTF8_TO_TCHAR(HoMoLap::AdtmSource()) : FString(TEXT("HoMoLapPhysics single track, 600 Hz"));
}

FString AFSLapVehiclePawn::SetupJson() const
{
	FString Json = FString::Printf(TEXT("{\"aeroPackage\": \"%s\", \"driverAssist\": %s"), PresetIndex < 0 ? TEXT("custom") : AeroPresets[PresetIndex].Name, bDriverAssist ? TEXT("true") : TEXT("false"));
	static const TCHAR* const Names[] = { TEXT("ClA"), TEXT("CdA"), TEXT("bal"), TEXT("mCar"), TEXT("mDrv"), TEXT("wf"), TEXT("h"), TEXT("Pmax"), TEXT("Tm"), TEXT("G"), TEXT("nmax"),
		TEXT("mu0"), TEXT("muExp"), TEXT("ap"), TEXT("brakeFront"), TEXT("Fb"), TEXT("rollFront"), TEXT("tv"), TEXT("delMax"), TEXT("driveShift") };
	const double Values[] = { Setup.ClA, Setup.CdA, Setup.bal, Setup.mCar, Setup.mDrv, Setup.wf, Setup.h, Setup.Pmax, Setup.Tm, Setup.G, Setup.nmax,
		Setup.mu0, Setup.muExp, Setup.ap, Setup.brakeFront, Setup.Fb, Setup.rollFront, Setup.tv, Setup.delMax, Setup.driveShift };
	static_assert(UE_ARRAY_COUNT(Names) == UE_ARRAY_COUNT(Values), "one name per value");
	for (int32 i = 0; i < UE_ARRAY_COUNT(Names); ++i)
	{
		Json += FString::Printf(TEXT(", \"%s\": %.6g"), Names[i], Values[i]);
	}
	return Json + TEXT("}");
}

FString AFSLapVehiclePawn::ReferenceJson() const
{
	if (Map > 0)
	{
		return FString::Printf(TEXT("{\"source\": \"%s's lap from its log (%s)\", \"lapTime_s\": %.4f}"), UTF8_TO_TCHAR(MapTrack(Map).refName), UTF8_TO_TCHAR(MapTrack(Map).name), MapTrack(Map).ltsLap);
	}
	return FString::Printf(TEXT("{\"source\": \"%s\", \"lapTime_s\": %.4f}"), LtsShown.IsEmpty() ? TEXT("stored LTS lap") : *(TEXT("LTS ") + LtsShown), Track.ltsLap);
}

void AFSLapVehiclePawn::CaptureBest()
{
	if (Flow != EFSLapFlow::Race || Simulation->laps.size() == SeenLaps)
	{
		return;
	}
	SeenLaps = Simulation->laps.size();
	const HoMoLap::LapResult& Lap = Simulation->laps.back();
	FBest& Best = Bests.FindOrAdd(CurrentKey);
	if (Lap.valid && (Best.Time <= 0 || Lap.time < Best.Time))
	{
		Best.Time = Lap.time;
		Best.Penalty = Lap.pen;
		Best.Split1 = Lap.split1;
		Best.Split2 = Lap.split2;
		Best.Ghost = Simulation->lastRec;
		BuildProgress(Best, ActiveTrack());
		if (!bAutopilot)   // the acceptance test's AI laps stay out of your records
		{
			SaveBest(CurrentKey, Best);
		}
	}
}

const AFSLapVehiclePawn::FBest& AFSLapVehiclePawn::CurrentBest() const
{
	static const FBest None;
	const FBest* Best = Bests.Find(CurrentKey);
	return Best ? *Best : None;
}

FString AFSLapVehiclePawn::MakeBestKey() const
{
	FString Key = FString::FromInt(static_cast<int32>(RaceMode));
	if (RaceMode == HoMoLap::Mode::Sim || RaceMode == HoMoLap::Mode::Arcade || RaceMode == HoMoLap::Mode::City)
	{
		Key += FString(TEXT("t")) + UTF8_TO_TCHAR(ActiveTrack().id);   // the city: Erlangen's laps apart from the generated city's before 2026-11-19   // the track; laps on the mirrored FSG track before 2026-11-16 had none and stay hidden
		if (RaceMode == HoMoLap::Mode::City)
		{
			Key += FString::Printf(TEXT("_%dm"), FMath::RoundToInt32(ActiveTrack().LEN));   // a city's circuit comes from the map data: a new one starts its own best lap
		}
	}
	for (const FSetupField& Field : SetupFields)
	{
		if (Field.Value == &HoMoLap::Setup::driveShift && Setup.driveShift == 0)
		{
			continue;   // laps from before this row (2026-12-15) keep their records
		}
		Key += FString::Printf(TEXT("_%.4f"), Setup.*Field.Value);
	}
	if (UsesAdtm(RaceMode) && Adtm)
	{
		Key += TEXT("_adtm");   // laps with the team's model are kept apart
	}
	if (bSil)
	{
		Key += TEXT("_sil");
	}
	return bDriverAssist ? Key : Key + TEXT("_noassist");   // assisted laps keep the records they already have
}

void AFSLapVehiclePawn::LoadBests()
{
	SaveData = Cast<UFSLapSave>(UGameplayStatics::LoadGameFromSlot(SaveSlot, 0));
	if (!SaveData)
	{
		SaveData = Cast<UFSLapSave>(UGameplayStatics::CreateSaveGameObject(UFSLapSave::StaticClass()));
		return;
	}
	for (const TPair<FString, FFSLapSavedLap>& Saved : SaveData->Laps)
	{
		FBest Best;
		Best.Time = Saved.Value.Time;
		Best.Penalty = Saved.Value.Penalty;
		Best.Split1 = Saved.Value.Split1;
		Best.Split2 = Saved.Value.Split2;
		for (int32 i = 0; i + 3 < Saved.Value.Ghost.Num(); i += 4)
		{
			Best.Ghost.push_back({ Saved.Value.Ghost[i], Saved.Value.Ghost[i + 1], Saved.Value.Ghost[i + 2], Saved.Value.Ghost[i + 3] });
		}
		if (Saved.Key.Mid(1, 1) == TEXT("c"))
		{
			continue;   // a removed real city (c1 Erlangen, c2 Nuernberg): left in the save file, not shown
		}
		const FString TrackId = Saved.Key.Mid(1, 1) == TEXT("t") ? Saved.Key.Mid(2).Left(Saved.Key.Mid(2).Find(TEXT("_"))) : FString(TEXT("fsg"));
		BuildProgress(Best, FCString::Atoi(*Saved.Key) == static_cast<int32>(HoMoLap::Mode::City) ? CityTrack : MapTrack(FindMap(*TrackId)));
		Bests.Add(Saved.Key, MoveTemp(Best));
	}
}

void AFSLapVehiclePawn::BuildProgress(FBest& Best, const HoMoLap::Track& OnTrack) const
{
	Best.Progress.clear();
	Best.Progress.reserve(Best.Ghost.size());
	double Laps = 0, Last = 0;
	for (const HoMoLap::GhostPoint& Point : Best.Ghost)
	{
		const double S = OnTrack.NearestPoint(Point.x, Point.y).s;
		if (!Best.Progress.empty() && S < Last - OnTrack.LEN / 2)
		{
			Laps += OnTrack.LEN;   // past the line
		}
		Last = S;
		Best.Progress.push_back(FMath::Max(S + Laps, Best.Progress.empty() ? 0.0 : Best.Progress.back()));
	}
}

bool AFSLapVehiclePawn::GetGapToBest(double& Gap) const
{
	const FBest& Best = CurrentBest();
	if (Best.Time <= 0 || Best.Progress.size() < 2 || !Simulation->IsLapActive())
	{
		return false;
	}
	const double At = Simulation->LapProgress();
	const size_t Hi = FMath::Clamp<size_t>(std::upper_bound(Best.Progress.begin(), Best.Progress.end(), At) - Best.Progress.begin(), 1, Best.Progress.size() - 1);
	const double A = Best.Progress[Hi - 1], B = Best.Progress[Hi];
	const double F = B > A ? FMath::Clamp((At - A) / (B - A), 0.0, 1.0) : 0.0;
	const double GhostTime = Best.Ghost[Hi - 1].t + (Best.Ghost[Hi].t - Best.Ghost[Hi - 1].t) * F;
	Gap = Simulation->CurrentLapTime() + Simulation->CurrentLapPenalty() - GhostTime - Best.Penalty;
	return true;
}

void AFSLapVehiclePawn::SaveBest(const FString& Key, const FBest& Best)
{
	FFSLapSavedLap& Saved = SaveData->Laps.FindOrAdd(Key);
	Saved.Time = Best.Time;
	Saved.Penalty = Best.Penalty;
	Saved.Split1 = Best.Split1;
	Saved.Split2 = Best.Split2;
	Saved.Ghost.Reset(Best.Ghost.size() * 4);
	for (const HoMoLap::GhostPoint& Point : Best.Ghost)
	{
		Saved.Ghost.Append({ Point.t, Point.x, Point.y, Point.h });
	}
	UGameplayStatics::SaveGameToSlot(SaveData, SaveSlot, 0);
}

void AFSLapVehiclePawn::UpdateGhosts()
{
	const bool bLapOn = Flow == EFSLapFlow::Race && RaceMode != HoMoLap::Mode::Free && RaceMode != HoMoLap::Mode::City && Simulation->IsLapActive();   // the street canyons' exposure burns a ghost out to a white blob
	const double LapTime = Simulation->CurrentLapTime();
	const auto Place = [this](USceneComponent* Ghost, bool bShow, double X, double Y, double H)
	{
		const FVector At(X * MetersToCentimeters, Y * MetersToCentimeters, GroundAt(X, Y) * MetersToCentimeters);
		const bool bVisible = bShow && !(CameraView != 0 && FVector::Dist2D(At, GetActorLocation()) < 1500);   // from the cockpit, a ghost this close fills the whole view
		Ghost->SetVisibility(bVisible, true);
		if (bVisible)
		{
			Ghost->SetWorldLocationAndRotation(At, GroundAttitude(X, Y, H));
		}
	};

	const bool bShowLts = bLapOn && !ActiveTrack().ltsT.empty() && LapTime <= ActiveTrack().ltsLap;
	const HoMoLap::Pose LtsPose = bShowLts ? ActiveTrack().PoseAt(ActiveTrack().LtsDistAt(LapTime)) : HoMoLap::Pose{ 0, 0, 0 };
	Place(GhostLts, bShowLts, LtsPose.x, LtsPose.y, LtsPose.h);

	const std::vector<HoMoLap::GhostPoint>& Points = CurrentBest().Ghost;
	const bool bShowBest = bLapOn && Points.size() >= 2 && LapTime <= Points.back().t;
	if (!bShowBest)
	{
		GhostBest->SetVisibility(false, true);
		return;
	}
	const auto Next = std::upper_bound(Points.begin(), Points.end(), LapTime, [](double Value, const HoMoLap::GhostPoint& Point) { return Value < Point.t; });
	const size_t Index = FMath::Clamp<size_t>(Next - Points.begin(), 1, Points.size() - 1);
	const HoMoLap::GhostPoint& A = Points[Index - 1];
	const HoMoLap::GhostPoint& B = Points[Index];
	const double F = FMath::Clamp((LapTime - A.t) / FMath::Max(B.t - A.t, 1e-6), 0.0, 1.0);
	Place(GhostBest, true, A.x + (B.x - A.x) * F, A.y + (B.y - A.y) * F, A.h + FMath::UnwindRadians(B.h - A.h) * F);
}

void AFSLapVehiclePawn::UpdateVisuals()
{
	const HoMoLap::Car& Car = Simulation->c;
	const float SteerAngle = FMath::RadiansToDegrees(static_cast<float>(Car.delta));
	WheelRotation = FMath::Fmod(WheelRotation - FMath::RadiansToDegrees(static_cast<float>(Car.vx * GetWorld()->GetDeltaSeconds() / Simulation->C.R)), 360.0f);
	// the web game's lean angles, on a sprung body (it dives, settles and rolls instead of following every force); larger in arcade
	const float DeltaSeconds = FMath::Min(GetWorld()->GetDeltaSeconds(), 0.05f);
	const float Gain = RaceMode == HoMoLap::Mode::Sim ? 1.0f : 1.7f;
	const float PitchTarget = FMath::RadiansToDegrees(FMath::Clamp(static_cast<float>(Car.axp) * 0.0012f * Gain, -0.04f * Gain, 0.04f * Gain));
	const float RollTarget = FMath::RadiansToDegrees(FMath::Clamp(-static_cast<float>(Car.ayp) * 0.0016f * Gain, -0.06f * Gain, 0.06f * Gain));
	const auto Spring = [DeltaSeconds](float& Value, float& Rate, float Target)
	{
		Rate += (140.0f * (Target - Value) - 13.0f * Rate) * DeltaSeconds;
		Value += Rate * DeltaSeconds;
	};
	Spring(BodyPitch, BodyPitchRate, PitchTarget);
	Spring(BodyRoll, BodyRollRate, RollTarget);
	SetActorLocationAndRotation(
		FVector(Car.x * MetersToCentimeters, Car.y * MetersToCentimeters, Car.z * MetersToCentimeters),
		GroundAttitude(Car.x, Car.y, Car.h));
	Body->SetRelativeRotation(CameraView == 1 ? FRotator::ZeroRotator : FRotator(BodyPitch, 0, BodyRoll));   // the driver's view: the cockpit holds still around the eye too
	SteeringWheel->SetRelativeRotation(FRotator(SteeringWheelTilt, 0, static_cast<float>(Car.st) * (Car.direct ? CarLock : SteeringWheelTravel)));
	WheelFL->SetRelativeRotation(FRotator(WheelRotation, SteerAngle, 0));
	WheelFR->SetRelativeRotation(FRotator(WheelRotation, SteerAngle, 0));
	CadHubFL->SetRelativeRotation(FRotator(0, SteerAngle, 0));
	CadHubFR->SetRelativeRotation(FRotator(0, SteerAngle, 0));
	WheelRL->SetRelativeRotation(FRotator(WheelRotation, 0, 0));
	WheelRR->SetRelativeRotation(FRotator(WheelRotation, 0, 0));
}

void AFSLapVehiclePawn::UpdateCones()
{
	const bool bFree = RaceMode == HoMoLap::Mode::Free, bCity = RaceMode == HoMoLap::Mode::City;
	for (int32 i = 0; i < Cones.Num(); ++i)
	{
		const int32 k = Cones[i].Index;
		const bool bHere = !bCity && Cones[i].Map == Map;   // only the active track's cones stand
		const char Wanted = (!bHere || (MapTrack(Cones[i].Map).cones[k].freeOnly && !bFree)) ? 2 : (Simulation->coneDown[k] ? 1 : 0);
		if (Wanted == Cones[i].State)
		{
			continue;
		}
		if (Wanted == 1 && Cones[i].State == 0 && Flow == EFSLapFlow::Race)
		{
			UGameplayStatics::PlaySound2D(this, ConeHitSound);
		}
		FTransform Transform = Cones[i].Upright;
		if (Wanted == 1)
		{
			Transform.ConcatenateRotation(FRotator(0, 0, 90).Quaternion());
			Transform.AddToTranslation(FVector(0, 0, 11));
		}
		else if (Wanted == 2)
		{
			Transform.SetScale3D(FVector::ZeroVector);
		}
		Cones[i].Set->UpdateInstanceTransform(Cones[i].Instance, Transform, /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/true);
		Cones[i].State = Wanted;
	}
}

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/EngineBaseTypes.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Ship/OSModuleActor.h"
#include "Ship/OSModuleDataAsset.h"
#include "Ship/OSShipBuilder.h"
#include "UObject/Package.h"

namespace
{
	struct FOSShipTestFixture
	{
		UWorld* World = nullptr;
		AOSShipBuilder* Builder = nullptr;
		UOSModuleDataAsset* Cockpit = nullptr;
		UOSModuleDataAsset* Generator = nullptr;
		UOSModuleDataAsset* Thruster = nullptr;
		UOSModuleDataAsset* LongArmor = nullptr;

		bool Setup()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			if (!World)
			{
				return false;
			}
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();

			Builder = World->SpawnActor<AOSShipBuilder>(AOSShipBuilder::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
			if (!Builder)
			{
				Teardown();
				return false;
			}

			Cockpit = NewObject<UOSModuleDataAsset>(GetTransientPackage());
			Cockpit->ModuleId = TEXT("TestCockpit");
			Cockpit->Category = EOSModuleCategory::Interior;
			Cockpit->Mass = 200.0f;
			Cockpit->MaxHP = 400.0f;
			Cockpit->PowerGeneration = 0.0f;
			Cockpit->PowerConsumption = 10.0f;

			Generator = NewObject<UOSModuleDataAsset>(GetTransientPackage());
			Generator->ModuleId = TEXT("TestGenerator");
			Generator->Category = EOSModuleCategory::Generator;
			Generator->Mass = 300.0f;
			Generator->MaxHP = 350.0f;
			Generator->PowerGeneration = 100.0f;
			Generator->PowerConsumption = 0.0f;

			Thruster = NewObject<UOSModuleDataAsset>(GetTransientPackage());
			Thruster->ModuleId = TEXT("TestThruster");
			Thruster->Category = EOSModuleCategory::Thruster;
			Thruster->Mass = 150.0f;
			Thruster->MaxHP = 200.0f;
			Thruster->PowerGeneration = 0.0f;
			Thruster->PowerConsumption = 20.0f;
			Thruster->LocalThrustDirection = FVector(1.0f, 0.0f, 0.0f);
			Thruster->ThrustForce = 5000.0f;

			LongArmor = NewObject<UOSModuleDataAsset>(GetTransientPackage());
			LongArmor->ModuleId = TEXT("TestLongArmor");
			LongArmor->Category = EOSModuleCategory::Armor;
			LongArmor->GridSize = FIntVector(2, 1, 1);
			LongArmor->Mass = 400.0f;
			LongArmor->MaxHP = 800.0f;
			LongArmor->PowerGeneration = 0.0f;
			LongArmor->PowerConsumption = 0.0f;
			LongArmor->CargoCapacity = 250.0f;

			Builder->RegisterModuleData(Cockpit);
			Builder->RegisterModuleData(Generator);
			Builder->RegisterModuleData(Thruster);
			Builder->RegisterModuleData(LongArmor);
			return true;
		}

		void Teardown()
		{
			if (Builder)
			{
				Builder->ClearAllModules();
				Builder = nullptr;
			}
			if (World)
			{
				World->DestroyWorld(false);
				World = nullptr;
			}
		}

		~FOSShipTestFixture()
		{
			Teardown();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FOSShipGridAndStatsTest,
	"OutlineSquadron.Ship.GridAndStats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FOSShipGridAndStatsTest::RunTest(const FString& Parameters)
{
	FOSShipTestFixture Fixture;
	if (!TestTrue(TEXT("Setup transient ship builder world"), Fixture.Setup()))
	{
		return false;
	}

	AOSShipBuilder* Builder = Fixture.Builder;
	FString FailReason;

	constexpr int32 InvalidId = INDEX_NONE;

	// 1. Place cockpit at origin
	const int32 CockpitId = Builder->TryPlaceModule(TEXT("TestCockpit"), FIntVector(0, 0, 0), 0, FailReason);
	TestNotEqual(TEXT("Cockpit placed at origin"), CockpitId, InvalidId);

	// 2. Reject overlap on occupied cell
	const int32 OverlapId = Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(0, 0, 0), 0, FailReason);
	TestEqual(TEXT("Overlapping placement rejected"), OverlapId, InvalidId);

	// 3. Reject non-adjacent floating module
	const int32 FloatingId = Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(5, 0, 0), 0, FailReason);
	TestEqual(TEXT("Floating non-adjacent module rejected"), FloatingId, InvalidId);

	// 4. Attach generator and forward thruster -> flight ready
	const int32 GenId = Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(-1, 0, 0), 0, FailReason);
	const int32 FwdThrusterId = Builder->TryPlaceModule(TEXT("TestThruster"), FIntVector(-2, 0, 0), 0, FailReason);
	TestNotEqual(TEXT("Generator placed"), GenId, InvalidId);
	TestNotEqual(TEXT("Forward thruster placed"), FwdThrusterId, InvalidId);

	const FOSShipStats& BasicStats = Builder->GetCurrentStats();
	TestEqual(TEXT("ModuleCount == 3"), BasicStats.ModuleCount, 3);
	TestNearlyEqual(TEXT("TotalMass == 650"), BasicStats.TotalMass, 650.0f);
	TestNearlyEqual(TEXT("NetPower == 70"), BasicStats.NetPower, 70.0f);
	TestNearlyEqual(TEXT("Forward thrust (+X) == 5000"), BasicStats.ThrustPositive.X, 5000.0);
	TestNearlyEqual(TEXT("Reverse thrust (-X) == 0"), BasicStats.ThrustNegative.X, 0.0);
	TestTrue(TEXT("Has cockpit"), BasicStats.bHasCockpit);
	TestTrue(TEXT("Valid for flight"), BasicStats.bIsValidForFlight);

	// 5. Rotated thrusters map into reverse (-X) and right (+Y) thrust axes
	const int32 RevThrusterId = Builder->TryPlaceModule(TEXT("TestThruster"), FIntVector(0, 1, 0), 2, FailReason);
	const int32 RightThrusterId = Builder->TryPlaceModule(TEXT("TestThruster"), FIntVector(0, -1, 0), 1, FailReason);
	TestNotEqual(TEXT("Reverse thruster placed (YawSteps=2)"), RevThrusterId, InvalidId);
	TestNotEqual(TEXT("Right thruster placed (YawSteps=1)"), RightThrusterId, InvalidId);
	TestNearlyEqual(TEXT("Reverse thrust (-X) == 5000"), Builder->GetCurrentStats().ThrustNegative.X, 5000.0);
	TestNearlyEqual(TEXT("Right thrust (+Y) == 5000"), Builder->GetCurrentStats().ThrustPositive.Y, 5000.0);

	// 6. Multi-cell 2x1x1 module footprint rotates cleanly to 1x2x1 at YawSteps=1
	TestEqual(TEXT("Unrotated GridSize"), Fixture.LongArmor->GetRotatedGridSize(0), FIntVector(2, 1, 1));
	TestEqual(TEXT("Rotated 90deg GridSize"), Fixture.LongArmor->GetRotatedGridSize(1), FIntVector(1, 2, 1));
	const int32 ArmorId = Builder->TryPlaceModule(TEXT("TestLongArmor"), FIntVector(1, 0, 0), 1, FailReason);
	TestNotEqual(TEXT("Rotated 1x2x1 armor placed at (1,0,0) occupying (1,0,0)&(1,1,0)"), ArmorId, InvalidId);
	TestEqual(TEXT("Second cell (1,1,0) blocked by multi-cell armor"),
		Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(1, 1, 0), 0, FailReason), InvalidId);

	// 7. Removing forward thruster invalidates flight readiness
	TestTrue(TEXT("Remove forward thruster by cell"), Builder->RemoveModuleAtCell(FIntVector(-2, 0, 0)));
	TestNearlyEqual(TEXT("Forward thrust drops to 0"), Builder->GetCurrentStats().ThrustPositive.X, 0.0);
	TestFalse(TEXT("Ship no longer valid for flight without forward thrust"), Builder->GetCurrentStats().bIsValidForFlight);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FOSShipPartDamageTest,
	"OutlineSquadron.Ship.PartDamageAndPowerLoss",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FOSShipPartDamageTest::RunTest(const FString& Parameters)
{
	FOSShipTestFixture Fixture;
	if (!TestTrue(TEXT("Setup transient ship builder world"), Fixture.Setup()))
	{
		return false;
	}

	AOSShipBuilder* Builder = Fixture.Builder;
	FString FailReason;

	Builder->TryPlaceModule(TEXT("TestCockpit"), FIntVector(0, 0, 0), 0, FailReason);
	const int32 GenId = Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(-1, 0, 0), 0, FailReason);
	Builder->TryPlaceModule(TEXT("TestThruster"), FIntVector(-2, 0, 0), 0, FailReason);

	TestTrue(TEXT("Initially flight ready"), Builder->GetCurrentStats().bIsValidForFlight);

	AOSModuleActor* GenActor = Builder->FindModuleActorById(GenId);
	if (!TestNotNull(TEXT("Find spawned generator actor"), GenActor))
	{
		return false;
	}

	// Destroy generator -> automatic stats recalculation disables flight readiness
	GenActor->ApplyModuleDamage(9999.0f);
	TestTrue(TEXT("Generator marked destroyed"), GenActor->IsDestroyed());
	TestNearlyEqual(TEXT("PowerGenerated drops to 0"), Builder->GetCurrentStats().PowerGenerated, 0.0f);
	TestTrue(TEXT("NetPower becomes negative"), Builder->GetCurrentStats().NetPower < 0.0f);
	TestFalse(TEXT("Flight readiness disabled when power is negative"), Builder->GetCurrentStats().bIsValidForFlight);
	TestNearlyEqual(TEXT("Destroyed husk mass still counts"), Builder->GetCurrentStats().TotalMass, 650.0f);

	// Repair generator -> recalculation restores power & flight readiness
	GenActor->RepairModule(50.0f);
	Builder->RecalculateStats();
	TestFalse(TEXT("Generator no longer destroyed after repair"), GenActor->IsDestroyed());
	TestNearlyEqual(TEXT("PowerGenerated restored to 100"), Builder->GetCurrentStats().PowerGenerated, 100.0f);
	TestTrue(TEXT("Flight readiness restored after repair"), Builder->GetCurrentStats().bIsValidForFlight);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FOSShipBlueprintJsonRoundTripTest,
	"OutlineSquadron.Ship.BlueprintJsonRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FOSShipBlueprintJsonRoundTripTest::RunTest(const FString& Parameters)
{
	FOSShipTestFixture Fixture;
	if (!TestTrue(TEXT("Setup transient ship builder world"), Fixture.Setup()))
	{
		return false;
	}

	AOSShipBuilder* Builder = Fixture.Builder;
	FString FailReason;

	Builder->TryPlaceModule(TEXT("TestCockpit"), FIntVector(0, 0, 0), 0, FailReason);
	Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(-1, 0, 0), 0, FailReason);
	Builder->TryPlaceModule(TEXT("TestThruster"), FIntVector(-2, 0, 0), 0, FailReason);
	Builder->TryPlaceModule(TEXT("TestLongArmor"), FIntVector(0, 1, 0), 0, FailReason);

	const FOSShipStats OriginalStats = Builder->GetCurrentStats();

	FString ExportedJson;
	TestTrue(TEXT("Export blueprint JSON succeeds"), Builder->ExportBlueprintToJson(ExportedJson));
	TestFalse(TEXT("Exported JSON is non-empty"), ExportedJson.IsEmpty());

	Builder->ClearAllModules();
	TestEqual(TEXT("Cleared builder has 0 modules"), Builder->GetPlacedModuleCount(), 0);

	FString ImportError;
	TestTrue(TEXT("Import blueprint JSON succeeds"), Builder->ImportBlueprintFromJson(ExportedJson, ImportError));

	const FOSShipStats RestoredStats = Builder->GetCurrentStats();
	TestEqual(TEXT("Restored ModuleCount matches"), RestoredStats.ModuleCount, OriginalStats.ModuleCount);
	TestNearlyEqual(TEXT("Restored TotalMass matches"), RestoredStats.TotalMass, OriginalStats.TotalMass);
	TestNearlyEqual(TEXT("Restored NetPower matches"), RestoredStats.NetPower, OriginalStats.NetPower);
	TestNearlyEqual(TEXT("Restored Forward Thrust matches"), RestoredStats.ThrustPositive.X, OriginalStats.ThrustPositive.X);
	TestNearlyEqual(TEXT("Restored Cargo matches"), RestoredStats.TotalCargoCapacity, OriginalStats.TotalCargoCapacity);
	TestEqual(TEXT("Restored Flight Readiness matches"), RestoredStats.bIsValidForFlight, OriginalStats.bIsValidForFlight);

	// Malformed JSON must fail cleanly without crashing
	AddExpectedError(TEXT("Failed to parse ship blueprint JSON"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Invalid JSON rejected safely"), Builder->ImportBlueprintFromJson(TEXT("{not valid json"), ImportError));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FOSShipMirrorShiftCenterTest,
	"OutlineSquadron.Ship.MirrorShiftAndCenter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FOSShipMirrorShiftCenterTest::RunTest(const FString& Parameters)
{
	FOSShipTestFixture Fixture;
	if (!TestTrue(TEXT("Setup transient ship builder world"), Fixture.Setup()))
	{
		return false;
	}

	AOSShipBuilder* Builder = Fixture.Builder;
	FString FailReason;
	constexpr int32 InvalidId = INDEX_NONE;

	// 1. Placing on Y=0 hangar center axis places exactly 1 module (no self-overlap duplicate).
	int32 PrimaryId = InvalidId;
	int32 MirrorId = InvalidId;
	TestTrue(TEXT("Center-axis cell overlaps its own mirror"),
		Builder->DoesPlacementOverlapMirror(TEXT("TestCockpit"), FIntVector(0, 0, 0), 0));
	const int32 CenterCount = Builder->TryPlaceModuleMirrored(TEXT("TestCockpit"), FIntVector(0, 0, 0), 0, PrimaryId, MirrorId, FailReason);
	TestEqual(TEXT("Center-axis mirror placement spawns 1 module"), CenterCount, 1);
	TestNotEqual(TEXT("Primary center cockpit valid"), PrimaryId, InvalidId);
	TestEqual(TEXT("No duplicate mirror on center axis"), MirrorId, InvalidId);

	// 2. Off-center thruster (Yaw=1 -> +Y) mirrors to (0,-1,0) with Yaw=3 (-Y), giving symmetric +Y and -Y thrust.
	const int32 ThrusterCount = Builder->TryPlaceModuleMirrored(TEXT("TestThruster"), FIntVector(0, 1, 0), 1, PrimaryId, MirrorId, FailReason);
	TestEqual(TEXT("Off-center mirror placement spawns 2 thrusters"), ThrusterCount, 2);
	TestNotEqual(TEXT("Primary thruster valid"), PrimaryId, InvalidId);
	TestNotEqual(TEXT("Mirror thruster valid"), MirrorId, InvalidId);
	TestNearlyEqual(TEXT("Symmetric +Y thrust == 5000"), Builder->GetCurrentStats().ThrustPositive.Y, 5000.0);
	TestNearlyEqual(TEXT("Symmetric -Y thrust == 5000"), Builder->GetCurrentStats().ThrustNegative.Y, 5000.0);

	// 3. Multi-cell 1x2x1 (TestLongArmor rotated Yaw=1) at (0,2,0) occupying Y=[2,3] mirrors to (0,-3,0) occupying Y=[-3,-2].
	FIntVector MirrorOrigin = FIntVector::ZeroValue;
	uint8 MirrorYaw = 0;
	Builder->ComputeMirroredPlacement(TEXT("TestLongArmor"), FIntVector(0, 2, 0), 1, MirrorOrigin, MirrorYaw);
	TestEqual(TEXT("Multi-cell mirror origin is (0,-3,0)"), MirrorOrigin, FIntVector(0, -3, 0));
	TestEqual(TEXT("Multi-cell mirror yaw is 3"), static_cast<int32>(MirrorYaw), 3);

	const int32 ArmorCount = Builder->TryPlaceModuleMirrored(TEXT("TestLongArmor"), FIntVector(0, 2, 0), 1, PrimaryId, MirrorId, FailReason);
	TestEqual(TEXT("Multi-cell mirror placement spawns 2 armors"), ArmorCount, 2);
	TestEqual(TEXT("Total placed count == 5"), Builder->GetPlacedModuleCount(), 5);

	// 4. Mirror delete removes both primary and mirror counterparts together.
	const int32 RemovedArmors = Builder->RemoveModuleAtCellMirrored(FIntVector(0, 3, 0));
	TestEqual(TEXT("Mirrored delete removes both multi-cell armors"), RemovedArmors, 2);
	TestEqual(TEXT("Remaining placed count == 3"), Builder->GetPlacedModuleCount(), 3);

	// 5. ShiftAllModules moves entire ship, updates bounds, actor world location, and cached Placement.GridOrigin.
	TestTrue(TEXT("Shift ship by (+4, +3, 0)"), Builder->ShiftAllModules(FIntVector(4, 3, 0), FailReason));

	FIntVector MinCell = FIntVector::ZeroValue;
	FIntVector MaxCell = FIntVector::ZeroValue;
	TestTrue(TEXT("GetShipGridBounds succeeds"), Builder->GetShipGridBounds(MinCell, MaxCell));
	TestEqual(TEXT("Shifted MinCell == (4, 2, 0)"), MinCell, FIntVector(4, 2, 0));
	TestEqual(TEXT("Shifted MaxCell == (4, 4, 0)"), MaxCell, FIntVector(4, 4, 0));

	// Extend ship to span X=[4..6], Y=[2..4], Z=[0..2] (3x3x3 bounding box).
	Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(5, 3, 0), 0, FailReason);
	const int32 TallBlockId = Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(6, 3, 0), 0, FailReason);
	TestNotEqual(TEXT("Extended ship nose placed"), TallBlockId, InvalidId);
	Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(6, 3, 1), 0, FailReason);
	Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(6, 3, 2), 0, FailReason);

	// Out-of-bounds shift must fail cleanly without mutating bounds.
	FIntVector PreFailMin, PreFailMax;
	Builder->GetShipGridBounds(PreFailMin, PreFailMax);
	TestFalse(TEXT("Out-of-bounds shift rejected"), Builder->ShiftAllModules(FIntVector(100, 0, 0), FailReason));
	FIntVector PostFailMin, PostFailMax;
	Builder->GetShipGridBounds(PostFailMin, PostFailMax);
	TestEqual(TEXT("Bounds unchanged after rejected shift (Min)"), PostFailMin, PreFailMin);
	TestEqual(TEXT("Bounds unchanged after rejected shift (Max)"), PostFailMax, PreFailMax);

	// 6. CenterShipInGrid (default bCenterZ=false) aligns enclosing X/Y rectangle [4..6] x [2..4] to [-1..1] x [-1..1] and keeps Z=[0..2].
	TestTrue(TEXT("CenterShipInGrid (XY) succeeds"), Builder->CenterShipInGrid(FailReason, false));
	Builder->GetShipGridBounds(MinCell, MaxCell);
	TestEqual(TEXT("Centered MinCell == (-1, -1, 0)"), MinCell, FIntVector(-1, -1, 0));
	TestEqual(TEXT("Centered MaxCell == (1, 1, 2)"), MaxCell, FIntVector(1, 1, 2));

	// Verify moved actor cached placement and world transform match new GridOrigin (1, 0, 0) for TallBlockId.
	AOSModuleActor* MovedNoseActor = Builder->FindModuleActorById(TallBlockId);
	if (TestNotNull(TEXT("Find shifted nose module actor"), MovedNoseActor))
	{
		TestEqual(TEXT("Actor cached GridOrigin updated to (1, 0, 0)"), MovedNoseActor->GetPlacement().GridOrigin, FIntVector(1, 0, 0));
		const FVector ExpectedWorld = Builder->GridToWorldCenter(FIntVector(1, 0, 0), FIntVector(1, 1, 1));
		TestTrue(TEXT("Actor world location matches shifted grid cell"),
			MovedNoseActor->GetActorLocation().Equals(ExpectedWorld, 0.1));
	}

	// 7. CenterShipInGrid with bCenterZ=true also centers Z=[0..2] -> [-1..1].
	TestTrue(TEXT("CenterShipInGrid (XYZ) succeeds"), Builder->CenterShipInGrid(FailReason, true));
	Builder->GetShipGridBounds(MinCell, MaxCell);
	TestEqual(TEXT("XYZ Centered MinCell == (-1, -1, -1)"), MinCell, FIntVector(-1, -1, -1));
	TestEqual(TEXT("XYZ Centered MaxCell == (1, 1, 1)"), MaxCell, FIntVector(1, 1, 1));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FOSShipUndoRedoTest,
	"OutlineSquadron.Ship.UndoRedoAndClear",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FOSShipUndoRedoTest::RunTest(const FString& Parameters)
{
	FOSShipTestFixture Fixture;
	if (!TestTrue(TEXT("Setup transient ship builder world"), Fixture.Setup()))
	{
		return false;
	}

	AOSShipBuilder* Builder = Fixture.Builder;
	FString FailReason;
	constexpr int32 InvalidId = INDEX_NONE;

	TestFalse(TEXT("Initially cannot undo"), Builder->CanUndo());
	TestFalse(TEXT("Initially cannot redo"), Builder->CanRedo());

	// Step 1: Place cockpit -> UndoCount == 1
	TestNotEqual(TEXT("Place cockpit"), Builder->TryPlaceModule(TEXT("TestCockpit"), FIntVector(0, 0, 0), 0, FailReason), InvalidId);
	TestEqual(TEXT("UndoCount == 1 after single place"), Builder->GetUndoCount(), 1);

	// Rejected overlap must NOT push a bogus undo snapshot
	TestEqual(TEXT("Overlap rejected"), Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(0, 0, 0), 0, FailReason), InvalidId);
	TestEqual(TEXT("UndoCount still == 1 after rejected place"), Builder->GetUndoCount(), 1);

	// Step 2: Atomic mirror placement (2 thrusters in 1 undo step) -> UndoCount == 2
	int32 PrimaryId = InvalidId;
	int32 MirrorId = InvalidId;
	TestEqual(TEXT("Mirror place 2 thrusters"),
		Builder->TryPlaceModuleMirrored(TEXT("TestThruster"), FIntVector(0, 1, 0), 1, PrimaryId, MirrorId, FailReason), 2);
	TestEqual(TEXT("UndoCount == 2 after atomic mirror place"), Builder->GetUndoCount(), 2);
	TestEqual(TEXT("PlacedCount == 3"), Builder->GetPlacedModuleCount(), 3);

	// Step 3: Shift ship by (+3, 0, 0) -> UndoCount == 3
	TestTrue(TEXT("Shift ship +3X"), Builder->ShiftAllModules(FIntVector(3, 0, 0), FailReason));
	TestEqual(TEXT("UndoCount == 3 after shift"), Builder->GetUndoCount(), 3);

	// Rejected out-of-bounds shift must NOT push undo snapshot
	TestFalse(TEXT("Out-of-bounds shift rejected"), Builder->ShiftAllModules(FIntVector(100, 0, 0), FailReason));
	TestEqual(TEXT("UndoCount still == 3 after rejected shift"), Builder->GetUndoCount(), 3);

	// Step 4: Clear all modules -> UndoCount == 4, PlacedCount == 0
	Builder->ClearAllModules();
	TestEqual(TEXT("PlacedCount == 0 after clear"), Builder->GetPlacedModuleCount(), 0);
	TestEqual(TEXT("UndoCount == 4 after clear"), Builder->GetUndoCount(), 4);

	// Undo #1 (Ctrl+Z): recovers all 3 shifted modules from Clear!
	TestTrue(TEXT("Undo clear succeeds"), Builder->Undo());
	TestEqual(TEXT("PlacedCount restored to 3"), Builder->GetPlacedModuleCount(), 3);
	TestEqual(TEXT("RedoCount == 1"), Builder->GetRedoCount(), 1);
	FIntVector MinCell, MaxCell;
	Builder->GetShipGridBounds(MinCell, MaxCell);
	TestEqual(TEXT("Restored shifted MinCell.X == 3"), MinCell.X, 3);

	// Undo #2: reverts shift back to X == 0
	TestTrue(TEXT("Undo shift succeeds"), Builder->Undo());
	Builder->GetShipGridBounds(MinCell, MaxCell);
	TestEqual(TEXT("Reverted unshifted MinCell.X == 0"), MinCell.X, 0);
	TestEqual(TEXT("RedoCount == 2"), Builder->GetRedoCount(), 2);

	// Undo #3: reverts BOTH mirrored thrusters atomically!
	TestTrue(TEXT("Undo atomic mirror place succeeds"), Builder->Undo());
	TestEqual(TEXT("PlacedCount drops from 3 to 1 atomically"), Builder->GetPlacedModuleCount(), 1);
	TestNearlyEqual(TEXT("Y thrust returns to 0"), Builder->GetCurrentStats().ThrustPositive.Y, 0.0);

	// Redo #1 (Ctrl+X): restores BOTH mirrored thrusters atomically!
	TestTrue(TEXT("Redo atomic mirror place succeeds"), Builder->Redo());
	TestEqual(TEXT("PlacedCount restored to 3 atomically"), Builder->GetPlacedModuleCount(), 3);
	TestNearlyEqual(TEXT("Restored +Y thrust == 5000"), Builder->GetCurrentStats().ThrustPositive.Y, 5000.0);
	TestNearlyEqual(TEXT("Restored -Y thrust == 5000"), Builder->GetCurrentStats().ThrustNegative.Y, 5000.0);

	// Redo #2: re-applies shift to X == 3
	TestTrue(TEXT("Redo shift succeeds"), Builder->Redo());
	Builder->GetShipGridBounds(MinCell, MaxCell);
	TestEqual(TEXT("Redone shifted MinCell.X == 3"), MinCell.X, 3);
	TestEqual(TEXT("RedoCount == 1 (Clear still on redo stack)"), Builder->GetRedoCount(), 1);

	// Performing a new edit clears Redo stack cleanly
	TestNotEqual(TEXT("New placement branches history"),
		Builder->TryPlaceModule(TEXT("TestGenerator"), FIntVector(2, 0, 0), 0, FailReason), InvalidId);
	TestFalse(TEXT("Redo stack cleared after new edit"), Builder->CanRedo());

	return true;
}

#endif

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Ship/OSShipTypes.h"
#include "OSShipBuilderPlayerController.generated.h"

class AActor;
class AOSModuleActor;
class AOSShipBuilder;
class AOSShipBuilderPawn;
class UArrowComponent;
class UMaterialInstanceDynamic;
class UOSModuleDataAsset;
class USceneComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EOSRadialMenuState : uint8
{
	Closed        UMETA(DisplayName = "Closed"),
	CategoryRing  UMETA(DisplayName = "Category Ring"),
	ModuleRing    UMETA(DisplayName = "Module Ring")
};

UENUM(BlueprintType)
enum class EOSClearConfirmChoice : uint8
{
	None    UMETA(DisplayName = "None"),
	Confirm UMETA(DisplayName = "Confirm"),
	Cancel  UMETA(DisplayName = "Cancel")
};

/**
 * Interactive 3D ship assembly controller using WASD + Mouse free-fly camera.
 * Controls:
 *   Mouse Move      : Look around (360 deg free camera)
 *   W/A/S/D         : Fly forward / left / backward / right
 *   Space / C       : Fly up / down
 *   LeftShift       : Speed boost (2.5x)
 *   LMB             : Place selected module (or enter hovered category while holding Q)
 *   RMB             : Delete targeted module (or return to category ring while holding Q)
 *   MMB (WheelClick): Eyedropper - select the module currently aimed at by crosshair
 *   Wheel Down / Up : Rotate module clockwise (+90 deg) / counter-clockwise (-90 deg)
 *   Q (Hold)        : Warframe-style 2-level radial quick-slot palette (Category -> Owned Modules)
 *   E               : Toggle ship module inventory (UI hook for lobby/inventory milestone)
 *   M               : Toggle hangar-center (Y=0) symmetry mirror mode
 *   Arrow Keys      : Shift entire ship by 1 grid cell (forward/back/left/right)
 *   . (Period)      : Center entire ship bounding box on hangar origin (0, 0)
 *   Ctrl + Z / X    : Undo / Redo ship edit history
 *   Delete          : Open Clear All Modules confirmation dialog
 *   1 ~ 8           : Quick fallback selection by catalog index
 */
UCLASS(Blueprintable)
class OUTLINESQUADRON_API AOSShipBuilderPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AOSShipBuilderPlayerController();

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	AOSShipBuilder* GetShipBuilder() const { return ShipBuilder.Get(); }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	const UOSModuleDataAsset* GetSelectedModuleData() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	FName GetSelectedModuleId() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	int32 GetSelectedModuleIndex() const { return SelectedModuleIndex; }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	const TArray<FName>& GetCatalogModuleIds() const { return CatalogModuleIds; }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	uint8 GetCurrentYawSteps() const { return CurrentYawSteps; }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	FIntVector GetPreviewGridOrigin() const { return PreviewGridOrigin; }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	bool HasValidHoverTarget() const { return bHasHoverTarget; }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	bool HasHoveredModuleCell() const { return bHasHoveredModuleCell; }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	bool IsPreviewPlaceable() const { return bPreviewPlaceable; }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	const FString& GetPreviewFailReason() const { return PreviewFailReason; }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	const FString& GetStatusMessage() const { return StatusMessage; }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	bool IsMirrorModeEnabled() const { return bMirrorMode; }

	// --- Clear Confirmation Modal getters for HUD ---
	UFUNCTION(BlueprintPure, Category = "Ship|UI")
	bool IsClearConfirmOpen() const { return bClearConfirmOpen; }

	UFUNCTION(BlueprintPure, Category = "Ship|UI")
	EOSClearConfirmChoice GetClearConfirmHoveredChoice() const { return ClearConfirmHoveredChoice; }

	/** Shared screen-space layout for Clear Confirmation dialog so HUD drawing and LMB hit-testing match 1:1. */
	void GetClearConfirmLayout(const FVector2D& ViewportSize, FBox2D& OutDialogRect, FBox2D& OutConfirmRect, FBox2D& OutCancelRect) const;

	// --- Radial Quick-Slot Palette (Q Hold) getters for HUD ---
	UFUNCTION(BlueprintPure, Category = "Ship|Radial")
	EOSRadialMenuState GetRadialMenuState() const { return RadialState; }

	UFUNCTION(BlueprintPure, Category = "Ship|Radial")
	bool IsRadialMenuOpen() const { return RadialState != EOSRadialMenuState::Closed; }

	UFUNCTION(BlueprintPure, Category = "Ship|Radial")
	EOSModuleCategory GetActiveRadialCategory() const { return ActiveRadialCategory; }

	UFUNCTION(BlueprintPure, Category = "Ship|Radial")
	const TArray<EOSModuleCategory>& GetRadialCategories() const { return RadialCategories; }

	UFUNCTION(BlueprintPure, Category = "Ship|Radial")
	const TArray<FName>& GetRadialModuleIds() const { return RadialModuleIds; }

	UFUNCTION(BlueprintPure, Category = "Ship|Radial")
	int32 GetRadialHoveredIndex() const { return RadialHoveredIndex; }

	UFUNCTION(BlueprintPure, Category = "Ship|Radial")
	FVector2D GetRadialCenterScreen() const { return RadialCenterScreen; }

	UFUNCTION(BlueprintPure, Category = "Ship|Radial")
	FVector2D GetRadialCursorScreen() const { return RadialCursorScreen; }

	UFUNCTION(BlueprintPure, Category = "Ship|Radial")
	float GetRadialInnerDeadZone() const { return RadialInnerDeadZone; }

	UFUNCTION(BlueprintPure, Category = "Ship|Radial")
	static FString GetCategoryDisplayName(EOSModuleCategory Category);

	// --- Actions ---
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void SelectModuleByIndex(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void SelectModuleById(FName ModuleId);

	/** Step: +1 = Clockwise (+90 deg), -1 = Counter-Clockwise (-90 deg). */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void RotateSelectedModuleByStep(int32 DeltaSteps);

	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void ClearAllModules();

	/** Opens the Clear All Modules confirmation modal dialog (bound to Delete key). */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void RequestClearAllModules();

	/** Confirms and executes ClearAllModules from the confirmation modal. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void ConfirmClearAllModules();

	/** Dismisses the Clear All Modules confirmation modal without modifying the ship. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void CancelClearAllModules();

	/** Undoes the last ship-building edit (bound to Ctrl + Z). */
	UFUNCTION(BlueprintCallable, Category = "Ship|History")
	void UndoLastAction();

	/** Redoes the last undone ship-building edit (bound to Ctrl + X). */
	UFUNCTION(BlueprintCallable, Category = "Ship|History")
	void RedoLastAction();

	/** Selects the module type & rotation currently pointed to by the crosshair (bound to Middle Mouse Button). */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void PickHoveredModule();

	/** Toggles build-space Y=0 center symmetry mirror placement/deletion (bound to M). */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void ToggleMirrorMode();

	/** Shifts the entire assembled ship horizontally by 1 grid cell relative to camera yaw. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void ShiftShipByCameraDirection(int32 ForwardSteps, int32 RightSteps);

	/** Moves the entire assembled ship so its enclosing bounding rectangle centers at hangar (0, 0). */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void CenterShipInHangar();

	/** Inventory toggle hook bound to E key (full UMG inventory integrates in lobby/inventory milestone). */
	UFUNCTION(BlueprintCallable, Category = "Ship|Inventory")
	void ToggleModuleInventory();

	/** GUI-ready blueprint persistence API (also callable via console: OSSaveShip [SlotName]). */
	UFUNCTION(Exec, BlueprintCallable, Category = "Ship|Blueprint")
	bool OSSaveShip(const FString& SlotName = TEXT("QuickSave"));

	/** GUI-ready blueprint persistence API (also callable via console: OSLoadShip [SlotName]). */
	UFUNCTION(Exec, BlueprintCallable, Category = "Ship|Blueprint")
	bool OSLoadShip(const FString& SlotName = TEXT("QuickSave"));

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Controls")
	float LookSensitivity = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Controls")
	float FlyMoveSpeed = 900.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Controls")
	float BoostMultiplier = 2.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Controls")
	float MaxBuildReach = 8000.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Controls")
	float EmptyGridFallbackDistance = 900.0f;

	/** Center neutral dead-zone radius in pixels where releasing Q keeps the current module. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Radial")
	float RadialInnerDeadZone = 48.0f;

	/** Initial hold duration (seconds) before Ctrl+Z / Ctrl+X starts repeating continuously. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|History", meta = (ClampMin = "0.05"))
	float HistoryHoldInitialDelay = 0.35f;

	/** Interval (seconds) between continuous undo/redo steps while holding Ctrl+Z / Ctrl+X. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|History", meta = (ClampMin = "0.02"))
	float HistoryHoldRepeatInterval = 0.06f;

private:
	void ResolveShipBuilder();
	void CreateGhostPreview();
	void HideAllGhosts();
	void UpdateGhostActorVisual(
		AActor* TargetActor,
		UStaticMeshComponent* MeshComp,
		UArrowComponent* ArrowComp,
		UMaterialInstanceDynamic* DynMat,
		const UOSModuleDataAsset* ModuleData,
		const FIntVector& GridOrigin,
		uint8 YawSteps,
		bool bPlaceable,
		bool bIsMirrorGhost);
	void DrawMirrorPlaneGuide() const;
	void RefreshCatalogIds();
	void UpdateFreeFlyCamera(float DeltaTime);
	void UpdateCrosshairAndGhostPreview();
	void UpdateRadialHoverSelection();
	void UpdateClearConfirmHover();
	void UpdateHistoryKeyRepeat(float DeltaTime);
	void CenterMouseInViewport();
	void PopulateRadialCategories();
	void PopulateRadialModulesForCategory(EOSModuleCategory Category);
	void EnterRadialCategory(EOSModuleCategory Category);
	void CloseRadialMenu(bool bApplySelection);
	void SetStatusMessage(const FString& InMessage);
	FString BuildBlueprintFilePath(const FString& SlotName) const;

	void HandleLeftClick();
	void HandleRightClick();
	void HandleRotateClockwise();
	void HandleRotateCounterClockwise();
	void HandleRadialHoldPressed();
	void HandleRadialHoldReleased();
	void HandleShiftForward();
	void HandleShiftBackward();
	void HandleShiftLeft();
	void HandleShiftRight();
	void HandleUndoKey();
	void HandleRedoKey();
	void HandleDialogConfirmKey();
	void HandleDialogCancelKey();
	void HandleLookYaw(float AxisValue);
	void HandleLookPitch(float AxisValue);

	template <int32 SlotIndex>
	void HandleSelectSlot()
	{
		if (!IsClearConfirmOpen() && !IsRadialMenuOpen())
		{
			SelectModuleByIndex(SlotIndex);
		}
	}

	UPROPERTY()
	TObjectPtr<AOSShipBuilder> ShipBuilder;

	UPROPERTY()
	TObjectPtr<AOSShipBuilderPawn> BuilderPawn;

	UPROPERTY(Transient)
	TObjectPtr<AActor> GhostActor;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> GhostRoot;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> GhostMeshComponent;

	UPROPERTY(Transient)
	TObjectPtr<UArrowComponent> GhostThrustArrow;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GhostDynamicMaterial;

	UPROPERTY(Transient)
	TObjectPtr<AActor> MirrorGhostActor;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> MirrorGhostRoot;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> MirrorGhostMeshComponent;

	UPROPERTY(Transient)
	TObjectPtr<UArrowComponent> MirrorGhostThrustArrow;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MirrorGhostDynamicMaterial;

	TArray<FName> CatalogModuleIds;
	int32 SelectedModuleIndex = 0;
	uint8 CurrentYawSteps = 0;
	bool bMirrorMode = false;

	bool bHasHoverTarget = false;
	bool bPreviewPlaceable = false;
	bool bHasHoveredModuleCell = false;
	TWeakObjectPtr<AOSModuleActor> HoveredModuleActor;
	FIntVector PreviewGridOrigin = FIntVector::ZeroValue;
	FIntVector HoveredModuleCell = FIntVector::ZeroValue;
	FString PreviewFailReason;

	// Clear-all confirmation modal state (Delete key)
	bool bClearConfirmOpen = false;
	EOSClearConfirmChoice ClearConfirmHoveredChoice = EOSClearConfirmChoice::None;

	// Hold-to-repeat state for Ctrl+Z (-1) / Ctrl+X (+1)
	int8 ActiveHistoryRepeatDir = 0;
	float HistoryRepeatTimer = 0.0f;

	// Warframe-style 2-level radial menu state (Q Hold)
	EOSRadialMenuState RadialState = EOSRadialMenuState::Closed;
	EOSModuleCategory ActiveRadialCategory = EOSModuleCategory::Interior;
	TArray<EOSModuleCategory> RadialCategories;
	TArray<FName> RadialModuleIds;
	int32 RadialHoveredIndex = INDEX_NONE;
	FVector2D RadialCenterScreen = FVector2D::ZeroVector;
	FVector2D RadialCursorScreen = FVector2D::ZeroVector;

	FString StatusMessage;
};

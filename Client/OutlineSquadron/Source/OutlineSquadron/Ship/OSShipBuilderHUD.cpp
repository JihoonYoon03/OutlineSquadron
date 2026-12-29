#include "Ship/OSShipBuilderHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Ship/OSModuleActor.h"
#include "Ship/OSModuleDataAsset.h"
#include "Ship/OSShipBuilder.h"
#include "Ship/OSShipBuilderPlayerController.h"

namespace
{
	FString SizeClassToText(EOSShipSizeClass SizeClass)
	{
		switch (SizeClass)
		{
		case EOSShipSizeClass::Small:   return TEXT("Small");
		case EOSShipSizeClass::Medium:  return TEXT("Medium");
		case EOSShipSizeClass::Large:   return TEXT("Large");
		case EOSShipSizeClass::Capital: return TEXT("Capital");
		default:                        return TEXT("Unknown");
		}
	}
}

void AOSShipBuilderHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas || !GEngine)
	{
		return;
	}

	const AOSShipBuilderPlayerController* PC = Cast<AOSShipBuilderPlayerController>(GetOwningPlayerController());
	if (!PC)
	{
		return;
	}

	UFont* Font = GEngine->GetSmallFont();
	const AOSShipBuilder* Builder = PC->GetShipBuilder();

	// Center crosshair (hidden while Q radial palette or Clear Confirm dialog is open)
	if (!PC->IsRadialMenuOpen() && !PC->IsClearConfirmOpen())
	{
		const float CenterX = Canvas->SizeX * 0.5f;
		const float CenterY = Canvas->SizeY * 0.5f;
		const float ArmLen = 8.0f;
		const float Thickness = 2.0f;
		FLinearColor CrosshairColor = FLinearColor(0.92f, 0.96f, 1.0f, 0.9f);
		if (PC->HasValidHoverTarget())
		{
			CrosshairColor = PC->IsPreviewPlaceable()
				? FLinearColor(0.20f, 0.98f, 0.42f, 0.95f)
				: FLinearColor(1.0f, 0.28f, 0.28f, 0.95f);
		}
		DrawRect(CrosshairColor, CenterX - ArmLen, CenterY - Thickness * 0.5f, ArmLen * 2.0f, Thickness);
		DrawRect(CrosshairColor, CenterX - Thickness * 0.5f, CenterY - ArmLen, Thickness, ArmLen * 2.0f);
	}

	// Top-left stats & status panel
	const float PanelX = 20.0f;
	const float PanelY = 20.0f;
	const float PanelW = 465.0f;
	const float PanelH = 345.0f;

	DrawRect(FLinearColor(0.04f, 0.07f, 0.14f, 0.82f), PanelX, PanelY, PanelW, PanelH);

	float Y = PanelY + 12.0f;
	const float X = PanelX + 14.0f;
	const float LineH = 19.0f;

	DrawText(TEXT("OUTLINE SQUADRON - 3D SHIP BUILDER (W02)"), FLinearColor(0.45f, 0.78f, 1.0f, 1.0f), X, Y, Font, 1.15f);
	Y += LineH + 6.0f;

	const UOSModuleDataAsset* Selected = PC->GetSelectedModuleData();
	const FString SelectedName = Selected
		? FString::Printf(TEXT("%s (%s) [%dx%dx%d]"),
			*Selected->ModuleId.ToString(),
			*Selected->DisplayName.ToString(),
			Selected->GridSize.X, Selected->GridSize.Y, Selected->GridSize.Z)
		: TEXT("None");
	DrawText(FString::Printf(TEXT("Selected : %s"), *SelectedName), FLinearColor::White, X, Y, Font, 1.0f);
	Y += LineH;

	DrawText(FString::Printf(TEXT("Yaw      : %d deg | Target Cell: (%d, %d, %d)"),
		static_cast<int32>(PC->GetCurrentYawSteps()) * 90,
		PC->GetPreviewGridOrigin().X, PC->GetPreviewGridOrigin().Y, PC->GetPreviewGridOrigin().Z),
		FLinearColor(0.85f, 0.90f, 0.98f, 1.0f), X, Y, Font, 1.0f);
	Y += LineH;

	const FLinearColor MirrorColor = PC->IsMirrorModeEnabled()
		? FLinearColor(0.25f, 0.92f, 1.0f, 1.0f)
		: FLinearColor(0.68f, 0.72f, 0.80f, 1.0f);
	DrawText(FString::Printf(TEXT("Mirror   : %s"),
		PC->IsMirrorModeEnabled() ? TEXT("ON (Hangar Y=0 Center Axis)") : TEXT("OFF (Press M)")),
		MirrorColor, X, Y, Font, 1.0f);
	Y += LineH;

	if (Builder)
	{
		DrawText(FString::Printf(TEXT("History  : Undo %d | Redo %d (Ctrl+Z / Ctrl+X)"),
			Builder->GetUndoCount(), Builder->GetRedoCount()),
			FLinearColor(0.76f, 0.84f, 0.94f, 1.0f), X, Y, Font, 1.0f);
		Y += LineH;
	}

	if (PC->HasValidHoverTarget())
	{
		const FLinearColor PlaceColor = PC->IsPreviewPlaceable()
			? FLinearColor(0.25f, 0.95f, 0.45f, 1.0f)
			: FLinearColor(1.0f, 0.35f, 0.35f, 1.0f);
		const FString PlaceText = PC->IsPreviewPlaceable()
			? TEXT("Preview  : PLACEABLE")
			: FString::Printf(TEXT("Preview  : BLOCKED (%s)"), *PC->GetPreviewFailReason());
		DrawText(PlaceText, PlaceColor, X, Y, Font, 1.0f);
	}
	else
	{
		DrawText(TEXT("Preview  : Aim crosshair at a module face"), FLinearColor(0.65f, 0.70f, 0.78f, 1.0f), X, Y, Font, 1.0f);
	}
	Y += LineH + 10.0f;

	// Real-time ship stats
	if (Builder)
	{
		const FOSShipStats& S = Builder->GetCurrentStats();
		DrawText(TEXT("[Real-Time Ship Stats]"), FLinearColor(0.60f, 0.82f, 1.0f, 1.0f), X, Y, Font, 1.0f);
		Y += LineH;

		DrawText(FString::Printf(TEXT("Modules : %d (%s) | Mass: %.0f | HP: %.0f"),
			S.ModuleCount, *SizeClassToText(S.SizeClass), S.TotalMass, S.TotalMaxHP),
			FLinearColor::White, X, Y, Font, 1.0f);
		Y += LineH;

		const FLinearColor PowerColor = (S.NetPower >= 0.0f)
			? FLinearColor(0.35f, 0.95f, 0.55f, 1.0f)
			: FLinearColor(1.0f, 0.35f, 0.35f, 1.0f);
		DrawText(FString::Printf(TEXT("Power   : Gen %.0f / Use %.0f / Net %+.0f"),
			S.PowerGenerated, S.PowerConsumed, S.NetPower),
			PowerColor, X, Y, Font, 1.0f);
		Y += LineH;

		DrawText(FString::Printf(TEXT("Thrust +: Fwd(%.0f) Right(%.0f) Up(%.0f)"),
			S.ThrustPositive.X, S.ThrustPositive.Y, S.ThrustPositive.Z),
			FLinearColor(0.95f, 0.78f, 0.45f, 1.0f), X, Y, Font, 1.0f);
		Y += LineH;

		DrawText(FString::Printf(TEXT("Thrust -: Rev(%.0f) Left(%.0f) Down(%.0f)"),
			S.ThrustNegative.X, S.ThrustNegative.Y, S.ThrustNegative.Z),
			FLinearColor(0.95f, 0.78f, 0.45f, 1.0f), X, Y, Font, 1.0f);
		Y += LineH;

		DrawText(FString::Printf(TEXT("Cargo   : %.0f | Cockpit: %s"),
			S.TotalCargoCapacity, S.bHasCockpit ? TEXT("YES") : TEXT("NO")),
			FLinearColor::White, X, Y, Font, 1.0f);
		Y += LineH;

		const FLinearColor FlightColor = S.bIsValidForFlight
			? FLinearColor(0.25f, 0.98f, 0.45f, 1.0f)
			: FLinearColor(1.0f, 0.35f, 0.35f, 1.0f);
		DrawText(FString::Printf(TEXT("Flight  : %s"),
			S.bIsValidForFlight ? TEXT("FLIGHT READY") : TEXT("NOT READY (Need Cockpit + NetPower>=0 + FwdThrust>0)")),
			FlightColor, X, Y, Font, 1.0f);
	}

	// Warframe-style 2-level radial quick-slot wheel when holding Q
	if (PC->IsRadialMenuOpen())
	{
		DrawRadialPalette(PC, Font);
	}

	// Bottom status & controls bar
	const float BarH = 50.0f;
	const float BarY = Canvas->SizeY - BarH - 16.0f;
	DrawRect(FLinearColor(0.04f, 0.07f, 0.14f, 0.82f), PanelX, BarY, Canvas->SizeX - 40.0f, BarH);
	DrawText(FString::Printf(TEXT("Status: %s"), *PC->GetStatusMessage()),
		FLinearColor(1.0f, 0.92f, 0.45f, 1.0f), PanelX + 14.0f, BarY + 7.0f, Font, 1.0f);
	DrawText(TEXT("WASD+Mouse: Fly | Space/C: Up/Down | Wheel: Rotate | MMB: Pick | Q(Hold): Palette | M: Mirror | Arrows: Shift | .: Center | Ctrl+Z/X: Undo/Redo | Del: Clear"),
		FLinearColor(0.78f, 0.84f, 0.92f, 1.0f), PanelX + 14.0f, BarY + 27.0f, Font, 0.88f);

	// Modal confirmation overlay for Delete (Clear All)
	if (PC->IsClearConfirmOpen())
	{
		DrawClearConfirmDialog(PC, Font);
	}
}

void AOSShipBuilderHUD::DrawRadialPalette(const AOSShipBuilderPlayerController* PC, UFont* Font)
{
	const FVector2D Center(Canvas->SizeX * 0.5f, Canvas->SizeY * 0.5f);
	const float InnerR = PC->GetRadialInnerDeadZone();
	const float OuterR = 225.0f;
	const float LabelR = 148.0f;

	const bool bIsCategoryRing = (PC->GetRadialMenuState() == EOSRadialMenuState::CategoryRing);
	const int32 ItemCount = bIsCategoryRing
		? PC->GetRadialCategories().Num()
		: PC->GetRadialModuleIds().Num();

	// Subtle dim backdrop around the wheel
	DrawRect(FLinearColor(0.02f, 0.04f, 0.09f, 0.62f),
		Center.X - OuterR - 45.0f, Center.Y - OuterR - 45.0f,
		(OuterR + 45.0f) * 2.0f, (OuterR + 45.0f) * 2.0f);

	DrawCircleOutline(Center, OuterR, 64, FLinearColor(0.35f, 0.68f, 1.0f, 0.90f), 2.5f);
	DrawCircleOutline(Center, InnerR, 36, FLinearColor(0.75f, 0.82f, 0.92f, 0.85f), 2.0f);

	if (ItemCount <= 0)
	{
		return;
	}

	const int32 HoveredIdx = PC->GetRadialHoveredIndex();
	const float SliceDeg = 360.0f / static_cast<float>(ItemCount);
	const AOSShipBuilder* Builder = PC->GetShipBuilder();

	for (int32 i = 0; i < ItemCount; ++i)
	{
		const float MidDeg = i * SliceDeg;
		const float EdgeDeg = MidDeg - SliceDeg * 0.5f;

		// Divider spoke (when > 1 item)
		if (ItemCount > 1)
		{
			const float EdgeRad = FMath::DegreesToRadians(EdgeDeg);
			const FVector2D EdgeDir(FMath::Sin(EdgeRad), -FMath::Cos(EdgeRad));
			DrawLine(
				Center.X + EdgeDir.X * InnerR, Center.Y + EdgeDir.Y * InnerR,
				Center.X + EdgeDir.X * OuterR, Center.Y + EdgeDir.Y * OuterR,
				FLinearColor(0.45f, 0.55f, 0.72f, 0.65f), 1.5f);
		}

		// Slot center position (clockwise starting at 12 o'clock)
		const float MidRad = FMath::DegreesToRadians(MidDeg);
		const FVector2D MidDir(FMath::Sin(MidRad), -FMath::Cos(MidRad));
		const FVector2D SlotPos = Center + MidDir * LabelR;

		const bool bHovered = (i == HoveredIdx);
		FString Label;
		FLinearColor AccentColor = FLinearColor::White;

		if (bIsCategoryRing)
		{
			const EOSModuleCategory Cat = PC->GetRadialCategories()[i];
			Label = AOSShipBuilderPlayerController::GetCategoryDisplayName(Cat);
			AccentColor = AOSModuleActor::GetCategoryDebugColor(Cat);
		}
		else
		{
			const FName ModId = PC->GetRadialModuleIds()[i];
			Label = ModId.ToString();
			if (Builder)
			{
				if (const UOSModuleDataAsset* Data = Builder->FindModuleData(ModId))
				{
					AccentColor = AOSModuleActor::GetCategoryDebugColor(Data->Category);
					Label = FString::Printf(TEXT("%s (%dx%dx%d)"),
						*ModId.ToString(), Data->GridSize.X, Data->GridSize.Y, Data->GridSize.Z);
				}
			}
		}

		const float BoxW = 138.0f;
		const float BoxH = 34.0f;
		const FLinearColor BoxBg = bHovered
			? FLinearColor(0.14f, 0.36f, 0.75f, 0.96f)
			: FLinearColor(0.06f, 0.10f, 0.18f, 0.90f);

		DrawRect(BoxBg, SlotPos.X - BoxW * 0.5f, SlotPos.Y - BoxH * 0.5f, BoxW, BoxH);
		// Left category color bar
		DrawRect(AccentColor, SlotPos.X - BoxW * 0.5f, SlotPos.Y - BoxH * 0.5f, 6.0f, BoxH);

		if (bHovered)
		{
			// Highlight ray from inner ring to selected slot
			DrawLine(
				Center.X + MidDir.X * InnerR, Center.Y + MidDir.Y * InnerR,
				SlotPos.X, SlotPos.Y,
				FLinearColor(1.0f, 0.88f, 0.25f, 0.95f), 2.5f);
		}

		const FLinearColor TextColor = bHovered
			? FLinearColor(1.0f, 0.94f, 0.35f, 1.0f)
			: FLinearColor(0.90f, 0.94f, 0.98f, 1.0f);
		DrawText(Label, TextColor, SlotPos.X - BoxW * 0.5f + 11.0f, SlotPos.Y - 8.0f, Font, 0.95f);
	}

	// Pointer vector from center toward cursor
	const FVector2D CursorPos = PC->GetRadialCursorScreen();
	FVector2D CursorOffset = CursorPos - Center;
	if (CursorOffset.Size() > OuterR)
	{
		CursorOffset = CursorOffset.GetSafeNormal() * OuterR;
	}
	DrawLine(Center.X, Center.Y, Center.X + CursorOffset.X, Center.Y + CursorOffset.Y,
		FLinearColor(1.0f, 0.92f, 0.35f, 0.80f), 1.5f);

	// Center header & help text
	const FString Title = bIsCategoryRing
		? TEXT("CATEGORIES")
		: AOSShipBuilderPlayerController::GetCategoryDisplayName(PC->GetActiveRadialCategory()).ToUpper();
	const FString Hint = bIsCategoryRing
		? TEXT("LMB: Open Category | Release Q: Keep Current")
		: TEXT("Release Q: Equip Module | RMB: Back to Categories");

	DrawText(Title, FLinearColor(0.55f, 0.85f, 1.0f, 1.0f), Center.X - 42.0f, Center.Y - 12.0f, Font, 1.0f);
	DrawText(HoveredIdx == INDEX_NONE ? TEXT("(KEEP)") : TEXT("(READY)"),
		HoveredIdx == INDEX_NONE ? FLinearColor(0.75f, 0.78f, 0.85f, 1.0f) : FLinearColor(0.30f, 0.98f, 0.45f, 1.0f),
		Center.X - 24.0f, Center.Y + 6.0f, Font, 0.9f);
	DrawText(Hint, FLinearColor(0.88f, 0.92f, 0.98f, 1.0f), Center.X - 155.0f, Center.Y + OuterR + 12.0f, Font, 1.0f);
}

void AOSShipBuilderHUD::DrawClearConfirmDialog(const AOSShipBuilderPlayerController* PC, UFont* Font)
{
	const FVector2D ViewportSize(static_cast<float>(Canvas->SizeX), static_cast<float>(Canvas->SizeY));
	FBox2D DialogRect, ConfirmRect, CancelRect;
	PC->GetClearConfirmLayout(ViewportSize, DialogRect, ConfirmRect, CancelRect);

	// Full-screen dim backdrop
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.58f), 0.0f, 0.0f, ViewportSize.X, ViewportSize.Y);

	const FVector2D DialogSize = DialogRect.GetSize();
	// Warning border + dialog background
	DrawRect(FLinearColor(0.95f, 0.25f, 0.22f, 0.95f),
		DialogRect.Min.X - 2.0f, DialogRect.Min.Y - 2.0f, DialogSize.X + 4.0f, DialogSize.Y + 4.0f);
	DrawRect(FLinearColor(0.05f, 0.08f, 0.14f, 0.96f),
		DialogRect.Min.X, DialogRect.Min.Y, DialogSize.X, DialogSize.Y);

	// Red warning header bar
	DrawRect(FLinearColor(0.65f, 0.12f, 0.12f, 0.95f),
		DialogRect.Min.X, DialogRect.Min.Y, DialogSize.X, 34.0f);
	DrawText(TEXT("WARNING - CLEAR ALL MODULES"), FLinearColor::White,
		DialogRect.Min.X + 18.0f, DialogRect.Min.Y + 9.0f, Font, 1.1f);

	const int32 ModuleCount = PC->GetShipBuilder() ? PC->GetShipBuilder()->GetPlacedModuleCount() : 0;
	DrawText(FString::Printf(TEXT("Delete all %d placed module(s) from the hangar?"), ModuleCount),
		FLinearColor(0.95f, 0.96f, 0.98f, 1.0f),
		DialogRect.Min.X + 24.0f, DialogRect.Min.Y + 56.0f, Font, 1.02f);
	DrawText(TEXT("(You can still recover with Ctrl + Z)"),
		FLinearColor(0.72f, 0.78f, 0.88f, 1.0f),
		DialogRect.Min.X + 24.0f, DialogRect.Min.Y + 80.0f, Font, 0.92f);

	const EOSClearConfirmChoice Hovered = PC->GetClearConfirmHoveredChoice();

	// Confirm button (Left)
	const FVector2D ConfirmSize = ConfirmRect.GetSize();
	const FLinearColor ConfirmBg = (Hovered == EOSClearConfirmChoice::Confirm)
		? FLinearColor(0.92f, 0.20f, 0.20f, 1.0f)
		: FLinearColor(0.55f, 0.14f, 0.14f, 0.95f);
	DrawRect(ConfirmBg, ConfirmRect.Min.X, ConfirmRect.Min.Y, ConfirmSize.X, ConfirmSize.Y);
	DrawText(TEXT("YES - CLEAR (Enter)"), FLinearColor::White,
		ConfirmRect.Min.X + 24.0f, ConfirmRect.Min.Y + 14.0f, Font, 1.0f);

	// Cancel button (Right)
	const FVector2D CancelSize = CancelRect.GetSize();
	const FLinearColor CancelBg = (Hovered == EOSClearConfirmChoice::Cancel)
		? FLinearColor(0.24f, 0.45f, 0.78f, 1.0f)
		: FLinearColor(0.16f, 0.22f, 0.34f, 0.95f);
	DrawRect(CancelBg, CancelRect.Min.X, CancelRect.Min.Y, CancelSize.X, CancelSize.Y);
	DrawText(TEXT("CANCEL (RMB / N)"), FLinearColor::White,
		CancelRect.Min.X + 30.0f, CancelRect.Min.Y + 14.0f, Font, 1.0f);
}

void AOSShipBuilderHUD::DrawCircleOutline(const FVector2D& Center, float Radius, int32 Segments, const FLinearColor& Color, float Thickness)
{
	if (Segments < 3)
	{
		return;
	}

	const float StepRad = (2.0f * PI) / static_cast<float>(Segments);
	for (int32 i = 0; i < Segments; ++i)
	{
		const float A0 = i * StepRad;
		const float A1 = (i + 1) * StepRad;
		const float X0 = Center.X + FMath::Cos(A0) * Radius;
		const float Y0 = Center.Y + FMath::Sin(A0) * Radius;
		const float X1 = Center.X + FMath::Cos(A1) * Radius;
		const float Y1 = Center.Y + FMath::Sin(A1) * Radius;
		DrawLine(X0, Y0, X1, Y1, Color, Thickness);
	}
}

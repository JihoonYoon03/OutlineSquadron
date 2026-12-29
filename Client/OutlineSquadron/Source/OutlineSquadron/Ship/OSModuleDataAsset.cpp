#include "Ship/OSModuleDataAsset.h"

FIntVector UOSModuleDataAsset::GetRotatedGridSize(uint8 YawSteps) const
{
	const int32 SafeX = FMath::Max(1, GridSize.X);
	const int32 SafeY = FMath::Max(1, GridSize.Y);
	const int32 SafeZ = FMath::Max(1, GridSize.Z);

	const uint8 Normalized = static_cast<uint8>(YawSteps & 3);
	if (Normalized == 1 || Normalized == 3)
	{
		return FIntVector(SafeY, SafeX, SafeZ);
	}
	return FIntVector(SafeX, SafeY, SafeZ);
}

FVector UOSModuleDataAsset::GetShipThrustDirection(uint8 YawSteps) const
{
	if (LocalThrustDirection.IsNearlyZero())
	{
		return FVector::ZeroVector;
	}

	// Exact orthogonal 90-degree Z-axis rotation to avoid floating-point cos(90 deg) residual drift.
	const FVector N = LocalThrustDirection.GetSafeNormal();
	switch (static_cast<uint8>(YawSteps & 3))
	{
	case 1:  return FVector(-N.Y, N.X, N.Z);  // +90 deg Yaw (+X -> +Y)
	case 2:  return FVector(-N.X, -N.Y, N.Z); // +180 deg Yaw (+X -> -X)
	case 3:  return FVector(N.Y, -N.X, N.Z);  // +270 deg Yaw (+X -> -Y)
	case 0:
	default: return N;
	}
}

FPrimaryAssetId UOSModuleDataAsset::GetPrimaryAssetId() const
{
	const FName AssetName = ModuleId.IsNone() ? GetFName() : ModuleId;
	return FPrimaryAssetId(FPrimaryAssetType(TEXT("OSModule")), AssetName);
}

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

	const float YawDegrees = static_cast<float>(YawSteps & 3) * 90.0f;
	const FVector Rotated = LocalThrustDirection.RotateAngleAxis(YawDegrees, FVector::UpVector);
	return Rotated.GetSafeNormal();
}

FPrimaryAssetId UOSModuleDataAsset::GetPrimaryAssetId() const
{
	const FName AssetName = ModuleId.IsNone() ? GetFName() : ModuleId;
	return FPrimaryAssetId(FPrimaryAssetType(TEXT("OSModule")), AssetName);
}

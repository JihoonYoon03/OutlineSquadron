// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

using System.IO;
using UnrealBuildTool;

public class OutlineSquadron : ModuleRules
{
	public OutlineSquadron(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"Sockets",
			"Networking",
			"UMG",
			"Slate",
			"SlateCore",
			"AIModule",
			"NavigationSystem",
			"Json",
			"JsonUtilities",
			"Niagara"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
		});

		// Allow module-root-relative includes such as "Core/OSLog.h", "Ship/...", "Network/..."
		PublicIncludePaths.Add(ModuleDirectory);

		// Shared protocol headers (Client <-> Custom C++20 IOCP Server SSOT)
		string SharedProtocolPath = Path.GetFullPath(Path.Combine(ModuleDirectory, "../../../../Shared/Protocol"));
		if (Directory.Exists(SharedProtocolPath))
		{
			PublicIncludePaths.Add(SharedProtocolPath);
		}
	}
}

#pragma once

#include <cstdint>

namespace OS::Protocol
{
	// Packet protocol version (bump on breaking wire-format changes)
	inline constexpr uint16_t kProtocolVersion = 1;

	// Reserved packet ID ranges (see Documents/ARCHITECTURE_MAP.md)
	enum class EPacketId : uint16_t
	{
		None = 0,

		// 1000 ~ 1099: Auth & Session
		C2S_Ping = 1000,
		S2C_Pong = 1001,
		C2S_Login = 1010,
		S2C_LoginResult = 1011,

		// 1100 ~ 1199: Lobby, Squad & Matchmaking
		C2S_MatchRequest = 1100,
		S2C_RoomAssigned = 1101,

		// 1200 ~ 1299: Ship Builder & Loadout
		C2S_ShipSaveBlueprint = 1200,
		S2C_ShipBlueprintSync = 1201,

		// 2000 ~ 2199: Space Ship Combat & Sync
		C2S_ShipInput = 2000,
		S2C_ShipStateSnapshot = 2001,

		// 2200 ~ 2399: Ship Interior FPS & AI
		C2S_PlayerMove = 2200,
		C2S_FPSHitReport = 2210,
		S2C_DamageConfirmed = 2211,

		// 3000 ~ 3199: Mission, Faction, Craft & Trade
		C2S_CraftRequest = 3000,
		C2S_TradeBuy = 3010,

		// 4000 ~ 4099: Sector, Galaxy & 48-Player Fleet Battle
		S2C_SectorSeed = 4000,
		S2C_FleetBattleStatus = 4010
	};

#pragma pack(push, 1)
	struct PacketHeader
	{
		uint16_t Size = 0;      // Total packet byte length including header
		uint16_t PacketId = 0;  // Cast from EPacketId
	};
#pragma pack(pop)

	static_assert(sizeof(PacketHeader) == 4, "PacketHeader must be tightly packed to 4 bytes.");
}

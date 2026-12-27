#pragma once

#include "PacketHeader.h"

#include <array>
#include <bit>
#include <cmath>
#include <concepts>
#include <cstring>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace OS::Protocol
{
	using Vec2 = std::array<float, 2>;
	using Vec3 = std::array<float, 3>;
	using IVec3 = std::array<int32_t, 3>;
	using DVec3 = std::array<double, 3>;
	struct Quat { std::array<float, 4> XYZW; };

	enum class Direction { ClientToServer, ServerToClient };
	enum class FrameStatus { Incomplete, Invalid, Ready };

	namespace Detail
	{
		struct Layout
		{
			Direction Flow;
			uint16_t MinSize;
			uint16_t MaxSize;
		};

		// Only registered messages with a defined W01-W04 layout are enabled.
		constexpr Layout GetLayout(EPacketId Id)
		{
			constexpr auto C = Direction::ClientToServer;
			constexpr auto S = Direction::ServerToClient;
			switch (Id)
			{
			case EPacketId::C2S_Ping: return {C, 8, 8};
			case EPacketId::S2C_Pong: return {S, 8, 8};
			case EPacketId::C2S_Login: return {C, 12, 44};
			case EPacketId::S2C_LoginResult: return {S, 15, 15};
			case EPacketId::C2S_MatchRequest: return {C, 9, 9};
			case EPacketId::S2C_RoomAssigned: return {S, 29, 29};
			case EPacketId::C2S_ShipSaveBlueprint: return {C, 37, 42576};
			case EPacketId::S2C_ShipBlueprintSync: return {S, 41, 42580};
			case EPacketId::C2S_ShipInput: return {C, 24, 24};
			case EPacketId::S2C_ShipStateSnapshot: return {S, 72, 72};
			case EPacketId::C2S_PlayerMove: return {C, 33, 33};
			default: return {C, 0, 0};
			}
		}

		template<class T>
		concept Integer = std::same_as<T, uint8_t> || std::same_as<T, int8_t>
			|| std::same_as<T, uint16_t> || std::same_as<T, int16_t>
			|| std::same_as<T, uint32_t> || std::same_as<T, int32_t>
			|| std::same_as<T, uint64_t> || std::same_as<T, int64_t>;

		template<class T>
		concept Real = std::same_as<T, float> || std::same_as<T, double>;

		static_assert(sizeof(float) == 4 && sizeof(double) == 8 &&
			std::numeric_limits<float>::is_iec559 && std::numeric_limits<double>::is_iec559);

		// Check exponent bits even under fast floating-point optimization.
		template<Real T>
		bool Finite(T Value)
		{
			if constexpr (sizeof(T) == 4)
				return (std::bit_cast<uint32_t>(Value) & 0x7f800000u) != 0x7f800000u;
			else
				return (std::bit_cast<uint64_t>(Value) & 0x7ff0000000000000ull) != 0x7ff0000000000000ull;
		}

		inline bool Normalize(Quat& Value)
		{
			double Sum = 0;
			for (float V : Value.XYZW)
			{
				if (!Finite(V)) return false;
				Sum += static_cast<double>(V) * V;
			}
			if (std::abs(Sum - 1.0) > 0.001) return false;
			const float Scale = static_cast<float>(1.0 / std::sqrt(Sum));
			for (float& V : Value.XYZW) V *= Scale;
			return true;
		}

		inline bool ValidUtf8(std::string_view Text)
		{
			size_t I = 0;
			while (I < Text.size())
			{
				const auto Lead = static_cast<uint8_t>(Text[I++]);
				if (Lead == 0) return false;
				if (Lead < 0x80) continue;
				if (Lead < 0xc2 || Lead > 0xf4) return false;
				const size_t Count = Lead < 0xe0 ? 1 : Lead < 0xf0 ? 2 : 3;
				if (Count > Text.size() - I) return false;
				const auto Next = static_cast<uint8_t>(Text[I]);
				// Reject overlong forms, surrogates and values above U+10FFFF.
				if ((Lead == 0xe0 && Next < 0xa0) || (Lead == 0xed && Next >= 0xa0) ||
					(Lead == 0xf0 && Next < 0x90) || (Lead == 0xf4 && Next >= 0x90)) return false;
				for (size_t J = 0; J < Count; ++J)
					if ((static_cast<uint8_t>(Text[I++]) & 0xc0) != 0x80) return false;
			}
			return true;
		}

		inline uint16_t Load16(const uint8_t* P)
		{
			return static_cast<uint16_t>(P[0] | (P[1] << 8));
		}
	}

	// Inspect the first frame only. Incomplete input stays in the session buffer.
	[[nodiscard]] inline FrameStatus InspectFrame(std::span<const uint8_t> Input,
		Direction Expected, PacketHeader& Header)
	{
		if (Input.size() < sizeof(PacketHeader)) return FrameStatus::Incomplete;
		const PacketHeader H{Detail::Load16(Input.data()), Detail::Load16(Input.data() + 2)};
		const auto L = Detail::GetLayout(static_cast<EPacketId>(H.PacketId));
		if (!L.MaxSize || L.Flow != Expected || H.Size < L.MinSize || H.Size > L.MaxSize)
			return FrameStatus::Invalid;
		if (Input.size() < H.Size) return FrameStatus::Incomplete;
		Header = H;
		return FrameStatus::Ready;
	}
}

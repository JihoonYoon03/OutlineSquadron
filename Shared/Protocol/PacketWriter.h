#pragma once

#include "PacketCodec.h"

namespace OS::Protocol
{
	// Borrows exclusive storage. Send only the view returned by Finish().
	class PacketWriter
	{
	public:
		PacketWriter(std::span<uint8_t> Storage, EPacketId Id)
			: Buffer(Storage), Layout(Detail::GetLayout(Id))
		{
			if (!Layout.MaxSize || Buffer.size() < Layout.MinSize) { Valid = false; return; }
			Write(uint16_t{0});
			Write(static_cast<uint16_t>(Id));
		}

		template<Detail::Integer T>
		bool Write(T Value)
		{
			if (!Room(sizeof(T))) return false;
			const auto Bits = static_cast<std::make_unsigned_t<T>>(Value);
			for (size_t I = 0; I < sizeof(T); ++I)
				Buffer[Offset++] = static_cast<uint8_t>(Bits >> (I * 8));
			return true;
		}

		template<Detail::Real T>
		bool Write(T Value)
		{
			if (!Detail::Finite(Value)) return Fail();
			using Bits = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
			return Write(std::bit_cast<Bits>(Value));
		}

		template<std::same_as<bool> T>
		bool Write(T Value) { return Write(static_cast<uint8_t>(Value)); }

		bool Write(Quat Value)
		{
			if (!Detail::Normalize(Value)) return Fail();
			return Write(Value.XYZW);
		}

		template<class T, size_t N>
		bool Write(const std::array<T, N>& Values)
		{
			for (const auto& V : Values) if (!Write(V)) return false;
			return Valid;
		}

		template<class T>
		bool Write(const std::optional<T>& Value)
		{
			return Write(Value.has_value()) && (!Value || Write(*Value));
		}

		template<class T> requires requires(const T& V, PacketWriter& W) { V.WriteTo(W); }
		bool Write(const T& Value)
		{
			return Valid && (Value.WriteTo(*this) || Fail()) && Valid;
		}

		template<std::unsigned_integral T, class Predicate>
		bool WriteEnum(T Value, Predicate Allowed)
		{
			return Allowed(Value) ? Write(Value) : Fail();
		}

		template<std::unsigned_integral T>
		bool WriteFlags(T Value, T Mask)
		{
			return (Value & ~Mask) == 0 ? Write(Value) : Fail();
		}

		bool WriteString(std::string_view Value, uint16_t Limit)
		{
			if (Value.size() > Limit || !Detail::ValidUtf8(Value)) return Fail();
			return WriteBytes({reinterpret_cast<const uint8_t*>(Value.data()), Value.size()}, Limit);
		}

		bool WriteBytes(std::span<const uint8_t> Value, uint16_t Limit)
		{
			if (Value.size() > Limit || !Room(2 + Value.size())) return Fail();
			Write(static_cast<uint16_t>(Value.size()));
			if (!Value.empty()) std::memcpy(Buffer.data() + Offset, Value.data(), Value.size());
			Offset += Value.size();
			return true;
		}

		template<class T>
		bool WriteList(std::span<const T> Values, uint16_t Limit)
		{
			if (Values.size() > Limit || !Write(static_cast<uint16_t>(Values.size()))) return Fail();
			for (const auto& V : Values) if (!Write(V)) return false;
			return Valid;
		}

		[[nodiscard]] std::span<const uint8_t> Finish()
		{
			if (!Valid || Offset < Layout.MinSize) { Fail(); return {}; }
			Buffer[0] = static_cast<uint8_t>(Offset);
			Buffer[1] = static_cast<uint8_t>(Offset >> 8);
			Valid = false;
			return Buffer.first(Offset);
		}

	private:
		bool Fail() { Valid = false; return false; }
		bool Room(size_t Count)
		{
			if (!Valid || Count > Buffer.size() - Offset || Count > Layout.MaxSize - Offset)
				return Fail();
			return true;
		}

		std::span<uint8_t> Buffer;
		Detail::Layout Layout;
		size_t Offset = 0;
		bool Valid = true;
	};
}

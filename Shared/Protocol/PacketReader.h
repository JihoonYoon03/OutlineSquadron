#pragma once

#include "PacketCodec.h"

namespace OS::Protocol
{
	// Accept exactly one complete frame. Decode into temporary state until Finish succeeds.
	class PacketReader
	{
	public:
		PacketReader(std::span<const uint8_t> Frame, EPacketId Expected)
		{
			PacketHeader Header;
			Valid = InspectFrame(Frame, Detail::GetLayout(Expected).Flow, Header) == FrameStatus::Ready
				&& Header.PacketId == static_cast<uint16_t>(Expected) && Header.Size == Frame.size();
			if (Valid) Input = Frame.subspan(sizeof(PacketHeader));
		}

		[[nodiscard]] bool Finish() const { return Valid && Input.empty(); }

		template<Detail::Integer T>
		bool Read(T& Value)
		{
			if (!Valid || Input.size() < sizeof(T)) return Fail();
			uint64_t Bits = 0;
			for (size_t I = 0; I < sizeof(T); ++I)
				Bits |= static_cast<uint64_t>(Input[I]) << (I * 8);
			Value = static_cast<T>(Bits);
			Input = Input.subspan(sizeof(T));
			return true;
		}

		template<Detail::Real T>
		bool Read(T& Value)
		{
			std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t> Bits;
			if (!Read(Bits)) return false;
			const T Temp = std::bit_cast<T>(Bits);
			if (!Detail::Finite(Temp)) return Fail();
			Value = Temp;
			return true;
		}

		bool Read(bool& Value)
		{
			uint8_t Byte;
			if (!Read(Byte) || Byte > 1) return Fail();
			Value = Byte != 0;
			return true;
		}

		bool Read(Quat& Value)
		{
			Quat Temp;
			if (!Read(Temp.XYZW) || !Detail::Normalize(Temp)) return Fail();
			Value = Temp;
			return true;
		}

		template<class T, size_t N>
		bool Read(std::array<T, N>& Values)
		{
			std::array<T, N> Temp{};
			for (auto& V : Temp) if (!Read(V)) return false;
			Values = std::move(Temp);
			return Valid;
		}

		template<class T>
		bool Read(std::optional<T>& Value)
		{
			bool Present;
			if (!Read(Present)) return false;
			if (!Present) { Value.reset(); return true; }
			T Temp{};
			if (!Read(Temp)) return false;
			Value = std::move(Temp);
			return true;
		}

		template<class T> requires requires(T& V, PacketReader& R) { V.ReadFrom(R); }
		bool Read(T& Value)
		{
			T Temp{};
			if (!Valid || !Temp.ReadFrom(*this) || !Valid) return Fail();
			Value = std::move(Temp);
			return true;
		}

		template<std::unsigned_integral T, class Predicate>
		bool ReadEnum(T& Value, Predicate Allowed)
		{
			T Temp;
			if (!Read(Temp) || !Allowed(Temp)) return Fail();
			Value = Temp;
			return true;
		}

		template<std::unsigned_integral T>
		bool ReadFlags(T& Value, T Mask)
		{
			return ReadEnum(Value, [Mask](T V) { return (V & ~Mask) == 0; });
		}

		bool ReadString(std::string& Value, uint16_t Limit)
		{
			std::span<const uint8_t> Bytes;
			if (!ReadBytes(Bytes, Limit)) return false;
			const std::string_view Text(reinterpret_cast<const char*>(Bytes.data()), Bytes.size());
			if (!Detail::ValidUtf8(Text)) return Fail();
			Value.assign(Text);
			return true;
		}

		// The view expires with the receive buffer. Copy before asynchronous dispatch.
		bool ReadBytes(std::span<const uint8_t>& Value, uint16_t Limit)
		{
			uint16_t Count;
			if (!Read(Count) || Count > Limit || Count > Input.size()) return Fail();
			Value = Input.first(Count);
			Input = Input.subspan(Count);
			return true;
		}

		template<class T>
		bool ReadList(std::vector<T>& Values, uint16_t Limit, size_t MinElementBytes)
		{
			uint16_t Count;
			if (!Read(Count) || Count > Limit || !MinElementBytes ||
				Count > Input.size() / MinElementBytes) return Fail();
			std::vector<T> Temp;
			Temp.reserve(Count);
			for (size_t I = 0; I < Count; ++I)
			{
				T Item{};
				const size_t Before = Input.size();
				if (!Read(Item) || Before - Input.size() < MinElementBytes) return Fail();
				Temp.push_back(std::move(Item));
			}
			Values = std::move(Temp);
			return true;
		}

	private:
		bool Fail() { Valid = false; return false; }
		std::span<const uint8_t> Input;
		bool Valid = false;
	};
}

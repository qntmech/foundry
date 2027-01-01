#include "fpch.h"

#include "Foundry/Core/UUID.h"

#include <random>

namespace Foundry
{
	UUID::UUID(const std::array<uint8_t, 16>& bytes) : m_Bytes(bytes) {}

	UUID::UUID(std::string_view string)
	{
		FZ_CORE_ASSERT(string.size() == 36, "UUID string must be 8-4-4-4-12 hex digits, got '{}' characters", string.size());

		// Parse hex nibbles, skipping the dashes.
		size_t byteIndex = 0;
		size_t nibbleIndex = 0;
		for (size_t i = 0; i < 36 && byteIndex < 16; ++i)
		{
			const char c = string[i];
			if (c == '-')
				continue;

			int value = -1;
			if (c >= '0' && c <= '9')
				value = c - '0';
			else if (c >= 'a' && c <= 'f')
				value = c - 'a' + 10;
			else if (c >= 'A' && c <= 'F')
				value = c - 'A' + 10;
			else
				FZ_CORE_ASSERT(false, "Invalid hex digit '{}' in UUID string", c);

			if (nibbleIndex % 2 == 0)
				m_Bytes[byteIndex] = static_cast<uint8_t>(value << 4);
			else
			{
				m_Bytes[byteIndex] |= static_cast<uint8_t>(value);
				++byteIndex;
			}

			++nibbleIndex;
		}
	}

	UUID UUID::CreateRandom()
	{
		static thread_local std::mt19937_64 generator{std::random_device{}()};

		std::array<uint8_t, 16> bytes{};
		for (int i = 0; i < 2; ++i)
		{
			const uint64_t value = generator();
			for (int b = 0; b < 8; ++b)
				bytes[i * 8 + b] = static_cast<uint8_t>(value >> (b * 8));
		}

		UUID uuid(bytes);

		// RFC 4122 version 4 + variant bits.
		uuid.m_Bytes[6] = static_cast<uint8_t>((uuid.m_Bytes[6] & 0x0F) | 0x40);
		uuid.m_Bytes[8] = static_cast<uint8_t>((uuid.m_Bytes[8] & 0x3F) | 0x80);
		return uuid;
	}

	const std::array<uint8_t, 16>& UUID::GetBytes() const
	{
		return m_Bytes;
	}

	std::string UUID::ToString() const
	{
		static const char* const HexDigits = "0123456789abcdef";

		std::string result;
		result.reserve(36);
		for (int i = 0; i < 16; ++i)
		{
			if (i == 4 || i == 6 || i == 8 || i == 10)
				result += '-';
			result += HexDigits[m_Bytes[i] >> 4];
			result += HexDigits[m_Bytes[i] & 0x0F];
		}
		return result;
	}

	bool UUID::IsNull() const
	{
		return m_Bytes == std::array<uint8_t, 16>{};
	}

	bool UUID::operator==(const UUID& other) const
	{
		return m_Bytes == other.m_Bytes;
	}

	bool UUID::operator!=(const UUID& other) const
	{
		return m_Bytes != other.m_Bytes;
	}

	bool UUID::operator<(const UUID& other) const
	{
		return m_Bytes < other.m_Bytes;
	}
}
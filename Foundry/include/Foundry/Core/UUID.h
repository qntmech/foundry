#pragma once

#include "Foundry/Core/Base.h"

#include <array>
#include <string>

namespace Foundry
{
	// RFC 4122 version 4 UUIDs, used for entity and asset identifiers.
	class UUID
	{
	public:
		UUID() = default; // Null (all-zero) UUID.

		explicit UUID(const std::array<uint8_t, 16>& bytes);
		explicit UUID(std::string_view string); // Parses 8-4-4-4-12 hex.

		static UUID CreateRandom();

		const std::array<uint8_t, 16>& GetBytes() const;
		std::string ToString() const; // Lowercase 8-4-4-4-12 hex.

		bool IsNull() const;

		bool operator==(const UUID& other) const;
		bool operator!=(const UUID& other) const;
		bool operator<(const UUID& other) const;

	private:
		std::array<uint8_t, 16> m_Bytes{};
	};
}
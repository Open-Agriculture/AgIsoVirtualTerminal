//================================================================================================
/// @file DiagnosticTroubleCode.hpp
///
/// @brief Decodes the diagnostic trouble codes of ISO 11783's diagnostic messages
/// @author Sujan Dumaru
///
/// @copyright 2026 The Open-Agriculture Developers
//================================================================================================
#ifndef DIAGNOSTIC_TROUBLE_CODE_HPP
#define DIAGNOSTIC_TROUBLE_CODE_HPP

#include <cstdint>
#include <vector>

/// @brief One trouble code of a DM1 or DM2 message
struct DiagnosticTroubleCode
{
	static constexpr std::uint8_t OCCURRENCE_COUNT_NOT_AVAILABLE = 0x7F;

	std::uint32_t suspectParameterNumber;
	std::uint8_t failureModeIdentifier;
	std::uint8_t occurrenceCount;
};

/// @brief Decodes the trouble codes of a DM1 or DM2 message, which have the same layout
/// @param[in] data The whole message, starting with the two lamp bytes
/// @returns The trouble codes, without the placeholder a message with no codes carries
std::vector<DiagnosticTroubleCode> parse_trouble_codes(const std::vector<std::uint8_t> &data);

#endif // DIAGNOSTIC_TROUBLE_CODE_HPP

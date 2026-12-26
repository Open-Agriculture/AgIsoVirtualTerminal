//================================================================================================
/// @file DiagnosticTroubleCode.cpp
///
/// @brief Decodes the diagnostic trouble codes of ISO 11783's diagnostic messages
/// @author Sujan Dumaru
///
/// @copyright 2026 The Open-Agriculture Developers
//================================================================================================
#include "DiagnosticTroubleCode.hpp"

std::vector<DiagnosticTroubleCode> parse_trouble_codes(const std::vector<std::uint8_t> &data)
{
	std::vector<DiagnosticTroubleCode> retVal;

	for (std::size_t offset = 2; (offset + 4) <= data.size(); offset += 4)
	{
		DiagnosticTroubleCode code;
		code.suspectParameterNumber = static_cast<std::uint32_t>(data.at(offset)) |
		  (static_cast<std::uint32_t>(data.at(offset + 1)) << 8) |
		  (static_cast<std::uint32_t>((data.at(offset + 2) & 0xE0) >> 5) << 16);
		code.failureModeIdentifier = data.at(offset + 2) & 0x1F;
		code.occurrenceCount = data.at(offset + 3) & 0x7F;

		if (((0 == code.suspectParameterNumber) && (0 == code.failureModeIdentifier)) ||
		    ((0x7FFFF == code.suspectParameterNumber) && (0x1F == code.failureModeIdentifier)))
		{
			// A message with no DTCs carries an all-zero DTC field; 0xFF padding decodes as all-ones
			continue;
		}
		retVal.push_back(code);
	}
	return retVal;
}

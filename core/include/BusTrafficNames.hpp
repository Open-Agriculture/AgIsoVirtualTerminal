//================================================================================================
/// @file BusTrafficNames.hpp
///
/// @brief Declares plain English names for the messages and devices on the bus.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef BUS_TRAFFIC_NAMES_HPP
#define BUS_TRAFFIC_NAMES_HPP

#include "isobus/isobus/can_NAME.hpp"
#include "isobus/utility/data_span.hpp"

#include <cstdint>
#include <map>
#include <string>

/// @brief Plain English names for the messages and devices on the bus
class BusTrafficNames
{
public:
	/// @brief The command of a message that has none, or whose data was not seen
	static constexpr std::uint32_t NO_COMMAND = 0xFFFFFF;

	/// @brief Returns what a message is for, beyond its PGN: its VT or process data command, or the PGN it is about
	/// @param[in] parameterGroupNumber The PGN of the message
	/// @param[in] data The first bytes of the message
	/// @returns 24 bits for get_message_name(), or NO_COMMAND
	static std::uint32_t get_command(std::uint32_t parameterGroupNumber, const isobus::DataSpan<const std::uint8_t> &data);

	/// @brief Returns what a message is called
	/// @param[in] parameterGroupNumber The PGN of the message
	/// @param[in] command From get_command()
	/// @returns The name, or an empty string if the message is not known
	static std::string get_message_name(std::uint32_t parameterGroupNumber, std::uint32_t command);

	/// @brief Returns what a device is called
	/// @param[in] name The NAME of the device
	/// @returns The name of what the device does, or an empty string if its NAME doesn't tell
	static std::string get_device_name(const isobus::NAME &name);

private:
	/// @brief Tells if a process data command is followed by a DDI
	static bool has_data_dictionary_identifier(std::uint32_t command);

	/// @brief Returns the PGN in three bytes of a message
	static std::uint32_t read_parameter_group_number(const isobus::DataSpan<const std::uint8_t> &data, std::size_t offset);

	/// @brief Returns the name of a VT message, in either direction
	static std::string get_virtual_terminal_name(bool isFromVirtualTerminal, std::uint32_t command);

	/// @brief Returns the name of a process data message
	static std::string get_process_data_name(std::uint32_t command);

	/// @brief Returns the name of a PGN another message is about, or its number if it has no name
	static std::string get_parameter_group_number_name(std::uint32_t parameterGroupNumber);

	/// @brief Returns a name from a table, or an empty string
	static std::string find_name(const std::map<std::uint32_t, const char *> &names, std::uint32_t number);

	/// @brief Returns a number in uppercase hex, with 0x in front
	static std::string to_hex(std::uint32_t value, int minimumDigits);

	static constexpr std::uint8_t FIRST_INDUSTRY_DEPENDENT_FUNCTION = 128;
	static constexpr std::uint32_t FIRST_PROPRIETARY_VT_COMMAND = 0x60;
	static constexpr std::uint32_t LAST_PROPRIETARY_VT_COMMAND = 0x7F;
	static constexpr std::uint16_t FIRST_PROPRIETARY_DATA_DICTIONARY_IDENTIFIER = 57344;
	static constexpr std::uint32_t FIRST_VALVE_PARAMETER_GROUP_NUMBER = 0xFE10;
	static constexpr std::uint32_t LAST_VALVE_PARAMETER_GROUP_NUMBER = 0xFE3F;
	static constexpr std::uint32_t FIRST_PROPRIETARY_B_PARAMETER_GROUP_NUMBER = 0xFF00;
	static constexpr std::uint32_t LAST_PROPRIETARY_B_PARAMETER_GROUP_NUMBER = 0xFFFF;
};

#endif // BUS_TRAFFIC_NAMES_HPP

/*******************************************************************************
** @file       BusTrafficNames.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
**
** The PGNs, device classes and functions are from the isobus.net export
** (https://www.isobus.net/isobus/attachments/isoExport_csv.zip), the VT commands
** from ISO 11783-6 and the process data commands from ISO 11783-10.
** The names were shortened by hand, so this file can't be generated from them.
*******************************************************************************/
#include "BusTrafficNames.hpp"

#include "isobus/isobus/can_general_parameter_group_numbers.hpp"
#include "isobus/isobus/isobus_data_dictionary.hpp"

#include <iomanip>
#include <sstream>
#include <utility>

enum class CommandStarter
{
	ECU,
	VT,
	Any
};

const std::map<std::uint32_t, std::pair<CommandStarter, const char *>> VT_COMMANDS = {
	{ 0x00, { CommandStarter::VT, "Soft key pressed or released" } },
	{ 0x01, { CommandStarter::VT, "Button pressed or released" } },
	{ 0x02, { CommandStarter::VT, "Screen touched" } },
	{ 0x03, { CommandStarter::VT, "Input field selected" } },
	{ 0x04, { CommandStarter::VT, "Escape pressed" } },
	{ 0x05, { CommandStarter::VT, "Number entered" } },
	{ 0x06, { CommandStarter::VT, "Error in active mask" } },
	{ 0x07, { CommandStarter::VT, "Error in soft key mask" } },
	{ 0x08, { CommandStarter::VT, "Text entered" } },
	{ 0x09, { CommandStarter::VT, "User layout shown or hidden" } },
	{ 0x0A, { CommandStarter::VT, "Sound cut off" } },
	{ 0x11, { CommandStarter::ECU, "Object pool transfer" } },
	{ 0x12, { CommandStarter::ECU, "End of object pool" } },
	{ 0x20, { CommandStarter::VT, "Assign auxiliary input (type 1)" } },
	{ 0x21, { CommandStarter::Any, "Auxiliary input status (type 1)" } },
	{ 0x22, { CommandStarter::ECU, "Preferred auxiliary inputs" } },
	{ 0x23, { CommandStarter::Any, "Auxiliary input maintenance" } },
	{ 0x24, { CommandStarter::VT, "Assign auxiliary input" } },
	{ 0x25, { CommandStarter::VT, "Turn auxiliary input on or off" } },
	{ 0x26, { CommandStarter::Any, "Auxiliary input status" } },
	{ 0x27, { CommandStarter::ECU, "Get auxiliary capabilities" } },
	{ 0x90, { CommandStarter::ECU, "Select active working set" } },
	{ 0x92, { CommandStarter::ECU, "Escape from input" } },
	{ 0xA0, { CommandStarter::ECU, "Show or hide object" } },
	{ 0xA1, { CommandStarter::ECU, "Enable or disable object" } },
	{ 0xA2, { CommandStarter::ECU, "Select input field" } },
	{ 0xA3, { CommandStarter::ECU, "Play sound" } },
	{ 0xA4, { CommandStarter::ECU, "Set sound volume" } },
	{ 0xA5, { CommandStarter::ECU, "Move object" } },
	{ 0xA6, { CommandStarter::ECU, "Change size" } },
	{ 0xA7, { CommandStarter::ECU, "Change background colour" } },
	{ 0xA8, { CommandStarter::ECU, "Change numeric value" } },
	{ 0xA9, { CommandStarter::ECU, "Change line end point" } },
	{ 0xAA, { CommandStarter::ECU, "Change font" } },
	{ 0xAB, { CommandStarter::ECU, "Change line style" } },
	{ 0xAC, { CommandStarter::ECU, "Change fill" } },
	{ 0xAD, { CommandStarter::ECU, "Change active mask" } },
	{ 0xAE, { CommandStarter::ECU, "Change soft key mask" } },
	{ 0xAF, { CommandStarter::ECU, "Change attribute" } },
	{ 0xB0, { CommandStarter::ECU, "Change alarm priority" } },
	{ 0xB1, { CommandStarter::ECU, "Change list item" } },
	{ 0xB2, { CommandStarter::ECU, "Delete object pool" } },
	{ 0xB3, { CommandStarter::ECU, "Change text" } },
	{ 0xB4, { CommandStarter::ECU, "Place object" } },
	{ 0xB5, { CommandStarter::ECU, "Change object label" } },
	{ 0xB6, { CommandStarter::ECU, "Change polygon point" } },
	{ 0xB7, { CommandStarter::ECU, "Change polygon scale" } },
	{ 0xB8, { CommandStarter::ECU, "Draw graphics" } },
	{ 0xB9, { CommandStarter::ECU, "Get attribute" } },
	{ 0xBA, { CommandStarter::ECU, "Select colour map" } },
	{ 0xBB, { CommandStarter::ECU, "Identify VT" } },
	{ 0xBC, { CommandStarter::ECU, "Run macro (extended)" } },
	{ 0xBD, { CommandStarter::ECU, "Lock or unlock mask" } },
	{ 0xBE, { CommandStarter::ECU, "Run macro" } },
	{ 0xC0, { CommandStarter::ECU, "Get memory" } },
	{ 0xC1, { CommandStarter::ECU, "Get supported characters" } },
	{ 0xC2, { CommandStarter::ECU, "Get number of soft keys" } },
	{ 0xC3, { CommandStarter::ECU, "Get fonts" } },
	{ 0xC4, { CommandStarter::ECU, "Get window mask data" } },
	{ 0xC5, { CommandStarter::ECU, "Get supported objects" } },
	{ 0xC6, { CommandStarter::ECU, "Screen capture" } },
	{ 0xC7, { CommandStarter::ECU, "Get screen hardware" } },
	{ 0xD0, { CommandStarter::ECU, "Store object pool" } },
	{ 0xD1, { CommandStarter::ECU, "Load stored object pool" } },
	{ 0xD2, { CommandStarter::ECU, "Delete stored object pool" } },
	{ 0xD3, { CommandStarter::ECU, "List stored object pools (extended)" } },
	{ 0xD4, { CommandStarter::ECU, "Store object pool (extended)" } },
	{ 0xD5, { CommandStarter::ECU, "Load stored object pool (extended)" } },
	{ 0xD6, { CommandStarter::ECU, "Delete stored object pool (extended)" } },
	{ 0xDF, { CommandStarter::ECU, "List stored object pools" } },
	{ 0xE0, { CommandStarter::ECU, "List stored object pools" } },
	{ 0xFD, { CommandStarter::Any, "Unsupported command" } },
	{ 0xFE, { CommandStarter::Any, "VT status" } },
	{ 0xFF, { CommandStarter::Any, "Working set maintenance" } }
};

const std::map<std::uint32_t, const char *> PROCESS_DATA_COMMANDS = {
	{ 0x00, "Request version" },
	{ 0x01, "Check stored device description" },
	{ 0x02, "Request value" },
	{ 0x03, "Value" },
	{ 0x04, "Measure by time" },
	{ 0x05, "Measure by distance" },
	{ 0x06, "Measure above minimum" },
	{ 0x07, "Measure below maximum" },
	{ 0x08, "Measure on change" },
	{ 0x09, "Peer control assignment" },
	{ 0x0A, "Set value" },
	{ 0x0D, "Value acknowledge" },
	{ 0x0E, "Task controller status" },
	{ 0x0F, "Client task status" },
	{ 0x10, "Version" },
	{ 0x11, "Check stored device description (answer)" },
	{ 0x20, "Identify task controller" },
	{ 0x21, "Check stored device language" },
	{ 0x31, "Check stored device language (answer)" },
	{ 0x41, "Request device description transfer" },
	{ 0x51, "Request device description transfer (answer)" },
	{ 0x61, "Device description transfer" },
	{ 0x71, "Device description transfer (answer)" },
	{ 0x81, "Device description on or off" },
	{ 0x91, "Device description on or off (answer)" },
	{ 0xA1, "Delete device description" },
	{ 0xB1, "Delete device description (answer)" },
	{ 0xC1, "Change designator" },
	{ 0xD1, "Change designator (answer)" }
};

const std::map<std::uint32_t, const char *> MESSAGE_NAMES = {
	{ 0x0000, "Engine speed or torque request" },
	{ 0x0100, "Transmission control" },
	{ 0x0700, "Valve pressure" },
	{ 0x2300, "TIM server to client" },
	{ 0x2400, "TIM client to server" },
	{ 0x3C00, "TIM server status" },
	{ 0x3D00, "TIM client status" },
	{ 0x4800, "TIM server setup" },
	{ 0x4900, "TIM client setup" },
	{ 0x8D00, "Sequence control client to master" },
	{ 0x8E00, "Sequence control master to client" },
	{ 0xAA00, "Client to file server" },
	{ 0xAB00, "File server to client" },
	{ 0xAC00, "Guidance machine info" },
	{ 0xAD00, "Guidance system command" },
	{ 0xC300, "Clear one trouble code (DM22)" },
	{ 0xCC00, "Request for repetition rate" },
	{ 0xD000, "Background lighting level" },
	{ 0xD700, "Binary data transfer (DM16)" },
	{ 0xD800, "Memory access response (DM15)" },
	{ 0xD900, "Memory access request (DM14)" },
	{ 0xDF00, "Stop start broadcast (DM13)" },
	{ 0xEE00, "Address claim" },
	{ 0xEF00, "Proprietary A" },
	{ 0xF003, "Accelerator pedal and engine load" },
	{ 0xF004, "Engine speed and torque" },
	{ 0xF022, "Machine selected speed" },
	{ 0xF0E4, "Heartbeat" },
	{ 0xFC8D, "Product identification" },
	{ 0xFC8E, "Functionalities" },
	{ 0xFD02, "Stop all implements switch" },
	{ 0xFD07, "Direct lamp control" },
	{ 0xFD32, "Diagnostic protocol" },
	{ 0xFD42, "Compliance certification" },
	{ 0xFD43, "Machine speed command" },
	{ 0xFDC5, "ECU identification" },
	{ 0xFDCC, "Operator light controls" },
	{ 0xFE08, "Required tractor facilities" },
	{ 0xFE09, "Tractor facilities" },
	{ 0xFE0A, "Tractor control response" },
	{ 0xFE0B, "Tractor control mode" },
	{ 0xFE0C, "Working set member" },
	{ 0xFE0D, "Working set master" },
	{ 0xFE0E, "Response for repetition rate" },
	{ 0xFE0F, "Language command" },
	{ 0xFE40, "Lighting data" },
	{ 0xFE41, "Lighting command" },
	{ 0xFE42, "Hitch and PTO command" },
	{ 0xFE43, "Rear PTO" },
	{ 0xFE44, "Front PTO" },
	{ 0xFE45, "Rear hitch" },
	{ 0xFE46, "Front hitch" },
	{ 0xFE47, "Maintain power" },
	{ 0xFE48, "Wheel based speed" },
	{ 0xFE49, "Ground based speed" },
	{ 0xFE56, "Diesel exhaust fluid tank" },
	{ 0xFE68, "Vehicle fluids" },
	{ 0xFEAE, "Air supply pressure" },
	{ 0xFECA, "Active trouble codes (DM1)" },
	{ 0xFECB, "Previous trouble codes (DM2)" },
	{ 0xFECC, "Clear previous codes (DM3)" },
	{ 0xFED3, "Clear active codes (DM11)" },
	{ 0xFED8, "Commanded address" },
	{ 0xFEDA, "Software identification" },
	{ 0xFEE5, "Engine hours" },
	{ 0xFEE6, "Time and date" },
	{ 0xFEE8, "Vehicle direction and speed" },
	{ 0xFEE9, "Fuel consumption" },
	{ 0xFEEB, "Component identification" },
	{ 0xFEEC, "Vehicle identification" },
	{ 0xFEEE, "Engine temperature" },
	{ 0xFEEF, "Engine fluid level and pressure" },
	{ 0xFEF1, "Cruise control and vehicle speed" },
	{ 0xFEF2, "Fuel economy" },
	{ 0xFEF3, "Vehicle position" },
	{ 0xFEF5, "Ambient conditions" },
	{ 0xFEF6, "Intake and exhaust conditions" },
	{ 0xFEF7, "Vehicle electrical power" },
	{ 0xFEF8, "Transmission fluids" },
	{ 0xFEFC, "Dash display" },
	{ 0x1EF00, "Proprietary A2" },
	{ 0x1F010, "System time" },
	{ 0x1F112, "Vessel heading" },
	{ 0x1F113, "Rate of turn" },
	{ 0x1F801, "Position" },
	{ 0x1F802, "Course and speed over ground" },
	{ 0x1F803, "Position delta" },
	{ 0x1F805, "GNSS position" },
	{ 0x1F814, "Datum" }
};

const std::map<std::uint32_t, const char *> GLOBAL_FUNCTIONS = {
	{ 0, "Engine" },
	{ 1, "Auxiliary power unit" },
	{ 2, "Electric propulsion" },
	{ 3, "Transmission" },
	{ 4, "Battery pack monitor" },
	{ 5, "Shift control" },
	{ 6, "Rear PTO control" },
	{ 7, "Steering axle" },
	{ 8, "Drive axle" },
	{ 9, "Brake system" },
	{ 10, "Steering axle brakes" },
	{ 11, "Drive axle brakes" },
	{ 12, "Engine retarder" },
	{ 13, "Driveline retarder" },
	{ 14, "Cruise control" },
	{ 15, "Fuel system" },
	{ 16, "Steering control" },
	{ 17, "Steering axle suspension" },
	{ 18, "Drive axle suspension" },
	{ 19, "Instrument cluster" },
	{ 20, "Trip recorder" },
	{ 21, "Cab climate control" },
	{ 22, "Aerodynamic control" },
	{ 23, "Vehicle navigation" },
	{ 24, "Vehicle security" },
	{ 25, "Network interconnect" },
	{ 26, "Body controller" },
	{ 27, "Front PTO control" },
	{ 28, "Off-vehicle gateway" },
	{ 29, "Virtual terminal" },
	{ 30, "Management computer" },
	{ 31, "Propulsion battery charger" },
	{ 32, "Headway control" },
	{ 33, "System monitor" },
	{ 34, "Hydraulic pump control" },
	{ 35, "Suspension control" },
	{ 36, "Pneumatic control" },
	{ 37, "Cab controller" },
	{ 38, "Tire pressure control" },
	{ 39, "Ignition control" },
	{ 40, "Seat control" },
	{ 41, "Lighting controls" },
	{ 42, "Water pump control" },
	{ 43, "Transmission display" },
	{ 44, "Exhaust emission control" },
	{ 45, "Stability control" },
	{ 46, "Oil sensor" },
	{ 47, "Information system" },
	{ 48, "Ramp control" },
	{ 49, "Clutch control" },
	{ 50, "Auxiliary heater" },
	{ 51, "Collision warning" },
	{ 52, "Chassis controller" },
	{ 53, "Alternator" },
	{ 54, "Cellular radio" },
	{ 55, "Satellite radio" },
	{ 56, "Radio" },
	{ 57, "Steering column" },
	{ 58, "Fan drive control" },
	{ 59, "Starter" },
	{ 60, "Cab display" },
	{ 61, "File server or printer" },
	{ 62, "On-board diagnostics" },
	{ 63, "Engine valve controller" },
	{ 64, "Endurance braking" },
	{ 65, "Gas flow measurement" },
	{ 66, "I/O controller" },
	{ 67, "Electrical system controller" },
	{ 68, "Aftertreatment gas measurement" },
	{ 69, "Exhaust aftertreatment" },
	{ 70, "Auxiliary regeneration device" },
	{ 71, "Transfer case control" },
	{ 72, "Coolant valve controller" },
	{ 73, "Rollover detection" },
	{ 74, "Lubrication system" },
	{ 75, "Supplemental fan" },
	{ 76, "Temperature sensor" },
	{ 77, "Fuel properties sensor" },
	{ 78, "Fire suppression" },
	{ 79, "Power systems manager" },
	{ 80, "Electric powertrain" },
	{ 81, "Hydraulic powertrain" },
	{ 82, "File server" },
	{ 83, "Printer" },
	{ 84, "Start aid device" },
	{ 85, "Engine injection control" },
	{ 86, "EV communication controller" },
	{ 87, "Driver impairment device" },
	{ 88, "Electric power converter" },
	{ 89, "Supply equipment communication" },
	{ 90, "Vehicle adapter communication" },
	{ 91, "Accessory motor controller" },
	{ 92, "Current sensor" },
	{ 93, "Fuel cell system" },
	{ 94, "Auxiliary display" }
};

const std::map<std::uint32_t, const char *> DEVICE_CLASSES = {
	{ 1, "Tractor" },
	{ 2, "Tillage" },
	{ 3, "Secondary tillage" },
	{ 4, "Planter" },
	{ 5, "Fertilizer" },
	{ 6, "Sprayer" },
	{ 7, "Harvester" },
	{ 8, "Root harvester" },
	{ 9, "Forage" },
	{ 10, "Irrigation" },
	{ 11, "Trailer" },
	{ 12, "Farmyard" },
	{ 13, "Powered device" },
	{ 14, "Special crop" },
	{ 15, "Earthwork" },
	{ 16, "Skidder" },
	{ 17, "Sensor" },
	{ 19, "Timber harvester" },
	{ 20, "Forwarder" },
	{ 21, "Timber loader" },
	{ 22, "Timber processor" },
	{ 23, "Mulcher" },
	{ 24, "Utility vehicle" },
	{ 25, "Slurry" },
	{ 26, "Feeder" },
	{ 27, "Weeder" },
	{ 28, "Mower" },
	{ 29, "Material handling" }
};

const std::map<std::uint32_t, const char *> MACHINE_FUNCTIONS = {
	{ 128, "rate control" },
	{ 129, "section control" },
	{ 130, "product pressure" },
	{ 131, "position control" },
	{ 132, "machine control" },
	{ 133, "product flow" },
	{ 134, "product level" },
	{ 135, "height control" },
	{ 136, "frame control" },
	{ 137, "down pressure" }
};

const std::map<std::uint32_t, const char *> DEVICE_FUNCTIONS = {
	{ (0 << 8) | 128, "Non-VT display" },
	{ (0 << 8) | 129, "Operator controls" },
	{ (0 << 8) | 130, "Task controller" },
	{ (0 << 8) | 131, "Position control" },
	{ (0 << 8) | 132, "Machine control" },
	{ (0 << 8) | 133, "Foreign object detection" },
	{ (0 << 8) | 134, "Tractor ECU" },
	{ (0 << 8) | 135, "Sequence control master" },
	{ (0 << 8) | 136, "Product dosing" },
	{ (0 << 8) | 137, "Product treatment" },
	{ (0 << 8) | 139, "Data logger" },
	{ (0 << 8) | 140, "Decision support" },
	{ (0 << 8) | 141, "Lighting controller" },
	{ (0 << 8) | 142, "TIM server" },
	{ (1 << 8) | 129, "Tractor valve control" },
	{ (1 << 8) | 130, "Tractor rear hitch" },
	{ (1 << 8) | 131, "Tractor front hitch" },
	{ (1 << 8) | 134, "Tractor centre hitch" },
	{ (2 << 8) | 135, "Tillage depth control" },
	{ (3 << 8) | 135, "Secondary tillage depth control" },
	{ (4 << 8) | 135, "Planter depth control" },
	{ (7 << 8) | 128, "Harvester tailing monitor" },
	{ (7 << 8) | 129, "Harvester header control" },
	{ (7 << 8) | 130, "Harvester loss monitor" },
	{ (7 << 8) | 131, "Harvester moisture" },
	{ (7 << 8) | 135, "Harvester header height" },
	{ (8 << 8) | 135, "Root harvester depth control" },
	{ (9 << 8) | 128, "Forage twine wrapper" },
	{ (9 << 8) | 129, "Forage packaging" },
	{ (9 << 8) | 131, "Forage moisture" },
	{ (11 << 8) | 136, "Trailer unload control" },
	{ (15 << 8) | 135, "Earthwork depth control" },
	{ (17 << 8) | 128, "Guidance feeler" },
	{ (17 << 8) | 129, "Camera" },
	{ (17 << 8) | 130, "Crop scouting" },
	{ (17 << 8) | 131, "Material sensor" },
	{ (17 << 8) | 132, "Inertial sensor" },
	{ (17 << 8) | 135, "Product mass sensor" },
	{ (17 << 8) | 136, "Vibration sensor" },
	{ (17 << 8) | 137, "Weather station" },
	{ (17 << 8) | 138, "Soil sensor" },
	{ (17 << 8) | 139, "Transmission shaft sensor" }
};

const char *const ACKNOWLEDGEMENTS[] = { "Accepted", "Not supported", "Access denied", "Busy" };
const char *const VALVE_MESSAGES[] = { "estimated flow", "measured flow", "command" };

std::uint32_t BusTrafficNames::get_command(std::uint32_t parameterGroupNumber, const isobus::DataSpan<const std::uint8_t> &data)
{
	using PGN = isobus::CANLibParameterGroupNumber;

	switch (static_cast<PGN>(parameterGroupNumber))
	{
		case PGN::VirtualTerminalToECU:
		case PGN::ECUtoVirtualTerminal:
			return (0 != data.size()) ? data[0] : NO_COMMAND;

		case PGN::ProcessData:
		{
			if (0 == data.size())
			{
				return NO_COMMAND;
			}

			const std::uint32_t command = data[0] & 0x0F;
			if (1 >= command)
			{
				return data[0];
			}
			if (!has_data_dictionary_identifier(command))
			{
				return command;
			}
			const std::uint32_t dataDictionaryIdentifier = (4 <= data.size()) ? static_cast<std::uint32_t>(data[2] | (data[3] << 8)) : 0xFFFF;
			return command | (dataDictionaryIdentifier << 8);
		}

		case PGN::ParameterGroupNumberRequest:
			return (3 <= data.size()) ? read_parameter_group_number(data, 0) : NO_COMMAND;

		case PGN::Acknowledge:
		{
			// The upper half of the control byte only says how the group function is given
			const std::uint32_t response = (8 <= data.size()) ? (data[0] & 0x0F) : 0xFF;
			return (3 >= response) ? ((response << 18) | read_parameter_group_number(data, 5)) : NO_COMMAND;
		}

		default:
			return NO_COMMAND;
	}
}

std::string BusTrafficNames::get_message_name(std::uint32_t parameterGroupNumber, std::uint32_t command)
{
	using PGN = isobus::CANLibParameterGroupNumber;

	switch (static_cast<PGN>(parameterGroupNumber))
	{
		case PGN::VirtualTerminalToECU:
			return get_virtual_terminal_name(true, command);

		case PGN::ECUtoVirtualTerminal:
			return get_virtual_terminal_name(false, command);

		case PGN::ProcessData:
			return get_process_data_name(command);

		case PGN::ParameterGroupNumberRequest:
			return (NO_COMMAND == command) ? "Request" : "Request: " + get_parameter_group_number_name(command & 0x3FFFF);

		case PGN::Acknowledge:
			return (NO_COMMAND == command) ? "Acknowledge" : std::string(ACKNOWLEDGEMENTS[(command >> 18) & 0x03]) + ": " + get_parameter_group_number_name(command & 0x3FFFF);

		default:
			break;
	}

	if ((FIRST_VALVE_PARAMETER_GROUP_NUMBER <= parameterGroupNumber) && (LAST_VALVE_PARAMETER_GROUP_NUMBER >= parameterGroupNumber))
	{
		return "Valve " + std::to_string(parameterGroupNumber & 0x0F) + " " + VALVE_MESSAGES[(parameterGroupNumber - FIRST_VALVE_PARAMETER_GROUP_NUMBER) >> 4];
	}
	if ((FIRST_PROPRIETARY_B_PARAMETER_GROUP_NUMBER <= parameterGroupNumber) && (LAST_PROPRIETARY_B_PARAMETER_GROUP_NUMBER >= parameterGroupNumber))
	{
		return "Proprietary B (" + to_hex(parameterGroupNumber, 4) + ")";
	}
	return find_name(MESSAGE_NAMES, parameterGroupNumber);
}

std::string BusTrafficNames::get_device_name(const isobus::NAME &name)
{
	const std::uint8_t function = name.get_function_code();
	const std::uint8_t deviceClass = name.get_device_class();

	if (FIRST_INDUSTRY_DEPENDENT_FUNCTION > function)
	{
		return find_name(GLOBAL_FUNCTIONS, function);
	}
	if (static_cast<std::uint8_t>(isobus::NAME::IndustryGroup::AgriculturalAndForestryEquipment) != name.get_industry_group())
	{
		return {};
	}

	const std::string deviceFunction = find_name(DEVICE_FUNCTIONS, (static_cast<std::uint32_t>(deviceClass) << 8) | function);
	if (!deviceFunction.empty())
	{
		return deviceFunction;
	}

	const std::string className = find_name(DEVICE_CLASSES, deviceClass);
	const std::string machineFunction = find_name(MACHINE_FUNCTIONS, function);
	return (className.empty() || machineFunction.empty()) ? className : className + " " + machineFunction;
}

bool BusTrafficNames::has_data_dictionary_identifier(std::uint32_t command)
{
	return ((2 <= command) && (8 >= command)) || (0x0A == command) || (0x0D == command);
}

std::uint32_t BusTrafficNames::read_parameter_group_number(const isobus::DataSpan<const std::uint8_t> &data, std::size_t offset)
{
	return static_cast<std::uint32_t>(data[offset] | (data[offset + 1] << 8) | (data[offset + 2] << 16)) & 0x3FFFF;
}

std::string BusTrafficNames::get_virtual_terminal_name(bool isFromVirtualTerminal, std::uint32_t command)
{
	const std::string direction = isFromVirtualTerminal ? "VT to ECU" : "ECU to VT";

	if (NO_COMMAND == command)
	{
		return direction;
	}

	const auto found = VT_COMMANDS.find(command);
	if (VT_COMMANDS.end() == found)
	{
		const bool isProprietary = (FIRST_PROPRIETARY_VT_COMMAND <= command) && (LAST_PROPRIETARY_VT_COMMAND >= command);
		return (isProprietary ? "Proprietary" : direction + ",") + " command " + to_hex(command, 2);
	}

	const CommandStarter starter = found->second.first;
	const bool isAnswer = isFromVirtualTerminal ? (CommandStarter::ECU == starter) : (CommandStarter::VT == starter);
	return std::string(found->second.second) + (isAnswer ? " (answer)" : "");
}

std::string BusTrafficNames::get_process_data_name(std::uint32_t command)
{
	if (NO_COMMAND == command)
	{
		return "Process data";
	}

	std::string name = find_name(PROCESS_DATA_COMMANDS, command & 0xFF);
	if (name.empty())
	{
		return "Process data, command " + to_hex(command & 0xFF, 2);
	}

	const auto dataDictionaryIdentifier = static_cast<std::uint16_t>(command >> 8);
	if (has_data_dictionary_identifier(command & 0x0F) && (0xFFFF != dataDictionaryIdentifier))
	{
		const auto &entry = isobus::DataDictionary::get_entry(dataDictionaryIdentifier);
		const bool isStandard = (entry.ddi == dataDictionaryIdentifier) && (FIRST_PROPRIETARY_DATA_DICTIONARY_IDENTIFIER > dataDictionaryIdentifier);
		name += ": " + (isStandard ? entry.name : "DDI " + std::to_string(dataDictionaryIdentifier));
	}
	return name;
}

std::string BusTrafficNames::get_parameter_group_number_name(std::uint32_t parameterGroupNumber)
{
	const std::string name = get_message_name(parameterGroupNumber, NO_COMMAND);
	return name.empty() ? to_hex(parameterGroupNumber, 4) : name;
}

std::string BusTrafficNames::find_name(const std::map<std::uint32_t, const char *> &names, std::uint32_t number)
{
	const auto found = names.find(number);
	return (names.end() != found) ? found->second : "";
}

std::string BusTrafficNames::to_hex(std::uint32_t value, int minimumDigits)
{
	std::ostringstream stream;
	stream << "0x" << std::uppercase << std::hex << std::setfill('0') << std::setw(minimumDigits) << value;
	return stream.str();
}

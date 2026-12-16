//================================================================================================
/// @file CANAdapterMatch.hpp
///
/// @brief Finds the CAN adapter the user picked in a fresh listing of the attached adapters
/// @author AhmedWasmi
///
/// @copyright 2026 The Open-Agriculture Developers
//================================================================================================
#ifndef CAN_ADAPTER_MATCH_HPP
#define CAN_ADAPTER_MATCH_HPP

#include "isobus/hardware_integration/can_hardware_plugin.hpp"

#include <string>
#include <vector>

/// @brief The CAN adapter the user picked, as it is saved in the settings
struct SavedCANAdapter
{
	/// @brief How the adapter is found again in a fresh listing
	enum class MatchBy
	{
		Serial, ///< By `serial`, because `name` can change, like Kvaser's channel numbers
		Name ///< By `name`, for drivers whose adapters are chosen by channel, like PCAN
	};

	std::string name; ///< The `name` of the adapter when it was picked
	std::string serial; ///< The `serial` of the adapter when it was picked
	std::string description; ///< The `description` of the adapter when it was picked, to tell the user which one is missing
	bool isVirtual = false; ///< `true` if a virtual channel was picked
	MatchBy matchBy = MatchBy::Serial; ///< How the adapter is found again

	/// @brief Returns if an adapter was picked
	/// @returns `true` if an adapter was picked, `false` if the driver's default is used
	bool is_set() const;
};

/// @brief The result of looking up the saved adapter
enum class CANAdapterMatchResult
{
	Found, ///< Exactly one listed adapter is the saved one
	NotFound, ///< No listed adapter is the saved one
	Ambiguous ///< Several listed adapters could be the saved one, so none is picked
};

/// @brief Looks up the saved adapter in a fresh listing
/// @details A saved virtual channel only matches a virtual channel, and a real adapter only a real one, so a
/// virtual channel never opens a real bus when the numbers shift, and the other way round. Adapters matched by
/// serial are found whatever their current `name`; if several have the saved serial, the one with the saved `name`
/// is taken, and if there's none such, the result is ambiguous. A virtual channel and an adapter without a serial
/// are matched by `name`.
/// @param[in] devices The adapters the driver lists now
/// @param[in] saved The saved adapter, which must be set
/// @param[out] match The listed adapter, if one is found
/// @returns Whether exactly one adapter was found
CANAdapterMatchResult find_saved_can_adapter(const std::vector<isobus::CANDeviceInfo> &devices, const SavedCANAdapter &saved, isobus::CANDeviceInfo &match);

/// @brief Makes the adapter to save from a listed adapter
/// @param[in] device The listed adapter the user picked
/// @param[in] matchBy How the adapter is found again, `MatchBy::Name` for drivers chosen by channel
/// @returns The adapter to save
SavedCANAdapter make_saved_can_adapter(const isobus::CANDeviceInfo &device, SavedCANAdapter::MatchBy matchBy);

/// @brief Returns the text that shows an adapter in the list: its `description`, or its `name` if it has none
/// @param[in] device The adapter to show
/// @returns The text to show
std::string can_adapter_text(const isobus::CANDeviceInfo &device);

/// @brief Returns a SocketCAN interface's name with its description, like "can0 (mcp251x)"
/// @param[in] name The interface name
/// @param[in] description The USB product or driver name, may be empty
/// @returns The text to show
std::string can_interface_text(const std::string &name, const std::string &description);

/// @brief Returns if an adapter's serial must be shown to tell it from another listed adapter
/// @details This is the case when another listed adapter, not the same one, would be shown with the same text,
/// like two candleLight adapters or two Kvasers of the same model. An adapter without a serial never needs it.
/// @param[in] devices The adapters the driver lists now
/// @param[in] device The adapter to show, which may be one of `devices` or a saved adapter that isn't listed
/// @returns `true` if the serial must be shown
bool can_adapter_needs_serial(const std::vector<isobus::CANDeviceInfo> &devices, const isobus::CANDeviceInfo &device);

#endif // CAN_ADAPTER_MATCH_HPP

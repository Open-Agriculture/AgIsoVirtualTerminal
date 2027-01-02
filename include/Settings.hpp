//================================================================================================
/// @file Settings.hpp
///
/// @brief Loads and holds the saved VT settings
/// @author Miklos Marton
///
/// @copyright 2025 The Open-Agriculture Developers
//================================================================================================

#ifndef SETTINGS_HPP
#define SETTINGS_HPP

#include "JuceHeader.h"

class Settings
{
public:
	Settings();
	~Settings();

	bool load_settings();
	std::shared_ptr<ValueTree> settingsValueTree();

	/// @brief Returns the file the settings are saved in
	static File get_settings_file();

	/// @brief Generates and saves a serial number if the loaded settings have none
	/// @returns true if the serial number is in the settings file, so the next start has the same one
	bool ensure_serial_number();

	/// @brief Returns the identity number for the VT's NAME
	/// @returns The lowest 21 bits of the serial number
	std::uint32_t identity_number() const;

	/// @brief Returns the address to claim first, the last claimed one if the NAME is unchanged
	/// @param[in] name The VT's full NAME
	/// @returns The preferred address
	std::uint8_t preferred_address(std::uint64_t name) const;

	/// @brief Saves the claimed address and leaves the other saved settings alone
	/// @param[in] address The claimed address
	/// @param[in] name The NAME it was claimed with, in hex
	/// @returns true if the settings file was written
	static bool save_claimed_address(int address, const String &name);

	/// @brief Saves the window's position and size and leaves the other saved settings alone
	/// @param[in] windowState The window state, in JUCE's form
	/// @returns true if the settings file was written
	static bool save_window_state(const String &windowState);

	int vt_number() const;

private:
	std::shared_ptr<ValueTree> m_settings;
	int m_vtNumber = 1;
};

#endif // SETTINGS_HPP

//================================================================================================
/// @file ConfigureHardwareComponent.hpp
///
/// @brief Defines a GUI component which allows selecting and configuring a hardware interface.
/// @author Adrian Del Grosso
///
/// @copyright 2023 The Open-Agriculture Contributors
//================================================================================================
#ifndef CONFIGURE_HARDWARE_COMPONENT_HPP
#define CONFIGURE_HARDWARE_COMPONENT_HPP

#include "isobus/hardware_integration/can_hardware_interface.hpp"

#include <JuceHeader.h>

class ConfigureHardwareWindow;

class ConfigureHardwareComponent : public Component
{
public:
	ConfigureHardwareComponent(ConfigureHardwareWindow &parent, std::vector<std::shared_ptr<isobus::CANHardwarePlugin>> &canDrivers);

	void paint(Graphics &graphics) override;

	void resized() override;

	static constexpr int WIDTH = 440; ///< The width of the dialog
	static constexpr int HEIGHT = 276; ///< The height of the dialog

private:
	/// @brief Returns if a driver can list its adapters
	/// @param[in] driverIndex The index of the driver in the CAN driver list
	/// @returns `true` if the adapter list is shown for the driver
	static bool can_list_adapters(std::uint32_t driverIndex);

	/// @brief Lists the adapters of a driver that can list them
	/// @param[in] driverIndex The index of the driver in the CAN driver list
	/// @returns The adapters attached now
	static std::vector<isobus::CANDeviceInfo> list_adapters(std::uint32_t driverIndex);

	/// @brief Fills the adapter list for the selected driver, or hides it if the driver can't list its adapters
	void update_adapter_list();

	static constexpr int FIRST_DEVICE_ITEM_ID = 1; ///< Kvaser's first connected device, as with no adapter picked
	static constexpr int MISSING_ADAPTER_ITEM_ID = 2; ///< The picked adapter, which isn't connected now
	static constexpr int FIRST_LISTED_ITEM_ID = 100; ///< The first listed adapter, the others follow

	ConfigureHardwareWindow &parentWindow;
	ComboBox hardwareInterfaceSelector;
	ComboBox adapterSelector;
	TextButton refreshButton;
	Label adapterNote;
	TextEditor socketCANNameEditor;
	TextEditor touCANSerialEditor;
	TextButton okButton;
	TextButton cancelButton;
	std::vector<std::shared_ptr<isobus::CANHardwarePlugin>> &parentCANDrivers;
	std::vector<isobus::CANDeviceInfo> listedAdapters; ///< The adapters in the adapter list, in item ID order
	std::uint32_t listedDriverIndex = 0xFFFFFFFF; ///< The driver the adapter list was filled for

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ConfigureHardwareComponent)
};

#endif // CONFIGURE_HARDWARE_COMPONENT_HPP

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

#include "CANAdapterMatch.hpp"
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

	/// @brief Returns the names of the drivers in the driver list, in the order of the CAN driver list
	/// @returns The driver names
	static StringArray driver_names();

	/// @brief Shows the fields of the selected driver
	void on_driver_changed();

	/// @brief Returns the drivers this build supports, for the note shown when no adapter is listed
	/// @returns The driver names, separated by commas
	static String supported_drivers();

	/// @brief Returns the index of the selected driver in the CAN driver list
	/// @returns The selected driver's index
	std::uint32_t selected_driver_index() const;

	/// @brief Fills the adapter list for the selected driver, or hides it if the driver can't list its adapters
	void update_adapter_list();

	/// @brief Returns the adapter an item of the adapter list stands for
	/// @param[in] itemID The item's ID in the adapter list
	/// @returns The adapter, not set for the driver's default
	SavedCANAdapter adapter_for_item(int itemID) const;

	/// @brief Returns the text that shows an adapter in the list, with its serial when another listed adapter reads the same
	/// @param[in] device The adapter to show
	/// @returns The text to show
	String adapter_label(const isobus::CANDeviceInfo &device) const;

	/// @brief Applies and saves the selected driver and adapter, then closes the dialog
	void apply_selection();

	static constexpr int FIRST_DEVICE_ITEM_ID = 1; ///< Kvaser's or CANsub's first device found, as with no adapter picked
	static constexpr int MISSING_ADAPTER_ITEM_ID = 2; ///< The picked adapter, when it isn't the only listed match now
	static constexpr int FIRST_LISTED_ITEM_ID = 100; ///< The first listed adapter, the others follow

	ConfigureHardwareWindow &parentWindow;
	ComboBox hardwareInterfaceSelector;
	ComboBox adapterSelector;
	TextButton refreshButton;
	Label adapterNote;
	TextEditor touCANSerialEditor;
	TextEditor canlinkAddressEditor;
	TextButton okButton;
	TextButton cancelButton;
	std::vector<std::shared_ptr<isobus::CANHardwarePlugin>> &parentCANDrivers;
	std::vector<isobus::CANDeviceInfo> listedAdapters; ///< The adapters in the adapter list, in item ID order
	std::uint32_t listedDriverIndex = 0xFFFFFFFF; ///< The driver the adapter list was filled for
	SavedCANAdapter missingAdapter; ///< The adapter the MISSING_ADAPTER_ITEM_ID item stands for

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ConfigureHardwareComponent)
};

#endif // CONFIGURE_HARDWARE_COMPONENT_HPP

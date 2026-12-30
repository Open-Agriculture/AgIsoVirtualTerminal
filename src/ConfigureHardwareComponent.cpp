/*******************************************************************************
** @file       ConfigureHardwareComponent.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "ConfigureHardwareComponent.hpp"

#include "ConfigureHardwareWindow.hpp"
#include "DataMaskRenderAreaComponent.hpp"
#include "ServerMainComponent.hpp"
#include "isobus/isobus/can_stack_logger.hpp"
#include "isobus/utility/to_string.hpp"

#ifdef JUCE_WINDOWS
#include "isobus/hardware_integration/pcan_basic_windows_plugin.hpp"
#include "isobus/hardware_integration/toucan_vscp_canal.hpp"
#ifdef ISOBUS_WINDOWSKVASERCANLIB_AVAILABLE
#include "isobus/hardware_integration/kvaser_canlib_windows_plugin.hpp"
#endif
#ifdef ISOBUS_WINDOWSCANDLELIGHT_AVAILABLE
#include "isobus/hardware_integration/candlelight_windows_plugin.hpp"
#endif
#ifdef ISOBUS_CANSUB_AVAILABLE
#include "isobus/hardware_integration/cansub_plugin.hpp"
#endif
#elif JUCE_LINUX
#include "isobus/hardware_integration/socket_can_interface.hpp"
#endif
#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
#include "isobus/hardware_integration/proemion_canlink_interface.hpp"
#endif
#ifdef ISOBUS_AX141150_AVAILABLE
#include "AX141150Driver.hpp"
#endif

ConfigureHardwareComponent::ConfigureHardwareComponent(ConfigureHardwareWindow &parent, std::vector<std::shared_ptr<isobus::CANHardwarePlugin>> &canDrivers) :
  parentWindow(parent),
  refreshButton(TRANS("Refresh")),
  okButton(TRANS("OK")),
  cancelButton(TRANS("Cancel")),
  parentCANDrivers(canDrivers)
{
	setSize(WIDTH, HEIGHT);
	// OK and Cancel sit side by side in the bottom right corner, as in other dialogs
	okButton.setSize(90, 30);
	okButton.setTopLeftPosition(getWidth() - 10 - okButton.getWidth(), getHeight() - 40);
	okButton.addShortcut(KeyPress(KeyPress::returnKey));
	addAndMakeVisible(okButton);
	cancelButton.setSize(90, 30);
	cancelButton.setTopLeftPosition(okButton.getX() - 10 - cancelButton.getWidth(), okButton.getY());
	cancelButton.addShortcut(KeyPress(KeyPress::escapeKey));
	cancelButton.onClick = [this]() {
		parentWindow.closeButtonPressed();
	};
	addAndMakeVisible(cancelButton);

	hardwareInterfaceSelector.setName("Hardware Interface");
	hardwareInterfaceSelector.setTextWhenNothingSelected(TRANS("Select Hardware Interface"));
	hardwareInterfaceSelector.addItemList(driver_names(), 1);
	int selectedID = 1;

	for (std::uint8_t i = 0; i < parentCANDrivers.size(); i++)
	{
		if ((nullptr != parentCANDrivers.at(i)) &&
		    (parentCANDrivers.at(i) == isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0)))
		{
			selectedID = i + 1;
			break;
		}
	}
	hardwareInterfaceSelector.setSelectedId(selectedID);
	hardwareInterfaceSelector.setSize(getWidth() - 20, 30);
	hardwareInterfaceSelector.setTopLeftPosition(10, 64);
	hardwareInterfaceSelector.onChange = [this]() {
		on_driver_changed();
	};
	addAndMakeVisible(hardwareInterfaceSelector);

#ifdef JUCE_WINDOWS
	auto inputFilter = new TextEditor::LengthAndCharacterRestriction(10, "1234567890");
	touCANSerialEditor.setName("TouCAN Serial Number");
	touCANSerialEditor.setText(isobus::to_string(std::static_pointer_cast<isobus::TouCANPlugin>(parentCANDrivers.at(2))->get_serial_number()));
	touCANSerialEditor.setSize(getWidth() - 20, 30);
	touCANSerialEditor.setTopLeftPosition(10, 124);
	touCANSerialEditor.setInputFilter(inputFilter, true);
	addChildComponent(touCANSerialEditor);
	touCANSerialEditor.setVisible(3 == selectedID);
#endif

#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
	canlinkAddressEditor.setName("CANlink Address");
	canlinkAddressEditor.setText(std::static_pointer_cast<isobus::ProemionCANLinkInterface>(parentCANDrivers.at(ServerMainComponent::CANLINK_DRIVER_INDEX))->get_interface());
	canlinkAddressEditor.setTextToShowWhenEmpty(TRANS("IP address, optionally with :port (default port 30000)"), getLookAndFeel().findColour(TextEditor::textColourId).withAlpha(0.5f));
	canlinkAddressEditor.setInputFilter(new TextEditor::LengthAndCharacterRestriction(64, "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-:"), true);
	canlinkAddressEditor.setSize(getWidth() - 20, 30);
	canlinkAddressEditor.setTopLeftPosition(10, 124);
	addChildComponent(canlinkAddressEditor);
	canlinkAddressEditor.setVisible(ServerMainComponent::CANLINK_DRIVER_INDEX == static_cast<std::uint32_t>(selectedID - 1));
#endif
	const int adapterY = 124;

	adapterSelector.setName("CAN Adapter");
	adapterSelector.setTextWhenNothingSelected(TRANS("Select an adapter"));
	adapterSelector.setSize(getWidth() - 110, 30);
	adapterSelector.setTopLeftPosition(10, adapterY);
	addChildComponent(adapterSelector);

	refreshButton.setSize(80, 30);
	refreshButton.setTopLeftPosition(getWidth() - 90, adapterY);
	refreshButton.onClick = [this]() {
		update_adapter_list();
	};
	addChildComponent(refreshButton);

	adapterNote.setJustificationType(Justification::topLeft);
	adapterNote.setFont(FontOptions(13.0f));
	adapterNote.setSize(getWidth() - 20, 66);
	adapterNote.setTopLeftPosition(10, adapterY + 36);
	addChildComponent(adapterNote);

	update_adapter_list();
	okButton.onClick = [this]() {
		apply_selection();
	};
}

bool ConfigureHardwareComponent::can_list_adapters(std::uint32_t driverIndex)
{
#ifdef JUCE_WINDOWS
	if (ServerMainComponent::PCAN_DRIVER_INDEX == driverIndex)
	{
		return true;
	}
#ifdef ISOBUS_WINDOWSCANDLELIGHT_AVAILABLE
	if (ServerMainComponent::CANDLELIGHT_DRIVER_INDEX == driverIndex)
	{
		return true;
	}
#endif
#ifdef ISOBUS_WINDOWSKVASERCANLIB_AVAILABLE
	if (ServerMainComponent::KVASER_DRIVER_INDEX == driverIndex)
	{
		return true;
	}
#endif
#ifdef ISOBUS_CANSUB_AVAILABLE
	if (ServerMainComponent::CANSUB_DRIVER_INDEX == driverIndex)
	{
		return true;
	}
#endif
#elif JUCE_LINUX
	if (ServerMainComponent::SOCKETCAN_DRIVER_INDEX == driverIndex)
	{
		return true;
	}
#endif
#ifdef ISOBUS_AX141150_AVAILABLE
	if (ServerMainComponent::AX141150_DRIVER_INDEX == driverIndex)
	{
		return true;
	}
#endif
	(void)driverIndex;
	return false;
}

std::vector<isobus::CANDeviceInfo> ConfigureHardwareComponent::list_adapters(std::uint32_t driverIndex)
{
#ifdef JUCE_WINDOWS
	if (ServerMainComponent::PCAN_DRIVER_INDEX == driverIndex)
	{
		return isobus::PCANBasicWindowsPlugin::get_available_devices();
	}
#ifdef ISOBUS_WINDOWSCANDLELIGHT_AVAILABLE
	if (ServerMainComponent::CANDLELIGHT_DRIVER_INDEX == driverIndex)
	{
		return isobus::CandleLightWindowsPlugin::get_available_devices();
	}
#endif
#ifdef ISOBUS_WINDOWSKVASERCANLIB_AVAILABLE
	if (ServerMainComponent::KVASER_DRIVER_INDEX == driverIndex)
	{
		return isobus::KvaserCANlibWindowsPlugin::get_available_devices();
	}
#endif
#ifdef ISOBUS_CANSUB_AVAILABLE
	if (ServerMainComponent::CANSUB_DRIVER_INDEX == driverIndex)
	{
		return isobus::CANsubPlugin::get_available_devices();
	}
#endif
#elif JUCE_LINUX
	if (ServerMainComponent::SOCKETCAN_DRIVER_INDEX == driverIndex)
	{
		return isobus::SocketCANInterface::get_available_devices();
	}
#endif
#ifdef ISOBUS_AX141150_AVAILABLE
	if (ServerMainComponent::AX141150_DRIVER_INDEX == driverIndex)
	{
		return AX141150Driver::get_available_devices();
	}
#endif
	(void)driverIndex;
	return {};
}

StringArray ConfigureHardwareComponent::driver_names()
{
	StringArray names;
#ifdef JUCE_WINDOWS
	names.add("PEAK PCAN USB");
#ifdef ISOBUS_WINDOWSINNOMAKERUSB2CAN_AVAILABLE
	names.add("Innomaker2CAN");
#else
	names.add(TRANS("Innomaker2CAN (not supported with mingw)"));
#endif
	names.addArray({ "TouCAN", "SysTec", "candleLight / gs_usb (WinUSB)", "Kvaser", "CSS Electronics CANsub" });
#elif JUCE_MAC
	names.add("PEAK PCAN USB");
#elif JUCE_LINUX
	names.add("SocketCAN");
#endif
#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
	names.add("Proemion CANlink (WiFi)");
#endif
#ifdef ISOBUS_AX141150_AVAILABLE
	names.add("Axiomatic AX141150 (Bluetooth)");
#endif
#ifdef ISOBUS_ANDROIDCANDLELIGHT_AVAILABLE
	names.add("candleLight / gs_usb (USB)");
#endif
	return names;
}

void ConfigureHardwareComponent::on_driver_changed()
{
#ifdef JUCE_WINDOWS
	touCANSerialEditor.setVisible(3 == hardwareInterfaceSelector.getSelectedId());
#endif
#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
	canlinkAddressEditor.setVisible(ServerMainComponent::CANLINK_DRIVER_INDEX == selected_driver_index());
#endif
	update_adapter_list();
	repaint();
}

String ConfigureHardwareComponent::supported_drivers()
{
	StringArray drivers;
#ifdef JUCE_WINDOWS
	drivers.add("PEAK PCAN USB");
#ifdef ISOBUS_WINDOWSINNOMAKERUSB2CAN_AVAILABLE
	drivers.add("Innomaker2CAN");
#endif
	drivers.add("TouCAN");
	drivers.add("SysTec");
#ifdef ISOBUS_WINDOWSCANDLELIGHT_AVAILABLE
	drivers.add("candleLight / gs_usb");
#endif
#ifdef ISOBUS_WINDOWSKVASERCANLIB_AVAILABLE
	drivers.add("Kvaser");
#endif
#ifdef ISOBUS_CANSUB_AVAILABLE
	drivers.add("CSS Electronics CANsub");
#endif
#elif JUCE_MAC
	drivers.add("PEAK PCAN USB");
#elif JUCE_LINUX
	drivers.add("SocketCAN");
#endif
#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
	drivers.add("Proemion CANlink");
#endif
#ifdef ISOBUS_AX141150_AVAILABLE
	drivers.add("Axiomatic AX141150");
#endif
#ifdef ISOBUS_ANDROIDCANDLELIGHT_AVAILABLE
	drivers.add("candleLight / gs_usb");
#endif
	return drivers.joinIntoString(", ");
}

String ConfigureHardwareComponent::adapter_label(const isobus::CANDeviceInfo &device) const
{
#ifdef JUCE_LINUX
	const bool byInterface = true; // Interfaces of the same model would read the same
#else
	const bool byInterface = (ServerMainComponent::AX141150_DRIVER_INDEX == listedDriverIndex); // Shown by port, like COM5 (CAN2BT)
#endif
	const String text(byInterface ? can_interface_text(device.name, device.description) : can_adapter_text(device));

	if (can_adapter_needs_serial(listedAdapters, device))
	{
		return TRANS("{adapter} (S/N {serial})").replace("{adapter}", text).replace("{serial}", String(device.serial));
	}
	return text;
}

SavedCANAdapter ConfigureHardwareComponent::adapter_for_item(int itemID) const
{
	if (MISSING_ADAPTER_ITEM_ID == itemID)
	{
		return missingAdapter;
	}
	if ((itemID >= FIRST_LISTED_ITEM_ID) && (static_cast<std::size_t>(itemID - FIRST_LISTED_ITEM_ID) < listedAdapters.size()))
	{
		return make_saved_can_adapter(listedAdapters.at(static_cast<std::size_t>(itemID - FIRST_LISTED_ITEM_ID)), ServerMainComponent::can_adapter_match_by(listedDriverIndex));
	}
	return {};
}

std::uint32_t ConfigureHardwareComponent::selected_driver_index() const
{
	return static_cast<std::uint32_t>(hardwareInterfaceSelector.getSelectedId() - 1);
}

void ConfigureHardwareComponent::update_adapter_list()
{
	const auto driverIndex = selected_driver_index();
	const bool canList = can_list_adapters(driverIndex);

	// What the user picked is kept when the list is refreshed, and looked up again as Start does, because the
	// listed names of Kvaser and candleLight adapters change when devices are plugged in or removed
	const int previousItem = adapterSelector.getSelectedId();
	const bool keepPrevious = (driverIndex == listedDriverIndex) && (0 != previousItem);
	const SavedCANAdapter previousAdapter = keepPrevious ? adapter_for_item(previousItem) : SavedCANAdapter();

	adapterSelector.setVisible(canList);
	refreshButton.setVisible(canList);
	adapterNote.setVisible(false);
	adapterSelector.clear(dontSendNotification);
	listedAdapters.clear();
	listedDriverIndex = canList ? driverIndex : 0xFFFFFFFF;

	if (!canList)
	{
		repaint();
		return;
	}

	listedAdapters = list_adapters(driverIndex);

	if (ServerMainComponent::KVASER_DRIVER_INDEX == driverIndex)
	{
		adapterSelector.addItem(TRANS("First connected Kvaser device"), FIRST_DEVICE_ITEM_ID);
	}
	else if (ServerMainComponent::CANSUB_DRIVER_INDEX == driverIndex)
	{
		adapterSelector.addItem(TRANS("First CANsub found"), FIRST_DEVICE_ITEM_ID);
	}

	for (std::size_t i = 0; i < listedAdapters.size(); i++)
	{
		const isobus::CANDeviceInfo &device = listedAdapters.at(i);
		String text = adapter_label(device);

		if (device.isVirtual && !text.containsIgnoreCase("virtual"))
		{
			text = TRANS("{adapter} (virtual)").replace("{adapter}", text);
		}
		adapterSelector.addItem(text, FIRST_LISTED_ITEM_ID + static_cast<int>(i));
	}

	// The adapter to select: the user's pick when refreshing, otherwise the saved one
	const auto &server = parentWindow.parentServer;
	SavedCANAdapter wanted;
	int selectedItem = 0;

	if (keepPrevious)
	{
		wanted = previousAdapter;
		selectedItem = previousItem; // The driver's default, when no adapter was picked
	}
	else if (driverIndex == server.get_saved_can_adapter_driver())
	{
		wanted = server.get_saved_can_adapter();
	}
	else if ((ServerMainComponent::KVASER_DRIVER_INDEX == driverIndex) || (ServerMainComponent::CANSUB_DRIVER_INDEX == driverIndex))
	{
		selectedItem = FIRST_DEVICE_ITEM_ID;
	}
	else
	{
		// With nothing picked, PCAN opens PCAN_USBBUS1 and candleLight its first device, as before
		std::string defaultName = "0";
#ifdef JUCE_WINDOWS
		if (ServerMainComponent::PCAN_DRIVER_INDEX == driverIndex)
		{
			defaultName = std::to_string(PCAN_USBBUS1);
		}
#elif JUCE_LINUX
		if (ServerMainComponent::SOCKETCAN_DRIVER_INDEX == driverIndex)
		{
			// The interface typed in before interfaces were listed, or "can0"
			defaultName = std::static_pointer_cast<isobus::SocketCANInterface>(parentCANDrivers.at(driverIndex))->get_device_name();
		}
#endif
		for (std::size_t i = 0; i < listedAdapters.size(); i++)
		{
			if (listedAdapters.at(i).name == defaultName)
			{
				selectedItem = FIRST_LISTED_ITEM_ID + static_cast<int>(i);
			}
		}
	}

	if (wanted.is_set())
	{
		isobus::CANDeviceInfo match;
		const auto result = find_saved_can_adapter(listedAdapters, wanted, match);

		if (CANAdapterMatchResult::Found == result)
		{
			for (std::size_t i = 0; i < listedAdapters.size(); i++)
			{
				if (listedAdapters.at(i).name == match.name)
				{
					selectedItem = FIRST_LISTED_ITEM_ID + static_cast<int>(i);
				}
			}
		}
		else
		{
			// The pick stays selectable when it can't be confirmed, so the choice isn't lost and Start can say why it fails
			isobus::CANDeviceInfo wantedDevice;
			wantedDevice.name = wanted.name;
			wantedDevice.serial = wanted.serial;
			wantedDevice.description = wanted.description;
			const String wantedText = adapter_label(wantedDevice);
			const String label = (CANAdapterMatchResult::Ambiguous == result) ? TRANS("{adapter} (several adapters match)") : TRANS("{adapter} (not connected)");
			missingAdapter = wanted;
			adapterSelector.addItem(label.replace("{adapter}", wantedText), MISSING_ADAPTER_ITEM_ID);
			selectedItem = MISSING_ADAPTER_ITEM_ID;
		}
	}
	adapterSelector.setSelectedId(selectedItem, dontSendNotification);

	if (listedAdapters.empty())
	{
		if (ServerMainComponent::AX141150_DRIVER_INDEX == driverIndex)
		{
#if JUCE_ANDROID
			adapterNote.setText(TRANS("No paired Bluetooth devices found. Pair the AX141150 in the Android Bluetooth settings and allow this app to use nearby devices, then press Refresh."), dontSendNotification);
#else
			adapterNote.setText(TRANS("No Bluetooth serial port found. Pair the AX141150 with this computer, then press Refresh."), dontSendNotification);
#endif
		}
		else
		{
			adapterNote.setText(TRANS("No adapters listed for this driver. Check the cable and that the vendor's driver is installed, then press Refresh. This build supports: {drivers}.")
			                      .replace("{drivers}", supported_drivers()),
			                    dontSendNotification);
		}
		adapterNote.setVisible(true);
	}
	repaint();
}

void ConfigureHardwareComponent::apply_selection()
{
	const auto driverIndex = selected_driver_index();

#ifdef JUCE_WINDOWS
	if (3 == hardwareInterfaceSelector.getSelectedId()) // TouCAN
	{
		int serial = touCANSerialEditor.getText().trim().getIntValue();
		std::static_pointer_cast<isobus::TouCANPlugin>(parentCANDrivers.at(driverIndex))->reconfigure(0, static_cast<std::uint32_t>(serial));
	}
#endif
#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
	if (ServerMainComponent::CANLINK_DRIVER_INDEX == driverIndex)
	{
		std::static_pointer_cast<isobus::ProemionCANLinkInterface>(parentCANDrivers.at(driverIndex))->set_interface(canlinkAddressEditor.getText().trim().toStdString());
	}
#endif

	// The driver and its adapter are applied together, only here, so closing the dialog keeps the previous choice.
	// A driver that can't list its adapters uses its default.
	const SavedCANAdapter adapter = (driverIndex == listedDriverIndex) ? adapter_for_item(adapterSelector.getSelectedId()) : SavedCANAdapter();

	if (nullptr != isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0))
	{
		isobus::CANHardwareInterface::unassign_can_channel_frame_handler(0);
	}
	// May replace the driver in the list, so it is assigned afterwards
	parentWindow.parentServer.set_saved_can_adapter(driverIndex, adapter);
	isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, parentCANDrivers.at(driverIndex));
	isobus::CANStackLogger::info("Updated assigned CAN driver.");

	if (adapter.is_set())
	{
		isobus::CANStackLogger::info("Selected the CAN adapter " + can_interface_text(adapter.name, adapter.description));
	}
	parentWindow.parentServer.save_settings();
	parentWindow.exitModalState(1);
	parentWindow.setVisible(false);
	// The dialog is hidden rather than destroyed, so its text caret would otherwise outlive it
	DataMaskRenderAreaComponent::release_text_input_focus();
}

void ConfigureHardwareComponent::paint(Graphics &graphics)
{
	auto bounds = getLocalBounds();
	graphics.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
	graphics.setColour(getLookAndFeel().findColour(Label::textColourId));
	graphics.setFont(16.0f);
	graphics.drawFittedText(TRANS("Select the CAN driver to use"), 10, 10, bounds.getWidth() - 20, 36, Justification::centredTop, 2);

	graphics.setFont(12.0f);
	graphics.drawFittedText(TRANS("Hardware Driver"), hardwareInterfaceSelector.getBounds().getX(), hardwareInterfaceSelector.getBounds().getY() - 14, hardwareInterfaceSelector.getBounds().getWidth(), 12, Justification::centredLeft, 1);

	if (touCANSerialEditor.isVisible())
	{
		graphics.drawFittedText(TRANS("TouCAN Serial Number"), touCANSerialEditor.getBounds().getX(), touCANSerialEditor.getBounds().getY() - 14, touCANSerialEditor.getBounds().getWidth(), 12, Justification::centredLeft, 1);
	}
	else if (canlinkAddressEditor.isVisible())
	{
		graphics.drawFittedText(TRANS("CANlink IP Address"), canlinkAddressEditor.getBounds().getX(), canlinkAddressEditor.getBounds().getY() - 14, canlinkAddressEditor.getBounds().getWidth(), 12, Justification::centredLeft, 1);
	}
	else if (adapterSelector.isVisible())
	{
		graphics.drawFittedText(TRANS("Adapter"), adapterSelector.getBounds().getX(), adapterSelector.getBounds().getY() - 14, adapterSelector.getBounds().getWidth(), 12, Justification::centredLeft, 1);
	}
}

void ConfigureHardwareComponent::resized()
{
}

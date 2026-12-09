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
#elif JUCE_LINUX
#include "isobus/hardware_integration/socket_can_interface.hpp"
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

#ifdef JUCE_WINDOWS
	hardwareInterfaceSelector.setName("Hardware Interface");
	hardwareInterfaceSelector.setTextWhenNothingSelected(TRANS("Select Hardware Interface"));

#ifdef ISOBUS_WINDOWSINNOMAKERUSB2CAN_AVAILABLE
	hardwareInterfaceSelector.addItemList({ "PEAK PCAN USB", "Innomaker2CAN", "TouCAN", "SysTec", "candleLight / gs_usb (WinUSB)", "Kvaser" }, 1);
#else
	hardwareInterfaceSelector.addItemList({ "PEAK PCAN USB", TRANS("Innomaker2CAN (not supported with mingw)"), "TouCAN", "SysTec", "candleLight / gs_usb (WinUSB)", "Kvaser" }, 1);
#endif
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
		touCANSerialEditor.setVisible(3 == hardwareInterfaceSelector.getSelectedId());
		update_adapter_list();
		repaint();
	};
	addAndMakeVisible(hardwareInterfaceSelector);

	auto inputFilter = new TextEditor::LengthAndCharacterRestriction(10, "1234567890");
	touCANSerialEditor.setName("TouCAN Serial Number");
	touCANSerialEditor.setText(isobus::to_string(std::static_pointer_cast<isobus::TouCANPlugin>(parentCANDrivers.at(2))->get_serial_number()));
	touCANSerialEditor.setSize(getWidth() - 20, 30);
	touCANSerialEditor.setTopLeftPosition(10, 124);
	touCANSerialEditor.setInputFilter(inputFilter, true);
	addChildComponent(touCANSerialEditor);
	touCANSerialEditor.setVisible(3 == selectedID);

	adapterSelector.setName("CAN Adapter");
	adapterSelector.setTextWhenNothingSelected(TRANS("Select an adapter"));
	adapterSelector.setSize(getWidth() - 110, 30);
	adapterSelector.setTopLeftPosition(10, 124);
	addChildComponent(adapterSelector);

	refreshButton.setSize(80, 30);
	refreshButton.setTopLeftPosition(getWidth() - 90, 124);
	refreshButton.onClick = [this]() {
		update_adapter_list();
	};
	addChildComponent(refreshButton);

	adapterNote.setJustificationType(Justification::topLeft);
	adapterNote.setFont(FontOptions(13.0f));
	adapterNote.setSize(getWidth() - 20, 66);
	adapterNote.setTopLeftPosition(10, 160);
	addChildComponent(adapterNote);

	update_adapter_list();
#elif JUCE_LINUX
	socketCANNameEditor.setName("SocketCAN Interface Name");
	socketCANNameEditor.setText(std::static_pointer_cast<isobus::SocketCANInterface>(parentCANDrivers.at(0))->get_device_name());
	socketCANNameEditor.setSize(getWidth() - 20, 30);
	socketCANNameEditor.setTopLeftPosition(10, 80);
	addAndMakeVisible(socketCANNameEditor);
#endif
	okButton.onClick = [this, &parent]() {
#ifdef JUCE_WINDOWS
		const auto driverIndex = static_cast<std::uint32_t>(hardwareInterfaceSelector.getSelectedId() - 1);

		if (3 == hardwareInterfaceSelector.getSelectedId()) // TouCAN
		{
			int serial = touCANSerialEditor.getText().trim().getIntValue();
			std::static_pointer_cast<isobus::TouCANPlugin>(parentCANDrivers.at(driverIndex))->reconfigure(0, static_cast<std::uint32_t>(serial));
		}

		// The driver and its adapter are applied together, only here, so closing the dialog keeps the previous choice
		const int adapterItem = adapterSelector.getSelectedId();
		SavedCANAdapter adapter;

		if (driverIndex != listedDriverIndex)
		{
			// A driver that can't list its adapters uses its default
		}
		else if (MISSING_ADAPTER_ITEM_ID == adapterItem)
		{
			adapter = parent.parentServer.get_saved_can_adapter();
		}
		else if ((adapterItem >= FIRST_LISTED_ITEM_ID) && (static_cast<std::size_t>(adapterItem - FIRST_LISTED_ITEM_ID) < listedAdapters.size()))
		{
			const isobus::CANDeviceInfo &device = listedAdapters.at(static_cast<std::size_t>(adapterItem - FIRST_LISTED_ITEM_ID));
			adapter.name = device.name;
			adapter.serial = device.serial;
			adapter.description = device.description;
			adapter.isVirtual = device.isVirtual;
			// PCAN adapters are chosen by channel, others by serial because their numbers change
			adapter.matchBy = (ServerMainComponent::PCAN_DRIVER_INDEX == driverIndex) ? SavedCANAdapter::MatchBy::Name : SavedCANAdapter::MatchBy::Serial;
		}

		if (nullptr != isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0))
		{
			isobus::CANHardwareInterface::unassign_can_channel_frame_handler(0);
		}
		// May replace the driver in the list, so it is assigned afterwards
		parent.parentServer.set_saved_can_adapter(driverIndex, adapter);
		isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, parentCANDrivers.at(driverIndex));
		isobus::CANStackLogger::info("Updated assigned CAN driver.");

		if (adapter.is_set())
		{
			isobus::CANStackLogger::info("Selected the CAN adapter " + adapter.description + " (" + adapter.name + ")");
		}
#elif JUCE_LINUX
		std::static_pointer_cast<isobus::SocketCANInterface>(parentCANDrivers.at(0))->set_name(socketCANNameEditor.getText().toStdString());
		isobus::CANStackLogger::info("Updated socket CAN interface name to: " + socketCANNameEditor.getText().toStdString());
#endif
		parent.parentServer.save_settings();
		parent.exitModalState(1);
		parent.setVisible(false);
		// The dialog is hidden rather than destroyed, so its text caret would otherwise outlive it
		DataMaskRenderAreaComponent::release_text_input_focus();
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
#endif
	(void)driverIndex;
	return {};
}

void ConfigureHardwareComponent::update_adapter_list()
{
	const auto driverIndex = static_cast<std::uint32_t>(hardwareInterfaceSelector.getSelectedId() - 1);
	const bool canList = can_list_adapters(driverIndex);

	// Keeps what the user picked when the list is refreshed
	const int previousItem = adapterSelector.getSelectedId();
	std::string previousName;
	if ((driverIndex == listedDriverIndex) && (previousItem >= FIRST_LISTED_ITEM_ID) && (static_cast<std::size_t>(previousItem - FIRST_LISTED_ITEM_ID) < listedAdapters.size()))
	{
		previousName = listedAdapters.at(static_cast<std::size_t>(previousItem - FIRST_LISTED_ITEM_ID)).name;
	}
	const bool keepPrevious = (driverIndex == listedDriverIndex) && (0 != previousItem);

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

	for (std::size_t i = 0; i < listedAdapters.size(); i++)
	{
		const isobus::CANDeviceInfo &device = listedAdapters.at(i);
		String text = device.description.empty() ? String(device.name) : String(device.description);

		if (device.isVirtual && !text.containsIgnoreCase("virtual"))
		{
			text = TRANS("{adapter} (virtual)").replace("{adapter}", text);
		}
		adapterSelector.addItem(text, FIRST_LISTED_ITEM_ID + static_cast<int>(i));
	}

	// The picked adapter stays selectable when it's missing, so the choice isn't lost and Start can say why it fails
	auto &server = parentWindow.parentServer;
	const SavedCANAdapter &saved = server.get_saved_can_adapter();
	int savedItem = 0;

	if (driverIndex == server.get_saved_can_adapter_driver())
	{
		isobus::CANDeviceInfo match;

		if (CANAdapterMatchResult::Found == find_saved_can_adapter(listedAdapters, saved, match))
		{
			for (std::size_t i = 0; i < listedAdapters.size(); i++)
			{
				if (listedAdapters.at(i).name == match.name)
				{
					savedItem = FIRST_LISTED_ITEM_ID + static_cast<int>(i);
				}
			}
		}
		else
		{
			const String savedText = saved.description.empty() ? String(saved.name) : String(saved.description);
			adapterSelector.addItem(TRANS("{adapter} (not connected)").replace("{adapter}", savedText), MISSING_ADAPTER_ITEM_ID);
			savedItem = MISSING_ADAPTER_ITEM_ID;
		}
	}
	else if (ServerMainComponent::KVASER_DRIVER_INDEX == driverIndex)
	{
		savedItem = FIRST_DEVICE_ITEM_ID;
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
#endif
		for (std::size_t i = 0; i < listedAdapters.size(); i++)
		{
			if (listedAdapters.at(i).name == defaultName)
			{
				savedItem = FIRST_LISTED_ITEM_ID + static_cast<int>(i);
			}
		}
	}

	if (keepPrevious)
	{
		savedItem = previousItem;

		if (!previousName.empty())
		{
			savedItem = 0;
			for (std::size_t i = 0; i < listedAdapters.size(); i++)
			{
				if (listedAdapters.at(i).name == previousName)
				{
					savedItem = FIRST_LISTED_ITEM_ID + static_cast<int>(i);
				}
			}
		}
	}
	adapterSelector.setSelectedId(savedItem, dontSendNotification);

	if (listedAdapters.empty())
	{
		adapterNote.setText(TRANS("No adapters listed for this driver. Check the cable and that the vendor's driver is installed, then press Refresh. This build supports: {drivers}.")
		                      .replace("{drivers}", "PEAK PCAN USB, Innomaker2CAN, TouCAN, SysTec, candleLight / gs_usb, Kvaser"),
		                    dontSendNotification);
		adapterNote.setVisible(true);
	}
	repaint();
}

void ConfigureHardwareComponent::paint(Graphics &graphics)
{
	auto bounds = getLocalBounds();
	graphics.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
	graphics.setColour(getLookAndFeel().findColour(Label::textColourId));
	graphics.setFont(16.0f);
#ifdef JUCE_WINDOWS
	graphics.drawFittedText(TRANS("Select the CAN driver to use"), 10, 10, bounds.getWidth() - 20, 36, Justification::centredTop, 2);
#elif JUCE_LINUX
	graphics.drawFittedText(TRANS("Enter the name of the CAN interface to use (like \"can0\")"), 10, 10, bounds.getWidth() - 20, 54, Justification::centredTop, 3);
#endif

	graphics.setFont(12.0f);

#ifdef JUCE_WINDOWS
	graphics.drawFittedText(TRANS("Hardware Driver"), hardwareInterfaceSelector.getBounds().getX(), hardwareInterfaceSelector.getBounds().getY() - 14, hardwareInterfaceSelector.getBounds().getWidth(), 12, Justification::centredLeft, 1);

	if (3 == hardwareInterfaceSelector.getSelectedId())
	{
		graphics.drawFittedText(TRANS("TouCAN Serial Number"), touCANSerialEditor.getBounds().getX(), touCANSerialEditor.getBounds().getY() - 14, touCANSerialEditor.getBounds().getWidth(), 12, Justification::centredLeft, 1);
	}
	else if (adapterSelector.isVisible())
	{
		graphics.drawFittedText(TRANS("Adapter"), adapterSelector.getBounds().getX(), adapterSelector.getBounds().getY() - 14, adapterSelector.getBounds().getWidth(), 12, Justification::centredLeft, 1);
	}
#elif JUCE_LINUX
	graphics.drawFittedText(TRANS("Socket CAN Interface Name"), socketCANNameEditor.getBounds().getX(), socketCANNameEditor.getBounds().getY() - 14, socketCANNameEditor.getBounds().getWidth(), 12, Justification::centredLeft, 1);
#endif
}

void ConfigureHardwareComponent::resized()
{
}

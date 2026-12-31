/*******************************************************************************
** @file       Main.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "isobus/hardware_integration/available_can_drivers.hpp"

#include "Main.hpp"
#include "Settings.hpp"
#ifdef ISOBUS_AX141150_AVAILABLE
#include "AX141150Driver.hpp"
#endif

#if JUCE_ANDROID
#include "PhoneLayoutComponent.hpp"
#endif
#ifdef ISOBUS_ANDROIDCANDLELIGHT_AVAILABLE
#include "AndroidCandleLightDriver.hpp"
#endif

AgISOVirtualTerminalApplication::MainWindow::MainWindow(juce::String name,
                                                        ASCIILogFile &canLog,
                                                        int vtNumberCmdLineArg,
                                                        std::string screenCaptureDir) :
  DocumentWindow(name,
                 juce::Desktop::getInstance().getDefaultLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId),
                 DocumentWindow::allButtons)
{
	int vtNumber = vtNumberCmdLineArg;
#ifdef JUCE_WINDOWS
	canDrivers.push_back(std::make_shared<isobus::PCANBasicWindowsPlugin>(static_cast<WORD>(PCAN_USBBUS1)));
#ifdef ISOBUS_WINDOWSINNOMAKERUSB2CAN_AVAILABLE
	canDrivers.push_back(std::make_shared<isobus::InnoMakerUSB2CANWindowsPlugin>(0));
#else
	canDrivers.push_back(nullptr);
#endif
	canDrivers.push_back(std::make_shared<isobus::TouCANPlugin>(static_cast<std::int16_t>(0), 0));
	canDrivers.push_back(std::make_shared<isobus::SysTecWindowsPlugin>());
#ifdef ISOBUS_WINDOWSCANDLELIGHT_AVAILABLE
	canDrivers.push_back(std::make_shared<isobus::CandleLightWindowsPlugin>(0, 250000, 0));
#else
	canDrivers.push_back(nullptr);
#endif
#ifdef ISOBUS_WINDOWSKVASERCANLIB_AVAILABLE
	canDrivers.push_back(std::make_shared<isobus::KvaserCANlibWindowsPlugin>());
#else
	canDrivers.push_back(nullptr);
#endif
#ifdef ISOBUS_CANSUB_AVAILABLE
	canDrivers.push_back(std::make_shared<isobus::CANsubPlugin>("")); // Pointed at a device when the VT starts
#else
	canDrivers.push_back(nullptr);
#endif
#elif defined(JUCE_MAC)
	canDrivers.push_back(std::make_shared<isobus::MacCANPCANPlugin>(PCAN_USBBUS1));
#elif JUCE_LINUX
	canDrivers.push_back(std::make_shared<isobus::SocketCANInterface>("can0"));
#endif
#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
	canDrivers.push_back(std::make_shared<isobus::ProemionCANLinkInterface>("")); // Its address is set in Configure CAN Hardware
#endif
#ifdef ISOBUS_AX141150_AVAILABLE
	canDrivers.push_back(std::make_shared<AX141150Driver>("")); // Given its port when an adapter is picked
#endif
#ifdef ISOBUS_ANDROIDCANDLELIGHT_AVAILABLE
	canDrivers.push_back(std::make_shared<AndroidCandleLightDriver>());
#endif

	jassert(!canDrivers.empty()); // You need some kind of CAN interface to run this program!
	isobus::CANHardwareInterface::set_number_of_can_channels(2); // The second one is for the AUX-O converter

	auto &config = isobus::CANNetworkManager::CANNetwork.get_configuration();
	config.set_max_number_transport_protocol_sessions(256);
	config.set_number_of_packets_per_etp_cts_message(255);
	config.set_number_of_packets_per_cts_message(255);

#ifndef JUCE_WINDOWS
	isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, canDrivers.at(0));
#endif
	isobus::NAME serverNAME(0);

	Settings settings;
	if (!settings.load_settings())
	{
		{
			isobus::CANStackLogger::info("Config file not found, using defaults.");
#ifdef JUCE_LINUX
			std::static_pointer_cast<isobus::SocketCANInterface>(canDrivers.at(0))->set_name("can0");
			isobus::CANStackLogger::warn("Socket CAN interface name not yet configured. Using default of \"can0\"");
#endif
		}
	}

	// Without --vt-number, the saved number, which is 1 on the first launch
	if (0 == vtNumberCmdLineArg)
	{
		vtNumber = settings.vt_number();
	}
	serverNAME.set_function_instance(vtNumber - 1);

	serverNAME.set_arbitrary_address_capable(true);
	serverNAME.set_function_code(static_cast<std::uint8_t>(isobus::NAME::Function::VirtualTerminal));
	serverNAME.set_industry_group(2);
	if (settings.ensure_serial_number())
	{
		// Left at 0 otherwise, because the NAME has to stay the same after a restart
		serverNAME.set_identity_number(settings.identity_number());
	}
	serverNAME.set_manufacturer_code(1407);
	serverInternalControlFunction = isobus::CANNetworkManager::CANNetwork.create_internal_control_function(serverNAME, 0, settings.preferred_address(serverNAME.get_full_name()));
	// JUCE 9 turned this off by default, which makes Windows treat a held touch as a right click
	setUsingWindowsMultiTouch(true);
	setUsingNativeTitleBar(true);
	server = new ServerMainComponent(serverInternalControlFunction, canDrivers, settings.settingsValueTree(), canLog, vtNumber, screenCaptureDir);
#if JUCE_ANDROID
	setContentOwned(new PhoneLayoutComponent(server), false);
#else
	setContentOwned(server, true);
#endif

#if JUCE_IOS || JUCE_ANDROID
	// setFullScreen alone leaves the Android status bar on top of the menu bar, taking its touches
	Desktop::getInstance().setKioskModeComponent(this, false);
	Desktop::setScreenSaverEnabled(false);
#else
	// ServerMainComponent adds a larger corner grip for touch screens
	setResizable(true, false);
	centreWithSize(getWidth(), getHeight());
#endif

	setIcon(ImageCache::getFromMemory(AppImages::logosmall_png, AppImages::logosmall_pngSize));
#if JUCE_LINUX
	// this hack is needed on Linux
	ComponentPeer *peer = getPeer();
	if (peer)
	{
		peer->setIcon(ImageCache::getFromMemory(AppImages::logosmall_png, AppImages::logosmall_pngSize));
	}
#endif
	setVisible(true);
}

void AgISOVirtualTerminalApplication::MainWindow::closeButtonPressed()
{
	JUCEApplication::getInstance()->systemRequestedQuit();
}

ServerMainComponent &AgISOVirtualTerminalApplication::MainWindow::get_server() const
{
	return *server;
}

START_JUCE_APPLICATION(AgISOVirtualTerminalApplication)

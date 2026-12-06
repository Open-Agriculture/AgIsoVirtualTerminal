/*******************************************************************************
** @file       ServerMainComponent.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "ServerMainComponent.hpp"

#include "ASCIILogFile.hpp"

#if JUCE_WINDOWS
extern "C" __declspec(dllimport) int __stdcall DestroyCaret(void);
#endif

#include "AckSettingsWindow.hpp"
#include "AlarmMaskAudio.h"
#include "IndentedToggleButton.hpp"
#include "JuceManagedWorkingSetCache.hpp"
#include "Main.hpp"
#include "isobus/utility/system_timing.hpp"

#include "SoftKeyMaskRenderAreaComponent.hpp"
#include "UILanguage.hpp"

#ifdef JUCE_WINDOWS
#include "isobus/hardware_integration/toucan_vscp_canal.hpp"
#elif JUCE_LINUX
#include "isobus/hardware_integration/socket_can_interface.hpp"
#endif
#include "isobus/isobus/can_stack_logger.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>

ServerMainComponent::ServerMainComponent(
  std::shared_ptr<isobus::InternalControlFunction> serverControlFunction,
  std::vector<std::shared_ptr<isobus::CANHardwarePlugin>> &canDrivers,
  std::shared_ptr<ValueTree> settings,
  ASCIILogFile &canLog_,
  std::uint8_t vtNumberArg,
  std::string screenCaptureDir) :
  VirtualTerminalServer(serverControlFunction), screenCaptureDirArgument(screenCaptureDir), workingSetSelector(*this), dataMaskRenderer(*this), softKeyMaskRenderer(*this), parentCANDrivers(canDrivers), canLog(canLog_)
{
	isobus::CANStackLogger::set_can_stack_logger_sink(&logger);
	isobus::CANStackLogger::set_log_level(isobus::CANStackLogger::LoggingLevel::Info);

	VirtualTerminalServer::initialize();

	logger.setVisible(true);
	loggerViewport.setVisible(true);

	check_load_settings(settings);

	if (languageCommandInterface.get_country_code().empty())
	{
		languageCommandInterface.set_country_code("US");
	}

	if (languageCommandInterface.get_language_code().empty())
	{
		languageCommandInterface.set_language_code("en");
	}
	UILanguage::apply(languageCommandInterface.get_language_code());

	languageCommandInterface.initialize();

	auto timerCallback = std::bind(&ServerMainComponent::timeAndDateCallback, this, std::placeholders::_1);
	timeServingInterface = std::make_unique<isobus::TimeDateInterface>(serverControlFunction, timerCallback);
	timeServingInterface->initialize();

	const bool isNewSerialNumber = ecuSerialNumber.isEmpty();
	if (isNewSerialNumber)
	{
		ecuSerialNumber = Uuid().toString().toUpperCase();
	}

	diagnosticProtocol = std::make_unique<isobus::DiagnosticProtocol>(serverControlFunction);
	configure_diagnostic_protocol();
	diagnosticProtocol->initialize();

	get_on_repaint_event_dispatcher().add_listener([this](std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>) { this->repaint_on_next_update(); });
	get_on_change_active_mask_event_dispatcher().add_listener([this](std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t workingSet, std::uint16_t newMask) { this->on_change_active_mask_callback(affectedWorkingSet, workingSet, newMask); });
	get_on_change_active_softkey_mask_event_dispatcher().add_listener([this](std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t mask, std::uint16_t newSoftKeyMask) { this->on_change_active_softkey_mask_callback(affectedWorkingSet, mask, newSoftKeyMask); });

	alarmFormatManager.registerBasicFormats();
	mAudioDeviceManager.initialise(0, 1, nullptr, true);
	alarmPlayer.setSource(&alarmTransport);
	mAudioDeviceManager.addAudioCallback(&alarmPlayer);
	addAndMakeVisible(workingSetSelector);
	addAndMakeVisible(dataMaskRenderer);
	addAndMakeVisible(softKeyMaskRenderer);
	addChildComponent(loggerViewport);
	addChildComponent(vtNumberComponent);
	vtNumber = vtNumberArg;
	menuBar.setModel(this);
	addAndMakeVisible(menuBar);
	collapseButton.setButtonText(TRANS("Collapse"));
	collapseButton.onClick = [this]() { collapse_window(); };
	addAndMakeVisible(collapseButton);

	// Make sure you set the size of the component after
	// you add any child components.
	// Includes the menu bar, so a new window opens at exactly 100 %
	setSize(WorkingSetSelectorComponent::WIDTH + get_data_mask_area_size_x_pixels() + softKeyMaskDimensions.total_width(),
	        juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight() + minimum_height() + LoggerComponent::HEIGHT);

	logger.setSize(getWidth(), LoggerComponent::HEIGHT);
	loggerViewport.setViewedComponent(&logger, false);

	setApplicationCommandManagerToWatch(&mCommandManager);
	mCommandManager.registerAllCommandsForTarget(this);
	startTimer(50);

	setWantsKeyboardFocus(true);
	addKeyListener(this);

	const auto millisecondsSinceLastUpdateCheck = Time::getCurrentTime().toMilliseconds() - lastUpdateCheck;
	const bool hasRecentUpdateCheck = (lastUpdateCheck > 0) &&
	  (millisecondsSinceLastUpdateCheck >= 0) &&
	  (millisecondsSinceLastUpdateCheck < UPDATE_CHECK_INTERVAL_MS);

	if (checkForUpdatesOnStartup && !hasRecentUpdateCheck)
	{
		check_for_update(false);
	}

	if (isNewSerialNumber)
	{
		save_settings();
	}

	// Last, because the CAN threads call into this object as soon as they run
	if (autostart)
	{
		start_can_interface();
		isobus::CANStackLogger::info("AutoStart enabled. Starting CAN hardware interface.");
	}
}

ServerMainComponent::~ServerMainComponent()
{
	setApplicationCommandManagerToWatch(nullptr);
}

bool ServerMainComponent::get_is_enough_memory(std::uint32_t) const
{
	return true;
}

isobus::VirtualTerminalBase::VTVersion ServerMainComponent::get_version() const
{
	return versionToReport;
}

std::uint8_t ServerMainComponent::get_number_of_navigation_soft_keys() const
{
	return 0;
}

std::uint8_t ServerMainComponent::get_soft_key_descriptor_x_pixel_width() const
{
	std::uint8_t retVal = 32;

	if (versionToReport == VTVersion::Version6)
	{
		retVal = 60; // 60x60 is the minimum size for VT Version 6+
	}
	if (softKeyMaskDimensions.keyWidth > retVal)
	{
		retVal = softKeyMaskDimensions.keyWidth;
	}
	return retVal;
}

std::uint8_t ServerMainComponent::get_soft_key_descriptor_y_pixel_height() const
{
	// Min: 60 pixels wide
	std::uint8_t retVal = 60;

	if (softKeyMaskDimensions.keyHeight > retVal)
	{
		retVal = softKeyMaskDimensions.keyHeight;
	}
	return retVal;
}

std::uint8_t ServerMainComponent::get_number_of_possible_virtual_soft_keys_in_soft_key_mask() const
{
	constexpr std::uint8_t MAX_VIRTUAL_SOFT_KEYS = 64;
	std::uint8_t retVal = softKeyMaskDimensions.key_count();

	// VT Version 3 and prior shall support a maximum of 64 virtual Soft Keys per Soft Key Mask and shall
	// support as a minimum the number of reported physical Soft Keys
	if (versionToReport < VTVersion::Version3)
	{
		if (retVal > MAX_VIRTUAL_SOFT_KEYS)
		{
			retVal = MAX_VIRTUAL_SOFT_KEYS;
		}
		else if (retVal < get_number_of_physical_soft_keys())
		{
			retVal = get_number_of_physical_soft_keys();
		}
	}
	else
	{
		retVal = MAX_VIRTUAL_SOFT_KEYS; // VT Version 4 and later shall support exactly 64 virtual Soft Keys per Soft Key Mask
	}
	return retVal;
}
std::uint8_t ServerMainComponent::get_number_of_physical_soft_keys() const
{
	constexpr std::uint8_t MIN_PHYSICAL_SOFT_KEYS = 6;

	if (versionToReport >= isobus::VirtualTerminalBase::VTVersion::Version4)
	{
		// VT Version 4 and later VTs shall provide at least 6 physical Soft Keys.
		return softKeyMaskDimensions.key_count() < MIN_PHYSICAL_SOFT_KEYS ? MIN_PHYSICAL_SOFT_KEYS : softKeyMaskDimensions.key_count();
	}
	else
	{
		return softKeyMaskDimensions.key_count();
	}
}

std::uint8_t ServerMainComponent::get_physical_soft_key_columns() const
{
	return softKeyMaskDimensions.columnCount < 1 ? 1 : softKeyMaskDimensions.columnCount;
}

std::uint8_t ServerMainComponent::get_physical_soft_key_rows() const
{
	return softKeyMaskDimensions.rowCount < 1 ? 1 : softKeyMaskDimensions.rowCount;
}

std::uint16_t ServerMainComponent::get_data_mask_area_size_x_pixels() const
{
	return dataMaskRenderer.getWidth() != 0 ? dataMaskRenderer.getWidth() : 480;
}

std::uint16_t ServerMainComponent::get_data_mask_area_size_y_pixels() const
{
	return dataMaskRenderer.getHeight() != 0 ? dataMaskRenderer.getHeight() : 480;
}

std::uint8_t ServerMainComponent::get_supported_font_styles_bitfield() const
{
	return 0xFF;
}

void ServerMainComponent::suspend_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> /*workingSet*/,
                                              std::uint8_t /*errorCodes*/,
                                              std::uint16_t /*parentIDOfFaultingObject*/,
                                              std::uint16_t /*faultingObjectID*/,
                                              std::uint8_t /*objectPoolErrorCodes*/)
{
}

isobus::VirtualTerminalBase::SupportedWideCharsErrorCode ServerMainComponent::get_supported_wide_chars(std::uint8_t,
                                                                                                       std::uint16_t,
                                                                                                       std::uint16_t,
                                                                                                       std::uint8_t &,
                                                                                                       std::vector<std::uint8_t> &)
{
	return isobus::VirtualTerminalBase::SupportedWideCharsErrorCode::AnyOtherError;
}

bool ServerMainComponent::keyPressed(const KeyPress &key, Component *originatingComponent)
{
	if (key == alarmAckKeyCode && !alarmAckKeyPressed)
	{
		alarmAckKeyPressed = true;
		send_alarm_ack_command(KeyActivationCode::ButtonPressedOrLatched);
		return true;
	}
	return false;
}

bool ServerMainComponent::keyStateChanged(bool isKeyDown, Component *originatingComponent)
{
	if (!isKeyDown && alarmAckKeyPressed && !juce::KeyPress::isKeyCurrentlyDown(alarmAckKeyCode))
	{
		alarmAckKeyPressed = false;
		send_alarm_ack_command(KeyActivationCode::ButtonUnlatchedOrReleased);
	}
	return false;
}

void ServerMainComponent::send_alarm_ack_command(KeyActivationCode activationCode)
{
	if (KeyActivationCode::ButtonUnlatchedOrReleased == activationCode)
	{
		if (nullptr != alarmAckKeyWs)
		{
			send_soft_key_activation_message(activationCode, isobus::NULL_OBJECT_ID, alarmAckKeyMaskId, 0, alarmAckKeyWs);
			alarmAckKeyMaskId = isobus::NULL_OBJECT_ID;
			alarmAckKeyWs.reset();
		}
		return;
	}

	for (auto &ws : managedWorkingSetList)
	{
		if (activeWorkingSetMasterAddress == ws->get_control_function()->get_address())
		{
			alarmAckKeyMaskId = std::static_pointer_cast<isobus::WorkingSet>(ws->get_working_set_object())->get_active_mask();
			alarmAckKeyWs = ws->get_control_function();
			send_soft_key_activation_message(activationCode, isobus::NULL_OBJECT_ID, alarmAckKeyMaskId, 0, alarmAckKeyWs);
			return;
		}
	}
}

// A version saved in several files by an older version may have grown on every Store after a Load (#271)
static void log_retired_versions(const VersionStorage &storage, std::size_t labelLength, isobus::NAME clientNAME)
{
	for (const auto &label : storage.get_retired_labels(labelLength))
	{
		std::ostringstream nameString;
		nameString << std::hex << std::setfill('0') << std::setw(16) << clientNAME.get_full_name();
		isobus::CANStackLogger::info("[VT Server]: Not offering version \"" + std::string(label.begin(), label.end()) + "\" of client " + nameString.str() +
		                             ", an older version stored it in several files. The client has to upload its object pool again.");
	}
}

std::vector<std::array<std::uint8_t, 7>> ServerMainComponent::get_versions(isobus::NAME clientNAME)
{
	std::vector<std::array<std::uint8_t, 7>> retVal;
	const auto storage = get_version_storage(clientNAME);
	log_retired_versions(storage, 7, clientNAME);

	for (const auto &label : storage.get_labels(7))
	{
		std::array<std::uint8_t, 7> versionLabel;
		std::copy(label.begin(), label.end(), versionLabel.begin());
		retVal.push_back(versionLabel);
	}

	if (retVal.empty())
	{
		std::ostringstream nameString;
		nameString << std::hex << std::setfill('0') << std::setw(16) << clientNAME.get_full_name();
		isobus::CANStackLogger::info("[VT Server]: No saved object pool data for client: " + nameString.str());
	}
	return retVal;
}

std::vector<std::array<std::uint8_t, 32>> ServerMainComponent::get_extended_versions(isobus::NAME clientNAME)
{
	std::vector<std::array<std::uint8_t, 32>> retVal;
	const auto storage = get_version_storage(clientNAME);
	log_retired_versions(storage, 32, clientNAME);

	for (const auto &label : storage.get_labels(32))
	{
		std::array<std::uint8_t, 32> versionLabel;
		std::copy(label.begin(), label.end(), versionLabel.begin());
		retVal.push_back(versionLabel);
	}
	return retVal;
}

std::vector<std::uint8_t> ServerMainComponent::get_supported_objects() const
{
	// These are defined by ISO 11783-6 Table A.1 "Virtual terminal objects"
	return { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 37, 39 };
}

std::vector<std::uint8_t> ServerMainComponent::load_version(const std::vector<std::uint8_t> &versionLabel, isobus::NAME clientNAME)
{
	return get_version_storage(clientNAME).load(versionLabel);
}

bool ServerMainComponent::save_version(const std::vector<std::uint8_t> &objectPool, const std::vector<std::uint8_t> &versionLabel, isobus::NAME clientNAME)
{
	return get_version_storage(clientNAME).save(objectPool, versionLabel);
}

bool ServerMainComponent::delete_version(const std::vector<std::uint8_t> &versionLabel, isobus::NAME clientNAME)
{
	return get_version_storage(clientNAME).remove(versionLabel);
}

bool ServerMainComponent::delete_all_versions(std::uint8_t versionLabelLength, isobus::NAME clientNAME)
{
	return get_version_storage(clientNAME).remove_all(versionLabelLength);
}

bool ServerMainComponent::delete_object_pool(isobus::NAME)
{
	return true;
}

std::uint8_t ServerMainComponent::get_user_layout_datamask_bg_color() const
{
	// return with black for now
	return 0;
}

std::uint8_t ServerMainComponent::get_user_layout_softkeymask_bg_color() const
{
	// return with black for now
	return 0;
}

void ServerMainComponent::timerCallback()
{
	update();

	auto activeCANDriver = isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0);
	bool isAdapterConnected = (nullptr != activeCANDriver) && activeCANDriver->get_is_valid();
	bool isInterfaceRunning = isobus::CANHardwareInterface::is_running();

	if (hasStartBeenCalled && isInterfaceRunning && !isAdapterConnected)
	{
		stop_can_interface_with_alert(NEEDS_TRANS("The CAN interface stopped"));
		mCommandManager.commandStatusChanged();
	}

	if ((isAdapterConnected != canAdapterConnected) || (isInterfaceRunning != canInterfaceRunning))
	{
		canAdapterConnected = isAdapterConnected;
		canInterfaceRunning = isInterfaceRunning;
		repaint(getWidth() - CAN_STATUS_INDICATOR_WIDTH, 0, CAN_STATUS_INDICATOR_WIDTH, juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight());
	}

	// VT version 4 and later repeat a held touch every 200 ms
	if ((nullptr != pointingWorkingSet) && isobus::SystemTiming::time_expired_ms(pointingTimestamp_ms, 200))
	{
		send_pointing_event(KeyActivationCode::ButtonStillHeld);
	}

	bool hasIopLoadInProgress = false;
	for (auto &ws : managedWorkingSetList)
	{
		if (isobus::VirtualTerminalServerManagedWorkingSet::ObjectPoolProcessingThreadState::Joined == ws->get_object_pool_processing_state())
		{
			if (dataMaskRenderer.needsRepaint() || needToRepaint)
			{
				needToRepaint = false;
				repaint_data_and_soft_key_mask();
			}

			for (auto &heldButton : heldButtons)
			{
				if (isobus::SystemTiming::time_expired_ms(heldButton.timestamp_ms, 200))
				{
					bool sentMessage = false;

					if (heldButton.isSoftKey)
					{
						sentMessage = send_soft_key_activation_message(KeyActivationCode::ButtonStillHeld, heldButton.buttonObjectID, heldButton.activeMaskObjectID, heldButton.buttonKeyCode, heldButton.associatedWorkingSet->get_control_function());
					}
					else
					{
						sentMessage = send_button_activation_message(KeyActivationCode::ButtonStillHeld, heldButton.buttonObjectID, heldButton.activeMaskObjectID, heldButton.buttonKeyCode, heldButton.associatedWorkingSet->get_control_function());
					}

					if (sentMessage)
					{
						heldButton.timestamp_ms = isobus::SystemTiming::get_timestamp_ms();
					}
				}
			}
		}
		else if (ws->is_object_pool_transfer_in_progress())
		{
			if (!managedWorkingSetIopLoadStateMap[ws])
			{
				// object pool transfer started add working set load indicators
				workingSetSelector.update_drawn_working_sets(managedWorkingSetList);
				managedWorkingSetIopLoadStateMap[ws] = true;
			}
			else
			{
				hasIopLoadInProgress = true;
			}
		}
	}

	if (hasIopLoadInProgress)
	{
		workingSetSelector.update_iop_load_indicators();
	}

	// By the time the timer first runs, this component is inside its window
	if (needToApplyWindowState)
	{
		apply_window_state();
		apply_window_size_limits(); // Again, now that the window has its native frame and saved size
	}

	if (needToApplyAlwaysOnTop)
	{
		apply_always_on_top();
	}
}

void ServerMainComponent::on_update_needed()
{
	juce::MessageManager::callAsync([safeThis = wakeTarget]() {
		if (nullptr != safeThis)
		{
			safeThis->update();
		}
	});
}

void ServerMainComponent::paint(juce::Graphics &g)
{
	// (Our component is opaque, so we must completely fill the background with a solid colour)
	g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));

	auto statusArea = juce::Rectangle<int>(getWidth() - CAN_STATUS_INDICATOR_WIDTH, 0, CAN_STATUS_INDICATOR_WIDTH, juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight());
	{
		juce::Graphics::ScopedSaveState backgroundState(g);
		g.setOrigin(statusArea.getPosition());
		getLookAndFeel().drawMenuBarBackground(g, statusArea.getWidth(), statusArea.getHeight(), false, menuBar);
	}

	auto statusColour = juce::Colours::grey;
	juce::String statusText = TRANS("CAN Stopped");

	if (canInterfaceRunning)
	{
		statusColour = canAdapterConnected ? juce::Colours::limegreen : juce::Colours::red;
		statusText = canAdapterConnected ? TRANS("CAN Connected") : TRANS("CAN Disconnected");
	}
	g.setColour(statusColour);
	g.fillEllipse(statusArea.removeFromLeft(statusArea.getHeight()).reduced(7).toFloat());
	g.setColour(getLookAndFeel().findColour(juce::Label::textColourId));
	g.setFont(14.0f);
	g.drawText(statusText, statusArea, juce::Justification::centredLeft);
}

void ServerMainComponent::resized()
{
	// This is called when the MainContentComponent is resized.
	// If you add any child components, this is where you should
	// update their positions.
	auto lMenuBarHeight = juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight();
	auto lBounds = getLocalBounds();

	// Each area keeps its native size and is magnified around its own top left corner
	const auto scale = static_cast<float>(display_scale());
	const auto pickerScale = static_cast<float>(working_set_selector_scale());
	const int dataMaskWidth = get_data_mask_area_size_x_pixels();
	const int dataMaskHeight = get_data_mask_area_size_y_pixels();
	const int softKeyWidth = softKeyMaskDimensions.total_width();
	const int pickerLeft = juce::roundToInt(WorkingSetSelectorComponent::WIDTH * pickerScale);
	const int dataMaskLeft = pickerLeft;
	const int softKeyLeft = dataMaskLeft + juce::roundToInt(dataMaskWidth * scale);

	// Derived from the scaled mask height, so the picker lines up with the masks whatever its own scale
	workingSetSelector.setBounds(0, lMenuBarHeight, WorkingSetSelectorComponent::WIDTH, juce::roundToInt((dataMaskHeight * scale) / pickerScale));
	workingSetSelector.setTransform(juce::AffineTransform::scale(pickerScale, pickerScale, 0.0f, static_cast<float>(lMenuBarHeight)));

	dataMaskRenderer.setBounds(dataMaskLeft, lMenuBarHeight, dataMaskWidth, dataMaskHeight);
	dataMaskRenderer.setTransform(juce::AffineTransform::scale(scale, scale, static_cast<float>(dataMaskLeft), static_cast<float>(lMenuBarHeight)));

	softKeyMaskRenderer.setBounds(softKeyLeft, lMenuBarHeight, softKeyWidth, dataMaskHeight);
	softKeyMaskRenderer.setTransform(juce::AffineTransform::scale(scale, scale, static_cast<float>(softKeyLeft), static_cast<float>(lMenuBarHeight)));

	// Not part of a pool, so placed against the scaled rectangle
	const auto scaledDataMask = juce::Rectangle<int>(dataMaskLeft, lMenuBarHeight, juce::roundToInt(dataMaskWidth * scale), juce::roundToInt(dataMaskHeight * scale));
	vtNumberComponent.setBounds(scaledDataMask.getX() + (scaledDataMask.getWidth() / 4),
	                            scaledDataMask.getY() + (scaledDataMask.getHeight() / 10),
	                            scaledDataMask.getWidth() / 2,
	                            (scaledDataMask.getHeight() / 10) * 8);

	// The logging area occupies everything below the mask render areas. The viewport needs an
	// explicit size, otherwise it stays 0 x 0 and nothing is drawn even when it is made visible.
	const int loggerTop = lMenuBarHeight + minimum_height();
	loggerViewport.setBounds(0, loggerTop, getWidth(), juce::jmax(0, getHeight() - loggerTop));
	auto menuBarArea = lBounds.removeFromTop(lMenuBarHeight).withTrimmedRight(CAN_STATUS_INDICATOR_WIDTH);
	collapseButton.setBounds(menuBarArea.removeFromRight(COLLAPSE_BUTTON_WIDTH).reduced(2));
	menuBar.setBounds(menuBarArea);

	if (nullptr != resizeGrip)
	{
		// Hidden while maximised or full screen
		const auto *window = dynamic_cast<juce::ResizableWindow *>(getTopLevelComponent());
		resizeGrip->setVisible((nullptr != window) && window->isResizable() && !window->isFullScreen() && !window->isKioskMode());
		resizeGrip->setBounds(getLocalBounds().removeFromBottom(RESIZE_GRIP_SIZE).removeFromRight(RESIZE_GRIP_SIZE));
	}

	// The visible sizes exclude any scroll bars, which keeps the log text from triggering a
	// horizontal scroll bar of its own.
	logger.setSize(loggerViewport.getMaximumVisibleWidth(), logger.getHeight());

	if (logger.getHeight() < loggerViewport.getMaximumVisibleHeight())
	{
		logger.setSize(loggerViewport.getMaximumVisibleWidth(), loggerViewport.getMaximumVisibleHeight());
	}
}

void ServerMainComponent::parentHierarchyChanged()
{
	// The window's own corner resizer is too small for touch, so a larger one is added once in a window
	auto *window = dynamic_cast<juce::ResizableWindow *>(getTopLevelComponent());

	if ((nullptr != window) && (nullptr == resizeGrip))
	{
		apply_window_size_limits(); // First, so the grip gets the window's constrainer
		resizeGrip = std::make_unique<juce::ResizableCornerComponent>(window, window->getConstrainer());
		resizeGrip->setAlwaysOnTop(true);
		addChildComponent(*resizeGrip);
		resized();
	}
}

ApplicationCommandTarget *ServerMainComponent::getNextCommandTarget()
{
	return nullptr;
}

void ServerMainComponent::getAllCommands(juce::Array<juce::CommandID> &allCommands)
{
	allCommands.add(static_cast<int>(CommandIDs::About));
	allCommands.add(static_cast<int>(CommandIDs::ConfigureLanguageCommand));
	allCommands.add(static_cast<int>(CommandIDs::ConfigureReportedVersion));
	allCommands.add(static_cast<int>(CommandIDs::ConfigureReportedHardware));
	allCommands.add(static_cast<int>(CommandIDs::ConfigureShortcuts));
	allCommands.add(static_cast<int>(CommandIDs::ConfigureLogging));
	allCommands.add(static_cast<int>(CommandIDs::GenerateLogPackage));
	allCommands.add(static_cast<int>(CommandIDs::GenerateLogPackageFromCurrentSession));
	allCommands.add(static_cast<int>(CommandIDs::ClearISOData));
	allCommands.add(static_cast<int>(CommandIDs::ShowDiagnostics));
	allCommands.add(static_cast<int>(CommandIDs::StartStop));
	allCommands.add(static_cast<int>(CommandIDs::AutoStart));
	allCommands.add(static_cast<int>(CommandIDs::CheckForUpdates));
	allCommands.add(static_cast<int>(CommandIDs::AutoCheckForUpdates));
	allCommands.add(static_cast<int>(CommandIDs::AlwaysOnTop));
	allCommands.add(static_cast<int>(CommandIDs::CollapseWindow));
	allCommands.add(static_cast<int>(CommandIDs::RestoreOnAlarm));
	allCommands.add(static_cast<int>(CommandIDs::FitMasksToWindow));
	allCommands.add(static_cast<int>(CommandIDs::ScalePoolsToDataMask));
#ifdef JUCE_WINDOWS
	allCommands.add(static_cast<int>(CommandIDs::ConfigureCANHardware));
#elif JUCE_LINUX
	allCommands.add(static_cast<int>(CommandIDs::ConfigureCANHardware));
#endif
}

void ServerMainComponent::getCommandInfo(juce::CommandID commandID, ApplicationCommandInfo &result)
{
	switch (static_cast<CommandIDs>(commandID))
	{
		case CommandIDs::About:
		{
			result.setInfo(TRANS("About"), TRANS("Displays information about this application"), "About", 0);
		}
		break;

		case CommandIDs::ConfigureLanguageCommand:
		{
			result.setInfo(TRANS("Language Command"), TRANS("Change the commanded language, units or country code"), "Configure", 0);
		}
		break;

		case CommandIDs::ConfigureReportedVersion:
		{
			result.setInfo(TRANS("Version"), TRANS("Change the VT server's reported version"), "Configure", 0);
		}
		break;

		case CommandIDs::ConfigureReportedHardware:
		{
			result.setInfo(TRANS("Reported Hardware Capabilities"), TRANS("Change info reported to clients in the get hardware message"), "Configure", 0);
		}
		break;

		case CommandIDs::ConfigureLogging:
		{
			result.setInfo(TRANS("Logging"), TRANS("Change the logging level"), "Configure", 0);
		}
		break;

		case CommandIDs::GenerateLogPackage:
		{
			result.setInfo(TRANS("Generate Diagnostic Package"), TRANS("Creates a zip file of diagnostic information"), "Troubleshooting", 0);
		}
		break;

		case CommandIDs::GenerateLogPackageFromCurrentSession:
		{
			result.setInfo(TRANS("Generate Diagnostic Package from the current session"), TRANS("Creates a zip file of diagnostic information from the current session"), "Troubleshooting", 0);
		}
		break;

		case CommandIDs::ClearISOData:
		{
			result.setInfo(TRANS("Clear ISO Data"), TRANS("Clears all saved ISO data"), "Troubleshooting", 0);
		}
		break;

		case CommandIDs::ShowDiagnostics:
		{
			result.setInfo(TRANS("Diagnostics"), TRANS("Show active diagnostic trouble codes from devices on the bus"), "Troubleshooting", 0);
		}
		break;

		case CommandIDs::ConfigureShortcuts:
		{
			result.setInfo(TRANS("ACK button"), TRANS("Configure ACK keyboard shortcut and button"), "Configure", 0);
		}
		break;

		case CommandIDs::ConfigureCANHardware:
		{
			result.setInfo(TRANS("Configure CAN Hardware"), TRANS("Selects which CAN hardware to connect to"), "Configure", hasStartBeenCalled ? ApplicationCommandInfo::CommandFlags::isDisabled : 0);
		}
		break;

		case CommandIDs::StartStop:
		{
			result.setInfo(TRANS("Start/Stop"), TRANS("Starts or stops the CAN interface"), "Control", hasStartBeenCalled ? ApplicationCommandInfo::CommandFlags::isTicked : 0);
		}
		break;

		case CommandIDs::AutoStart:
		{
			result.setInfo(TRANS("Auto-Start VT on launch"), TRANS("Controls whether or not the VT automatically starts when the program is launched"), "Control", autostart ? ApplicationCommandInfo::CommandFlags::isTicked : 0);
		}
		break;

		case CommandIDs::CheckForUpdates:
		{
			result.setInfo(TRANS("Check for Updates"), TRANS("Checks GitHub for a newer version of this application"), "About", updateChecker.is_check_in_progress() ? ApplicationCommandInfo::CommandFlags::isDisabled : 0);
		}
		break;

		case CommandIDs::AutoCheckForUpdates:
		{
			result.setInfo(TRANS("Check for Updates on launch"), TRANS("Controls whether or not GitHub is checked for a newer version when the program is launched"), "About", checkForUpdatesOnStartup ? ApplicationCommandInfo::CommandFlags::isTicked : 0);
		}
		break;

		case CommandIDs::AlwaysOnTop:
		{
			result.setInfo(TRANS("Always on top"), TRANS("Keeps the VT window in front of other windows"), "Control", alwaysOnTop ? ApplicationCommandInfo::CommandFlags::isTicked : 0);
		}
		break;

		case CommandIDs::CollapseWindow:
		{
			result.setInfo(TRANS("Collapse"), TRANS("Hides the VT behind a small button, which brings it back when tapped"), "Control", 0);
		}
		break;

		case CommandIDs::RestoreOnAlarm:
		{
			result.setInfo(TRANS("Restore on alarm"), TRANS("Brings the VT window back to the front when an alarm mask is shown"), "Control", restoreOnAlarm ? ApplicationCommandInfo::CommandFlags::isTicked : 0);
		}
		break;

		case CommandIDs::FitMasksToWindow:
		{
			result.setInfo(TRANS("Fit masks to window"), TRANS("Scales the data and soft key masks to fill the window"), "Control", fitMasksToWindow ? ApplicationCommandInfo::CommandFlags::isTicked : 0);
		}
		break;

		case CommandIDs::ScalePoolsToDataMask:
		{
			result.setInfo(TRANS("Scale pools to data mask size"), TRANS("Scales object pools drawn for another data mask size to the configured one, which can also enlarge a pool that leaves space on purpose"), "Control", scalePoolsToDataMask ? ApplicationCommandInfo::CommandFlags::isTicked : 0);
		}
		break;

		case CommandIDs::NoCommand:
		default:
			break;
	}
}

bool ServerMainComponent::perform(const InvocationInfo &info)
{
	bool retVal = false;

	switch (info.commandID)
	{
		case static_cast<int>(CommandIDs::About):
		{
			popupMenu = std::make_unique<AlertWindow>(TRANS("About"), "", MessageBoxIconType::InfoIcon);
			popupMenu->addTextBlock(TRANS("Version:") + " " + String(ProjectInfo::versionString));
			popupMenu->addTextBlock("Copyright 2023 Adrian Del Grosso and the Open-Agriculture Developers.");
			popupMenu->addTextBlock(TRANS("This software is licensed under the GPL-3.0. You may use or change this software, even commercially, but you may not include it as part of closed-source software. Refer to this project's GitHub page for more details on your license obligations. Please retain the original copyright statements found in this software."));
			popupMenu->addTextBlock(TRANS("This is an ISO11783-6 virtual terminal server application based on AgIsoStack++ and the JUCE framework. This software is intended to be used for testing ISO11783 applications that consume AgIsoStack libraries, and serves as a reference implementation of our VT server files in AgIsoStack++."));
			popupMenu->addButton(TRANS("OK"), 0, KeyPress(KeyPress::returnKey, 0, 0));
			popupMenu->enterModalState(true, ModalCallbackFunction::create(LanguageCommandConfigClosed{ *this }));
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::ConfigureLanguageCommand):
		{
			retVal = true;
			popupMenu = std::make_unique<AlertWindow>(TRANS("Configure Language Command"), TRANS("Use the following options to configure the units, language, and country that the VT will command from its clients."), MessageBoxIconType::NoIcon);
			popupMenu->addTextEditor("Language Code", languageCommandInterface.get_language_code(), TRANS("Language Code"));
			popupMenu->addTextEditor("Country Code", languageCommandInterface.get_country_code(), TRANS("Country Code"));
			popupMenu->addComboBox("Area Units", { TRANS("Metric"), TRANS("Imperial/US") }, TRANS("Area Units"));
			popupMenu->addComboBox("Date Format", { "ddmmyyyy", "ddyyyymm", "mmyyyydd", "mmddyyyy", "yyyymmdd", "yyyyddmm" }, TRANS("Date Format"));
			popupMenu->addComboBox("Decimal Symbol", { TRANS("Comma"), TRANS("Point") }, TRANS("Decimal Symbol"));
			popupMenu->addComboBox("Distance Units", { TRANS("Metric"), TRANS("Imperial/US") }, TRANS("Distance Units"));
			popupMenu->addComboBox("Force Units", { TRANS("Metric"), TRANS("Imperial/US") }, TRANS("Force Units"));
			popupMenu->addComboBox("Generic Units", { TRANS("Metric"), TRANS("Imperial"), TRANS("US") }, TRANS("Generic Units"));
			popupMenu->addComboBox("Mass Units", { TRANS("Metric"), TRANS("Imperial"), TRANS("US") }, TRANS("Mass Units"));
			popupMenu->addComboBox("Pressure Units", { TRANS("Metric"), TRANS("Imperial/US") }, TRANS("Pressure Units"));
			popupMenu->addComboBox("Temperature Units", { TRANS("Metric"), TRANS("Imperial/US") }, TRANS("Temperature Units"));
			popupMenu->addComboBox("Time Format", { TRANS("24 hour"), TRANS("12 hour") }, TRANS("Time Format"));
			popupMenu->addComboBox("Volume Units", { TRANS("Metric"), TRANS("Imperial"), TRANS("US") }, TRANS("Volume Units"));
			popupMenu->getComboBoxComponent("Area Units")->setSelectedItemIndex(static_cast<int>(languageCommandInterface.get_commanded_area_units()));
			popupMenu->getComboBoxComponent("Date Format")->setSelectedItemIndex(static_cast<int>(languageCommandInterface.get_commanded_date_format()));
			popupMenu->getComboBoxComponent("Decimal Symbol")->setSelectedItemIndex(static_cast<int>(languageCommandInterface.get_commanded_decimal_symbol()));
			popupMenu->getComboBoxComponent("Distance Units")->setSelectedItemIndex(static_cast<int>(languageCommandInterface.get_commanded_distance_units()));
			popupMenu->getComboBoxComponent("Force Units")->setSelectedItemIndex(static_cast<int>(languageCommandInterface.get_commanded_force_units()));
			popupMenu->getComboBoxComponent("Generic Units")->setSelectedItemIndex(static_cast<int>(languageCommandInterface.get_commanded_generic_units()));
			popupMenu->getComboBoxComponent("Mass Units")->setSelectedItemIndex(static_cast<int>(languageCommandInterface.get_commanded_mass_units()));
			popupMenu->getComboBoxComponent("Pressure Units")->setSelectedItemIndex(static_cast<int>(languageCommandInterface.get_commanded_pressure_units()));
			popupMenu->getComboBoxComponent("Temperature Units")->setSelectedItemIndex(static_cast<int>(languageCommandInterface.get_commanded_temperature_units()));
			popupMenu->getComboBoxComponent("Time Format")->setSelectedItemIndex(static_cast<int>(languageCommandInterface.get_commanded_time_format()));
			popupMenu->getComboBoxComponent("Volume Units")->setSelectedItemIndex(static_cast<int>(languageCommandInterface.get_commanded_volume_units()));
			popupMenu->addButton(TRANS("OK"), 1, KeyPress(KeyPress::returnKey, 0, 0));
			popupMenu->addButton(TRANS("Cancel"), 0, KeyPress(KeyPress::escapeKey, 0, 0));
			popupMenu->enterModalState(true, ModalCallbackFunction::create(LanguageCommandConfigClosed{ *this }));
		}
		break;

		case static_cast<int>(CommandIDs::ConfigureReportedVersion):
		{
			popupMenu = std::make_unique<AlertWindow>(TRANS("Configure Reported VT Server Version"), TRANS("You can use this setting to change the version of the ISO11783-6 standard that this server will claim to support in its status messages."), MessageBoxIconType::NoIcon);
			popupMenu->addComboBox("Version", { TRANS("Version 2 or Older"), TRANS("Version 3"), TRANS("Version 4"), TRANS("Version 5"), TRANS("Version 6") });
			popupMenu->addButton(TRANS("OK"), 2, KeyPress(KeyPress::returnKey, 0, 0));
			popupMenu->addButton(TRANS("Cancel"), 0, KeyPress(KeyPress::escapeKey, 0, 0));
			popupMenu->getComboBoxComponent("Version")->setSelectedItemIndex(static_cast<int>(versionToReport));
			popupMenu->enterModalState(true, ModalCallbackFunction::create(LanguageCommandConfigClosed{ *this }));
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::ConfigureReportedHardware):
		{
			popupMenu = std::make_unique<AlertWindow>(TRANS("Configure Reported VT Capabilities"), TRANS("You can use this menu to configure what the server will report to clients in the \"get hardware\" message response, as well as what will be displayed in the data/soft key mask render components of this application. Some of these settings may require you to close and reopen the application to avoid weird discrepancies with connected clients."), MessageBoxIconType::NoIcon);
			popupMenu->addTextEditor("VT number", String(vtNumber), TRANS("VT number (1-32, only applied on restart)"));
			popupMenu->addTextEditor("Data Mask Size (height and width)", String(dataMaskRenderer.getWidth()), TRANS("Data Mask Size (height and width)"));
			popupMenu->addTextEditor("Soft Key Designator Height", String(get_soft_key_descriptor_y_pixel_height()), TRANS("Soft Key Designator Height (min 60)"));
			popupMenu->addTextEditor("Soft Key Designator Width", String(get_soft_key_descriptor_x_pixel_width()), TRANS("Soft Key Designator Width (min 60)"));
			popupMenu->addTextEditor("Number of Physical Soft Key columns", String(get_physical_soft_key_columns()), TRANS("Number of Physical Soft Key columns (min 1)"));
			popupMenu->addTextEditor("Number of Physical Soft Key rows", String(get_physical_soft_key_rows()), TRANS("Number of Physical Soft Key rows (min 1)"));

			popupMenu->getTextEditor("VT number")->setInputRestrictions(2, "1234567890");
			popupMenu->getTextEditor("Data Mask Size (height and width)")->setInputRestrictions(4, "1234567890");
			popupMenu->getTextEditor("Soft Key Designator Height")->setInputRestrictions(4, "1234567890");
			popupMenu->getTextEditor("Soft Key Designator Width")->setInputRestrictions(4, "1234567890");
			popupMenu->getTextEditor("Number of Physical Soft Key columns")->setInputRestrictions(1, "1234567890");
			popupMenu->getTextEditor("Number of Physical Soft Key rows")->setInputRestrictions(2, "1234567890");

			popupMenu->addButton(TRANS("OK"), 3, KeyPress(KeyPress::returnKey, 0, 0));
			popupMenu->addButton(TRANS("Cancel"), 0, KeyPress(KeyPress::escapeKey, 0, 0));
			popupMenu->enterModalState(true, ModalCallbackFunction::create(LanguageCommandConfigClosed{ *this }));
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::ConfigureLogging):
		{
			popupMenu = std::make_unique<AlertWindow>(TRANS("Configure Logging"), "", MessageBoxIconType::NoIcon);
			popupMenu->addTextBlock(TRANS("Select a logging level. The logging level affects what's shown in the logging area, and what is written to the log file. Setting logging to \"debug\" may impact performance."));
			popupMenu->addComboBox("Logging Level", { TRANS("Debug"), TRANS("Info"), TRANS("Warning"), TRANS("Error"), TRANS("Critical") });
			popupMenu->getComboBoxComponent("Logging Level")->setSelectedItemIndex(static_cast<int>(isobus::CANStackLogger::get_log_level()));
			popupMenu->addTextBlock(TRANS("Select if the log window should be shown or hidden. Showing the log window may affect performance."));
			popupMenu->addComboBox("Logging Window", { TRANS("Hidden"), TRANS("Enabled") });
			popupMenu->getComboBoxComponent("Logging Window")->setSelectedItemIndex(loggerViewport.isVisible() ? 1 : 0);
			popupMenu->addTextBlock(TRANS("Log all CAN traffic to a .asc file. This costs performance on every frame, and can be slow enough to break object pool transfers, so leave it off unless you are diagnosing bus traffic."));
			popupMenu->addComboBox("CAN Traffic Log", { TRANS("Disabled"), TRANS("Enabled") });
			popupMenu->getComboBoxComponent("CAN Traffic Log")->setSelectedItemIndex(ASCIILogFile::is_logging_enabled() ? 1 : 0);
			popupMenu->addTextBlock(TRANS("Save IOP data before parsing. This allows providing IOP data for debugging parser crashes."));
			popupMenu->addComboBox("Save IOP data before parsing", { TRANS("No"), TRANS("Yes") });
			popupMenu->getComboBoxComponent("Save IOP data before parsing")->setSelectedItemIndex(saveIopBeforeParse ? 1 : 0);
			popupMenu->addButton(TRANS("OK"), 4, KeyPress(KeyPress::returnKey, 0, 0));
			popupMenu->addButton(TRANS("Cancel"), 0, KeyPress(KeyPress::escapeKey, 0, 0));
			popupMenu->enterModalState(true, ModalCallbackFunction::create(LanguageCommandConfigClosed{ *this }));
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::ConfigureShortcuts):
		{
			popupMenu = std::make_unique<AckSettingsWindow>(alarmAckKeyCode, showAckButton);
			popupMenu->enterModalState(true, ModalCallbackFunction::create(LanguageCommandConfigClosed{ *this }));
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::GenerateLogPackage):
		{
			auto diagnosticFileBuilder = std::make_unique<ZipFile::Builder>();
			bool anyFilesAdded = false;

			auto userDataFolder = File(getAppDataDir() + File::getSeparatorString());
			auto userDataFiles = userDataFolder.findChildFiles(File::TypesOfFileToFind::findFiles, false, "*");
			for (auto &file : userDataFiles)
			{
				auto fileExtension = file.getFileExtension();
				if (fileExtension != ".zip")
				{
					diagnosticFileBuilder->addFile(file, 9);
					anyFilesAdded = true;
				}
			}

			auto isoDataDirectory = userDataFolder.getChildFile("iso_data").findChildFiles(File::TypesOfFileToFind::findDirectories, false, "*");

			for (auto &iop_directory : isoDataDirectory)
			{
				auto iopFiles = iop_directory.findChildFiles(File::TypesOfFileToFind::findFiles, false, "*.iop");
				for (auto &iopFile : iopFiles)
				{
					diagnosticFileBuilder->addFile(iopFile, 9, "iso_data/" + iop_directory.getFileName() + "/" + iopFile.getFileName());
					anyFilesAdded = true;
				}
			}

			if (anyFilesAdded)
			{
				auto currentTime = Time::getCurrentTime().toString(true, true, true, false);
				currentTime = currentTime.replaceCharacter(' ', '_');
				currentTime = currentTime.replaceCharacter(':', '_');
				const String fileName = getAppDataDir() +
				  File::getSeparatorString() +
				  "AgISOVirtualTerminalLogs_" +
				  currentTime +
				  ".zip";
				auto output = File(fileName).createOutputStream();
				diagnosticFileBuilder->writeToStream(*output.get(), nullptr);
				File(fileName).revealToUser();
			}
			else
			{
				AlertWindow::showAsync(MessageBoxOptions()
				                         .withIconType(MessageBoxIconType::WarningIcon)
				                         .withTitle(TRANS("Export Failed"))
				                         .withButton(TRANS("OK"), 1),
				                       nullptr);
			}
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::GenerateLogPackageFromCurrentSession):
		{
			auto diagnosticFileBuilder = std::make_unique<ZipFile::Builder>();

			auto canLogFileName = File(canLog.currentLogFile());
			diagnosticFileBuilder->addFile(canLogFileName, 9, canLogFileName.getFileName());

			diagnosticFileBuilder->addFile(logger.getLogFile(), 9, logger.getLogFile().getFileName());

			auto userDataFolder = File(File::getSpecialLocation(File::userApplicationDataDirectory).getFullPathName() + File::getSeparatorString() + "Open-Agriculture" + File::getSeparatorString());

			auto iopDirs = userDataFolder.getChildFile("iso_data").findChildFiles(File::TypesOfFileToFind::findDirectories, false, "*");
			for (auto &iopDir : iopDirs)
			{
				if (loadedNames.find(iopDir.getFileName().toStdString()) != loadedNames.end())
				{
					auto childFiles = iopDir.findChildFiles(File::TypesOfFileToFind::findFiles, false, "*.iop");
					for (auto &file : childFiles)
					{
						diagnosticFileBuilder->addFile(file, 9, "iso_data/" + iopDir.getFileName().toStdString() + "/" + file.getFileName().toStdString());
					}
				}
			}

			auto currentTime = Time::getCurrentTime().toString(true, true, true, false);
			currentTime = currentTime.replaceCharacter(' ', '_');
			currentTime = currentTime.replaceCharacter(':', '_');
			const String fileName = File::getSpecialLocation(File::userApplicationDataDirectory).getFullPathName() +
			  File::getSeparatorString() +
			  "Open-Agriculture" +
			  File::getSeparatorString() +
			  "AgISOVirtualTerminalLogs_" +
			  currentTime +
			  ".zip";
			auto output = File(fileName).createOutputStream();
			diagnosticFileBuilder->writeToStream(*output.get(), nullptr);
			File(fileName).revealToUser();
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::ClearISOData):
		{
			clear_iso_data();
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::ConfigureCANHardware):
		{
			configureHardwareWindow = std::make_unique<ConfigureHardwareWindow>(*this, parentCANDrivers);
			Rectangle<int> area(0, 0, 400, 280);
			RectanglePlacement placement(RectanglePlacement::centred |
			                             RectanglePlacement::doNotResize);
			auto result = placement.appliedTo(area, Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt().reduced(20));
			configureHardwareWindow->setBounds(result);

			// A modal dialog is still its own window, so it has to be raised too when the main
			// window is pinned on top, or it would open behind it.
			configureHardwareWindow->setAlwaysOnTop(alwaysOnTop);
			configureHardwareWindow->enterModalState(true);
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::ShowDiagnostics):
		{
			show_diagnostics_window();
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::StartStop):
		{
			if (hasStartBeenCalled)
			{
				stop_can_interface();
			}
			else if (nullptr == isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0))
			{
				AlertWindow::showAsync(MessageBoxOptions()
				                         .withIconType(MessageBoxIconType::InfoIcon)
				                         .withTitle(TRANS("No CAN hardware has been configured yet! Before you start the VT for the first time, select which CAN driver to use in the \"configure\" menu."))
				                         .withButton(TRANS("OK"), 1),
				                       nullptr);
			}
			else
			{
				start_can_interface();
			}
			mCommandManager.commandStatusChanged();
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::AutoStart):
		{
			autostart = !autostart;
			mCommandManager.commandStatusChanged();
			save_settings();
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::CheckForUpdates):
		{
			check_for_update(true);
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::AutoCheckForUpdates):
		{
			checkForUpdatesOnStartup = !checkForUpdatesOnStartup;
			mCommandManager.commandStatusChanged();
			save_settings();
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::AlwaysOnTop):
		{
			alwaysOnTop = !alwaysOnTop;
			apply_always_on_top();
			mCommandManager.commandStatusChanged();
			save_settings();
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::CollapseWindow):
		{
			collapse_window();
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::RestoreOnAlarm):
		{
			restoreOnAlarm = !restoreOnAlarm;
			mCommandManager.commandStatusChanged();
			save_settings();
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::FitMasksToWindow):
		{
			fitMasksToWindow = !fitMasksToWindow;
			apply_window_size_limits();
			resized();
			mCommandManager.commandStatusChanged();
			save_settings();
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::ScalePoolsToDataMask):
		{
			scalePoolsToDataMask = !scalePoolsToDataMask;
			dataMaskRenderer.on_change_active_mask(get_active_working_set());
			mCommandManager.commandStatusChanged();
			save_settings();
			retVal = true;
		}
		break;

		default:
			break;
	}
	return retVal;
}

StringArray ServerMainComponent::getMenuBarNames()
{
	return juce::StringArray(TRANS("Control"), TRANS("Configure"), TRANS("Troubleshooting"), TRANS("About"));
}

PopupMenu ServerMainComponent::getMenuForIndex(int index, const juce::String &)
{
	juce::PopupMenu retVal;

	switch (index)
	{
		case 0:
		{
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::StartStop));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::AutoStart));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::AlwaysOnTop));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::CollapseWindow));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::RestoreOnAlarm));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::FitMasksToWindow));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ScalePoolsToDataMask));
		}
		break;

		case 1:
		{
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureLanguageCommand));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureReportedVersion));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureReportedHardware));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureLogging));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureShortcuts));

#ifdef JUCE_WINDOWS
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureCANHardware));
#elif JUCE_LINUX
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureCANHardware));
#endif
		}
		break;

		case 2:
		{
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::GenerateLogPackage));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::GenerateLogPackageFromCurrentSession));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ClearISOData));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ShowDiagnostics));
		}
		break;

		case 3:
		{
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::About));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::CheckForUpdates));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::AutoCheckForUpdates));
		}
		break;

		default:
			break;
	}
	return retVal;
}

void ServerMainComponent::menuItemSelected(int, int)
{
	// Do nothing
}

void ServerMainComponent::show_diagnostics_window()
{
	if (nullptr == diagnosticsWindow)
	{
		diagnosticsWindow = std::make_unique<DiagnosticsWindow>(*this);
		diagnosticsWindow->addToDesktop();
		Rectangle<int> area(0, 0, DiagnosticsComponent::WIDTH + 40, 400);
		RectanglePlacement placement(RectanglePlacement::centred |
		                             RectanglePlacement::doNotResize);
		auto result = placement.appliedTo(area, Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt().reduced(20));
		diagnosticsWindow->setBounds(result);
	}
	diagnosticsWindow->setAlwaysOnTop(alwaysOnTop);
	diagnosticsWindow->setVisible(true);
	diagnosticsWindow->toFront(true);
}

std::shared_ptr<isobus::ControlFunction> ServerMainComponent::get_client_control_function_for_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) const
{
	std::shared_ptr<isobus::ControlFunction> retVal = nullptr;

	for (const auto &ws : managedWorkingSetList)
	{
		if (workingSet == ws)
		{
			retVal = workingSet->get_control_function();
			break;
		}
	}
	return retVal;
}

juce::String ServerMainComponent::get_window_state() const
{
	auto *topLevelComponent = getTopLevelComponent();

	if ((nullptr != topLevelComponent) && (topLevelComponent != this))
	{
		if (auto *window = dynamic_cast<juce::ResizableWindow *>(topLevelComponent))
		{
			return window->getWindowStateAsString();
		}
	}
	return {};
}

void ServerMainComponent::apply_window_state()
{
	auto *topLevelComponent = getTopLevelComponent();

	if ((nullptr != topLevelComponent) && (topLevelComponent != this))
	{
		// Even with nothing saved there is nothing left to wait for, so the flag is cleared
		// either way. Otherwise the window would be moved back on every timer tick.
		needToApplyWindowState = false;

		if (savedWindowState.isNotEmpty())
		{
			if (auto *window = dynamic_cast<juce::ResizableWindow *>(topLevelComponent))
			{
				// This keeps the window on a screen which actually exists, which matters when
				// the saved position was on a display that is no longer connected.
				window->restoreWindowStateFromString(savedWindowState);
			}
		}
	}
}

void ServerMainComponent::apply_always_on_top()
{
	auto *topLevelComponent = getTopLevelComponent();

	// While this component is being constructed it is not in a window yet, so it is its own top
	// level component. Setting the flag on itself would do nothing.
	if ((nullptr != topLevelComponent) && (topLevelComponent != this))
	{
		topLevelComponent->setAlwaysOnTop(alwaysOnTop);
		needToApplyAlwaysOnTop = false;
	}
}

void ServerMainComponent::collapse_window()
{
	auto *topLevelComponent = getTopLevelComponent();

	if ((nullptr != topLevelComponent) && (topLevelComponent != this))
	{
		if (nullptr == collapsedButton)
		{
			collapsedButton = std::make_unique<CollapsedButton>(*this);
			collapsedButton->setAlwaysOnTop(true); // Even without Always on top, so it is never lost behind other programs
		}
		collapsedButton->setTopLeftPosition(get_collapsed_button_position());

		if (!collapsedButton->isOnDesktop())
		{
			collapsedButton->addToDesktop(juce::ComponentPeer::windowIsTemporary); // No task bar entry
		}
		collapsedButton->setVisible(true);
		topLevelComponent->setVisible(false);
	}
}

void ServerMainComponent::expand_window()
{
	if (nullptr != collapsedButton)
	{
		collapsedButton->setVisible(false);
	}

	auto *window = dynamic_cast<juce::ResizableWindow *>(getTopLevelComponent());

	if (nullptr != window)
	{
		window->setVisible(true);
		if (window->isMinimised())
		{
			window->setMinimised(false);
		}
		window->toFront(true);
	}
}

void ServerMainComponent::on_collapsed_button_moved()
{
	collapsedButtonPosition = collapsedButton->getPosition();
	collapsedButtonPosition = get_collapsed_button_position(); // Back on screen if dragged off it
	collapsedButton->setTopLeftPosition(*collapsedButtonPosition);
	save_settings();
}

juce::Point<int> ServerMainComponent::get_collapsed_button_position() const
{
	auto bounds = juce::Rectangle<int>(CollapsedButton::SIZE, CollapsedButton::SIZE);

	if (collapsedButtonPosition.has_value())
	{
		bounds.setPosition(*collapsedButtonPosition);
	}
	else
	{
		bounds.setPosition(getTopLevelComponent()->getScreenBounds().getTopRight() - juce::Point<int>(CollapsedButton::SIZE, 0));
	}

	// Kept on a screen that exists, for when the saved one is no longer connected
	const auto *display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(bounds);

	if (nullptr != display)
	{
		bounds = bounds.constrainedWithin(display->userBounds.getSmallestIntegerContainer());
	}
	return bounds.getPosition();
}

static bool is_alarm_mask(const std::shared_ptr<isobus::VTObject> &mask)
{
	return (nullptr != mask) && (isobus::VirtualTerminalObjectType::AlarmMask == mask->get_object_type());
}

static std::shared_ptr<isobus::VTObject> get_active_mask(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet)
{
	std::shared_ptr<isobus::VTObject> retVal;
	auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(workingSet->get_working_set_object());

	if (nullptr != workingSetObject)
	{
		retVal = workingSet->get_object_by_id(workingSetObject->get_active_mask());
	}
	return retVal;
}

static std::uint16_t get_soft_key_mask(const std::shared_ptr<isobus::VTObject> &mask)
{
	std::uint16_t retVal = isobus::NULL_OBJECT_ID;

	if (is_alarm_mask(mask))
	{
		retVal = std::static_pointer_cast<isobus::AlarmMask>(mask)->get_soft_key_mask();
	}
	else if ((nullptr != mask) && (isobus::VirtualTerminalObjectType::DataMask == mask->get_object_type()))
	{
		retVal = std::static_pointer_cast<isobus::DataMask>(mask)->get_soft_key_mask();
	}
	return retVal;
}

void ServerMainComponent::change_selected_working_set(std::uint8_t index)
{
	const auto highestAlarmWorkingSet = get_highest_priority_alarm_working_set();

	// The highest priority alarm stays on screen until its owner changes the mask
	if ((index < managedWorkingSetList.size()) &&
	    ((nullptr == highestAlarmWorkingSet) || (highestAlarmWorkingSet == managedWorkingSetList.at(index))) &&
	    (nullptr != managedWorkingSetList.at(index)->get_working_set_object()) &&
	    (std::static_pointer_cast<isobus::WorkingSet>(managedWorkingSetList.at(index)->get_working_set_object())->get_selectable() ||
	     can_show_alarm(managedWorkingSetList.at(index))))
	{
		bool lProcessActivateDeactivateMacros = false;

		auto &ws = managedWorkingSetList.at(index);

		if (activeWorkingSetMasterAddress != ws->get_control_function()->get_address())
		{
			lProcessActivateDeactivateMacros = true;

			if (nullptr != activeWorkingSet)
			{
				process_macro(activeWorkingSet->get_working_set_object(), isobus::EventID::OnDeactivate, isobus::VirtualTerminalObjectType::WorkingSet, activeWorkingSet);
				process_macro(ws->get_object_by_id(std::static_pointer_cast<isobus::WorkingSet>(ws->get_working_set_object())->get_active_mask()), isobus::EventID::OnHide, isobus::VirtualTerminalObjectType::DataMask, activeWorkingSet);
			}
		}

		activeWorkingSetMasterAddress = ws->get_control_function()->get_address();

		auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(ws->get_working_set_object());
		std::uint16_t previousActiveMask = activeWorkingSetDataMaskObjectID;
		activeWorkingSetDataMaskObjectID = workingSetObject->get_active_mask();
		auto activeMask = ws->get_object_by_id(activeWorkingSetDataMaskObjectID);
		activeWorkingSetSoftkeyMaskObjectID = get_soft_key_mask(activeMask);

		if ((nullptr != activeMask) && (isobus::VirtualTerminalObjectType::DataMask == activeMask->get_object_type()))
		{
			lastDataMaskWorkingSet = ws;
		}

		dataMaskRenderer.on_change_active_mask(ws);
		softKeyMaskRenderer.on_change_active_mask(ws);
		activeWorkingSet = ws;
		update_ack_button_visibility();
		process_macro(ws->get_working_set_object(), isobus::EventID::OnActivate, isobus::VirtualTerminalObjectType::WorkingSet, ws);
		// A Change Active Mask in that macro already ran On Hide/On Show, and updates the display later
		const bool maskChangedByActivate = (activeWorkingSetDataMaskObjectID != workingSetObject->get_active_mask());

		if (send_status_message())
		{
			statusMessageTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
		}
		else
		{
			statusMessageTimestamp_ms = 0;
		}

		if (!maskChangedByActivate && (previousActiveMask != activeWorkingSetDataMaskObjectID))
		{
			process_macro(ws->get_object_by_id(previousActiveMask), isobus::EventID::OnHide, isobus::VirtualTerminalObjectType::DataMask, ws);
			process_macro(ws->get_object_by_id(previousActiveMask), isobus::EventID::OnHide, isobus::VirtualTerminalObjectType::AlarmMask, ws);
			process_macro(ws->get_object_by_id(activeWorkingSetDataMaskObjectID), isobus::EventID::OnShow, isobus::VirtualTerminalObjectType::DataMask, ws);
			process_macro(ws->get_object_by_id(activeWorkingSetDataMaskObjectID), isobus::EventID::OnShow, isobus::VirtualTerminalObjectType::AlarmMask, ws);
		}
		update_alarm_sound();
	}
}

void ServerMainComponent::set_button_held(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID, std::uint16_t maskObjectID, std::uint8_t keyCode, bool isSoftKey)
{
	HeldButtonData buttonData(workingSet, objectID, maskObjectID, keyCode, isSoftKey);
	bool alreadyHeld = false;

	for (auto &button : heldButtons)
	{
		if (buttonData == button)
		{
			button.timestamp_ms = isobus::SystemTiming::get_timestamp_ms();
			alreadyHeld = true;
		}
	}

	if (!alreadyHeld)
	{
		heldButtons.push_back(buttonData);
	}
}

void ServerMainComponent::set_button_released(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID, std::uint16_t maskObjectID, std::uint8_t keyCode, bool isSoftKey)
{
	HeldButtonData buttonData(workingSet, objectID, maskObjectID, keyCode, isSoftKey);
	bool alreadyHeld = false;

	auto found = std::find(heldButtons.begin(), heldButtons.end(), buttonData);
	if (heldButtons.end() != found)
	{
		heldButtons.erase(found);
	}
}

void ServerMainComponent::release_held_buttons(bool aborted)
{
	const auto activationCode = (aborted && (versionToReport >= VTVersion::Version4)) ? KeyActivationCode::ButtonPressAborted : KeyActivationCode::ButtonUnlatchedOrReleased;

	for (const auto &button : heldButtons)
	{
		send_held_button_activation(button, activationCode);
	}
	heldButtons.clear();
}

void ServerMainComponent::send_held_button_activation(const HeldButtonData &button, KeyActivationCode activationCode)
{
	if (button.isSoftKey)
	{
		send_soft_key_activation_message(activationCode,
		                                 button.buttonObjectID,
		                                 button.activeMaskObjectID,
		                                 button.buttonKeyCode,
		                                 button.associatedWorkingSet->get_control_function());
	}
	else
	{
		send_button_activation_message(activationCode,
		                               button.buttonObjectID,
		                               button.activeMaskObjectID,
		                               button.buttonKeyCode,
		                               button.associatedWorkingSet->get_control_function());
	}
}

void ServerMainComponent::press_pointing_event(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::shared_ptr<isobus::VTObject> mask, std::uint16_t x, std::uint16_t y)
{
	release_pointing_event();
	pointingWorkingSet = workingSet;
	pointingMask = mask;
	pointingX = x;
	pointingY = y;
	send_pointing_event(KeyActivationCode::ButtonPressedOrLatched);
	process_macro(mask, isobus::EventID::OnPointingEventPress, isobus::VirtualTerminalObjectType::DataMask, workingSet);
}

void ServerMainComponent::release_pointing_event()
{
	if (nullptr != pointingWorkingSet)
	{
		const auto workingSet = pointingWorkingSet;
		const auto mask = pointingMask;

		send_pointing_event(KeyActivationCode::ButtonUnlatchedOrReleased);
		pointingWorkingSet.reset();
		pointingMask.reset();
		process_macro(mask, isobus::EventID::OnPointingEventRelease, isobus::VirtualTerminalObjectType::DataMask, workingSet);
	}
}

void ServerMainComponent::send_pointing_event(KeyActivationCode touchState)
{
	// The stack leaves out what the reported VT version can't carry
	send_pointing_event_message(touchState, pointingX, pointingY, pointingMask->get_id(), pointingWorkingSet->get_control_function());
	pointingTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
}

void ServerMainComponent::repaint_on_next_update()
{
	needToRepaint = true;
}

bool ServerMainComponent::can_report_focus(std::shared_ptr<isobus::VTObject> object) const
{
	return (nullptr != object) &&
	  ((versionToReport >= VTVersion::Version4) ||
	   ((isobus::VirtualTerminalObjectType::Button != object->get_object_type()) && (isobus::VirtualTerminalObjectType::Key != object->get_object_type())));
}

void ServerMainComponent::focus_touched_object(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::shared_ptr<isobus::VTObject> object, bool openForInput)
{
	// Below VT version 4 a Button or Key can't be selected, so the focus stays where it is
	if ((nullptr == workingSet) || (!can_report_focus(object)))
	{
		return;
	}
	const auto destination = get_client_control_function_for_working_set(workingSet);
	const std::uint16_t previousID = workingSet->get_object_focus();
	const bool focusMoved = (previousID != object->get_id());

	if (focusMoved && (isobus::NULL_OBJECT_ID != previousID))
	{
		const auto previous = workingSet->get_object_by_id(previousID);

		if (can_report_focus(previous))
		{
			send_select_input_object_message(previousID, false, false, destination);
		}
		workingSet->set_object_focus(isobus::NULL_OBJECT_ID);

		if (nullptr != previous)
		{
			process_macro(previous, isobus::EventID::OnInputFieldDeselection, previous->get_object_type(), workingSet);
		}
	}
	workingSet->set_object_focus(object->get_id());
	touchedFocusWorkingSet = workingSet;
	touchedFocusObjectID = object->get_id();

	if (focusMoved || openForInput)
	{
		send_select_input_object_message(object->get_id(), true, openForInput, destination);
	}

	// Opening an object that already has focus runs no selection macro (ISO 11783-6 Table A.3)
	if (focusMoved)
	{
		process_macro(object, isobus::EventID::OnInputFieldSelection, object->get_object_type(), workingSet);
	}
	repaint_on_next_update();
}

void ServerMainComponent::drop_touched_focus(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t reportedObjectID)
{
	// A focus the working set set with Select Input Object is its own to keep
	if ((nullptr == workingSet) || (touchedFocusWorkingSet.lock() != workingSet) || (workingSet->get_object_focus() != touchedFocusObjectID))
	{
		return;
	}

	if ((reportedObjectID != touchedFocusObjectID) && can_report_focus(workingSet->get_object_by_id(touchedFocusObjectID)))
	{
		send_select_input_object_message(touchedFocusObjectID, false, false, get_client_control_function_for_working_set(workingSet));
	}
	workingSet->set_object_focus(isobus::NULL_OBJECT_ID);
	touchedFocusWorkingSet.reset();
	touchedFocusObjectID = isobus::NULL_OBJECT_ID;
}

void ServerMainComponent::LanguageCommandConfigClosed::operator()(int result) const noexcept
{
	switch (result)
	{
		case 1: // Save Language Command
		{
			auto languageCode = mParent.popupMenu->getTextEditorContents("Language Code");
			auto countryCode = mParent.popupMenu->getTextEditorContents("Country Code");
			auto areaUnits = static_cast<isobus::LanguageCommandInterface::AreaUnits>(mParent.popupMenu->getComboBoxComponent("Area Units")->getSelectedItemIndex());
			auto dateFormat = static_cast<isobus::LanguageCommandInterface::DateFormats>(mParent.popupMenu->getComboBoxComponent("Date Format")->getSelectedItemIndex());
			auto decimalSymbol = static_cast<isobus::LanguageCommandInterface::DecimalSymbols>(mParent.popupMenu->getComboBoxComponent("Decimal Symbol")->getSelectedItemIndex());
			auto distanceUnits = static_cast<isobus::LanguageCommandInterface::DistanceUnits>(mParent.popupMenu->getComboBoxComponent("Distance Units")->getSelectedItemIndex());
			auto forceUnits = static_cast<isobus::LanguageCommandInterface::ForceUnits>(mParent.popupMenu->getComboBoxComponent("Force Units")->getSelectedItemIndex());
			auto genericUnits = static_cast<isobus::LanguageCommandInterface::UnitSystem>(mParent.popupMenu->getComboBoxComponent("Generic Units")->getSelectedItemIndex());
			auto massUnits = static_cast<isobus::LanguageCommandInterface::MassUnits>(mParent.popupMenu->getComboBoxComponent("Mass Units")->getSelectedItemIndex());
			auto pressureUnits = static_cast<isobus::LanguageCommandInterface::PressureUnits>(mParent.popupMenu->getComboBoxComponent("Pressure Units")->getSelectedItemIndex());
			auto temperatureUnits = static_cast<isobus::LanguageCommandInterface::TemperatureUnits>(mParent.popupMenu->getComboBoxComponent("Temperature Units")->getSelectedItemIndex());
			auto timeFormat = static_cast<isobus::LanguageCommandInterface::TimeFormats>(mParent.popupMenu->getComboBoxComponent("Time Format")->getSelectedItemIndex());
			auto volumeUnits = static_cast<isobus::LanguageCommandInterface::VolumeUnits>(mParent.popupMenu->getComboBoxComponent("Volume Units")->getSelectedItemIndex());

			mParent.languageCommandInterface.set_language_code(languageCode.toStdString());
			mParent.languageCommandInterface.set_country_code(countryCode.toStdString());
			mParent.languageCommandInterface.set_commanded_area_units(areaUnits);
			mParent.languageCommandInterface.set_commanded_date_format(dateFormat);
			mParent.languageCommandInterface.set_commanded_decimal_symbol(decimalSymbol);
			mParent.languageCommandInterface.set_commanded_distance_units(distanceUnits);
			mParent.languageCommandInterface.set_commanded_force_units(forceUnits);
			mParent.languageCommandInterface.set_commanded_generic_units(genericUnits);
			mParent.languageCommandInterface.set_commanded_mass_units(massUnits);
			mParent.languageCommandInterface.set_commanded_pressure_units(pressureUnits);
			mParent.languageCommandInterface.set_commanded_temperature_units(temperatureUnits);
			mParent.languageCommandInterface.set_commanded_time_format(timeFormat);
			mParent.languageCommandInterface.set_commanded_volume_units(volumeUnits);
			mParent.languageCommandInterface.send_language_command();
			UILanguage::apply(languageCode.toStdString());
			if (nullptr != mParent.diagnosticsWindow)
			{
				mParent.diagnosticsWindow->setName(TRANS("Diagnostics"));
			}
			mParent.collapseButton.setButtonText(TRANS("Collapse"));
			mParent.menuItemsChanged();
			mParent.repaint();

			mParent.save_settings();
		}
		break;

		case 2: // Save Version
		{
			auto version = mParent.popupMenu->getComboBoxComponent("Version")->getSelectedItemIndex() + 2;
			mParent.versionToReport = get_version_from_setting(version);

			mParent.save_settings();
		}
		break;

		case 3: // Save Reported Hardware
		{
			auto dataMaskSize = mParent.popupMenu->getTextEditorContents("Data Mask Size (height and width)");
			mParent.dataMaskRenderer.setSize(dataMaskSize.getIntValue(), dataMaskSize.getIntValue());
			mParent.softKeyMaskRenderer.setTopLeftPosition(100 + dataMaskSize.getIntValue(), 4 + juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight());

			mParent.softKeyMaskDimensions.columnCount = mParent.popupMenu->getTextEditorContents("Number of Physical Soft Key columns").getIntValue();
			mParent.softKeyMaskDimensions.rowCount = mParent.popupMenu->getTextEditorContents("Number of Physical Soft Key rows").getIntValue();
			if (mParent.get_number_of_physical_soft_keys() != mParent.softKeyMaskDimensions.key_count())
			{
				mParent.softKeyMaskDimensions.rowCount = (mParent.get_number_of_physical_soft_keys() / mParent.softKeyMaskDimensions.columnCount);
			}

			mParent.softKeyMaskDimensions.keyWidth = mParent.popupMenu->getTextEditorContents("Soft Key Designator Width").getIntValue();
			mParent.softKeyMaskDimensions.keyHeight = mParent.popupMenu->getTextEditorContents("Soft Key Designator Height").getIntValue();
			JuceManagedWorkingSetCache::set_softkey_mask_dimension_info(mParent.softKeyMaskDimensions);

			mParent.softKeyMaskRenderer.setSize(mParent.softKeyMaskDimensions.total_width(), dataMaskSize.getIntValue());

			mParent.vtNumber = mParent.popupMenu->getTextEditorContents("VT number").getIntValue();
			if (mParent.vtNumber > 32)
			{
				mParent.vtNumber = 32;
			}
			else if (mParent.vtNumber == 0)
			{
				mParent.vtNumber = 1;
			}

			mParent.save_settings();
			mParent.apply_window_size_limits();
			mParent.resized();
			mParent.repaint_data_and_soft_key_mask();
		}
		break;

		case 4: // Log level
		{
			isobus::CANStackLogger::set_log_level(static_cast<isobus::CANStackLogger::LoggingLevel>(mParent.popupMenu->getComboBoxComponent("Logging Level")->getSelectedItemIndex()));
			if (mParent.popupMenu->getComboBoxComponent("Logging Window")->getSelectedItemIndex() == 1)
			{
				mParent.logger.setVisible(true);
				mParent.loggerViewport.setVisible(true);
			}
			else
			{
				mParent.logger.setVisible(false);
				mParent.loggerViewport.setVisible(false);
			}
			mParent.resized(); // The masks fit around the logging window

			ASCIILogFile::set_logging_enabled(1 == mParent.popupMenu->getComboBoxComponent("CAN Traffic Log")->getSelectedItemIndex());
			mParent.saveIopBeforeParse = (mParent.popupMenu->getComboBoxComponent("Save IOP data before parsing")->getSelectedItemIndex() == 1);
			mParent.save_settings();
		}
		break;

		case 5: // ACK button
		{
			auto *ackSettingsWindow = dynamic_cast<AckSettingsWindow *>(mParent.popupMenu.get());
			mParent.alarmAckKeyCode = ackSettingsWindow->alarmAckKeyCode();
			mParent.showAckButton = ackSettingsWindow->shouldShowAckButton();
			mParent.update_ack_button_visibility();
			mParent.save_settings();
		}
		break;

		default:
		{
			// Cancel. Do nothing
		}
		break;
	}
	mParent.exitModalState(result);
	mParent.popupMenu.reset();

	// These dialogs carry text fields, so the caret has to be dealt with explicitly
	ServerMainComponent::release_text_input_focus();
}

ServerMainComponent::HeldButtonData::HeldButtonData(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID, std::uint16_t maskObjectID, std::uint8_t keyCode, bool isSoftKey) :
  isSoftKey(isSoftKey),
  associatedWorkingSet(workingSet),
  timestamp_ms(isobus::SystemTiming::get_timestamp_ms()),
  buttonObjectID(objectID),
  activeMaskObjectID(maskObjectID),
  buttonKeyCode(keyCode)
{
}

bool ServerMainComponent::HeldButtonData::operator==(const HeldButtonData &other) const
{
	return ((other.activeMaskObjectID == activeMaskObjectID) &&
	        (other.associatedWorkingSet == associatedWorkingSet) &&
	        (other.buttonObjectID == buttonObjectID) &&
	        (other.buttonKeyCode == buttonKeyCode));
}

ServerMainComponent::VTVersion ServerMainComponent::get_version_from_setting(std::uint8_t aVersion)
{
	VTVersion retVal = VTVersion::Version2OrOlder;

	switch (aVersion)
	{
		case 3:
		{
			retVal = VTVersion::Version3;
		}
		break;

		case 4:
		{
			retVal = VTVersion::Version4;
		}
		break;

		case 5:
		{
			retVal = VTVersion::Version5;
		}
		break;

		case 6:
		{
			retVal = VTVersion::Version6;
		}
		break;

		default:
			break;
	}
	return retVal;
}

VersionStorage ServerMainComponent::get_version_storage(isobus::NAME clientNAME) const
{
	std::ostringstream nameString;
	nameString << std::hex << std::setfill('0') << std::setw(16) << clientNAME.get_full_name();
	return VersionStorage(std::filesystem::u8path(getAppDataDir()) / ISO_DATA_PATH / nameString.str());
}

bool ServerMainComponent::timeAndDateCallback(isobus::TimeDateInterface::TimeAndDate &timeAndDate)
{
	auto now = std::chrono::system_clock::now();
	auto durationSinceEpoch = now.time_since_epoch();
	auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(durationSinceEpoch).count() % 1000;

	std::time_t t = std::chrono::system_clock::to_time_t(now);
	std::tm localTime = *std::localtime(&t);

	timeAndDate.milliseconds = static_cast<std::uint16_t>((millis / 250) * 250);
	timeAndDate.seconds = static_cast<std::uint8_t>(localTime.tm_sec);
	timeAndDate.minutes = static_cast<std::uint8_t>(localTime.tm_min);
	timeAndDate.hours = static_cast<std::uint8_t>(localTime.tm_hour);
	timeAndDate.quarterDays = static_cast<std::uint8_t>(localTime.tm_hour / 6);
	timeAndDate.day = static_cast<std::uint8_t>(localTime.tm_mday);
	timeAndDate.month = static_cast<std::uint8_t>(localTime.tm_mon + 1);
	timeAndDate.year = static_cast<std::uint16_t>(localTime.tm_year + 1900);

	std::tm utcTime = *std::gmtime(&t);
	timeAndDate.localHourOffset = static_cast<std::int8_t>(localTime.tm_hour - utcTime.tm_hour);
	timeAndDate.localMinuteOffset = static_cast<std::int8_t>(localTime.tm_min - utcTime.tm_min);
	return true;
}

void ServerMainComponent::transferred_object_pool_parse_start(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const
{
	if (!saveIopBeforeParse)
	{
		return;
	}

	auto debugIopSavePath = juce::String(File::getSpecialLocation(File::userApplicationDataDirectory).getFullPathName().toStdString() +
	                                     File::getSeparatorString() +
	                                     "Open-Agriculture" +
	                                     File::getSeparatorString() + "debug.iop")
	                          .toStdString();

	LOG_INFO("[WS]: Saving IOP data to  %s before parsing", debugIopSavePath.c_str());
	std::ofstream fs(debugIopSavePath, std::ios::out | std::ios::binary);
	for (auto i = 0; i < workingSet->get_number_iop_files(); i++)
	{
		fs.write(reinterpret_cast<const char *>(workingSet->get_iop_raw_data(i).data()), static_cast<std::streamsize>(workingSet->get_iop_raw_data(i).size()));
	}
	fs.close();
}

// VT version 6 lets a working set that is not selectable show alarms.
// The working set has to be version 6 too, but the stack doesn't keep the version it reports.
bool ServerMainComponent::can_show_alarm(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const
{
	auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(workingSet->get_working_set_object());

	return (nullptr != workingSetObject) &&
	  is_alarm_mask(get_active_mask(workingSet)) &&
	  (workingSetObject->get_selectable() || (6 <= get_vt_version_byte(get_version())));
}

// Resending the same alarm mask keeps its place in the queue
void ServerMainComponent::record_alarm_activation(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t mask)
{
	if (!is_alarm_mask(workingSet->get_object_by_id(mask)))
	{
		alarmActivationOrder.erase(workingSet);
	}
	else if ((0 == alarmActivationOrder.count(workingSet)) || (mask != alarmActivationOrder.at(workingSet).first))
	{
		alarmActivationOrder[workingSet] = { mask, nextAlarmActivation++ };
	}
}

// The lowest priority value wins, then the earliest activation
std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> ServerMainComponent::get_highest_priority_alarm_working_set() const
{
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> retVal;
	std::shared_ptr<isobus::AlarmMask> highestAlarm;
	std::uint32_t highestAlarmOrder = 0;

	for (const auto &activation : alarmActivationOrder)
	{
		if (can_show_alarm(activation.first) && (0 == rejectedWorkingSets.count(activation.first)))
		{
			auto alarm = std::static_pointer_cast<isobus::AlarmMask>(get_active_mask(activation.first));

			if ((nullptr == highestAlarm) ||
			    (alarm->get_mask_priority() < highestAlarm->get_mask_priority()) ||
			    ((alarm->get_mask_priority() == highestAlarm->get_mask_priority()) && (activation.second.second < highestAlarmOrder)))
			{
				retVal = activation.first;
				highestAlarm = alarm;
				highestAlarmOrder = activation.second.second;
			}
		}
	}
	return retVal;
}

void ServerMainComponent::show_highest_priority_alarm()
{
	const auto highestAlarmWorkingSet = get_highest_priority_alarm_working_set();

	if ((nullptr != highestAlarmWorkingSet) && (highestAlarmWorkingSet != activeWorkingSet))
	{
		select_working_set(highestAlarmWorkingSet);
	}
}

void ServerMainComponent::clear_active_working_set()
{
	const auto workingSet = activeWorkingSet;
	const auto hiddenMask = workingSet->get_object_by_id(activeWorkingSetDataMaskObjectID);

	// Cleared first, because a macro can select a working set again
	activeWorkingSet = nullptr;
	activeWorkingSetMasterAddress = isobus::NULL_CAN_ADDRESS;
	activeWorkingSetDataMaskObjectID = isobus::NULL_OBJECT_ID;
	activeWorkingSetSoftkeyMaskObjectID = isobus::NULL_OBJECT_ID;
	dataMaskRenderer.on_change_active_mask(nullptr);
	softKeyMaskRenderer.on_change_active_mask(nullptr);
	workingSetSelector.repaint();
	update_ack_button_visibility();
	process_macro(hiddenMask, isobus::EventID::OnHide, isobus::VirtualTerminalObjectType::AlarmMask, workingSet);
	process_macro(workingSet->get_working_set_object(), isobus::EventID::OnDeactivate, isobus::VirtualTerminalObjectType::WorkingSet, workingSet);

	if (send_status_message())
	{
		statusMessageTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
	}
	else
	{
		statusMessageTimestamp_ms = 0;
	}
	update_alarm_sound();
}

void ServerMainComponent::update_alarm_sound()
{
	const auto displayedMask = ((nullptr != activeWorkingSet) && (0 == rejectedWorkingSets.count(activeWorkingSet))) ? activeWorkingSet->get_object_by_id(activeWorkingSetDataMaskObjectID) : nullptr;
	const auto displayedAlarmMask = is_alarm_mask(displayedMask) ? displayedMask : nullptr;

	if (displayedAlarmMask != soundedAlarmMask)
	{
		soundedAlarmMask = displayedAlarmMask;

		if (restoreOnAlarm && (nullptr != soundedAlarmMask))
		{
			expand_window();
		}
		alarmTransport.setSource(nullptr);
		alarmSoundSource.reset();

		const void *clip = nullptr;
		std::size_t clipSize = 0;

		if (nullptr != soundedAlarmMask)
		{
			switch (std::static_pointer_cast<isobus::AlarmMask>(soundedAlarmMask)->get_signal_priority())
			{
				case isobus::AlarmMask::AcousticSignal::Highest:
				{
					clip = AlarmMaskAudio::alarmMaskHigh_mp3;
					clipSize = AlarmMaskAudio::alarmMaskHigh_mp3Size;
				}
				break;

				case isobus::AlarmMask::AcousticSignal::Medium:
				{
					clip = AlarmMaskAudio::alarmMaskMedium_mp3;
					clipSize = AlarmMaskAudio::alarmMaskMedium_mp3Size;
				}
				break;

				case isobus::AlarmMask::AcousticSignal::Lowest:
				{
					clip = AlarmMaskAudio::alarmMaskLow_mp3;
					clipSize = AlarmMaskAudio::alarmMaskLow_mp3Size;
				}
				break;

				case isobus::AlarmMask::AcousticSignal::None:
				default:
					break;
			}
		}

		if (nullptr != clip)
		{
			auto reader = alarmFormatManager.createReaderFor(std::make_unique<MemoryInputStream>(clip, clipSize, false));

			if (nullptr != reader)
			{
				const double clipSampleRate = reader->sampleRate;
				alarmSoundSource = std::make_unique<AudioFormatReaderSource>(reader, true);
				alarmTransport.setSource(alarmSoundSource.get(), 0, nullptr, clipSampleRate);
				alarmTransport.start();
			}
		}
	}
}

void ServerMainComponent::on_change_active_mask_callback(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t, std::uint16_t newMask)
{
	// Deferred until the command's macros have run, as On Change Active Mask can change the mask again
	juce::MessageManager::callAsync([safeThis = juce::Component::SafePointer<ServerMainComponent>(this), affectedWorkingSet, newMask]() {
		if (nullptr != safeThis)
		{
			safeThis->change_active_mask(affectedWorkingSet, newMask);
		}
	});
}

// The VT server runs the macros of a Change Active Mask command itself: On Change Active Mask of the Working Set,
// and On Hide/On Show of the old and new mask and their Soft Key Masks. This only updates the display.
void ServerMainComponent::change_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t newMask)
{
	// A deferred call can arrive after the working set shut down or deleted its pool
	if ((isobus::VirtualTerminalServerManagedWorkingSet::ObjectPoolProcessingThreadState::Joined != affectedWorkingSet->get_object_pool_processing_state()) ||
	    (nullptr == affectedWorkingSet->get_working_set_object()) ||
	    (managedWorkingSetList.end() == std::find(managedWorkingSetList.begin(), managedWorkingSetList.end(), affectedWorkingSet)))
	{
		return;
	}

	auto newActiveMask = affectedWorkingSet->get_object_by_id(newMask);
	record_alarm_activation(affectedWorkingSet, newMask);

	const auto highestAlarmWorkingSet = get_highest_priority_alarm_working_set();
	bool showNewMask = (affectedWorkingSet == activeWorkingSet);
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSetToSelect;

	if (affectedWorkingSet != activeWorkingSet)
	{
		workingSetToSelect = (highestAlarmWorkingSet == affectedWorkingSet) ? affectedWorkingSet : nullptr;
	}
	else
	{
		const bool wasShowingAlarm = is_alarm_mask(activeWorkingSet->get_object_by_id(activeWorkingSetDataMaskObjectID));

		if ((wasShowingAlarm || is_alarm_mask(newActiveMask)) && (nullptr != highestAlarmWorkingSet) && (highestAlarmWorkingSet != activeWorkingSet))
		{
			workingSetToSelect = highestAlarmWorkingSet;
			showNewMask = false;
		}
		else if (wasShowingAlarm && !is_alarm_mask(newActiveMask) && (lastDataMaskWorkingSet != activeWorkingSet))
		{
			workingSetToSelect = lastDataMaskWorkingSet;
			showNewMask = false;
		}
	}

	if (!showNewMask)
	{
		// A macro that changed the mask again was handled by its own callback
		if (newMask == std::static_pointer_cast<isobus::WorkingSet>(affectedWorkingSet->get_working_set_object())->get_active_mask())
		{
			if (nullptr != workingSetToSelect)
			{
				select_working_set(workingSetToSelect);
				show_highest_priority_alarm();
			}
			else if (affectedWorkingSet == activeWorkingSet)
			{
				clear_active_working_set();
			}
		}
	}
	else
	{
		// Each queued change counts, even when a later one has already put the old mask back
		const bool maskReplaced = (newMask != activeWorkingSetDataMaskObjectID);
		dataMaskRenderer.on_change_active_mask(activeWorkingSet, maskReplaced);
		softKeyMaskRenderer.on_change_active_mask(activeWorkingSet, maskReplaced);

		if (maskReplaced)
		{
			activeWorkingSetDataMaskObjectID = newMask;

			if (send_status_message())
			{
				statusMessageTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
			}
			else
			{
				statusMessageTimestamp_ms = 0;
			}
		}

		update_ack_button_visibility();
		update_alarm_sound();

		if (nullptr != newActiveMask)
		{
			if (isobus::VirtualTerminalObjectType::AlarmMask == newActiveMask->get_object_type())
			{
				auto alarmMask = std::static_pointer_cast<isobus::AlarmMask>(newActiveMask);
				activeWorkingSetSoftkeyMaskObjectID = alarmMask->get_soft_key_mask();
			}
			else if (isobus::VirtualTerminalObjectType::DataMask == newActiveMask->get_object_type())
			{
				auto dataMask = std::static_pointer_cast<isobus::DataMask>(newActiveMask);
				activeWorkingSetSoftkeyMaskObjectID = dataMask->get_soft_key_mask();
				lastDataMaskWorkingSet = activeWorkingSet;
			}
		}
	}
}

void ServerMainComponent::on_change_active_softkey_mask_callback(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t mask, std::uint16_t newSoftKeyMask)
{
	// Deferred like the mask changes, so both reach the display in command order
	juce::Component::SafePointer<ServerMainComponent> safeThis(this);

	juce::MessageManager::callAsync([safeThis, affectedWorkingSet, mask, newSoftKeyMask]() {
		if (nullptr != safeThis)
		{
			safeThis->change_active_softkey_mask(affectedWorkingSet, mask, newSoftKeyMask);
		}
	});
}

void ServerMainComponent::change_active_softkey_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t mask, std::uint16_t newSoftKeyMask)
{
	if ((nullptr == affectedWorkingSet) || (affectedWorkingSet != activeWorkingSet))
	{
		return;
	}

	// A mask that is not on screen shows its new soft keys when it becomes active
	auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(affectedWorkingSet->get_working_set_object());

	if ((nullptr == workingSetObject) || (mask != workingSetObject->get_active_mask()))
	{
		return;
	}

	const bool maskReplaced = (newSoftKeyMask != activeWorkingSetSoftkeyMaskObjectID);
	activeWorkingSetSoftkeyMaskObjectID = newSoftKeyMask;
	softKeyMaskRenderer.on_change_active_mask(affectedWorkingSet, maskReplaced);

	if (send_status_message())
	{
		statusMessageTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
	}
	else
	{
		statusMessageTimestamp_ms = 0;
	}
}

void ServerMainComponent::object_pool_parse_finished(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool success)
{
	managedWorkingSetIopLoadStateMap.erase(workingSet);
	workingSetSelector.update_drawn_working_sets(managedWorkingSetList);

	if (success)
	{
		rejectedWorkingSets.erase(workingSet);

		std::ostringstream nameString;
		nameString << std::hex << std::setfill('0') << std::setw(16) << workingSet->get_control_function()->get_NAME().get_full_name();
		loadedNames.insert(nameString.str());

		// A new pool is a new activation, and Load Version changes the mask without a callback
		alarmActivationOrder.erase(workingSet);
		const auto activeMaskID = std::static_pointer_cast<isobus::WorkingSet>(workingSet->get_working_set_object())->get_active_mask();
		record_alarm_activation(workingSet, activeMaskID);

		// The drawn masks still hold the old pool's objects, and the new pool can set a different active mask
		if (workingSet == activeWorkingSet)
		{
			if (activeMaskID != activeWorkingSetDataMaskObjectID)
			{
				change_active_mask(workingSet, activeMaskID);
			}
			else
			{
				dataMaskRenderer.close_replaced_input_dialog(workingSet);
				activeWorkingSetSoftkeyMaskObjectID = get_soft_key_mask(workingSet->get_object_by_id(activeMaskID));
				repaint_data_and_soft_key_mask();
				update_ack_button_visibility();
			}
		}
	}
	else
	{
		rejectedWorkingSets.insert(workingSet);
	}
	show_highest_priority_alarm();
	update_alarm_sound();
}

void ServerMainComponent::select_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	auto position = std::find(managedWorkingSetList.begin(), managedWorkingSetList.end(), workingSet);
	change_selected_working_set(static_cast<std::uint8_t>(std::distance(managedWorkingSetList.begin(), position)));
}

void ServerMainComponent::object_pool_deleted(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	stop_presenting_working_set(workingSet);
}

std::uint16_t ServerMainComponent::abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	return dataMaskRenderer.abort_input(workingSet);
}

void ServerMainComponent::handle_unexpected_working_set_shutdown(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, UnexpectedShutdownReason)
{
	stop_presenting_working_set(workingSet);
}

void ServerMainComponent::stop_presenting_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	rejectedWorkingSets.erase(workingSet);
	alarmActivationOrder.erase(workingSet);
	if (lastDataMaskWorkingSet == workingSet)
	{
		lastDataMaskWorkingSet.reset();
	}
	auto removedButtons = std::stable_partition(heldButtons.begin(), heldButtons.end(), [&workingSet](const HeldButtonData &button) { return workingSet != button.associatedWorkingSet; });
	std::for_each(removedButtons, heldButtons.end(), [this](const HeldButtonData &button) { send_held_button_activation(button, KeyActivationCode::ButtonUnlatchedOrReleased); });
	heldButtons.erase(removedButtons, heldButtons.end());
	if (pointingWorkingSet == workingSet)
	{
		pointingWorkingSet.reset();
		pointingMask.reset();
	}
	dataMaskRenderer.on_working_set_disconnect(workingSet);
	softKeyMaskRenderer.on_working_set_disconnect(workingSet);

	// The stack already cleared activeWorkingSet if this one was active
	show_highest_priority_alarm();

	for (std::size_t i = 0; (nullptr == activeWorkingSet) && (i < managedWorkingSetList.size()); i++)
	{
		const auto &nextWorkingSet = managedWorkingSetList.at(i);

		if ((isobus::VirtualTerminalServerManagedWorkingSet::ObjectPoolProcessingThreadState::Joined == nextWorkingSet->get_object_pool_processing_state()) &&
		    (0 == rejectedWorkingSets.count(nextWorkingSet)))
		{
			change_selected_working_set(static_cast<std::uint8_t>(i));
		}
	}
	workingSetSelector.update_drawn_working_sets(managedWorkingSetList);
	update_ack_button_visibility();
	update_alarm_sound();
}

void ServerMainComponent::repaint_data_and_soft_key_mask()
{
	dataMaskRenderer.on_change_active_mask(activeWorkingSet);
	softKeyMaskRenderer.on_change_active_mask(activeWorkingSet);
	workingSetSelector.redraw();
}

bool ServerMainComponent::is_active_alarm_mask() const
{
	for (const auto &ws : managedWorkingSetList)
	{
		if ((nullptr != ws->get_control_function()) &&
		    (activeWorkingSetMasterAddress == ws->get_control_function()->get_address()))
		{
			auto activeMask = ws->get_object_by_id(activeWorkingSetDataMaskObjectID);
			return (nullptr != activeMask) && (isobus::VirtualTerminalObjectType::AlarmMask == activeMask->get_object_type());
		}
	}

	return false;
}

void ServerMainComponent::update_ack_button_visibility()
{
	workingSetSelector.set_ack_button_visible(showAckButton && is_active_alarm_mask());
}

void ServerMainComponent::stop_can_interface()
{
	isobus::CANStackLogger::info("Stopping CAN interface");

#ifdef JUCE_WINDOWS
	auto canDriver0 = isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0);
	auto canDriver1 = isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(1);
	auto canDriver2 = isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(2);
	auto canDriver3 = isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(3);
#else
	auto canDriver = isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0);
#endif

	isobus::CANHardwareInterface::stop();

	// Since "Stop" clears all frame handlers, we need to re-add the ones we saved
#ifdef JUCE_WINDOWS
	isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, canDriver0);
	isobus::CANHardwareInterface::assign_can_channel_frame_handler(1, canDriver1);
	isobus::CANHardwareInterface::assign_can_channel_frame_handler(2, canDriver2);
	isobus::CANHardwareInterface::assign_can_channel_frame_handler(3, canDriver3);
#else
	isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, canDriver);
#endif

	dataMaskRenderer.set_has_started(false);
	hasStartBeenCalled = false;
}

void ServerMainComponent::stop_can_interface_with_alert(const String &title)
{
	std::string reason;
	auto canDriver = isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0);

	if (nullptr != canDriver)
	{
		reason = canDriver->get_last_error();
	}

	stop_can_interface();
	isobus::CANStackLogger::error(reason.empty() ? title.toStdString() : title.toStdString() + ": " + reason);
	AlertWindow::showAsync(MessageBoxOptions()
	                         .withIconType(MessageBoxIconType::WarningIcon)
	                         .withTitle(TRANS(title))
	                         .withMessage(reason.empty() ? TRANS("Check the CAN hardware in the Configure menu, then press Start.") : String(reason))
	                         .withButton(TRANS("OK"), 1),
	                       nullptr);
}

void ServerMainComponent::start_can_interface()
{
	isobus::CANStackLogger::info("Starting CAN interface");

	// CANHardwareInterface::stop() removes every listener, so they are added again on each start
	isobus::CANHardwareInterface::get_periodic_update_event_dispatcher().add_listener([this]() {
		diagnosticProtocol->update();
	});
	canLog.register_can_listeners();

	bool started = isobus::CANHardwareInterface::start();
	dataMaskRenderer.set_has_started(true);
	hasStartBeenCalled = true;

	if (!started)
	{
		stop_can_interface_with_alert(NEEDS_TRANS("Could not start the CAN interface"));
	}
}

void ServerMainComponent::configure_diagnostic_protocol()
{
	using ECUIdentificationFields = isobus::DiagnosticProtocol::ECUIdentificationFields;
	using Functionalities = isobus::ControlFunctionFunctionalities::Functionalities;

	diagnosticProtocol->set_product_identification_code(ecuSerialNumber.toStdString()); // Unique together with the brand, see ISO 11783-12 A.14
	diagnosticProtocol->set_product_identification_brand("Open-Agriculture");
	diagnosticProtocol->set_product_identification_model("AgIsoVirtualTerminal");
	diagnosticProtocol->set_software_id_field(0, AgISOVirtualTerminalApplication::getApplicationBuildInfo());
#ifdef AGISOSTACK_VERSION
	diagnosticProtocol->set_software_id_field(1, "AgIsoStack++ " AGISOSTACK_VERSION);
#endif
	diagnosticProtocol->set_ecu_id_field(ECUIdentificationFields::PartNumber, ecuPartNumber.toStdString());
	diagnosticProtocol->set_ecu_id_field(ECUIdentificationFields::SerialNumber, ecuSerialNumber.toStdString());
	diagnosticProtocol->set_ecu_id_field(ECUIdentificationFields::Location, "Cab");
	diagnosticProtocol->set_ecu_id_field(ECUIdentificationFields::Type, "Virtual Terminal");
	diagnosticProtocol->set_ecu_id_field(ECUIdentificationFields::ManufacturerName, "Open-Agriculture");
	diagnosticProtocol->set_ecu_id_field(ECUIdentificationFields::HardwareID, ecuHardwareId.toStdString());

	// UT 1 is VT version 2, UT 2 is VT version 3 to 5, UT 3 is VT version 6
	std::uint8_t generation = 2;
	if (VTVersion::Version2OrOlder == versionToReport)
	{
		generation = 1;
	}
	else if (VTVersion::Version6 == versionToReport)
	{
		generation = 3;
	}

	auto &functionalities = diagnosticProtocol->ControlFunctionFunctionalitiesMessageInterface;
	functionalities.set_functionality_is_supported(Functionalities::UniversalTerminalServer, generation, true);
	functionalities.set_minimum_control_function_option_state(isobus::ControlFunctionFunctionalities::MinimumControlFunctionOptions::SupportOfHeartbeatProducer, true);
}

void ServerMainComponent::check_load_settings(std::shared_ptr<ValueTree> settings)
{
	int index = 0;
	auto child = settings->getChild(index);

	while (child.isValid())
	{
		if (Identifier("LanguageCommand") == child.getType())
		{
			if (!child.getProperty("AreaUnits").isVoid())
			{
				languageCommandInterface.set_commanded_area_units(static_cast<isobus::LanguageCommandInterface::AreaUnits>(int(child.getProperty("AreaUnits"))));
			}
			if (!child.getProperty("DateFormat").isVoid())
			{
				languageCommandInterface.set_commanded_date_format(static_cast<isobus::LanguageCommandInterface::DateFormats>(int(child.getProperty("DateFormat"))));
			}
			if (!child.getProperty("DecimalSymbol").isVoid())
			{
				languageCommandInterface.set_commanded_decimal_symbol(static_cast<isobus::LanguageCommandInterface::DecimalSymbols>(int(child.getProperty("DecimalSymbol"))));
			}
			if (!child.getProperty("DistanceUnits").isVoid())
			{
				languageCommandInterface.set_commanded_distance_units(static_cast<isobus::LanguageCommandInterface::DistanceUnits>(int(child.getProperty("DistanceUnits"))));
			}
			if (!child.getProperty("ForceUnits").isVoid())
			{
				languageCommandInterface.set_commanded_force_units(static_cast<isobus::LanguageCommandInterface::ForceUnits>(int(child.getProperty("ForceUnits"))));
			}
			if (!child.getProperty("UnitSystem").isVoid())
			{
				languageCommandInterface.set_commanded_generic_units(static_cast<isobus::LanguageCommandInterface::UnitSystem>(int(child.getProperty("UnitSystem"))));
			}
			if (!child.getProperty("MassUnits").isVoid())
			{
				languageCommandInterface.set_commanded_mass_units(static_cast<isobus::LanguageCommandInterface::MassUnits>(int(child.getProperty("MassUnits"))));
			}
			if (!child.getProperty("PressureUnits").isVoid())
			{
				languageCommandInterface.set_commanded_pressure_units(static_cast<isobus::LanguageCommandInterface::PressureUnits>(int(child.getProperty("PressureUnits"))));
			}
			if (!child.getProperty("TemperatureUnits").isVoid())
			{
				languageCommandInterface.set_commanded_temperature_units(static_cast<isobus::LanguageCommandInterface::TemperatureUnits>(int(child.getProperty("TemperatureUnits"))));
			}
			if (!child.getProperty("TimeFormat").isVoid())
			{
				languageCommandInterface.set_commanded_time_format(static_cast<isobus::LanguageCommandInterface::TimeFormats>(int(child.getProperty("TimeFormat"))));
			}
			if (!child.getProperty("VolumeUnits").isVoid())
			{
				languageCommandInterface.set_commanded_volume_units(static_cast<isobus::LanguageCommandInterface::VolumeUnits>(int(child.getProperty("VolumeUnits"))));
			}
			if (!child.getProperty("CountryCode").isVoid())
			{
				languageCommandInterface.set_country_code(String(child.getProperty("CountryCode").toString()).toStdString());
			}
			if (!child.getProperty("LanguageCode").isVoid())
			{
				languageCommandInterface.set_language_code(String(child.getProperty("LanguageCode").toString()).toStdString());
			}
		}
		else if (Identifier("Identification") == child.getType())
		{
			// "*" and "#" are delimiters in the ISO 11783-12 messages
			if (!child.getProperty("PartNumber").isVoid())
			{
				ecuPartNumber = child.getProperty("PartNumber").toString().removeCharacters("*#");
			}
			if (!child.getProperty("SerialNumber").isVoid())
			{
				ecuSerialNumber = child.getProperty("SerialNumber").toString().removeCharacters("*#");
			}
			if (!child.getProperty("HardwareID").isVoid())
			{
				ecuHardwareId = child.getProperty("HardwareID").toString().removeCharacters("*#");
			}
		}
		else if (Identifier("Compatibility") == child.getType())
		{
			if (!child.getProperty("Version").isVoid())
			{
				versionToReport = get_version_from_setting(static_cast<std::uint8_t>(static_cast<int>(child.getProperty("Version"))));
			}
		}
		else if (Identifier("Hardware") == child.getType())
		{
			if (!child.getProperty("SoftKeyDesignatorWidth").isVoid())
			{
				softKeyMaskDimensions.keyWidth = static_cast<std::uint16_t>(static_cast<int>(child.getProperty("SoftKeyDesignatorWidth")));
			}
			if (!child.getProperty("SoftKeyDesignatorHeight").isVoid())
			{
				softKeyMaskDimensions.keyHeight = static_cast<std::uint16_t>(static_cast<int>(child.getProperty("SoftKeyDesignatorHeight")));
			}
			if (!child.getProperty("SoftkeyColumnCount").isVoid())
			{
				softKeyMaskDimensions.columnCount = static_cast<std::uint16_t>(static_cast<int>(child.getProperty("SoftkeyColumnCount")));
			}
			if (!child.getProperty("SoftkeyRowCount").isVoid())
			{
				softKeyMaskDimensions.rowCount = static_cast<std::uint16_t>(static_cast<int>(child.getProperty("SoftkeyRowCount")));
			}
			if (!child.getProperty("DataMaskRenderAreaSize").isVoid())
			{
				dataMaskRenderer.setSize(static_cast<std::uint16_t>(static_cast<int>(child.getProperty("DataMaskRenderAreaSize"))), static_cast<std::uint16_t>(static_cast<int>(child.getProperty("DataMaskRenderAreaSize"))));
				softKeyMaskRenderer.setSize(softKeyMaskDimensions.total_width(),
				                            static_cast<int>(child.getProperty("DataMaskRenderAreaSize")));
			}
#ifdef JUCE_WINDOWS
			if (!child.getProperty("TouCANSerial").isVoid())
			{
				std::static_pointer_cast<isobus::TouCANPlugin>(parentCANDrivers.at(2))->reconfigure(0, static_cast<std::uint32_t>(static_cast<int>(child.getProperty("TouCANSerial"))));
			}

			if (!child.getProperty("CANDriver").isVoid())
			{
				auto index = static_cast<std::uint32_t>(static_cast<int>(child.getProperty("CANDriver")));

				if (index < parentCANDrivers.size())
				{
					isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, parentCANDrivers.at(index));
					isobus::CANStackLogger::debug("CAN Driver selection loaded from config file.");
				}
			}
#elif JUCE_LINUX
			if (!child.getProperty("SocketCANInterface").isVoid())
			{
				std::static_pointer_cast<isobus::SocketCANInterface>(parentCANDrivers.at(0))->set_name(static_cast<String>(child.getProperty("SocketCANInterface")).toStdString());
				isobus::CANStackLogger::info("Using Socket CAN interface name of: " + std::static_pointer_cast<isobus::SocketCANInterface>(parentCANDrivers.at(0))->get_device_name());
			}
			else
			{
				std::static_pointer_cast<isobus::SocketCANInterface>(parentCANDrivers.at(0))->set_name("can0");
				isobus::CANStackLogger::warn("Socket CAN interface name not yet configured. Using default of \"can0\"");
			}
#endif
			softKeyMaskRenderer.setTopLeftPosition(100 + dataMaskRenderer.getWidth(), 4 + juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight());
			JuceManagedWorkingSetCache::set_softkey_mask_dimension_info(softKeyMaskDimensions);
		}
		else if (Identifier("Logging") == child.getType())
		{
			if ((!child.getProperty("Level").isVoid()) && (static_cast<int>(child.getProperty("Level")) <= static_cast<int>(isobus::CANStackLogger::LoggingLevel::Critical)))
			{
				isobus::CANStackLogger::set_log_level(static_cast<isobus::CANStackLogger::LoggingLevel>(static_cast<int>(child.getProperty("Level"))));
			}
			if (!child.getProperty("Shown").isVoid())
			{
				auto shown = static_cast<int>(child.getProperty("Shown"));

				logger.setVisible(shown);
				loggerViewport.setVisible(shown);
			}
			else
			{
				logger.setVisible(false);
				loggerViewport.setVisible(false);
			}

			// Off unless the settings say otherwise, because logging every frame is expensive
			ASCIILogFile::set_logging_enabled((!child.getProperty("LogCANTraffic").isVoid()) &&
			                                  (0 != static_cast<int>(child.getProperty("LogCANTraffic"))));

			if (!child.getProperty("SaveIopBeforeParse").isVoid())
			{
				saveIopBeforeParse = static_cast<int>(child.getProperty("SaveIopBeforeParse")) != 0;
			}
			else
			{
				saveIopBeforeParse = false;
			}
		}
		else if (Identifier("Window") == child.getType())
		{
			// The window does not exist yet at this point, so this is applied by the timer
			savedWindowState = child.getProperty("State").toString();
		}
		else if (Identifier("Control") == child.getType())
		{
			if (!child.getProperty("AutoStart").isVoid())
			{
				autostart = static_cast<bool>(static_cast<int>(child.getProperty("AutoStart")));
			}

			if (!child.getProperty("AlarmAckKey").isVoid())
			{
				alarmAckKeyCode = static_cast<int>(child.getProperty("AlarmAckKey"));
			}

			if (!child.getProperty("ShowAckButton").isVoid())
			{
				showAckButton = static_cast<int>(child.getProperty("ShowAckButton")) != 0;
			}

			if (!child.getProperty("CheckForUpdates").isVoid())
			{
				checkForUpdatesOnStartup = static_cast<bool>(static_cast<int>(child.getProperty("CheckForUpdates")));
			}

			if (!child.getProperty("LastUpdateCheck").isVoid())
			{
				lastUpdateCheck = static_cast<juce::int64>(child.getProperty("LastUpdateCheck"));
			}

			if (!child.getProperty("SkippedUpdateVersion").isVoid())
			{
				skippedUpdateVersion = child.getProperty("SkippedUpdateVersion").toString();
			}

			if (!child.getProperty("AlwaysOnTop").isVoid())
			{
				// The window does not exist yet at this point, so this is applied by the timer
				alwaysOnTop = static_cast<bool>(static_cast<int>(child.getProperty("AlwaysOnTop")));
			}

			if (!child.getProperty("FitMasksToWindow").isVoid())
			{
				fitMasksToWindow = static_cast<bool>(static_cast<int>(child.getProperty("FitMasksToWindow")));
			}

			if (!child.getProperty("ScalePoolsToDataMask").isVoid())
			{
				scalePoolsToDataMask = static_cast<bool>(static_cast<int>(child.getProperty("ScalePoolsToDataMask")));
			}

			if (!child.getProperty("RestoreOnAlarm").isVoid())
			{
				restoreOnAlarm = static_cast<bool>(static_cast<int>(child.getProperty("RestoreOnAlarm")));
			}

			if ((!child.getProperty("CollapsedButtonX").isVoid()) && (!child.getProperty("CollapsedButtonY").isVoid()))
			{
				collapsedButtonPosition = juce::Point<int>(static_cast<int>(child.getProperty("CollapsedButtonX")), static_cast<int>(child.getProperty("CollapsedButtonY")));
			}
		}
		index++;
		child = settings->getChild(index);
	}

	update_ack_button_visibility();

	if (!autostart)
	{
		isobus::CANStackLogger::info("AutoStart is disabled. Waiting for user to start the CAN hardware interface.");
	}
}

void ServerMainComponent::check_for_update(bool reportWhenUpToDate)
{
	auto checkStarted = updateChecker.start([safeThis = Component::SafePointer<ServerMainComponent>(this), reportWhenUpToDate](const UpdateChecker::Result &result) {
		if (nullptr != safeThis.getComponent())
		{
			safeThis->on_update_check_complete(result, reportWhenUpToDate);
		}
	});

	if (checkStarted)
	{
		mCommandManager.commandStatusChanged();
	}
	else if (updateChecker.is_check_in_progress())
	{
		isobus::CANStackLogger::info("An update check is already in progress.");
	}
	else
	{
		isobus::CANStackLogger::warn("Could not start a background thread to check for updates.");

		if (reportWhenUpToDate)
		{
			AlertWindow::showAsync(MessageBoxOptions()
			                         .withIconType(MessageBoxIconType::WarningIcon)
			                         .withTitle(TRANS("Update Check Failed"))
			                         .withMessage(TRANS("Could not start the update check."))
			                         .withButton(TRANS("OK"), 1),
			                       nullptr);
		}
	}
}

void ServerMainComponent::on_update_check_complete(const UpdateChecker::Result &result, bool reportWhenUpToDate)
{
	mCommandManager.commandStatusChanged();
	const bool updateIsSkipped = result.updateAvailable && (skippedUpdateVersion == result.latestVersion);

	if (result.checkSucceeded && (!result.updateAvailable || updateIsSkipped))
	{
		lastUpdateCheck = Time::getCurrentTime().toMilliseconds();
		save_settings();
	}

	if (result.updateAvailable)
	{
		isobus::CANStackLogger::info("Version " + result.latestVersion.toStdString() + " of this application is available at " + result.releaseUrl.toStdString());

		// On startup we stay quiet about a version the user chose to skip. A manual check still
		// shows the dialog with the box ticked, so they can un-skip it from there.
		if (updateIsSkipped && !reportWhenUpToDate)
		{
			return;
		}

		auto skipToggle = std::make_shared<IndentedToggleButton>();
		skipToggle->toggle.setButtonText(TRANS("Don't notify me about version {version} again").replace("{version}", result.latestVersion));
		skipToggle->setSize(360, 24);
		skipToggle->toggle.setToggleState(updateIsSkipped, NotificationType::dontSendNotification);

		auto *updateBox = new AlertWindow(TRANS("Update Available"),
		                                  TRANS("Version {latest} is available. You are running {current}.").replace("{latest}", result.latestVersion).replace("{current}", ProjectInfo::versionString),
		                                  MessageBoxIconType::InfoIcon);
		updateBox->addCustomComponent(skipToggle.get());
		updateBox->addButton(TRANS("Download"), 1, KeyPress(KeyPress::returnKey));
		updateBox->addButton(TRANS("Not Now"), 0, KeyPress(KeyPress::escapeKey));
		updateBox->enterModalState(true,
		                           ModalCallbackFunction::create([safeThis = Component::SafePointer<ServerMainComponent>(this), latestVersion = result.latestVersion, releaseUrl = result.releaseUrl, skipToggle](int choice) {
			                           if (nullptr != safeThis.getComponent())
			                           {
				                           const String newSkippedVersion = skipToggle->toggle.getToggleState() ? latestVersion : String();

				                           if (newSkippedVersion != safeThis->skippedUpdateVersion)
				                           {
					                           safeThis->skippedUpdateVersion = newSkippedVersion;
					                           safeThis->lastUpdateCheck = 0;
					                           safeThis->save_settings();
				                           }
			                           }

			                           if (1 == choice)
			                           {
				                           URL(releaseUrl).launchInDefaultBrowser();
			                           }
		                           }),
		                           true);
	}
	else if (result.checkSucceeded)
	{
		isobus::CANStackLogger::info("This application is up to date.");

		if (reportWhenUpToDate)
		{
			AlertWindow::showAsync(MessageBoxOptions()
			                         .withIconType(MessageBoxIconType::InfoIcon)
			                         .withTitle(TRANS("No Updates Available"))
			                         .withMessage(TRANS("You are running the latest version, {current}.").replace("{current}", ProjectInfo::versionString))
			                         .withButton(TRANS("OK"), 1),
			                       nullptr);
		}
	}
	else
	{
		auto failureMessage = std::string("Could not check GitHub for a newer version of this application.");

		if (0 != result.statusCode)
		{
			failureMessage += " HTTP status code: " + std::to_string(result.statusCode) + ".";
		}

		isobus::CANStackLogger::warn(failureMessage);

		if (reportWhenUpToDate)
		{
			AlertWindow::showAsync(MessageBoxOptions()
			                         .withIconType(MessageBoxIconType::WarningIcon)
			                         .withTitle(TRANS("Update Check Failed"))
			                         .withMessage(TRANS("Could not reach GitHub to check for a newer version."))
			                         .withButton(TRANS("OK"), 1),
			                       nullptr);
		}
	}
}

void ServerMainComponent::save_settings()
{
	File dataDirectory(getAppDataDir());
	bool lCanSaveSettings = false;

	if (dataDirectory.exists() && dataDirectory.isDirectory())
	{
		lCanSaveSettings = true;
	}
	else
	{
		auto result = dataDirectory.createDirectory();
		lCanSaveSettings = result.wasOk();
	}

	if (lCanSaveSettings)
	{
		String lFilePath = (getAppDataDir() + File::getSeparatorString() + "vt_settings.xml");
		File settingsFile = File(lFilePath);
		ValueTree settings("Settings");
		ValueTree languageCommandSettings("LanguageCommand");
		ValueTree compatibilitySettings("Compatibility");
		ValueTree hardwareSettings("Hardware");
		ValueTree loggingSettings("Logging");
		ValueTree controlSettings("Control");
		ValueTree identificationSettings("Identification");

		std::uint32_t hardwareDriverIndex = 0xFFFFFFFF;

		for (std::uint32_t i = 0; i < parentCANDrivers.size(); i++)
		{
			if (parentCANDrivers.at(i) == isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0))
			{
				hardwareDriverIndex = i;
				break;
			}
		}

		languageCommandSettings.setProperty("AreaUnits", static_cast<int>(languageCommandInterface.get_commanded_area_units()), nullptr);
		languageCommandSettings.setProperty("DateFormat", static_cast<int>(languageCommandInterface.get_commanded_date_format()), nullptr);
		languageCommandSettings.setProperty("DecimalSymbol", static_cast<int>(languageCommandInterface.get_commanded_decimal_symbol()), nullptr);
		languageCommandSettings.setProperty("DistanceUnits", static_cast<int>(languageCommandInterface.get_commanded_distance_units()), nullptr);
		languageCommandSettings.setProperty("ForceUnits", static_cast<int>(languageCommandInterface.get_commanded_force_units()), nullptr);
		languageCommandSettings.setProperty("UnitSystem", static_cast<int>(languageCommandInterface.get_commanded_generic_units()), nullptr);
		languageCommandSettings.setProperty("MassUnits", static_cast<int>(languageCommandInterface.get_commanded_mass_units()), nullptr);
		languageCommandSettings.setProperty("PressureUnits", static_cast<int>(languageCommandInterface.get_commanded_pressure_units()), nullptr);
		languageCommandSettings.setProperty("TemperatureUnits", static_cast<int>(languageCommandInterface.get_commanded_temperature_units()), nullptr);
		languageCommandSettings.setProperty("TimeFormat", static_cast<int>(languageCommandInterface.get_commanded_time_format()), nullptr);
		languageCommandSettings.setProperty("VolumeUnits", static_cast<int>(languageCommandInterface.get_commanded_volume_units()), nullptr);
		languageCommandSettings.setProperty("CountryCode", String(languageCommandInterface.get_country_code()), nullptr);
		languageCommandSettings.setProperty("LanguageCode", String(languageCommandInterface.get_language_code()), nullptr);
		compatibilitySettings.setProperty("Version", get_vt_version_byte(versionToReport), nullptr);
		hardwareSettings.setProperty("DataMaskRenderAreaSize", dataMaskRenderer.getWidth(), nullptr);
		hardwareSettings.setProperty("VT_Number", vtNumber, nullptr);
		hardwareSettings.setProperty("SoftKeyDesignatorWidth", softKeyMaskDimensions.keyWidth, nullptr);
		hardwareSettings.setProperty("SoftKeyDesignatorHeight", softKeyMaskDimensions.keyHeight, nullptr);
		hardwareSettings.setProperty("SoftkeyColumnCount", softKeyMaskDimensions.columnCount, nullptr);
		hardwareSettings.setProperty("SoftkeyRowCount", softKeyMaskDimensions.rowCount, nullptr);

#ifdef JUCE_WINDOWS
		hardwareSettings.setProperty("TouCANSerial", static_cast<int>(std::static_pointer_cast<isobus::TouCANPlugin>(parentCANDrivers.at(2))->get_serial_number()), nullptr);
#elif JUCE_LINUX
		hardwareSettings.setProperty("SocketCANInterface", String(std::static_pointer_cast<isobus::SocketCANInterface>(parentCANDrivers.at(0))->get_device_name()), nullptr);
#endif

		if (0xFFFFFFFF != hardwareDriverIndex)
		{
			hardwareSettings.setProperty("CANDriver", static_cast<int>(hardwareDriverIndex), nullptr);
		}
		loggingSettings.setProperty("Level", static_cast<int>(isobus::CANStackLogger::get_log_level()), nullptr);
		// The viewport, because setViewedComponent() makes the logger itself visible
		loggingSettings.setProperty("Shown", static_cast<int>(loggerViewport.isVisible()), nullptr);
		loggingSettings.setProperty("SaveIopBeforeParse", static_cast<int>(saveIopBeforeParse), nullptr);
		loggingSettings.setProperty("LogCANTraffic", static_cast<int>(ASCIILogFile::is_logging_enabled()), nullptr);
		controlSettings.setProperty("AutoStart", autostart, nullptr);
		controlSettings.setProperty("AlwaysOnTop", alwaysOnTop, nullptr);
		controlSettings.setProperty("RestoreOnAlarm", restoreOnAlarm, nullptr);

		if (collapsedButtonPosition.has_value())
		{
			controlSettings.setProperty("CollapsedButtonX", collapsedButtonPosition->x, nullptr);
			controlSettings.setProperty("CollapsedButtonY", collapsedButtonPosition->y, nullptr);
		}
		controlSettings.setProperty("FitMasksToWindow", fitMasksToWindow, nullptr);
		controlSettings.setProperty("ScalePoolsToDataMask", scalePoolsToDataMask, nullptr);
		controlSettings.setProperty("AlarmAckKey", alarmAckKeyCode, nullptr);
		controlSettings.setProperty("ShowAckButton", showAckButton, nullptr);
		controlSettings.setProperty("CheckForUpdates", checkForUpdatesOnStartup, nullptr);
		controlSettings.setProperty("LastUpdateCheck", lastUpdateCheck, nullptr);
		controlSettings.setProperty("SkippedUpdateVersion", skippedUpdateVersion, nullptr);
		identificationSettings.setProperty("PartNumber", ecuPartNumber, nullptr);
		identificationSettings.setProperty("SerialNumber", ecuSerialNumber, nullptr);
		identificationSettings.setProperty("HardwareID", ecuHardwareId, nullptr);
		settings.appendChild(languageCommandSettings, nullptr);
		settings.appendChild(compatibilitySettings, nullptr);
		settings.appendChild(hardwareSettings, nullptr);
		settings.appendChild(loggingSettings, nullptr);
		settings.appendChild(controlSettings, nullptr);
		settings.appendChild(identificationSettings, nullptr);

		// An empty state means there is no window yet, and overwriting a good saved geometry
		// with nothing would lose it.
		auto windowState = get_window_state();

		if (windowState.isEmpty())
		{
			windowState = savedWindowState;
		}

		if (windowState.isNotEmpty())
		{
			ValueTree windowSettings("Window");
			windowSettings.setProperty("State", windowState, nullptr);
			settings.appendChild(windowSettings, nullptr);
		}
		std::unique_ptr<XmlElement> xml(settings.createXml());

		if (nullptr != xml)
		{
			xml->writeTo(settingsFile);
		}
	}
}

void ServerMainComponent::identify_vt()
{
	// first check if we have active alarm
	for (auto &ws : managedWorkingSetList)
	{
		if (activeWorkingSetMasterAddress == ws->get_control_function()->get_address())
		{
			auto activeMask = ws->get_object_by_id(std::static_pointer_cast<isobus::WorkingSet>(ws->get_working_set_object())->get_active_mask());
			if (nullptr != activeMask && isobus::VirtualTerminalObjectType::AlarmMask == activeMask->get_object_type())
			{
				return;
			}
		}
	}

	vtNumberComponent.setVtNumber(vtNumber);
	vtNumberComponent.setVisible(true);
	repaint();
	juce::Timer::callAfterDelay(3000, [safeThis = juce::Component::SafePointer<ServerMainComponent>(this)]() {
		if (nullptr != safeThis)
		{
			safeThis->vtNumberComponent.setVisible(false);
		}
	});
}

void ServerMainComponent::screen_capture(std::uint8_t item, std::uint8_t path, std::shared_ptr<isobus::ControlFunction> requestor)
{
	File saveDir;
	if (!screenCaptureDirArgument.empty())
	{
		saveDir = File(screenCaptureDirArgument);
	}
	else
	{
		saveDir = File(getAppDataDir() + File::getSeparatorString() + "screen captures");
	}

	int saveFileIndex = 1;
	bool ok = true;
	std::uint8_t error = 0;

	if (static_cast<isobus::VirtualTerminalServer::ScreenCaptureItem>(item) != isobus::VirtualTerminalServer::ScreenCaptureItem::ScreenImage)
	{
		LOG_WARNING("[VT Server]: Only the 'Screen Image' (0) screen capture item is supported");
		ok = false;
		error |= static_cast<std::uint8_t>(isobus::VirtualTerminalServer::ScreenCaptureResponseErrorBit::UnsupportedItemRequest);
	}

	if (static_cast<isobus::VirtualTerminalServer::ScreenCapturePath>(path) != isobus::VirtualTerminalServer::ScreenCapturePath::VT_StorageOrRemovableMedia)
	{
		LOG_WARNING("[VT Server]: Only 'VT accessible storage/removable media' (1) screen capture path is supported");
		ok = false;
		error |= static_cast<std::uint8_t>(isobus::VirtualTerminalServer::ScreenCaptureResponseErrorBit::UnsupportedPathRequest);
	}

	if (!saveDir.exists())
	{
		if (!saveDir.createDirectory())
		{
			LOG_ERROR("[VT Server]: Failed to create screen capture directory: %s", saveDir.getFullPathName().toStdString().c_str());
			ok = false;
			error |= static_cast<std::uint8_t>(isobus::VirtualTerminalServer::ScreenCaptureResponseErrorBit::RemovableMediaUnavailable);
		}
	}

	if (!saveDir.isDirectory())
	{
		LOG_ERROR("[VT Server]: The screen capture path is not a directory: %s", saveDir.getFullPathName().toStdString().c_str());
		ok = false;
		error |= static_cast<std::uint8_t>(isobus::VirtualTerminalServer::ScreenCaptureResponseErrorBit::RemovableMediaUnavailable);
	}

	if (!ok)
	{
		send_capture_screen_response(item, path, error, 0, requestor);
		return;
	}

	File saveFile;
	while (saveFileIndex < 99999)
	{
		String fileName = "IMG" + String(saveFileIndex).paddedLeft('0', 5) + ".png";
		saveFile = saveDir.getChildFile(fileName);

		if (!saveFile.existsAsFile())
		{
			break;
		}

		++saveFileIndex;
	}

	if (saveFileIndex >= 99999)
	{
		error = static_cast<std::uint8_t>(isobus::VirtualTerminalServer::ScreenCaptureResponseErrorBit::RemovableMediaUnavailable);
		send_capture_screen_response(item, path, error, 0, requestor);
		return;
	}

	Image image(Image::PixelFormat::ARGB, dataMaskRenderer.getWidth() + softKeyMaskRenderer.getWidth(), dataMaskRenderer.getHeight(), true);
	Graphics g(image);
	paint(g);
	juce::AffineTransform t;
	g.addTransform(t.translated(-dataMaskRenderer.getX(), -dataMaskRenderer.getY()));
	paintEntireComponent(g, false);

	PNGImageFormat pngFormat;
	std::unique_ptr<FileOutputStream> stream(saveFile.createOutputStream());
	if (stream && pngFormat.writeImageToStream(image, *stream))
	{
		LOG_INFO("[VT Server]: Screen capture saved to: %s", saveFile.getFullPathName().toStdString().c_str());
	}
	else
	{
		LOG_ERROR("[VT Server]: Failed to save screen capture to: %s", saveFile.getFullPathName().toStdString().c_str());
		ok = false;
	}

	error = ok ? 0 : static_cast<std::uint8_t>(isobus::VirtualTerminalServer::ScreenCaptureResponseErrorBit::AnyOtherError);
	send_capture_screen_response(item, path, error, saveFileIndex, requestor);
}

int ServerMainComponent::minimum_height() const
{
	// Both areas are drawn at the data mask's height; soft key rows past it are clipped anyway
	return juce::roundToInt(get_data_mask_area_size_y_pixels() * display_scale());
}

bool ServerMainComponent::get_scale_pools_to_data_mask() const
{
	return scalePoolsToDataMask;
}

double ServerMainComponent::display_scale() const
{
	if (!fitMasksToWindow)
	{
		return 1.0;
	}

	// The picker's floored scale is not part of the fit, so in a tiny window it may be slightly wider than assumed
	const int isoWidth = get_data_mask_area_size_x_pixels() + softKeyMaskDimensions.total_width();
	const int isoHeight = get_data_mask_area_size_y_pixels();

	if ((isoWidth <= 0) || (isoHeight <= 0) || (getWidth() <= 0) || (getHeight() <= 0))
	{
		return 1.0; // Not sized yet
	}

	const int availableWidth = getWidth() - WorkingSetSelectorComponent::WIDTH;
	const int availableHeight = getHeight() -
	  juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight() -
	  (loggerViewport.isVisible() ? LoggerComponent::HEIGHT : 0);

	if ((availableWidth <= 0) || (availableHeight <= 0))
	{
		return MINIMUM_DISPLAY_SCALE;
	}

	return juce::jlimit(MINIMUM_DISPLAY_SCALE,
	                    MAXIMUM_DISPLAY_SCALE,
	                    juce::jmin(static_cast<double>(availableWidth) / isoWidth,
	                               static_cast<double>(availableHeight) / isoHeight));
}

void ServerMainComponent::apply_window_size_limits()
{
	auto *window = dynamic_cast<juce::ResizableWindow *>(getTopLevelComponent());

	if (nullptr == window)
	{
		return;
	}

	const double maskScale = fitMasksToWindow ? MINIMUM_DISPLAY_SCALE : 1.0;
	const double pickerScale = fitMasksToWindow ? MINIMUM_WORKING_SET_SELECTOR_SCALE : 1.0;
	const int minimumWidth = juce::roundToInt(WorkingSetSelectorComponent::WIDTH * pickerScale) +
	  juce::roundToInt((get_data_mask_area_size_x_pixels() + softKeyMaskDimensions.total_width()) * maskScale);
	const int minimumHeight = juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight() +
	  juce::roundToInt(get_data_mask_area_size_y_pixels() * maskScale);

	// The limits apply to the whole window, including a native title bar and borders
	juce::BorderSize<int> frame;

	if (auto *peer = window->getPeer())
	{
		if (const auto frameSize = peer->getFrameSizeIfPresent())
		{
			frame = *frameSize;
		}
	}
	window->setResizeLimits(minimumWidth + frame.getLeftAndRight(), minimumHeight + frame.getTopAndBottom(), 32768, 32768);
}

double ServerMainComponent::working_set_selector_scale() const
{
	return juce::jmax(MINIMUM_WORKING_SET_SELECTOR_SCALE, display_scale());
}

void ServerMainComponent::release_text_input_focus()
{
	juce::Component::unfocusAllComponents();

#if JUCE_WINDOWS
	// Declared here rather than pulling in windows.h, which does not mix well with the JUCE
	// headers. DestroyCaret works on the calling thread's caret and harmlessly reports failure
	// when there is none.
	DestroyCaret();
#endif
}

void ServerMainComponent::clear_iso_data()
{
	File isoDirectory(getAppDataDir() +
	                  File::getSeparatorString() +
	                  ISO_DATA_PATH +
	                  File::getSeparatorString());

	if (isoDirectory.exists() && isoDirectory.isDirectory())
	{
		isoDirectory.deleteRecursively();
		isobus::CANStackLogger::info("ISO Data cleared");
	}
}

std::string ServerMainComponent::getAppDataDir()
{
	return juce::String(File::getSpecialLocation(File::userApplicationDataDirectory).getFullPathName() + File::getSeparatorString() + "Open-Agriculture").toStdString();
}

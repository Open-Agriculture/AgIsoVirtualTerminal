/*******************************************************************************
** @file       ServerMainComponent.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "ServerMainComponent.hpp"

#include "ASCIILogFile.hpp"

#ifdef ISOBUS_WINDOWSKVASERCANLIB_AVAILABLE
#include "isobus/hardware_integration/kvaser_canlib_windows_plugin.hpp"
#endif
#ifdef ISOBUS_WINDOWSCANDLELIGHT_AVAILABLE
#include "isobus/hardware_integration/candlelight_windows_plugin.hpp"
#endif
#ifdef ISOBUS_CANSUB_AVAILABLE
#include "isobus/hardware_integration/cansub_plugin.hpp"
#endif
#ifdef ISOBUS_AX141150_AVAILABLE
#include "AX141150Driver.hpp"
#endif

#include "AckSettingsWindow.hpp"
#include "AlarmMaskAudio.h"
#include "IndentedToggleButton.hpp"
#include "JuceManagedWorkingSetCache.hpp"
#include "Main.hpp"
#include "ManufacturerMap.hpp"
#include "NumberComponent.hpp"
#include "Settings.hpp"

#include "UILanguage.hpp"

#ifdef JUCE_WINDOWS
// The PCAN header includes windows.h, whose min and max macros would break std::max
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "isobus/hardware_integration/pcan_basic_windows_plugin.hpp"
#include "isobus/hardware_integration/toucan_vscp_canal.hpp"
#elif JUCE_LINUX
#include "isobus/hardware_integration/socket_can_interface.hpp"
#endif
#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
#include "isobus/hardware_integration/proemion_canlink_interface.hpp"
#endif
#include "isobus/isobus/can_stack_logger.hpp"
#include "isobus/utility/system_timing.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>

ServerMainComponent::ServerMainComponent(
  std::shared_ptr<isobus::InternalControlFunction> serverControlFunction,
  std::vector<std::shared_ptr<isobus::CANHardwarePlugin>> &canDrivers,
  std::shared_ptr<ValueTree> settings,
  ASCIILogFile &canLog_,
  std::uint8_t vtNumberArg,
  std::string screenCaptureDir) :
  core(serverControlFunction, *this, std::filesystem::u8path(getAppDataDir())), screenCaptureDirArgument(screenCaptureDir), screen(core), parentCANDrivers(canDrivers), canLog(canLog_)
{
	isobus::CANStackLogger::set_can_stack_logger_sink(&logger);
	isobus::CANStackLogger::set_log_level(isobus::CANStackLogger::LoggingLevel::Info);

#if JUCE_ANDROID
	// A phone is too short for the log under the masks. It can be shown from Configure -> Logging.
	const bool showLogByDefault = false;
#else
	const bool showLogByDefault = true;
#endif
	logger.setVisible(showLogByDefault);
	loggerViewport.setVisible(showLogByDefault);

	check_load_settings(settings);

	auto &languageCommandInterface = core.get_language_command_interface();

	if (!languageSelected && languageCommandInterface.get_country_code().empty())
	{
		languageCommandInterface.set_country_code("US");
	}

	if (languageCommandInterface.get_language_code().empty())
	{
		languageCommandInterface.set_language_code("en");
	}
	UILanguage::apply(languageCommandInterface.get_language_code());
	NumberComponent::set_decimal_symbol(languageCommandInterface.get_commanded_decimal_symbol());

	languageCommandInterface.initialize();

	if (!languageSelected)
	{
		tractorLanguageRequest = std::make_unique<TractorLanguageRequest>(serverControlFunction);
	}

	auto timerCallback = std::bind(&ServerMainComponent::timeAndDateCallback, this, std::placeholders::_1);
	timeServingInterface = std::make_unique<isobus::TimeDateInterface>(serverControlFunction, timerCallback);
	timeServingInterface->initialize();

	diagnosticProtocol = std::make_unique<isobus::DiagnosticProtocol>(serverControlFunction);
	configure_diagnostic_protocol();
	diagnosticProtocol->initialize();

	core.get_on_repaint_event_dispatcher().add_listener([this](const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) { on_repaint_event(workingSet); });
	core.get_on_focus_object_event_dispatcher().add_listener([this](const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t, bool) { on_repaint_event(workingSet); });
	addressClaimedListener = serverControlFunction->get_address_claimed_event_dispatcher().add_listener([this](const std::uint8_t &address) { post([this, address]() { remember_claimed_address(address); }); });

	alarmFormatManager.registerBasicFormats();
	mAudioDeviceManager.initialise(0, 1, nullptr, true);
	audioMixer.addInputSource(&alarmTransport, false);
	audioMixer.addInputSource(&audioSignalSource, false);
	audioPlayer.setSource(&audioMixer);
	mAudioDeviceManager.addAudioCallback(&audioPlayer);
	addAndMakeVisible(screen);
	addChildComponent(loggerViewport);
	addChildComponent(vtNumberComponent);
	vtNumber = vtNumberArg;
	menuBar.setModel(this);
	addAndMakeVisible(menuBar);
	collapseButton.setButtonText(TRANS("Collapse"));
	collapseButton.onClick = [this]() { collapse_window(); };
#if !JUCE_ANDROID
	// Android leaves a blank screen behind the collapsed button instead of the other apps
	addAndMakeVisible(collapseButton);
#endif

	// Make sure you set the size of the component after
	// you add any child components.
	// Includes the menu bar, so a new window opens at exactly 100 %
	setSize(WorkingSetSelectorComponent::WIDTH + core.get_data_mask_area_size_x_pixels() + vtSettings.softKeys.total_width(),
	        juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight() + minimum_height() + LoggerComponent::HEIGHT);

	logger.setSize(getWidth(), LoggerComponent::HEIGHT);
	loggerViewport.setViewedComponent(&logger, false);

	setApplicationCommandManagerToWatch(&mCommandManager);
	mCommandManager.registerAllCommandsForTarget(this);
#if JUCE_ANDROID
	// The window's content is the phone layout, so JUCE wouldn't find the commands from there
	mCommandManager.setFirstCommandTarget(this);
#endif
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

	// Last, because the CAN threads call into this object as soon as they run
	if (autostart)
	{
		// A CANlink may still be starting or joining the WiFi, so it's tried again
		start_can_interface(!canlink_address().empty());
		isobus::CANStackLogger::info("AutoStart enabled. Starting CAN hardware interface.");
	}
}

ServerMainComponent::~ServerMainComponent()
{
	core.get_internal_control_function()->get_address_claimed_event_dispatcher().remove_listener(addressClaimedListener);
	cancel_connecting();
	setApplicationCommandManagerToWatch(nullptr);
}

void ServerMainComponent::join_parsing_threads()
{
	core.join_parsing_threads();
}

bool ServerMainComponent::keyPressed(const KeyPress &key, Component *originatingComponent)
{
	if (key == alarmAckKeyCode && !alarmAckKeyPressed)
	{
		alarmAckKeyPressed = true;
		core.send_alarm_ack_command(KeyActivationCode::ButtonPressedOrLatched);
		return true;
	}
	return false;
}

bool ServerMainComponent::keyStateChanged(bool isKeyDown, Component *originatingComponent)
{
	if (!isKeyDown && alarmAckKeyPressed && !juce::KeyPress::isKeyCurrentlyDown(alarmAckKeyCode))
	{
		alarmAckKeyPressed = false;
		core.send_alarm_ack_command(KeyActivationCode::ButtonUnlatchedOrReleased);
	}
	return false;
}

std::uint16_t ServerMainComponent::abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	return screen.abort_input(workingSet);
}

void ServerMainComponent::show_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced)
{
	screen.show_active_mask(workingSet, maskReplaced);
}

void ServerMainComponent::show_active_soft_key_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced)
{
	screen.show_active_soft_key_mask(workingSet, maskReplaced);
}

void ServerMainComponent::working_set_cleared()
{
	screen.working_set_cleared();
}

void ServerMainComponent::repaint_data_and_soft_key_mask()
{
	screen.repaint_data_and_soft_key_mask();
}

void ServerMainComponent::update_drawn_working_sets(const std::vector<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> &workingSets)
{
	screen.update_drawn_working_sets(workingSets);
}

void ServerMainComponent::close_replaced_input_dialog(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	screen.close_replaced_input_dialog(workingSet);
}

void ServerMainComponent::on_working_set_disconnect(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	screen.on_working_set_disconnect(workingSet);
}

void ServerMainComponent::update_ack_button_visibility()
{
	screen.set_ack_button_visible(showAckButton && core.is_active_alarm_mask());
}

void ServerMainComponent::open_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>, std::uint16_t objectID)
{
	screen.dataMaskRenderer.open_input_for_working_set(objectID);
}

void ServerMainComponent::apply_soft_key_layout(int columns, int rows)
{
	vtSettings.set_soft_key_layout(columns, rows);
	JuceManagedWorkingSetCache::set_softkey_mask_dimension_info(vtSettings.softKeys);
}

void ServerMainComponent::set_alarm_sound(isobus::AlarmMask::AcousticSignal signal)
{
	alarmTransport.setSource(nullptr);
	alarmSoundSource.reset();

	const void *clip = nullptr;
	std::size_t clipSize = 0;

	switch (signal)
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

void ServerMainComponent::on_alarm_shown()
{
	if (restoreOnAlarm)
	{
		expand_window();
	}
}

bool ServerMainComponent::is_alarm_sound_playing() const
{
	return alarmTransport.isPlaying();
}

void ServerMainComponent::play_audio_signal(std::uint8_t activations, std::uint16_t frequencyHz, std::uint16_t onTimeMs, std::uint16_t offTimeMs, std::uint8_t volumePercent)
{
	audioSignalSource.play(activations, frequencyHz, onTimeMs, offTimeMs, volumePercent);
}

void ServerMainComponent::stop_audio_signal()
{
	audioSignalSource.stop();
}

void ServerMainComponent::set_audio_signal_volume(std::uint8_t volumePercent)
{
	audioSignalSource.set_volume(volumePercent);
}

void ServerMainComponent::post(std::function<void()> work)
{
	juce::MessageManager::callAsync([safeThis = juce::Component::SafePointer<ServerMainComponent>(this), work = std::move(work)]() {
		if (nullptr != safeThis)
		{
			work();
		}
	});
}

void ServerMainComponent::show_operator_notice(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, OperatorNotice notice, std::uint8_t errorCodes, std::uint16_t faultingObjectID)
{
	const auto name = workingSet->get_control_function()->get_NAME();
	String source = "#" + String(workingSet->get_control_function()->get_address());
	if (const auto manufacturer = manufacturerMap.find(name.get_manufacturer_code()); manufacturerMap.end() != manufacturer)
	{
		source += " " + String(manufacturer->second);
	}

	String message;
	switch (notice)
	{
		case OperatorNotice::ObjectPoolRejected:
		{
			message = TRANS("The object pool of {source} was rejected, error codes {codes}.").replace("{codes}", "0x" + String::toHexString(errorCodes).paddedLeft('0', 2));
			if (isobus::NULL_OBJECT_ID != faultingObjectID)
			{
				message += " " + TRANS("Faulty object: {object}.").replace("{object}", String(faultingObjectID));
			}
		}
		break;

		case OperatorNotice::ObjectPoolTransferAborted:
		{
			message = TRANS("The object pool transfer of {source} stopped before it was complete.");
		}
		break;

		case OperatorNotice::ConnectionLost:
		default:
		{
			message = TRANS("The connection to {source} was lost.");
		}
		break;
	}

	message = message.replace("{source}", source);

	// By NAME, as a working set that connects again is a new object
	auto &noticeBox = operatorNoticeBoxes[name.get_full_name()];
	if ((nullptr != noticeBox) && noticeBox->isCurrentlyModal(false))
	{
		noticeBox->setMessage(message);
		return;
	}
	noticeBox = new AlertWindow(TRANS("Working Set"), message, MessageBoxIconType::WarningIcon);
	noticeBox->addButton(TRANS("OK"), 1, KeyPress(KeyPress::returnKey), KeyPress(KeyPress::escapeKey));
	noticeBox->enterModalState(true, nullptr, true);
}

void ServerMainComponent::timerCallback()
{
	core.update();
	screen.update_auxiliary_page();

	if (!languageSelected && (nullptr != tractorLanguageRequest) && tractorLanguageRequest->update(core.get_language_command_interface()))
	{
		apply_selected_language();
	}

	auto activeCANDriver = isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0);
	bool isAdapterConnected = (nullptr != activeCANDriver) && activeCANDriver->get_is_valid();
	bool isInterfaceRunning = isobus::CANHardwareInterface::is_running();

	if (hasStartBeenCalled && isInterfaceRunning && !isAdapterConnected)
	{
		start_reconnecting();
		mCommandManager.commandStatusChanged();
	}
	else if (isReconnecting)
	{
		try_reconnect();
	}

	const bool isWaitingForAdapter = is_waiting_for_adapter();

	if ((isAdapterConnected != canAdapterConnected) || (isInterfaceRunning != canInterfaceRunning) || (isWaitingForAdapter != canReconnecting))
	{
		canAdapterConnected = isAdapterConnected;
		canInterfaceRunning = isInterfaceRunning;
		canReconnecting = isWaitingForAdapter;
		repaint(get_can_status_area());
	}
	update_can_traffic();

	core.repeat_pointing_event();

	const bool repaintMasks = core.has_loaded_object_pool() && (screen.dataMaskRenderer.needsRepaint() || needToRepaint);
	if (repaintMasks)
	{
		needToRepaint = false;
		repaint_data_and_soft_key_mask();
	}
	for (const auto &workingSet : workingSetsToRedraw)
	{
		// The working set that asked may no longer be active, so its designator is rebuilt here unless the mask repaint just did it
		if (!repaintMasks || (core.get_active_working_set() != workingSet))
		{
			screen.workingSetSelector.redraw(workingSet);
		}
	}
	workingSetsToRedraw.clear();
	screen.release_lost_presses();
	core.repeat_held_buttons();

	if (core.update_object_pool_transfers())
	{
		screen.workingSetSelector.update_iop_load_indicators();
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

void ServerMainComponent::request_update()
{
	juce::MessageManager::callAsync([safeThis = wakeTarget]() {
		if (nullptr != safeThis)
		{
			safeThis->core.update();
		}
	});
}

void ServerMainComponent::paint(juce::Graphics &g)
{
	// (Our component is opaque, so we must completely fill the background with a solid colour)
	g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));

	auto statusArea = get_can_status_area();
	{
		juce::Graphics::ScopedSaveState backgroundState(g);
		g.setOrigin(menuBar.getRight(), 0); // Also behind the Collapse button
		getLookAndFeel().drawMenuBarBackground(g, getWidth() - menuBar.getRight(), statusArea.getHeight(), false, menuBar);
	}

	auto statusColour = juce::Colours::grey;
	juce::String statusText = TRANS("CAN Stopped");

	if (canInterfaceRunning || canReconnecting)
	{
		statusColour = canAdapterConnected ? juce::Colours::limegreen : juce::Colours::red;
		statusText = canAdapterConnected ? TRANS("CAN Connected") : TRANS("CAN Disconnected");
	}
	if (canInterfaceRunning && canAdapterConnected)
	{
		statusText += "\n" + juce::String(canTraffic_kbps) + " kbit/s";
	}
	g.setColour(statusColour.withMultipliedAlpha(isCanStatusDimmed ? 0.2f : 1.0f));
	g.fillEllipse(statusArea.removeFromLeft(36).withSizeKeepingCentre(24, 24).toFloat());
	g.setColour(getLookAndFeel().findColour(juce::Label::textColourId));
	g.setFont(14.0f);
	g.drawFittedText(statusText, statusArea, juce::Justification::centredLeft, 2);
}

void ServerMainComponent::update_can_traffic()
{
	// The status blinks while nobody else sends anything
	const bool isSilent = canInterfaceRunning && canAdapterConnected && isobus::SystemTiming::time_expired_ms(lastCanFrameTimestamp_ms, CAN_SILENCE_TIMEOUT_MS);
	const bool isDimmed = isSilent && (0 != ((isobus::SystemTiming::get_timestamp_ms() / CAN_STATUS_BLINK_MS) % 2));
	int traffic_kbps = canTraffic_kbps;

	if (isobus::SystemTiming::time_expired_ms(canTrafficTimestamp_ms, CAN_TRAFFIC_UPDATE_MS))
	{
		// The bus load is in percent of 250 kbit/s
		traffic_kbps = juce::roundToInt(isobus::CANNetworkManager::CANNetwork.get_estimated_busload(0) * 2.5f);
		canTrafficTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
	}

	if ((isDimmed != isCanStatusDimmed) || (traffic_kbps != canTraffic_kbps))
	{
		isCanStatusDimmed = isDimmed;
		canTraffic_kbps = traffic_kbps;
		repaint(get_can_status_area());
	}
}

void ServerMainComponent::on_can_frame_received()
{
	lastCanFrameTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
}

void ServerMainComponent::mouseUp(const juce::MouseEvent &event)
{
	const auto statusArea = get_can_status_area();
	const bool isStatusPressed = statusArea.contains(event.getMouseDownPosition()) && statusArea.contains(event.getPosition());

	// Only starts, so a stray touch can't stop a running VT
	if (isStatusPressed && (!hasStartBeenCalled) && (!is_waiting_for_adapter()))
	{
		mCommandManager.invokeDirectly(static_cast<int>(CommandIDs::StartStop), true);
	}
}

juce::Rectangle<int> ServerMainComponent::get_can_status_area() const
{
	return { getWidth() - CAN_STATUS_INDICATOR_WIDTH, 0, CAN_STATUS_INDICATOR_WIDTH, juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight() };
}

void ServerMainComponent::resized()
{
	auto lMenuBarHeight = juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight();
	auto lBounds = getLocalBounds();

	screen.setBounds(0, lMenuBarHeight, getWidth(), minimum_height());
	screen.set_scale(static_cast<float>(display_scale()), static_cast<float>(working_set_selector_scale()));

	// Not part of a pool, so placed against the scaled rectangle
	const auto scaledDataMask = screen.dataMaskRenderer.getBoundsInParent() + screen.getPosition();
	vtNumberComponent.setBounds(scaledDataMask.getX() + (scaledDataMask.getWidth() / 4),
	                            scaledDataMask.getY() + (scaledDataMask.getHeight() / 10),
	                            scaledDataMask.getWidth() / 2,
	                            (scaledDataMask.getHeight() / 10) * 8);

	// The logging area occupies everything below the mask render areas. The viewport needs an
	// explicit size, otherwise it stays 0 x 0 and nothing is drawn even when it is made visible.
	const int loggerTop = lMenuBarHeight + minimum_height();
	loggerViewport.setBounds(0, loggerTop, getWidth(), juce::jmax(0, getHeight() - loggerTop));
	auto menuBarArea = lBounds.removeFromTop(lMenuBarHeight).withTrimmedRight(CAN_STATUS_INDICATOR_WIDTH);

	if (nullptr != collapseButton.getParentComponent())
	{
		collapseButton.setBounds(menuBarArea.removeFromRight(COLLAPSE_BUTTON_WIDTH).reduced(2));
	}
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
	allCommands.add(static_cast<int>(CommandIDs::FrameFirstInput));
	allCommands.add(static_cast<int>(CommandIDs::ConfigureCANHardware));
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
			result.setInfo(TRANS("Configure CAN Hardware"), TRANS("Selects which CAN hardware to connect to"), "Configure", (hasStartBeenCalled || is_waiting_for_adapter()) ? ApplicationCommandInfo::CommandFlags::isDisabled : 0);
		}
		break;

		case CommandIDs::StartStop:
		{
			result.setInfo(TRANS("Start/Stop"), TRANS("Starts or stops the CAN interface"), "Control", (hasStartBeenCalled || is_waiting_for_adapter()) ? ApplicationCommandInfo::CommandFlags::isTicked : 0);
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
			result.setInfo(TRANS("Scale pools to data mask size"), TRANS("Scales object pools drawn for another data mask size to the configured one, which can also enlarge a pool that leaves space on purpose"), "Control", vtSettings.scalePoolsToDataMask ? ApplicationCommandInfo::CommandFlags::isTicked : 0);
		}
		break;

		case CommandIDs::FrameFirstInput:
		{
			result.setInfo(TRANS("Frame the first input field"), TRANS("Frames the first input field of a shown mask until something has focus, for pools that draw their input fields like plain text"), "Control", vtSettings.frameFirstInput ? ApplicationCommandInfo::CommandFlags::isTicked : 0);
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
			show_dialog(*popupMenu);
			popupMenu->enterModalState(true, ModalCallbackFunction::create(LanguageCommandConfigClosed{ *this }));
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::ConfigureLanguageCommand):
		{
			auto &languageCommandInterface = core.get_language_command_interface();

			retVal = true;
			popupMenu = std::make_unique<AlertWindow>(TRANS("Configure Language Command"), TRANS("Use the following options to configure the units, language, and country that the VT will command from its clients."), MessageBoxIconType::NoIcon);
			auto languages = UILanguage::get_codes();
			for (const auto &language : core.get_working_set_languages())
			{
				languages.add(language);
			}
			languages.removeDuplicates(false);
			languages.sort(false);
			popupMenu->addComboBox("Language Code", {}, TRANS("Language Code"));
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
			auto *languageBox = popupMenu->getComboBoxComponent("Language Code");
			// Added here, as addComboBox() selects the first item and reports that after onChange is set
			languageBox->addItemList(languages, 1);
			languageBox->setEditableText(true);
			languageBox->setText(String(languageCommandInterface.get_language_code()), juce::dontSendNotification);
			languageBox->onChange = [this]() { fill_country_code_from_language_selection(); };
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
			show_dialog(*popupMenu);
			popupMenu->enterModalState(true, ModalCallbackFunction::create(LanguageCommandConfigClosed{ *this }));
		}
		break;

		case static_cast<int>(CommandIDs::ConfigureReportedVersion):
		{
			popupMenu = std::make_unique<AlertWindow>(TRANS("Configure Reported VT Server Version"), TRANS("You can use this setting to change the version of the ISO11783-6 standard that this server will claim to support in its status messages."), MessageBoxIconType::NoIcon);
			popupMenu->addComboBox("Version", { TRANS("Version 2 or Older"), TRANS("Version 3"), TRANS("Version 4"), TRANS("Version 5"), TRANS("Version 6") });
			popupMenu->addButton(TRANS("OK"), 2, KeyPress(KeyPress::returnKey, 0, 0));
			popupMenu->addButton(TRANS("Cancel"), 0, KeyPress(KeyPress::escapeKey, 0, 0));
			popupMenu->getComboBoxComponent("Version")->setSelectedItemIndex(static_cast<int>(vtSettings.version));
			show_dialog(*popupMenu);
			popupMenu->enterModalState(true, ModalCallbackFunction::create(LanguageCommandConfigClosed{ *this }));
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::ConfigureReportedHardware):
		{
			popupMenu = std::make_unique<AlertWindow>(TRANS("Configure Reported VT Capabilities"), TRANS("You can use this menu to configure what the server will report to clients in the \"get hardware\" message response, as well as what will be displayed in the data/soft key mask render components of this application. Some of these settings may require you to close and reopen the application to avoid weird discrepancies with connected clients."), MessageBoxIconType::NoIcon);
			popupMenu->addTextEditor("VT number", String(vtNumber), TRANS("VT number (1-32, only applied on restart)"));
			popupMenu->addTextEditor("Data Mask Size (height and width)", String(core.get_data_mask_area_size_x_pixels()), TRANS("Data Mask Size (height and width)"));
			popupMenu->addTextEditor("Soft Key Designator Height", String(core.get_soft_key_descriptor_y_pixel_height()), TRANS("Soft Key Designator Height (min 60)"));
			popupMenu->addTextEditor("Soft Key Designator Width", String(core.get_soft_key_descriptor_x_pixel_width()), TRANS("Soft Key Designator Width (min 60)"));
			popupMenu->addTextEditor("Number of Physical Soft Key columns", String(vtSettings.get_physical_soft_key_columns()), TRANS("Number of Physical Soft Key columns (min 1)"));
			popupMenu->addTextEditor("Number of Physical Soft Key rows", String(vtSettings.get_physical_soft_key_rows()), TRANS("Number of Physical Soft Key rows (min 1)"));

			popupMenu->getTextEditor("VT number")->setInputRestrictions(2, "1234567890");
			popupMenu->getTextEditor("Data Mask Size (height and width)")->setInputRestrictions(4, "1234567890");
			popupMenu->getTextEditor("Soft Key Designator Height")->setInputRestrictions(4, "1234567890");
			popupMenu->getTextEditor("Soft Key Designator Width")->setInputRestrictions(4, "1234567890");
			popupMenu->getTextEditor("Number of Physical Soft Key columns")->setInputRestrictions(1, "1234567890");
			popupMenu->getTextEditor("Number of Physical Soft Key rows")->setInputRestrictions(2, "1234567890");

			popupMenu->addButton(TRANS("OK"), 3, KeyPress(KeyPress::returnKey, 0, 0));
			popupMenu->addButton(TRANS("Cancel"), 0, KeyPress(KeyPress::escapeKey, 0, 0));
			show_dialog(*popupMenu);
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
			popupMenu->getComboBoxComponent("Save IOP data before parsing")->setSelectedItemIndex(vtSettings.saveIopBeforeParse ? 1 : 0);
			popupMenu->addButton(TRANS("OK"), 4, KeyPress(KeyPress::returnKey, 0, 0));
			popupMenu->addButton(TRANS("Cancel"), 0, KeyPress(KeyPress::escapeKey, 0, 0));
			show_dialog(*popupMenu);
			popupMenu->enterModalState(true, ModalCallbackFunction::create(LanguageCommandConfigClosed{ *this }));
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::ConfigureShortcuts):
		{
			popupMenu = std::make_unique<AckSettingsWindow>(alarmAckKeyCode, showAckButton);
			show_dialog(*popupMenu);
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
				if (core.get_loaded_names().find(iopDir.getFileName().toStdString()) != core.get_loaded_names().end())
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
#if !JUCE_ANDROID
			// Opens over the VT, on its screen, with the size the window took to fit its title bar.
			// Not on Android, as this cuts the window to a phone's width, where show_dialog() scales it.
			configureHardwareWindow->centreAroundComponent(this, configureHardwareWindow->getWidth(), configureHardwareWindow->getHeight());
#endif

			// A modal dialog is still its own window, so it has to be raised too when the main
			// window is pinned on top, or it would open behind it.
			configureHardwareWindow->setAlwaysOnTop(alwaysOnTop);
			show_dialog(*configureHardwareWindow);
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
			if (is_waiting_for_adapter())
			{
				stop_reconnecting();
			}
			else if (hasStartBeenCalled)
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
			vtSettings.scalePoolsToDataMask = !vtSettings.scalePoolsToDataMask;
			screen.dataMaskRenderer.on_change_active_mask(core.get_active_working_set());
			mCommandManager.commandStatusChanged();
			save_settings();
			retVal = true;
		}
		break;

		case static_cast<int>(CommandIDs::FrameFirstInput):
		{
			vtSettings.frameFirstInput = !vtSettings.frameFirstInput;
			screen.dataMaskRenderer.on_change_active_mask(core.get_active_working_set());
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
#if !JUCE_ANDROID
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::AlwaysOnTop));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::CollapseWindow));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::RestoreOnAlarm));
#endif
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::FitMasksToWindow));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ScalePoolsToDataMask));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::FrameFirstInput));
		}
		break;

		case 1:
		{
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureLanguageCommand));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureReportedVersion));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureReportedHardware));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureLogging));
			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureShortcuts));

			retVal.addCommandItem(&mCommandManager, static_cast<int>(CommandIDs::ConfigureCANHardware));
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
		diagnosticsWindow = std::make_unique<DiagnosticsWindow>(*this, core.get_internal_control_function(), core.get_language_command_interface());
		diagnosticsWindow->addToDesktop();
		juce::Rectangle<int> area(0, 0, DiagnosticsComponent::WIDTH + 40, 400);
		RectanglePlacement placement(RectanglePlacement::centred |
		                             RectanglePlacement::doNotResize);
		auto result = placement.appliedTo(area, Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt().reduced(20));
		diagnosticsWindow->setBounds(result);
	}
	diagnosticsWindow->setAlwaysOnTop(alwaysOnTop);
	diagnosticsWindow->setVisible(true);
	diagnosticsWindow->toFront(true);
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

void ServerMainComponent::save_window_state() const
{
	const auto windowState = get_window_state();

	// Until the saved state is applied, the window is still at its default place
	if ((!needToApplyWindowState) && windowState.isNotEmpty())
	{
		Settings::save_window_state(windowState);
	}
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
			auto *window = dynamic_cast<juce::ResizableWindow *>(topLevelComponent);

			// On mobile the window always fills the screen, and a restored size would undo that
			if ((nullptr != window) && !window->isKioskMode())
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

void ServerMainComponent::LanguageCommandConfigClosed::operator()(int result) const noexcept
{
	switch (result)
	{
		case 1: // Save Language Command
		{
			auto &languageCommandInterface = mParent.core.get_language_command_interface();

			auto languageCode = mParent.popupMenu->getComboBoxComponent("Language Code")->getText().upToFirstOccurrenceOf("-", false, false);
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

			languageCommandInterface.set_language_code(languageCode.toStdString());
			languageCommandInterface.set_country_code(countryCode.toStdString());
			languageCommandInterface.set_commanded_area_units(areaUnits);
			languageCommandInterface.set_commanded_date_format(dateFormat);
			languageCommandInterface.set_commanded_decimal_symbol(decimalSymbol);
			languageCommandInterface.set_commanded_distance_units(distanceUnits);
			languageCommandInterface.set_commanded_force_units(forceUnits);
			languageCommandInterface.set_commanded_generic_units(genericUnits);
			languageCommandInterface.set_commanded_mass_units(massUnits);
			languageCommandInterface.set_commanded_pressure_units(pressureUnits);
			languageCommandInterface.set_commanded_temperature_units(temperatureUnits);
			languageCommandInterface.set_commanded_time_format(timeFormat);
			languageCommandInterface.set_commanded_volume_units(volumeUnits);
			mParent.apply_selected_language();
		}
		break;

		case 2: // Save Version
		{
			auto version = mParent.popupMenu->getComboBoxComponent("Version")->getSelectedItemIndex() + 2;
			mParent.vtSettings.version = get_version_from_setting(version);
			mParent.report_universal_terminal_generation();
			mParent.apply_soft_key_layout(mParent.vtSettings.softKeys.columnCount, mParent.vtSettings.softKeys.rowCount);

			mParent.save_settings();
			mParent.repaint_data_and_soft_key_mask();
		}
		break;

		case 3: // Save Reported Hardware
		{
			mParent.vtSettings.dataMaskSize = static_cast<std::uint16_t>(mParent.popupMenu->getTextEditorContents("Data Mask Size (height and width)").getIntValue());

			mParent.vtSettings.softKeys.keyWidth = mParent.popupMenu->getTextEditorContents("Soft Key Designator Width").getIntValue();
			mParent.vtSettings.softKeys.keyHeight = mParent.popupMenu->getTextEditorContents("Soft Key Designator Height").getIntValue();
			mParent.apply_soft_key_layout(mParent.popupMenu->getTextEditorContents("Number of Physical Soft Key columns").getIntValue(),
			                              mParent.popupMenu->getTextEditorContents("Number of Physical Soft Key rows").getIntValue());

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
			mParent.vtSettings.saveIopBeforeParse = (mParent.popupMenu->getComboBoxComponent("Save IOP data before parsing")->getSelectedItemIndex() == 1);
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
	DataMaskRenderAreaComponent::release_text_input_focus();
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

bool ServerMainComponent::timeAndDateCallback(isobus::TimeDateInterface::TimeAndDate &timeAndDate)
{
	auto now = std::chrono::system_clock::now();
	auto durationSinceEpoch = now.time_since_epoch();
	auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(durationSinceEpoch).count() % 1000;

	std::time_t t = std::chrono::system_clock::to_time_t(now);
	const std::tm utcTime = *std::gmtime(&t);

	timeAndDate.milliseconds = static_cast<std::uint16_t>((millis / 250) * 250);
	timeAndDate.seconds = static_cast<std::uint8_t>(utcTime.tm_sec);
	timeAndDate.minutes = static_cast<std::uint8_t>(utcTime.tm_min);
	timeAndDate.hours = static_cast<std::uint8_t>(utcTime.tm_hour);
	timeAndDate.quarterDays = static_cast<std::uint8_t>(utcTime.tm_hour / 6);
	timeAndDate.day = static_cast<std::uint8_t>(utcTime.tm_mday);
	timeAndDate.month = static_cast<std::uint8_t>(utcTime.tm_mon + 1);
	timeAndDate.year = static_cast<std::uint16_t>(utcTime.tm_year + 1900);

	const int offsetMinutes = juce::Time(static_cast<juce::int64>(t) * 1000).getUTCOffsetSeconds() / 60;
	timeAndDate.localHourOffset = static_cast<std::int8_t>(offsetMinutes / 60);
	timeAndDate.localMinuteOffset = static_cast<std::int8_t>(offsetMinutes % 60);
	return true;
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

	screen.dataMaskRenderer.set_has_started(false);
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
	show_can_alert(title, reason);
}

void ServerMainComponent::start_reconnecting()
{
	auto canDriver = isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0);
	const std::string reason = (nullptr != canDriver) ? canDriver->get_last_error() : std::string();

	isobus::CANStackLogger::warn(reason.empty() ? "No connection to the CAN adapter, reconnecting" : "No connection to the CAN adapter, reconnecting: " + reason);
	stop_can_interface();
	isReconnecting = true;
	reconnectAttemptTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
	screen.dataMaskRenderer.set_has_started(true); // No "press Start" hint while reconnecting
}

void ServerMainComponent::try_reconnect()
{
	if ((nullptr != connectingDriver) || (!isobus::SystemTiming::time_expired_ms(reconnectAttemptTimestamp_ms, RECONNECT_INTERVAL_MS)))
	{
		return;
	}
	reconnectAttemptTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();

	if (!is_canlink_reachable())
	{
		return;
	}
	start_can_interface();

	if (nullptr == connectingDriver)
	{
		finish_reconnect_attempt();
	}
}

std::string ServerMainComponent::canlink_address()
{
#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
	const auto canlink = std::dynamic_pointer_cast<isobus::ProemionCANLinkInterface>(isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0));

	if (nullptr != canlink)
	{
		return canlink->get_interface();
	}
#endif
	return {};
}

bool ServerMainComponent::is_canlink_reachable()
{
	const auto address = canlink_address();

	if (address.empty())
	{
		return true;
	}

#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
	if (canlinkCheck.valid())
	{
		if (std::future_status::ready != canlinkCheck.wait_for(std::chrono::seconds(0)))
		{
			return false;
		}
		if (canlinkCheck.get())
		{
			return true;
		}
	}

	canlinkCheck = std::async(std::launch::async, &ServerMainComponent::check_canlink, address);
#endif
	return false;
}

#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
bool ServerMainComponent::check_canlink(const std::string &address)
{
	// With a driver of its own, so nothing is shared with the one in use
	isobus::ProemionCANLinkInterface canlink(address);
	canlink.open();
	return canlink.get_is_valid();
}
#endif

void ServerMainComponent::stop_reconnecting()
{
	isobus::CANStackLogger::info("Stopped waiting for the CAN adapter");
	cancel_connecting();
	isReconnecting = false;
	screen.dataMaskRenderer.set_has_started(false);
}

bool ServerMainComponent::is_waiting_for_adapter() const
{
	return isReconnecting || (nullptr != connectingDriver);
}

void ServerMainComponent::finish_reconnect_attempt()
{
	// Counted from the end, because on desktops opening a Bluetooth converter that is off blocks this thread for longer
	// than the interval, which would leave the app no time to react to Stop
	reconnectAttemptTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();

	if (hasStartBeenCalled)
	{
		isReconnecting = false;
		isobus::CANStackLogger::info("The CAN adapter is back, the CAN interface restarted");
		mCommandManager.commandStatusChanged();
	}
	else
	{
		screen.dataMaskRenderer.set_has_started(true);
	}
}

void ServerMainComponent::show_can_alert(const String &title, const std::string &reason)
{
	const std::string message = reason.empty() ? title.toStdString() : title.toStdString() + ": " + reason;

	// A failed reconnect attempt is only logged
	if (isReconnecting)
	{
		isobus::CANStackLogger::debug(message);
		return;
	}
	isobus::CANStackLogger::error(message);
	AlertWindow::showAsync(MessageBoxOptions()
	                         .withIconType(MessageBoxIconType::WarningIcon)
	                         .withTitle(TRANS(title))
	                         .withMessage(reason.empty() ? TRANS("Check the CAN hardware in the Configure menu, then press Start.") : String(reason))
	                         .withButton(TRANS("OK"), 1),
	                       nullptr);
}

void ServerMainComponent::start_can_interface(bool retry)
{
	isobus::CANStackLogger::info("Starting CAN interface");

	std::string adapterProblem;
	if (!select_saved_can_adapter(adapterProblem))
	{
		show_can_alert(NEEDS_TRANS("Could not start the CAN interface"), adapterProblem);
		return;
	}

#if JUCE_ANDROID
	const auto bluetoothDriver = std::dynamic_pointer_cast<AX141150Driver>(isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0));

	if (nullptr != bluetoothDriver)
	{
		connectingDriver = bluetoothDriver;
		screen.dataMaskRenderer.set_has_started(true); // No "press Start" hint while connecting
		bluetoothDriver->connect([safeThis = juce::Component::SafePointer<ServerMainComponent>(this), driver = std::weak_ptr<AX141150Driver>(bluetoothDriver)]() {
			if (nullptr != safeThis)
			{
				safeThis->on_can_driver_connected(driver.lock());
			}
		});
		return;
	}
#endif
	open_can_interface(retry);
}

void ServerMainComponent::open_can_interface(bool retry)
{
	// CANHardwareInterface::stop() removes every listener, so they are added again on each start
	isobus::CANHardwareInterface::get_periodic_update_event_dispatcher().add_listener([this]() {
		diagnosticProtocol->update();
	});
	canLog.register_can_listeners();
	lastCanFrameTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
	isobus::CANHardwareInterface::get_can_frame_received_event_dispatcher().add_listener([this](const isobus::CANMessageFrame &) {
		on_can_frame_received();
	});

	bool started = isobus::CANHardwareInterface::start();
	screen.dataMaskRenderer.set_has_started(true);
	hasStartBeenCalled = true;

	if (!started && retry)
	{
		start_reconnecting();
	}
	else if (!started)
	{
		stop_can_interface_with_alert(NEEDS_TRANS("Could not start the CAN interface"));
	}
}

#if JUCE_ANDROID
void ServerMainComponent::on_can_driver_connected(const std::shared_ptr<isobus::CANHardwarePlugin> &driver)
{
	if ((nullptr == driver) || (connectingDriver != driver))
	{
		return;
	}
	connectingDriver = nullptr;
	open_can_interface(false);

	if (isReconnecting)
	{
		finish_reconnect_attempt();
	}
	mCommandManager.commandStatusChanged();
}
#endif

void ServerMainComponent::cancel_connecting()
{
#if JUCE_ANDROID
	if (nullptr != connectingDriver)
	{
		std::static_pointer_cast<AX141150Driver>(connectingDriver)->cancel_connect();
		connectingDriver = nullptr;
	}
#endif
}

const SavedCANAdapter &ServerMainComponent::get_saved_can_adapter() const
{
	return savedCANAdapter;
}

std::uint32_t ServerMainComponent::get_saved_can_adapter_driver() const
{
	return savedCANAdapter.is_set() ? savedCANAdapterDriver : NO_DRIVER_INDEX;
}

void ServerMainComponent::set_saved_can_adapter(std::uint32_t driverIndex, const SavedCANAdapter &adapter)
{
	savedCANAdapter = adapter;
	savedCANAdapterDriver = adapter.is_set() ? driverIndex : NO_DRIVER_INDEX;
	make_driver_for_adapter(driverIndex, adapter.is_set() ? adapter.name : std::string());
}

SavedCANAdapter::MatchBy ServerMainComponent::can_adapter_match_by(std::uint32_t driverIndex)
{
#ifdef JUCE_WINDOWS
	// PCAN adapters are chosen by channel, others by serial because their numbers change
	if (PCAN_DRIVER_INDEX == driverIndex)
	{
		return SavedCANAdapter::MatchBy::Name;
	}
#endif
	(void)driverIndex;
	return SavedCANAdapter::MatchBy::Serial;
}

void ServerMainComponent::load_saved_can_adapter(const ValueTree &settings, std::uint32_t driverIndex)
{
	// Older settings files have no adapter, so the driver keeps its default, as before
	SavedCANAdapter adapter;
	adapter.name = settings.getProperty("CANAdapterName", String()).toString().toStdString();
	adapter.serial = settings.getProperty("CANAdapterSerial", String()).toString().toStdString();
	adapter.description = settings.getProperty("CANAdapterDescription", String()).toString().toStdString();
	adapter.isVirtual = static_cast<bool>(settings.getProperty("CANAdapterVirtual", false));
	adapter.matchBy = can_adapter_match_by(driverIndex);

	if (adapter.is_set())
	{
		set_saved_can_adapter(driverIndex, adapter);
	}
}

void ServerMainComponent::make_driver_for_adapter(std::uint32_t driverIndex, const std::string &name)
{
	if (driverIndex >= parentCANDrivers.size())
	{
		return;
	}

	std::shared_ptr<isobus::CANHardwarePlugin> newDriver;

#ifdef JUCE_WINDOWS
	if (PCAN_DRIVER_INDEX == driverIndex)
	{
		// On PCAN_USBBUS1 by default, as before
		newDriver = std::make_shared<isobus::PCANBasicWindowsPlugin>(name.empty() ? static_cast<WORD>(PCAN_USBBUS1) : static_cast<WORD>(String(name).getIntValue()));
	}
#endif
#ifdef ISOBUS_WINDOWSCANDLELIGHT_AVAILABLE
	if (CANDLELIGHT_DRIVER_INDEX == driverIndex)
	{
		// On the first channel of the first device by default, as before
		std::uint8_t deviceIndex = 0;
		std::uint8_t channel = 0;

		if ((!name.empty()) && (!isobus::CandleLightWindowsPlugin::parse_device_name(name, deviceIndex, channel)))
		{
			isobus::CANStackLogger::warn("Ignoring the candleLight adapter name " + name + ", which can't be read");
		}
		newDriver = std::make_shared<isobus::CandleLightWindowsPlugin>(deviceIndex, 250000, channel);
	}
#endif

#ifdef ISOBUS_AX141150_AVAILABLE
	if (AX141150_DRIVER_INDEX == driverIndex)
	{
		newDriver = std::make_shared<AX141150Driver>(name);
	}
#endif

#ifdef JUCE_LINUX
	if ((SOCKETCAN_DRIVER_INDEX == driverIndex) && (!name.empty()))
	{
		// Renamed rather than replaced, so it stays the assigned driver
		std::static_pointer_cast<isobus::SocketCANInterface>(parentCANDrivers.at(driverIndex))->set_name(name);
	}
#endif

	// Other drivers keep their object
	if (nullptr == newDriver)
	{
		return;
	}

	const bool wasAssigned = (parentCANDrivers.at(driverIndex) == isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0));
	parentCANDrivers.at(driverIndex) = newDriver;

	// The driver list is how the selected driver is found when saving and in the dialog, so the new one must be assigned
	if (wasAssigned)
	{
		isobus::CANHardwareInterface::unassign_can_channel_frame_handler(0);
		isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, newDriver);
	}
}

#ifdef ISOBUS_CANSUB_AVAILABLE
void ServerMainComponent::point_cansub_driver(isobus::CANsubPlugin &driver, const std::string &name)
{
	const auto separator = name.rfind('@');
	const int channel = String(name.substr(separator + 1)).getIntValue();
	driver.reconfigure(name.substr(0, separator), static_cast<std::uint8_t>(channel));
}
#endif

bool ServerMainComponent::select_saved_can_adapter(std::string &reason)
{
	const auto driver = isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0);
	std::uint32_t driverIndex = NO_DRIVER_INDEX;

	for (std::uint32_t i = 0; i < parentCANDrivers.size(); i++)
	{
		if ((nullptr != driver) && (parentCANDrivers.at(i) == driver))
		{
			driverIndex = i;
			break;
		}
	}

	const bool hasSavedAdapter = savedCANAdapter.is_set() && (driverIndex == savedCANAdapterDriver);
	std::vector<isobus::CANDeviceInfo> devices;
	bool isListed = false;

#ifdef ISOBUS_WINDOWSKVASERCANLIB_AVAILABLE
	auto kvaserDriver = std::dynamic_pointer_cast<isobus::KvaserCANlibWindowsPlugin>(driver);

	// Without CANlib, open() fails and says that the Kvaser driver isn't installed
	if ((nullptr != kvaserDriver) && isobus::KvaserCANlibWindowsPlugin::is_canlib_available())
	{
		// CANlib numbers the channels again when devices are plugged in or removed, so they are listed at every start
		devices = isobus::KvaserCANlibWindowsPlugin::get_available_devices();
		isListed = true;

		if (!hasSavedAdapter)
		{
			// Kvaser's virtual channels come first, so they are skipped: without a device, opening channel 0 would
			// start the VT on a virtual bus instead of telling the user
			for (const auto &device : devices)
			{
				if ((!device.isVirtual) && (!device.serial.empty()))
				{
					kvaserDriver->reconfigure(std::stoi(device.name), kvaserDriver->get_bitrate());
					return true;
				}
			}
			reason = TRANS("No Kvaser device is connected").toStdString();
			return false;
		}
	}
#endif
#ifdef ISOBUS_CANSUB_AVAILABLE
	auto cansubDriver = std::dynamic_pointer_cast<isobus::CANsubPlugin>(driver);

	if (nullptr != cansubDriver)
	{
		// Found with an mDNS scan, so a device that is gone fails here instead of after the connect timeout
		devices = isobus::CANsubPlugin::get_available_devices();
		isListed = true;

		if (!hasSavedAdapter)
		{
			if (!devices.empty())
			{
				point_cansub_driver(*cansubDriver, devices.front().name);
				return true;
			}
			reason = TRANS("No CANsub was found").toStdString();
			return false;
		}
	}
#endif
#ifdef ISOBUS_AX141150_AVAILABLE
	const bool isAX141150 = (nullptr != std::dynamic_pointer_cast<isobus::AX141150Plugin>(driver));

	if (isAX141150)
	{
		if (!hasSavedAdapter)
		{
			// A Bluetooth serial port can belong to any device, so none is opened by guess
			reason = TRANS("Select an adapter").toStdString();
			return false;
		}
		// Windows can give a converter that is paired again another COM port, so it is looked up again
		devices = AX141150Driver::get_available_devices();
		isListed = true;
	}
#endif
#ifdef JUCE_WINDOWS
	if ((!isListed) && hasSavedAdapter && (nullptr != std::dynamic_pointer_cast<isobus::PCANBasicWindowsPlugin>(driver)))
	{
		// The driver was made for the saved channel, so this only checks that it is there
		devices = isobus::PCANBasicWindowsPlugin::get_available_devices();
		isListed = true;
	}
#endif
#ifdef ISOBUS_WINDOWSCANDLELIGHT_AVAILABLE
	const bool isCandleLight = (nullptr != std::dynamic_pointer_cast<isobus::CandleLightWindowsPlugin>(driver));
	if ((!isListed) && hasSavedAdapter && isCandleLight)
	{
		// The device index follows the order Windows lists the adapters in, so it is looked up again
		devices = isobus::CandleLightWindowsPlugin::get_available_devices();
		isListed = true;
	}
#endif
#ifdef JUCE_LINUX
	const auto socketCANDriver = std::dynamic_pointer_cast<isobus::SocketCANInterface>(driver);
	if ((!isListed) && hasSavedAdapter && (nullptr != socketCANDriver))
	{
		// A USB adapter can come back as another interface, like can1, so it is looked up again
		devices = isobus::SocketCANInterface::get_available_devices();
		isListed = true;
	}
#endif

	// Drivers that can't list their adapters open what they are configured for, as before
	if ((!isListed) || (!hasSavedAdapter))
	{
		return true;
	}

	isobus::CANDeviceInfo match;
#ifdef JUCE_LINUX
	const String adapterName(can_interface_text(savedCANAdapter.name, savedCANAdapter.description));
#else
	const String adapterName = savedCANAdapter.description.empty() ? String(savedCANAdapter.name) : String(savedCANAdapter.description);
#endif

	switch (find_saved_can_adapter(devices, savedCANAdapter, match))
	{
		case CANAdapterMatchResult::Found:
		{
#ifdef ISOBUS_WINDOWSKVASERCANLIB_AVAILABLE
			if (nullptr != kvaserDriver)
			{
				kvaserDriver->reconfigure(std::stoi(match.name), kvaserDriver->get_bitrate());
			}
#endif
#ifdef ISOBUS_CANSUB_AVAILABLE
			if (nullptr != cansubDriver)
			{
				point_cansub_driver(*cansubDriver, match.name);
			}
#endif
#ifdef ISOBUS_WINDOWSCANDLELIGHT_AVAILABLE
			if (isCandleLight)
			{
				make_driver_for_adapter(driverIndex, match.name);
			}
#endif
#ifdef ISOBUS_AX141150_AVAILABLE
			if (isAX141150)
			{
				make_driver_for_adapter(driverIndex, match.name);
			}
#endif
#ifdef JUCE_LINUX
			if (nullptr != socketCANDriver)
			{
				socketCANDriver->set_name(match.name);
			}
#endif
			isobus::CANStackLogger::info("Using the CAN adapter " + can_interface_text(match.name, match.description));
			return true;
		}

		case CANAdapterMatchResult::Ambiguous:
		{
			reason = TRANS("Several connected CAN adapters could be the selected one, {adapter}. Select it again in the Configure menu.").replace("{adapter}", adapterName).toStdString();
			return false;
		}

		case CANAdapterMatchResult::NotFound:
		default:
		{
			reason = TRANS("The selected CAN adapter, {adapter}, is not listed as connected. Connect it, or select another one in the Configure menu.").replace("{adapter}", adapterName).toStdString();
			return false;
		}
	}
}

void ServerMainComponent::configure_diagnostic_protocol()
{
	using ECUIdentificationFields = isobus::DiagnosticProtocol::ECUIdentificationFields;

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

	report_universal_terminal_generation();
	diagnosticProtocol->ControlFunctionFunctionalitiesMessageInterface.set_minimum_control_function_option_state(isobus::ControlFunctionFunctionalities::MinimumControlFunctionOptions::SupportOfHeartbeatProducer, true);
}

void ServerMainComponent::report_universal_terminal_generation()
{
	using Functionalities = isobus::ControlFunctionFunctionalities::Functionalities;

	diagnosticProtocol->ControlFunctionFunctionalitiesMessageInterface.set_functionality_is_supported(Functionalities::UniversalTerminalServer, vtSettings.get_universal_terminal_generation(), true);
}

void ServerMainComponent::remember_claimed_address(std::uint8_t address)
{
	const auto name = String::toHexString(static_cast<juce::int64>(core.get_internal_control_function()->get_NAME().get_full_name()));

	if (claimedAddress.isVoid() || (static_cast<int>(claimedAddress) != address) || (claimedAddressName != name))
	{
		claimedAddress = static_cast<int>(address);
		claimedAddressName = name;
		// Not save_settings(), which would also save the number given with --vt-number
		Settings::save_claimed_address(address, name);
	}
}

void ServerMainComponent::on_repaint_event(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet)
{
	// A hidden working set's masks are rebuilt from its object tree when it is selected, so only its designator can change on screen
	if (core.get_active_working_set() == workingSet)
	{
		needToRepaint = true;
	}
	workingSetsToRedraw.insert(workingSet);
}

void ServerMainComponent::check_load_settings(std::shared_ptr<ValueTree> settings)
{
	int index = 0;
	auto child = settings->getChild(index);

	while (child.isValid())
	{
		if (Identifier("LanguageCommand") == child.getType())
		{
			auto &languageCommandInterface = core.get_language_command_interface();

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
				languageSelected = true;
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
				// ISO 11783-12 A.13 reserves "#", but the AEF database registers IDs as "<number>#<model>"
				ecuHardwareId = child.getProperty("HardwareID").toString().removeCharacters("*");
			}
			claimedAddress = child.getProperty("ClaimedAddress");
			claimedAddressName = child.getProperty("ClaimedAddressNAME").toString();
		}
		else if (Identifier("Compatibility") == child.getType())
		{
			if (!child.getProperty("Version").isVoid())
			{
				vtSettings.version = get_version_from_setting(static_cast<std::uint8_t>(static_cast<int>(child.getProperty("Version"))));
			}
		}
		else if (Identifier("Hardware") == child.getType())
		{
			if (!child.getProperty("SoftKeyDesignatorWidth").isVoid())
			{
				vtSettings.softKeys.keyWidth = static_cast<std::uint16_t>(static_cast<int>(child.getProperty("SoftKeyDesignatorWidth")));
			}
			if (!child.getProperty("SoftKeyDesignatorHeight").isVoid())
			{
				vtSettings.softKeys.keyHeight = static_cast<std::uint16_t>(static_cast<int>(child.getProperty("SoftKeyDesignatorHeight")));
			}
			if (!child.getProperty("SoftkeyColumnCount").isVoid())
			{
				vtSettings.softKeys.columnCount = std::max(1, static_cast<int>(child.getProperty("SoftkeyColumnCount")));
			}
			if (!child.getProperty("SoftkeyRowCount").isVoid())
			{
				vtSettings.softKeys.rowCount = std::max(1, static_cast<int>(child.getProperty("SoftkeyRowCount")));
			}
			if (!child.getProperty("DataMaskRenderAreaSize").isVoid())
			{
				vtSettings.dataMaskSize = static_cast<std::uint16_t>(static_cast<int>(child.getProperty("DataMaskRenderAreaSize")));
			}
#ifdef JUCE_WINDOWS
			if (!child.getProperty("TouCANSerial").isVoid())
			{
				std::static_pointer_cast<isobus::TouCANPlugin>(parentCANDrivers.at(2))->reconfigure(0, static_cast<std::uint32_t>(static_cast<int>(child.getProperty("TouCANSerial"))));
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
#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
			if (!child.getProperty("CANlinkAddress").isVoid())
			{
				std::static_pointer_cast<isobus::ProemionCANLinkInterface>(parentCANDrivers.at(CANLINK_DRIVER_INDEX))->set_interface(child.getProperty("CANlinkAddress").toString().toStdString());
			}
#endif

			if (!child.getProperty("CANDriver").isVoid())
			{
				auto index = static_cast<std::uint32_t>(static_cast<int>(child.getProperty("CANDriver")));

				if (index < parentCANDrivers.size())
				{
					// Main.cpp assigns driver 0 before the settings load, except on Windows
					if (nullptr != isobus::CANHardwareInterface::get_assigned_can_channel_frame_handler(0))
					{
						isobus::CANHardwareInterface::unassign_can_channel_frame_handler(0);
					}
					isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, parentCANDrivers.at(index));
					isobus::CANStackLogger::debug("CAN Driver selection loaded from config file.");

					load_saved_can_adapter(child, index);
				}
			}
			JuceManagedWorkingSetCache::set_softkey_mask_dimension_info(vtSettings.softKeys);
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
				vtSettings.saveIopBeforeParse = static_cast<int>(child.getProperty("SaveIopBeforeParse")) != 0;
			}
			else
			{
				vtSettings.saveIopBeforeParse = false;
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
				vtSettings.scalePoolsToDataMask = static_cast<bool>(static_cast<int>(child.getProperty("ScalePoolsToDataMask")));
			}

			if (!child.getProperty("FrameFirstInput").isVoid())
			{
				vtSettings.frameFirstInput = static_cast<bool>(static_cast<int>(child.getProperty("FrameFirstInput")));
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

	// Older settings can hold fewer keys than the version needs
	apply_soft_key_layout(vtSettings.softKeys.columnCount, vtSettings.softKeys.rowCount);
	update_ack_button_visibility();

	if (!autostart)
	{
		isobus::CANStackLogger::info("AutoStart is disabled. Waiting for user to start the CAN hardware interface.");
	}
}

void ServerMainComponent::apply_selected_language()
{
	core.get_language_command_interface().send_language_command();
	UILanguage::apply(core.get_language_command_interface().get_language_code());
	NumberComponent::set_decimal_symbol(core.get_language_command_interface().get_commanded_decimal_symbol());
	if (nullptr != diagnosticsWindow)
	{
		diagnosticsWindow->update_texts();
	}
	collapseButton.setButtonText(TRANS("Collapse"));
	menuItemsChanged();
	repaint();

	languageSelected = true;
	save_settings();
}

void ServerMainComponent::fill_country_code_from_language_selection()
{
	const auto *languageBox = popupMenu->getComboBoxComponent("Language Code");
	const String selected = languageBox->getText();

	// Typed text without a country, unlike a language picked from the list, leaves the country as it is
	if (selected.containsChar('-') || (0 != languageBox->getSelectedId()))
	{
		popupMenu->getTextEditor("Country Code")->setText(selected.fromFirstOccurrenceOf("-", false, false));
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
		skipToggle->toggle.setToggleState(updateIsSkipped, NotificationType::dontSendNotification);

		auto *updateBox = new AlertWindow(TRANS("Update Available"),
		                                  TRANS("Version {latest} is available. You are running {current}.").replace("{latest}", result.latestVersion).replace("{current}", ProjectInfo::versionString),
		                                  MessageBoxIconType::InfoIcon);
		// AlertWindow takes at most 70% of the screen and doesn't shrink its components, so a phone gets a narrower box with room for two lines
		const int skipToggleWidth = jmin(360, roundToInt(0.6f * static_cast<float>(updateBox->getParentWidth())));
		skipToggle->setSize(skipToggleWidth, (skipToggleWidth < 360) ? 40 : 24);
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
		const File settingsFile = Settings::get_settings_file();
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

		auto &languageCommandInterface = core.get_language_command_interface();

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
		compatibilitySettings.setProperty("Version", core.get_vt_version_byte(vtSettings.version), nullptr);
		hardwareSettings.setProperty("DataMaskRenderAreaSize", core.get_data_mask_area_size_x_pixels(), nullptr);
		hardwareSettings.setProperty("VT_Number", vtNumber, nullptr);
		hardwareSettings.setProperty("SoftKeyDesignatorWidth", vtSettings.softKeys.keyWidth, nullptr);
		hardwareSettings.setProperty("SoftKeyDesignatorHeight", vtSettings.softKeys.keyHeight, nullptr);
		hardwareSettings.setProperty("SoftkeyColumnCount", vtSettings.softKeys.columnCount, nullptr);
		hardwareSettings.setProperty("SoftkeyRowCount", vtSettings.softKeys.rowCount, nullptr);

#ifdef JUCE_WINDOWS
		hardwareSettings.setProperty("TouCANSerial", static_cast<int>(std::static_pointer_cast<isobus::TouCANPlugin>(parentCANDrivers.at(2))->get_serial_number()), nullptr);
#elif JUCE_LINUX
		hardwareSettings.setProperty("SocketCANInterface", String(std::static_pointer_cast<isobus::SocketCANInterface>(parentCANDrivers.at(0))->get_device_name()), nullptr);
#endif
#ifdef ISOBUS_PROEMIONCANLINK_AVAILABLE
		hardwareSettings.setProperty("CANlinkAddress", String(std::static_pointer_cast<isobus::ProemionCANLinkInterface>(parentCANDrivers.at(CANLINK_DRIVER_INDEX))->get_interface()), nullptr);
#endif

		if (0xFFFFFFFF != hardwareDriverIndex)
		{
			hardwareSettings.setProperty("CANDriver", static_cast<int>(hardwareDriverIndex), nullptr);

			// Saved with its driver, so a changed driver never gets another driver's adapter
			if (hardwareDriverIndex == get_saved_can_adapter_driver())
			{
				hardwareSettings.setProperty("CANAdapterName", String(savedCANAdapter.name), nullptr);
				hardwareSettings.setProperty("CANAdapterSerial", String(savedCANAdapter.serial), nullptr);
				hardwareSettings.setProperty("CANAdapterDescription", String(savedCANAdapter.description), nullptr);
				hardwareSettings.setProperty("CANAdapterVirtual", savedCANAdapter.isVirtual, nullptr);
			}
		}
		loggingSettings.setProperty("Level", static_cast<int>(isobus::CANStackLogger::get_log_level()), nullptr);
		// The viewport, because setViewedComponent() makes the logger itself visible
		loggingSettings.setProperty("Shown", static_cast<int>(loggerViewport.isVisible()), nullptr);
		loggingSettings.setProperty("SaveIopBeforeParse", static_cast<int>(vtSettings.saveIopBeforeParse), nullptr);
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
		controlSettings.setProperty("ScalePoolsToDataMask", vtSettings.scalePoolsToDataMask, nullptr);
		controlSettings.setProperty("FrameFirstInput", vtSettings.frameFirstInput, nullptr);
		controlSettings.setProperty("AlarmAckKey", alarmAckKeyCode, nullptr);
		controlSettings.setProperty("ShowAckButton", showAckButton, nullptr);
		controlSettings.setProperty("CheckForUpdates", checkForUpdatesOnStartup, nullptr);
		controlSettings.setProperty("LastUpdateCheck", lastUpdateCheck, nullptr);
		controlSettings.setProperty("SkippedUpdateVersion", skippedUpdateVersion, nullptr);
		identificationSettings.setProperty("PartNumber", ecuPartNumber, nullptr);
		identificationSettings.setProperty("SerialNumber", ecuSerialNumber, nullptr);
		identificationSettings.setProperty("HardwareID", ecuHardwareId, nullptr);
		if (!claimedAddress.isVoid())
		{
			identificationSettings.setProperty("ClaimedAddress", claimedAddress, nullptr);
			identificationSettings.setProperty("ClaimedAddressNAME", claimedAddressName, nullptr);
		}
		if (languageSelected)
		{
			settings.appendChild(languageCommandSettings, nullptr);
		}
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

ServerMainComponent::ScreenCaptureResult ServerMainComponent::screen_capture(std::uint8_t item, std::uint8_t path)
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

	if (static_cast<VTCore::ScreenCaptureItem>(item) != VTCore::ScreenCaptureItem::ScreenImage)
	{
		LOG_WARNING("[VT Server]: Only the 'Screen Image' (0) screen capture item is supported");
		ok = false;
		error |= static_cast<std::uint8_t>(VTCore::ScreenCaptureResponseErrorBit::UnsupportedItemRequest);
	}

	if (static_cast<VTCore::ScreenCapturePath>(path) != VTCore::ScreenCapturePath::VT_StorageOrRemovableMedia)
	{
		LOG_WARNING("[VT Server]: Only 'VT accessible storage/removable media' (1) screen capture path is supported");
		ok = false;
		error |= static_cast<std::uint8_t>(VTCore::ScreenCaptureResponseErrorBit::UnsupportedPathRequest);
	}

	if (!saveDir.exists())
	{
		if (!saveDir.createDirectory())
		{
			LOG_ERROR("[VT Server]: Failed to create screen capture directory: %s", saveDir.getFullPathName().toStdString().c_str());
			ok = false;
			error |= static_cast<std::uint8_t>(VTCore::ScreenCaptureResponseErrorBit::RemovableMediaUnavailable);
		}
	}

	if (!saveDir.isDirectory())
	{
		LOG_ERROR("[VT Server]: The screen capture path is not a directory: %s", saveDir.getFullPathName().toStdString().c_str());
		ok = false;
		error |= static_cast<std::uint8_t>(VTCore::ScreenCaptureResponseErrorBit::RemovableMediaUnavailable);
	}

	if (!ok)
	{
		return { error, 0 };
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
		error = static_cast<std::uint8_t>(VTCore::ScreenCaptureResponseErrorBit::RemovableMediaUnavailable);
		return { error, 0 };
	}

	const auto image = screen.capture_masks();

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

	error = ok ? 0 : static_cast<std::uint8_t>(VTCore::ScreenCaptureResponseErrorBit::AnyOtherError);
	return { error, static_cast<std::uint16_t>(saveFileIndex) };
}

int ServerMainComponent::minimum_height() const
{
	// Both areas are drawn at the data mask's height; soft key rows past it are clipped anyway
	return juce::roundToInt(core.get_data_mask_area_size_y_pixels() * display_scale());
}

double ServerMainComponent::display_scale() const
{
	if (!fitMasksToWindow)
	{
		return 1.0;
	}

	// The picker's floored scale is not part of the fit, so in a tiny window it may be slightly wider than assumed
	const int isoWidth = core.get_data_mask_area_size_x_pixels() + vtSettings.softKeys.total_width();
	const int isoHeight = core.get_data_mask_area_size_y_pixels();

	const int height = (fittingHeight > 0) ? fittingHeight : getHeight();

	if ((isoWidth <= 0) || (isoHeight <= 0) || (getWidth() <= 0) || (height <= 0))
	{
		return 1.0; // Not sized yet
	}

	// With a fitting height, the log is below the visible part
	const bool logBelowMasks = loggerViewport.isVisible() && (0 == fittingHeight);
	const int availableWidth = getWidth() - WorkingSetSelectorComponent::WIDTH;
	const int availableHeight = height -
	  juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight() -
	  (logBelowMasks ? LoggerComponent::HEIGHT : 0);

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

	if ((nullptr == window) || window->isKioskMode())
	{
		return;
	}

	const double maskScale = fitMasksToWindow ? MINIMUM_DISPLAY_SCALE : 1.0;
	const double pickerScale = fitMasksToWindow ? MINIMUM_WORKING_SET_SELECTOR_SCALE : 1.0;
	const int minimumWidth = juce::roundToInt(WorkingSetSelectorComponent::WIDTH * pickerScale) +
	  juce::roundToInt((core.get_data_mask_area_size_x_pixels() + vtSettings.softKeys.total_width()) * maskScale);
	const int minimumHeight = juce::LookAndFeel::getDefaultLookAndFeel().getDefaultMenuBarHeight() +
	  juce::roundToInt(core.get_data_mask_area_size_y_pixels() * maskScale);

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

void ServerMainComponent::set_fitting_height(int height)
{
	if (fittingHeight != height)
	{
		fittingHeight = height;
		resized();
	}
}

bool ServerMainComponent::is_log_shown() const
{
	return loggerViewport.isVisible();
}

void ServerMainComponent::show_dialog(juce::Component &dialog)
{
#if JUCE_ANDROID
	dialogStage.setInterceptsMouseClicks(false, true);
	addAndMakeVisible(dialogStage);
	dialogStage.addAndMakeVisible(dialog);
	shownDialog = &dialog;
	fit_dialog();
#else
	juce::ignoreUnused(dialog);
#endif
}

void ServerMainComponent::fit_dialog()
{
#if JUCE_ANDROID
	if ((nullptr == shownDialog) || (!shownDialog->isVisible()) || (shownDialog->getParentComponent() != &dialogStage))
	{
		return;
	}
	auto &dialog = *shownDialog;

	// AlertWindow cuts itself to its parent's height, so it's laid out in a tall stage, then scaled to fit
	constexpr int STAGE_HEIGHT = 4000;
	dialogStage.setTransform({});
	dialogStage.setBounds(0, 0, getWidth(), STAGE_HEIGHT);
	dialog.sendLookAndFeelChange(); // Lays the AlertWindow out again for the stage's height
	dialog.setTopLeftPosition((dialogStage.getWidth() - dialog.getWidth()) / 2, 0);

	auto visible = getLocalBounds();

	if (auto *viewport = findParentComponentOfClass<juce::Viewport>())
	{
		visible = viewport->getViewArea();
	}

	const auto area = visible.reduced(8).toFloat();
	const auto bounds = dialog.getBounds().toFloat();

	if (bounds.isEmpty() || area.isEmpty())
	{
		return;
	}

	// At the top, so the keyboard doesn't cover its text fields
	const float scale = juce::jmin(1.0f, area.getWidth() / bounds.getWidth(), area.getHeight() / bounds.getHeight());
	dialogStage.setTransform(juce::AffineTransform::scale(scale)
	                           .translated(area.getCentreX() - (bounds.getCentreX() * scale),
	                                       area.getY() - (bounds.getY() * scale)));
#endif
}

double ServerMainComponent::working_set_selector_scale() const
{
	return juce::jmax(MINIMUM_WORKING_SET_SELECTOR_SCALE, display_scale());
}

void ServerMainComponent::clear_iso_data()
{
	File isoDirectory(juce::String(core.get_iso_data_directory().u8string()));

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

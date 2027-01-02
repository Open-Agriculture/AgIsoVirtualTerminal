/*******************************************************************************
** @file       VTCore.cpp
** @author     Adrian Del Grosso, Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "VTCore.hpp"

#include "TractorLanguageRequest.hpp"
#include "VersionStorage.hpp"
#include "isobus/isobus/can_stack_logger.hpp"
#include "isobus/utility/system_timing.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>

constexpr std::uint8_t MAX_CODE_PLANE = 16;

// The WideChar minimum character set of VT version 4 and later (ISO 11783-6:2018 Table K.8)
constexpr std::array<std::array<std::uint16_t, 2>, 15> MINIMUM_WIDE_CHAR_RANGES = { { { 0x0020, 0x007E },
	                                                                                    { 0x00A0, 0x017E },
	                                                                                    { 0x02C6, 0x02C7 },
	                                                                                    { 0x02C9, 0x02C9 },
	                                                                                    { 0x02D8, 0x02DD },
	                                                                                    { 0x037E, 0x037E },
	                                                                                    { 0x0384, 0x038A },
	                                                                                    { 0x038C, 0x038C },
	                                                                                    { 0x038E, 0x03A1 },
	                                                                                    { 0x03A3, 0x03CE },
	                                                                                    { 0x0401, 0x040C },
	                                                                                    { 0x040E, 0x044F },
	                                                                                    { 0x0451, 0x045C },
	                                                                                    { 0x045E, 0x045F },
	                                                                                    { 0x20AC, 0x20AC } } };

VTCore::VTCore(std::shared_ptr<isobus::InternalControlFunction> serverControlFunction, VTCoreWindow &window, const std::filesystem::path &appDataDirectory) :
  VirtualTerminalServer(serverControlFunction), window(window), isoDataDirectory(appDataDirectory / "iso_data"), debugIopPath(appDataDirectory / "debug.iop")
{
	initialize();
	get_on_change_active_mask_event_dispatcher().add_listener([this](std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t workingSet, std::uint16_t newMask) { this->on_change_active_mask_callback(affectedWorkingSet, workingSet, newMask); });
	get_on_change_active_softkey_mask_event_dispatcher().add_listener([this](std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t mask, std::uint16_t newSoftKeyMask) { this->on_change_active_softkey_mask_callback(affectedWorkingSet, mask, newSoftKeyMask); });
	get_on_focus_object_event_dispatcher().add_listener([this](std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t objectID, bool openForInput) { this->on_focus_object_callback(affectedWorkingSet, objectID, openForInput); });
}

bool VTCore::get_is_enough_memory(std::uint32_t) const
{
	return true;
}

isobus::VirtualTerminalBase::VTVersion VTCore::get_version() const
{
	return settings.version;
}

std::uint8_t VTCore::get_number_of_navigation_soft_keys() const
{
	return 0;
}

std::uint8_t VTCore::get_soft_key_descriptor_x_pixel_width() const
{
	return settings.get_soft_key_descriptor_x_pixel_width();
}

std::uint8_t VTCore::get_soft_key_descriptor_y_pixel_height() const
{
	return settings.get_soft_key_descriptor_y_pixel_height();
}

std::uint8_t VTCore::get_number_of_possible_virtual_soft_keys_in_soft_key_mask() const
{
	return settings.get_number_of_possible_virtual_soft_keys_in_soft_key_mask();
}

std::uint8_t VTCore::get_number_of_physical_soft_keys() const
{
	return settings.get_number_of_physical_soft_keys();
}

std::uint16_t VTCore::get_data_mask_area_size_x_pixels() const
{
	return settings.get_data_mask_area_size();
}

std::uint16_t VTCore::get_data_mask_area_size_y_pixels() const
{
	return settings.get_data_mask_area_size();
}

std::uint8_t VTCore::get_supported_font_styles_bitfield() const
{
	return 0xFF;
}

void VTCore::suspend_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet,
                                 std::uint8_t errorCodes,
                                 std::uint16_t /*parentIDOfFaultingObject*/,
                                 std::uint16_t faultingObjectID,
                                 std::uint8_t /*objectPoolErrorCodes*/)
{
	window.show_operator_notice(workingSet, VTCoreWindow::OperatorNotice::ObjectPoolRejected, errorCodes, faultingObjectID);
}

isobus::VirtualTerminalBase::SupportedWideCharsErrorCode VTCore::get_supported_wide_chars(std::uint8_t codePlane,
                                                                                          std::uint16_t firstWideCharInInquiryRange,
                                                                                          std::uint16_t lastWideCharInInquiryRange,
                                                                                          std::uint8_t &numberOfRanges,
                                                                                          std::vector<std::uint8_t> &wideCharRangeArray)
{
	if (codePlane > MAX_CODE_PLANE)
	{
		return SupportedWideCharsErrorCode::ErrorInCodePlane;
	}
	if (firstWideCharInInquiryRange > lastWideCharInInquiryRange)
	{
		return SupportedWideCharsErrorCode::AnyOtherError;
	}

	numberOfRanges = 0;
	// Only plane 0 has characters every VT displays
	if (0 == codePlane)
	{
		for (const auto &range : MINIMUM_WIDE_CHAR_RANGES)
		{
			const auto first = std::max(range.front(), firstWideCharInInquiryRange);
			const auto last = std::min(range.back(), lastWideCharInInquiryRange);
			if (first <= last)
			{
				wideCharRangeArray.push_back(static_cast<std::uint8_t>(first & 0xFF));
				wideCharRangeArray.push_back(static_cast<std::uint8_t>(first >> 8));
				wideCharRangeArray.push_back(static_cast<std::uint8_t>(last & 0xFF));
				wideCharRangeArray.push_back(static_cast<std::uint8_t>(last >> 8));
				numberOfRanges++;
			}
		}
	}
	return static_cast<SupportedWideCharsErrorCode>(0);
}

std::vector<std::array<std::uint8_t, 7>> VTCore::get_versions(isobus::NAME clientNAME)
{
	std::vector<std::array<std::uint8_t, 7>> retVal;
	const auto storage = VersionStorage(isoDataDirectory, clientNAME);
	log_retired_versions(storage, 7, clientNAME);

	for (const auto &label : storage.get_labels(7))
	{
		std::array<std::uint8_t, 7> versionLabel;
		std::copy(label.begin(), label.end(), versionLabel.begin());
		retVal.push_back(versionLabel);
	}

	if (retVal.empty())
	{
		isobus::CANStackLogger::info("[VT Server]: No saved object pool data for client: " + VersionStorage::get_client_folder_name(clientNAME));
	}
	return retVal;
}

std::vector<std::uint8_t> VTCore::get_supported_objects() const
{
	// These are defined by ISO 11783-6 Table A.1 "Virtual terminal objects"
	std::vector<std::uint8_t> retVal = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 31, 32, 37, 38, 39 };

	if (settings.version >= VTVersion::Version6)
	{
		retVal.push_back(static_cast<std::uint8_t>(isobus::VirtualTerminalObjectType::WorkingSetSpecialControls));
	}
	return retVal;
}

std::vector<std::uint8_t> VTCore::load_version(const std::vector<std::uint8_t> &versionLabel, isobus::NAME clientNAME)
{
	return VersionStorage(isoDataDirectory, clientNAME).load(versionLabel);
}

bool VTCore::save_version(const std::vector<std::uint8_t> &objectPool, const std::vector<std::uint8_t> &versionLabel, isobus::NAME clientNAME)
{
	return VersionStorage(isoDataDirectory, clientNAME).save(objectPool, versionLabel);
}

bool VTCore::delete_version(const std::vector<std::uint8_t> &versionLabel, isobus::NAME clientNAME)
{
	return VersionStorage(isoDataDirectory, clientNAME).remove(versionLabel);
}

std::vector<std::array<std::uint8_t, 32>> VTCore::get_extended_versions(isobus::NAME clientNAME)
{
	std::vector<std::array<std::uint8_t, 32>> retVal;
	const auto storage = VersionStorage(isoDataDirectory, clientNAME);
	log_retired_versions(storage, 32, clientNAME);

	for (const auto &label : storage.get_labels(32))
	{
		std::array<std::uint8_t, 32> versionLabel;
		std::copy(label.begin(), label.end(), versionLabel.begin());
		retVal.push_back(versionLabel);
	}
	return retVal;
}

bool VTCore::delete_all_versions(std::uint8_t versionLabelLength, isobus::NAME clientNAME)
{
	return VersionStorage(isoDataDirectory, clientNAME).remove_all(versionLabelLength);
}

bool VTCore::delete_object_pool(isobus::NAME)
{
	return true;
}

void VTCore::handle_unexpected_working_set_shutdown(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, UnexpectedShutdownReason)
{
	// Without a pool, such as after Delete Object Pool, the shutdown is expected (AEFE 084, AEFE 099)
	if (nullptr != workingSet->get_working_set_object())
	{
		window.show_operator_notice(workingSet, VTCoreWindow::OperatorNotice::ConnectionLost, 0, isobus::NULL_OBJECT_ID);
	}
	stop_presenting_working_set(workingSet);
}

void VTCore::object_pool_parse_finished(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool success)
{
	managedWorkingSetIopLoadStateMap.erase(workingSet);
	window.update_drawn_working_sets(managedWorkingSetList);

	if (success)
	{
		rejectedWorkingSets.erase(workingSet);

		loadedNames.insert(VersionStorage::get_client_folder_name(workingSet->get_control_function()->get_NAME()));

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
				window.close_replaced_input_dialog(workingSet);
				const auto softKeyMask = get_soft_key_mask(workingSet->get_object_by_id(activeMaskID));
				if (softKeyMask != activeWorkingSetSoftkeyMaskObjectID)
				{
					activeWorkingSetSoftkeyMaskObjectID = softKeyMask;
					report_status();
				}
				window.repaint_data_and_soft_key_mask();
				window.update_ack_button_visibility();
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

void VTCore::select_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	// The operator leaves the assignment screen by choosing a working set
	if (!auxiliaryPageShown)
	{
		show_working_set(workingSet);
	}
}

bool VTCore::activate_requested_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	serverRunsMaskMacros = true;
	const bool activated = VirtualTerminalServer::activate_requested_working_set(workingSet);
	serverRunsMaskMacros = false;
	return activated;
}

void VTCore::show_working_set(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet)
{
	const auto position = std::find(managedWorkingSetList.begin(), managedWorkingSetList.end(), workingSet);
	change_selected_working_set(static_cast<std::uint8_t>(std::distance(managedWorkingSetList.begin(), position)));
}

void VTCore::show_first_working_set()
{
	for (std::size_t i = 0; (nullptr == activeWorkingSet) && (!auxiliaryPageShown) && (i < managedWorkingSetList.size()); i++)
	{
		const auto &nextWorkingSet = managedWorkingSetList.at(i);

		if ((isobus::VirtualTerminalServerManagedWorkingSet::ObjectPoolProcessingThreadState::Joined == nextWorkingSet->get_object_pool_processing_state()) &&
		    (0 == rejectedWorkingSets.count(nextWorkingSet)))
		{
			change_selected_working_set(static_cast<std::uint8_t>(i));
		}
	}
}

void VTCore::object_pool_deleted(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	stop_presenting_working_set(workingSet);
}

std::uint16_t VTCore::abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	return window.abort_input(workingSet);
}

std::uint8_t VTCore::get_user_layout_datamask_bg_color() const
{
	return 0;
}

std::uint8_t VTCore::get_user_layout_softkeymask_bg_color() const
{
	return 0;
}

void VTCore::on_update_needed()
{
	window.request_update();
}

void VTCore::identify_vt()
{
	for (const auto &ws : managedWorkingSetList)
	{
		if ((activeWorkingSetMasterAddress == ws->get_control_function()->get_address()) && is_alarm_mask(get_active_mask(ws)))
		{
			return;
		}
	}

	window.identify_vt();
}

void VTCore::screen_capture(std::uint8_t item, std::uint8_t path, std::shared_ptr<isobus::ControlFunction> requestor)
{
	const auto result = window.screen_capture(item, path);
	send_capture_screen_response(item, path, result.errorBits, result.imageId, requestor);
}

void VTCore::transferred_object_pool_parse_start(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const
{
	if (!settings.saveIopBeforeParse)
	{
		return;
	}

	LOG_INFO("[WS]: Saving IOP data to  %s before parsing", debugIopPath.u8string().c_str());
	std::ofstream fs(debugIopPath, std::ios::out | std::ios::binary);
	for (auto i = 0; i < workingSet->get_number_iop_files(); i++)
	{
		fs.write(reinterpret_cast<const char *>(workingSet->get_iop_raw_data(i).data()), static_cast<std::streamsize>(workingSet->get_iop_raw_data(i).size()));
	}
}

void VTCore::control_audio_signal(std::uint8_t activations,
                                  std::uint16_t frequencyHz,
                                  std::uint16_t onTimeMs,
                                  std::uint16_t offTimeMs,
                                  std::shared_ptr<isobus::ControlFunction> source)
{
	// The command replaces the sender's tone, and an On-time of 0 plays nothing (ISO 11783-6 F.10)
	const auto master = get_audio_working_set_master(source);

	if ((0 == activations) || (0 == onTimeMs))
	{
		if (master == audioSignalOwner)
		{
			stop_audio_signal();
		}
		return;
	}

	constexpr std::uint8_t DEFAULT_VOLUME_PERCENT = 100;
	const auto volume = audioVolumes.find(master);

	audioSignalOwner = master;
	audioSignalSender = source;
	audioSignalStart_ms = isobus::SystemTiming::get_timestamp_ms();
	audioSignalDuration_ms = static_cast<std::uint32_t>(activations) * (static_cast<std::uint32_t>(onTimeMs) + offTimeMs);
	window.play_audio_signal(activations, frequencyHz, onTimeMs, offTimeMs, (audioVolumes.end() != volume) ? volume->second : DEFAULT_VOLUME_PERCENT);
}

bool VTCore::get_is_audio_device_busy(std::shared_ptr<isobus::ControlFunction> source) const
{
	return window.is_alarm_sound_playing() || (is_audio_signal_playing() && (get_audio_working_set_master(source) != audioSignalOwner));
}

void VTCore::set_audio_volume(std::uint8_t volumePercent, std::shared_ptr<isobus::ControlFunction> source)
{
	const auto master = get_audio_working_set_master(source);

	audioVolumes[master] = volumePercent;
	if (is_audio_signal_playing() && (master == audioSignalOwner))
	{
		window.set_audio_signal_volume(volumePercent);
	}
}

std::shared_ptr<isobus::ControlFunction> VTCore::get_client_control_function_for_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) const
{
	const auto found = std::find(managedWorkingSetList.begin(), managedWorkingSetList.end(), workingSet);
	return (managedWorkingSetList.end() != found) ? workingSet->get_control_function() : nullptr;
}

VTSettings &VTCore::get_settings()
{
	return settings;
}

const std::filesystem::path &VTCore::get_iso_data_directory() const
{
	return isoDataDirectory;
}

void VTCore::change_selected_working_set(std::uint8_t index)
{
	const auto highestAlarmWorkingSet = get_highest_priority_alarm_working_set();

	// The highest priority alarm stays on screen until its owner changes the mask
	if ((index < managedWorkingSetList.size()) &&
	    ((nullptr == highestAlarmWorkingSet) || (highestAlarmWorkingSet == managedWorkingSetList.at(index))) &&
	    (nullptr != managedWorkingSetList.at(index)->get_working_set_object()) &&
	    (std::static_pointer_cast<isobus::WorkingSet>(managedWorkingSetList.at(index)->get_working_set_object())->get_selectable() ||
	     can_show_alarm(managedWorkingSetList.at(index))))
	{
		const auto &ws = managedWorkingSetList.at(index);
		const bool workingSetChanged = (activeWorkingSetMasterAddress != ws->get_control_function()->get_address());

		if (workingSetChanged && (nullptr != activeWorkingSet))
		{
			// While it is still the active working set, so a Change Active Mask in an On ESC macro hides and shows its masks
			escape_open_input(activeWorkingSet);
			process_macro(activeWorkingSet->get_working_set_object(), isobus::EventID::OnDeactivate, isobus::VirtualTerminalObjectType::WorkingSet, activeWorkingSet);
			// Read after the macros, as a Change Active Mask in them has already shown its new mask
			const auto hiddenWorkingSetObject = std::static_pointer_cast<isobus::WorkingSet>(activeWorkingSet->get_working_set_object());

			// Load Version clears the pool, and it stays empty if the stored one can't be parsed
			if ((!serverRunsMaskMacros) && (nullptr != hiddenWorkingSetObject))
			{
				const auto hiddenMask = activeWorkingSet->get_object_by_id(hiddenWorkingSetObject->get_active_mask());
				process_macro(hiddenMask, isobus::EventID::OnHide, isobus::VirtualTerminalObjectType::DataMask, activeWorkingSet);
				process_macro(hiddenMask, isobus::EventID::OnHide, isobus::VirtualTerminalObjectType::AlarmMask, activeWorkingSet);
			}
		}

		activeWorkingSetMasterAddress = ws->get_control_function()->get_address();

		const auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(ws->get_working_set_object());
		const std::uint16_t previousActiveMask = activeWorkingSetDataMaskObjectID;
		activeWorkingSetDataMaskObjectID = workingSetObject->get_active_mask();
		const auto activeMask = ws->get_object_by_id(activeWorkingSetDataMaskObjectID);
		activeWorkingSetSoftkeyMaskObjectID = get_soft_key_mask(activeMask);

		if ((nullptr != activeMask) && (isobus::VirtualTerminalObjectType::DataMask == activeMask->get_object_type()))
		{
			lastDataMaskWorkingSet = ws;
		}

		auxiliaryPageShown = false;
		window.show_active_mask(ws, false);
		activeWorkingSet = ws;
		window.update_ack_button_visibility();
		process_macro(ws->get_working_set_object(), isobus::EventID::OnActivate, isobus::VirtualTerminalObjectType::WorkingSet, ws);
		// A Change Active Mask in that macro already ran On Hide/On Show, and updates the display later
		const bool maskChangedByActivate = (activeWorkingSetDataMaskObjectID != workingSetObject->get_active_mask());

		report_status();

		if (!serverRunsMaskMacros && !maskChangedByActivate && (workingSetChanged || (previousActiveMask != activeWorkingSetDataMaskObjectID)))
		{
			if (!workingSetChanged)
			{
				process_macro(ws->get_object_by_id(previousActiveMask), isobus::EventID::OnHide, isobus::VirtualTerminalObjectType::DataMask, ws);
				process_macro(ws->get_object_by_id(previousActiveMask), isobus::EventID::OnHide, isobus::VirtualTerminalObjectType::AlarmMask, ws);
			}
			process_macro(ws->get_object_by_id(activeWorkingSetDataMaskObjectID), isobus::EventID::OnShow, isobus::VirtualTerminalObjectType::DataMask, ws);
			process_macro(ws->get_object_by_id(activeWorkingSetDataMaskObjectID), isobus::EventID::OnShow, isobus::VirtualTerminalObjectType::AlarmMask, ws);
		}
		update_alarm_sound();
	}
}

bool VTCore::is_active_alarm_mask() const
{
	for (const auto &ws : managedWorkingSetList)
	{
		if ((nullptr != ws->get_control_function()) &&
		    (activeWorkingSetMasterAddress == ws->get_control_function()->get_address()))
		{
			return is_alarm_mask(ws->get_object_by_id(activeWorkingSetDataMaskObjectID));
		}
	}

	return false;
}

const std::set<std::string> &VTCore::get_loaded_names() const
{
	return loadedNames;
}

void VTCore::set_button_held(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID, std::uint16_t maskObjectID, std::uint8_t keyCode, HeldKind kind)
{
	const HeldButtonData buttonData(workingSet, objectID, maskObjectID, keyCode, kind);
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

void VTCore::release_held_buttons(HeldKind kind, ReleaseReason reason)
{
	const auto releasedButtons = std::stable_partition(heldButtons.begin(), heldButtons.end(), [kind](const HeldButtonData &button) { return kind != button.kind; });
	std::for_each(releasedButtons, heldButtons.end(), [this, reason](const HeldButtonData &button) {
		const bool sendAborted = (ReleaseReason::Aborted == reason) && are_both_version_4_or_later(button.associatedWorkingSet);
		send_held_button_activation(button, sendAborted ? KeyActivationCode::ButtonPressAborted : KeyActivationCode::ButtonUnlatchedOrReleased);
	});
	heldButtons.erase(releasedButtons, heldButtons.end());
}

void VTCore::repeat_held_buttons()
{
	if (!has_loaded_object_pool())
	{
		return;
	}

	for (auto &heldButton : heldButtons)
	{
		if (isobus::SystemTiming::time_expired_ms(heldButton.timestamp_ms, 200) &&
		    send_held_button_activation(heldButton, KeyActivationCode::ButtonStillHeld))
		{
			heldButton.timestamp_ms = isobus::SystemTiming::get_timestamp_ms();
		}
	}
}

void VTCore::send_alarm_ack_command(KeyActivationCode activationCode)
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

	for (const auto &ws : managedWorkingSetList)
	{
		if (activeWorkingSetMasterAddress == ws->get_control_function()->get_address())
		{
			const auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(ws->get_working_set_object());

			// Load Version clears the pool until the stored one is parsed. A press that isn't sent must not leave a release behind
			if (nullptr != workingSetObject)
			{
				alarmAckKeyMaskId = workingSetObject->get_active_mask();
				alarmAckKeyWs = ws->get_control_function();
				send_soft_key_activation_message(activationCode, isobus::NULL_OBJECT_ID, alarmAckKeyMaskId, 0, alarmAckKeyWs);
			}
			return;
		}
	}
}

bool VTCore::has_loaded_object_pool() const
{
	return std::any_of(managedWorkingSetList.begin(), managedWorkingSetList.end(), [](const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &ws) {
		return isobus::VirtualTerminalServerManagedWorkingSet::ObjectPoolProcessingThreadState::Joined == ws->get_object_pool_processing_state();
	});
}

std::set<std::string> VTCore::get_working_set_languages() const
{
	std::set<std::string> languages;

	for (const auto &workingSet : managedWorkingSetList)
	{
		const auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(workingSet->get_working_set_object());

		if (nullptr == workingSetObject)
		{
			continue;
		}

		std::shared_ptr<isobus::WorkingSetSpecialControlsObject> specialControls;

		for (const auto &object : workingSet->get_object_tree())
		{
			if ((settings.version >= VTVersion::Version6) && (isobus::VirtualTerminalObjectType::WorkingSetSpecialControls == object.second->get_object_type()))
			{
				specialControls = std::static_pointer_cast<isobus::WorkingSetSpecialControlsObject>(object.second);
			}
		}

		if ((nullptr != specialControls) && !specialControls->get_language_codes().empty())
		{
			for (const auto &pair : specialControls->get_language_codes())
			{
				add_language(languages, pair.languageCode, pair.countryCode);
			}
		}
		else
		{
			for (const auto &code : workingSetObject->get_language_codes())
			{
				add_language(languages, code, "");
			}
		}
	}
	return languages;
}

bool VTCore::update_object_pool_transfers()
{
	bool hasIopLoadInProgress = false;

	for (const auto &ws : managedWorkingSetList)
	{
		check_transfer_progress(ws);

		if ((isobus::VirtualTerminalServerManagedWorkingSet::ObjectPoolProcessingThreadState::Joined != ws->get_object_pool_processing_state()) &&
		    ws->is_object_pool_transfer_in_progress())
		{
			if (!managedWorkingSetIopLoadStateMap[ws])
			{
				window.update_drawn_working_sets(managedWorkingSetList);
				managedWorkingSetIopLoadStateMap[ws] = true;
			}
			else
			{
				hasIopLoadInProgress = true;
			}
		}
	}
	return hasIopLoadInProgress;
}

void VTCore::check_transfer_progress(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet)
{
	if (isobus::VirtualTerminalServerManagedWorkingSet::ObjectPoolProcessingThreadState::None != workingSet->get_object_pool_processing_state())
	{
		transferProgress.erase(workingSet);
		return;
	}

	// Counts running TP and ETP sessions too, so it can fall back to 0 % when a session breaks
	const float percentage = workingSet->iop_load_percentage();
	if ((percentage <= 0.0f) && (0 == transferProgress.count(workingSet)))
	{
		return;
	}

	const auto entry = transferProgress.emplace(workingSet, TransferProgress());
	auto &progress = entry.first->second;
	if (entry.second || (percentage != progress.percentage))
	{
		progress.percentage = percentage;
		progress.timestamp_ms = isobus::SystemTiming::get_timestamp_ms();
		progress.reported = false;
	}
	else if ((!progress.reported) && isobus::SystemTiming::time_expired_ms(progress.timestamp_ms, TRANSFER_ABORT_TIMEOUT_MS))
	{
		progress.reported = true;
		window.show_operator_notice(workingSet, VTCoreWindow::OperatorNotice::ObjectPoolTransferAborted, 0, isobus::NULL_OBJECT_ID);
	}
}

void VTCore::press_pointing_event(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::shared_ptr<isobus::VTObject> mask, std::uint16_t x, std::uint16_t y)
{
	release_pointing_event();
	pointingWorkingSet = workingSet;
	pointingMask = mask;
	pointingX = x;
	pointingY = y;
	send_pointing_event(KeyActivationCode::ButtonPressedOrLatched);
	process_macro(mask, isobus::EventID::OnPointingEventPress, isobus::VirtualTerminalObjectType::DataMask, workingSet);
}

void VTCore::release_pointing_event()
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

void VTCore::repeat_pointing_event()
{
	if ((nullptr != pointingWorkingSet) && isobus::SystemTiming::time_expired_ms(pointingTimestamp_ms, 200))
	{
		send_pointing_event(KeyActivationCode::ButtonStillHeld);
	}
}

void VTCore::focus_touched_object(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::shared_ptr<isobus::VTObject> object, bool openForInput)
{
	// Below version 4 a Button or Key can't be selected, so the focus stays where it is
	if ((nullptr == workingSet) || (!can_report_focus(workingSet, object)))
	{
		return;
	}
	const auto destination = get_client_control_function_for_working_set(workingSet);
	const std::uint16_t previousID = workingSet->get_object_focus();
	const bool focusMoved = (previousID != object->get_id());

	if (focusMoved && (isobus::NULL_OBJECT_ID != previousID))
	{
		const auto previous = workingSet->get_object_by_id(previousID);

		if (can_report_focus(workingSet, previous))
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

	// Opening an object that already has focus runs no selection macro
	if (focusMoved)
	{
		process_macro(object, isobus::EventID::OnInputFieldSelection, object->get_object_type(), workingSet);
	}
	onRepaintEventDispatcher.call(workingSet);
}

void VTCore::drop_touched_focus(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t reportedObjectID)
{
	// A focus the working set set with Select Input Object is its own to keep
	if ((nullptr == workingSet) || (touchedFocusWorkingSet.lock() != workingSet) || (workingSet->get_object_focus() != touchedFocusObjectID))
	{
		return;
	}

	if ((reportedObjectID != touchedFocusObjectID) && can_report_focus(workingSet, workingSet->get_object_by_id(touchedFocusObjectID)))
	{
		send_select_input_object_message(touchedFocusObjectID, false, false, get_client_control_function_for_working_set(workingSet));
	}
	workingSet->set_object_focus(isobus::NULL_OBJECT_ID);
	touchedFocusWorkingSet.reset();
	touchedFocusObjectID = isobus::NULL_OBJECT_ID;
}

VTCore::HeldButtonData::HeldButtonData(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID, std::uint16_t maskObjectID, std::uint8_t keyCode, HeldKind kind) :
  associatedWorkingSet(workingSet),
  timestamp_ms(isobus::SystemTiming::get_timestamp_ms()),
  buttonObjectID(objectID),
  activeMaskObjectID(maskObjectID),
  buttonKeyCode(keyCode),
  kind(kind)
{
}

bool VTCore::HeldButtonData::operator==(const HeldButtonData &other) const
{
	return ((other.activeMaskObjectID == activeMaskObjectID) &&
	        (other.associatedWorkingSet == associatedWorkingSet) &&
	        (other.buttonObjectID == buttonObjectID) &&
	        (other.buttonKeyCode == buttonKeyCode));
}

void VTCore::on_change_active_mask_callback(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t, std::uint16_t newMask)
{
	// Deferred until the command's macros have run, as On Change Active Mask can change the mask again
	window.post([this, affectedWorkingSet, newMask]() { change_active_mask(affectedWorkingSet, newMask); });
}

// The VT server runs the macros of a Change Active Mask command itself: On Change Active Mask of the Working Set,
// and On Hide/On Show of the old and new mask and their Soft Key Masks. This only updates the display.
void VTCore::change_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t newMask)
{
	// A deferred call can arrive after the working set shut down or deleted its pool
	if ((isobus::VirtualTerminalServerManagedWorkingSet::ObjectPoolProcessingThreadState::Joined != affectedWorkingSet->get_object_pool_processing_state()) ||
	    (nullptr == affectedWorkingSet->get_working_set_object()) ||
	    (managedWorkingSetList.end() == std::find(managedWorkingSetList.begin(), managedWorkingSetList.end(), affectedWorkingSet)))
	{
		return;
	}

	const auto newActiveMask = affectedWorkingSet->get_object_by_id(newMask);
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
				show_working_set(workingSetToSelect);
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
		window.show_active_mask(activeWorkingSet, maskReplaced);
		activeWorkingSetSoftkeyMaskObjectID = get_soft_key_mask(newActiveMask);

		if (maskReplaced)
		{
			activeWorkingSetDataMaskObjectID = newMask;

			report_status();
		}

		window.update_ack_button_visibility();
		update_alarm_sound();

		if ((nullptr != newActiveMask) && (isobus::VirtualTerminalObjectType::DataMask == newActiveMask->get_object_type()))
		{
			lastDataMaskWorkingSet = activeWorkingSet;
		}
	}
}

void VTCore::on_change_active_softkey_mask_callback(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t mask, std::uint16_t newSoftKeyMask)
{
	// Deferred like the mask changes, so both reach the display in command order
	window.post([this, affectedWorkingSet, mask, newSoftKeyMask]() { change_active_softkey_mask(affectedWorkingSet, mask, newSoftKeyMask); });
}

void VTCore::change_active_softkey_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t mask, std::uint16_t newSoftKeyMask)
{
	if ((nullptr == affectedWorkingSet) || (affectedWorkingSet != activeWorkingSet))
	{
		return;
	}

	// The Working Set may already name a later mask whose display change is still queued.
	if ((mask != activeWorkingSetDataMaskObjectID) || (nullptr == affectedWorkingSet->get_working_set_object()))
	{
		return;
	}

	const bool maskReplaced = (newSoftKeyMask != activeWorkingSetSoftkeyMaskObjectID);
	activeWorkingSetSoftkeyMaskObjectID = newSoftKeyMask;
	window.show_active_soft_key_mask(affectedWorkingSet, maskReplaced);

	report_status();
}

void VTCore::on_focus_object_callback(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t objectID, bool openForInput)
{
	// The response, sent when this returns, says "opened for edit" only while the mark is set (ISO 11783-6 F.6)
	if (openForInput && (nullptr != affectedWorkingSet) && !can_open_input(affectedWorkingSet, objectID))
	{
		affectedWorkingSet->set_object_open_for_input(isobus::NULL_OBJECT_ID);
	}

	// Deferred like the mask changes, so an input on a newly shown mask is found
	window.post([this, affectedWorkingSet, objectID, openForInput]() { focus_object(affectedWorkingSet, objectID, openForInput); });
}

std::uint16_t VTCore::find_first_input(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t maskID)
{
	const auto mask = (nullptr != workingSet) ? workingSet->get_object_by_id(maskID) : nullptr;
	std::set<std::uint16_t> visited;

	// Alarm masks are left alone
	if ((nullptr == mask) || (isobus::VirtualTerminalObjectType::DataMask != mask->get_object_type()))
	{
		return isobus::NULL_OBJECT_ID;
	}
	visited.insert(maskID);
	return find_first_child_input(workingSet, mask, visited);
}

std::uint16_t VTCore::find_first_input(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t objectID, std::set<std::uint16_t> &visited)
{
	const auto object = ((isobus::NULL_OBJECT_ID != objectID) && visited.insert(objectID).second) ? workingSet->get_object_by_id(objectID) : nullptr;
	bool isInput = false;
	std::uint16_t retVal = isobus::NULL_OBJECT_ID;

	if (nullptr == object)
	{
		return retVal;
	}

	switch (object->get_object_type())
	{
		case isobus::VirtualTerminalObjectType::InputBoolean:
		{
			isInput = std::static_pointer_cast<isobus::InputBoolean>(object)->get_enabled();
		}
		break;

		case isobus::VirtualTerminalObjectType::InputString:
		{
			isInput = std::static_pointer_cast<isobus::InputString>(object)->get_enabled();
		}
		break;

		case isobus::VirtualTerminalObjectType::InputNumber:
		{
			isInput = std::static_pointer_cast<isobus::InputNumber>(object)->get_option2(isobus::InputNumber::Options2::Enabled);
		}
		break;

		case isobus::VirtualTerminalObjectType::InputList:
		{
			// A tap on a list with no item opens nothing, so its frame would never go
			isInput = std::static_pointer_cast<isobus::InputList>(object)->get_option(isobus::InputList::Options::Enabled) && has_selectable_item(workingSet, object);
		}
		break;

		case isobus::VirtualTerminalObjectType::Container:
		{
			if (!std::static_pointer_cast<isobus::Container>(object)->get_hidden())
			{
				retVal = find_first_child_input(workingSet, object, visited);
			}
		}
		break;

		case isobus::VirtualTerminalObjectType::ObjectPointer:
		{
			retVal = find_first_input(workingSet, std::static_pointer_cast<isobus::ObjectPointer>(object)->get_value(), visited);
		}
		break;

		case isobus::VirtualTerminalObjectType::OutputList:
		{
			// Only the shown item can be tapped
			const auto list = std::static_pointer_cast<isobus::OutputList>(object);
			const std::uint32_t index = get_output_list_index(*list, workingSet);

			if (index < list->get_number_children())
			{
				retVal = find_first_input(workingSet, list->get_child_id(static_cast<std::uint16_t>(index)), visited);
			}
		}
		break;

		default:
			break; // Buttons already look tappable, and other objects hold no input fields
	}
	return isInput ? objectID : retVal;
}

std::uint16_t VTCore::find_first_child_input(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, const std::shared_ptr<isobus::VTObject> &object, std::set<std::uint16_t> &visited)
{
	std::uint16_t retVal = isobus::NULL_OBJECT_ID;

	for (std::uint16_t i = 0; (i < object->get_number_children()) && (isobus::NULL_OBJECT_ID == retVal); i++)
	{
		retVal = find_first_input(workingSet, object->get_child_id(i), visited);
	}
	return retVal;
}

std::uint32_t VTCore::get_output_list_index(const isobus::OutputList &list, const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet)
{
	std::uint32_t selectedIndex = list.get_value();
	const auto variable = std::dynamic_pointer_cast<isobus::NumberVariable>(workingSet->get_object_by_id(list.get_variable_reference()));

	if (nullptr != variable)
	{
		selectedIndex = variable->get_value();
	}
	return selectedIndex;
}

bool VTCore::has_selectable_item(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, const std::shared_ptr<isobus::VTObject> &list)
{
	bool retVal = false;

	for (std::uint16_t i = 0; (i < list->get_number_children()) && !retVal; i++)
	{
		retVal = (nullptr != workingSet->get_object_by_id(list->get_child_id(i)));
	}
	return retVal;
}

bool VTCore::can_open_input(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t objectID) const
{
	// Only the shown working set's inputs have an editor, and an Input Boolean has none
	const auto object = (workingSet == activeWorkingSet) ? workingSet->get_object_by_id(objectID) : nullptr;
	bool canOpen = false;

	if (nullptr != object)
	{
		switch (object->get_object_type())
		{
			case isobus::VirtualTerminalObjectType::InputNumber:
			case isobus::VirtualTerminalObjectType::InputString:
			{
				canOpen = true;
			}
			break;

			case isobus::VirtualTerminalObjectType::InputList:
			{
				canOpen = has_selectable_item(workingSet, object);
			}
			break;

			default:
				break;
		}
	}
	return canOpen;
}

void VTCore::focus_object(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t objectID, bool openForInput)
{
	// Another working set's focus shows when it becomes active
	if ((nullptr == affectedWorkingSet) || (affectedWorkingSet != activeWorkingSet))
	{
		return;
	}

	// An ESC after the command has already closed it
	if (openForInput && (isobus::NULL_OBJECT_ID != objectID) && (objectID == affectedWorkingSet->get_object_open_for_input()))
	{
		// The command may have shown the input's container
		window.repaint_data_and_soft_key_mask();
		window.open_input(affectedWorkingSet, objectID);
	}
}

// VT version 6 lets a working set that is not selectable show alarms.
// The working set has to be version 6 too, but the stack doesn't keep the version it reports.
bool VTCore::can_show_alarm(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const
{
	const auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(workingSet->get_working_set_object());

	return (nullptr != workingSetObject) &&
	  is_alarm_mask(get_active_mask(workingSet)) &&
	  (workingSetObject->get_selectable() || (6 <= get_vt_version_byte(get_version())));
}

// Resending the same alarm mask keeps its place in the queue
void VTCore::record_alarm_activation(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t mask)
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
std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> VTCore::get_highest_priority_alarm_working_set() const
{
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> retVal;
	std::shared_ptr<isobus::AlarmMask> highestAlarm;
	std::uint32_t highestAlarmOrder = 0;

	for (const auto &activation : alarmActivationOrder)
	{
		if (can_show_alarm(activation.first) && (0 == rejectedWorkingSets.count(activation.first)))
		{
			const auto alarm = std::static_pointer_cast<isobus::AlarmMask>(get_active_mask(activation.first));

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

void VTCore::show_highest_priority_alarm()
{
	const auto highestAlarmWorkingSet = get_highest_priority_alarm_working_set();

	if ((nullptr != highestAlarmWorkingSet) && (highestAlarmWorkingSet != activeWorkingSet))
	{
		show_working_set(highestAlarmWorkingSet);
	}
}

void VTCore::show_auxiliary_page()
{
	if (auxiliaryPageShown || (nullptr != get_highest_priority_alarm_working_set()))
	{
		return;
	}

	release_pointing_event();
	release_held_buttons(HeldKind::SoftKey, ReleaseReason::Aborted);
	release_held_buttons(HeldKind::Button, ReleaseReason::Aborted);
	auxiliaryPageShown = true;

	if (nullptr != activeWorkingSet)
	{
		escape_open_input(activeWorkingSet);
		process_macro(get_active_mask(activeWorkingSet), isobus::EventID::OnHide, isobus::VirtualTerminalObjectType::DataMask, activeWorkingSet);

		// An alarm from those macros takes the screen back
		if (auxiliaryPageShown)
		{
			// A VT screen that covers the masks leaves the VT without an owner (ISO 11783-6 G.2)
			clear_active_working_set();
		}
	}
}

void VTCore::close_auxiliary_page()
{
	if (auxiliaryPageShown)
	{
		const auto previous = std::find(managedWorkingSetList.begin(), managedWorkingSetList.end(), lastDataMaskWorkingSet);
		auxiliaryPageShown = false;

		if ((managedWorkingSetList.end() != previous) && (0 == rejectedWorkingSets.count(*previous)))
		{
			show_working_set(*previous);
		}
		show_first_working_set();
	}
}

bool VTCore::get_is_auxiliary_page_shown() const
{
	return auxiliaryPageShown;
}

const std::vector<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> &VTCore::get_working_sets() const
{
	return managedWorkingSetList;
}

void VTCore::clear_active_working_set()
{
	const auto workingSet = activeWorkingSet;
	const auto hiddenMask = workingSet->get_object_by_id(activeWorkingSetDataMaskObjectID);

	// Cleared first, because a macro can select a working set again
	activeWorkingSet = nullptr;
	activeWorkingSetMasterAddress = isobus::NULL_CAN_ADDRESS;
	activeWorkingSetDataMaskObjectID = isobus::NULL_OBJECT_ID;
	activeWorkingSetSoftkeyMaskObjectID = isobus::NULL_OBJECT_ID;
	window.working_set_cleared();
	window.update_ack_button_visibility();
	process_macro(hiddenMask, isobus::EventID::OnHide, isobus::VirtualTerminalObjectType::AlarmMask, workingSet);
	process_macro(workingSet->get_working_set_object(), isobus::EventID::OnDeactivate, isobus::VirtualTerminalObjectType::WorkingSet, workingSet);

	report_status();
	update_alarm_sound();
}

void VTCore::escape_open_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	const std::uint16_t openForInput = workingSet->get_object_open_for_input();

	if (isobus::NULL_OBJECT_ID != openForInput)
	{
		send_esc_message(openForInput, 0, workingSet->get_control_function());
		const auto input = workingSet->get_object_by_id(abort_input(workingSet));
		// Not opened yet, so no dialog cleared it
		workingSet->set_object_open_for_input(isobus::NULL_OBJECT_ID);

		if (nullptr != input)
		{
			process_macro(input, isobus::EventID::OnESC, input->get_object_type(), workingSet);
		}
	}
}

void VTCore::update_alarm_sound()
{
	const auto displayedMask = ((nullptr != activeWorkingSet) && (0 == rejectedWorkingSets.count(activeWorkingSet))) ? activeWorkingSet->get_object_by_id(activeWorkingSetDataMaskObjectID) : nullptr;
	const auto displayedAlarmMask = is_alarm_mask(displayedMask) ? displayedMask : nullptr;

	if (displayedAlarmMask != soundedAlarmMask)
	{
		soundedAlarmMask = displayedAlarmMask;

		const auto signal = (nullptr != soundedAlarmMask) ? std::static_pointer_cast<isobus::AlarmMask>(soundedAlarmMask)->get_signal_priority() : isobus::AlarmMask::AcousticSignal::None;

		if (nullptr != soundedAlarmMask)
		{
			window.on_alarm_shown();
		}

		// Only one sound plays at a time, so an audible alarm ends the tone (ISO 11783-6 4.6.14)
		if ((isobus::AlarmMask::AcousticSignal::None != signal) && is_audio_signal_playing())
		{
			send_control_audio_signal_termination(audioSignalSender);
			stop_audio_signal();
		}
		window.set_alarm_sound(signal);
	}
}

bool VTCore::is_audio_signal_playing() const
{
	return (nullptr != audioSignalOwner) && !isobus::SystemTiming::time_expired_ms(audioSignalStart_ms, audioSignalDuration_ms);
}

std::shared_ptr<isobus::ControlFunction> VTCore::get_audio_working_set_master(const std::shared_ptr<isobus::ControlFunction> &source) const
{
	const auto master = get_working_set_master_of_member(source);
	return (nullptr != master) ? master : source;
}

void VTCore::stop_audio_signal()
{
	audioSignalOwner.reset();
	audioSignalSender.reset();
	window.stop_audio_signal();
}

void VTCore::report_status()
{
	statusMessageTimestamp_ms = send_status_message() ? isobus::SystemTiming::get_timestamp_ms() : 0;
}

void VTCore::stop_presenting_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	rejectedWorkingSets.erase(workingSet);
	alarmActivationOrder.erase(workingSet);
	transferProgress.erase(workingSet);
	if (lastDataMaskWorkingSet == workingSet)
	{
		lastDataMaskWorkingSet.reset();
	}
	const auto removedButtons = std::stable_partition(heldButtons.begin(), heldButtons.end(), [&workingSet](const HeldButtonData &button) { return workingSet != button.associatedWorkingSet; });
	std::for_each(removedButtons, heldButtons.end(), [this](const HeldButtonData &button) { send_held_button_activation(button, KeyActivationCode::ButtonUnlatchedOrReleased); });
	heldButtons.erase(removedButtons, heldButtons.end());
	if (pointingWorkingSet == workingSet)
	{
		pointingWorkingSet.reset();
		pointingMask.reset();
	}
	if (workingSet->get_control_function() == audioSignalOwner)
	{
		stop_audio_signal();
	}
	audioVolumes.erase(workingSet->get_control_function());
	window.on_working_set_disconnect(workingSet);

	// The stack already cleared activeWorkingSet if this one was active
	show_highest_priority_alarm();

	show_first_working_set();
	window.update_drawn_working_sets(managedWorkingSetList);
	window.update_ack_button_visibility();
	update_alarm_sound();
}

bool VTCore::send_held_button_activation(const HeldButtonData &button, KeyActivationCode activationCode)
{
	if (HeldKind::SoftKey == button.kind)
	{
		return send_soft_key_activation_message(activationCode,
		                                        button.buttonObjectID,
		                                        button.activeMaskObjectID,
		                                        button.buttonKeyCode,
		                                        button.associatedWorkingSet->get_control_function());
	}
	return send_button_activation_message(activationCode,
	                                      button.buttonObjectID,
	                                      button.activeMaskObjectID,
	                                      button.buttonKeyCode,
	                                      button.associatedWorkingSet->get_control_function());
}

void VTCore::send_pointing_event(KeyActivationCode touchState)
{
	// The stack leaves out what the reported VT version can't carry
	send_pointing_event_message(touchState, pointingX, pointingY, pointingMask->get_id(), pointingWorkingSet->get_control_function());
	pointingTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
}

bool VTCore::are_both_version_4_or_later(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const
{
	constexpr std::uint8_t VERSION_2_OR_OLDER = 0xFF;
	const std::uint8_t clientVersion = workingSet->get_working_set_version();

	return (settings.version >= VTVersion::Version4) && (4 <= clientVersion) && (VERSION_2_OR_OLDER != clientVersion);
}

bool VTCore::can_report_focus(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, const std::shared_ptr<isobus::VTObject> &object) const
{
	return (nullptr != object) &&
	  (are_both_version_4_or_later(workingSet) ||
	   ((isobus::VirtualTerminalObjectType::Button != object->get_object_type()) && (isobus::VirtualTerminalObjectType::Key != object->get_object_type())));
}

// A version saved in several files by an older version may have grown on every Store after a Load (#271)
void VTCore::log_retired_versions(const VersionStorage &storage, std::size_t labelLength, isobus::NAME clientNAME)
{
	for (const auto &label : storage.get_retired_labels(labelLength))
	{
		isobus::CANStackLogger::info("[VT Server]: Not offering version \"" + std::string(label.begin(), label.end()) + "\" of client " + VersionStorage::get_client_folder_name(clientNAME) +
		                             ", an older version stored it in several files. The client has to upload its object pool again.");
	}
}

bool VTCore::is_alarm_mask(const std::shared_ptr<isobus::VTObject> &mask)
{
	return (nullptr != mask) && (isobus::VirtualTerminalObjectType::AlarmMask == mask->get_object_type());
}

std::shared_ptr<isobus::VTObject> VTCore::get_active_mask(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet)
{
	std::shared_ptr<isobus::VTObject> retVal;
	const auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(workingSet->get_working_set_object());

	if (nullptr != workingSetObject)
	{
		retVal = workingSet->get_object_by_id(workingSetObject->get_active_mask());
	}
	return retVal;
}

std::uint16_t VTCore::get_soft_key_mask(const std::shared_ptr<isobus::VTObject> &mask)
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

void VTCore::add_language(std::set<std::string> &languages, const std::string &language, const std::string &country)
{
	if (TractorLanguageRequest::is_letter_code(language))
	{
		const std::string code = TractorLanguageRequest::convert_letter_case(language, false);

		languages.insert(TractorLanguageRequest::is_letter_code(country) ? (code + "-" + TractorLanguageRequest::convert_letter_case(country, true)) : code);
	}
}

/*******************************************************************************
** @file       VTCore.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "VTCore.hpp"

#include "VersionStorage.hpp"
#include "isobus/isobus/can_stack_logger.hpp"

#include <algorithm>
#include <fstream>

VTCore::VTCore(std::shared_ptr<isobus::InternalControlFunction> serverControlFunction, VTCoreWindow &window, const std::filesystem::path &appDataDirectory) :
  VirtualTerminalServer(serverControlFunction), window(window), isoDataDirectory(appDataDirectory / "iso_data"), debugIopPath(appDataDirectory / "debug.iop")
{
	initialize();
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

void VTCore::suspend_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> /*workingSet*/,
                                 std::uint8_t /*errorCodes*/,
                                 std::uint16_t /*parentIDOfFaultingObject*/,
                                 std::uint16_t /*faultingObjectID*/,
                                 std::uint8_t /*objectPoolErrorCodes*/)
{
}

isobus::VirtualTerminalBase::SupportedWideCharsErrorCode VTCore::get_supported_wide_chars(std::uint8_t,
                                                                                          std::uint16_t,
                                                                                          std::uint16_t,
                                                                                          std::uint8_t &,
                                                                                          std::vector<std::uint8_t> &)
{
	return isobus::VirtualTerminalBase::SupportedWideCharsErrorCode::AnyOtherError;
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
	return { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 37, 39 };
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
	window.stop_presenting_working_set(workingSet);
}

void VTCore::object_pool_parse_finished(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool success)
{
	window.object_pool_parse_finished(workingSet, success);
}

void VTCore::select_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	window.select_working_set(workingSet);
}

void VTCore::object_pool_deleted(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	window.stop_presenting_working_set(workingSet);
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
	fs.close();
}

std::shared_ptr<isobus::ControlFunction> VTCore::get_client_control_function_for_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) const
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

VTSettings &VTCore::get_settings()
{
	return settings;
}

const std::filesystem::path &VTCore::get_iso_data_directory() const
{
	return isoDataDirectory;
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

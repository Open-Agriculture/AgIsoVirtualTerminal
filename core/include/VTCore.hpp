//================================================================================================
/// @file VTCore.hpp
///
/// @brief Declares the VT server, without any window around it.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef VT_CORE_HPP
#define VT_CORE_HPP

#include "VTCoreWindow.hpp"
#include "VTSettings.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server.hpp"

#include <filesystem>
#include <map>
#include <set>
#include <string>

class VersionStorage;

/// @brief The VT server: what it reports, where it stores object pools, and what it asks of its window
class VTCore : public isobus::VirtualTerminalServer
{
public:
	/// @brief Creates the server and initializes it. Start CAN only once the window is built, as any received message can call it.
	/// @param[in] serverControlFunction The control function the server answers as
	/// @param[in] window The window that presents the working sets, which must outlive the core
	/// @param[in] appDataDirectory The folder that holds iso_data, where object pools are stored
	VTCore(std::shared_ptr<isobus::InternalControlFunction> serverControlFunction, VTCoreWindow &window, const std::filesystem::path &appDataDirectory);

	using isobus::VirtualTerminalServer::update;

	bool get_is_enough_memory(std::uint32_t requestedMemory) const override;
	VTVersion get_version() const override;
	std::uint8_t get_number_of_navigation_soft_keys() const override;
	std::uint8_t get_soft_key_descriptor_x_pixel_width() const override;
	std::uint8_t get_soft_key_descriptor_y_pixel_height() const override;
	std::uint8_t get_number_of_possible_virtual_soft_keys_in_soft_key_mask() const override;
	std::uint8_t get_number_of_physical_soft_keys() const override;
	std::uint16_t get_data_mask_area_size_x_pixels() const override;
	std::uint16_t get_data_mask_area_size_y_pixels() const override;
	std::uint8_t get_supported_font_styles_bitfield() const override;
	void suspend_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet,
	                         std::uint8_t errorCodes,
	                         std::uint16_t parentIDOfFaultingObject,
	                         std::uint16_t faultingObjectID,
	                         std::uint8_t objectPoolErrorCodes) override;
	SupportedWideCharsErrorCode get_supported_wide_chars(std::uint8_t codePlane,
	                                                     std::uint16_t firstWideCharInInquiryRange,
	                                                     std::uint16_t lastWideCharInInquiryRange,
	                                                     std::uint8_t &numberOfRanges,
	                                                     std::vector<std::uint8_t> &wideCharRangeArray) override;

	std::vector<std::array<std::uint8_t, 7>> get_versions(isobus::NAME clientNAME) override;
	std::vector<std::uint8_t> get_supported_objects() const override;

	/// @brief This function is called when the client wants the server to load a previously stored object pool.
	/// If there exists in the VT's non-volatile memory an object pool matching the provided version label,
	/// return it. If one does not exist, return an empty vector.
	/// @param[in] versionLabel The object pool version to load for the given client NAME
	/// @param[in] clientNAME The client requesting the object pool
	/// @returns The requested object pool associated with the version label.
	std::vector<std::uint8_t> load_version(const std::vector<std::uint8_t> &versionLabel, isobus::NAME clientNAME) override;

	/// @brief This function is called when the client wants the server to save an object pool
	/// to the VT's non-volatile memory.
	/// If the object pool is saved successfully, return true, otherwise return false.
	/// @note This is called once per object pool transfer, in transfer order. The server calls delete_version()
	/// with the same label first, so each call adds the next component of the version.
	/// @param[in] objectPool The object pool data to save
	/// @param[in] versionLabel The object pool version to save for the given client NAME
	/// @param[in] clientNAME The client requesting the object pool
	/// @returns The requested object pool associated with the version label.
	bool save_version(const std::vector<std::uint8_t> &objectPool, const std::vector<std::uint8_t> &versionLabel, isobus::NAME clientNAME) override;

	/// @brief This function is called when the client wants the server to delete a stored object pool.
	/// All object pool files matching the specified version label should then be deleted from the VT's
	/// non-volatile storage.
	/// @param[in] versionLabel The version label for the object pool(s) to delete
	/// @param[in] clientNAME The NAME of the client that is requesting deletion
	/// @returns True if the version was deleted from VT non-volatile storage, otherwise false.
	bool delete_version(const std::vector<std::uint8_t> &versionLabel, isobus::NAME clientNAME) override;

	/// @brief Returns the 32 byte version labels stored for a client
	std::vector<std::array<std::uint8_t, 32>> get_extended_versions(isobus::NAME clientNAME) override;

	/// @brief This function is called when the client wants the server to delete ALL stored object pools of one label length associated to its NAME.
	/// @param[in] versionLabelLength 7 for the Delete Version command, 32 for the Extended Delete Version command
	/// @param[in] clientNAME The NAME of the client that is requesting deletion
	/// @returns True if all relevant object pools were deleted from VT non-volatile storage, otherwise false.
	bool delete_all_versions(std::uint8_t versionLabelLength, isobus::NAME clientNAME) override;

	/// @brief Nothing to do, the server deletes the pool and then calls object_pool_deleted()
	/// @param[in] clientNAME The NAME of the client that is requesting deletion
	/// @returns Always true
	bool delete_object_pool(isobus::NAME clientNAME) override;

	/// @brief Stops presenting a working set whose master shut down unexpectedly
	void handle_unexpected_working_set_shutdown(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, UnexpectedShutdownReason reason) override;

	/// @brief Draws the working set in the selector, and remembers if its object pool was rejected
	void object_pool_parse_finished(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool success) override;

	/// @brief Activates a working set while none is active
	void select_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) override;

	/// @brief Stops presenting a working set whose object pool the client deleted
	void object_pool_deleted(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) override;

	/// @brief Closes the input dialog the working set has open, without taking its value
	std::uint16_t abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) override;

	std::uint8_t get_user_layout_datamask_bg_color() const override;
	std::uint8_t get_user_layout_softkeymask_bg_color() const override;

	/// @brief Asks the window to run update() on its own thread
	void on_update_needed() override;

	void identify_vt() override;

	void screen_capture(std::uint8_t item, std::uint8_t path, std::shared_ptr<isobus::ControlFunction> requestor) override;

	/// @brief Saves the object pool to debug.iop before it is parsed, when the setting asks for it
	void transferred_object_pool_parse_start(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const override;

	/// @brief Returns the control function of a managed working set
	/// @param[in] workingSet The working set to look up
	/// @returns The client's control function, or nullptr if the server does not manage the working set
	std::shared_ptr<isobus::ControlFunction> get_client_control_function_for_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) const;

	/// @brief Returns the settings the VT reports to its clients
	/// @returns The settings, which the window may change
	VTSettings &get_settings();

	/// @brief Returns the folder that holds one folder of stored object pools per client
	/// @returns The iso_data folder
	const std::filesystem::path &get_iso_data_directory() const;

	/// @brief Makes the working set at an index of the managed list the active one, unless a higher priority alarm is on screen
	/// @param[in] index The index of the working set in the list of managed working sets
	void change_selected_working_set(std::uint8_t index);

	/// @returns True if the active working set shows an alarm mask
	bool is_active_alarm_mask() const;

	/// @returns The folder names of the clients whose object pool was loaded, for the log package
	const std::set<std::string> &get_loaded_names() const;

private:
	// ServerMainComponent still reads the server's protected state for the alarm acknowledge key, the held button
	// repeat, the load indicator and identify_vt
	friend class ServerMainComponent;

	/// @brief Called when a client or a macro changes an active mask, defers the display change to after the command
	/// @param[in] affectedWorkingSet The working set whose active mask was changed
	/// @param[in] workingSet The working set object ID
	/// @param[in] newMask The new active data or alarm mask
	void on_change_active_mask_callback(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t workingSet, std::uint16_t newMask);

	/// @brief Shows the new active mask, or the alarm that outranks it. Runs on the window's thread.
	/// @param[in] affectedWorkingSet The working set whose active mask was changed
	/// @param[in] newMask The new active data or alarm mask
	void change_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t newMask);

	/// @brief Called when a client or a macro changes a soft key mask, defers the display change to after the command
	/// @param[in] affectedWorkingSet The working set whose mask was changed
	/// @param[in] mask The data or alarm mask that was given a new soft key mask
	/// @param[in] newSoftKeyMask The new soft key mask
	void on_change_active_softkey_mask_callback(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t mask, std::uint16_t newSoftKeyMask);

	/// @brief Redraws the soft keys when the changed mask is the one on screen. Runs on the window's thread.
	/// @param[in] affectedWorkingSet The working set whose mask was changed
	/// @param[in] mask The data or alarm mask that was given a new soft key mask
	/// @param[in] newSoftKeyMask The new soft key mask
	void change_active_softkey_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t mask, std::uint16_t newSoftKeyMask);

	bool can_show_alarm(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const;
	void record_alarm_activation(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t mask);
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> get_highest_priority_alarm_working_set() const;
	void show_highest_priority_alarm();
	void clear_active_working_set();
	void update_alarm_sound();

	/// @brief Removes a working set from the renderers and the selector, and selects another one if none is active
	void stop_presenting_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);

	/// @brief Logs each version of the client that is not offered, because an older version stored it in several files
	static void log_retired_versions(const VersionStorage &storage, std::size_t labelLength, isobus::NAME clientNAME);

	/// @brief Returns true if the object is an Alarm Mask
	static bool is_alarm_mask(const std::shared_ptr<isobus::VTObject> &mask);

	/// @brief Returns the active data or alarm mask of a working set, or nullptr
	static std::shared_ptr<isobus::VTObject> get_active_mask(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet);

	/// @brief Returns the soft key mask of a data or alarm mask, or NULL_OBJECT_ID
	static std::uint16_t get_soft_key_mask(const std::shared_ptr<isobus::VTObject> &mask);

	VTCoreWindow &window;
	VTSettings settings;
	const std::filesystem::path isoDataDirectory;
	const std::filesystem::path debugIopPath;
	std::set<std::string> loadedNames;
	std::set<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> rejectedWorkingSets; ///< Their last object pool was rejected, so they are never selected automatically
	std::map<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>, std::pair<std::uint16_t, std::uint32_t>> alarmActivationOrder; ///< Active alarm mask and activation number per working set, for priority ties
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> lastDataMaskWorkingSet;
	std::shared_ptr<isobus::VTObject> soundedAlarmMask;
	std::uint32_t nextAlarmActivation = 0;
};

#endif // VT_CORE_HPP

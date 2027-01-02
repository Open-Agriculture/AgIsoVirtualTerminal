//================================================================================================
/// @file VTCore.hpp
///
/// @brief Declares the VT server, without any window around it.
/// @author Adrian Del Grosso, Sujan Dumaru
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
#include <vector>

class VersionStorage;

/// @brief The VT server: what it reports, where it stores object pools, and what it asks of its window
class VTCore : public isobus::VirtualTerminalServer
{
public:
	/// @brief Which of the held presses a call is about
	enum class HeldKind
	{
		SoftKey,
		Button
	};

	/// @brief Why a held press ends
	enum class ReleaseReason
	{
		Released,
		Aborted ///< A version 4 or later VT reports it as such to a version 4 or later client
	};

	/// @brief Creates the server and initializes it. Start CAN only once the window is built, as any received message can call it.
	/// @param[in] serverControlFunction The control function the server answers as
	/// @param[in] window The window that presents the working sets, which must outlive the core
	/// @param[in] appDataDirectory The folder that holds iso_data, where object pools are stored
	VTCore(std::shared_ptr<isobus::InternalControlFunction> serverControlFunction, VTCoreWindow &window, const std::filesystem::path &appDataDirectory);

	using isobus::VirtualTerminalServer::update;

	// The window reads these, and the stack declares them protected
	using isobus::VirtualTerminalServer::get_vt_version_byte;
	using ScreenCaptureItem = isobus::VirtualTerminalServer::ScreenCaptureItem;
	using ScreenCapturePath = isobus::VirtualTerminalServer::ScreenCapturePath;
	using ScreenCaptureResponseErrorBit = isobus::VirtualTerminalServer::ScreenCaptureResponseErrorBit;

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
	/// @returns True if the object pool was saved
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

	/// @brief Activates the working set a client asked for
	bool activate_requested_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) override;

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

	/// @brief Plays the tone, or stops the working set's tone for 0 activations
	void control_audio_signal(std::uint8_t activations,
	                          std::uint16_t frequencyHz,
	                          std::uint16_t onTimeMs,
	                          std::uint16_t offTimeMs,
	                          std::shared_ptr<isobus::ControlFunction> source) override;

	/// @brief Busy while the alarm clip or another working set's tone plays, as only one sound plays at a time
	bool get_is_audio_device_busy(std::shared_ptr<isobus::ControlFunction> source) const override;

	/// @brief Keeps the working set's volume for its next tones, and applies it to its tone that is playing
	void set_audio_volume(std::uint8_t volumePercent, std::shared_ptr<isobus::ControlFunction> source) override;

	/// @brief Returns the control function of a managed working set
	/// @param[in] workingSet The working set to look up
	/// @returns The client's control function, or nullptr if the server does not manage the working set
	std::shared_ptr<isobus::ControlFunction> get_client_control_function_for_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) const;

	/// @brief Returns the settings the VT reports to its clients
	/// @returns The settings, which the window may change
	VTSettings &get_settings();

	/// @brief Finds the input field the VT frames first on a data mask, when nothing has focus (ISO 11783-6 4.6.17)
	/// @details The first enabled Input Boolean, String, Number or List in the mask's child order, searched depth
	/// first through Containers, Object Pointers and the shown item of Output Lists. Hidden Containers, Buttons, Keys
	/// and lists with no item are skipped.
	/// The frame is only a hint: the working set isn't sent Select Input Object.
	/// @param[in] workingSet The working set the mask belongs to
	/// @param[in] maskID The data mask
	/// @returns The input field, or NULL_OBJECT_ID if there is none or the object isn't a data mask
	static std::uint16_t find_first_input(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t maskID);

	/// @brief Gets the index of the item an Output List shows, which can be past the end of the list
	/// @param[in] list The list to read. A Number Variable reference overrides its value.
	/// @param[in] workingSet The working set that owns the list
	/// @returns The index of the item to show
	static std::uint32_t get_output_list_index(const isobus::OutputList &list, const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet);

	/// @brief Returns the folder that holds one folder of stored object pools per client
	/// @returns The iso_data folder
	const std::filesystem::path &get_iso_data_directory() const;

	/// @brief Makes the working set at an index of the managed list the active one, unless a higher priority alarm is on screen
	/// @param[in] index The index of the working set in the list of managed working sets
	void change_selected_working_set(std::uint8_t index);

	/// @brief Gives the mask areas to the auxiliary assignment screen, unless an alarm is shown
	void show_auxiliary_page();

	/// @brief Closes the auxiliary assignment screen, and shows the previous working set or the first that can be shown
	void close_auxiliary_page();

	/// @brief Returns if the auxiliary assignment screen has the mask areas
	/// @returns True until it is closed, a working set is selected or an alarm is shown
	bool get_is_auxiliary_page_shown() const;

	/// @brief Returns the managed working sets
	/// @returns The working sets in the order they are listed
	const std::vector<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> &get_working_sets() const;

	/// @returns True if the active working set shows an alarm mask
	bool is_active_alarm_mask() const;

	/// @returns The folder names of the clients whose object pool was loaded, for the log package
	const std::set<std::string> &get_loaded_names() const;

	/// @brief Remembers a button that the user is holding down, so its activation repeats while it is held
	/// @param[in] workingSet The working set the button belongs to
	/// @param[in] objectID The object ID of the button or soft key
	/// @param[in] maskObjectID The object ID of the active mask when it was pressed
	/// @param[in] keyCode The key code of the button or soft key
	/// @param[in] kind Whether it is a soft key or a button
	void set_button_held(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID, std::uint16_t maskObjectID, std::uint8_t keyCode, HeldKind kind);

	/// @brief Sends the release of every held soft key, or of every held button, and forgets them
	/// @param[in] kind The soft keys or the buttons
	/// @param[in] reason Whether the press ended normally or was aborted
	void release_held_buttons(HeldKind kind, ReleaseReason reason);

	/// @brief Sends Still Held for each held button that was last sent 200 ms ago, once an object pool is loaded.
	/// @details The window's timer calls this, not update(), so a wake never repeats early.
	void repeat_held_buttons();

	/// @brief Sends the press or release of the alarm acknowledge key to the active working set
	/// @details The release goes to the working set and mask of the press.
	/// @param[in] activationCode Pressed or released
	void send_alarm_ack_command(KeyActivationCode activationCode);

	/// @returns True if any managed working set has finished loading its object pool
	bool has_loaded_object_pool() const;

	/// @brief Lists the languages the working sets support, for the operator to pick from
	/// @details From VT version 6 on, a Working Set Special Controls object that lists language and country pairs
	/// replaces the languages of its Working Set object. Call it from the thread that calls update().
	/// @returns Each language as "de", or as "de-DE" if its country is given. Codes that are not two letters are left out.
	std::set<std::string> get_working_set_languages() const;

	/// @brief Has the window draw the load indicator of each working set whose object pool transfer just started
	/// @returns True if a transfer that the selector already shows is still running, so its indicator needs redrawing
	bool update_object_pool_transfers();

	/// @brief Reports a touch on a Data Mask outside its Buttons and input fields, and runs its macro
	/// @param[in] workingSet The working set that owns the mask
	/// @param[in] mask The touched Data Mask
	/// @param[in] x X position in Data Mask area pixels
	/// @param[in] y Y position in Data Mask area pixels
	void press_pointing_event(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::shared_ptr<isobus::VTObject> mask, std::uint16_t x, std::uint16_t y);

	/// @brief Ends a touch started with press_pointing_event(), if there is one
	void release_pointing_event();

	/// @brief Sends Still Held for the touch every 200 ms, as VT version 4 and later do. The window's timer calls this.
	void repeat_pointing_event();

	/// @brief Gives the object the operator touched the focus, as navigating to it does
	/// @param[in] workingSet The working set that owns the object
	/// @param[in] object The input object, Button or Key that was touched
	/// @param[in] openForInput True if the object is also opened for data input
	void focus_touched_object(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::shared_ptr<isobus::VTObject> object, bool openForInput);

	/// @brief Removes the focus the operator gave, once its mask or working set is no longer shown
	/// @param[in] workingSet The working set whose mask was replaced
	/// @param[in] reportedObjectID An object whose deselection was already sent, or NULL_OBJECT_ID
	void drop_touched_focus(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t reportedObjectID);

private:
	/// @brief How far an object pool transfer got, and when it last moved
	struct TransferProgress
	{
		float percentage = 0.0f;
		std::uint32_t timestamp_ms = 0;
		bool reported = false; ///< The operator was told that it stopped
	};

	static constexpr std::uint32_t TRANSFER_ABORT_TIMEOUT_MS = 6000; ///< No progress for this long means the transfer stopped

	/// @brief Tells the operator once when an object pool transfer makes no progress for a while
	/// @param[in] workingSet The working set to check
	void check_transfer_progress(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet);

	struct HeldButtonData
	{
		HeldButtonData(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID, std::uint16_t maskObjectID, std::uint8_t keyCode, HeldKind kind);
		bool operator==(const HeldButtonData &other) const;
		std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> associatedWorkingSet;
		std::uint32_t timestamp_ms;
		std::uint16_t buttonObjectID;
		std::uint16_t activeMaskObjectID;
		std::uint8_t buttonKeyCode;
		HeldKind kind;
	};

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

	/// @brief Called when a working set selects an object, defers the display change to after the command
	/// @param[in] affectedWorkingSet The working set that sent Select Input Object
	/// @param[in] objectID The selected object, or NULL_OBJECT_ID to remove the focus
	/// @param[in] openForInput True when the object has to be opened for input
	void on_focus_object_callback(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t objectID, bool openForInput);

	/// @brief Searches an object and what it shows for the first enabled input field
	/// @param[in] workingSet The working set the object belongs to
	/// @param[in] objectID The object to search
	/// @param[in,out] visited The objects already searched, so a pool that loops ends
	/// @returns The input field, or NULL_OBJECT_ID if there is none
	static std::uint16_t find_first_input(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t objectID, std::set<std::uint16_t> &visited);

	/// @brief Searches the children of an object, in order, for the first enabled input field
	/// @param[in] workingSet The working set the object belongs to
	/// @param[in] object The object whose children are searched
	/// @param[in,out] visited The objects already searched
	/// @returns The input field, or NULL_OBJECT_ID if there is none
	static std::uint16_t find_first_child_input(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, const std::shared_ptr<isobus::VTObject> &object, std::set<std::uint16_t> &visited);

	/// @brief Checks if an Input List has an item to pick, as a NULL item is not listed
	/// @param[in] workingSet The working set the list belongs to
	/// @param[in] list The Input List
	/// @returns true if an item is not NULL, otherwise false
	static bool has_selectable_item(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, const std::shared_ptr<isobus::VTObject> &list);

	/// @brief Checks if the window has an editor for an input the working set opens
	/// @param[in] workingSet The working set that sent Select Input Object
	/// @param[in] objectID The object to open
	/// @returns true if the editor can open, otherwise false
	bool can_open_input(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t objectID) const;

	/// @brief Opens the object when asked and still open for input. Runs on the window's thread.
	/// @param[in] affectedWorkingSet The working set that sent Select Input Object
	/// @param[in] objectID The selected object, or NULL_OBJECT_ID to remove the focus
	/// @param[in] openForInput True when the object has to be opened for input
	void focus_object(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t objectID, bool openForInput);

	bool can_show_alarm(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const;
	void record_alarm_activation(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t mask);
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> get_highest_priority_alarm_working_set() const;
	void show_highest_priority_alarm();
	void clear_active_working_set();

	/// @brief Selects a working set, also while the auxiliary assignment screen is shown
	/// @param[in] workingSet The working set to select
	void show_working_set(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet);

	/// @brief Shows the first working set that can be shown, if none is active
	void show_first_working_set();

	/// @brief Ends the working set's open input in the server's own order: VT ESC, the deselect, then On ESC
	/// @param[in] workingSet The working set whose input is ended
	void escape_open_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);
	void update_alarm_sound();

	/// @brief Returns true until the last Control Audio Signal has played all its activations
	bool is_audio_signal_playing() const;

	/// @brief Stops the tone and forgets who played it
	void stop_audio_signal();

	/// @brief Returns the master of a member's working set, as the tone and volume belong to the working set (ISO 11783-6 F.10, F.12)
	std::shared_ptr<isobus::ControlFunction> get_audio_working_set_master(const std::shared_ptr<isobus::ControlFunction> &source) const;

	/// @brief Sends VT Status now rather than at its next interval
	void report_status();

	/// @brief Removes a working set from the renderers and the selector, and selects another one if none is active
	void stop_presenting_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);

	bool send_held_button_activation(const HeldButtonData &button, KeyActivationCode activationCode);

	/// @brief Sends the Pointing Event message for the current touch
	/// @param[in] touchState The touch state to report
	void send_pointing_event(KeyActivationCode touchState);

	/// @brief Checks if both the VT and a client are version 4 or later, so the client knows what version 4 added
	/// @param[in] workingSet The working set of the client
	/// @returns True if both are version 4 or later
	bool are_both_version_4_or_later(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const;

	// Version 3 and prior can't report a Button or Key as selected
	bool can_report_focus(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, const std::shared_ptr<isobus::VTObject> &object) const;

	/// @brief Logs each version of the client that is not offered, because an older version stored it in several files
	static void log_retired_versions(const VersionStorage &storage, std::size_t labelLength, isobus::NAME clientNAME);

	/// @brief Returns true if the object is an Alarm Mask
	static bool is_alarm_mask(const std::shared_ptr<isobus::VTObject> &mask);

	/// @brief Returns the active data or alarm mask of a working set, or nullptr
	static std::shared_ptr<isobus::VTObject> get_active_mask(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet);

	/// @brief Returns the soft key mask of a data or alarm mask, or NULL_OBJECT_ID
	static std::uint16_t get_soft_key_mask(const std::shared_ptr<isobus::VTObject> &mask);

	/// @brief Adds a language to a list of languages, unless it is not two letters
	/// @param[in,out] languages The list to add to
	/// @param[in] language The language code from a pool, in any case
	/// @param[in] country The country code from a pool, in any case, which is left out if it is not two letters
	static void add_language(std::set<std::string> &languages, const std::string &language, const std::string &country);

	VTCoreWindow &window;
	VTSettings settings;
	const std::filesystem::path isoDataDirectory;
	const std::filesystem::path debugIopPath;
	std::set<std::string> loadedNames;
	std::set<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> rejectedWorkingSets; ///< Their last object pool was rejected, so they are never selected automatically
	std::map<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>, TransferProgress> transferProgress; ///< Running object pool transfers, to tell when one stops
	std::map<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>, std::pair<std::uint16_t, std::uint32_t>> alarmActivationOrder; ///< Active alarm mask and activation number per working set, for priority ties
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> lastDataMaskWorkingSet;
	std::shared_ptr<isobus::VTObject> soundedAlarmMask;
	std::shared_ptr<isobus::ControlFunction> audioSignalOwner; ///< Master of the working set whose tone plays, or nullptr
	std::shared_ptr<isobus::ControlFunction> audioSignalSender; ///< Sent the tone that plays, gets its termination
	std::uint32_t audioSignalStart_ms = 0;
	std::uint32_t audioSignalDuration_ms = 0;
	std::map<std::shared_ptr<isobus::ControlFunction>, std::uint8_t> audioVolumes; ///< Set Audio Volume per working set, 100 % when missing
	std::shared_ptr<isobus::ControlFunction> alarmAckKeyWs;
	std::vector<HeldButtonData> heldButtons;
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> pointingWorkingSet; ///< Set while a Data Mask is touched
	std::shared_ptr<isobus::VTObject> pointingMask;
	std::uint32_t pointingTimestamp_ms = 0;
	std::uint16_t pointingX = 0;
	std::uint16_t pointingY = 0;
	std::weak_ptr<isobus::VirtualTerminalServerManagedWorkingSet> touchedFocusWorkingSet; ///< The working set whose focus the operator set
	std::uint16_t touchedFocusObjectID = isobus::NULL_OBJECT_ID; ///< The object the operator gave the focus
	std::uint16_t alarmAckKeyMaskId = isobus::NULL_OBJECT_ID;
	std::uint32_t nextAlarmActivation = 0;
	bool serverRunsMaskMacros = false; ///< The server runs On Hide and On Show itself after a switch a client asked for
	bool auxiliaryPageShown = false; ///< The assignment screen covers the mask areas, so no working set is active
};

#endif // VT_CORE_HPP

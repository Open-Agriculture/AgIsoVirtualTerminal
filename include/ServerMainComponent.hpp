//================================================================================================
/// @file ServerMainComponent.hpp
///
/// @brief The main component of the application, which runs the VT server
/// @author Adrian Del Grosso
///
/// @copyright 2023 The Open-Agriculture Developers
//================================================================================================

#ifndef SERVER_MAIN_COMPONENT_HPP
#define SERVER_MAIN_COMPONENT_HPP

#include "ASCIILogFile.hpp"
#include "CollapsedButton.hpp"
#include "ConfigureHardwareWindow.hpp"
#include "DataMaskRenderAreaComponent.hpp"
#include "DiagnosticsWindow.hpp"
#include "LoggerComponent.hpp"
#include "SoftKeyMaskComponent.hpp"
#include "SoftKeyMaskRenderAreaComponent.hpp"
#include "UpdateChecker.hpp"
#include "VTCore.hpp"
#include "VT_NumberComponent.hpp"
#include "WorkingSetSelectorComponent.hpp"
#include "isobus/isobus/isobus_diagnostic_protocol.hpp"
#include "isobus/isobus/isobus_time_date_interface.hpp"

#include <filesystem>
#include <map>
#include <optional>
#include <set>

class ServerMainComponent : public juce::Component
  , public juce::KeyListener
  , public VTCoreWindow
  , public Timer
  , public ApplicationCommandTarget
  , public MenuBarModel
{
public:
	ServerMainComponent(std::shared_ptr<isobus::InternalControlFunction> serverControlFunction,
	                    std::vector<std::shared_ptr<isobus::CANHardwarePlugin>> &canDrivers,
	                    std::shared_ptr<ValueTree> settings,
	                    ASCIILogFile &canLog_,
	                    std::uint8_t vtNumberArg = 0,
	                    std::string screenCaptureDir = "");
	~ServerMainComponent() override;

	using KeyActivationCode = isobus::VirtualTerminalBase::KeyActivationCode;
	using VTVersion = isobus::VirtualTerminalBase::VTVersion;

	void join_parsing_threads();

	bool keyPressed(const juce::KeyPress &key, juce::Component *originatingComponent) override;
	bool keyStateChanged(bool isKeyDown, juce::Component *originatingComponent) override;

	/// @brief Draws the working set in the selector, and remembers if its object pool was rejected
	void object_pool_parse_finished(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool success) override;

	/// @brief Activates a working set while none is active
	void select_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) override;

	/// @brief Closes the input dialog the working set has open, without taking its value
	std::uint16_t abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) override;

	void timerCallback() override;
	void request_update() override;

	void paint(juce::Graphics &g) override;
	void resized() override;
	void parentHierarchyChanged() override;

	ApplicationCommandTarget *getNextCommandTarget() override;
	void getAllCommands(juce::Array<juce::CommandID> &allCommands) override;
	void getCommandInfo(juce::CommandID commandID, ApplicationCommandInfo &result) override;
	bool perform(const InvocationInfo &info) override;
	StringArray getMenuBarNames() override;
	PopupMenu getMenuForIndex(int, const juce::String &) override;
	void menuItemSelected(int, int) override;

	void change_selected_working_set(std::uint8_t index);

	void send_alarm_ack_command(isobus::VirtualTerminalBase::KeyActivationCode activationCode);

	void set_button_held(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID, std::uint16_t maskObjectID, std::uint8_t keyCode, bool isSoftKey);
	void set_button_released(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID, std::uint16_t maskObjectID, std::uint8_t keyCode, bool isSoftKey);
	void release_held_buttons(bool aborted = false);

	/// @brief Reports a touch on a Data Mask outside its Buttons and input fields, and runs its macro
	/// @param[in] workingSet The working set that owns the mask
	/// @param[in] mask The touched Data Mask
	/// @param[in] x X position in Data Mask area pixels
	/// @param[in] y Y position in Data Mask area pixels
	void press_pointing_event(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::shared_ptr<isobus::VTObject> mask, std::uint16_t x, std::uint16_t y);

	/// @brief Ends a touch started with press_pointing_event(), if there is one
	void release_pointing_event();

	void repaint_on_next_update();

	/// @brief Gives the object the operator touched the focus, as navigating to it does in ISO 11783-6 Table 5
	/// @param[in] workingSet The working set that owns the object
	/// @param[in] object The input object, Button or Key that was touched
	/// @param[in] openForInput True if the object is also opened for data input
	void focus_touched_object(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::shared_ptr<isobus::VTObject> object, bool openForInput);

	/// @brief Removes the focus the operator gave, once its mask or working set is no longer shown
	/// @param[in] workingSet The working set whose mask was replaced
	/// @param[in] reportedObjectID An object whose deselection was already sent, or NULL_OBJECT_ID
	void drop_touched_focus(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t reportedObjectID);

	void save_settings();

	/// @brief Hides the VT window and shows a small button that brings it back
	void collapse_window();

	/// @brief Shows the VT window again, in front, if it was collapsed or minimised
	void expand_window();

	/// @brief Keeps the dragged collapsed button on screen and saves its position
	void on_collapsed_button_moved();

	void show_diagnostics_window();

	void identify_vt() override;

	ScreenCaptureResult screen_capture(std::uint8_t item, std::uint8_t path) override;

	static std::string getAppDataDir();

	/// @brief Gives up the keyboard focus and destroys the text caret which goes with it.
	/// @details Windows shows its touch keyboard whenever the thread owns a caret. JUCE creates
	/// one when a text field takes the focus, and destroys it when the focus goes away, but that
	/// clean up is deferred to an asynchronous callback and only runs while the field's window
	/// still has a peer. A dialog which is closed and destroyed before that callback runs
	/// therefore leaves the caret behind, and a caret belongs to the thread rather than to a
	/// window, so the touch keyboard then appears on any tap anywhere in the program until it is
	/// restarted. Call this whenever a dialog holding a text field goes away.
	static void release_text_input_focus();
	/**
   * @brief minimum_height
   * @return the on-screen height of the mask render areas, at the current display scale
   */
	int minimum_height() const;

	static constexpr double MINIMUM_DISPLAY_SCALE = 0.25; ///< Lower bound when fitting to the window
	static constexpr double MAXIMUM_DISPLAY_SCALE = 6.0; ///< Upper bound when fitting to the window

	/// @brief Returns how much the masks are magnified to fit the window, or 1 when that is turned off. Clients still get the reported size.
	/// @returns The display scale, where 1.0 is the reported size
	double display_scale() const;

	static constexpr double MINIMUM_WORKING_SET_SELECTOR_SCALE = 0.75; ///< Floor for the picker column's own scale

	/// @brief Returns display_scale(), floored so the working-set picker stays usable on a touch screen
	/// @returns The working-set picker's display scale
	double working_set_selector_scale() const;

	/// @brief Stops the window from being made smaller than the masks need: their reported size, or the smallest
	/// scale when they are fitted to the window
	void apply_window_size_limits();

private:
	// VT version 3 and prior can't report a Button or Key as selected (ISO 11783-6 4.6.17)
	bool can_report_focus(std::shared_ptr<isobus::VTObject> object) const;

	enum class CommandIDs : int
	{
		NoCommand = 0, /// 0 Is an invalid command ID
		About,
		ConfigureLanguageCommand,
		ConfigureReportedVersion,
		ConfigureReportedHardware,
		ConfigureLogging,
		ConfigureShortcuts,
		GenerateLogPackage,
		GenerateLogPackageFromCurrentSession,
		ClearISOData,
		ConfigureCANHardware,
		StartStop,
		AutoStart,
		CheckForUpdates,
		AutoCheckForUpdates,
		AlwaysOnTop,
		FitMasksToWindow,
		ScalePoolsToDataMask,
		ShowDiagnostics,
		CollapseWindow,
		RestoreOnAlarm
	};

	VTCore core;
	VTSettings &vtSettings = core.get_settings();

	class LanguageCommandConfigClosed
	{
	public:
		void operator()(int result) const noexcept;
		ServerMainComponent &mParent;
	};
	friend class LanguageCommandConfigClosed;

	struct HeldButtonData
	{
		HeldButtonData(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID, std::uint16_t maskObjectID, std::uint8_t keyCode, bool isSoftKey);
		bool operator==(const HeldButtonData &other) const;
		std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> associatedWorkingSet;
		std::uint32_t timestamp_ms;
		std::uint16_t buttonObjectID;
		std::uint16_t activeMaskObjectID;
		std::uint8_t buttonKeyCode;
		bool isSoftKey;
	};

	static VTVersion get_version_from_setting(std::uint8_t aVersion);

	bool timeAndDateCallback(isobus::TimeDateInterface::TimeAndDate &timeAndDateToPopulate);

	/// @brief Called when a client or a macro changes an active mask, defers the display change to after the command
	/// @param[in] affectedWorkingSet The working set whose active mask was changed
	/// @param[in] workingSet The working set object ID
	/// @param[in] newMask The new active data or alarm mask
	void on_change_active_mask_callback(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t workingSet, std::uint16_t newMask);

	/// @brief Shows the new active mask, or the alarm that outranks it. Runs on the message thread.
	/// @param[in] affectedWorkingSet The working set whose active mask was changed
	/// @param[in] newMask The new active data or alarm mask
	void change_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t newMask);

	/// @brief Called when a client or a macro changes a soft key mask, defers the display change to after the command
	/// @param[in] affectedWorkingSet The working set whose mask was changed
	/// @param[in] mask The data or alarm mask that was given a new soft key mask
	/// @param[in] newSoftKeyMask The new soft key mask
	void on_change_active_softkey_mask_callback(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t mask, std::uint16_t newSoftKeyMask);

	/// @brief Redraws the soft keys when the changed mask is the one on screen. Runs on the message thread.
	/// @param[in] affectedWorkingSet The working set whose mask was changed
	/// @param[in] mask The data or alarm mask that was given a new soft key mask
	/// @param[in] newSoftKeyMask The new soft key mask
	void change_active_softkey_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> affectedWorkingSet, std::uint16_t mask, std::uint16_t newSoftKeyMask);

	/// @brief Restores the window position, size and maximised state which were saved the last
	/// time the program ran.
	/// @attention Like the always on top setting, this cannot be done during construction,
	/// because this component is not inside its window yet at that point.
	void apply_window_state();

	/// @brief Returns the position, size and maximised state of the window containing this
	/// component, in the form used by the settings file.
	/// @returns The window state, or an empty string if there is no window yet
	juce::String get_window_state() const;

	/// @brief Applies the always on top setting to the window which contains this component.
	/// @attention This cannot be done while this component is being constructed, because it is
	/// not inside its window yet at that point.
	void apply_always_on_top();

	/// @brief Returns where the collapsed button goes: its saved position, or the window's top right corner
	juce::Point<int> get_collapsed_button_position() const;

	bool can_show_alarm(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const;
	void record_alarm_activation(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint16_t mask);
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> get_highest_priority_alarm_working_set() const;
	void show_highest_priority_alarm();
	void clear_active_working_set();
	void update_alarm_sound();
	void repaint_data_and_soft_key_mask();
	bool is_active_alarm_mask() const;
	void update_ack_button_visibility();
	void check_load_settings(std::shared_ptr<ValueTree> settings);

	/// @brief Fills in the ISO 11783-12 identification messages and functionalities
	void configure_diagnostic_protocol();

	/// @brief Asks GitHub if a newer release is available and tells the user if there is one
	/// @param[in] reportWhenUpToDate If true, also show a message when this is already the latest release
	void check_for_update(bool reportWhenUpToDate);

	/// @brief Handles the result of a check started by check_for_update(), on the message thread
	/// @param[in] result The outcome of the check
	/// @param[in] reportWhenUpToDate If true, also show a message when this is already the latest release
	void on_update_check_complete(const UpdateChecker::Result &result, bool reportWhenUpToDate);

	/// @brief Stops the CAN interface, keeps the configured frame handlers and resets the started state
	void stop_can_interface();

	/// @brief Stops the CAN interface and tells the user why, using the last error of the channel 0 driver
	/// @param[in] title The title of the alert
	void stop_can_interface_with_alert(const String &title);

	/// @brief Starts the CAN interface, and stops it again with an alert if a channel could not be opened
	void start_can_interface();

	/// @brief Removes a working set from the renderers and the selector, and selects another one if none is active
	void stop_presenting_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) override;
	void send_held_button_activation(const HeldButtonData &button, KeyActivationCode activationCode);

	/// @brief Sends the Pointing Event message for the current touch, see ISO 11783-6 H.6
	/// @param[in] touchState The touch state to report
	void send_pointing_event(KeyActivationCode touchState);
	void clear_iso_data();

	static constexpr int CAN_STATUS_INDICATOR_WIDTH = 150;
	static constexpr juce::int64 UPDATE_CHECK_INTERVAL_MS = 60LL * 60LL * 1000LL;
	std::string screenCaptureDirArgument = "";
	ASCIILogFile &canLog;

	juce::ApplicationCommandManager mCommandManager;
	UpdateChecker updateChecker;
	WorkingSetSelectorComponent workingSetSelector;
	DataMaskRenderAreaComponent dataMaskRenderer;
	SoftKeyMaskRenderAreaComponent softKeyMaskRenderer;
	MenuBarComponent menuBar;
	LoggerComponent logger;
	Viewport loggerViewport;
	VT_NumberComponent vtNumberComponent;
	static constexpr int RESIZE_GRIP_SIZE = 44; ///< Large enough to drag with a finger
	std::unique_ptr<juce::ResizableCornerComponent> resizeGrip; ///< Replaces the window's 18 pixel corner resizer
	static constexpr int COLLAPSE_BUTTON_WIDTH = 80;
	juce::TextButton collapseButton;
	std::unique_ptr<CollapsedButton> collapsedButton; ///< On the desktop while the window is collapsed
	std::optional<juce::Point<int>> collapsedButtonPosition; ///< Where the operator dragged the collapsed button
	AudioFormatManager alarmFormatManager;
	std::unique_ptr<AudioFormatReaderSource> alarmSoundSource;
	AudioTransportSource alarmTransport; ///< Detached with setSource(nullptr), because stop() sleeps until the audio thread has faded out
	AudioSourcePlayer alarmPlayer;
	AudioDeviceManager mAudioDeviceManager;
	std::unique_ptr<isobus::TimeDateInterface> timeServingInterface;
	std::unique_ptr<isobus::DiagnosticProtocol> diagnosticProtocol;
	std::unique_ptr<AlertWindow> popupMenu;
	std::unique_ptr<ConfigureHardwareWindow> configureHardwareWindow;
	std::unique_ptr<DiagnosticsWindow> diagnosticsWindow;
	std::shared_ptr<isobus::ControlFunction> alarmAckKeyWs;
	std::vector<std::shared_ptr<isobus::CANHardwarePlugin>> &parentCANDrivers;
	std::vector<HeldButtonData> heldButtons;
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> pointingWorkingSet; ///< Set while a Data Mask is touched
	std::shared_ptr<isobus::VTObject> pointingMask;
	std::uint32_t pointingTimestamp_ms = 0;
	std::uint16_t pointingX = 0;
	std::uint16_t pointingY = 0;
	std::set<std::string> loadedNames;
	std::set<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> rejectedWorkingSets; ///< Their last object pool was rejected, so they are never selected automatically
	std::uint32_t alarmAckKeyMaskId = isobus::NULL_OBJECT_ID;
	std::map<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>, std::pair<std::uint16_t, std::uint32_t>> alarmActivationOrder; ///< Active alarm mask and activation number per working set, for priority ties
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> lastDataMaskWorkingSet;
	std::weak_ptr<isobus::VirtualTerminalServerManagedWorkingSet> touchedFocusWorkingSet; ///< The working set whose focus the operator set
	std::uint16_t touchedFocusObjectID = isobus::NULL_OBJECT_ID; ///< The object the operator gave the focus
	std::shared_ptr<isobus::VTObject> soundedAlarmMask;
	std::uint32_t nextAlarmActivation = 0;
	int alarmAckKeyCode = juce::KeyPress::escapeKey;
	juce::int64 lastUpdateCheck = 0;
	juce::String skippedUpdateVersion;
	juce::String ecuPartNumber = "AgIsoVirtualTerminal";
	juce::String ecuSerialNumber; ///< Generated on the first start, so it is unique per install
	juce::String ecuHardwareId = "Generic";
	std::uint8_t vtNumber = 1; // VT number in the range of 1-32
	std::uint8_t numberOfPoolsToRender = 0;
	bool needToRepaint = false;
	bool canAdapterConnected = false;
	bool canInterfaceRunning = false;
	bool autostart = false;
	bool hasStartBeenCalled = false;
	juce::Component::SafePointer<ServerMainComponent> wakeTarget{ this }; // Made before the CAN thread starts, as JUCE sets up a weak reference holder without a lock
	bool alarmAckKeyPressed = false;
	bool showAckButton = false;
	bool checkForUpdatesOnStartup = true;
	bool alwaysOnTop = false;
	bool restoreOnAlarm = true; ///< Bring the window back when an alarm mask is shown
	bool fitMasksToWindow = false; ///< Scale the masks to fill the window instead of drawing them at their reported size
	bool needToApplyAlwaysOnTop = true; ///< Set when the window still has to be told about the setting
	juce::String savedWindowState; ///< The window geometry loaded from the settings file
	bool needToApplyWindowState = true; ///< Set until the saved geometry has been given to the window

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ServerMainComponent)
};

#endif // SERVER_MAIN_COMPONENT_HPP

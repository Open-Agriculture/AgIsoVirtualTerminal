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
#include "AudioSignalSource.hpp"
#include "CANAdapterMatch.hpp"
#include "CollapsedButton.hpp"
#include "ConfigureHardwareWindow.hpp"
#include "DiagnosticsWindow.hpp"
#include "LoggerComponent.hpp"
#include "ScreenComponent.hpp"
#include "SoftKeyMaskComponent.hpp"
#include "TouchMenuBar.hpp"
#include "TractorLanguageRequest.hpp"
#include "UpdateChecker.hpp"
#include "VTCore.hpp"
#include "VT_NumberComponent.hpp"
#include "isobus/isobus/isobus_diagnostic_protocol.hpp"
#include "isobus/isobus/isobus_time_date_interface.hpp"

#include <atomic>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <optional>
#include <set>
#include <vector>

#ifdef ISOBUS_CANSUB_AVAILABLE
namespace isobus
{
	class CANsubPlugin;
}
#endif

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

	std::uint16_t abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) override;

	void show_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced) override;
	void show_active_soft_key_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced) override;
	void working_set_cleared() override;
	void repaint_data_and_soft_key_mask() override;
	void update_drawn_working_sets(const std::vector<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> &workingSets) override;
	void close_replaced_input_dialog(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) override;
	void on_working_set_disconnect(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) override;
	void update_ack_button_visibility() override;
	void open_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID) override;
	void set_alarm_sound(isobus::AlarmMask::AcousticSignal signal) override;
	void on_alarm_shown() override;
	bool is_alarm_sound_playing() const override;
	void play_audio_signal(std::uint8_t activations, std::uint16_t frequencyHz, std::uint16_t onTimeMs, std::uint16_t offTimeMs, std::uint8_t volumePercent) override;
	void stop_audio_signal() override;
	void set_audio_signal_volume(std::uint8_t volumePercent) override;
	void post(std::function<void()> work) override;
	void show_operator_notice(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, OperatorNotice notice, std::uint8_t errorCodes, std::uint16_t faultingObjectID) override;

	void timerCallback() override;
	void request_update() override;

	void paint(juce::Graphics &g) override;
	void resized() override;

	/// @brief Starts the CAN interface when the CAN status is pressed while it is stopped
	void mouseUp(const juce::MouseEvent &event) override;
	void parentHierarchyChanged() override;

	ApplicationCommandTarget *getNextCommandTarget() override;
	void getAllCommands(juce::Array<juce::CommandID> &allCommands) override;
	void getCommandInfo(juce::CommandID commandID, ApplicationCommandInfo &result) override;
	bool perform(const InvocationInfo &info) override;
	StringArray getMenuBarNames() override;
	PopupMenu getMenuForIndex(int, const juce::String &) override;
	void menuItemSelected(int, int) override;

	void save_settings();

	/// @brief Saves only the window's position and size, for the next start
	void save_window_state() const;

	static constexpr std::uint32_t PCAN_DRIVER_INDEX = 0; ///< Where the PEAK PCAN driver is in the Windows CAN driver list
	static constexpr std::uint32_t CANDLELIGHT_DRIVER_INDEX = 4; ///< Where the candleLight driver is in the Windows CAN driver list
	static constexpr std::uint32_t KVASER_DRIVER_INDEX = 5; ///< Where the Kvaser driver is in the Windows CAN driver list
	static constexpr std::uint32_t SOCKETCAN_DRIVER_INDEX = 0; ///< Where the SocketCAN driver is in the Linux CAN driver list
	static constexpr std::uint32_t CANSUB_DRIVER_INDEX = 6; ///< Where the CANsub driver is in the Windows CAN driver list
#ifdef JUCE_WINDOWS
	static constexpr std::uint32_t CANLINK_DRIVER_INDEX = 7; ///< Where the Proemion CANlink driver is in the CAN driver list
	static constexpr std::uint32_t AX141150_DRIVER_INDEX = 8; ///< Where the Axiomatic AX141150 driver is in the CAN driver list
#elif JUCE_ANDROID
	static constexpr std::uint32_t CANLINK_DRIVER_INDEX = 0; ///< Where the Proemion CANlink driver is in the CAN driver list
	static constexpr std::uint32_t AX141150_DRIVER_INDEX = 1; ///< Where the Axiomatic AX141150 driver is in the CAN driver list
#else
	static constexpr std::uint32_t CANLINK_DRIVER_INDEX = 1; ///< Where the Proemion CANlink driver is in the CAN driver list
	static constexpr std::uint32_t AX141150_DRIVER_INDEX = 2; ///< Where the Axiomatic AX141150 driver is in the CAN driver list
#endif
	static constexpr std::uint32_t NO_DRIVER_INDEX = 0xFFFFFFFF; ///< No driver

	/// @brief Returns how a driver's saved adapter is found again
	/// @param[in] driverIndex The index of the driver in the CAN driver list
	/// @returns By name for drivers chosen by channel, otherwise by serial
	static SavedCANAdapter::MatchBy can_adapter_match_by(std::uint32_t driverIndex);

	/// @brief Returns the CAN adapter the user picked
	/// @returns The picked adapter, which isn't set if the driver's default is used
	const SavedCANAdapter &get_saved_can_adapter() const;

	/// @brief Returns which driver the picked CAN adapter belongs to
	/// @returns The index in the CAN driver list, or NO_DRIVER_INDEX if no adapter was picked
	std::uint32_t get_saved_can_adapter_driver() const;

	/// @brief Remembers the CAN adapter the user picked, and points the driver at it if it can't be pointed later
	/// @details PCAN, candleLight and the AX141150 take their adapter in the constructor, so their entry in the CAN driver list is
	/// replaced, see make_driver_for_adapter(). The CAN interface must be stopped.
	/// @param[in] driverIndex The index of the driver in the CAN driver list
	/// @param[in] adapter The picked adapter, or one that isn't set to use the driver's default
	void set_saved_can_adapter(std::uint32_t driverIndex, const SavedCANAdapter &adapter);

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

	/// @brief Sets the height the masks are fitted into, for when only part of this component is visible
	/// @param[in] height The visible height, or 0 for this component's own height
	void set_fitting_height(int height);

	/// @brief Returns if the log is shown
	/// @returns true when the log is shown
	bool is_log_shown() const;

	/// @brief On Android, shows a dialog inside the VT, scaled down if it doesn't fit, as dialogs can't scroll.
	/// A window of its own never gets the keyboard there.
	/// @param[in] dialog The dialog, before it enters its modal state
	void show_dialog(juce::Component &dialog);

	/// @brief On Android, fits the dialog shown with show_dialog() to the VT again, like after the screen turned
	void fit_dialog();

private:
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
		FrameFirstInput,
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

	static VTVersion get_version_from_setting(std::uint8_t aVersion);

	bool timeAndDateCallback(isobus::TimeDateInterface::TimeAndDate &timeAndDateToPopulate);

	/// @brief Restores the window position, size and maximised state which were saved the last
	/// time the program ran.
	/// @attention Like the always on top setting, this cannot be done during construction,
	/// because this component is not inside its window yet at that point.
	void apply_window_state();

	/// @brief Returns the position, size and maximised state of the window containing this
	/// component, in the form used by the settings file.
	/// @returns The window state, or an empty string if there is no window yet
	juce::String get_window_state() const;

	/// @brief Returns where the CAN status is drawn, at the right end of the menu bar
	juce::Rectangle<int> get_can_status_area() const;

	/// @brief Updates the traffic in the CAN status, and blinks it while no messages arrive
	void update_can_traffic();

	/// @brief Notes that another device sent something
	/// @attention Called from the CAN stack's thread
	void on_can_frame_received();

	/// @brief Applies the always on top setting to the window which contains this component.
	/// @attention This cannot be done while this component is being constructed, because it is
	/// not inside its window yet at that point.
	void apply_always_on_top();

	/// @brief Returns where the collapsed button goes: its saved position, or the window's top right corner
	juce::Point<int> get_collapsed_button_position() const;

	void check_load_settings(std::shared_ptr<ValueTree> settings);

	/// @brief Reports the language and units in the language command interface to the clients, and shows the VT's own UI in that language
	/// @details Called once the operator, or the tractor ECU in their place, has selected them. Saves the settings.
	void apply_selected_language();

	/// @brief Puts the country of a language like "de-DE" in the country field of the language dialog, and empties it for a picked language without one
	void fill_country_code_from_language_selection();

	/// @brief Sets the physical soft key layout, fitted to the VT version
	void apply_soft_key_layout(int columns, int rows);

	/// @brief Fills in the ISO 11783-12 identification messages and functionalities
	void configure_diagnostic_protocol();

	/// @brief Reports the Universal Terminal generation that matches the VT version
	void report_universal_terminal_generation();

	/// @brief Saves the claimed address, so the next start claims it first
	/// @param[in] address The claimed address
	void remember_claimed_address(std::uint8_t address);

	/// @brief Queues the working set's designator to be rebuilt, and the masks too if it is the active one
	/// @param[in] workingSet The working set whose objects changed
	void on_repaint_event(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet);

	/// @brief Asks GitHub if a newer release is available and tells the user if there is one
	/// @param[in] reportWhenUpToDate If true, also show a message when this is already the latest release
	void check_for_update(bool reportWhenUpToDate);

	/// @brief Handles the result of a check started by check_for_update(), on the message thread
	/// @param[in] result The outcome of the check
	/// @param[in] reportWhenUpToDate If true, also show a message when this is already the latest release
	void on_update_check_complete(const UpdateChecker::Result &result, bool reportWhenUpToDate);

	/// @brief Stops the CAN interface after the adapter was lost, and starts it again from try_reconnect()
	void start_reconnecting();

	/// @brief Tries to start the CAN interface again, once every RECONNECT_INTERVAL_MS
	void try_reconnect();

	/// @brief Returns the address of the Proemion CANlink, if that is the CAN driver in use
	/// @returns The configured address, or an empty string for any other driver
	static std::string canlink_address();

	/// @brief Checks in the background if the CANlink answers, because opening one which doesn't blocks for seconds
	/// @details Each call returns the result of the check started by an earlier call, or starts a new one.
	/// @returns True if the CANlink answered, or if another CAN driver is in use
	bool is_canlink_reachable();

	/// @brief Opens the CANlink once and closes it again, which blocks for seconds if it doesn't answer
	/// @param[in] address The address of the CANlink
	/// @returns True if the CANlink answered
	static bool check_canlink(const std::string &address);

	/// @brief Gives up connecting or reconnecting, as if the user pressed Stop
	void stop_reconnecting();

	/// @brief Returns if the CAN interface is to be started once the adapter is connected
	/// @returns `true` while connecting or reconnecting
	bool is_waiting_for_adapter() const;

	/// @brief Notes how a reconnect attempt ended, and when, for the next one
	void finish_reconnect_attempt();

	/// @brief Stops the CAN interface, keeps the configured frame handlers and resets the started state
	void stop_can_interface();

	/// @brief Stops the CAN interface and tells the user why, using the last error of the channel 0 driver
	/// @param[in] title The title of the alert
	void stop_can_interface_with_alert(const String &title);

	/// @brief Logs a CAN interface problem and shows it in an alert
	/// @param[in] title The title of the alert
	/// @param[in] reason The details, or an empty string to tell the user to check the CAN hardware
	void show_can_alert(const String &title, const std::string &reason);

	/// @brief Looks up the picked CAN adapter in a fresh listing and points the driver in use at it
	/// @details Kvaser renumbers its channels, so it's pointed at the adapter's current channel, or with no adapter
	/// picked, at the first connected Kvaser device. A CANsub is pointed at the picked channel, or with none picked,
	/// at the first channel found. The AX141150 opens no serial port without a picked adapter, because a Bluetooth
	/// serial port can belong to any device. If the picked adapter can't be confirmed, nothing is opened.
	/// @param[out] reason Why the adapter can't be used, if it can't
	/// @returns `false` if the picked adapter, or for Kvaser and CANsub any device, isn't connected, or the AX141150 has no picked adapter, otherwise `true`
	bool select_saved_can_adapter(std::string &reason);

	/// @brief Reads the saved adapter of a driver from the hardware settings, if one was saved
	/// @param[in] settings The hardware settings
	/// @param[in] driverIndex The index of the driver the adapter belongs to
	void load_saved_can_adapter(const ValueTree &settings, std::uint32_t driverIndex);
#ifdef ISOBUS_CANSUB_AVAILABLE
	/// @brief Points the CANsub driver at a listed channel
	/// @param[in] driver The CANsub driver, which must be closed
	/// @param[in] name The `name` of the channel in the listing, like "1a2b3c4d-eth.local@1"
	static void point_cansub_driver(isobus::CANsubPlugin &driver, const std::string &name);
#endif

	/// @brief Replaces a driver that takes its adapter in the constructor (PCAN, candleLight, AX141150) with one for an adapter
	/// @details The new driver is assigned to channel 0 if the old one was, so the selected driver is still found in
	/// the CAN driver list when saving and in the dialog. SocketCAN is renamed instead, and other drivers are left alone.
	/// The CAN interface must be stopped.
	/// @param[in] driverIndex The index of the driver in the CAN driver list
	/// @param[in] name The `name` of the adapter in the driver's listing, or empty for the driver's default
	void make_driver_for_adapter(std::uint32_t driverIndex, const std::string &name);

	/// @brief Starts the CAN interface, and stops it again if a channel could not be opened. On Android the AX141150 is
	/// connected in the background first.
	/// @param[in] retry Whether to keep trying when a channel could not be opened, instead of showing an alert
	void start_can_interface(bool retry = false);

	/// @brief Opens the channels, and stops the CAN interface again if one could not be opened
	/// @param[in] retry Whether to keep trying when a channel could not be opened, instead of showing an alert
	void open_can_interface(bool retry);

#if JUCE_ANDROID
	/// @brief Starts the CAN interface on a driver that finished connecting, unless Stop was pressed meanwhile
	/// @param[in] driver The driver, or nullptr if it is gone
	void on_can_driver_connected(const std::shared_ptr<isobus::CANHardwarePlugin> &driver);
#endif

	/// @brief Cancels connecting in the background, if that is going on
	void cancel_connecting();

	void clear_iso_data();

	static constexpr int CAN_STATUS_INDICATOR_WIDTH = 150;
	static constexpr std::uint32_t CAN_SILENCE_TIMEOUT_MS = 3000;
	static constexpr std::uint32_t CAN_STATUS_BLINK_MS = 500;
	static constexpr std::uint32_t CAN_TRAFFIC_UPDATE_MS = 1000;
	static constexpr std::uint32_t RECONNECT_INTERVAL_MS = 2000;
	static constexpr juce::int64 UPDATE_CHECK_INTERVAL_MS = 60LL * 60LL * 1000LL;
	std::string screenCaptureDirArgument = "";
	ASCIILogFile &canLog;

	juce::ApplicationCommandManager mCommandManager;
	UpdateChecker updateChecker;
	ScreenComponent screen;
	TouchMenuBar menuBar;
	LoggerComponent logger;
	Viewport loggerViewport;
	Component dialogStage; ///< On Android the dialogs' parent, tall so AlertWindow doesn't cut them to the screen
	juce::Component::SafePointer<juce::Component> shownDialog; ///< The dialog last shown with show_dialog()
	int fittingHeight = 0; ///< The height the masks are fitted into, or 0 for this component's own height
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
	AudioSignalSource audioSignalSource;
	MixerAudioSource audioMixer; ///< Mixes the alarm clip and the Control Audio Signal tone
	AudioSourcePlayer audioPlayer;
	AudioDeviceManager mAudioDeviceManager;
	std::unique_ptr<isobus::TimeDateInterface> timeServingInterface;
	std::unique_ptr<isobus::DiagnosticProtocol> diagnosticProtocol;
	std::unique_ptr<TractorLanguageRequest> tractorLanguageRequest; ///< Only while no language is selected. It stays until the program ends, as the CAN threads may call into it.
	std::unique_ptr<AlertWindow> popupMenu;
	std::map<std::uint64_t, juce::Component::SafePointer<AlertWindow>> operatorNoticeBoxes; ///< The last notice of each working set master, by NAME
	std::unique_ptr<ConfigureHardwareWindow> configureHardwareWindow;
	std::unique_ptr<DiagnosticsWindow> diagnosticsWindow;
	std::vector<std::shared_ptr<isobus::CANHardwarePlugin>> &parentCANDrivers;
	SavedCANAdapter savedCANAdapter; ///< The CAN adapter the user picked
	std::uint32_t savedCANAdapterDriver = NO_DRIVER_INDEX; ///< Which driver the picked adapter belongs to
	int alarmAckKeyCode = juce::KeyPress::escapeKey;
	juce::int64 lastUpdateCheck = 0;
	juce::String skippedUpdateVersion;
	juce::String ecuPartNumber = "AgIsoVirtualTerminal";
	juce::String ecuSerialNumber; ///< Unique per install, see Settings::ensure_serial_number()
	juce::String ecuHardwareId = "Generic";
	juce::var claimedAddress; ///< The last claimed address, void if there is none
	juce::String claimedAddressName; ///< The NAME the address was claimed with, in hex
	isobus::EventCallbackHandle addressClaimedListener = 0;
	std::uint8_t vtNumber = 1; // VT number in the range of 1-32
	std::uint8_t numberOfPoolsToRender = 0;
	bool needToRepaint = false;
	std::set<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> workingSetsToRedraw;
	std::atomic<std::uint32_t> lastCanFrameTimestamp_ms = { 0 };
	std::uint32_t canTrafficTimestamp_ms = 0;
	int canTraffic_kbps = 0;
	bool isCanStatusDimmed = false;
	bool canAdapterConnected = false;
	bool canInterfaceRunning = false;
	bool autostart = false;
	bool hasStartBeenCalled = false;
	bool isReconnecting = false; ///< The adapter was lost and the CAN interface is started again when it is back
	std::shared_ptr<isobus::CANHardwarePlugin> connectingDriver; ///< The driver that is connecting in the background, or nullptr
	bool canReconnecting = false; ///< is_waiting_for_adapter() as the status indicator last showed it
	std::uint32_t reconnectAttemptTimestamp_ms = 0;
	std::future<bool> canlinkCheck; ///< The check started by is_canlink_reachable(). Declared after the logger, which it writes to until it is done. Closing the app waits for it, which can take a few seconds.
	juce::Component::SafePointer<ServerMainComponent> wakeTarget{ this }; // Made before the CAN thread starts, as JUCE sets up a weak reference holder without a lock
	bool alarmAckKeyPressed = false;
	bool showAckButton = true;
	bool checkForUpdatesOnStartup = true;
	bool alwaysOnTop = false;
	bool restoreOnAlarm = true; ///< Bring the window back when an alarm mask is shown
#if JUCE_ANDROID
	bool fitMasksToWindow = true; ///< The window is the whole screen and cannot be resized to show masks that are cut off
#else
	bool fitMasksToWindow = false; ///< Scale the masks to fill the window instead of drawing them at their reported size
#endif
	bool needToApplyAlwaysOnTop = true; ///< Set when the window still has to be told about the setting
	juce::String savedWindowState; ///< The window geometry loaded from the settings file
	bool needToApplyWindowState = true; ///< Set until the saved geometry has been given to the window
	bool languageSelected = false; ///< The operator, or the tractor ECU in their place, has selected the language and units

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ServerMainComponent)
};

#endif // SERVER_MAIN_COMPONENT_HPP

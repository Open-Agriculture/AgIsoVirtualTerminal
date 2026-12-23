//================================================================================================
/// @file VTCoreWindow.hpp
///
/// @brief Declares what the VT core needs from the window that presents it.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef VT_CORE_WINDOW_HPP
#define VT_CORE_WINDOW_HPP

#include "isobus/isobus/isobus_virtual_terminal_objects.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

/// @brief What the VT core asks of the window that draws the working sets and takes the user's input
class VTCoreWindow
{
public:
	/// @brief The outcome of a Screen Capture request
	struct ScreenCaptureResult
	{
		std::uint8_t errorBits; ///< The Screen Capture response error bits, 0 when it succeeded
		std::uint16_t imageId; ///< The saved image number, 0 when none was saved
	};

	/// @brief What the operator is told about a working set
	enum class OperatorNotice
	{
		ObjectPoolRejected,
		ObjectPoolTransferAborted,
		ConnectionLost
	};

	virtual ~VTCoreWindow() = default;

	/// @brief Asks for VTCore::update() to run soon
	/// @details May be called from any thread. It must only schedule VTCore::update() on the thread that owns the core.
	virtual void request_update() = 0;

	/// @brief Closes the input dialog the working set has open, without taking its value
	/// @param[in] workingSet The working set whose input is aborted
	/// @returns The object ID of the input that was aborted, or NULL_OBJECT_ID when there was none
	virtual std::uint16_t abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) = 0;

	/// @brief Shows the VT number on the screen
	virtual void identify_vt() = 0;

	/// @brief Saves the screen to an image
	/// @param[in] item The Screen Capture item the client asked for
	/// @param[in] path The Screen Capture path the client asked for
	/// @returns The error bits and the number of the saved image
	virtual ScreenCaptureResult screen_capture(std::uint8_t item, std::uint8_t path) = 0;

	/// @brief Draws the new active data or alarm mask of a working set
	/// @param[in] workingSet The working set whose mask is shown
	/// @param[in] maskReplaced True if the mask on screen is a different one from before
	virtual void show_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced) = 0;

	/// @brief Draws the new active soft key mask of a working set
	/// @param[in] workingSet The working set whose soft keys are shown
	/// @param[in] maskReplaced True if the soft key mask on screen is a different one from before
	virtual void show_active_soft_key_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced) = 0;

	/// @brief Empties the mask areas, as no working set is active anymore
	virtual void working_set_cleared() = 0;

	/// @brief Redraws the active working set's data mask and soft key mask from their objects
	virtual void repaint_data_and_soft_key_mask() = 0;

	/// @brief Redraws the working set selector from the list of managed working sets
	/// @param[in] workingSets The working sets the server manages
	virtual void update_drawn_working_sets(const std::vector<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> &workingSets) = 0;

	/// @brief Closes the input dialog of a working set whose object pool was replaced, if its input is gone
	/// @param[in] workingSet The working set whose object pool was replaced
	virtual void close_replaced_input_dialog(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) = 0;

	/// @brief Forgets what the mask areas keep of a working set that is gone
	/// @param[in] workingSet The working set that is gone
	virtual void on_working_set_disconnect(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) = 0;

	/// @brief Shows the acknowledge button when the active mask is an alarm mask and the setting asks for it
	virtual void update_ack_button_visibility() = 0;

	/// @brief Opens an input on the shown data mask, as the working set asked with Select Input Object
	/// @param[in] workingSet The working set that selected the input
	/// @param[in] objectID The input object
	virtual void open_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID) = 0;

	/// @brief Plays the alarm clip of the signal, replacing the one that is playing
	/// @param[in] signal The acoustic signal of the alarm mask now shown, None when no alarm is shown
	virtual void set_alarm_sound(isobus::AlarmMask::AcousticSignal signal) = 0;

	/// @brief Called when a different alarm mask is shown, also one without a sound
	virtual void on_alarm_shown() = 0;

	/// @brief Returns true while the alarm clip is playing
	virtual bool is_alarm_sound_playing() const = 0;

	/// @brief Plays the tone of a Control Audio Signal command, replacing the one that is playing
	/// @param[in] activations How many times the tone is played, 1 to 255
	/// @param[in] frequencyHz The tone frequency
	/// @param[in] onTimeMs How long each tone is played, more than 0
	/// @param[in] offTimeMs The pause after each tone
	/// @param[in] volumePercent The volume, 0 to 100
	virtual void play_audio_signal(std::uint8_t activations, std::uint16_t frequencyHz, std::uint16_t onTimeMs, std::uint16_t offTimeMs, std::uint8_t volumePercent) = 0;

	/// @brief Stops the tone that is playing, if any
	virtual void stop_audio_signal() = 0;

	/// @brief Changes the volume of the tone that is playing
	/// @param[in] volumePercent The volume, 0 to 100
	virtual void set_audio_signal_volume(std::uint8_t volumePercent) = 0;

	/// @brief Runs the work later on the thread that owns the core, and drops it if the window or the core is gone by then
	/// @param[in] work What to run
	virtual void post(std::function<void()> work) = 0;

	/// @brief Tells the operator that something went wrong with a working set
	/// @param[in] workingSet The working set it happened to
	/// @param[in] notice What happened
	/// @param[in] errorCodes For a rejected pool, the error codes of its End of Object Pool response
	/// @param[in] faultingObjectID For a rejected pool, the faulty object, or NULL_OBJECT_ID
	virtual void show_operator_notice(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, OperatorNotice notice, std::uint8_t errorCodes, std::uint16_t faultingObjectID) = 0;
};

#endif // VT_CORE_WINDOW_HPP

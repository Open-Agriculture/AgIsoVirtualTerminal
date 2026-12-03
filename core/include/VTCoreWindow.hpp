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

#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include <cstdint>
#include <memory>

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

	/// @brief Draws the working set in the selector, and remembers if its object pool was rejected
	/// @param[in] workingSet The working set whose object pool was parsed
	/// @param[in] success True if the object pool was accepted
	virtual void object_pool_parse_finished(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool success) = 0;

	/// @brief Activates a working set while none is active
	/// @param[in] workingSet The working set to activate
	virtual void select_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) = 0;

	/// @brief Removes a working set from the renderers and the selector, and selects another one if none is active
	/// @param[in] workingSet The working set that is gone
	virtual void stop_presenting_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) = 0;
};

#endif // VT_CORE_WINDOW_HPP

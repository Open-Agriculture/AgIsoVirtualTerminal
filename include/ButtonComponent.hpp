//================================================================================================
/// @file ButtonComponent.hpp
///
/// @brief Defines a GUI component to draw a button.
/// @author Adrian Del Grosso
///
/// @copyright 2023 Adrian Del Grosso
//================================================================================================
#ifndef BUTTON_COMPONENT_HPP
#define BUTTON_COMPONENT_HPP

#include "isobus/isobus/isobus_virtual_terminal_objects.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include "JuceHeader.h"

class ButtonComponent : public isobus::Button
  , public Button
{
public:
	ButtonComponent(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, isobus::Button sourceObject);

	void paint(Graphics &g) override;

	void paintOverChildren(Graphics &g) override;

	void paintButton(Graphics &g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

	void set_options(std::uint8_t value) override;

	void set_pressed(bool isPressed);

	/// @brief Releases the button after a short hold, so a quick tap is still seen pressed
	void release_after_hold();

private:
	/// @brief Ends a hold, unless the button was pressed or released again since
	static void end_press_hold(Component::SafePointer<ButtonComponent> button, std::uint32_t hold);

	static constexpr int PRESS_HOLD_MS = 100; ///< How long a released button stays drawn pressed

	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> parentWorkingSet;
	std::vector<std::shared_ptr<Component>> childComponents;
	std::uint32_t pressHold = 0; ///< Counts presses and releases, so an old hold can't release a newer press
	bool pressed = false;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ButtonComponent)
};

#endif // BUTTON_COMPONENT_HPP

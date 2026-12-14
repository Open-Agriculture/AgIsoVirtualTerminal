//================================================================================================
/// @file PhoneLayoutComponent.hpp
///
/// @brief Holds the VT on Android, clear of the camera cutout, with the log as a page below it.
/// @author Gunics Balázs
///
/// @copyright 2026 The Open-Agriculture Contributors
//================================================================================================
#ifndef PHONE_LAYOUT_COMPONENT_HPP
#define PHONE_LAYOUT_COMPONENT_HPP

#include "ServerMainComponent.hpp"

#include <JuceHeader.h>

/// @brief The main window's content on Android. Dragging doesn't scroll to the log, as touches on the masks belong to the implements.
class PhoneLayoutComponent : public Component
  , public ApplicationCommandTarget
  , private Timer
{
public:
	/// @brief Constructor
	/// @param[in] serverToOwn The VT, owned from here on
	explicit PhoneLayoutComponent(ServerMainComponent *serverToOwn);

	void paint(Graphics &graphics) override;

	void resized() override;

	/// @brief Points the menu to the VT, as JUCE looks for commands from the window's content up
	/// @returns The VT
	ApplicationCommandTarget *getNextCommandTarget() override;

	void getAllCommands(Array<CommandID> &commands) override;

	void getCommandInfo(CommandID commandID, ApplicationCommandInfo &result) override;

	bool perform(const InvocationInfo &info) override;

private:
	/// @brief Returns the part of this component clear of the display cutout
	/// @returns The safe area, or empty when there is no display yet
	Rectangle<int> safe_area() const;

	/// @brief Fits the VT into the safe area, with the log a page below it when shown
	void lay_out();

	/// @brief Lays out again when the safe area or the log changed
	void timerCallback() override;

	static constexpr int SCROLL_BAR_THICKNESS = 24; ///< Wide enough for a finger

	std::unique_ptr<ServerMainComponent> server; ///< Declared before the viewport, so it outlives it
	Viewport viewport;
	Rectangle<int> lastSafeArea;
	bool logShown = false;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhoneLayoutComponent)
};

#endif // PHONE_LAYOUT_COMPONENT_HPP

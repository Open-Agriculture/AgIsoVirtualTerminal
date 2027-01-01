//================================================================================================
/// @file BusTrafficWindow.hpp
///
/// @brief Defines a separate window that shows which devices send which messages on the bus.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#pragma once

#include "BusTrafficComponent.hpp"

/// @brief A window hosting the bus traffic component, opened from the menu bar
class BusTrafficWindow : public DocumentWindow
{
public:
	/// @brief Creates the window, hidden
	/// @param[in] traffic The traffic counts to show, which must outlive the window
	explicit BusTrafficWindow(BusTraffic &traffic);

	void closeButtonPressed() override;

	/// @brief Sets the title and the texts of the content in the current language
	void update_texts();

	static constexpr int WIDTH = 1070;
	static constexpr int HEIGHT = 400;

protected:
	void visibilityChanged() override;

private:
	BusTrafficComponent content;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BusTrafficWindow)
};

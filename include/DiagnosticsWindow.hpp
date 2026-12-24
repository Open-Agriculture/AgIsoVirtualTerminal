//================================================================================================
/// @file DiagnosticsWindow.hpp
///
/// @brief Defines a separate window that shows the active (DM1) and previously active (DM2)
/// diagnostic trouble codes reported by control functions on the bus.
/// @author Sujan Dumaru
///
/// @copyright 2026 The Open-Agriculture Developers
//================================================================================================
#pragma once

#include "DiagnosticsComponent.hpp"

class ServerMainComponent;

/// @brief A window hosting the diagnostics component, opened from the menu bar
class DiagnosticsWindow : public DocumentWindow
{
public:
	DiagnosticsWindow(ServerMainComponent &parentComponent, std::shared_ptr<isobus::InternalControlFunction> serverControlFunction, const isobus::LanguageCommandInterface &languageCommandInterface);

	void closeButtonPressed() override;
	void resized() override;

	/// @brief Sets the title and the button text in the UI language, and repaints the list
	void update_texts();

	ServerMainComponent &parentServer;

private:
	void on_read_button_clicked();

	/// @brief Turns the button off during a read, and keeps the previous codes in view until it is over or the user scrolls
	void on_reading_previous_codes_changed(bool isReading);

	void scroll_to_previous_codes();

	static constexpr int BUTTON_HEIGHT = 28;

	DiagnosticsComponent content;
	Viewport viewport;
	TextButton readButton;
	Component windowContent;
	int followedViewY = 0; ///< Where the last scroll to the previous codes left the view

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DiagnosticsWindow)
};

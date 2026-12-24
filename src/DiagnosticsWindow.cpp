//================================================================================================
/// @file DiagnosticsWindow.cpp
///
/// @brief Implements a separate window that shows the active (DM1) and previously active (DM2)
/// diagnostic trouble codes reported by control functions on the bus.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#include "DiagnosticsWindow.hpp"

DiagnosticsWindow::DiagnosticsWindow(ServerMainComponent &parentComponent, std::shared_ptr<isobus::InternalControlFunction> serverControlFunction, const isobus::LanguageCommandInterface &languageCommandInterface) :
  DocumentWindow(TRANS("Diagnostics"), juce::Desktop::getInstance().getDefaultLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId), DocumentWindow::closeButton),
  parentServer(parentComponent),
  content(std::move(serverControlFunction), languageCommandInterface)
{
	setOpaque(true);
	setResizable(true, true);
	setSize(DiagnosticsComponent::WIDTH + 40, 400);
	content.setSize(DiagnosticsComponent::WIDTH, 400);
	viewport.setViewedComponent(&content, false);
	viewport.setScrollBarsShown(true, false);
	readButton.onClick = [this]() { on_read_button_clicked(); };
	content.onReadingPreviousCodesChanged = [this](bool isReading) { on_reading_previous_codes_changed(isReading); };
	update_texts();
	windowContent.addAndMakeVisible(readButton);
	windowContent.addAndMakeVisible(viewport);
	setContentNonOwned(&windowContent, false);
}

void DiagnosticsWindow::closeButtonPressed()
{
	setVisible(false);
}

void DiagnosticsWindow::resized()
{
	DocumentWindow::resized();

	auto area = windowContent.getLocalBounds();
	readButton.setBounds(area.removeFromTop(BUTTON_HEIGHT));
	viewport.setBounds(area);
	content.setSize(viewport.getMaximumVisibleWidth(), content.getHeight());
	content.update_content_height();
}

void DiagnosticsWindow::update_texts()
{
	setName(TRANS("Diagnostics"));
	readButton.setButtonText(TRANS("Read previous codes"));
	content.update_content_height();
}

void DiagnosticsWindow::on_read_button_clicked()
{
	readButton.setEnabled(false);
	content.read_previous_codes();
	scroll_to_previous_codes();
}

void DiagnosticsWindow::on_reading_previous_codes_changed(bool isReading)
{
	// A shorter list moves the view by itself, so only another position means that the user has scrolled
	const int expectedViewY = jmin(followedViewY, content.getHeight() - viewport.getMaximumVisibleHeight());

	// The button is on again when an answer comes after the read, which should not move the list
	if (!readButton.isEnabled() && (expectedViewY == viewport.getViewPositionY()))
	{
		scroll_to_previous_codes();
	}
	readButton.setEnabled(!isReading);
}

void DiagnosticsWindow::scroll_to_previous_codes()
{
	viewport.setViewPosition(0, content.get_previous_codes_y());
	followedViewY = viewport.getViewPositionY();
}

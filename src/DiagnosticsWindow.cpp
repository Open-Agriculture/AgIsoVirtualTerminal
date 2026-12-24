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

DiagnosticsWindow::DiagnosticsWindow(ServerMainComponent &parentComponent, std::shared_ptr<isobus::InternalControlFunction> serverControlFunction) :
  DocumentWindow(TRANS("Diagnostics"), juce::Desktop::getInstance().getDefaultLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId), DocumentWindow::closeButton),
  parentServer(parentComponent),
  content(std::move(serverControlFunction))
{
	setOpaque(true);
	setResizable(true, true);
	setSize(DiagnosticsComponent::WIDTH + 40, 400);
	content.setSize(DiagnosticsComponent::WIDTH, 400);
	viewport.setViewedComponent(&content, false);
	viewport.setScrollBarsShown(true, false);
	readButton.onClick = [this]() { content.read_previous_codes(); };
	content.onReadingPreviousCodesChanged = [this](bool isReading) { readButton.setEnabled(!isReading); };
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
	content.repaint();
}

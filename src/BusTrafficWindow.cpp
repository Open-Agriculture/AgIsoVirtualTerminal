//================================================================================================
/// @file BusTrafficWindow.cpp
///
/// @brief Implements a separate window that shows which devices send which messages on the bus.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#include "BusTrafficWindow.hpp"

BusTrafficWindow::BusTrafficWindow(BusTraffic &traffic) :
  DocumentWindow(TRANS("Bus Traffic"), juce::Desktop::getInstance().getDefaultLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId), DocumentWindow::closeButton),
  content(traffic)
{
	setOpaque(true);
	setResizable(true, true);
	setSize(WIDTH, HEIGHT);
	setContentNonOwned(&content, false);
}

void BusTrafficWindow::closeButtonPressed()
{
	setVisible(false);
}

void BusTrafficWindow::update_texts()
{
	setName(TRANS("Bus Traffic"));
	content.update_texts();
}

void BusTrafficWindow::visibilityChanged()
{
	DocumentWindow::visibilityChanged();
	content.set_active(isVisible());
}

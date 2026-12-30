/*******************************************************************************
** @file       ConfigureHardwareWindow.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/

#include "ConfigureHardwareWindow.hpp"

#include "DataMaskRenderAreaComponent.hpp"

ConfigureHardwareWindow::ConfigureHardwareWindow(ServerMainComponent &parentComponent, std::vector<std::shared_ptr<isobus::CANHardwarePlugin>> &canDrivers) :
  DocumentWindow(TRANS("Configure Hardware"), juce::Desktop::getInstance().getDefaultLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId), DocumentWindow::closeButton),
  parentServer(parentComponent),
  content(*this, canDrivers)
{
	setOpaque(true);
	content.setSize(ConfigureHardwareComponent::WIDTH, ConfigureHardwareComponent::HEIGHT);
	// The window grows by its title bar, so the buttons at the bottom of the content are never cut off
	setContentNonOwned(&content, true);
}

void ConfigureHardwareWindow::closeButtonPressed()
{
	exitModalState(0);
	setVisible(false);
	// This window is hidden rather than destroyed, so its text caret would otherwise outlive it
	DataMaskRenderAreaComponent::release_text_input_focus();
}

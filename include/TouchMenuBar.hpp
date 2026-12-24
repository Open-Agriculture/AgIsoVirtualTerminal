//================================================================================================
/// @file       TouchMenuBar.hpp
///
/// @brief 		A menu bar which also works with a finger
/// @author     Sujan Dumaru
///
/// @copyright  The Open-Agriculture Developers
//================================================================================================

#ifndef TOUCH_MENU_BAR_HPP
#define TOUCH_MENU_BAR_HPP

#include "JuceHeader.h"

class TouchMenuBar : public juce::MenuBarComponent
{
public:
	void mouseDown(const juce::MouseEvent &event) override;
	void mouseDrag(const juce::MouseEvent &event) override;
	void mouseMove(const juce::MouseEvent &event) override;
};

#endif // TOUCH_MENU_BAR_HPP

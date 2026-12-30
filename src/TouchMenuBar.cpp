/*******************************************************************************
** @file       TouchMenuBar.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "TouchMenuBar.hpp"

void TouchMenuBar::mouseDown(const juce::MouseEvent &event)
{
	if (event.source.isTouch())
	{
		juce::MenuBarComponent::mouseDrag(event); // Unlike mouseDown, also switches when another menu is open
	}
	juce::MenuBarComponent::mouseDown(event);
}

void TouchMenuBar::mouseDrag(const juce::MouseEvent &event)
{
	// While a finger is down, JUCE also reports a drag at the position of a mouse which isn't pressed
	if (event.source.isDragging())
	{
		juce::MenuBarComponent::mouseDrag(event);
	}
}

void TouchMenuBar::mouseMove(const juce::MouseEvent &event)
{
	// A tap starts with a move. If that opened the menu, the press of the same tap would close it again.
	if (!event.source.isTouch())
	{
		juce::MenuBarComponent::mouseMove(event);
	}
}

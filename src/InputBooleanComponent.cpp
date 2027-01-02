/*******************************************************************************
** @file       InputBooleanComponent.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "InputBooleanComponent.hpp"
#include "JuceManagedWorkingSetCache.hpp"

InputBooleanComponent::InputBooleanComponent(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, isobus::InputBoolean sourceObject) :
  isobus::InputBoolean(sourceObject),
  parentWorkingSet(workingSet)
{
	setOpaque(false);
	setSize(get_width(), get_height());

	setEnabled(get_enabled());
}

void InputBooleanComponent::paint(Graphics &g)
{
	g.setColour(JuceManagedWorkingSetCache::get_colour(parentWorkingSet, get_background_color()));
	g.fillRect(0, 0, static_cast<int>(get_width()), static_cast<int>(get_height()));

	g.setColour(Colour::fromFloatRGBA(0.0f, 0.0f, 0.0f, 1.0f));
	const auto font = std::dynamic_pointer_cast<isobus::FontAttributes>(get_object_by_id(get_foreground_colour_object_id(), parentWorkingSet->get_object_tree()));

	if (nullptr != font)
	{
		g.setColour(JuceManagedWorkingSetCache::get_colour(parentWorkingSet, font->get_colour()));
	}

	bool isChecked = (0 != get_value());
	const auto variable = std::dynamic_pointer_cast<isobus::NumberVariable>(get_object_by_id(get_variable_reference(), parentWorkingSet->get_object_tree()));

	if (nullptr != variable)
	{
		isChecked = variable->get_value();
	}

	if (isChecked)
	{
		g.drawLine(0, get_height() / 2, get_width() / 2, get_height());
		g.drawLine(get_width() / 2, get_height(), get_width(), 0);
	}

	// If disabled, try and show that by drawing some semi-transparent grey
	if (!get_enabled())
	{
		g.fillAll(Colour::fromFloatRGBA(0.5f, 0.5f, 0.5f, 0.5f));
	}
}

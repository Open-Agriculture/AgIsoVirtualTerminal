/*******************************************************************************
** @file       InputListComponent.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "InputListComponent.hpp"
#include "JuceManagedWorkingSetCache.hpp"

#include <algorithm>

InputListComponent::InputListComponent(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, isobus::InputList sourceObject) :
  isobus::InputList(sourceObject),
  parentWorkingSet(workingSet)
{
	setSize(get_width(), get_height());
	setOpaque(false);
	onChanged(true);
}

void InputListComponent::paint(Graphics &)
{
}

void InputListComponent::paintOverChildren(Graphics &g)
{
	if (!get_option(Options::Enabled))
	{
		g.fillAll(Colour::fromFloatRGBA(0.5f, 0.5f, 0.5f, 0.5f));
	}
	else if (get_number_children() > 0)
	{
		// Add a chevron and an outline to show that this input has choices
		const float width = static_cast<float>(getWidth());
		const float height = static_cast<float>(getHeight());
		const auto dark = Colour(0xff303030);
		const float half = std::min({ 5.0f, width / 8.0f, (height - 4.0f) / 2.0f });

		if (half >= 2.5f)
		{
			const float centreX = width - half - 5.0f;
			const float centreY = height / 2.0f;
			const float drop = half * 0.6f;
			Path chevron;
			chevron.startNewSubPath(centreX - half, centreY - drop);
			chevron.lineTo(centreX, centreY + drop);
			chevron.lineTo(centreX + half, centreY - drop);
			g.setColour(Colours::white);
			g.strokePath(chevron, PathStrokeType(4.0f, PathStrokeType::curved, PathStrokeType::rounded));
			g.setColour(dark);
			g.strokePath(chevron, PathStrokeType(2.0f, PathStrokeType::curved, PathStrokeType::rounded));
		}
		g.setColour(dark.withAlpha(0.7f));
		g.drawRoundedRectangle(0.75f, 0.75f, width - 1.5f, height - 1.5f, 3.0f, 1.5f);
	}
}

void InputListComponent::onChanged(bool initial)
{
	childComponent.reset();

	std::uint32_t selectedIndex = get_value();

	if (isobus::NULL_OBJECT_ID != get_variable_reference())
	{
		auto child = get_object_by_id(get_variable_reference(), parentWorkingSet->get_object_tree());

		if (nullptr != child)
		{
			if (isobus::VirtualTerminalObjectType::NumberVariable == child->get_object_type())
			{
				selectedIndex = std::static_pointer_cast<isobus::NumberVariable>(child)->get_value();
			}
		}
	}

	if ((get_number_children() > 0) &&
	    (selectedIndex < static_cast<std::uint32_t>(get_number_children())))
	{
		// The number variable will always be the first one
		auto listItem = get_object_by_id(get_child_id(static_cast<std::uint16_t>(selectedIndex)), parentWorkingSet->get_object_tree());
		childComponent = JuceManagedWorkingSetCache::create_component(parentWorkingSet, listItem);

		if (nullptr != childComponent)
		{
			addAndMakeVisible(*childComponent);
			childComponent->setTopLeftPosition(0, 0);
		}
	}

	if (!initial)
	{
		repaint();
	}
}

/*******************************************************************************
** @file       WorkingSetSelectorComponent.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "WorkingSetSelectorComponent.hpp"
#include "DesignatorFit.hpp"
#include "JuceManagedWorkingSetCache.hpp"
#include "VTCore.hpp"
#include "WorkingSetLoadingIndicatorComponent.hpp"

WorkingSetSelectorComponent::WorkingSetSelectorComponent(VTCore &server) :
  parentServer(server)
{
	setOpaque(false);

	// The server is not fully constructed yet, so ScreenComponent sets the real height when it lays itself out
	setSize(WIDTH, 0);
}

void WorkingSetSelectorComponent::update_drawn_working_sets(const std::vector<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> &managedWorkingSetList)
{
	children.clear();

	for (std::size_t i = 0; i < managedWorkingSetList.size(); i++)
	{
		children.push_back({ managedWorkingSetList.at(i) });

		if ((nullptr != managedWorkingSetList.at(i)->get_working_set_object()) ||
		    managedWorkingSetList.at(i)->is_object_pool_transfer_in_progress())
		{
			children.back().childComponents.push_back(getWorkingSetChildComponent(managedWorkingSetList.at(i), i));
		}
	}

	repaint();
}

void WorkingSetSelectorComponent::paint(Graphics &g)
{
	g.setColour(getLookAndFeel().findColour(ResizableWindow::backgroundColourId));
	g.fillAll();

	// a designator rarely matches the button's aspect ratio, so fill the letterboxing with its own
	// background colour instead of leaving the app's default panel colour showing through
	for (std::size_t i = 0; i < children.size(); i++)
	{
		const auto &workingSet = children.at(i).workingSet;
		auto workingSetObject = workingSet->get_working_set_object();

		if (nullptr != workingSetObject)
		{
			auto vtColour = workingSet->get_colour(workingSetObject->get_background_color());
			g.setColour(Colour::fromFloatRGBA(vtColour.r, vtColour.g, vtColour.b, 1.0f));
			g.fillRect(button_bounds(static_cast<int>(i)));
		}
	}
}

// the active highlight straddles the button edge, and a designator scaled to fill the button is a child
// component, so JUCE paints it after paint() and would cover the highlight's inner half
void WorkingSetSelectorComponent::paintOverChildren(Graphics &g)
{
	paint_highlight(g, parentServer.get_active_working_set());
}

void WorkingSetSelectorComponent::paint_highlight(Graphics &g, const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &activeWorkingSet) const
{
	if ((nullptr == activeWorkingSet) || (nullptr == activeWorkingSet->get_control_function()))
	{
		return;
	}
	const auto activeName = activeWorkingSet->get_control_function()->get_NAME().get_full_name();

	g.setColour(juce::Colours::yellow.withAlpha(0.4f));

	for (std::size_t i = 0; i < children.size(); i++)
	{
		auto controlFunction = children.at(i).workingSet->get_control_function();

		if ((nullptr != controlFunction) && (activeName == controlFunction->get_NAME().get_full_name()))
		{
			g.drawRoundedRectangle(button_bounds(static_cast<int>(i)).toFloat().expanded(2.0f), 4.0f, 4.0f);
		}
	}
}

void WorkingSetSelectorComponent::redraw(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet)
{
	for (std::size_t i = 0; i < children.size(); i++)
	{
		auto &child = children.at(i);

		if (workingSet == child.workingSet)
		{
			// A working set without a pool, such as after Delete Object Pool, keeps an empty slot
			if (!child.childComponents.empty())
			{
				child.childComponents.clear();
				child.childComponents.push_back(getWorkingSetChildComponent(child.workingSet, static_cast<int>(i)));
			}
			break;
		}
	}
	repaint();
}

void WorkingSetSelectorComponent::update_iop_load_indicators()
{
	for (auto &child : children)
	{
		if (child.workingSet->is_object_pool_transfer_in_progress())
		{
			for (auto &subChild : child.childComponents)
			{
				subChild->repaint();
			}
		}
	}
}

constexpr int WorkingSetSelectorComponent::button_padding()
{
	return (WIDTH - BUTTON_WIDTH) / 2;
}

juce::Rectangle<int> WorkingSetSelectorComponent::button_bounds(int index)
{
	return { button_padding(), button_padding() + index * (BUTTON_HEIGHT + button_padding()), BUTTON_WIDTH, BUTTON_HEIGHT };
}

int WorkingSetSelectorComponent::get_content_height() const
{
	return button_bounds(static_cast<int>(children.size())).getY();
}

juce::Rectangle<int> WorkingSetSelectorComponent::get_working_set_bounds(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const
{
	for (std::size_t i = 0; i < children.size(); i++)
	{
		if (workingSet == children.at(i).workingSet)
		{
			return button_bounds(static_cast<int>(i)).expanded(0, button_padding());
		}
	}
	return {};
}

std::shared_ptr<Component> WorkingSetSelectorComponent::getWorkingSetChildComponent(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, int workingSetIndex)
{
	auto workingSetObject = workingSet->get_working_set_object();
	std::shared_ptr<Component> workingSetComponent;
	if (nullptr != workingSetObject)
	{
		workingSetComponent = JuceManagedWorkingSetCache::create_component(workingSet, workingSetObject);
	}
	else
	{
		workingSetComponent = std::make_shared<WorkingSetLoadingIndicatorComponent>(workingSet, BUTTON_HEIGHT, BUTTON_WIDTH);
	}
	const auto bounds = button_bounds(workingSetIndex);

	workingSetComponent->setTopLeftPosition(bounds.getPosition());
	// Unlike a soft key, a working set designator is the only thing in its button, so artwork
	// smaller than the button is enlarged to fill it.
	fit_designator_to_button(*workingSetComponent, bounds, juce::RectanglePlacement::centred);
	addAndMakeVisible(*workingSetComponent);
	return workingSetComponent;
}

void WorkingSetSelectorComponent::mouseDown(const MouseEvent &)
{
	mouseDownTime = juce::Time::getMillisecondCounterHiRes();
}

void WorkingSetSelectorComponent::mouseUp(const MouseEvent &event)
{
	constexpr double MOVING_LIST_WINDOW_MS = 100.0;

	// A press on a moving list stops it, and one the list moved under no longer points at the button it started on
	if ((mouseDownTime - lastMovedTime) < MOVING_LIST_WINDOW_MS)
	{
		return;
	}

	const auto *viewport = findParentComponentOfClass<juce::Viewport>();

	// JUCE calls this before the viewport ends its drag
	if ((nullptr != viewport) && viewport->isCurrentlyScrollingOnDrag())
	{
		return;
	}

	auto relativeEvent = event.getEventRelativeTo(this);

	if ((button_padding() <= relativeEvent.getMouseDownX()) && (relativeEvent.getMouseDownX() < button_padding() + BUTTON_WIDTH) && (button_padding() <= relativeEvent.getMouseDownY()) && (relativeEvent.getMouseDownY() < button_padding() + (button_padding() + BUTTON_HEIGHT) * children.size()))
	{
		int workingSetIndex = (relativeEvent.getMouseDownY() - button_padding()) / (BUTTON_HEIGHT + button_padding());

		if (workingSetIndex <= 255)
		{
			parentServer.change_selected_working_set(static_cast<std::uint8_t>(workingSetIndex));
		}
		repaint();
	}
}

void WorkingSetSelectorComponent::moved()
{
	lastMovedTime = juce::Time::getMillisecondCounterHiRes();
}

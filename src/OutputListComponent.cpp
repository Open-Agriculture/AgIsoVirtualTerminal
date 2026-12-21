/*******************************************************************************
** @file       OutputListComponent.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "OutputListComponent.hpp"
#include "JuceManagedWorkingSetCache.hpp"
#include "VTCore.hpp"

OutputListComponent::OutputListComponent(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, isobus::OutputList sourceObject) :
  isobus::OutputList(sourceObject)
{
	setSize(get_width(), get_height());

	const std::uint32_t selectedIndex = VTCore::get_output_list_index(*this, workingSet);

	// An index past the end of the list, such as 255, is valid and shows nothing
	if (selectedIndex < get_number_children())
	{
		auto listItem = get_object_by_id(get_child_id(static_cast<std::uint16_t>(selectedIndex)), workingSet->get_object_tree());
		childComponent = JuceManagedWorkingSetCache::create_component(workingSet, listItem);

		if (nullptr != childComponent)
		{
			addAndMakeVisible(*childComponent);
		}
	}
}

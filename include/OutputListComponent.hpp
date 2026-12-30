//================================================================================================
/// @file OutputListComponent.hpp
///
/// @brief Defines a GUI component to draw an output list.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef OUTPUT_LIST_COMPONENT_HPP
#define OUTPUT_LIST_COMPONENT_HPP

#include "isobus/isobus/isobus_virtual_terminal_objects.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include "JuceHeader.h"

class OutputListComponent : public isobus::OutputList
  , public Component
{
public:
	OutputListComponent(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, isobus::OutputList sourceObject);

private:
	std::shared_ptr<Component> childComponent;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OutputListComponent)
};

#endif // OUTPUT_LIST_COMPONENT_HPP

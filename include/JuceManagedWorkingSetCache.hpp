//================================================================================================
/// @file JuceManagedWorkingSetCache.hpp
///
/// @author Adrian Del Grosso
///
/// @copyright 2023 Adrian Del Grosso
//================================================================================================
#ifndef JUCE_MANAGED_WORKING_SET_HPP
#define JUCE_MANAGED_WORKING_SET_HPP

#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include "JuceHeader.h"
#include "SoftKeyMaskComponent.hpp"

#include <vector>

class JuceManagedWorkingSetCache
{
public:
	static std::shared_ptr<Component> create_component(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::shared_ptr<isobus::VTObject> sourceObject);

	static void set_softkey_mask_dimension_info(const SoftKeyMaskDimensions &info);

	static const SoftKeyMaskDimensions &get_softkey_mask_dimension_info();

	/// @brief Applies the working set's colour table and colour map. The result is always opaque.
	static Colour get_colour(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, std::uint8_t colourIndex);

private:
	static SoftKeyMaskDimensions softKeyDimensionInfo;
	static std::vector<std::uint16_t> objectsBeingCreated; ///< The objects create_component() is partway through building, outermost first
	static int dataAndAlarmMaskSize;
};

#endif // JUCE_MANAGED_WORKING_SET_HPP

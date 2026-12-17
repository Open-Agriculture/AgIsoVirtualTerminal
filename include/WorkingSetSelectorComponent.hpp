//================================================================================================
/// @file WorkingSetSelectorComponent.hpp
///
/// @brief Defines a GUI component allow selecting the active working set.
/// @author Adrian Del Grosso
///
/// @copyright 2023 Adrian Del Grosso
//================================================================================================
#ifndef WORKING_SET_SELECTOR_COMPONENT_HPP
#define WORKING_SET_SELECTOR_COMPONENT_HPP

#include "WorkingSetComponent.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include "JuceHeader.h"

#include <vector>

class VTCore;

class WorkingSetSelectorComponent : public Component
{
public:
	WorkingSetSelectorComponent(VTCore &server);

	void update_drawn_working_sets(const std::vector<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> &managedWorkingSetList);

	void paint(Graphics &g) override;
	void paintOverChildren(Graphics &g) override;

	/// @brief Draws the highlight around a working set's button
	/// @param g The graphics to draw with
	/// @param activeWorkingSet The working set to highlight; nothing is drawn if it is null or has no control function
	void paint_highlight(Graphics &g, const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &activeWorkingSet) const;

	void mouseDown(const MouseEvent &event) override;
	void mouseUp(const MouseEvent &event) override;
	void moved() override;

	/// @brief Rebuilds one working set's designator from its object tree
	/// @param workingSet The working set whose designator to rebuild; other working sets keep theirs
	void redraw(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet);
	void update_iop_load_indicators();

	static constexpr int WIDTH = 96;
	static constexpr int BUTTON_WIDTH = 72;
	static constexpr int BUTTON_HEIGHT = 72;
	static constexpr int button_padding();

	/// @brief Gets the bounds of a working set button
	/// @param index The button's position in the column
	/// @returns The button's bounds
	static juce::Rectangle<int> button_bounds(int index);

	/// @brief Gets the height the buttons need
	/// @returns The height below the last button
	int get_content_height() const;

	/// @brief Gets the area to scroll to for a working set: its button with the margin above and below
	/// @param workingSet The working set to find
	/// @returns The area, empty if the working set is not listed
	juce::Rectangle<int> get_working_set_bounds(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet) const;

private:
	struct SELECTOR_CHILD_OBJECTS_STRUCT
	{
		std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet;
		std::vector<std::shared_ptr<Component>> childComponents;
	};
	std::vector<SELECTOR_CHILD_OBJECTS_STRUCT> children;
	VTCore &parentServer;
	double lastMovedTime = 0.0; ///< When the list last scrolled, in milliseconds
	double mouseDownTime = 0.0; ///< When the current press started, in milliseconds

	std::shared_ptr<Component> getWorkingSetChildComponent(
	  std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet,
	  int workingSetIndex);

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WorkingSetSelectorComponent)
};

#endif // WORKING_SET_SELECTOR_COMPONENT_HPP

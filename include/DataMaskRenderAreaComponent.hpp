//================================================================================================
/// @file DataMaskRenderAreaComponent.hpp
///
/// @brief A component to hold all the data mask render components.
/// @author Adrian Del Grosso
///
/// @copyright 2023 Adrian Del Grosso
//================================================================================================

#ifndef DATA_MASK_RENDER_AREA_COMPONENT_HPP
#define DATA_MASK_RENDER_AREA_COMPONENT_HPP

#include "isobus/isobus/isobus_virtual_terminal_objects.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include "NumericKeypadComponent.hpp"
#include "TouchInputListMenu.hpp"

#include "JuceHeader.h"

#include <map>
#include <optional>
#include <utility>
#include <vector>

class VTCore;

class DataMaskRenderAreaComponent : public Component
{
public:
	DataMaskRenderAreaComponent(VTCore &parentServer);

	void on_change_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced = false);

	void on_working_set_disconnect(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);

	std::uint16_t abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);

	void close_replaced_input_dialog(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);

	void paint(Graphics &g) override;

	// Shows which object has focus
	void paintOverChildren(Graphics &g) override;

	// Used to calculate button press events
	void mouseDown(const MouseEvent &event) override;

	void mouseDrag(const MouseEvent &event) override;

	// Used to calculate button release events
	void mouseUp(const MouseEvent &event) override;

	/// @brief Releases the held Button if its touch is gone. JUCE sends no mouseUp for a touch that ends behind a dialog.
	void release_lost_press();

	bool needsRepaint() const;

	void set_has_started(bool started);

	/// @brief Opens an input object for the operator, when the working set asks for it with Select Input Object
	/// @param[in] objectID The input object, which has to be on the shown mask
	void open_input_for_working_set(std::uint16_t objectID);

	/// @brief Gives up the keyboard focus and destroys the text caret which goes with it.
	/// @details Windows shows its touch keyboard whenever the thread owns a caret. JUCE creates
	/// one when a text field takes the focus, and destroys it when the focus goes away, but that
	/// clean up is deferred to an asynchronous callback and only runs while the field's window
	/// still has a peer. A dialog which is closed and destroyed before that callback runs
	/// therefore leaves the caret behind, and a caret belongs to the thread rather than to a
	/// window, so the touch keyboard then appears on any tap anywhere in the program until it is
	/// restarted. Call this whenever a dialog holding a text field goes away.
	static void release_text_input_focus();

private:
	/// @brief Holds the object being edited and the value the keypad produced for it
	class InputNumberListener
	{
	public:
		InputNumberListener() = default;

		std::uint32_t get_last_value() const;
		void set_last_value(std::uint32_t value);

		std::shared_ptr<isobus::InputNumber> get_target();
		void set_target(std::shared_ptr<isobus::InputNumber> objectBeingModified);

	private:
		std::shared_ptr<isobus::InputNumber> targetObject;
		std::uint32_t lastValue = 0;
	};

	int to_pool_coordinate(float renderedCoordinate) const;

	/// @brief Returns true if a Button is held by another touch, so this one is ignored (ISO 11783-6 4.6.18)
	bool is_held_by_other_touch(const MouseEvent &event) const;

	/// @brief Releases the held Button and runs its On Key Release macro
	void release_press();

	/// @brief On Android, shows an input dialog inside the VT, as other windows don't get the keyboard there
	/// @param[in] dialog The dialog, before it enters its modal state
	void show_input_dialog(Component &dialog);

	void begin_open_input(std::shared_ptr<isobus::VTObject> object);
	bool end_open_input();

	/// @brief Opens the dialog of an Input List, Number or String
	/// @param[in] clickedObject The input object
	/// @param[in] touchScreenPosition Where it was touched, to find the touched copy of an Input List shown more than once
	/// @param[in] selectedByWorkingSet True when the working set selected it, so the selection was already reported
	void open_input(std::shared_ptr<isobus::VTObject> clickedObject, juce::Point<int> touchScreenPosition, bool selectedByWorkingSet);

	void close_input_dialogs();
	/// @brief Tells the working set an input it had open is closed
	/// @param[in] workingSet The working set of the input
	/// @param[in] objectID The closed input
	void report_input_closed(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID);
	void close_input_modals();
	void follow_open_input_list();
	std::unique_ptr<TouchInputListMenu> build_input_list_menu(const std::shared_ptr<isobus::InputList> &list, juce::Rectangle<int> fieldBounds);
	void show_input_list_menu(std::unique_ptr<TouchInputListMenu> menu, std::shared_ptr<isobus::InputList> list, juce::Rectangle<int> fieldBounds);
	void end_input_list(const std::shared_ptr<isobus::InputList> &list, const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, int selectedId);
	void process_input_macro(std::shared_ptr<isobus::VTObject> input, isobus::EventID macroEvent, std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);

	std::shared_ptr<isobus::VTObject> getClickedChildRecursive(std::shared_ptr<isobus::VTObject> object, int x, int y, std::vector<std::uint16_t> path = {});
	static bool objectCanBeClicked(std::shared_ptr<isobus::VTObject> object);
	static bool isClickWithinBounds(int clickXRelative, int clickYRelative, int objectX, int objectY, int objectWidth, int objectHeight);

	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> parentWorkingSet;
	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> openInputWorkingSet; ///< Cleared when the VT closes the dialog, so its callback sends nothing
	std::shared_ptr<isobus::VTObject> openInputObject;
	std::unique_ptr<TouchInputListMenu> inputListMenu; ///< The touch input list drop down, while it is showing
	std::shared_ptr<isobus::InputList> inputListObject; ///< The list the drop down is open for
	std::vector<std::uint16_t> inputListItemIDs; ///< The list's items when the drop down was built
	int inputListSelectedItemID = 0; ///< The drop down item that shows the list's value
	juce::Rectangle<int> inputListFieldBounds; ///< Where the list's field was on the screen when the drop down opened
	std::unique_ptr<AlertWindow> inputNumberModal;
	std::unique_ptr<AlertWindow> inputStringModal;
	std::unique_ptr<NumericKeypadComponent> inputNumberKeypad;
	std::vector<std::shared_ptr<Component>> childComponents;
	VTCore &ownerServer;
	InputNumberListener inputNumberListener;
	std::shared_ptr<isobus::WorkingSet> measuredWorkingSetObject;
	int medianMaskExtent = 0;
	int designedMaskSize = 0;
	std::uint16_t activeMaskID = isobus::NULL_OBJECT_ID;
	std::uint16_t pressedButtonID = isobus::NULL_OBJECT_ID;
	std::optional<juce::MouseInputSource> pressedTouch; ///< The touch or mouse that holds pressedButtonID
	juce::Time pressedTime; ///< When pressedTouch went down, as JUCE reuses a lifted finger's source for the next one
	std::uint16_t firstInputID = isobus::NULL_OBJECT_ID; ///< The input framed while nothing has focus, with frameFirstInput
	bool firstInputDismissed = false; ///< Something had focus on this mask, so its first input isn't framed again
	juce::Point<int> pressedButtonPoint; ///< Where the press landed, in pool coordinates
	std::map<std::pair<juce::MouseInputSource::InputSourceType, int>, std::uint16_t> touchedObjectIDs; ///< The object each touch landed on, by source type and index, as its lift only counts on that one
	bool needToRepaintActiveArea = false;
	bool hasStarted = false;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DataMaskRenderAreaComponent)
};

#endif // DATA_MASK_RENDER_AREA_COMPONENT_HPP

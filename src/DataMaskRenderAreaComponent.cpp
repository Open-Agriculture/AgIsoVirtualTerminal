/*******************************************************************************
** @file       DataMaskRenderAreaComponent.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "DataMaskRenderAreaComponent.hpp"

#include <algorithm>
#include <cmath>
#include "AppImages.h"
#include "ButtonComponent.hpp"
#include "FocusFrame.hpp"
#include "InputListComponent.hpp"
#include "InputStringFilter.hpp"
#include "JuceManagedWorkingSetCache.hpp"
#include "NumberComponent.hpp"
#include "StringDrawingComponent.hpp"
#include "TouchInputListMenu.hpp"
#include "VTCore.hpp"
#if JUCE_ANDROID
#include "ServerMainComponent.hpp"
#endif
#include "isobus/isobus/can_stack_logger.hpp"

#if JUCE_WINDOWS
extern "C" __declspec(dllimport) int __stdcall DestroyCaret(void);
#endif

constexpr int DESIGNED_MASK_SIZES[] = { 200, 240, 480 };

// Pools often overhang their mask by a few percent and rely on the VT to clip it.
constexpr int MASK_OVERHANG_TOLERANCE_DIVISOR = 20;

// The median, because pools park objects outside the mask and wrap children in oversized containers.
static int measure_median_mask_extent(const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet)
{
	std::vector<int> maskExtents;

	for (const auto &currentObject : workingSet->get_object_tree())
	{
		auto object = currentObject.second;

		if ((nullptr == object) ||
		    ((isobus::VirtualTerminalObjectType::DataMask != object->get_object_type()) &&
		     (isobus::VirtualTerminalObjectType::AlarmMask != object->get_object_type())))
		{
			continue;
		}

		int extent = 0;

		for (std::uint16_t i = 0; i < object->get_number_children(); i++)
		{
			auto child = object->get_object_by_id(object->get_child_id(i), workingSet->get_object_tree());

			if ((nullptr != child) && (isobus::VirtualTerminalObjectType::ObjectPointer == child->get_object_type()))
			{
				child = object->get_object_by_id(std::static_pointer_cast<isobus::ObjectPointer>(child)->get_value(), workingSet->get_object_tree());
			}

			if ((nullptr == child) ||
			    (isobus::VirtualTerminalObjectType::SoftKeyMask == child->get_object_type()))
			{
				continue;
			}
			extent = std::max(extent, object->get_child_x(i) + static_cast<int>(child->get_width()));
			extent = std::max(extent, object->get_child_y(i) + static_cast<int>(child->get_height()));
		}

		if (0 != extent)
		{
			maskExtents.push_back(extent);
		}
	}

	auto retVal = 0;

	if (!maskExtents.empty())
	{
		auto medianPosition = maskExtents.begin() + (maskExtents.size() / 2);
		std::nth_element(maskExtents.begin(), medianPosition, maskExtents.end());
		retVal = *medianPosition;
	}
	return retVal;
}

static int detect_designed_mask_size(int medianMaskExtent, int renderAreaSize)
{
	auto retVal = renderAreaSize;

	if (0 != medianMaskExtent)
	{
		const bool drawnLargerThanRenderArea = (medianMaskExtent > renderAreaSize + (renderAreaSize / MASK_OVERHANG_TOLERANCE_DIVISOR));

		if (drawnLargerThanRenderArea)
		{
			retVal = medianMaskExtent;
		}

		for (auto designedSize : DESIGNED_MASK_SIZES)
		{
			const auto toleratedSize = designedSize + (designedSize / MASK_OVERHANG_TOLERANCE_DIVISOR);

			// A size whose overhang reaches the render area would clip a pool drawn for the render area.
			if ((drawnLargerThanRenderArea || (toleratedSize < renderAreaSize)) && (medianMaskExtent <= toleratedSize))
			{
				retVal = designedSize;
				break;
			}
		}
	}
	return retVal;
}

// Only the drawing waits: the release message goes out now
static void show_button_released(Component &parent, std::uint16_t buttonID)
{
	for (auto child : parent.getChildren())
	{
		auto button = dynamic_cast<ButtonComponent *>(child);

		if ((nullptr != button) && (buttonID == button->get_id()))
		{
			button->release_after_hold();
		}
		show_button_released(*child, buttonID);
	}
}

// The drop down opens next to the field the operator touched. A pool can show the same Input List more than once.
static void find_input_list_components(Component &parent, std::uint16_t objectID, juce::Point<int> touchScreenPosition, Component *&firstCopy, Component *&touchedCopy)
{
	auto list = dynamic_cast<InputListComponent *>(&parent);

	if ((nullptr != list) && (objectID == list->get_id()))
	{
		if (nullptr == firstCopy)
		{
			firstCopy = list;
		}
		if ((nullptr == touchedCopy) && list->getScreenBounds().contains(touchScreenPosition))
		{
			touchedCopy = list;
		}
	}

	for (auto child : parent.getChildren())
	{
		find_input_list_components(*child, objectID, touchScreenPosition, firstCopy, touchedCopy);
	}
}

static Component *find_input_list_component(Component &parent, std::uint16_t objectID, juce::Point<int> touchScreenPosition)
{
	Component *firstCopy = nullptr;
	Component *touchedCopy = nullptr;
	find_input_list_components(parent, objectID, touchScreenPosition, firstCopy, touchedCopy);
	return (nullptr != touchedCopy) ? touchedCopy : firstCopy;
}

// Change List Item can replace any of these while the drop down is open
static std::vector<std::uint16_t> get_input_list_item_ids(const isobus::InputList &list)
{
	std::vector<std::uint16_t> retVal;

	for (std::uint16_t i = 0; i < list.get_number_children(); i++)
	{
		retVal.push_back(list.get_child_id(i));
	}
	return retVal;
}

// Drop down item IDs are the list index + 1, 0 when the value matches no item
static int get_input_list_selected_item_id(const std::shared_ptr<isobus::InputList> &list, const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet)
{
	// Without its variable, the list keeps the value itself
	std::uint32_t selectedIndex = list->get_value();

	if (list->get_variable_reference() != isobus::NULL_OBJECT_ID)
	{
		auto referencedVariable = list->get_object_by_id(list->get_variable_reference(), workingSet->get_object_tree());

		if ((nullptr != referencedVariable) && (isobus::VirtualTerminalObjectType::NumberVariable == referencedVariable->get_object_type()))
		{
			selectedIndex = std::static_pointer_cast<isobus::NumberVariable>(referencedVariable)->get_value();
		}
	}
	return (selectedIndex < list->get_number_children()) ? static_cast<int>(selectedIndex) + 1 : 0;
}

// What accessibility tools announce for a drop down row, decoded like the drawn text
static String get_input_list_item_title(const std::shared_ptr<isobus::VTObject> &item, const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet)
{
	String retVal = "Object " + String(item->get_id());

	if (isobus::VirtualTerminalObjectType::OutputString == item->get_object_type())
	{
		auto outputString = std::static_pointer_cast<isobus::OutputString>(item);
		auto fontType = isobus::FontAttributes::FontType::ISO8859_1;
		auto font = workingSet->get_object_by_id(outputString->get_font_attributes());

		if ((nullptr != font) && (isobus::VirtualTerminalObjectType::FontAttributes == font->get_object_type()))
		{
			fontType = std::static_pointer_cast<isobus::FontAttributes>(font)->get_type();
		}
		retVal = StringDrawingComponent::decode_string(outputString->displayed_value(workingSet->get_object_tree()), fontType);
	}
	return retVal;
}

// A pool can show the same Button more than once
static void show_button_pressed(Component &parent, std::uint16_t buttonID, bool pressed)
{
	for (auto child : parent.getChildren())
	{
		auto button = dynamic_cast<ButtonComponent *>(child);

		if ((nullptr != button) && (buttonID == button->get_id()))
		{
			button->set_pressed(pressed);
		}
		show_button_pressed(*child, buttonID, pressed);
	}
}

DataMaskRenderAreaComponent::DataMaskRenderAreaComponent(VTCore &parentServer) :
  ownerServer(parentServer)
{
}

int DataMaskRenderAreaComponent::to_pool_coordinate(float renderedCoordinate) const
{
	double poolCoordinate = renderedCoordinate;

	if (0 != designedMaskSize)
	{
		poolCoordinate = poolCoordinate * designedMaskSize / ownerServer.get_data_mask_area_size_x_pixels();
	}
	// Rounding before the whole inverse is done can land an edge pixel in the neighbouring object.
	return static_cast<int>(std::floor(poolCoordinate));
}

bool DataMaskRenderAreaComponent::is_held_by_other_touch(const MouseEvent &event) const
{
	return (isobus::NULL_OBJECT_ID != pressedButtonID) && (event.source != pressedTouch);
}

void DataMaskRenderAreaComponent::release_press()
{
	const auto releasedButtonID = pressedButtonID;
	show_button_released(*this, pressedButtonID);
	pressedButtonID = isobus::NULL_OBJECT_ID;
	ownerServer.release_held_buttons(VTCore::HeldKind::Button, VTCore::ReleaseReason::Released);

	if (nullptr != parentWorkingSet)
	{
		// The pressed Button, not the one under the touch, as a macro can have changed the mask since
		ownerServer.process_macro(parentWorkingSet->get_object_by_id(releasedButtonID), isobus::EventID::OnKeyRelease, isobus::VirtualTerminalObjectType::Button, parentWorkingSet);
	}
}

void DataMaskRenderAreaComponent::on_change_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced)
{
	const auto previousWorkingSet = parentWorkingSet;
	const auto previousDesignedMaskSize = designedMaskSize;
	const auto previousActiveMaskID = activeMaskID;
	needToRepaintActiveArea = false;
	childComponents.clear();
	parentWorkingSet = workingSet;
	designedMaskSize = 0;
	activeMaskID = isobus::NULL_OBJECT_ID;

	if (parentWorkingSet)
	{
		auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(parentWorkingSet->get_working_set_object());

		if ((nullptr != workingSetObject) && (isobus::NULL_OBJECT_ID != workingSetObject->get_active_mask()))
		{
			activeMaskID = workingSetObject->get_active_mask();
			const int renderAreaSize = ownerServer.get_data_mask_area_size_x_pixels();
			designedMaskSize = renderAreaSize;

			if (ownerServer.get_settings().scalePoolsToDataMask)
			{
				// Measured once per pool, so commands that move objects cannot flip the scale. Switching working sets measures again.
				if (measuredWorkingSetObject != workingSetObject)
				{
					measuredWorkingSetObject = workingSetObject;
					medianMaskExtent = measure_median_mask_extent(parentWorkingSet);
				}
				designedMaskSize = detect_designed_mask_size(medianMaskExtent, renderAreaSize);
			}

			// Runs on every mask change, so log only a new working set or size.
			if ((renderAreaSize != designedMaskSize) &&
			    ((previousWorkingSet != parentWorkingSet) || (previousDesignedMaskSize != designedMaskSize)))
			{
				LOG_INFO("[VT Server]: Object pool appears drawn for a %d px data mask, scaling it to %d px", designedMaskSize, renderAreaSize);
			}
			auto activeMask = parentWorkingSet->get_object_by_id(workingSetObject->get_active_mask());
			childComponents.emplace_back(JuceManagedWorkingSetCache::create_component(parentWorkingSet, activeMask));

			if (nullptr != childComponents.back())
			{
				addAndMakeVisible(*childComponents.back());

				// The cache builds every mask at 480.
				childComponents.back()->setSize(designedMaskSize, designedMaskSize);
				childComponents.back()->setTransform(AffineTransform::scale(static_cast<float>(renderAreaSize) / designedMaskSize));
			}
		}
	}
	const bool maskChanged = maskReplaced || (previousWorkingSet != parentWorkingSet) || (previousActiveMaskID != activeMaskID);

	// Found again on every rebuild, as a command can disable or hide the field
	if (maskChanged)
	{
		firstInputDismissed = false;
	}
	const bool frameFirstInput = ownerServer.get_settings().frameFirstInput && !firstInputDismissed && (nullptr != parentWorkingSet);
	firstInputID = frameFirstInput ? VTCore::find_first_input(parentWorkingSet, activeMaskID) : isobus::NULL_OBJECT_ID;

	// Every repaint comes through here, so only a new mask or working set ends the edit and the touches
	if (maskChanged)
	{
		close_input_dialogs();
		touchedObjectIDs.clear();
	}
	else
	{
		follow_open_input_list();
	}

	if (isobus::NULL_OBJECT_ID != pressedButtonID)
	{
		const auto objectUnderPress = (nullptr != parentWorkingSet) ? getClickedChildRecursive(parentWorkingSet->get_object_by_id(activeMaskID), pressedButtonPoint.x, pressedButtonPoint.y) : nullptr;

		// A Button that a command erased or moved off the touch is released now, and the rest of the touch is ignored
		if (maskChanged || (nullptr == objectUnderPress) || (pressedButtonID != objectUnderPress->get_id()))
		{
			pressedButtonID = isobus::NULL_OBJECT_ID;
			ownerServer.release_held_buttons(VTCore::HeldKind::Button, VTCore::ReleaseReason::Released);
		}
	}
	// Rebuilt Buttons start unpressed
	show_button_pressed(*this, pressedButtonID, true);
	repaint();
}

void DataMaskRenderAreaComponent::on_working_set_disconnect(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	if ((nullptr != workingSet) && (parentWorkingSet == workingSet))
	{
		childComponents.clear();
		parentWorkingSet.reset();
		close_input_dialogs();
		repaint();
	}
}

std::uint16_t DataMaskRenderAreaComponent::abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	std::uint16_t abortedObjectID = isobus::NULL_OBJECT_ID;
	if ((nullptr != workingSet) && (openInputWorkingSet == workingSet))
	{
		abortedObjectID = openInputObject->get_id();
		end_open_input();
		ownerServer.send_select_input_object_message(abortedObjectID, false, false, ownerServer.get_client_control_function_for_working_set(workingSet));
		// Here and not in the dialog callback, which runs later and would undo a focus set by an On ESC macro
		ownerServer.drop_touched_focus(workingSet, abortedObjectID);
		workingSet->set_object_focus(isobus::NULL_OBJECT_ID);
		close_input_modals();
	}
	return abortedObjectID;
}

void DataMaskRenderAreaComponent::close_input_dialogs()
{
	const auto workingSet = std::move(openInputWorkingSet);
	const std::uint16_t objectID = (nullptr != openInputObject) ? openInputObject->get_id() : isobus::NULL_OBJECT_ID;
	openInputObject.reset();

	if (nullptr != workingSet)
	{
		workingSet->set_object_open_for_input(isobus::NULL_OBJECT_ID);
	}

	// The callbacks will see the input as ended, so the close messages go out here
	if (isobus::NULL_OBJECT_ID != objectID)
	{
		report_input_closed(workingSet, objectID);
	}

	close_input_modals();
}

void DataMaskRenderAreaComponent::report_input_closed(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t objectID)
{
	const auto destination = ownerServer.get_client_control_function_for_working_set(workingSet);
	ownerServer.send_esc_message(objectID, 0, destination);
	ownerServer.send_select_input_object_message(objectID, false, false, destination);
	ownerServer.drop_touched_focus(workingSet, objectID);
	workingSet->set_object_focus(isobus::NULL_OBJECT_ID);
}

void DataMaskRenderAreaComponent::close_replaced_input_dialog(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	std::shared_ptr<isobus::VTObject> openInput;
	if ((nullptr != workingSet) && (openInputWorkingSet == workingSet))
	{
		openInput = openInputObject;
	}

	// A pool update ends data input only when it replaced the focused object (ISO 11783-6 Table 5)
	if ((nullptr != openInput) && (openInput != workingSet->get_object_by_id(openInput->get_id())))
	{
		close_input_dialogs();
	}
}

void DataMaskRenderAreaComponent::show_input_dialog(Component &dialog)
{
#if JUCE_ANDROID
	if (auto *server = findParentComponentOfClass<ServerMainComponent>())
	{
		server->show_dialog(dialog);
	}
#else
	ignoreUnused(dialog);
#endif
}

void DataMaskRenderAreaComponent::begin_open_input(std::shared_ptr<isobus::VTObject> object)
{
	openInputWorkingSet = parentWorkingSet;
	if (nullptr != openInputWorkingSet)
	{
		openInputWorkingSet->set_object_open_for_input(object->get_id());
	}
	openInputObject = std::move(object);
}

bool DataMaskRenderAreaComponent::end_open_input()
{
	const bool wasOpen = (nullptr != openInputWorkingSet);
	if (nullptr != openInputWorkingSet)
	{
		openInputWorkingSet->set_object_open_for_input(isobus::NULL_OBJECT_ID);
	}
	openInputWorkingSet.reset();
	openInputObject.reset();
	return wasOpen;
}

void DataMaskRenderAreaComponent::close_input_modals()
{
	// Dismissing the input list drop down calls its callback with 0, like Cancel
	if (nullptr != inputListMenu)
	{
		inputListMenu->dismiss();
	}

	// 0 = Cancel, the same result JUCE gives a window close or Escape
	for (auto *dialog : { inputNumberModal.get(), inputStringModal.get() })
	{
		if (nullptr != dialog)
		{
			dialog->exitModalState(0);
		}
	}
}

void DataMaskRenderAreaComponent::follow_open_input_list()
{
	if ((nullptr != inputListMenu) && (nullptr != inputListObject) && (nullptr != parentWorkingSet))
	{
		// Change List Item keeps data input open (ISO 11783-6 Table 5), so the drop down is built again with the new rows.
		// A confirm or cancel already pressed still ends the input through its own callback.
		if ((get_input_list_item_ids(*inputListObject) != inputListItemIDs) && inputListMenu->close_without_result())
		{
			auto list = inputListObject;
			show_input_list_menu(build_input_list_menu(list, inputListFieldBounds), list, inputListFieldBounds);
		}
		else
		{
			// Change Numeric Value keeps the input open, and the highlight shows the new value
			const int selectedItemID = get_input_list_selected_item_id(inputListObject, parentWorkingSet);

			if (selectedItemID != inputListSelectedItemID)
			{
				inputListSelectedItemID = selectedItemID;
				inputListMenu->highlight_item(selectedItemID);
			}
		}
	}
}

std::unique_ptr<TouchInputListMenu> DataMaskRenderAreaComponent::build_input_list_menu(const std::shared_ptr<isobus::InputList> &list, juce::Rectangle<int> fieldBounds)
{
	// Items keep what the working set drew for them, which need not be text, at the scale of the field
	auto retVal = std::make_unique<TouchInputListMenu>();
	const float fieldScale = static_cast<float>(fieldBounds.getWidth()) / static_cast<float>(std::max<std::uint16_t>(1, list->get_width()));
	const int rowHeight = std::max(TouchInputListItem::MINIMUM_HEIGHT, fieldBounds.getHeight());
	auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(parentWorkingSet->get_working_set_object());
	auto activeMask = (nullptr != workingSetObject) ? parentWorkingSet->get_object_by_id(workingSetObject->get_active_mask()) : nullptr;
	const auto maskColour = parentWorkingSet->get_colour((nullptr != activeMask) ? activeMask->get_background_color() : 0);
	const auto rowBackground = Colour::fromFloatRGBA(maskColour.r, maskColour.g, maskColour.b, 1.0f);

	for (std::uint32_t i = 0; i < list->get_number_children(); i++)
	{
		auto child = list->get_object_by_id(list->get_child_id(static_cast<std::uint16_t>(i)), parentWorkingSet->get_object_tree());

		if (nullptr != child)
		{
			auto itemComponent = JuceManagedWorkingSetCache::create_component(parentWorkingSet, child);

			if (nullptr != itemComponent)
			{
				// Item IDs are the list index + 1, so NULL children, which have no item, cannot shift the selection
				retVal->add_item(static_cast<int>(i) + 1, std::make_unique<TouchInputListItem>(itemComponent, fieldBounds.getWidth(), rowHeight, fieldScale, rowBackground), get_input_list_item_title(child, parentWorkingSet));
			}
		}
	}
	return retVal;
}

void DataMaskRenderAreaComponent::show_input_list_menu(std::unique_ptr<TouchInputListMenu> menu, std::shared_ptr<isobus::InputList> list, juce::Rectangle<int> fieldBounds)
{
	const int selectedItemID = get_input_list_selected_item_id(list, parentWorkingSet);

	inputListMenu = std::move(menu);
	inputListObject = list;
	inputListItemIDs = get_input_list_item_ids(*list);
	inputListSelectedItemID = selectedItemID;
	inputListFieldBounds = fieldBounds;
	inputListMenu->show(fieldBounds, this, selectedItemID, [this, list, workingSet = parentWorkingSet](int selectedId) { end_input_list(list, workingSet, selectedId); });
}

void DataMaskRenderAreaComponent::end_input_list(const std::shared_ptr<isobus::InputList> &list, const std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> &workingSet, int selectedId)
{
	// The result is the chosen item ID, or 0 when the drop down was dismissed. Only a chosen index (0-254) may be sent.
	inputListMenu.reset();
	inputListObject.reset();
	const bool closedByVT = !end_open_input();
	const int result = (0 != selectedId) ? 1 : 0;
	std::shared_ptr<isobus::NumberVariable> variable;

	if (isobus::NULL_OBJECT_ID != list->get_variable_reference())
	{
		auto child = list->get_object_by_id(list->get_variable_reference(), workingSet->get_object_tree());

		if ((nullptr != child) && (isobus::VirtualTerminalObjectType::NumberVariable == child->get_object_type()))
		{
			variable = std::static_pointer_cast<isobus::NumberVariable>(child);
		}
	}

	// Without its variable, the list keeps the value itself, like an Input Number does
	if ((1 == result) && !closedByVT && (0 != selectedId))
	{
		const std::uint32_t oldValue = (nullptr != variable) ? variable->get_value() : list->get_value();
		const std::uint32_t newValue = static_cast<std::uint32_t>(selectedId - 1);

		ownerServer.process_macro(list, isobus::EventID::OnEntryOfAValue, isobus::VirtualTerminalObjectType::InputList, workingSet);
		if (oldValue != newValue)
		{
			ownerServer.process_macro(list, isobus::EventID::OnEntryOfANewValue, isobus::VirtualTerminalObjectType::InputList, workingSet);
		}

		if (nullptr != variable)
		{
			variable->set_value(newValue);
			ownerServer.send_change_numeric_value_message(variable->get_id(), newValue, ownerServer.get_client_control_function_for_working_set(workingSet));
			if (oldValue != newValue)
			{
				ownerServer.process_macro(variable, isobus::EventID::OnChangeValue, isobus::VirtualTerminalObjectType::NumberVariable, workingSet);
			}
		}
		else
		{
			list->set_value(static_cast<std::uint8_t>(newValue));
			ownerServer.send_change_numeric_value_message(list->get_id(), newValue, ownerServer.get_client_control_function_for_working_set(workingSet));
			if (oldValue != newValue)
			{
				ownerServer.process_macro(list, isobus::EventID::OnChangeValue, isobus::VirtualTerminalObjectType::InputList, workingSet);
			}
		}
	}
	if (!closedByVT)
	{
		if (0 == result)
		{
			ownerServer.send_esc_message(list->get_id(), 0, ownerServer.get_client_control_function_for_working_set(workingSet));
		}
		// It keeps the focus until the operator touches something else
		ownerServer.send_select_input_object_message(list->get_id(), true, false, ownerServer.get_client_control_function_for_working_set(workingSet));
		// After the selection, so that an On ESC macro that hides the input deselects it last
		if (0 == result)
		{
			process_input_macro(list, isobus::EventID::OnESC, workingSet);
		}
	}
	else
	{
		process_input_macro(list, isobus::EventID::OnInputFieldDeselection, workingSet);
	}
	needToRepaintActiveArea = true;
	repaint();
}

void DataMaskRenderAreaComponent::process_input_macro(std::shared_ptr<isobus::VTObject> input, isobus::EventID macroEvent, std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	// After a pool replacement the input is the old pool's object, and its macro IDs may name other macros in the new pool
	if (input == workingSet->get_object_by_id(input->get_id()))
	{
		ownerServer.process_macro(input, macroEvent, input->get_object_type(), workingSet);
	}
}

void DataMaskRenderAreaComponent::paint(Graphics &g)
{
	g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));

	if (nullptr != parentWorkingSet)
	{
		g.drawRect(0, 0, getWidth(), getHeight(), 1);
	}
	else
	{
		auto logoImage = ImageCache::getFromMemory(AppImages::logo2_png, AppImages::logo2_pngSize);
		g.drawImage(logoImage, 0, 0, 400, 400, 0, 0, logoImage.getWidth(), logoImage.getHeight());
		g.setColour(Colours::white);
		g.drawText(TRANS("No Working Sets Are Active"), 0, 400, 400, 80, Justification::centredTop, true);

		if (!hasStarted)
		{
			g.drawFittedText(TRANS("To start the VT server, select \"Start/Stop\" from the control menu in the top left."), 0, 440, 400, 40, Justification::centredTop, 2);
		}
	}
}

void DataMaskRenderAreaComponent::paintOverChildren(Graphics &g)
{
	if (nullptr != parentWorkingSet)
	{
		auto activeMask = parentWorkingSet->get_object_by_id(activeMaskID);
		auto vtColour = parentWorkingSet->get_colour((nullptr != activeMask) ? activeMask->get_background_color() : 0);
		const std::uint16_t focus = parentWorkingSet->get_object_focus();

		// Any real focus, from a tap or the working set, ends the first input's frame on this mask
		if (isobus::NULL_OBJECT_ID != focus)
		{
			firstInputDismissed = true;
			firstInputID = isobus::NULL_OBJECT_ID;
		}
		FocusFrame::paint(g, *this, (isobus::NULL_OBJECT_ID != focus) ? focus : firstInputID, Colour::fromFloatRGBA(vtColour.r, vtColour.g, vtColour.b, 1.0f));
	}
}

void DataMaskRenderAreaComponent::mouseDown(const MouseEvent &event)
{
	const auto touch = std::make_pair(event.source.getType(), event.source.getIndex());
	touchedObjectIDs.erase(touch);
	// Only the left button or a touch presses
	if ((!event.mods.isLeftButtonDown()) || is_held_by_other_touch(event))
	{
		return;
	}

	if (nullptr != parentWorkingSet)
	{
		auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(parentWorkingSet->get_working_set_object());

		if (nullptr != workingSetObject)
		{
			auto activeMask = parentWorkingSet->get_object_by_id(workingSetObject->get_active_mask());

			auto relativeEvent = event.getEventRelativeTo(this);
			auto clickedObject = getClickedChildRecursive(activeMask,
			                                              to_pool_coordinate(relativeEvent.mouseDownPosition.x),
			                                              to_pool_coordinate(relativeEvent.mouseDownPosition.y));

			if (nullptr != clickedObject)
			{
				touchedObjectIDs[touch] = clickedObject->get_id();

				if (isobus::VirtualTerminalObjectType::Button == clickedObject->get_object_type())
				{
					auto clickedButton = std::static_pointer_cast<isobus::Button>(clickedObject);

					if (false == clickedButton->get_option(isobus::Button::Options::Disabled))
					{
						ownerServer.focus_touched_object(parentWorkingSet, clickedObject, false);
						const bool latchable = clickedButton->get_option(isobus::Button::Options::Latchable);
						// Latched is sent as pressed and unlatched as released, with no repeats
						const bool pressed = (false == latchable) || (false == clickedButton->get_option(isobus::Button::Options::CurrentButtonStateIfLatchable));
						std::uint8_t keyCode = clickedButton->get_key_code();

						if (true == latchable)
						{
							clickedButton->set_option(isobus::Button::Options::CurrentButtonStateIfLatchable, pressed);
							needToRepaintActiveArea = true;
						}
						else
						{
							// Set before the macro, which can change the mask and so clear it
							pressedButtonID = clickedObject->get_id();
							pressedTouch = event.source;
							pressedTime = event.source.getLastMouseDownTime();
							pressedButtonPoint = { to_pool_coordinate(relativeEvent.mouseDownPosition.x), to_pool_coordinate(relativeEvent.mouseDownPosition.y) };
						}
						ownerServer.process_macro(clickedObject, pressed ? isobus::EventID::OnKeyPress : isobus::EventID::OnKeyRelease, isobus::VirtualTerminalObjectType::Button, parentWorkingSet);
						ownerServer.send_button_activation_message(pressed ? isobus::VirtualTerminalBase::KeyActivationCode::ButtonPressedOrLatched : isobus::VirtualTerminalBase::KeyActivationCode::ButtonUnlatchedOrReleased,
						                                           clickedObject->get_id(),
						                                           activeMask->get_id(),
						                                           keyCode,
						                                           ownerServer.get_active_working_set()->get_control_function());

						if (false == latchable)
						{
							ownerServer.set_button_held(ownerServer.get_active_working_set(), clickedObject->get_id(), activeMask->get_id(), keyCode, VTCore::HeldKind::Button);
							show_button_pressed(*this, pressedButtonID, true);
						}
					}
				}
			}
			else if ((nullptr != activeMask) && (isobus::VirtualTerminalObjectType::DataMask == activeMask->get_object_type()))
			{
				// Data Mask area pixels, whatever size the pool was designed for
				const int x = jlimit(0, ownerServer.get_data_mask_area_size_x_pixels() - 1, static_cast<int>(std::floor(relativeEvent.mouseDownPosition.x)));
				const int y = jlimit(0, ownerServer.get_data_mask_area_size_y_pixels() - 1, static_cast<int>(std::floor(relativeEvent.mouseDownPosition.y)));
				ownerServer.press_pointing_event(parentWorkingSet, activeMask, static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(y));
			}
		}
	}
}

void DataMaskRenderAreaComponent::mouseDrag(const MouseEvent &event)
{
	if ((isobus::NULL_OBJECT_ID != pressedButtonID) && (!is_held_by_other_touch(event)) && (nullptr != parentWorkingSet))
	{
		auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(parentWorkingSet->get_working_set_object());

		if (nullptr != workingSetObject)
		{
			auto relativeEvent = event.getEventRelativeTo(this);
			auto objectUnderPointer = getClickedChildRecursive(parentWorkingSet->get_object_by_id(workingSetObject->get_active_mask()),
			                                                   to_pool_coordinate(relativeEvent.position.x),
			                                                   to_pool_coordinate(relativeEvent.position.y));

			if ((nullptr == objectUnderPointer) || (pressedButtonID != objectUnderPointer->get_id()))
			{
				show_button_pressed(*this, pressedButtonID, false);
				pressedButtonID = isobus::NULL_OBJECT_ID;
				ownerServer.release_held_buttons(VTCore::HeldKind::Button, VTCore::ReleaseReason::Aborted);
			}
		}
	}
}

void DataMaskRenderAreaComponent::mouseUp(const MouseEvent &event)
{
	const auto touched = touchedObjectIDs.extract(std::make_pair(event.source.getType(), event.source.getIndex()));

	if (is_held_by_other_touch(event))
	{
		// This touch can have started a Pointing Event before the Button was pressed
		ownerServer.release_pointing_event();
		return;
	}
	if (isobus::NULL_OBJECT_ID != pressedButtonID)
	{
		release_press();
	}
	else if ((!touched.empty()) && (nullptr != parentWorkingSet))
	{
		auto workingSetObject = std::static_pointer_cast<isobus::WorkingSet>(parentWorkingSet->get_working_set_object());

		if (nullptr != workingSetObject)
		{
			auto activeMask = parentWorkingSet->get_object_by_id(workingSetObject->get_active_mask());

			auto relativeEvent = event.getEventRelativeTo(this);
			auto clickedObject = getClickedChildRecursive(activeMask,
			                                              to_pool_coordinate(relativeEvent.mouseDownPosition.x),
			                                              to_pool_coordinate(relativeEvent.mouseDownPosition.y));

			// A command can have put another object under the touch since
			if ((nullptr != clickedObject) && (touched.mapped() == clickedObject->get_id()))
			{
				switch (clickedObject->get_object_type())
				{
					case isobus::VirtualTerminalObjectType::InputList:
					case isobus::VirtualTerminalObjectType::InputNumber:
					case isobus::VirtualTerminalObjectType::InputString:
					{
						open_input(clickedObject, event.getMouseDownScreenPosition(), false);
					}
					break;

					case isobus::VirtualTerminalObjectType::InputBoolean:
					{
						auto clickedBool = std::static_pointer_cast<isobus::InputBoolean>(clickedObject);

						if (clickedBool->get_enabled())
						{
							ownerServer.focus_touched_object(parentWorkingSet, clickedObject, false);
							bool hasNumberVariable = false;
							ownerServer.process_macro(clickedBool, isobus::EventID::OnEntryOfAValue, isobus::VirtualTerminalObjectType::InputBoolean, parentWorkingSet);
							ownerServer.process_macro(clickedBool, isobus::EventID::OnEntryOfANewValue, isobus::VirtualTerminalObjectType::InputBoolean, parentWorkingSet);

							if (isobus::NULL_OBJECT_ID != clickedBool->get_variable_reference())
							{
								auto child = clickedBool->get_object_by_id(clickedBool->get_variable_reference(), parentWorkingSet->get_object_tree());

								if (nullptr != child)
								{
									if (isobus::VirtualTerminalObjectType::NumberVariable == child->get_object_type())
									{
										auto numVar = std::static_pointer_cast<isobus::NumberVariable>(child);
										hasNumberVariable = true;
										numVar->set_value(numVar->get_value() != 0 ? 0 : 1);
										ownerServer.send_change_numeric_value_message(child->get_id(), numVar->get_value(), ownerServer.get_client_control_function_for_working_set(parentWorkingSet));
										ownerServer.process_macro(child, isobus::EventID::OnChangeValue, isobus::VirtualTerminalObjectType::NumberVariable, parentWorkingSet);
									}
								}
							}

							if (!hasNumberVariable)
							{
								clickedBool->set_value(clickedBool->get_value() != 0 ? 0 : 1);
								ownerServer.send_change_numeric_value_message(clickedBool->get_id(), clickedBool->get_value(), ownerServer.get_client_control_function_for_working_set(parentWorkingSet));
								ownerServer.process_macro(clickedBool, isobus::EventID::OnChangeValue, isobus::VirtualTerminalObjectType::InputBoolean, parentWorkingSet);
							}
							repaint();
						}
					}
					break;

					default:
						break;
				}
			}
		}
	}
	// After the hit test, as the release macro can change the active mask
	ownerServer.release_pointing_event();
}

void DataMaskRenderAreaComponent::release_lost_press()
{
	if ((isobus::NULL_OBJECT_ID != pressedButtonID) && ((!pressedTouch->isDragging()) || (pressedTouch->getLastMouseDownTime() != pressedTime)))
	{
		release_press();
	}
}

void DataMaskRenderAreaComponent::open_input_for_working_set(std::uint16_t objectID)
{
	if (nullptr != parentWorkingSet)
	{
		auto object = parentWorkingSet->get_object_by_id(objectID);

		if (nullptr != object)
		{
			open_input(object, getScreenPosition(), true);
		}

		// Not opened, such as behind a closing dialog, after "opened for edit" went out
		const bool opened = (nullptr != openInputObject) && (objectID == openInputObject->get_id());
		if ((!opened) && (objectID == parentWorkingSet->get_object_open_for_input()))
		{
			parentWorkingSet->set_object_open_for_input(isobus::NULL_OBJECT_ID);
			report_input_closed(parentWorkingSet, objectID);
		}
	}
}

void DataMaskRenderAreaComponent::open_input(std::shared_ptr<isobus::VTObject> clickedObject, juce::Point<int> touchScreenPosition, bool selectedByWorkingSet)
{
	// A result callback runs after its dialog stops being modal, and would end an input opened before it ran
	const bool inputDialogPending = (nullptr != inputListMenu) || (nullptr != inputNumberModal) || (nullptr != inputStringModal);

	switch (clickedObject->get_object_type())
	{
		case isobus::VirtualTerminalObjectType::InputList:
		{
			auto clickedList = std::static_pointer_cast<isobus::InputList>(clickedObject);

			if (!inputDialogPending &&
			    clickedList->get_option(isobus::InputList::Options::Enabled) &&
			    (clickedList->get_number_children() > 0))
			{
				// A drop down next to the field: a tap highlights an item, and confirm or cancel ends the input
				auto fieldComponent = find_input_list_component(*this, clickedList->get_id(), touchScreenPosition);
				const auto fieldBounds = (nullptr != fieldComponent) ? fieldComponent->getScreenBounds() : Rectangle<int>(touchScreenPosition.x, touchScreenPosition.y, static_cast<int>(clickedList->get_width()), static_cast<int>(clickedList->get_height()));
				auto menu = build_input_list_menu(clickedList, fieldBounds);

				if (0 == menu->get_number_of_items())
				{
					break;
				}
				show_input_list_menu(std::move(menu), clickedList, fieldBounds);
				begin_open_input(clickedList);
				if (!selectedByWorkingSet)
				{
					ownerServer.focus_touched_object(parentWorkingSet, clickedObject, true);
				}
			}
		}
		break;

		case isobus::VirtualTerminalObjectType::InputNumber:
		{
			auto clickedNumber = std::static_pointer_cast<isobus::InputNumber>(clickedObject);

			if (!inputDialogPending && clickedNumber->get_option2(isobus::InputNumber::Options2::Enabled))
			{
				inputNumberModal.reset(new AlertWindow(TRANS("Input Number"), "", MessageBoxIconType::NoIcon));

				std::uint32_t currentRawValue = clickedNumber->get_value();

				if (isobus::NULL_OBJECT_ID != clickedNumber->get_variable_reference())
				{
					auto child = clickedNumber->get_object_by_id(clickedNumber->get_variable_reference(), parentWorkingSet->get_object_tree());

					if (nullptr != child)
					{
						if (isobus::VirtualTerminalObjectType::NumberVariable == child->get_object_type())
						{
							currentRawValue = std::static_pointer_cast<isobus::NumberVariable>(child)->get_value();
						}
					}
				}

				const double scale = NumberComponent::get_decimal_scale(clickedNumber->get_scale());
				inputNumberKeypad.reset(new NumericKeypadComponent((static_cast<double>(currentRawValue) + clickedNumber->get_offset()) * scale,
				                                                   (static_cast<double>(clickedNumber->get_minimum_value()) + clickedNumber->get_offset()) * scale,
				                                                   (static_cast<double>(clickedNumber->get_maximum_value()) + clickedNumber->get_offset()) * scale,
				                                                   clickedNumber->get_number_of_decimals(),
				                                                   clickedNumber->get_option(isobus::NumberVTObject::Options::Truncate),
				                                                   (isobus::LanguageCommandInterface::DecimalSymbols::Comma == ownerServer.get_language_command_interface().get_commanded_decimal_symbol()) ? ',' : '.'));

				inputNumberListener.set_target(clickedNumber);

				// Seeded with what the object holds now, so confirming without typing
				// anything cannot write a stale value from a previous edit
				inputNumberListener.set_last_value(currentRawValue);
				inputNumberModal->addCustomComponent(inputNumberKeypad.get());
				inputNumberKeypad->onConfirm = [this]() { inputNumberModal->exitModalState(1); };
				inputNumberKeypad->onCancel = [this]() { inputNumberModal->exitModalState(0); };
				auto resultCallback = [this, clickedNumber, workingSet = parentWorkingSet](int result) {
					const bool closedByVT = !end_open_input();

					std::uint16_t varNumID = 0xFFFF;
					if ((1 == result) && !closedByVT)
					{
						// Skipped if nothing was typed, or the keypad's rounding to the object's decimals would be written back
						if ((nullptr != inputNumberKeypad) && inputNumberKeypad->is_edited() && (0 != clickedNumber->get_scale()))
						{
							const double rawValue = (inputNumberKeypad->get_value() / NumberComponent::get_decimal_scale(clickedNumber->get_scale())) - clickedNumber->get_offset();
							const double clamped = std::min(std::max(rawValue, static_cast<double>(clickedNumber->get_minimum_value())),
							                                static_cast<double>(clickedNumber->get_maximum_value()));
							inputNumberListener.set_last_value(static_cast<std::uint32_t>(std::llround(clamped)));
						}

						ownerServer.process_macro(clickedNumber, isobus::EventID::OnEntryOfAValue, isobus::VirtualTerminalObjectType::InputNumber, workingSet);

						if (isobus::NULL_OBJECT_ID != clickedNumber->get_variable_reference())
						{
							auto child = clickedNumber->get_object_by_id(clickedNumber->get_variable_reference(), workingSet->get_object_tree());

							if ((nullptr != child) && (isobus::VirtualTerminalObjectType::NumberVariable == child->get_object_type()))
							{
								varNumID = child->get_id();
							}
						}

						if (isobus::NULL_OBJECT_ID != varNumID)
						{
							if (std::static_pointer_cast<isobus::NumberVariable>(clickedNumber->get_object_by_id(clickedNumber->get_variable_reference(), workingSet->get_object_tree()))->get_value() != inputNumberListener.get_last_value())
							{
								ownerServer.process_macro(clickedNumber, isobus::EventID::OnEntryOfANewValue, isobus::VirtualTerminalObjectType::InputNumber, workingSet);
							}
							std::static_pointer_cast<isobus::NumberVariable>(clickedNumber->get_object_by_id(clickedNumber->get_variable_reference(), workingSet->get_object_tree()))->set_value(inputNumberListener.get_last_value());
						}
						else
						{
							if (clickedNumber->get_value() != inputNumberListener.get_last_value())
							{
								ownerServer.process_macro(clickedNumber, isobus::EventID::OnEntryOfANewValue, isobus::VirtualTerminalObjectType::InputNumber, workingSet);
								clickedNumber->set_value(inputNumberListener.get_last_value());
								ownerServer.process_macro(clickedNumber, isobus::EventID::OnChangeValue, isobus::VirtualTerminalObjectType::InputNumber, workingSet);
							}
						}

						this->needToRepaintActiveArea = true;
					}
					inputNumberListener.set_target(nullptr);
					inputNumberModal.reset();
					inputNumberKeypad.reset();
					// On Linux a dialog closed by abort_input() stays drawn until something repaints
					repaint();
					if ((1 == result) && !closedByVT)
					{
						if (0xFFFF != varNumID)
						{
							ownerServer.send_change_numeric_value_message(varNumID, std::static_pointer_cast<isobus::NumberVariable>(clickedNumber->get_object_by_id(clickedNumber->get_variable_reference(), workingSet->get_object_tree()))->get_value(), ownerServer.get_client_control_function_for_working_set(workingSet));
							ownerServer.process_macro(clickedNumber->get_object_by_id(clickedNumber->get_variable_reference(), workingSet->get_object_tree()), isobus::EventID::OnChangeValue, isobus::VirtualTerminalObjectType::NumberVariable, workingSet);
						}
						else
						{
							ownerServer.send_change_numeric_value_message(clickedNumber->get_id(), clickedNumber->get_value(), ownerServer.get_client_control_function_for_working_set(workingSet));
							ownerServer.process_macro(clickedNumber, isobus::EventID::OnChangeValue, isobus::VirtualTerminalObjectType::InputNumber, workingSet);
						}
					}
					else if (!closedByVT)
					{
						ownerServer.send_esc_message(clickedNumber->get_id(), 0, ownerServer.get_client_control_function_for_working_set(workingSet));
					}
					if (!closedByVT)
					{
						// It keeps the focus until the operator touches something else
						ownerServer.send_select_input_object_message(clickedNumber->get_id(), true, false, ownerServer.get_client_control_function_for_working_set(workingSet));
						if (0 == result)
						{
							process_input_macro(clickedNumber, isobus::EventID::OnESC, workingSet);
						}
					}
					else
					{
						process_input_macro(clickedNumber, isobus::EventID::OnInputFieldDeselection, workingSet);
					}
				};
				show_input_dialog(*inputNumberModal);
				inputNumberModal->enterModalState(true, ModalCallbackFunction::create(std::move(resultCallback)), false);
				begin_open_input(clickedNumber);
				inputNumberKeypad->grabKeyboardFocus();
				if (!selectedByWorkingSet)
				{
					ownerServer.focus_touched_object(parentWorkingSet, clickedObject, true);
				}
			}
		}
		break;

		case isobus::VirtualTerminalObjectType::InputString:
		{
			auto clickedString = std::static_pointer_cast<isobus::InputString>(clickedObject);
			std::shared_ptr<isobus::StringVariable> stringVariable;

			if (!inputDialogPending && clickedString->get_enabled())
			{
				bool hasStringVariable = false;

				if (isobus::NULL_OBJECT_ID != clickedString->get_variable_reference())
				{
					auto child = clickedString->get_object_by_id(clickedString->get_variable_reference(), parentWorkingSet->get_object_tree());

					if (nullptr != child)
					{
						if (isobus::VirtualTerminalObjectType::StringVariable == child->get_object_type())
						{
							hasStringVariable = true;
							stringVariable = std::static_pointer_cast<isobus::StringVariable>(child);
						}
					}
				}

				auto attributes = clickedString->get_object_by_id(clickedString->get_input_attributes(), parentWorkingSet->get_object_tree());
				auto font = clickedString->get_object_by_id(clickedString->get_font_attributes(), parentWorkingSet->get_object_tree());
				const bool hasFont = (nullptr != font) && (isobus::VirtualTerminalObjectType::FontAttributes == font->get_object_type());
				const auto fontType = hasFont ? std::static_pointer_cast<isobus::FontAttributes>(font)->get_type() : isobus::FontAttributes::FontType::ISO8859_1;
				const SourceEncoding encoding = StringDrawingComponent::get_encoding(fontType);

				const std::string rawValue = hasStringVariable ? stringVariable->get_value() : clickedString->get_value();
				const bool isWideString = (rawValue.size() >= 2) && (0xFF == static_cast<std::uint8_t>(rawValue[0])) && (0xFE == static_cast<std::uint8_t>(rawValue[1]));
				// The length in bytes includes the byte order mark
				const int maximumLength = static_cast<int>(isWideString ? ((rawValue.size() / 2) - 1) : rawValue.size());
				auto filter = new InputStringFilter(maximumLength, attributes, isWideString, encoding);
				inputStringModal.reset(new AlertWindow(TRANS("Input String"), TRANS("Enter a value for this input string, then press OK.") + "\n" + filter->get_description(), MessageBoxIconType::QuestionIcon));
				// Without the padding, so there is room to type. It is added back on OK.
				inputStringModal->addTextEditor("Input String", StringDrawingComponent::decode_string(rawValue, fontType).trimEnd());
				inputStringModal->getTextEditor("Input String")->setInputFilter(filter, true);
				const String initialText = inputStringModal->getTextEditor("Input String")->getText();
				inputStringModal->addButton(TRANS("OK"), 1);
				inputStringModal->addButton(TRANS("Cancel"), 0);
				auto resultCallback = [this, clickedString, stringVariable, initialText, rawValue, encoding, isWideString, workingSet = parentWorkingSet](int result) {
					const bool closedByVT = !end_open_input();

					if ((0 == result) && !closedByVT)
					{
						ownerServer.send_esc_message(clickedString->get_id(), 0, ownerServer.get_client_control_function_for_working_set(workingSet));
					}

					if ((1 == result) && !closedByVT)
					{
						String newText = this->inputStringModal->getTextEditor("Input String")->getText();
						std::string newValue = rawValue;

						// Decoding drops what isn't shown, so text that wasn't edited keeps its original bytes
						if (newText != initialText)
						{
							const auto utf16 = newText.toUTF16();
							newValue = encode_string(std::u16string(utf16.getAddress(), utf16.findTerminatingNull().getAddress()), encoding, isWideString, rawValue.size());
						}
						ownerServer.process_macro(clickedString, isobus::EventID::OnEntryOfAValue, isobus::VirtualTerminalObjectType::InputString, workingSet);
						if (((nullptr != stringVariable) ? stringVariable->get_value() : clickedString->get_value()) != newValue)
						{
							ownerServer.process_macro(clickedString, isobus::EventID::OnEntryOfANewValue, isobus::VirtualTerminalObjectType::InputString, workingSet);
						}

						if (nullptr != stringVariable)
						{
							stringVariable->set_value(newValue);
							ownerServer.send_change_string_value_message(stringVariable->get_id(), newValue, ownerServer.get_client_control_function_for_working_set(workingSet));
							ownerServer.process_macro(stringVariable, isobus::EventID::OnChangeValue, isobus::VirtualTerminalObjectType::StringVariable, workingSet);
						}
						else
						{
							clickedString->set_value(newValue);
							ownerServer.send_change_string_value_message(clickedString->get_id(), newValue, ownerServer.get_client_control_function_for_working_set(workingSet));
							ownerServer.process_macro(clickedString, isobus::EventID::OnChangeValue, isobus::VirtualTerminalObjectType::InputString, workingSet);
						}
						needToRepaintActiveArea = true;
					}
					if (!closedByVT)
					{
						// It keeps the focus until the operator touches something else
						ownerServer.send_select_input_object_message(clickedString->get_id(), true, false, ownerServer.get_client_control_function_for_working_set(workingSet));
						if (0 == result)
						{
							process_input_macro(clickedString, isobus::EventID::OnESC, workingSet);
						}
					}
					inputStringModal.reset();
					repaint();

					// Make sure no text caret survives the dialog, otherwise Windows
					// keeps re-invoking the touch keyboard on every later tap
					release_text_input_focus();

					if (closedByVT)
					{
						process_input_macro(clickedString, isobus::EventID::OnInputFieldDeselection, workingSet);
					}
				};
				show_input_dialog(*inputStringModal);
				inputStringModal->enterModalState(true, ModalCallbackFunction::create(std::move(resultCallback)), false);
				begin_open_input(clickedString);
				if (!selectedByWorkingSet)
				{
					ownerServer.focus_touched_object(parentWorkingSet, clickedObject, true);
				}
			}
		}
		break;

		default:
			break;
	}
}

bool DataMaskRenderAreaComponent::needsRepaint() const
{
	return needToRepaintActiveArea;
}

void DataMaskRenderAreaComponent::set_has_started(bool started)
{
	hasStarted = started;
	repaint();
}

void DataMaskRenderAreaComponent::release_text_input_focus()
{
	juce::Component::unfocusAllComponents();

#if JUCE_WINDOWS
	// Declared here rather than pulling in windows.h, which does not mix well with the JUCE
	// headers. DestroyCaret works on the calling thread's caret and harmlessly reports failure
	// when there is none.
	DestroyCaret();
#endif
}

std::uint32_t DataMaskRenderAreaComponent::InputNumberListener::get_last_value() const
{
	return lastValue;
}

void DataMaskRenderAreaComponent::InputNumberListener::set_last_value(std::uint32_t value)
{
	lastValue = value;
}

std::shared_ptr<isobus::InputNumber> DataMaskRenderAreaComponent::InputNumberListener::get_target()
{
	return targetObject;
}

void DataMaskRenderAreaComponent::InputNumberListener::set_target(std::shared_ptr<isobus::InputNumber> objectBeingModified)
{
	targetObject = objectBeingModified;
}

std::shared_ptr<isobus::VTObject> DataMaskRenderAreaComponent::getClickedChildRecursive(std::shared_ptr<isobus::VTObject> object, int x, int y, std::vector<std::uint16_t> path)
{
	std::shared_ptr<isobus::VTObject> retVal;

	if ((nullptr == object) ||
	    (nullptr == parentWorkingSet) ||
	    ((isobus::VirtualTerminalObjectType::ObjectPointer != object->get_object_type()) &&
	     (0 == object->get_number_children())) ||
	    (path.end() != std::find(path.begin(), path.end(), object->get_id())))
	{
		return nullptr;
	}
	// Each branch gets its own copy of the path, so a reference cycle stops but an object used twice is still searched
	path.push_back(object->get_id());

	if (isobus::VirtualTerminalObjectType::ObjectPointer == object->get_object_type())
	{
		auto child = object->get_object_by_id(std::static_pointer_cast<isobus::ObjectPointer>(object)->get_value(), parentWorkingSet->get_object_tree());

		if ((nullptr != child) &&
		    (objectCanBeClicked(child)) &&
		    (isClickWithinBounds(x, y, 0, 0, child->get_width(), child->get_height())))
		{
			return child;
		}
		else if (!objectCanBeClicked(child))
		{
			retVal = getClickedChildRecursive(child, x, y, path);
		}
	}
	else
	{
		const auto type = object->get_object_type();

		// A hidden container's children can't be pressed, and containers and output lists clip the parts outside them
		if (((isobus::VirtualTerminalObjectType::Container == type) && std::static_pointer_cast<const isobus::Container>(object)->get_hidden()) ||
		    (((isobus::VirtualTerminalObjectType::Container == type) || (isobus::VirtualTerminalObjectType::OutputList == type)) &&
		     !isClickWithinBounds(x, y, 0, 0, object->get_width(), object->get_height())))
		{
			return nullptr;
		}

		// Last child first, because it is drawn on top
		for (std::uint16_t n = object->get_number_children(); n > 0; n--)
		{
			const auto i = static_cast<std::uint16_t>(n - 1);

			// The other items of an Output List aren't on screen, so they can't be pressed
			if ((isobus::VirtualTerminalObjectType::OutputList == type) &&
			    (i != VTCore::get_output_list_index(*std::static_pointer_cast<isobus::OutputList>(object), parentWorkingSet)))
			{
				continue;
			}

			auto child = object->get_object_by_id(object->get_child_id(i), parentWorkingSet->get_object_tree());

			if ((nullptr != child) &&
			    (objectCanBeClicked(child)) &&
			    (isClickWithinBounds(x, y, object->get_child_x(i), object->get_child_y(i), child->get_width(), child->get_height())))
			{
				return child;
			}
			else if (!objectCanBeClicked(child))
			{
				retVal = getClickedChildRecursive(child, x - object->get_child_x(i), y - object->get_child_y(i), path);

				if (nullptr != retVal)
				{
					break;
				}
			}
		}
	}
	return retVal;
}

bool DataMaskRenderAreaComponent::objectCanBeClicked(std::shared_ptr<isobus::VTObject> object)
{
	bool retVal = false;

	if (nullptr != object)
	{
		switch (object->get_object_type())
		{
			case isobus::VirtualTerminalObjectType::Button:
			case isobus::VirtualTerminalObjectType::InputList:
			case isobus::VirtualTerminalObjectType::InputNumber:
			case isobus::VirtualTerminalObjectType::InputBoolean:
			case isobus::VirtualTerminalObjectType::InputString:
			{
				retVal = true;
			}
			break;

			default:
			{
				retVal = false;
			}
			break;
		}
	}
	return retVal;
}

bool DataMaskRenderAreaComponent::isClickWithinBounds(int clickXRelative, int clickYRelative, int objectX, int objectY, int objectWidth, int objectHeight)
{
	return ((clickXRelative >= objectX) && (clickXRelative < (objectX + objectWidth))) &&
	  ((clickYRelative >= objectY) && (clickYRelative < (objectY + objectHeight)));
}

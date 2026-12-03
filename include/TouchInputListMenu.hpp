//================================================================================================
/// @file TouchInputListMenu.hpp
///
/// @brief Defines a touch friendly drop down used to select an input list item.
///
/// @details The list opens next to the input list field. A tap highlights an item, and the confirm
/// and cancel keys under the list end the input, like ENTER and ESC. Items keep the content the
/// working set drew for them, which can be graphics rather than text, scaled like the field.
/// Long lists get large page up and page down buttons, and can be dragged with a finger.
///
/// @copyright 2026 The Open-Agriculture Developers
//================================================================================================
#ifndef TOUCH_INPUT_LIST_MENU_HPP
#define TOUCH_INPUT_LIST_MENU_HPP

#include "JuceHeader.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

/// @brief One row of the drop down, wrapping the component the working set's list item renders as
class TouchInputListItem : public PopupMenu::CustomComponent
{
public:
	/// @brief Constructor
	/// @param[in] itemContent The rendered list item
	/// @param[in] width The width of the row in pixels
	/// @param[in] height The height of the row in pixels, raised to the minimum touch height
	/// @param[in] contentScale The scale the field is drawn at, so the item matches it
	/// @param[in] backgroundColour The colour behind the item, the data mask's background, so it looks as it does in the field
	TouchInputListItem(std::shared_ptr<Component> itemContent, int width, int height, float contentScale, Colour backgroundColour);

	void getIdealSize(int &idealWidth, int &idealHeight) override;

	void resized() override;

	void paint(Graphics &graphics) override;

	void paintOverChildren(Graphics &graphics) override;

	void mouseDown(const MouseEvent &event) override;

	void mouseDrag(const MouseEvent &event) override;

	void mouseUp(const MouseEvent &event) override;

	std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override;

	std::function<void()> onTap; ///< Called when the row is tapped, but not at the end of a drag. A tap only highlights the row.

	static constexpr int MINIMUM_HEIGHT = 56; ///< Rows are at least this tall so a finger can hit them

private:
	/// @brief Calls onTap, if it is set
	void tap();

	static constexpr int DRAG_THRESHOLD = 8; ///< Pixels a finger may move and still count as a tap
	static constexpr int HIGHLIGHT_THICKNESS = 3; ///< Width of the frame around the highlighted row

	std::shared_ptr<Component> content; ///< The rendered list item
	Colour background; ///< Drawn behind the item
	int rowWidth; ///< The ideal width of the row
	int rowHeight; ///< The ideal height of the row
	float scale; ///< The scale of the field the list belongs to
	bool dragged = false; ///< Set when the finger moved, so releasing it does not select the row

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TouchInputListItem)
};

/// @brief A drop down for input lists, built from rendered list items
class TouchInputListMenu
{
public:
	/// @brief Adds a row
	/// @param[in] itemID The ID passed to the callback when this row is chosen. Use the list index + 1,
	/// so NULL items, which get no row, cannot shift the selection.
	/// @param[in] row The row to show
	/// @param[in] title The text accessibility tools announce for the row
	void add_item(int itemID, std::unique_ptr<TouchInputListItem> row, const String &title);

	/// @brief Returns how many rows have been added
	/// @returns The number of rows
	int get_number_of_items() const;

	/// @brief Shows the drop down next to an input list field
	/// @param[in] fieldScreenBounds Where the field is on the screen
	/// @param[in] owner The component the drop down belongs to
	/// @param[in] selectedItemID The ID of the row to highlight and scroll to, or 0 for none
	/// @param[in] callback Called with the chosen row's ID, or 0 if the drop down was cancelled or dismissed.
	/// With no rows, only the cancel key can end it.
	void show(juce::Rectangle<int> fieldScreenBounds, Component *owner, int selectedItemID, std::function<void(int)> callback);

	/// @brief Closes the drop down, if it is showing, as if it was cancelled. Other popup menus stay open.
	void dismiss();

	/// @brief Closes the drop down without calling the callback, so a new one can take its place
	/// @returns True if it was closed. False if it is not showing, or confirm or cancel already decided the result, which the callback will still report.
	bool close_without_result();

	/// @brief Moves the highlight while the drop down is showing, e.g. when the working set changes the value
	/// @param[in] itemID The ID of the row to highlight, or 0 for none
	void highlight_item(int itemID);

	static constexpr int PAGE_COLUMN_WIDTH = 72; ///< Width of the page up and page down buttons shown for long lists

private:
	class Panel;

	/// @brief A row and the ID it reports
	struct Entry
	{
		int itemID;
		std::unique_ptr<TouchInputListItem> component;
	};

	/// @brief Passes the popup menu's result on as the chosen row's ID
	/// @param[in] callback The callback given to show()
	/// @param[in] menuResult The popup menu's result, 0 if it was dismissed
	/// @param[in] chosenItemID The ID the panel wrote when a row was chosen, 0 if it was cancelled
	static void report_result(const std::function<void(int)> &callback, int menuResult, int chosenItemID);

	/// @brief Gives the panel keyboard focus, if it still exists
	/// @param[in] panel The panel
	static void focus_panel(Component::SafePointer<Panel> panel);

	static constexpr int MINIMUM_POPUP_WIDTH = 320; ///< Narrow fields still get rows wide enough to read
	static constexpr int MINIMUM_VISIBLE_ROWS = 3; ///< Rows shown at least, when there is little space next to the field
	static constexpr int SCREEN_MARGIN = 16; ///< Space kept between the drop down and the edge of the screen
	static constexpr int KEY_GAP = 6; ///< Space around the page, confirm and cancel keys
	static constexpr int ACTION_ROW_HEIGHT = TouchInputListItem::MINIMUM_HEIGHT + (2 * KEY_GAP); ///< Height of the confirm and cancel row under the list

	std::vector<Entry> entries; ///< The rows, in list order
	Component::SafePointer<Panel> shownPanel; ///< The panel while it is showing
	std::shared_ptr<bool> reportsResult = std::make_shared<bool>(true); ///< Cleared by close_without_result(), read by the menu's callback
};

#endif // TOUCH_INPUT_LIST_MENU_HPP

/*******************************************************************************
** @file       TouchInputListMenu.cpp
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "TouchInputListMenu.hpp"

#include <algorithm>

TouchInputListItem::TouchInputListItem(std::shared_ptr<Component> itemContent, int width, int height, float contentScale, Colour backgroundColour) :
  PopupMenu::CustomComponent(false),
  content(std::move(itemContent)),
  background(backgroundColour),
  rowWidth(width),
  rowHeight(std::max(MINIMUM_HEIGHT, height)),
  scale(contentScale)
{
	// The row handles taps itself, so the rendered item must not take them
	setInterceptsMouseClicks(true, false);
	content->setInterceptsMouseClicks(false, false);
	addAndMakeVisible(*content);
}

void TouchInputListItem::getIdealSize(int &idealWidth, int &idealHeight)
{
	idealWidth = rowWidth;
	idealHeight = rowHeight;
}

void TouchInputListItem::resized()
{
	// Drawn like the field, but never larger than the row
	const float fittedScale = std::min({ scale,
	                                     static_cast<float>(std::max(1, getWidth() - 8)) / static_cast<float>(std::max(1, content->getWidth())),
	                                     static_cast<float>(getHeight()) / static_cast<float>(std::max(1, content->getHeight())) });
	content->setTransform(AffineTransform::scale(fittedScale));
	content->setTopLeftPosition(4, std::max(0, roundToInt((getHeight() - content->getHeight() * fittedScale) * 0.5f)));
}

void TouchInputListItem::paint(Graphics &graphics)
{
	graphics.fillAll(background);
}

void TouchInputListItem::paintOverChildren(Graphics &graphics)
{
	graphics.setColour(background.contrasting(0.25f));
	graphics.drawHorizontalLine(getHeight() - 1, 0.0f, static_cast<float>(getWidth()));

	// A frame, like the focus frame, so the highlight shows on items of any colour
	if (isItemHighlighted())
	{
		graphics.setColour(findColour(TextEditor::focusedOutlineColourId));
		graphics.drawRect(getLocalBounds(), HIGHLIGHT_THICKNESS);
	}
}

void TouchInputListItem::mouseDown(const MouseEvent &)
{
	dragged = false;
}

void TouchInputListItem::mouseDrag(const MouseEvent &event)
{
	dragged = dragged || (event.getDistanceFromDragStart() > DRAG_THRESHOLD);
}

void TouchInputListItem::mouseUp(const MouseEvent &event)
{
	// A swipe scrolls the list, so lifting the finger after one must not choose a row
	if ((!dragged) && (!event.mouseWasDraggedSinceMouseDown()))
	{
		tap();
	}
}

std::unique_ptr<AccessibilityHandler> TouchInputListItem::createAccessibilityHandler()
{
	return std::make_unique<AccessibilityHandler>(*this,
	                                              AccessibilityRole::listItem,
	                                              AccessibilityActions().addAction(AccessibilityActionType::press, [this]() { tap(); }));
}

void TouchInputListItem::tap()
{
	if (nullptr != onTap)
	{
		onTap();
	}
}

/// @brief The whole drop down, shown as the only item of a popup menu
/// @details JUCE still positions the popup, dismisses it on an outside tap and ends it.
/// Page buttons sit next to the rows, the confirm and cancel keys in a row under them.
class TouchInputListMenu::Panel : public PopupMenu::CustomComponent
  , private KeyListener
{
public:
	Panel(std::vector<Entry> rows, int selectedItemID, int width, int height, std::shared_ptr<int> chosenItemID) :
	  PopupMenu::CustomComponent(false),
	  entries(std::move(rows)),
	  idealWidth(width),
	  idealHeight(height),
	  result(std::move(chosenItemID))
	{
		setWantsKeyboardFocus(true);
		viewport.setViewedComponent(&rowContainer, false);
		viewport.setScrollBarsShown(false, false);
		viewport.setScrollOnDragMode(Viewport::ScrollOnDragMode::all);
		viewport.onMove = [this]() { update_page_keys(); };
		addAndMakeVisible(viewport);

		addAndMakeVisible(pageUpKey);
		addAndMakeVisible(pageDownKey);
		pageUpKey.onClick = [this]() { scroll_by_page(-1); };
		pageDownKey.onClick = [this]() { scroll_by_page(1); };

		addAndMakeVisible(cancelKey);
		addAndMakeVisible(confirmKey);
		cancelKey.onClick = [this]() { cancel(); };
		confirmKey.onClick = [this]() { choose(selectedRow); };

		for (std::size_t i = 0; i < entries.size(); i++)
		{
			int itemWidth = 0;
			int itemHeight = 0;
			entries[i].component->getIdealSize(itemWidth, itemHeight);
			rowHeight = std::max(rowHeight, itemHeight);
			entries[i].component->onTap = [this, i]() { highlight_row(static_cast<int>(i)); };
			rowContainer.addAndMakeVisible(*entries[i].component);
		}

		setSize(idealWidth, idealHeight);
		highlight_item(selectedItemID);
	}

	~Panel() override
	{
		listen_to_window(nullptr);
		viewport.onMove = nullptr;
		viewport.setViewedComponent(nullptr, false);
	}

	void getIdealSize(int &width, int &height) override
	{
		width = idealWidth;
		height = idealHeight;
	}

	void resized() override
	{
		auto area = getLocalBounds();
		auto actionRow = area.removeFromBottom(ACTION_ROW_HEIGHT).reduced(KEY_GAP);
		cancelKey.setBounds(actionRow.removeFromLeft((actionRow.getWidth() - KEY_GAP) / 2));
		actionRow.removeFromLeft(KEY_GAP);
		confirmKey.setBounds(actionRow);

		const int contentHeight = static_cast<int>(entries.size()) * rowHeight;
		const bool needsPaging = (contentHeight > area.getHeight());

		pageUpKey.setVisible(needsPaging);
		pageDownKey.setVisible(needsPaging);

		if (needsPaging)
		{
			auto pageColumn = area.removeFromRight(PAGE_COLUMN_WIDTH).reduced(KEY_GAP);
			pageUpKey.setBounds(pageColumn.removeFromTop((pageColumn.getHeight() - KEY_GAP) / 2));
			pageColumn.removeFromTop(KEY_GAP);
			pageDownKey.setBounds(pageColumn);
		}

		viewport.setBounds(area);
		rowContainer.setSize(viewport.getWidth(), contentHeight);

		for (std::size_t i = 0; i < entries.size(); i++)
		{
			entries[i].component->setBounds(0, static_cast<int>(i) * rowHeight, rowContainer.getWidth(), rowHeight);
		}
		update_page_keys();
	}

	void paint(Graphics &graphics) override
	{
		graphics.fillAll(findColour(PopupMenu::backgroundColourId));
	}

	bool keyPressed(const KeyPress &key) override
	{
		bool retVal = true;

		if (key == KeyPress::escapeKey)
		{
			cancel();
		}
		else if (key == KeyPress::returnKey)
		{
			choose(selectedRow);
		}
		else if ((key == KeyPress::pageUpKey) || (key == KeyPress::pageDownKey))
		{
			scroll_by_page((key == KeyPress::pageUpKey) ? -1 : 1);
		}
		else if ((key == KeyPress::upKey) || (key == KeyPress::downKey) || (key == KeyPress::homeKey) || (key == KeyPress::endKey))
		{
			move_selection(key);
		}
		else
		{
			retVal = false;
		}
		return retVal;
	}

	/// @brief Ends the drop down with no row chosen, without touching other popup menus
	void cancel()
	{
		end_input(0);
	}

	/// @brief Highlights the row with an item ID and scrolls to it
	/// @param[in] itemID The row's ID, or 0 for none. With none, confirm waits until a row is picked.
	void highlight_item(int itemID)
	{
		selectedRow = -1;
		for (std::size_t i = 0; i < entries.size(); i++)
		{
			if (itemID == entries[i].itemID)
			{
				selectedRow = static_cast<int>(i);
			}
		}
		update_highlight();
		scroll_to_selected_row();
	}

	void parentHierarchyChanged() override
	{
		auto *window = getTopLevelComponent();
		listen_to_window((window != this) ? window : nullptr);
	}

private:
	/// @brief A large page button: a triangle on the look and feel's button, faded while there is nothing more to show
	class PageKey : public Button
	{
	public:
		explicit PageKey(bool upwards) :
		  Button(upwards ? "Page up" : "Page down"),
		  pointsUp(upwards)
		{
			setWantsKeyboardFocus(false);
			setRepeatSpeed(400, 250);
		}

		void paintButton(Graphics &graphics, bool isHighlighted, bool isDown) override
		{
			getLookAndFeel().drawButtonBackground(graphics, *this, findColour(TextButton::buttonColourId), isHighlighted, isDown);

			const float centreX = getWidth() * 0.5f;
			const float centreY = getHeight() * 0.5f;
			const float half = std::min(getWidth(), getHeight()) * 0.3f;
			const float offset = pointsUp ? (-0.8f * half) : (0.8f * half);
			Path arrow;
			arrow.addTriangle(centreX - half, centreY - offset, centreX + half, centreY - offset, centreX, centreY + offset);
			graphics.setColour(findColour(TextButton::textColourOffId).withMultipliedAlpha(isEnabled() ? 1.0f : 0.25f));
			graphics.fillPath(arrow);
		}

	private:
		bool pointsUp;
	};

	/// @brief The confirm (green, tick) or cancel (red, cross) key, in the number keypad's colours
	class ActionKey : public Button
	{
	public:
		explicit ActionKey(bool confirms) :
		  Button(confirms ? "Confirm" : "Cancel"),
		  isConfirm(confirms)
		{
			setTooltip(getName());
			setWantsKeyboardFocus(false);
			setColour(TextButton::buttonColourId, confirms ? Colour(0xff2e7d32) : Colour(0xffc62828));
		}

		void paintButton(Graphics &graphics, bool isHighlighted, bool isDown) override
		{
			getLookAndFeel().drawButtonBackground(graphics, *this, findColour(TextButton::buttonColourId), isHighlighted, isDown);

			const float centreX = getWidth() * 0.5f;
			const float centreY = getHeight() * 0.5f;
			const float half = std::min(getWidth(), getHeight()) * 0.22f;
			Path symbol;
			if (isConfirm)
			{
				symbol.startNewSubPath(centreX - half, centreY);
				symbol.lineTo(centreX - (0.3f * half), centreY + (0.7f * half));
				symbol.lineTo(centreX + half, centreY - (0.7f * half));
			}
			else
			{
				symbol.startNewSubPath(centreX - (0.7f * half), centreY - (0.7f * half));
				symbol.lineTo(centreX + (0.7f * half), centreY + (0.7f * half));
				symbol.startNewSubPath(centreX + (0.7f * half), centreY - (0.7f * half));
				symbol.lineTo(centreX - (0.7f * half), centreY + (0.7f * half));
			}
			graphics.setColour(findColour(TextButton::textColourOffId).withMultipliedAlpha(isEnabled() ? 1.0f : 0.25f));
			graphics.strokePath(symbol, PathStrokeType(4.0f, PathStrokeType::curved, PathStrokeType::rounded));
		}

	private:
		bool isConfirm;
	};

	/// @brief Reports every scroll, including one made by dragging the rows
	class ListViewport : public Viewport
	{
	public:
		void visibleAreaChanged(const Rectangle<int> &) override
		{
			if (nullptr != onMove)
			{
				onMove();
			}
		}

		std::function<void()> onMove;
	};

	// The popup's own window can have the focus instead of the panel. It asks its key listeners first.
	bool keyPressed(const KeyPress &key, Component *) override
	{
		return keyPressed(key);
	}

	void listen_to_window(Component *window)
	{
		if (window != menuWindow.getComponent())
		{
			if (nullptr != menuWindow)
			{
				menuWindow->removeKeyListener(this);
			}
			menuWindow = window;
			if (nullptr != menuWindow)
			{
				menuWindow->addKeyListener(this);
			}
		}
	}

	void highlight_row(int row)
	{
		// The end of a drag is not a tap
		if (!viewport.isCurrentlyScrollingOnDrag())
		{
			selectedRow = row;
			update_highlight();
		}
	}

	void choose(int row)
	{
		if ((row >= 0) && (row < static_cast<int>(entries.size())))
		{
			end_input(entries[static_cast<std::size_t>(row)].itemID);
		}
	}

	// The menu's callback reads the result later, so a dismiss() in between must not turn a confirmed row into ESC
	void end_input(int itemID)
	{
		if (!ended)
		{
			ended = true;
			*result = itemID;
			triggerMenuItem();
		}
	}

	void move_selection(const KeyPress &key)
	{
		const int lastRow = static_cast<int>(entries.size()) - 1;

		if (key == KeyPress::homeKey)
		{
			selectedRow = 0;
		}
		else if (key == KeyPress::endKey)
		{
			selectedRow = lastRow;
		}
		else if (selectedRow < 0)
		{
			// Nothing highlighted yet: either arrow starts at the first visible row
			selectedRow = jlimit(0, lastRow, viewport.getViewPositionY() / rowHeight);
		}
		else
		{
			selectedRow = jlimit(0, lastRow, selectedRow + ((key == KeyPress::upKey) ? -1 : 1));
		}
		update_highlight();
		scroll_to_selected_row();
	}

	void update_highlight()
	{
		for (std::size_t i = 0; i < entries.size(); i++)
		{
			entries[i].component->setHighlighted(static_cast<int>(i) == selectedRow);
		}
		confirmKey.setEnabled(selectedRow >= 0);
	}

	void scroll_by_page(int direction)
	{
		// A page keeps one row of the previous page in view, so the operator does not lose their place
		const int page = std::max(rowHeight, ((viewport.getHeight() / rowHeight) - 1) * rowHeight);
		viewport.setViewPosition(0, viewport.getViewPositionY() + (direction * page));
	}

	void scroll_to_selected_row()
	{
		if (selectedRow >= 0)
		{
			const int rowTop = selectedRow * rowHeight;
			const int rowBottom = rowTop + rowHeight;

			if (rowTop < viewport.getViewPositionY())
			{
				viewport.setViewPosition(0, rowTop);
			}
			else if (rowBottom > (viewport.getViewPositionY() + viewport.getHeight()))
			{
				viewport.setViewPosition(0, rowBottom - viewport.getHeight());
			}
		}
	}

	void update_page_keys()
	{
		pageUpKey.setEnabled(viewport.getViewPositionY() > 0);
		pageDownKey.setEnabled((viewport.getViewPositionY() + viewport.getHeight()) < rowContainer.getHeight());
	}

	std::vector<Entry> entries;
	int idealWidth;
	int idealHeight;
	int selectedRow = -1; ///< The highlighted row, -1 for none
	int rowHeight = TouchInputListItem::MINIMUM_HEIGHT;
	std::shared_ptr<int> result; ///< Where the chosen row's ID is written, read by the menu's callback
	bool ended = false; ///< Set by the first confirm or cancel, which decides the result
	Component::SafePointer<Component> menuWindow; ///< The popup window the panel listens to for keys
	Component rowContainer;
	ListViewport viewport;
	PageKey pageUpKey{ true };
	PageKey pageDownKey{ false };
	ActionKey cancelKey{ false };
	ActionKey confirmKey{ true };
};

void TouchInputListMenu::add_item(int itemID, std::unique_ptr<TouchInputListItem> row, const String &title)
{
	row->setTitle(title);
	entries.push_back({ itemID, std::move(row) });
}

int TouchInputListMenu::get_number_of_items() const
{
	return static_cast<int>(entries.size());
}

void TouchInputListMenu::show(Rectangle<int> fieldScreenBounds, Component *owner, int selectedItemID, std::function<void(int)> callback)
{
	if (entries.empty())
	{
		return;
	}

	const auto *display = Desktop::getInstance().getDisplays().getDisplayForRect(fieldScreenBounds);
	const auto screenArea = (nullptr != display) ? display->userArea : Rectangle<int>(0, 0, 1024, 768);

	int rowHeight = TouchInputListItem::MINIMUM_HEIGHT;
	for (auto &entry : entries)
	{
		int itemWidth = 0;
		int itemHeight = 0;
		entry.component->getIdealSize(itemWidth, itemHeight);
		rowHeight = std::max(rowHeight, itemHeight);
	}

	// The popup opens above or below the field, whichever has more room
	const int spaceAbove = fieldScreenBounds.getY() - screenArea.getY();
	const int spaceBelow = screenArea.getBottom() - fieldScreenBounds.getBottom();
	const int minimumHeight = (MINIMUM_VISIBLE_ROWS * rowHeight) + ACTION_ROW_HEIGHT;
	const int availableHeight = std::min(std::max(minimumHeight, std::max(spaceAbove, spaceBelow) - SCREEN_MARGIN), screenArea.getHeight() - (2 * SCREEN_MARGIN));
	const int contentHeight = static_cast<int>(entries.size()) * rowHeight;
	const int listHeight = std::min(contentHeight, availableHeight - ACTION_ROW_HEIGHT);
	const int height = listHeight + ACTION_ROW_HEIGHT;
	const bool needsPaging = (contentHeight > listHeight);
	const int width = std::min(std::max(MINIMUM_POPUP_WIDTH, fieldScreenBounds.getWidth() + (needsPaging ? PAGE_COLUMN_WIDTH : 0)), screenArea.getWidth() - (2 * SCREEN_MARGIN));

	auto chosenItemID = std::make_shared<int>(0);
	auto panel = std::make_unique<Panel>(std::move(entries), selectedItemID, width, height, chosenItemID);
	entries.clear();
	shownPanel = panel.get();

	PopupMenu popup;
	popup.addCustomItem(1, std::move(panel), nullptr, "Choose a list item");

	const auto options = PopupMenu::Options()
	                       .withTargetComponent(owner)
	                       .withTargetScreenArea(fieldScreenBounds)
	                       .withMinimumWidth(width)
	                       .withMaximumNumColumns(1)
	                       .withPreferredPopupDirection(PopupMenu::Options::PopupDirection::downwards)
	                       .withInitiallySelectedItem(1)
	                       .withItemThatMustBeVisible(1);

	popup.showMenuAsync(options, [chosenItemID, callback = std::move(callback)](int menuResult) { report_result(callback, menuResult, *chosenItemID); });

	// Keyboard navigation works once the panel has focus
	MessageManager::callAsync([safePanel = shownPanel]() { focus_panel(safePanel); });
}

void TouchInputListMenu::dismiss()
{
	if (nullptr != shownPanel)
	{
		shownPanel->cancel();
	}
}

void TouchInputListMenu::highlight_item(int itemID)
{
	if (nullptr != shownPanel)
	{
		shownPanel->highlight_item(itemID);
	}
}

void TouchInputListMenu::report_result(const std::function<void(int)> &callback, int menuResult, int chosenItemID)
{
	if (nullptr != callback)
	{
		callback((menuResult > 0) ? chosenItemID : 0);
	}
}

void TouchInputListMenu::focus_panel(Component::SafePointer<Panel> panel)
{
	if (nullptr != panel)
	{
		panel->grabKeyboardFocus();
	}
}

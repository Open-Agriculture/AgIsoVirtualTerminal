//================================================================================================
/// @file TouchLookAndFeel.hpp
///
/// @brief Defines a look and feel which enlarges the menu bar and its menus, so that they can be
/// operated on a touch screen. This VT is normally run on a tablet in a cab, where the stock
/// desktop sized menu bar is too small a target to hit reliably.
///
/// @copyright 2026 The Open-Agriculture Developers
//================================================================================================
#ifndef TOUCH_LOOK_AND_FEEL_HPP
#define TOUCH_LOOK_AND_FEEL_HPP

#include "JuceHeader.h"

class TouchLookAndFeel : public LookAndFeel_V4
{
public:
	TouchLookAndFeel() = default;

	/// @brief Returns the height of the menu bar
	/// @returns Twice the standard menu bar height
	int getDefaultMenuBarHeight() override;

	/// @brief Returns the font of the menu bar, which JUCE would enlarge along with the bar
	/// @param[in] menuBar The menu bar
	/// @param[in] itemIndex The index of the menu
	/// @param[in] itemText The name of the menu
	/// @returns The font of a standard menu bar, or a smaller one if the names would not fit
	Font getMenuBarFont(MenuBarComponent &menuBar, int itemIndex, const String &itemText) override;

	/// @brief Returns the width of a menu's name in the menu bar
	/// @param[in] menuBar The menu bar
	/// @param[in] itemIndex The index of the menu
	/// @param[in] itemText The name of the menu
	/// @returns The width in a standard menu bar, or less if the names would not fit
	int getMenuBarItemWidth(MenuBarComponent &menuBar, int itemIndex, const String &itemText) override;

	/// @brief Draws a menu's name in the menu bar, on two lines if the names would not fit on one
	/// @param[in] g The graphics context
	/// @param[in] width The width of the item
	/// @param[in] height The height of the item
	/// @param[in] itemIndex The index of the menu
	/// @param[in] itemText The name of the menu
	/// @param[in] isMouseOverItem True if the mouse is over the item
	/// @param[in] isMenuOpen True if the menu is open
	/// @param[in] isMouseOverBar True if the mouse is over the menu bar
	/// @param[in] menuBar The menu bar
	void drawMenuBarItem(Graphics &g,
	                     int width,
	                     int height,
	                     int itemIndex,
	                     const String &itemText,
	                     bool isMouseOverItem,
	                     bool isMenuOpen,
	                     bool isMouseOverBar,
	                     MenuBarComponent &menuBar) override;

	/// @brief Returns the size of one item of an opened menu. A taller menu bar which opens
	/// desktop sized menu items would only solve half of the problem.
	/// @param[in] text The text of the item
	/// @param[in] isSeparator True if the item is a separator
	/// @param[in] standardMenuItemHeight The height the item would normally have
	/// @param[out] idealWidth The width the item should have
	/// @param[out] idealHeight The height the item should have
	void getIdealPopupMenuItemSize(const String &text,
	                               bool isSeparator,
	                               int standardMenuItemHeight,
	                               int &idealWidth,
	                               int &idealHeight) override;

	/// @brief The factor by which the menu bar and the items of its menus are made taller
	static constexpr int TOUCH_SCALE = 2;

private:
	/// @brief Returns the font of a standard height menu bar
	/// @param[in] menuBar The menu bar
	/// @returns The font
	Font get_standard_menu_bar_font(MenuBarComponent &menuBar);

	/// @brief Breaks a name into two lines where it gets the narrowest
	/// @param[in] font The font of the name
	/// @param[in] name The name
	/// @returns The name, with a line break if it has more than one word
	static String split_name(const Font &font, const String &name);

	/// @brief Returns the width of the widest line of a text
	/// @param[in] font The font of the text
	/// @param[in] text The text
	/// @returns The width
	static float get_widest_line(const Font &font, const String &text);

	/// @brief Returns a menu's name as it is drawn in the menu bar
	/// @param[in] menuBar The menu bar
	/// @param[in] name The name of the menu
	/// @returns The name, on two lines if the names would not fit on one
	String get_displayed_name(MenuBarComponent &menuBar, const String &name);

	/// @brief Returns the width of all names in a standard height menu bar
	/// @param[in] menuBar The menu bar
	/// @param[in] isSplit True to measure the names on two lines
	/// @returns The width, including the space around the names
	float get_total_width(MenuBarComponent &menuBar, bool isSplit);

	/// @brief Returns how much the names have to shrink to fit in the menu bar
	/// @param[in] menuBar The menu bar
	/// @returns The scale, 1 if they fit
	float get_fitting_scale(MenuBarComponent &menuBar);

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TouchLookAndFeel)
};

#endif // TOUCH_LOOK_AND_FEEL_HPP

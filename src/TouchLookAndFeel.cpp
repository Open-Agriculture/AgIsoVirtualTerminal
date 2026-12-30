/*******************************************************************************
** @file       TouchLookAndFeel.cpp
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "TouchLookAndFeel.hpp"

int TouchLookAndFeel::getDefaultMenuBarHeight()
{
	return TOUCH_SCALE * LookAndFeel_V4::getDefaultMenuBarHeight();
}

Font TouchLookAndFeel::getMenuBarFont(MenuBarComponent &menuBar, int, const String &)
{
	const auto font = get_standard_menu_bar_font(menuBar);
	return font.withHeight(font.getHeight() * get_fitting_scale(menuBar));
}

int TouchLookAndFeel::getMenuBarItemWidth(MenuBarComponent &menuBar, int, const String &itemText)
{
	return static_cast<int>(get_standard_item_width(menuBar, itemText) * get_fitting_scale(menuBar));
}

void TouchLookAndFeel::getIdealPopupMenuItemSize(const String &text,
                                                 bool isSeparator,
                                                 int standardMenuItemHeight,
                                                 int &idealWidth,
                                                 int &idealHeight)
{
	LookAndFeel_V4::getIdealPopupMenuItemSize(text, isSeparator, standardMenuItemHeight, idealWidth, idealHeight);

	if (!isSeparator)
	{
		// Separators are left alone, since a thicker line does not make anything easier to hit
		idealWidth += idealHeight; // The tick's column grows with the height
		idealHeight *= TOUCH_SCALE;
	}
}

Font TouchLookAndFeel::get_standard_menu_bar_font(MenuBarComponent &menuBar)
{
	const auto font = LookAndFeel_V4::getMenuBarFont(menuBar, 0, {});
	return font.withHeight(font.getHeight() / TOUCH_SCALE);
}

float TouchLookAndFeel::get_standard_item_width(MenuBarComponent &menuBar, const String &itemText)
{
	return GlyphArrangement::getStringWidth(get_standard_menu_bar_font(menuBar), itemText) +
	  static_cast<float>(menuBar.getHeight()) / TOUCH_SCALE;
}

float TouchLookAndFeel::get_fitting_scale(MenuBarComponent &menuBar)
{
	auto *model = menuBar.getModel();
	float width = 0.0f;

	if (nullptr != model)
	{
		for (const auto &name : model->getMenuBarNames())
		{
			width += get_standard_item_width(menuBar, name);
		}
	}
	return (width > static_cast<float>(menuBar.getWidth())) ? (static_cast<float>(menuBar.getWidth()) / width) : 1.0f;
}

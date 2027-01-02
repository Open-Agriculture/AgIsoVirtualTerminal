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
	const float width = get_widest_line(get_standard_menu_bar_font(menuBar), get_displayed_name(menuBar, itemText));
	const float padding = static_cast<float>(menuBar.getHeight()) / TOUCH_SCALE;
	return static_cast<int>((width + padding) * get_fitting_scale(menuBar));
}

void TouchLookAndFeel::drawMenuBarItem(Graphics &g,
                                       int width,
                                       int height,
                                       int itemIndex,
                                       const String &itemText,
                                       bool isMouseOverItem,
                                       bool isMenuOpen,
                                       bool isMouseOverBar,
                                       MenuBarComponent &menuBar)
{
	// JUCE draws the name on one line only, so it gets no text and just sets the colours and the font
	LookAndFeel_V4::drawMenuBarItem(g, width, height, itemIndex, {}, isMouseOverItem, isMenuOpen, isMouseOverBar, menuBar);
	g.drawFittedText(get_displayed_name(menuBar, itemText), 0, 0, width, height, Justification::centred, 2);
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

String TouchLookAndFeel::split_name(const Font &font, const String &name)
{
	auto narrowest = name;

	for (int i = name.indexOfChar(' '); i >= 0; i = name.indexOfChar(i + 1, ' '))
	{
		const auto split = name.replaceSection(i, 1, "\n");

		if (get_widest_line(font, split) < get_widest_line(font, narrowest))
		{
			narrowest = split;
		}
	}
	return narrowest;
}

float TouchLookAndFeel::get_widest_line(const Font &font, const String &text)
{
	float width = 0.0f;

	for (const auto &line : StringArray::fromLines(text))
	{
		width = jmax(width, GlyphArrangement::getStringWidth(font, line));
	}
	return width;
}

String TouchLookAndFeel::get_displayed_name(MenuBarComponent &menuBar, const String &name)
{
	const bool isFitting = get_total_width(menuBar, false) <= static_cast<float>(menuBar.getWidth());
	return isFitting ? name : split_name(get_standard_menu_bar_font(menuBar), name);
}

float TouchLookAndFeel::get_total_width(MenuBarComponent &menuBar, bool isSplit)
{
	const auto font = get_standard_menu_bar_font(menuBar);
	const float padding = static_cast<float>(menuBar.getHeight()) / TOUCH_SCALE;
	auto *model = menuBar.getModel();
	float width = 0.0f;

	if (nullptr != model)
	{
		for (const auto &name : model->getMenuBarNames())
		{
			width += padding + get_widest_line(font, isSplit ? split_name(font, name) : name);
		}
	}
	return width;
}

float TouchLookAndFeel::get_fitting_scale(MenuBarComponent &menuBar)
{
	const float width = get_total_width(menuBar, true);
	const float availableWidth = static_cast<float>(menuBar.getWidth());
	return (width > availableWidth) ? (availableWidth / width) : 1.0f;
}

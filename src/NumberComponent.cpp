/*******************************************************************************
** @file       NumberComponent.cpp
** @author     Miklos Marton
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "NumberComponent.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <string>

char NumberComponent::decimalSymbol = '.';

NumberComponent::NumberComponent(
  std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet) :
  TextDrawingComponent(workingSet)
{
}

void NumberComponent::set_decimal_symbol(isobus::LanguageCommandInterface::DecimalSymbols symbol)
{
	decimalSymbol = (isobus::LanguageCommandInterface::DecimalSymbols::Comma == symbol) ? ',' : '.';
}

void NumberComponent::paintNumber(Graphics &g, bool enabled)
{
	bool strikeThrough = false;
	std::uint8_t fontWidth = 0;
	bool isProportional = false;
	auto vtColour = parentWorkingSet->get_colour(vtObject()->get_background_color());
	juce::Colour backgroundColour = Colour::fromFloatRGBA(vtColour.r, vtColour.g, vtColour.b, 1.0f);
	juce::Colour drawColour = getLookAndFeel().findColour(ListBox::textColourId);

	auto sourceNumber = static_cast<const isobus::NumberVTObject *>(vtObject());
	auto fontAttrID = sourceNumber->get_font_attributes();

	if (isobus::NULL_OBJECT_ID != fontAttrID)
	{
		auto child = parentWorkingSet->get_object_by_id(fontAttrID);

		if ((nullptr != child) && (isobus::VirtualTerminalObjectType::FontAttributes == child->get_object_type()))
		{
			auto font = std::static_pointer_cast<isobus::FontAttributes>(child);
			if (font->get_style(isobus::FontAttributes::FontStyleBits::FlashingHidden) && !show)
			{
				return;
			}
			auto colour = parentWorkingSet->get_colour(font->get_colour());
			drawColour = Colour::fromFloatRGBA(colour.r, colour.g, colour.b, 1.0f);
			strikeThrough = font->get_style(isobus::FontAttributes::FontStyleBits::CrossedOut);
			fontWidth = font->get_font_width_pixels();
			prepare_text_painting(g, font, '1', drawColour, backgroundColour);
			isProportional = font->get_style(isobus::FontAttributes::FontStyleBits::ProportionalFontRendering);
		}
	}

	std::uint32_t rawValue = sourceNumber->get_value();
	if (isobus::NULL_OBJECT_ID != sourceNumber->get_variable_reference())
	{
		auto child = sourceNumber->get_object_by_id(sourceNumber->get_variable_reference(), parentWorkingSet->get_object_tree());

		if ((nullptr != child) &&
		    (isobus::VirtualTerminalObjectType::NumberVariable == child->get_object_type()))
		{
			rawValue = std::static_pointer_cast<isobus::NumberVariable>(child)->get_value();
		}
	}
	const double scaledValue = (static_cast<double>(rawValue) + sourceNumber->get_offset()) * get_decimal_scale(sourceNumber->get_scale());

	if (!sourceNumber->get_option(isobus::NumberVTObject::Options::Transparent))
	{
		g.fillAll(backgroundColour);
	}
	g.setColour(drawColour);

	const bool isExponential = sourceNumber->get_format();
	double exponent = 0.0;
	if (isExponential && (0.0 != scaledValue))
	{
		// The decimals of an exponential number count from its first significant digit
		exponent = std::floor(std::log10(std::abs(scaledValue)));
		if (std::abs(scaledValue) < std::pow(10.0, exponent))
		{
			exponent--; // log10 rounds up just below a power of ten
		}
	}
	const double displayedValue = round_to_decimals(scaledValue, sourceNumber->get_number_of_decimals() - exponent, sourceNumber->get_option(isobus::NumberVTObject::Options::Truncate));

	if ((0.0 != displayedValue) || !sourceNumber->get_option(isobus::NumberVTObject::Options::DisplayZeroAsBlank))
	{
		std::ostringstream valueText;
		if (sourceNumber->get_option(isobus::NumberVTObject::Options::DisplayLeadingZeros) && (!isProportional) && (0 != fontWidth))
		{
			valueText << std::internal << std::setfill('0') << std::setw(sourceNumber->get_width() / fontWidth);
		}
		valueText << (isExponential ? std::scientific : std::fixed) << std::uppercase << std::setprecision(sourceNumber->get_number_of_decimals()) << displayedValue;
		std::string text = valueText.str();
		std::replace(text.begin(), text.end(), '.', decimalSymbol);
		const Font numberFont = g.getCurrentFont();
		const float zeroWidth = (sourceNumber->get_option(isobus::NumberVTObject::Options::DisplayLeadingZeros) && isProportional) ? GlyphArrangement::getStringWidth(numberFont, "0") : 0.0f;
		if (0.0f < zeroWidth)
		{
			// Digits and signs differ in width, so zeros go after the sign for as long as the measured text still fits
			const float boxWidth = static_cast<float>(sourceNumber->get_width());
			const std::size_t firstDigit = ('-' == text.front()) ? 1 : 0;
			const float spare = boxWidth - GlyphArrangement::getStringWidth(numberFont, text);
			std::size_t zeroCount = (0.0f < spare) ? static_cast<std::size_t>(spare / zeroWidth) : 0;
			text.insert(firstDigit, zeroCount, '0');
			while ((0 < zeroCount) && (GlyphArrangement::getStringWidth(numberFont, text) > boxWidth))
			{
				text.erase(firstDigit, 1);
				zeroCount--;
			}
		}
		// Not drawText, which drops glyphs that don't fit; ISO 11783-6 4.6.19.2 clips overflow by pixel
		GlyphArrangement glyphs;
		glyphs.addLineOfText(numberFont, text, 0.0f, 0.0f);
		glyphs.justifyGlyphs(0, glyphs.getNumGlyphs(), 0.0f, 0.0f, static_cast<float>(sourceNumber->get_width()), static_cast<float>(sourceNumber->get_height()), convert_justification(sourceNumber->get_horizontal_justification(), sourceNumber->get_vertical_justification()));
		glyphs.draw(g);

		if (strikeThrough)
		{
			drawStrikeThrough(g, glyphs.getBoundingBox(0, -1, true));
		}
	}

	if (!enabled)
	{
		g.fillAll(Colour::fromFloatRGBA(0.5f, 0.5f, 0.5f, 0.5f));
	}
}

double NumberComponent::get_decimal_scale(float scale)
{
	char text[32];

	for (int digits = 1; digits <= 9; digits++)
	{
		std::snprintf(text, sizeof(text), "%.*g", digits, scale);
		const double decimal = std::strtod(text, nullptr);

		if (static_cast<float>(decimal) == scale)
		{
			return decimal;
		}
	}
	return scale;
}

double NumberComponent::round_to_decimals(double value, double decimals, bool truncate)
{
	const double factor = std::pow(10.0, decimals);
	// Nudged away from zero, so double error can't drop the last digit
	const double steps = value * factor * (1.0 + 1e-15);
	const double result = (truncate ? std::trunc(steps) : std::round(steps)) / factor;
	return (0.0 == result) ? 0.0 : result; // No "-0"
}

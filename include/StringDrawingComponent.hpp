//================================================================================================
/// @file StringDrawingComponent.hpp
///
/// @brief Common functions for drawing strings
/// @author Miklos Marton
///
/// @copyright 2024 The Open-Agriculture Developers
//================================================================================================

#ifndef STRINGDRAWING_COMPONENT_HPP
#define STRINGDRAWING_COMPONENT_HPP

#include "StringEncodingConversions.hpp"
#include "TextDrawingComponent.hpp"

#include <vector>

class StringDrawingComponent : public TextDrawingComponent
{
public:
	StringDrawingComponent(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);

	void paintString(Graphics &g, const std::string &text, bool enabled = true);

	/// @brief Decodes a string's bytes as the VT draws them: UTF-16 after a byte order mark, otherwise the font's 8-bit encoding
	/// @param[in] text The string's value
	/// @param[in] fontType The type of the string's font
	/// @returns The decoded text, up to the first NULL character
	static String decode_string(const std::string &text, isobus::FontAttributes::FontType fontType);

	/// @brief Returns the 8-bit encoding of a font type
	/// @param[in] fontType The type of the font
	/// @returns The encoding, or ISO 8859-1 for a font type the VT doesn't know
	static SourceEncoding get_encoding(isobus::FontAttributes::FontType fontType);

private:
	static std::vector<float> character_offsets(const String &line, const Font &font, std::unordered_map<juce_wchar, float> &characterWidths);
	static std::vector<String> wrap_line(const String &line, const Font &font, float width, bool wrapOnHyphen, bool forcedLineEnd);
	static void draw_lines(Graphics &g,
	                       const std::vector<String> &lines,
	                       int width,
	                       int height,
	                       isobus::TextualVTObject::HorizontalJustification horizontalJustification,
	                       isobus::TextualVTObject::VerticalJustification verticalJustification,
	                       bool strikeThrough);
	static constexpr juce_wchar SOFT_HYPHEN = 0x00AD;
	static const std::unordered_map<isobus::FontAttributes::FontType, SourceEncoding> fontTypeToEncodingMap;
	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StringDrawingComponent)
};

#endif

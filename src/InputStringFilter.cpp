/*******************************************************************************
** @file       InputStringFilter.cpp
** @author     Gunics Balázs
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "InputStringFilter.hpp"

#include <algorithm>

InputStringFilter::InputStringFilter(int maximumLength, std::shared_ptr<isobus::VTObject> attributes, bool isWideString, SourceEncoding encoding) :
  maximumLength(maximumLength),
  encoding(encoding)
{
	const auto type = (nullptr != attributes) ? attributes->get_object_type() : isobus::VirtualTerminalObjectType::ObjectPointer;

	if ((isobus::VirtualTerminalObjectType::InputAttributes == type) && !isWideString)
	{
		inputAttributes = std::static_pointer_cast<isobus::InputAttributes>(attributes);

		// In the string's own encoding, so a character is checked by its byte code
		std::string utf8;
		convert_string_to_utf_8(encoding, inputAttributes->get_validation_string(), utf8);
		validationCharacters = juce::String::fromUTF8(utf8.c_str(), static_cast<int>(utf8.size()));
	}
	else if ((isobus::VirtualTerminalObjectType::ExtendedInputAttributes == type) && isWideString)
	{
		extendedInputAttributes = std::static_pointer_cast<isobus::ExtendedInputAttributes>(attributes);
	}
}

juce::String InputStringFilter::filterNewText(juce::TextEditor &editor, const juce::String &newInput)
{
	juce::String allowed;

	for (const auto character : newInput)
	{
		if (is_allowed(character))
		{
			allowed += character;
		}
	}

	const int room = maximumLength - (editor.getTotalNumChars() - editor.getHighlightedRegion().getLength());
	return allowed.substring(0, std::max(0, room));
}

bool InputStringFilter::is_allowed(juce::juce_wchar character) const
{
	bool allowed = true;

	if (nullptr != inputAttributes)
	{
		// A character the encoding doesn't have can't be stored either
		std::uint8_t byte = 0;
		allowed = encode_character(encoding, static_cast<std::uint32_t>(character), byte) && inputAttributes->is_character_valid(byte);
	}
	else if (nullptr != extendedInputAttributes)
	{
		allowed = extendedInputAttributes->is_code_point_valid(static_cast<std::uint32_t>(character));
	}
	return allowed;
}

juce::String InputStringFilter::get_description() const
{
	juce::String description = TRANS("Up to {count} characters.").replace("{count}", juce::String(maximumLength));

	if (nullptr != inputAttributes)
	{
		const bool charactersAreValid = (isobus::InputAttributes::ValidationType::ValidCharactersAreListed == inputAttributes->get_validation_type());
		description << "\n"
		            << (charactersAreValid ? TRANS("Allowed characters:") : TRANS("Characters not allowed:")) << " " << validationCharacters;
	}
	return description;
}

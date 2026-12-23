/*******************************************************************************
** @file       InputStringFilter.cpp
** @author     Gunics Balázs
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "InputStringFilter.hpp"

InputStringFilter::InputStringFilter(int maximumLength, std::shared_ptr<isobus::VTObject> attributes, bool isWideString, SourceEncoding encoding) :
  maximumLength(maximumLength),
  encoding(encoding),
  isWideString(isWideString)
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
	int room = maximumLength - (count_utf16_units(editor.getText()) - count_utf16_units(editor.getHighlightedText()));

	for (const auto character : newInput)
	{
		if (is_allowed(character))
		{
			room -= count_utf16_units(juce::String::charToString(character));

			if (room < 0)
			{
				break;
			}
			allowed += character;
		}
	}

	// The editor replaces the selected text even with nothing, so refused text would delete it
	if (allowed.isEmpty() && newInput.isNotEmpty())
	{
		allowed = editor.getHighlightedText();
	}
	return allowed;
}

bool InputStringFilter::is_allowed(juce::juce_wchar character) const
{
	bool allowed = true;

	if (!isWideString)
	{
		// A character the encoding doesn't have can't be stored either
		std::uint8_t byte = 0;
		allowed = encode_character(encoding, static_cast<std::uint32_t>(character), byte) && ((nullptr == inputAttributes) || inputAttributes->is_character_valid(byte));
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

int InputStringFilter::count_utf16_units(const juce::String &text)
{
	return static_cast<int>(juce::CharPointer_UTF16::getBytesRequiredFor(text.getCharPointer()) / sizeof(juce::CharPointer_UTF16::CharType));
}

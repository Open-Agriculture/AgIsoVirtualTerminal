//================================================================================================
/// @file InputStringFilter.hpp
///
/// @brief Declares the filter for text typed into an Input String.
/// @author Gunics Balázs
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef INPUT_STRING_FILTER_HPP
#define INPUT_STRING_FILTER_HPP

#include "JuceHeader.h"
#include "StringEncodingConversions.hpp"
#include "isobus/isobus/isobus_virtual_terminal_objects.hpp"

#include <memory>

/// @brief Limits typed text to an Input String's length and its Input Attributes or Extended Input Attributes
class InputStringFilter : public juce::TextEditor::InputFilter
{
public:
	/// @brief Constructor
	/// @details Input Attributes check an 8-bit string, and Extended Input Attributes a WideString. Any other combination
	/// checks only the length, and that an 8-bit string's encoding has the character.
	/// @param[in] maximumLength The most characters the value can hold, in UTF-16 units for a WideString
	/// @param[in] attributes The object the Input String's Input Attributes reference points to, or nullptr
	/// @param[in] isWideString True if the value is a WideString
	/// @param[in] encoding The encoding of an 8-bit value, from its font
	InputStringFilter(int maximumLength, std::shared_ptr<isobus::VTObject> attributes, bool isWideString, SourceEncoding encoding);

	/// @brief Returns the part of the new text that may be entered
	/// @param[in] editor The text editor
	/// @param[in] newInput The typed or pasted text
	/// @returns The allowed characters, cut to the room left, or the selected text if there are none
	juce::String filterNewText(juce::TextEditor &editor, const juce::String &newInput) override;

	/// @brief Returns if a character may be entered
	/// @param[in] character The character
	/// @returns True if the value's encoding has it and the Input Attributes or Extended Input Attributes allow it
	bool is_allowed(juce::juce_wchar character) const;

	/// @brief Returns the limits as text for the user
	/// @returns The maximum length and the allowed or refused characters
	juce::String get_description() const;

private:
	/// @brief Returns the length in UTF-16 units, which for 8-bit text is also its length in bytes
	static int count_utf16_units(const juce::String &text);

	const int maximumLength;
	const SourceEncoding encoding;
	const bool isWideString;
	std::shared_ptr<isobus::InputAttributes> inputAttributes; ///< Set only for an 8-bit value
	std::shared_ptr<isobus::ExtendedInputAttributes> extendedInputAttributes; ///< Set only for a WideString
	juce::String validationCharacters; ///< The Input Attributes' characters, as they are shown
};

#endif // INPUT_STRING_FILTER_HPP

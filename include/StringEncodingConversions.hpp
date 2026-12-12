//================================================================================================
/// @file StringEncodingConversions.hpp
///
/// @brief Helper functions for converting ISO 11783's string encodings to UTF-8
/// @author Adrian Del Grosso
///
/// @copyright 2024 Adrian Del Grosso
//================================================================================================
#ifndef STRING_ENCODING_CONVERSIONS_HPP
#define STRING_ENCODING_CONVERSIONS_HPP

#include <cstdint>
#include <string>

enum class SourceEncoding
{
	ISO8859_1,
	ISO8859_2,
	ISO8859_4,
	ISO8859_5,
	ISO8859_7,
	ISO8859_15
};

void convert_string_to_utf_8(SourceEncoding encoding, const std::string &input, std::string &output);

/// @brief Finds the byte that stands for a character in an 8-bit encoding
/// @param[in] encoding The 8-bit encoding
/// @param[in] codePoint The character's Unicode code point
/// @param[out] output The byte, if the encoding has the character
/// @returns true if the encoding has the character, otherwise false
bool encode_character(SourceEncoding encoding, std::uint32_t codePoint, std::uint8_t &output);

#endif // STRING_ENCODING_CONVERSIONS_HPP

/*******************************************************************************
** @file       string_encoding_tests.cpp
** @author     Gunics Balázs
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "StringEncodingConversions.hpp"

#include <gtest/gtest.h>

#include <cstdint>

TEST(StringEncodingTests, AsciiAndLatin1KeepTheirCodes)
{
	std::uint8_t byte = 0;

	ASSERT_TRUE(encode_character(SourceEncoding::ISO8859_1, 'A', byte));
	EXPECT_EQ(0x41, byte);
	ASSERT_TRUE(encode_character(SourceEncoding::ISO8859_1, 0x00E9, byte));
	EXPECT_EQ(0xE9, byte);
	EXPECT_FALSE(encode_character(SourceEncoding::ISO8859_1, 0x20AC, byte));
}

TEST(StringEncodingTests, ACharacterIsFoundByItsPlaceInTheEncoding)
{
	std::uint8_t byte = 0;

	// ISO 8859-15 puts the euro sign where 8859-1 has the currency sign
	ASSERT_TRUE(encode_character(SourceEncoding::ISO8859_15, 0x20AC, byte));
	EXPECT_EQ(0xA4, byte);
	EXPECT_FALSE(encode_character(SourceEncoding::ISO8859_15, 0x00A4, byte));

	ASSERT_TRUE(encode_character(SourceEncoding::ISO8859_5, 0x0416, byte));
	EXPECT_EQ(0xB6, byte);
	ASSERT_TRUE(encode_character(SourceEncoding::ISO8859_7, 0x03A9, byte));
	EXPECT_EQ(0xD9, byte);
	EXPECT_FALSE(encode_character(SourceEncoding::ISO8859_2, 0x0416, byte));
}

TEST(StringEncodingTests, TheUndefinedMarkerAndWideCodePointsAreNotFound)
{
	std::uint8_t byte = 0;

	// ISO 8859-7 leaves 0xAE undefined, which its table marks with 0xFFFF
	EXPECT_FALSE(encode_character(SourceEncoding::ISO8859_7, 0xFFFF, byte));
	EXPECT_FALSE(encode_character(SourceEncoding::ISO8859_1, 0x1F600, byte));
}

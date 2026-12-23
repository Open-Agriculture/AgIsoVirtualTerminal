/*******************************************************************************
** @file       string_encoding_tests.cpp
** @author     Gunics Balázs
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "StringEncodingConversions.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>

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

TEST(StringEncodingTests, TextIsEncodedInTheValuesOwn8BitEncoding)
{
	EXPECT_EQ(std::string("\x43\x61\x66\xE9"), encode_string(u"Caf\u00E9", SourceEncoding::ISO8859_1, false, 4));
	EXPECT_EQ(std::string("\xA4"), encode_string(u"\u20AC", SourceEncoding::ISO8859_15, false, 1));
	EXPECT_EQ(std::string("\xB6\xCF"), encode_string(u"\u0416\u042F", SourceEncoding::ISO8859_5, false, 2));
	EXPECT_EQ(std::string("ab"), encode_string(u"a\u20ACb", SourceEncoding::ISO8859_1, false, 2));
}

TEST(StringEncodingTests, AWideStringKeepsItsByteOrderMarkAndByteOrder)
{
	EXPECT_EQ(std::string("\xFF\xFE\x43\x00\x61\x00\x66\x00\xE9\x00", 10), encode_string(u"Caf\u00E9", SourceEncoding::ISO8859_1, true, 10));
	EXPECT_EQ(std::string("\xFF\xFE\x3D\xD8\x00\xDE", 6), encode_string(u"\U0001F600", SourceEncoding::ISO8859_1, true, 6));
}

TEST(StringEncodingTests, AShorterValueIsPaddedWithSpacesToItsLength)
{
	// A leading space is part of the value
	EXPECT_EQ(std::string(" A  "), encode_string(u" A", SourceEncoding::ISO8859_1, false, 4));
	EXPECT_EQ(std::string("\xFF\xFE\x41\x00\x20\x00\x20\x00", 8), encode_string(u"A", SourceEncoding::ISO8859_1, true, 8));
	EXPECT_EQ(std::string("\xFF\xFE\x41\x00\x20\x00\x20", 7), encode_string(u"A", SourceEncoding::ISO8859_1, true, 7));
}

TEST(StringEncodingTests, ALongerValueIsCutToItsLength)
{
	EXPECT_EQ(std::string("AB"), encode_string(u"ABC", SourceEncoding::ISO8859_1, false, 2));
	EXPECT_EQ(std::string("\xFF\xFE\x41\x00", 4), encode_string(u"AB", SourceEncoding::ISO8859_1, true, 4));
}

TEST(StringEncodingTests, ACutNeverLeavesHalfASurrogatePair)
{
	EXPECT_EQ(std::string("\xFF\xFE\x20\x00", 4), encode_string(u"\U0001F600", SourceEncoding::ISO8859_1, true, 4));
	EXPECT_EQ(std::string("\xFF\xFE\x20\x00\x20", 5), encode_string(u"\U0001F600", SourceEncoding::ISO8859_1, true, 5));
	EXPECT_EQ(std::string("\xFF\xFE\x41\x00\x20\x00", 6), encode_string(u"A\U0001F600", SourceEncoding::ISO8859_1, true, 6));
}

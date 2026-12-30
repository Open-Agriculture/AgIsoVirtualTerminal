//================================================================================================
/// @file diagnostic_trouble_code_tests.cpp
///
/// @brief Unit tests for decoding the trouble codes of DM1 and DM2 messages
/// @author Sujan Dumaru
///
/// @copyright 2026 The Open-Agriculture Developers
//================================================================================================
#include "DiagnosticTroubleCode.hpp"

#include <gtest/gtest.h>

TEST(DiagnosticTroubleCodeTests, PlaceholdersAndPaddingAreNotCodes)
{
	EXPECT_TRUE(parse_trouble_codes({ 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF }).empty());
	EXPECT_TRUE(parse_trouble_codes({ 0x44, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }).empty());
	EXPECT_TRUE(parse_trouble_codes({ 0xFF, 0xFF }).empty());
	EXPECT_TRUE(parse_trouble_codes({}).empty());
}

TEST(DiagnosticTroubleCodeTests, EachCodeOfAMessageIsDecoded)
{
	const auto codes = parse_trouble_codes({ 0x44, 0x00, 0xD2, 0x04, 0x1F, 0x01, 0x37, 0x02, 0x02, 0x02, 0xCE, 0x22, 0x0C, 0x01 });

	ASSERT_EQ(3u, codes.size());
	EXPECT_EQ(1234u, codes.at(0).suspectParameterNumber);
	EXPECT_EQ(31, codes.at(0).failureModeIdentifier);
	EXPECT_EQ(1, codes.at(0).occurrenceCount);
	EXPECT_EQ(567u, codes.at(1).suspectParameterNumber);
	EXPECT_EQ(2, codes.at(1).failureModeIdentifier);
	EXPECT_EQ(2, codes.at(1).occurrenceCount);
	EXPECT_EQ(8910u, codes.at(2).suspectParameterNumber);
	EXPECT_EQ(12, codes.at(2).failureModeIdentifier);
	EXPECT_EQ(1, codes.at(2).occurrenceCount);
}

TEST(DiagnosticTroubleCodeTests, TheParameterNumberUsesAll19Bits)
{
	const auto codes = parse_trouble_codes({ 0xFF, 0xFF, 0xFF, 0xFF, 0xFE, 0x81, 0xFF, 0xFF });

	ASSERT_EQ(1u, codes.size());
	EXPECT_EQ(524287u, codes.at(0).suspectParameterNumber);
	EXPECT_EQ(30, codes.at(0).failureModeIdentifier);
	EXPECT_EQ(1, codes.at(0).occurrenceCount);
}

TEST(DiagnosticTroubleCodeTests, ACountThatIsNotAvailableIsKept)
{
	const auto codes = parse_trouble_codes({ 0xFF, 0xFF, 0xD2, 0x04, 0x1F, 0x7F, 0xFF, 0xFF });

	ASSERT_EQ(1u, codes.size());
	EXPECT_EQ(DiagnosticTroubleCode::OCCURRENCE_COUNT_NOT_AVAILABLE, codes.at(0).occurrenceCount);
}

TEST(DiagnosticTroubleCodeTests, IncompleteCodeIsIgnored)
{
	const auto codes = parse_trouble_codes({ 0xFF, 0xFF, 0xD2, 0x04, 0x1F, 0x01, 0x37, 0x02, 0x02 });

	ASSERT_EQ(1u, codes.size());
	EXPECT_EQ(1234u, codes.at(0).suspectParameterNumber);
}

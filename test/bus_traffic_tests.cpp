/*******************************************************************************
** @file       bus_traffic_tests.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "BusTraffic.hpp"
#include "BusTrafficNames.hpp"

#include "isobus/isobus/can_message_frame.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using Transfer = BusTraffic::Transfer;

constexpr std::uint32_t REQUEST_80_TO_26 = 0x18EA2680;
constexpr std::uint32_t DM1_FROM_80 = 0x18FECA80;
constexpr std::uint32_t ECU_TO_VT_80_TO_26 = 0x18E72680;
constexpr std::uint32_t TP_CM_80_TO_26 = 0x1CEC2680;
constexpr std::uint32_t TP_CM_26_TO_80 = 0x1CEC8026;
constexpr std::uint32_t TP_CM_80_TO_ALL = 0x1CECFF80;
constexpr std::uint32_t TP_DT_80_TO_26 = 0x1CEB2680;
constexpr std::uint32_t TP_DT_80_TO_ALL = 0x1CEBFF80;
constexpr std::uint32_t ETP_CM_80_TO_26 = 0x1CC82680;
constexpr std::uint32_t ETP_CM_26_TO_80 = 0x1CC88026;
constexpr std::uint32_t ETP_DT_80_TO_26 = 0x1CC72680;
constexpr std::uint32_t GNSS_POSITION_FROM_80 = 0x0DF80580;
constexpr std::uint32_t DATUM_FROM_80 = 0x19F81480;

class BusTrafficTest : public testing::Test
{
protected:
	void SetUp() override
	{
		traffic.set_enabled(true);
	}

	void add(std::uint32_t identifier, const std::vector<std::uint8_t> &data, std::uint32_t timestamp_ms = 0, bool isExtendedFrame = true)
	{
		isobus::CANMessageFrame frame = {};
		frame.identifier = identifier;
		frame.dataLength = static_cast<std::uint8_t>(data.size());
		frame.isExtendedFrame = isExtendedFrame;
		std::copy(data.begin(), data.end(), frame.data);
		traffic.add_frame(frame, timestamp_ms);
	}

	BusTraffic::Row row(std::uint8_t source, std::uint8_t destination, std::uint32_t parameterGroupNumber, std::optional<std::uint32_t> command = std::nullopt)
	{
		for (const auto &candidate : traffic.get_rows(0))
		{
			if ((source == candidate.source) && (destination == candidate.destination) && (parameterGroupNumber == candidate.parameterGroupNumber) &&
			    (!command.has_value() || (command.value() == candidate.command)))
			{
				return candidate;
			}
		}
		ADD_FAILURE() << "No row " << static_cast<int>(source) << ">" << static_cast<int>(destination) << " " << parameterGroupNumber;
		return {};
	}

	BusTraffic traffic;
};

TEST_F(BusTrafficTest, AMessageToOneDeviceAndAMessageToAll)
{
	add(REQUEST_80_TO_26, { 0x00, 0xEE, 0x00 }, 10);
	add(DM1_FROM_80, { 0, 0, 0, 0, 0, 0, 0, 0 }, 20);
	add(DM1_FROM_80, { 0, 0, 0, 0, 0, 0, 0, 0 }, 30);

	EXPECT_EQ(2u, traffic.get_rows(0).size());

	const auto request = row(0x80, 0x26, 0xEA00);
	EXPECT_EQ(1u, request.messageCount);
	EXPECT_EQ(3u, request.size);
	EXPECT_EQ(Transfer::None, request.transfer);
	EXPECT_EQ(10u, request.lastSeenTimestamp_ms);

	const auto troubleCodes = row(0x80, 0xFF, 0xFECA);
	EXPECT_EQ(2u, troubleCodes.messageCount);
	EXPECT_EQ(8u, troubleCodes.size);
	EXPECT_EQ(30u, troubleCodes.lastSeenTimestamp_ms);
}

TEST_F(BusTrafficTest, ATransferIsListedUnderItsOwnMessage)
{
	add(TP_CM_80_TO_26, { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xE7, 0x00 });
	add(TP_CM_26_TO_80, { 0x11, 2, 1, 0xFF, 0xFF, 0x00, 0xE7, 0x00 });
	add(TP_DT_80_TO_26, { 1, 0, 0, 0, 0, 0, 0, 0 });
	add(TP_DT_80_TO_26, { 2, 0, 0, 0, 0, 0, 0, 0 });
	add(TP_CM_26_TO_80, { 0x13, 0x2C, 0x01, 43, 0xFF, 0x00, 0xE7, 0x00 });

	EXPECT_EQ(1u, traffic.get_rows(0).size());

	const auto transfer = row(0x80, 0x26, 0xE700);
	EXPECT_EQ(1u, transfer.messageCount);
	EXPECT_EQ(300u, transfer.size);
	EXPECT_EQ(Transfer::TransportProtocol, transfer.transfer);
}

TEST_F(BusTrafficTest, ABroadcastTransferGoesToAll)
{
	add(TP_CM_80_TO_ALL, { 0x20, 14, 0, 2, 0xFF, 0xCA, 0xFE, 0x00 });
	add(TP_DT_80_TO_ALL, { 1, 0, 0, 0, 0, 0, 0, 0 });
	add(TP_DT_80_TO_ALL, { 2, 0, 0, 0, 0, 0, 0, 0 });

	EXPECT_EQ(1u, traffic.get_rows(0).size());

	const auto transfer = row(0x80, 0xFF, 0xFECA);
	EXPECT_EQ(1u, transfer.messageCount);
	EXPECT_EQ(14u, transfer.size);
	EXPECT_EQ(Transfer::TransportProtocol, transfer.transfer);
}

TEST_F(BusTrafficTest, AnExtendedTransferHasAFourByteSize)
{
	add(ETP_CM_80_TO_26, { 0x14, 0x70, 0x11, 0x01, 0x00, 0x00, 0xE7, 0x00 });
	add(ETP_CM_26_TO_80, { 0x15, 2, 1, 0, 0, 0x00, 0xE7, 0x00 });
	add(ETP_DT_80_TO_26, { 1, 0, 0, 0, 0, 0, 0, 0 });

	EXPECT_EQ(1u, traffic.get_rows(0).size());

	const auto transfer = row(0x80, 0x26, 0xE700);
	EXPECT_EQ(1u, transfer.messageCount);
	EXPECT_EQ(70000u, transfer.size);
	EXPECT_EQ(Transfer::ExtendedTransportProtocol, transfer.transfer);
}

TEST_F(BusTrafficTest, AFastPacketIsCountedOnceWithItsWholeSize)
{
	add(GNSS_POSITION_FROM_80, { 0x43, 0, 0, 0, 0, 0, 0, 0 }, 5);
	EXPECT_TRUE(traffic.get_rows(0).empty()) << "first frame missed";

	for (std::uint8_t sequence = 0; sequence < 2; sequence++)
	{
		for (std::uint8_t frameCounter = 0; frameCounter < 7; frameCounter++)
		{
			const auto firstByte = static_cast<std::uint8_t>((sequence << 5) | frameCounter);
			const std::uint8_t secondByte = (0 == frameCounter) ? 43 : 0xFF;
			add(GNSS_POSITION_FROM_80, { firstByte, secondByte, 0, 0, 0, 0, 0, 0 }, 10);
		}
	}
	add(DATUM_FROM_80, { 0x20, 20, 0, 0, 0, 0, 0, 0 });
	add(DATUM_FROM_80, { 0x21, 0, 0, 0, 0, 0, 0, 0 });
	add(DATUM_FROM_80, { 0x40 });

	EXPECT_EQ(2u, traffic.get_rows(0).size());

	const auto position = row(0x80, 0xFF, 0x1F805);
	EXPECT_EQ(2u, position.messageCount);
	EXPECT_EQ(43u, position.size);
	EXPECT_EQ(10u, position.lastSeenTimestamp_ms);

	const auto datum = row(0x80, 0xFF, 0x1F814);
	EXPECT_EQ(1u, datum.messageCount);
	EXPECT_EQ(20u, datum.size);
}

TEST_F(BusTrafficTest, AnAbortCountsOnTheTransferItEnds)
{
	const std::vector<std::uint8_t> requestToSend = { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xE7, 0x00 };
	const std::vector<std::uint8_t> abort = { 0xFF, 3, 0xFF, 0xFF, 0xFF, 0x00, 0xE7, 0x00 };

	add(TP_CM_80_TO_26, requestToSend);
	add(TP_CM_80_TO_26, abort);
	add(TP_CM_80_TO_26, requestToSend);
	add(TP_CM_26_TO_80, abort, 50);

	EXPECT_EQ(1u, traffic.get_rows(0).size());

	const auto transfer = row(0x80, 0x26, 0xE700);
	EXPECT_EQ(2u, transfer.messageCount);
	EXPECT_EQ(2u, transfer.abortCount);
	EXPECT_EQ(50u, transfer.lastSeenTimestamp_ms);
}

TEST_F(BusTrafficTest, AnAbortEndsTheTransferOpenedLast)
{
	const std::vector<std::uint8_t> requestToSend = { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xEF, 0x00 };
	const std::vector<std::uint8_t> abort = { 0xFF, 3, 0xFF, 0xFF, 0xFF, 0x00, 0xEF, 0x00 };

	add(TP_CM_80_TO_26, requestToSend);
	add(TP_CM_26_TO_80, requestToSend);
	add(TP_CM_80_TO_26, abort);

	EXPECT_EQ(0u, row(0x80, 0x26, 0xEF00).abortCount);
	EXPECT_EQ(1u, row(0x26, 0x80, 0xEF00).abortCount);

	add(TP_CM_80_TO_26, requestToSend);
	add(TP_CM_26_TO_80, abort);

	EXPECT_EQ(1u, row(0x80, 0x26, 0xEF00).abortCount);
	EXPECT_EQ(1u, row(0x26, 0x80, 0xEF00).abortCount);
}

TEST_F(BusTrafficTest, AnAbortEndsTheTransferOfTheRoleItNames)
{
	const std::vector<std::uint8_t> requestToSend = { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xEF, 0x00 };

	add(TP_CM_80_TO_26, requestToSend);
	add(TP_CM_26_TO_80, requestToSend);
	add(TP_CM_80_TO_26, { 0xFF, 3, 0xFC, 0xFF, 0xFF, 0x00, 0xEF, 0x00 });

	EXPECT_EQ(1u, row(0x80, 0x26, 0xEF00).abortCount) << "sent by the originator";
	EXPECT_EQ(0u, row(0x26, 0x80, 0xEF00).abortCount);

	add(TP_CM_80_TO_26, requestToSend);
	add(TP_CM_80_TO_26, { 0xFF, 3, 0xFD, 0xFF, 0xFF, 0x00, 0xEF, 0x00 });

	EXPECT_EQ(1u, row(0x80, 0x26, 0xEF00).abortCount);
	EXPECT_EQ(1u, row(0x26, 0x80, 0xEF00).abortCount) << "sent by the receiver";
}

TEST_F(BusTrafficTest, TheRoleOfAnAbortCountsWhenTheOpeningWasMissed)
{
	const std::vector<std::uint8_t> requestToSend = { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xEF, 0x00 };

	add(TP_CM_80_TO_26, requestToSend);
	add(TP_CM_80_TO_26, { 0xFF, 3, 0xFD, 0xFF, 0xFF, 0x00, 0xEF, 0x00 });

	EXPECT_EQ(0u, row(0x80, 0x26, 0xEF00).abortCount);
	EXPECT_EQ(1u, row(0x26, 0x80, 0xEF00).abortCount) << "sent by the receiver";

	traffic.clear();
	add(TP_CM_80_TO_26, requestToSend);
	add(TP_CM_26_TO_80, { 0xFF, 3, 0xFC, 0xFF, 0xFF, 0x00, 0xEF, 0x00 });

	EXPECT_EQ(0u, row(0x80, 0x26, 0xEF00).abortCount);
	EXPECT_EQ(1u, row(0x26, 0x80, 0xEF00).abortCount) << "sent by the originator";
}

TEST_F(BusTrafficTest, AnExtendedAbortHasNoRole)
{
	add(ETP_CM_80_TO_26, { 0x14, 0x70, 0x11, 0x01, 0x00, 0x00, 0xE7, 0x00 });
	add(ETP_CM_26_TO_80, { 0xFF, 3, 0x00, 0x00, 0x00, 0x00, 0xE7, 0x00 });

	EXPECT_EQ(1u, traffic.get_rows(0).size());
	EXPECT_EQ(1u, row(0x80, 0x26, 0xE700).abortCount);
}

TEST_F(BusTrafficTest, AnAbortWithoutItsTransferIsStillShown)
{
	add(ETP_CM_80_TO_26, { 0xFF, 3, 0xFF, 0xFF, 0xFF, 0x00, 0xE7, 0x00 });

	EXPECT_EQ(1u, traffic.get_rows(0).size());

	const auto transfer = row(0x80, 0x26, 0xE700);
	EXPECT_EQ(0u, transfer.messageCount);
	EXPECT_EQ(1u, transfer.abortCount);
	EXPECT_EQ(Transfer::ExtendedTransportProtocol, transfer.transfer);
}

TEST_F(BusTrafficTest, TheRateIsMeasuredBetweenTwoReads)
{
	EXPECT_TRUE(traffic.get_rows(0).empty());

	for (int i = 0; i < 5; i++)
	{
		add(DM1_FROM_80, { 0 });
	}
	EXPECT_FLOAT_EQ(5.0f, traffic.get_rows(1000).at(0).messagesPerSecond);
	EXPECT_FLOAT_EQ(0.0f, traffic.get_rows(2000).at(0).messagesPerSecond);

	add(DM1_FROM_80, { 0 });
	EXPECT_FLOAT_EQ(0.0f, traffic.get_rows(2000).at(0).messagesPerSecond) << "same millisecond";

	traffic.clear();
	add(DM1_FROM_80, { 0 });
	EXPECT_FLOAT_EQ(0.0f, traffic.get_rows(3000).at(0).messagesPerSecond) << "first read after clear()";
}

TEST_F(BusTrafficTest, RowsBeyondTheLimitAreCounted)
{
	for (std::uint32_t i = 0; i < BusTraffic::MAXIMUM_ROWS + 3; i++)
	{
		add(0x18FF0000 | ((i & 0xFF) << 8) | (i >> 8), { 0 });
	}

	EXPECT_EQ(BusTraffic::MAXIMUM_ROWS, traffic.get_rows(0).size());
	EXPECT_EQ(3u, traffic.get_number_of_frames_not_shown());

	traffic.clear();

	EXPECT_TRUE(traffic.get_rows(0).empty());
	EXPECT_EQ(0u, traffic.get_number_of_frames_not_shown());
}

TEST_F(BusTrafficTest, SingleMessagesDoNotHideATransfer)
{
	add(ETP_CM_80_TO_26, { 0x14, 0x70, 0x11, 0x01, 0x00, 0x00, 0xE7, 0x00 });
	add(ECU_TO_VT_80_TO_26, { 0, 0, 0, 0, 0, 0, 0, 0 });

	const auto rows = traffic.get_rows(0);

	ASSERT_EQ(2u, rows.size());
	EXPECT_EQ(Transfer::None, rows.at(0).transfer);
	EXPECT_EQ(8u, rows.at(0).size);
	EXPECT_EQ(Transfer::ExtendedTransportProtocol, rows.at(1).transfer);
	EXPECT_EQ(70000u, rows.at(1).size);
}

TEST_F(BusTrafficTest, NothingIsCountedWhileOff)
{
	traffic.set_enabled(false);
	add(DM1_FROM_80, { 0 });
	EXPECT_TRUE(traffic.get_rows(0).empty()) << "off";

	traffic.set_enabled(true);
	add(0x123, { 0 }, 0, false);
	add(TP_CM_80_TO_26, { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xE7 });
	EXPECT_TRUE(traffic.get_rows(0).empty()) << "11-bit and short connection management frames";

	add(DM1_FROM_80, { 0 });
	traffic.set_enabled(true);
	EXPECT_TRUE(traffic.get_rows(0).empty()) << "turned on again";
}

TEST_F(BusTrafficTest, EachCommandHasItsOwnRow)
{
	add(ECU_TO_VT_80_TO_26, { 0x12, 0, 0, 0, 0, 0, 0, 0 });
	add(ECU_TO_VT_80_TO_26, { 0xFF, 0, 0, 0, 0, 0, 0, 0 });
	add(ECU_TO_VT_80_TO_26, { 0xFF, 0, 0, 0, 0, 0, 0, 0 });

	EXPECT_EQ(2u, traffic.get_rows(0).size());
	EXPECT_EQ(1u, row(0x80, 0x26, 0xE700, 0x12).messageCount);
	EXPECT_EQ(2u, row(0x80, 0x26, 0xE700, 0xFF).messageCount);
}

TEST_F(BusTrafficTest, ATransferIsNamedByItsFirstDataPacket)
{
	add(ETP_CM_80_TO_26, { 0x14, 0x70, 0x11, 0x01, 0x00, 0x00, 0xE7, 0x00 }, 10);
	add(ETP_CM_26_TO_80, { 0x15, 2, 1, 0, 0, 0x00, 0xE7, 0x00 });
	add(ETP_CM_80_TO_26, { 0x16, 2, 0, 0, 0, 0x00, 0xE7, 0x00 });
	add(ETP_DT_80_TO_26, { 1, 0x11, 0, 0, 0, 0, 0, 0 }, 20);
	add(ETP_DT_80_TO_26, { 2, 0, 0, 0, 0, 0, 0, 0 });
	add(ETP_DT_80_TO_26, { 1, 0x12, 0, 0, 0, 0, 0, 0 });

	EXPECT_EQ(1u, traffic.get_rows(0).size());

	const auto transfer = row(0x80, 0x26, 0xE700);
	EXPECT_EQ(0x11u, transfer.command);
	EXPECT_EQ(1u, transfer.messageCount);
	EXPECT_EQ(70000u, transfer.size);
	EXPECT_EQ(10u, transfer.lastSeenTimestamp_ms);
}

TEST_F(BusTrafficTest, ATransferWithoutDataHasNoCommand)
{
	const std::vector<std::uint8_t> requestToSend = { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xE7, 0x00 };

	add(TP_CM_80_TO_26, requestToSend);
	add(TP_CM_80_TO_26, requestToSend);
	traffic.get_rows(1000);
	add(TP_DT_80_TO_26, { 1, 0x11, 0, 0, 0, 0, 0, 0 });

	const auto rows = traffic.get_rows(2000);

	ASSERT_EQ(2u, rows.size());
	EXPECT_EQ(0x11u, rows.at(0).command);
	EXPECT_EQ(1u, rows.at(0).messageCount);
	EXPECT_FLOAT_EQ(1.0f, rows.at(0).messagesPerSecond);
	EXPECT_EQ(BusTrafficNames::NO_COMMAND, rows.at(1).command);
	EXPECT_EQ(1u, rows.at(1).messageCount);
	EXPECT_FLOAT_EQ(0.0f, rows.at(1).messagesPerSecond);
}

TEST_F(BusTrafficTest, UnusedBitsOfTheParameterGroupNumberAreIgnored)
{
	add(TP_CM_80_TO_26, { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xE7, 0xFC });

	const auto rows = traffic.get_rows(0);
	ASSERT_EQ(1u, rows.size());
	EXPECT_EQ(0xE700u, rows.at(0).parameterGroupNumber);
}

TEST_F(BusTrafficTest, ARetryLeavesTheFailedTransferAsItWas)
{
	add(TP_CM_80_TO_26, { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xE7, 0x00 }, 10);
	add(TP_CM_26_TO_80, { 0xFF, 3, 0xFF, 0xFF, 0xFF, 0x00, 0xE7, 0x00 }, 20);
	add(TP_CM_80_TO_26, { 0x10, 0xF4, 0x01, 72, 0xFF, 0x00, 0xE7, 0x00 }, 30);
	add(TP_DT_80_TO_26, { 1, 0x11, 0, 0, 0, 0, 0, 0 }, 40);

	const auto failed = row(0x80, 0x26, 0xE700, BusTrafficNames::NO_COMMAND);
	EXPECT_EQ(1u, failed.messageCount);
	EXPECT_EQ(300u, failed.size);
	EXPECT_EQ(1u, failed.abortCount);
	EXPECT_EQ(20u, failed.lastSeenTimestamp_ms);

	const auto retry = row(0x80, 0x26, 0xE700, 0x11);
	EXPECT_EQ(1u, retry.messageCount);
	EXPECT_EQ(500u, retry.size);
	EXPECT_EQ(0u, retry.abortCount);
	EXPECT_EQ(30u, retry.lastSeenTimestamp_ms);
}

TEST_F(BusTrafficTest, ATransferWhoseFirstPacketWasMissedHasNoCommand)
{
	add(TP_CM_80_TO_26, { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xE7, 0x00 });
	add(TP_DT_80_TO_26, { 2, 0x11, 0, 0, 0, 0, 0, 0 });
	add(TP_DT_80_TO_26, { 1, 0x11, 0, 0, 0, 0, 0, 0 });

	EXPECT_EQ(1u, traffic.get_rows(0).size());
	EXPECT_EQ(1u, row(0x80, 0x26, 0xE700, BusTrafficNames::NO_COMMAND).messageCount);
}

TEST_F(BusTrafficTest, AnExtendedTransferWhoseFirstBlockWasMissedHasNoCommand)
{
	add(ETP_CM_80_TO_26, { 0x14, 0x70, 0x11, 0x01, 0x00, 0x00, 0xE7, 0x00 });
	add(ETP_CM_80_TO_26, { 0x16, 2, 16, 0, 0, 0x00, 0xE7, 0x00 });
	add(ETP_DT_80_TO_26, { 1, 0xB3, 0, 0, 0, 0, 0, 0 });

	EXPECT_EQ(1u, traffic.get_rows(0).size());
	EXPECT_EQ(1u, row(0x80, 0x26, 0xE700, BusTrafficNames::NO_COMMAND).messageCount);
}

TEST_F(BusTrafficTest, AnAbortCountsOnTheCommandItEnds)
{
	add(TP_CM_80_TO_26, { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xE7, 0x00 });
	add(TP_DT_80_TO_26, { 1, 0x11, 0, 0, 0, 0, 0, 0 });
	add(TP_CM_26_TO_80, { 0xFF, 3, 0xFF, 0xFF, 0xFF, 0x00, 0xE7, 0x00 });

	EXPECT_EQ(1u, traffic.get_rows(0).size());

	const auto transfer = row(0x80, 0x26, 0xE700);
	EXPECT_EQ(0x11u, transfer.command);
	EXPECT_EQ(1u, transfer.abortCount);
}

TEST_F(BusTrafficTest, ALatePacketDoesNotNameAnAbortedTransfer)
{
	add(TP_CM_80_TO_26, { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xE7, 0x00 }, 10);
	add(TP_CM_26_TO_80, { 0xFF, 3, 0xFD, 0xFF, 0xFF, 0x00, 0xE7, 0x00 }, 20);
	add(TP_DT_80_TO_26, { 1, 0x11, 0, 0, 0, 0, 0, 0 }, 30);

	EXPECT_EQ(1u, traffic.get_rows(0).size());

	const auto transfer = row(0x80, 0x26, 0xE700, BusTrafficNames::NO_COMMAND);
	EXPECT_EQ(1u, transfer.messageCount);
	EXPECT_EQ(300u, transfer.size);
	EXPECT_EQ(1u, transfer.abortCount);
	EXPECT_EQ(20u, transfer.lastSeenTimestamp_ms);
}

TEST_F(BusTrafficTest, AbortsFromBothEndsCountOnTheSameRow)
{
	add(TP_CM_80_TO_26, { 0x10, 0x2C, 0x01, 43, 0xFF, 0x00, 0xE7, 0x00 });
	add(TP_DT_80_TO_26, { 1, 0x11, 0, 0, 0, 0, 0, 0 });
	add(TP_CM_80_TO_26, { 0xFF, 3, 0xFC, 0xFF, 0xFF, 0x00, 0xE7, 0x00 });
	add(TP_CM_26_TO_80, { 0xFF, 3, 0xFD, 0xFF, 0xFF, 0x00, 0xE7, 0x00 });

	EXPECT_EQ(1u, traffic.get_rows(0).size());
	EXPECT_EQ(2u, row(0x80, 0x26, 0xE700, 0x11).abortCount);
}

class BusTrafficNamesTest : public testing::Test
{
protected:
	std::uint32_t command_of(std::uint32_t parameterGroupNumber, const std::vector<std::uint8_t> &data) const
	{
		return BusTrafficNames::get_command(parameterGroupNumber, { data.data(), data.size() });
	}

	std::string name_of(std::uint32_t parameterGroupNumber, const std::vector<std::uint8_t> &data) const
	{
		return BusTrafficNames::get_message_name(parameterGroupNumber, command_of(parameterGroupNumber, data));
	}

	std::string device(std::uint8_t function, std::uint8_t deviceClass, std::uint8_t industryGroup = 2) const
	{
		isobus::NAME name;
		name.set_function_code(function);
		name.set_device_class(deviceClass);
		name.set_industry_group(industryGroup);
		return BusTrafficNames::get_device_name(name);
	}
};

TEST_F(BusTrafficNamesTest, VTMessagesAreNamedByCommand)
{
	EXPECT_EQ("Show or hide object", name_of(0xE700, { 0xA0 }));
	EXPECT_EQ("Show or hide object (answer)", name_of(0xE600, { 0xA0 }));
	EXPECT_EQ("Soft key pressed or released", name_of(0xE600, { 0x00 }));
	EXPECT_EQ("Soft key pressed or released (answer)", name_of(0xE700, { 0x00 }));
	EXPECT_EQ("Working set maintenance", name_of(0xE700, { 0xFF }));
	EXPECT_EQ("Working set maintenance", name_of(0xE600, { 0xFF }));
	EXPECT_EQ("List stored object pools", name_of(0xE700, { 0xDF }));
	EXPECT_EQ("List stored object pools (answer)", name_of(0xE600, { 0xE0 }));
	EXPECT_EQ("Proprietary command 0x60", name_of(0xE600, { 0x60 }));
	EXPECT_EQ("Proprietary command 0x7F", name_of(0xE700, { 0x7F }));
	EXPECT_EQ("VT to ECU, command 0x80", name_of(0xE600, { 0x80 }));
	EXPECT_EQ("ECU to VT, command 0x0B", name_of(0xE700, { 0x0B }));
	EXPECT_EQ(BusTrafficNames::NO_COMMAND, command_of(0xE600, {}));
	EXPECT_EQ("VT to ECU", name_of(0xE600, {}));
	EXPECT_EQ("ECU to VT", name_of(0xE700, {}));
}

TEST_F(BusTrafficNamesTest, ProcessDataIsNamedByCommandAndDDI)
{
	EXPECT_EQ(0x0603u, command_of(0xCB00, { 0x13, 0, 0x06, 0x00 }));
	EXPECT_EQ("Value: Setpoint Mass Per Area Application Rate", name_of(0xCB00, { 0x13, 0, 0x06, 0x00 }));
	EXPECT_EQ("Value acknowledge: Setpoint Mass Per Area Application Rate", name_of(0xCB00, { 0x0D, 0, 0x06, 0x00 }));
	EXPECT_EQ("Set value: DDI 50000", name_of(0xCB00, { 0x0A, 0, 0x50, 0xC3 })) << "not in the dictionary";
	EXPECT_EQ("Set value: DDI 57344", name_of(0xCB00, { 0x0A, 0, 0x00, 0xE0 })) << "proprietary";
	EXPECT_EQ("Request value", name_of(0xCB00, { 0x02, 0, 0xFF, 0xFF })) << "no DDI";
	EXPECT_EQ("Request value", name_of(0xCB00, { 0x02, 0, 0x06 })) << "too short for a DDI";
	EXPECT_EQ("Version", name_of(0xCB00, { 0x10 }));
	EXPECT_EQ("Device description transfer (answer)", name_of(0xCB00, { 0x71, 0, 0, 0 }));
	EXPECT_EQ("Task controller status", name_of(0xCB00, { 0xFE, 0xFF, 0xFF, 0xFF }));
	EXPECT_EQ("Peer control assignment", name_of(0xCB00, { 0x19, 0, 0x06, 0x00 }));
	EXPECT_EQ("Process data, command 0x0B", name_of(0xCB00, { 0x1B }));
	EXPECT_EQ("Process data, command 0x30", name_of(0xCB00, { 0x30 }));
	EXPECT_EQ(BusTrafficNames::NO_COMMAND, command_of(0xCB00, {}));
	EXPECT_EQ("Process data", name_of(0xCB00, {}));
}

TEST_F(BusTrafficNamesTest, RequestsAndAcknowledgesNameTheirMessage)
{
	EXPECT_EQ("Request: Active trouble codes (DM1)", name_of(0xEA00, { 0xCA, 0xFE, 0x00 }));
	EXPECT_EQ("Request: Proprietary B (0xFF09)", name_of(0xEA00, { 0x09, 0xFF, 0x00 }));
	EXPECT_EQ("Request: Process data", name_of(0xEA00, { 0x00, 0xCB, 0x00 }));
	EXPECT_EQ("Request: 0x1234", name_of(0xEA00, { 0x34, 0x12, 0x00 }));
	EXPECT_EQ("Request", name_of(0xEA00, { 0x00, 0xEE }));

	EXPECT_EQ("Accepted: Active trouble codes (DM1)", name_of(0xE800, { 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xCA, 0xFE, 0x00 }));
	EXPECT_EQ("Not supported: Address claim", name_of(0xE800, { 1, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0xEE, 0x00 }));
	EXPECT_EQ("Access denied: 0x0200", name_of(0xE800, { 2, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x02, 0x00 }));
	EXPECT_EQ("Busy: System time", name_of(0xE800, { 3, 0xFF, 0xFF, 0xFF, 0xFF, 0x10, 0xF0, 0x01 }));
	EXPECT_EQ("Not supported: Address claim", name_of(0xE800, { 0x81, 0x0A, 0xFF, 0xFF, 0xFF, 0x00, 0xEE, 0x00 })) << "with an extended group function";
	EXPECT_EQ("Acknowledge", name_of(0xE800, { 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xCA, 0xFE, 0x00 })) << "unknown control byte";
	EXPECT_EQ("Acknowledge", name_of(0xE800, { 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xCA, 0xFE })) << "too short";
}

TEST_F(BusTrafficNamesTest, OtherMessagesAreNamedByPGN)
{
	EXPECT_EQ(BusTrafficNames::NO_COMMAND, command_of(0xFECA, { 1, 2, 3 }));
	EXPECT_EQ("Active trouble codes (DM1)", name_of(0xFECA, {}));
	EXPECT_EQ("Engine speed or torque request", name_of(0x0000, {}));
	EXPECT_EQ("TIM server to client", name_of(0x2300, {}));
	EXPECT_EQ("Stop all implements switch", name_of(0xFD02, {}));
	EXPECT_EQ("System time", name_of(0x1F010, {}));
	EXPECT_EQ("Valve 3 estimated flow", name_of(0xFE13, {}));
	EXPECT_EQ("Valve 15 measured flow", name_of(0xFE2F, {}));
	EXPECT_EQ("Valve 0 command", name_of(0xFE30, {}));
	EXPECT_EQ("Proprietary B (0xFF00)", name_of(0xFF00, {}));
	EXPECT_EQ("Proprietary B (0xFFFF)", name_of(0xFFFF, {}));
	EXPECT_EQ("", name_of(0x1234, {}));
}

TEST_F(BusTrafficNamesTest, DevicesAreNamedByFunctionAndClass)
{
	EXPECT_EQ("Virtual terminal", device(29, 0));
	EXPECT_EQ("Virtual terminal", device(29, 6, 0)) << "the same in every industry group";
	EXPECT_EQ("", device(95, 6)) << "unknown function common to all";
	EXPECT_EQ("Tractor ECU", device(134, 0));
	EXPECT_EQ("Planter depth control", device(135, 4));
	EXPECT_EQ("Sprayer rate control", device(128, 6));
	EXPECT_EQ("Sprayer", device(200, 6)) << "unknown function";
	EXPECT_EQ("", device(200, 0));
	EXPECT_EQ("", device(128, 18)) << "unknown class";
	EXPECT_EQ("", device(128, 6, 3)) << "not agriculture";
}

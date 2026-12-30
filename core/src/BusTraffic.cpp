/*******************************************************************************
** @file       BusTraffic.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "BusTraffic.hpp"

#include "isobus/isobus/can_constants.hpp"
#include "isobus/isobus/can_extended_transport_protocol.hpp"
#include "isobus/isobus/can_general_parameter_group_numbers.hpp"
#include "isobus/isobus/can_transport_protocol.hpp"

#include <algorithm>

constexpr std::uint8_t ROLE_OF_SENDER_MASK = 0x03; ///< Bits 1 to 2 of byte 3 of a connection abort
constexpr std::uint8_t ROLE_OF_SENDER_ORIGINATOR = 0x00;
constexpr std::uint8_t ROLE_OF_SENDER_RECEIVER = 0x01;
constexpr std::uint8_t FAST_PACKET_FRAME_COUNTER_MASK = 0x1F;

void BusTraffic::set_enabled(bool shouldCount)
{
	if (shouldCount)
	{
		clear();
	}
	enabled = shouldCount;
}

void BusTraffic::add_frame(const isobus::CANMessageFrame &frame, std::uint32_t timestamp_ms)
{
	if (!enabled || !frame.isExtendedFrame)
	{
		return;
	}

	const auto source = static_cast<std::uint8_t>(frame.identifier);
	std::uint8_t destination = isobus::BROADCAST_CAN_ADDRESS;
	std::uint32_t parameterGroupNumber = (frame.identifier >> 8) & 0x3FFFF;

	if (FIRST_BROADCAST_PDU_FORMAT > static_cast<std::uint8_t>(parameterGroupNumber >> 8))
	{
		destination = static_cast<std::uint8_t>(parameterGroupNumber);
		parameterGroupNumber &= 0x3FF00;
	}

	const std::lock_guard<std::mutex> lock(mutex);

	switch (static_cast<isobus::CANLibParameterGroupNumber>(parameterGroupNumber))
	{
		case isobus::CANLibParameterGroupNumber::TransportProtocolDataTransfer:
			handle_data_packet(frame, source, destination, Transfer::TransportProtocol);
			break;

		case isobus::CANLibParameterGroupNumber::ExtendedTransportProtocolDataTransfer:
			handle_data_packet(frame, source, destination, Transfer::ExtendedTransportProtocol);
			break;

		case isobus::CANLibParameterGroupNumber::TransportProtocolConnectionManagement:
			handle_connection_management(frame, source, destination, Transfer::TransportProtocol, timestamp_ms);
			break;

		case isobus::CANLibParameterGroupNumber::ExtendedTransportProtocolConnectionManagement:
			handle_connection_management(frame, source, destination, Transfer::ExtendedTransportProtocol, timestamp_ms);
			break;

		case isobus::CANLibParameterGroupNumber::GNSSPositionData:
		case isobus::CANLibParameterGroupNumber::Datum:
			// Only the first frame of a fast packet has its size
			if ((2 <= frame.dataLength) && (0 == (frame.data[0] & FAST_PACKET_FRAME_COUNTER_MASK)))
			{
				count_message(source, destination, parameterGroupNumber, BusTrafficNames::NO_COMMAND, frame.data[1], timestamp_ms);
			}
			break;

		default:
			count_message(source, destination, parameterGroupNumber, BusTrafficNames::get_command(parameterGroupNumber, { frame.data, frame.dataLength }), frame.dataLength, timestamp_ms);
			break;
	}
}

std::vector<BusTraffic::Row> BusTraffic::get_rows(std::uint32_t timestamp_ms)
{
	const std::lock_guard<std::mutex> lock(mutex);
	const std::uint32_t elapsed_ms = hasBeenRead ? (timestamp_ms - lastReadTimestamp_ms) : 0;
	std::vector<Row> rows;
	rows.reserve(entries.size());

	for (auto &keyAndEntry : entries)
	{
		Entry &entry = keyAndEntry.second;
		const std::uint32_t newMessages = entry.row.messageCount - entry.countAtLastRead;
		entry.row.messagesPerSecond = (0 != elapsed_ms) ? (static_cast<float>(newMessages) * 1000.0f / static_cast<float>(elapsed_ms)) : 0.0f;
		entry.countAtLastRead = entry.row.messageCount;
		rows.push_back(entry.row);
	}
	lastReadTimestamp_ms = timestamp_ms;
	hasBeenRead = true;
	return rows;
}

std::uint32_t BusTraffic::get_number_of_frames_not_shown() const
{
	const std::lock_guard<std::mutex> lock(mutex);
	return framesNotShown;
}

void BusTraffic::clear()
{
	const std::lock_guard<std::mutex> lock(mutex);
	entries.clear();
	sessions.clear();
	framesNotShown = 0;
	hasBeenRead = false;
}

BusTraffic::Entry *BusTraffic::find_or_create_entry(std::uint8_t source, std::uint8_t destination, std::uint32_t parameterGroupNumber, std::uint32_t command, Transfer transfer)
{
	const std::uint64_t key = make_key(source, destination, parameterGroupNumber, command, transfer);
	auto found = entries.find(key);

	if (entries.end() == found)
	{
		if (MAXIMUM_ROWS <= entries.size())
		{
			framesNotShown++;
			return nullptr;
		}
		const Row row = { source, destination, parameterGroupNumber, command, 0, 0.0f, 0, transfer, 0, 0 };
		found = entries.emplace(key, Entry{ row, 0 }).first;
	}
	return &found->second;
}

void BusTraffic::count_message(std::uint8_t source, std::uint8_t destination, std::uint32_t parameterGroupNumber, std::uint32_t command, std::uint32_t size, std::uint32_t timestamp_ms)
{
	if (Entry *entry = find_or_create_entry(source, destination, parameterGroupNumber, command, Transfer::None))
	{
		entry->row.messageCount++;
		entry->row.size = size;
		entry->row.lastSeenTimestamp_ms = timestamp_ms;
	}
}

void BusTraffic::handle_connection_management(const isobus::CANMessageFrame &frame, std::uint8_t source, std::uint8_t destination, Transfer transfer, std::uint32_t timestamp_ms)
{
	if (isobus::CAN_DATA_LENGTH > frame.dataLength)
	{
		return;
	}

	const std::uint8_t controlByte = frame.data[0];
	const std::uint32_t parameterGroupNumber = static_cast<std::uint32_t>(frame.data[5]) |
	  (static_cast<std::uint32_t>(frame.data[6]) << 8) |
	  (static_cast<std::uint32_t>(frame.data[7] & 0x03) << 16);
	const bool isExtended = (Transfer::ExtendedTransportProtocol == transfer);
	const bool isOpening = isExtended
	  ? (isobus::ExtendedTransportProtocolManager::REQUEST_TO_SEND_MULTIPLEXOR == controlByte)
	  : ((isobus::TransportProtocolManager::REQUEST_TO_SEND_MULTIPLEXOR == controlByte) || (isobus::TransportProtocolManager::BROADCAST_ANNOUNCE_MESSAGE_MULTIPLEXOR == controlByte));

	if (isOpening)
	{
		if (Entry *entry = find_or_create_entry(source, destination, parameterGroupNumber, BusTrafficNames::NO_COMMAND, transfer))
		{
			std::uint32_t size = static_cast<std::uint32_t>(frame.data[1]) | (static_cast<std::uint32_t>(frame.data[2]) << 8);
			if (isExtended)
			{
				size |= (static_cast<std::uint32_t>(frame.data[3]) << 16) | (static_cast<std::uint32_t>(frame.data[4]) << 24);
			}
			sessions[make_session_key(source, destination, transfer)] = { parameterGroupNumber, BusTrafficNames::NO_COMMAND, ++openedTransfers, false, entry->row.size, entry->row.lastSeenTimestamp_ms };
			entry->row.messageCount++;
			entry->row.size = size;
			entry->row.lastSeenTimestamp_ms = timestamp_ms;
		}
	}
	else if (isExtended && (isobus::ExtendedTransportProtocolManager::DATA_PACKET_OFFSET_MULTIPLXOR == controlByte))
	{
		const auto session = sessions.find(make_session_key(source, destination, transfer));
		const bool isFirstBlock = (0 == frame.data[2]) && (0 == frame.data[3]) && (0 == frame.data[4]);

		if ((sessions.end() != session) && !isFirstBlock)
		{
			session->second.isCommandSettled = true;
		}
	}
	else if (isobus::TransportProtocolManager::CONNECTION_ABORT_MULTIPLEXOR == controlByte)
	{
		// Either end can abort, so the transfer may be the one in the other direction
		const auto forward = sessions.find(make_session_key(source, destination, transfer));
		const auto backward = sessions.find(make_session_key(destination, source, transfer));
		const bool isForwardKnown = (sessions.end() != forward) && (parameterGroupNumber == forward->second.parameterGroupNumber);
		const bool isBackwardKnown = (sessions.end() != backward) && (parameterGroupNumber == backward->second.parameterGroupNumber);
		const std::uint8_t roleOfSender = frame.data[2] & ROLE_OF_SENDER_MASK;
		bool isBackward = (ROLE_OF_SENDER_RECEIVER == roleOfSender);

		if (isExtended || ((ROLE_OF_SENDER_ORIGINATOR != roleOfSender) && (ROLE_OF_SENDER_RECEIVER != roleOfSender)))
		{
			// Older devices and the extended protocol don't say which end they are, so then it is the newest transfer
			isBackward = isBackwardKnown && (!isForwardKnown || (backward->second.openedNumber > forward->second.openedNumber));
		}

		std::uint32_t command = BusTrafficNames::NO_COMMAND;

		if (isBackward ? isBackwardKnown : isForwardKnown)
		{
			Session &session = (isBackward ? backward : forward)->second;
			session.isCommandSettled = true;
			command = session.command;
		}

		Entry *entry = isBackward
		  ? find_or_create_entry(destination, source, parameterGroupNumber, command, transfer)
		  : find_or_create_entry(source, destination, parameterGroupNumber, command, transfer);

		if (nullptr != entry)
		{
			entry->row.abortCount++;
			entry->row.lastSeenTimestamp_ms = timestamp_ms;
		}
	}
}

void BusTraffic::handle_data_packet(const isobus::CANMessageFrame &frame, std::uint8_t source, std::uint8_t destination, Transfer transfer)
{
	if (2 > frame.dataLength)
	{
		return;
	}

	const auto session = sessions.find(make_session_key(source, destination, transfer));

	if ((sessions.end() == session) || session->second.isCommandSettled)
	{
		return;
	}
	session->second.isCommandSettled = true;

	// Sequence numbers start again within an extended transfer, so only the first packet seen can be the one with the command
	if (1 != frame.data[0])
	{
		return;
	}

	const std::uint32_t parameterGroupNumber = session->second.parameterGroupNumber;
	const std::uint32_t command = BusTrafficNames::get_command(parameterGroupNumber, { frame.data + 1, static_cast<std::size_t>(frame.dataLength - 1) });

	if (BusTrafficNames::NO_COMMAND == command)
	{
		return;
	}
	session->second.command = command;

	const auto unnamed = entries.find(make_key(source, destination, parameterGroupNumber, BusTrafficNames::NO_COMMAND, transfer));
	const Row opening = unnamed->second.row;
	unnamed->second.row.messageCount--;
	unnamed->second.row.size = session->second.previousSize;
	unnamed->second.row.lastSeenTimestamp_ms = session->second.previousLastSeenTimestamp_ms;
	unnamed->second.countAtLastRead = std::min(unnamed->second.countAtLastRead, unnamed->second.row.messageCount);
	if ((0 == unnamed->second.row.messageCount) && (0 == unnamed->second.row.abortCount))
	{
		entries.erase(unnamed);
	}

	if (Entry *entry = find_or_create_entry(source, destination, parameterGroupNumber, command, transfer))
	{
		entry->row.messageCount++;
		entry->row.size = opening.size;
		entry->row.lastSeenTimestamp_ms = opening.lastSeenTimestamp_ms;
	}
}

std::uint64_t BusTraffic::make_key(std::uint8_t source, std::uint8_t destination, std::uint32_t parameterGroupNumber, std::uint32_t command, Transfer transfer)
{
	// A PGN is 18 bits and a command 24, so they fit below the rest
	return (static_cast<std::uint64_t>(source) << 52) |
	  (static_cast<std::uint64_t>(destination) << 44) |
	  (static_cast<std::uint64_t>(transfer) << 42) |
	  (static_cast<std::uint64_t>(parameterGroupNumber) << 24) |
	  command;
}

std::uint32_t BusTraffic::make_session_key(std::uint8_t source, std::uint8_t destination, Transfer transfer)
{
	return (static_cast<std::uint32_t>(transfer) << 16) |
	  (static_cast<std::uint32_t>(source) << 8) |
	  destination;
}

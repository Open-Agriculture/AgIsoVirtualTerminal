//================================================================================================
/// @file BusTraffic.hpp
///
/// @brief Declares a count of the messages on the bus by source, destination, PGN and command.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef BUS_TRAFFIC_HPP
#define BUS_TRAFFIC_HPP

#include "BusTrafficNames.hpp"

#include "isobus/isobus/can_message_frame.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <vector>

/// @brief Counts the messages on the bus from its raw frames, and the transfers that failed
/// @details Frames are added on the CAN stack's thread and read on another one.
class BusTraffic
{
public:
	/// @brief How a message was sent
	enum class Transfer
	{
		None, ///< In a single frame, or as an NMEA 2000 fast packet
		TransportProtocol,
		ExtendedTransportProtocol
	};

	/// @brief The messages of one PGN and command from one device to another, sent the same way
	struct Row
	{
		std::uint8_t source;
		std::uint8_t destination; ///< 0xFF is all devices
		std::uint32_t parameterGroupNumber;
		std::uint32_t command; ///< From BusTrafficNames::get_command()
		std::uint32_t messageCount;
		float messagesPerSecond; ///< Since the previous get_rows()
		std::uint32_t size; ///< Bytes in the last message
		Transfer transfer;
		std::uint32_t abortCount;
		std::uint32_t lastSeenTimestamp_ms;
	};

	static constexpr std::size_t MAXIMUM_ROWS = 2000;

	/// @brief Turns the counting on or off. It is off at first.
	/// @param[in] shouldCount True to count, from zero
	void set_enabled(bool shouldCount);

	/// @brief Counts a frame, if counting is on
	/// @param[in] frame A received or transmitted frame
	/// @param[in] timestamp_ms When the frame was seen
	void add_frame(const isobus::CANMessageFrame &frame, std::uint32_t timestamp_ms);

	/// @brief Returns the counts, with the rates since the previous call
	/// @param[in] timestamp_ms The current time
	/// @returns One row per source, destination, PGN, command and kind of transfer
	std::vector<Row> get_rows(std::uint32_t timestamp_ms);

	/// @brief Returns how many frames were not counted because there were MAXIMUM_ROWS rows already
	/// @returns The number of frames
	std::uint32_t get_number_of_frames_not_shown() const;

	/// @brief Removes all rows
	void clear();

private:
	/// @brief A row, and what is needed to update it
	struct Entry
	{
		Row row;
		std::uint32_t countAtLastRead;
	};

	/// @brief The last transfer from one device to another
	struct Session
	{
		std::uint32_t parameterGroupNumber;
		std::uint32_t command;
		std::uint32_t openedNumber; ///< Orders the transfers, as two can open in the same millisecond
		bool isCommandSettled; ///< True once a data packet or a later block of it has been seen or it was aborted, as only its first packet has the command
		std::uint32_t previousSize; ///< What its row showed before it, to put back when it moves to the row of its command
		std::uint32_t previousLastSeenTimestamp_ms; ///< See previousSize
	};

	/// @brief Returns the entry of a row, creating it if needed
	/// @returns The entry, or nullptr if it is new and there are MAXIMUM_ROWS rows already
	Entry *find_or_create_entry(std::uint8_t source, std::uint8_t destination, std::uint32_t parameterGroupNumber, std::uint32_t command, Transfer transfer);

	/// @brief Counts a message that was not sent with a transport protocol
	void count_message(std::uint8_t source, std::uint8_t destination, std::uint32_t parameterGroupNumber, std::uint32_t command, std::uint32_t size, std::uint32_t timestamp_ms);

	/// @brief Handles the opening, a later block or the abort of a transfer
	void handle_connection_management(const isobus::CANMessageFrame &frame, std::uint8_t source, std::uint8_t destination, Transfer transfer, std::uint32_t timestamp_ms);

	/// @brief Moves a transfer to the row of its command, which is in its first data packet
	void handle_data_packet(const isobus::CANMessageFrame &frame, std::uint8_t source, std::uint8_t destination, Transfer transfer);

	/// @brief Returns the map key of a row
	static std::uint64_t make_key(std::uint8_t source, std::uint8_t destination, std::uint32_t parameterGroupNumber, std::uint32_t command, Transfer transfer);

	/// @brief Returns the map key of a session
	static std::uint32_t make_session_key(std::uint8_t source, std::uint8_t destination, Transfer transfer);

	static constexpr std::uint8_t FIRST_BROADCAST_PDU_FORMAT = 240;

	std::map<std::uint64_t, Entry> entries;
	std::map<std::uint32_t, Session> sessions;
	mutable std::mutex mutex;
	std::atomic<bool> enabled{ false };
	std::uint32_t framesNotShown = 0;
	std::uint32_t openedTransfers = 0;
	std::uint32_t lastReadTimestamp_ms = 0;
	bool hasBeenRead = false;
};

#endif // BUS_TRAFFIC_HPP

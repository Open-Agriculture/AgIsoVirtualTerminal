//================================================================================================
/// @file AuxiliaryPressDetector.hpp
///
/// @brief Declares the detection of the control that the operator presses in learn mode.
/// @author Gunics Balázs
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef AUXILIARY_PRESS_DETECTOR_HPP
#define AUXILIARY_PRESS_DETECTOR_HPP

#include "isobus/isobus/isobus_virtual_terminal_server.hpp"

#include <cstdint>

/// @brief Tells from the statuses of one auxiliary input when the operator presses or moves it
/// @details Letting go of the control is not a press, and a lever or encoder counts once until it is at rest again.
class AuxiliaryPressDetector
{
public:
	using Status = isobus::VirtualTerminalServer::AuxiliaryInputStatus;
	using FunctionType = isobus::AuxiliaryFunctionType2::FunctionType;

	/// @brief Which way a control was pressed or moved
	enum class Direction : std::uint8_t
	{
		None, ///< The control has only one way
		Forward, ///< Also up, or an encoder that counts up
		Backward, ///< Also down, or an encoder that counts down
		Right,
		Left
	};

	/// @brief Takes the input's latest status
	/// @param[in] status The status
	/// @param[in] type The function type of the input
	/// @param[in] timestamp_ms When the status arrived
	/// @returns True if the operator just pressed or moved the control
	bool update(const Status &status, FunctionType type, std::uint32_t timestamp_ms);

	/// @brief Returns which way the last press went
	/// @returns The direction
	Direction get_direction() const;

	static constexpr std::uint32_t REST_TIME_MS = 1000; ///< A control that did not move for this long is at rest

private:
	/// @brief One axis of a lever that stays where it is left
	struct Axis
	{
		void start(std::uint16_t value);
		bool follow(std::uint16_t value);
		bool is_pushed(std::uint16_t value) const;

		int startPosition = 0; ///< Where learn mode found the lever
		int restPosition = 0; ///< Where the lever was last at rest
		int lastPosition = 0;
	};

	// Analogue values run up to 0xFAFF (ISO 11783-6 J.7.9)
	static constexpr int ANALOGUE_MAXIMUM = 0xFAFF;
	static constexpr std::uint16_t LATCHED_FORWARD = 0xFB00;
	static constexpr std::uint16_t LATCHED_BACKWARD = 0xFB01;
	static constexpr int PUSH_DISTANCE = ANALOGUE_MAXIMUM / 10;
	static constexpr int STILL_DISTANCE = ANALOGUE_MAXIMUM / 50; ///< Less is noise
	static constexpr int SPRING_PUSH_DISTANCE = ANALOGUE_MAXIMUM / 5;
	static constexpr int SPRING_REST_DISTANCE = ANALOGUE_MAXIMUM * 3 / 20;

	bool update_count(const Status &status, std::uint16_t count, std::uint16_t lastCount) const;
	bool update_encoder(const Status &status, std::uint32_t timestamp_ms);
	bool update_spring_lever(const Status &status, int restPosition, bool hasSecondAxis);
	bool update_lever(const Status &status, bool hasSecondAxis, std::uint32_t timestamp_ms);

	static Direction get_lever_direction(int firstDistance, int secondDistance);
	static Direction get_switch_direction(FunctionType type, std::uint16_t value);
	static bool is_analogue_value(std::uint16_t value);
	static int get_position(std::uint16_t value);

	Axis firstAxis;
	Axis secondAxis;
	std::uint32_t lastMovement_ms = 0;
	std::uint16_t lastValue1 = 0;
	std::uint16_t lastValue2 = 0;
	Direction direction = Direction::None;
	bool hasValues = false;
	bool hasLeverPosition = false;
	bool isAtRest = false;
	bool wasActivated = false;
};

#endif // AUXILIARY_PRESS_DETECTOR_HPP

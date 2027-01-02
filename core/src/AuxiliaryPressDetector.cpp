/*******************************************************************************
** @file       AuxiliaryPressDetector.cpp
** @author     Gunics Balázs
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "AuxiliaryPressDetector.hpp"

#include <algorithm>
#include <cstdlib>

bool AuxiliaryPressDetector::update(const Status &status, FunctionType type, std::uint32_t timestamp_ms)
{
	// Units also flag releases and ADC noise as activation, so the values tell a press (ISO 11783-6 Table J.5)
	bool isPress = false;

	switch (type)
	{
		// Value 2 counts the presses
		case FunctionType::BooleanLatchingOnOff:
		case FunctionType::BooleanNonLatchingIncreaseValue:
		case FunctionType::DualBooleanBothLatching:
		case FunctionType::DualBooleanBothNonLatching:
		case FunctionType::DualBooleanLatchingUp:
		case FunctionType::DualBooleanLatchingDown:
		case FunctionType::QuadratureBooleanNonLatching:
		{
			isPress = update_count(status, status.value2, lastValue2);
			direction = isPress ? get_switch_direction(type, status.value1) : direction;
		}
		break;

		case FunctionType::BidirectionalEncoder:
		{
			isPress = update_encoder(status, timestamp_ms);
		}
		break;

		case FunctionType::AnalougeReturnTo50Percent:
		case FunctionType::CombinedAnalougeReturnTo50PercentWithDualBooleanLatching:
		{
			isPress = update_spring_lever(status, ANALOGUE_MAXIMUM / 2, false);
		}
		break;

		case FunctionType::QuadratureAnalougeReturnTo50Percent:
		{
			isPress = update_spring_lever(status, ANALOGUE_MAXIMUM / 2, true);
		}
		break;

		case FunctionType::AnalougeReturnTo0PercentIncreaseValue:
		{
			isPress = update_spring_lever(status, 0, false);
		}
		break;

		case FunctionType::Analouge:
		case FunctionType::CombinedAnalougeMaintainsPositionWithDualBooleanLatching:
		{
			isPress = update_lever(status, false, timestamp_ms);
		}
		break;

		case FunctionType::QuadratureAnalouge:
		{
			isPress = update_lever(status, true, timestamp_ms);
		}
		break;

		default:
		{
			isPress = status.isActivated && (!wasActivated);
			direction = Direction::None;
		}
		break;
	}
	wasActivated = status.isActivated;
	lastValue1 = status.value1;
	lastValue2 = status.value2;
	hasValues = true;
	return isPress;
}

AuxiliaryPressDetector::Direction AuxiliaryPressDetector::get_direction() const
{
	return direction;
}

void AuxiliaryPressDetector::Axis::start(std::uint16_t value)
{
	startPosition = get_position(value);
	restPosition = startPosition;
	lastPosition = startPosition;
}

bool AuxiliaryPressDetector::Axis::follow(std::uint16_t value)
{
	const int position = get_position(value);
	const bool isMoving = STILL_DISTANCE <= std::abs(position - lastPosition);

	if (isMoving)
	{
		lastPosition = position;
	}
	return isMoving;
}

bool AuxiliaryPressDetector::Axis::is_pushed(std::uint16_t value) const
{
	const int position = get_position(value);
	const int low = std::min(startPosition, restPosition);
	const int high = std::max(startPosition, restPosition);

	// Many units report a lever with a spring as one without, so the way back to the start is letting go
	return (position <= (low - PUSH_DISTANCE)) || (position >= (high + PUSH_DISTANCE));
}

bool AuxiliaryPressDetector::update_count(const Status &status, std::uint16_t count, std::uint16_t lastCount) const
{
	return status.isActivated && hasValues && (lastCount != count);
}

bool AuxiliaryPressDetector::update_encoder(const Status &status, std::uint32_t timestamp_ms)
{
	const bool isTurned = update_count(status, status.value1, lastValue1);
	const bool isPress = isTurned && (isAtRest || (REST_TIME_MS <= (timestamp_ms - lastMovement_ms)));

	if (isPress)
	{
		// The count rolls over, so the shorter way around tells the direction
		direction = (0 < static_cast<std::int16_t>(status.value1 - lastValue1)) ? Direction::Forward : Direction::Backward;
	}
	if ((!hasValues) || isTurned)
	{
		isAtRest = !hasValues;
		lastMovement_ms = timestamp_ms;
	}
	return isPress;
}

bool AuxiliaryPressDetector::update_spring_lever(const Status &status, int restPosition, bool hasSecondAxis)
{
	bool isPress = false;

	if (is_analogue_value(status.value1) && ((!hasSecondAxis) || is_analogue_value(status.value2)))
	{
		const int firstDistance = get_position(status.value1) - restPosition;
		const int secondDistance = hasSecondAxis ? (get_position(status.value2) - restPosition) : 0;
		const int distance = std::max(std::abs(firstDistance), std::abs(secondDistance));

		isPress = status.isActivated && isAtRest && (SPRING_PUSH_DISTANCE <= distance);
		direction = isPress ? get_lever_direction(firstDistance, secondDistance) : direction;
		isAtRest = (SPRING_REST_DISTANCE >= distance) || (isAtRest && (!isPress));
	}
	return isPress;
}

bool AuxiliaryPressDetector::update_lever(const Status &status, bool hasSecondAxis, std::uint32_t timestamp_ms)
{
	bool isPress = false;

	if (is_analogue_value(status.value1) && ((!hasSecondAxis) || is_analogue_value(status.value2)))
	{
		const std::uint16_t value2 = hasSecondAxis ? status.value2 : 0;

		if (!hasLeverPosition)
		{
			firstAxis.start(status.value1);
			secondAxis.start(value2);
			hasLeverPosition = true;
			isAtRest = true;
			lastMovement_ms = timestamp_ms;
		}
		else if (REST_TIME_MS <= (timestamp_ms - lastMovement_ms))
		{
			firstAxis.restPosition = firstAxis.lastPosition;
			secondAxis.restPosition = secondAxis.lastPosition;
			isAtRest = true;
		}

		const bool isFirstMoving = firstAxis.follow(status.value1);
		const bool isSecondMoving = secondAxis.follow(value2);

		if (isFirstMoving || isSecondMoving)
		{
			lastMovement_ms = timestamp_ms;
		}
		isPress = status.isActivated && isAtRest && (firstAxis.is_pushed(status.value1) || secondAxis.is_pushed(value2));
		direction = isPress ? get_lever_direction(get_position(status.value1) - firstAxis.restPosition, get_position(value2) - secondAxis.restPosition) : direction;
		isAtRest = isAtRest && (!isPress);
	}
	return isPress;
}

AuxiliaryPressDetector::Direction AuxiliaryPressDetector::get_lever_direction(int firstDistance, int secondDistance)
{
	// Table J.5: the first axis is forward and backward, the second one right and left
	auto retVal = (0 < firstDistance) ? Direction::Forward : Direction::Backward;

	if (std::abs(secondDistance) > std::abs(firstDistance))
	{
		retVal = (0 < secondDistance) ? Direction::Right : Direction::Left;
	}
	return retVal;
}

AuxiliaryPressDetector::Direction AuxiliaryPressDetector::get_switch_direction(FunctionType type, std::uint16_t value)
{
	// Two bits per way, pressed and held
	auto retVal = Direction::None;

	if ((FunctionType::BooleanLatchingOnOff == type) || (FunctionType::BooleanNonLatchingIncreaseValue == type))
	{
		// Only one way
	}
	else if (0 != (value & 0x03))
	{
		retVal = Direction::Forward;
	}
	else if (0 != (value & 0x0C))
	{
		retVal = Direction::Backward;
	}
	else if (0 != (value & 0x30))
	{
		retVal = Direction::Right;
	}
	else if (0 != (value & 0xC0))
	{
		retVal = Direction::Left;
	}
	return retVal;
}

bool AuxiliaryPressDetector::is_analogue_value(std::uint16_t value)
{
	return (ANALOGUE_MAXIMUM >= value) || (LATCHED_FORWARD == value) || (LATCHED_BACKWARD == value);
}

int AuxiliaryPressDetector::get_position(std::uint16_t value)
{
	// A lever latched at an end reports a code instead of its position
	const int position = (LATCHED_BACKWARD == value) ? 0 : static_cast<int>(value);
	return std::min(position, ANALOGUE_MAXIMUM);
}

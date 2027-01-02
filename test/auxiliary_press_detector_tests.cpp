/*******************************************************************************
** @file       auxiliary_press_detector_tests.cpp
** @author     Gunics Balázs
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "AuxiliaryPressDetector.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

class AuxiliaryPressDetectorTests : public testing::Test
{
protected:
	using Direction = AuxiliaryPressDetector::Direction;
	using FunctionType = AuxiliaryPressDetector::FunctionType;

	bool send(FunctionType type, std::uint16_t value1, std::uint16_t value2 = 0xFFFF, std::uint32_t elapsed_ms = 50)
	{
		AuxiliaryPressDetector::Status status;
		status.value1 = value1;
		status.value2 = value2;
		status.isActivated = true;
		time_ms += elapsed_ms;
		return detector.update(status, type, time_ms);
	}

	int count_presses(FunctionType type, const std::vector<std::uint16_t> &values)
	{
		int presses = 0;

		for (const auto value : values)
		{
			presses += send(type, value) ? 1 : 0;
		}
		return presses;
	}

	void hold(FunctionType type, std::uint16_t value1, std::uint16_t value2 = 0xFFFF)
	{
		for (int i = 0; i < 5; i++)
		{
			EXPECT_FALSE(send(type, value1, value2, AuxiliaryPressDetector::REST_TIME_MS));
		}
	}

	static constexpr std::uint16_t FULL = 0xFAFF;
	static constexpr std::uint16_t CENTRE = FULL / 2;

	AuxiliaryPressDetector detector;
	std::uint32_t time_ms = 0;
};

TEST_F(AuxiliaryPressDetectorTests, AButtonIsPressedOnceUntilItsCountChanges)
{
	const auto type = FunctionType::BooleanNonLatchingIncreaseValue;

	EXPECT_FALSE(send(type, 0, 7));
	EXPECT_TRUE(send(type, 1, 8));
	EXPECT_FALSE(send(type, 2, 8));
	EXPECT_FALSE(send(type, 0, 8));
	EXPECT_TRUE(send(type, 1, 9));
}

TEST_F(AuxiliaryPressDetectorTests, ReleasingAHeldSpringLeverIsNotAPress)
{
	const auto type = FunctionType::AnalougeReturnTo50Percent;

	EXPECT_EQ(1, count_presses(type, { CENTRE, 40000, 55000, FULL }));
	hold(type, FULL);
	EXPECT_EQ(0, count_presses(type, { 55000, 40000, CENTRE }));
	EXPECT_EQ(1, count_presses(type, { 20000, 5000, 0 }));
}

TEST_F(AuxiliaryPressDetectorTests, LatchingALeverAtItsEndIsNotASecondPress)
{
	const auto type = FunctionType::CombinedAnalougeReturnTo50PercentWithDualBooleanLatching;

	EXPECT_EQ(1, count_presses(type, { CENTRE, 50000, FULL, 0xFB00 }));
	hold(type, 0xFB00);
	EXPECT_EQ(0, count_presses(type, { 50000, CENTRE }));
	EXPECT_EQ(1, count_presses(type, { 0xFB01 }));
}

TEST_F(AuxiliaryPressDetectorTests, ReleasingAHeldLeverReportedWithoutASpringIsNotAPress)
{
	const auto type = FunctionType::Analouge;

	EXPECT_EQ(1, count_presses(type, { 0, 10000, 30000, FULL }));
	hold(type, FULL);
	EXPECT_EQ(0, count_presses(type, { 40000, 20000, 0 }));
	hold(type, 0);
	EXPECT_EQ(1, count_presses(type, { 10000, 30000 }));
}

TEST_F(AuxiliaryPressDetectorTests, ALeverLeftAtAPositionCanBePushedFurther)
{
	const auto type = FunctionType::Analouge;

	EXPECT_EQ(1, count_presses(type, { 0, 20000 }));
	hold(type, 20000);
	EXPECT_EQ(1, count_presses(type, { 30000, 40000 }));
}

TEST_F(AuxiliaryPressDetectorTests, EitherAxisOfAQuadratureLeverIsAPress)
{
	const auto type = FunctionType::QuadratureAnalougeReturnTo50Percent;

	EXPECT_FALSE(send(type, CENTRE, CENTRE));
	EXPECT_TRUE(send(type, CENTRE, FULL));
	hold(type, CENTRE, FULL);
	EXPECT_FALSE(send(type, CENTRE, CENTRE));
	EXPECT_TRUE(send(type, 0, CENTRE));
}

TEST_F(AuxiliaryPressDetectorTests, NoiseOfALeverIsNotAPress)
{
	EXPECT_EQ(0, count_presses(FunctionType::Analouge, { 30000, 30900, 29500, 30400, 30000 }));
}

TEST_F(AuxiliaryPressDetectorTests, TurningAnEncoderIsOnePressUntilItRests)
{
	const auto type = FunctionType::BidirectionalEncoder;

	EXPECT_EQ(1, count_presses(type, { 5, 6, 7, 8, 7 }));
	hold(type, 7);
	EXPECT_EQ(1, count_presses(type, { 8, 9 }));
}

TEST_F(AuxiliaryPressDetectorTests, ALeverTellsWhichWayItWasMoved)
{
	const auto type = FunctionType::QuadratureAnalougeReturnTo50Percent;

	EXPECT_FALSE(send(type, CENTRE, CENTRE));
	EXPECT_TRUE(send(type, FULL, CENTRE));
	EXPECT_EQ(Direction::Forward, detector.get_direction());
	EXPECT_FALSE(send(type, CENTRE, CENTRE));
	EXPECT_EQ(Direction::Forward, detector.get_direction());
	EXPECT_TRUE(send(type, 0, CENTRE));
	EXPECT_EQ(Direction::Backward, detector.get_direction());
	EXPECT_FALSE(send(type, CENTRE, CENTRE));
	EXPECT_TRUE(send(type, CENTRE, FULL));
	EXPECT_EQ(Direction::Right, detector.get_direction());
	EXPECT_FALSE(send(type, CENTRE, CENTRE));
	EXPECT_TRUE(send(type, CENTRE, 0));
	EXPECT_EQ(Direction::Left, detector.get_direction());
}

TEST_F(AuxiliaryPressDetectorTests, ASwitchTellsWhichWayItWasPressed)
{
	const auto type = FunctionType::DualBooleanBothNonLatching;

	EXPECT_FALSE(send(type, 0, 0));
	EXPECT_TRUE(send(type, 1, 1));
	EXPECT_EQ(Direction::Forward, detector.get_direction());
	EXPECT_FALSE(send(type, 0, 1));
	EXPECT_TRUE(send(type, 4, 2));
	EXPECT_EQ(Direction::Backward, detector.get_direction());
}

TEST_F(AuxiliaryPressDetectorTests, AnEncoderTellsItsDirectionAcrossTheRollover)
{
	const auto type = FunctionType::BidirectionalEncoder;

	EXPECT_EQ(1, count_presses(type, { 0xFFFF, 0 }));
	EXPECT_EQ(Direction::Forward, detector.get_direction());
	hold(type, 0);
	EXPECT_EQ(1, count_presses(type, { 0xFFFF }));
	EXPECT_EQ(Direction::Backward, detector.get_direction());
}

TEST_F(AuxiliaryPressDetectorTests, TheFirstStatusOfADeflectedLeverIsNotAPress)
{
	const auto type = FunctionType::AnalougeReturnTo0PercentIncreaseValue;

	EXPECT_EQ(0, count_presses(type, { FULL, 30000, 0 }));
	EXPECT_EQ(1, count_presses(type, { 30000 }));
}

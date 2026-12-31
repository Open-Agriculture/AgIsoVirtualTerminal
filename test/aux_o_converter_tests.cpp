/*******************************************************************************
** @file       aux_o_converter_tests.cpp
** @author     Gunics Balázs
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "AuxOConverter.hpp"

#include <gtest/gtest.h>

TEST(AuxOButtonTests, CountsAPressOnce)
{
	AuxOButton button;
	button.on_status(0);
	button.on_status(1);
	button.on_status(2);
	button.on_status(2);

	EXPECT_EQ(2, button.get_state());
	EXPECT_EQ(1, button.get_transitions());

	button.on_status(0);
	EXPECT_EQ(0, button.get_state());
	EXPECT_EQ(1, button.get_transitions());
}

TEST(AuxOButtonTests, IgnoresAButtonThatIsHeldAtTheStart)
{
	AuxOButton button;
	button.on_status(2);
	EXPECT_EQ(0, button.get_state());

	button.on_status(0);
	button.on_status(1);
	EXPECT_EQ(1, button.get_state());
}

TEST(AuxOButtonTests, LetsGoWhenTheUnitIsSilent)
{
	AuxOButton button;
	button.on_status(0);
	button.on_status(1);
	button.update(AuxOButton::TIMEOUT_MS - 1);
	EXPECT_EQ(1, button.get_state());

	button.update(1);
	EXPECT_EQ(0, button.get_state());
	EXPECT_TRUE(button.get_is_silent());

	// Still held when the unit is back
	button.on_status(2);
	EXPECT_EQ(0, button.get_state());
}

TEST(AuxOButtonTests, TakesAnUnknownStatusAsOff)
{
	AuxOButton button;
	button.on_status(0);
	button.on_status(0xFF);

	EXPECT_EQ(0, button.get_state());
}

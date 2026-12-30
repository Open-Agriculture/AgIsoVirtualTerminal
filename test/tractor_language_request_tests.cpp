/*******************************************************************************
** @file       tractor_language_request_tests.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "TractorLanguageRequest.hpp"

#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/hardware_integration/virtual_can_plugin.hpp"
#include "isobus/isobus/can_internal_control_function.hpp"
#include "isobus/isobus/can_network_manager.hpp"
#include "isobus/utility/chrono_time_source.hpp"
#include "isobus/utility/system_timing.hpp"
#include "isobus/utility/time_source.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <thread>
#include <utility>
#include <vector>

using Language = isobus::LanguageCommandInterface;
using Data = std::array<std::uint8_t, 8>;

constexpr std::uint8_t VT_ADDRESS = 0x26;
constexpr std::uint8_t TRACTOR_ADDRESS = 0x1C;
constexpr std::uint8_t OTHER_ADDRESS = 0x1D;
constexpr std::uint8_t NULL_ADDRESS = 0xFE;
constexpr std::uint8_t TRACTOR_ECU_FUNCTION_CODE = 134;
constexpr std::uint8_t AGRICULTURE_INDUSTRY_GROUP = 2;

// Real time plus a jump the test can make, so the 2 s between requests passes at once and the CAN threads keep running.
class SkippingClock : public isobus::TimeSource
{
public:
	std::uint32_t get_current_time_ms() const override
	{
		return realTime.get_current_time_ms() + static_cast<std::uint32_t>(skipped_ms);
	}

	std::uint64_t get_current_time_us() const override
	{
		return realTime.get_current_time_us() + (skipped_ms * 1000);
	}

	void skip_ms(std::uint32_t milliseconds)
	{
		skipped_ms += milliseconds;
	}

private:
	std::atomic<std::uint64_t> skipped_ms{ 0 }; ///< The CAN threads read it
	isobus::ChronoTimeSource realTime;
};

class TractorLanguageRequestTests : public ::testing::Test
{
protected:
	void SetUp() override
	{
		isobus::SystemTiming::override_time_source(&clock);
		isobus::CANHardwareInterface::set_number_of_can_channels(1);
		isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, std::make_shared<isobus::VirtualCANPlugin>());
		ASSERT_TRUE(isobus::CANHardwareInterface::start());
		bus.open();

		ASSERT_TRUE(wait_for([this] { return vtControlFunction->get_address_valid(); }));
		vtLanguage.set_language_code("en");
		vtLanguage.set_country_code("US");
	}

	void TearDown() override
	{
		release_claimed_addresses();
		isobus::CANHardwareInterface::stop();
		isobus::SystemTiming::override_time_source(nullptr);
		isobus::CANNetworkManager::CANNetwork.deactivate_control_function(vtControlFunction);
	}

	static bool wait_for(const std::function<bool()> &condition)
	{
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		bool reached = condition();

		while (!reached && (std::chrono::steady_clock::now() < deadline))
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			reached = condition();
		}
		return reached;
	}

	// A NAME of its own for each test, so that no earlier claim of the same device is mistaken for it
	isobus::NAME tractor_name(std::uint8_t functionInstance) const
	{
		isobus::NAME name(0);

		name.set_industry_group(AGRICULTURE_INDUSTRY_GROUP);
		name.set_function_code(TRACTOR_ECU_FUNCTION_CODE);
		name.set_function_instance(functionInstance);
		name.set_manufacturer_code(69);
		name.set_identity_number(identityNumber);
		return name;
	}

	void send(std::uint32_t identifier, const Data &data)
	{
		isobus::CANMessageFrame frame = {};

		frame.identifier = identifier;
		frame.isExtendedFrame = true;
		frame.dataLength = 8;
		std::copy(data.begin(), data.end(), frame.data);
		bus.write_frame(frame);
	}

	void send_address_claim(const isobus::NAME &name, std::uint8_t address)
	{
		Data data = {};

		for (std::size_t i = 0; i < data.size(); i++)
		{
			data[i] = static_cast<std::uint8_t>(name.get_full_name() >> (8 * i));
		}
		send(0x18EEFF00U | address, data);
	}

	bool claim(const isobus::NAME &name, std::uint8_t address)
	{
		send_address_claim(name, address);
		claimed.emplace_back(name, address);
		return wait_for([address] { return nullptr != isobus::CANNetworkManager::CANNetwork.get_control_function(0, address); });
	}

	// A partner of a later test would otherwise take over a tractor ECU that is still known from this one
	void release_claimed_addresses()
	{
		for (const auto &device : claimed)
		{
			send_address_claim(device.first, NULL_ADDRESS);
			wait_for([&device] { return nullptr == isobus::CANNetworkManager::CANNetwork.get_control_function(0, device.second); });
		}
	}

	void send_language_command(std::uint8_t address, const Data &data)
	{
		send(0x18FE0F00U | address, data);
	}

	bool update()
	{
		const bool copied = request.update(vtLanguage);

		answered = answered || copied;
		return copied;
	}

	// Returns the number of requests for the language command that the VT sent to the tractor ECU since the last call
	std::size_t count_requests()
	{
		constexpr std::uint32_t REQUEST_PDU_FORMAT = 0xEA;
		const Data languageCommandPgn = { 0x0F, 0xFE, 0x00 };
		std::size_t requests = 0;
		isobus::CANMessageFrame frame = {};

		while (bus.read_frame(frame, 50))
		{
			if ((REQUEST_PDU_FORMAT == ((frame.identifier >> 16) & 0xFF)) && (TRACTOR_ADDRESS == ((frame.identifier >> 8) & 0xFF)) && (VT_ADDRESS == (frame.identifier & 0xFF)) && std::equal(languageCommandPgn.begin(), languageCommandPgn.begin() + 3, frame.data))
			{
				requests++;
			}
		}
		return requests;
	}

	// Jumps the time ahead and lets the request ask again
	std::size_t count_requests_after(std::uint32_t skippedMilliseconds)
	{
		clock.skip_ms(skippedMilliseconds);
		update();
		return count_requests();
	}

	void give_the_vt_its_own_units()
	{
		vtLanguage.set_commanded_time_format(Language::TimeFormats::TwentyFourHour);
		vtLanguage.set_commanded_decimal_symbol(Language::DecimalSymbols::Comma);
		vtLanguage.set_commanded_date_format(Language::DateFormats::yyyymmdd);
		vtLanguage.set_commanded_mass_units(Language::MassUnits::US);
		vtLanguage.set_commanded_volume_units(Language::VolumeUnits::Imperial);
		vtLanguage.set_commanded_area_units(Language::AreaUnits::ImperialUS);
		vtLanguage.set_commanded_distance_units(Language::DistanceUnits::ImperialUS);
		vtLanguage.set_commanded_generic_units(Language::UnitSystem::US);
		vtLanguage.set_commanded_force_units(Language::ForceUnits::ImperialUS);
		vtLanguage.set_commanded_pressure_units(Language::PressureUnits::ImperialUS);
		vtLanguage.set_commanded_temperature_units(Language::TemperatureUnits::ImperialUS);
	}

	void expect_the_vts_own_units()
	{
		EXPECT_EQ(Language::TimeFormats::TwentyFourHour, vtLanguage.get_commanded_time_format());
		EXPECT_EQ(Language::DecimalSymbols::Comma, vtLanguage.get_commanded_decimal_symbol());
		EXPECT_EQ(Language::DateFormats::yyyymmdd, vtLanguage.get_commanded_date_format());
		EXPECT_EQ(Language::MassUnits::US, vtLanguage.get_commanded_mass_units());
		EXPECT_EQ(Language::VolumeUnits::Imperial, vtLanguage.get_commanded_volume_units());
		EXPECT_EQ(Language::AreaUnits::ImperialUS, vtLanguage.get_commanded_area_units());
		EXPECT_EQ(Language::DistanceUnits::ImperialUS, vtLanguage.get_commanded_distance_units());
		EXPECT_EQ(Language::UnitSystem::US, vtLanguage.get_commanded_generic_units());
		EXPECT_EQ(Language::ForceUnits::ImperialUS, vtLanguage.get_commanded_force_units());
		EXPECT_EQ(Language::PressureUnits::ImperialUS, vtLanguage.get_commanded_pressure_units());
		EXPECT_EQ(Language::TemperatureUnits::ImperialUS, vtLanguage.get_commanded_temperature_units());
	}

	// Waits until the tractor ECU's answer has gone through the stack
	bool update_until_copied()
	{
		return wait_for([this] { return update(); });
	}

	SkippingClock clock;
	std::uint32_t identityNumber = std::random_device{}() & 0x1FFFFF;
	std::shared_ptr<isobus::InternalControlFunction> vtControlFunction = isobus::CANNetworkManager::CANNetwork.create_internal_control_function(isobus::NAME(0x8000000000000000ULL | identityNumber), 0, VT_ADDRESS);
	Language vtLanguage{ vtControlFunction };
	TractorLanguageRequest request{ vtControlFunction };
	isobus::VirtualCANPlugin bus;
	std::vector<std::pair<isobus::NAME, std::uint8_t>> claimed; ///< The devices the test made claim an address
	bool answered = false; ///< An update() copied the tractor ECU's language
};

TEST_F(TractorLanguageRequestTests, NothingIsAskedBeforeTheTractorEcuHasAnAddress)
{
	EXPECT_FALSE(update());
	EXPECT_EQ(0U, count_requests_after(5000));

	ASSERT_TRUE(claim(tractor_name(0), TRACTOR_ADDRESS));

	EXPECT_TRUE(wait_for([this] {
		update();
		return 0 < count_requests();
	}));
}

TEST_F(TractorLanguageRequestTests, TheRequestIsRepeatedEvery2Seconds)
{
	ASSERT_TRUE(claim(tractor_name(0), TRACTOR_ADDRESS));
	ASSERT_TRUE(wait_for([this] {
		update();
		return 0 < count_requests();
	}));

	EXPECT_EQ(0U, count_requests_after(1000));
	clock.skip_ms(1100);
	update();
	EXPECT_TRUE(wait_for([this] { return 1 == count_requests(); }));
}

TEST_F(TractorLanguageRequestTests, AtMostThreeRequestsAreSentWithoutAnAnswer)
{
	std::size_t requests = 0;

	ASSERT_TRUE(claim(tractor_name(0), TRACTOR_ADDRESS));
	ASSERT_TRUE(wait_for([this, &requests] {
		update();
		requests += count_requests();
		return 0 < requests;
	}));

	for (int i = 0; i < 5; i++)
	{
		requests += count_requests_after(2100);
	}

	EXPECT_EQ(3U, requests);
	EXPECT_FALSE(answered);
}

TEST_F(TractorLanguageRequestTests, TheAnswerOfTheTractorEcuIsCopiedToTheVtLanguage)
{
	// de, 24 hour, comma, ddmmyyyy; mass imperial, volume US, area, distance imperial/US; generic US, force, pressure, temperature imperial/US; AT
	const Data answer = { 'd', 'e', 0x0F, 0x00, 0x59, 0x56, 'A', 'T' };

	ASSERT_TRUE(claim(tractor_name(0), TRACTOR_ADDRESS));
	send_language_command(TRACTOR_ADDRESS, answer);

	ASSERT_TRUE(update_until_copied());
	EXPECT_EQ("de", vtLanguage.get_language_code());
	EXPECT_EQ("AT", vtLanguage.get_country_code());
	EXPECT_EQ(Language::TimeFormats::TwentyFourHour, vtLanguage.get_commanded_time_format());
	EXPECT_EQ(Language::DecimalSymbols::Comma, vtLanguage.get_commanded_decimal_symbol());
	EXPECT_EQ(Language::DateFormats::ddmmyyyy, vtLanguage.get_commanded_date_format());
	EXPECT_EQ(Language::MassUnits::Imperial, vtLanguage.get_commanded_mass_units());
	EXPECT_EQ(Language::VolumeUnits::US, vtLanguage.get_commanded_volume_units());
	EXPECT_EQ(Language::AreaUnits::ImperialUS, vtLanguage.get_commanded_area_units());
	EXPECT_EQ(Language::DistanceUnits::ImperialUS, vtLanguage.get_commanded_distance_units());
	EXPECT_EQ(Language::UnitSystem::US, vtLanguage.get_commanded_generic_units());
	EXPECT_EQ(Language::ForceUnits::ImperialUS, vtLanguage.get_commanded_force_units());
	EXPECT_EQ(Language::PressureUnits::ImperialUS, vtLanguage.get_commanded_pressure_units());
	EXPECT_EQ(Language::TemperatureUnits::ImperialUS, vtLanguage.get_commanded_temperature_units());
}

TEST_F(TractorLanguageRequestTests, UnitsTheTractorEcuTakesNoActionOnKeepTheVtsValues)
{
	const Data answer = { 'd', 'e', 0xFF, 0xFF, 0xFF, 0xFF, 'D', 'E' };

	give_the_vt_its_own_units();
	ASSERT_TRUE(claim(tractor_name(0), TRACTOR_ADDRESS));
	send_language_command(TRACTOR_ADDRESS, answer);

	ASSERT_TRUE(update_until_copied());
	EXPECT_EQ("de", vtLanguage.get_language_code());
	EXPECT_EQ("DE", vtLanguage.get_country_code());
	expect_the_vts_own_units();
}

TEST_F(TractorLanguageRequestTests, ReservedUnitsKeepTheVtsValues)
{
	// Reserved (2) in the 2 bit fields that have a reserved value, "no action" in the others, and a reserved date format
	const Data answer = { 'd', 'e', 0xAF, 0x06, 0xAF, 0xAB, 'D', 'E' };

	give_the_vt_its_own_units();
	ASSERT_TRUE(claim(tractor_name(0), TRACTOR_ADDRESS));
	send_language_command(TRACTOR_ADDRESS, answer);

	ASSERT_TRUE(update_until_copied());
	expect_the_vts_own_units();
}

TEST_F(TractorLanguageRequestTests, TheLettersOfTheAnswerAreNormalized)
{
	const Data answer = { 'D', 'E', 0xFF, 0xFF, 0xFF, 0xFF, 'a', 't' };

	ASSERT_TRUE(claim(tractor_name(0), TRACTOR_ADDRESS));
	send_language_command(TRACTOR_ADDRESS, answer);

	ASSERT_TRUE(update_until_copied());
	EXPECT_EQ("de", vtLanguage.get_language_code());
	EXPECT_EQ("AT", vtLanguage.get_country_code());
}

TEST_F(TractorLanguageRequestTests, AnAnswerWithoutACountryLeavesTheCountryEmpty)
{
	const Data answer = { 'd', 'e', 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

	ASSERT_TRUE(claim(tractor_name(0), TRACTOR_ADDRESS));
	send_language_command(TRACTOR_ADDRESS, answer);

	ASSERT_TRUE(update_until_copied());
	EXPECT_EQ("de", vtLanguage.get_language_code());
	EXPECT_EQ("", vtLanguage.get_country_code());
}

TEST_F(TractorLanguageRequestTests, ACountryThatIsNotTwoLettersIsLeftEmpty)
{
	const Data answer = { 'd', 'e', 0xFF, 0xFF, 0xFF, 0xFF, '1', '2' };

	ASSERT_TRUE(claim(tractor_name(0), TRACTOR_ADDRESS));
	send_language_command(TRACTOR_ADDRESS, answer);

	ASSERT_TRUE(update_until_copied());
	EXPECT_EQ("de", vtLanguage.get_language_code());
	EXPECT_EQ("", vtLanguage.get_country_code());
}

TEST_F(TractorLanguageRequestTests, AnAnswerThatIsNotALanguageIsNotCopied)
{
	const Data answer = { '1', 'x', 0xFF, 0xFF, 0xFF, 0xFF, 'D', 'E' };

	ASSERT_TRUE(claim(tractor_name(0), TRACTOR_ADDRESS));
	send_language_command(TRACTOR_ADDRESS, answer);

	EXPECT_FALSE(update_until_copied());
	EXPECT_EQ("en", vtLanguage.get_language_code());
	EXPECT_EQ("US", vtLanguage.get_country_code());
}

TEST_F(TractorLanguageRequestTests, ALanguageCommandFromAnotherDeviceIsIgnored)
{
	const Data answer = { 'f', 'r', 0xFF, 0xFF, 0xFF, 0xFF, 'F', 'R' };

	// The second tractor ECU has function instance 1, the other device is not a tractor ECU, and the product level sensor
	// of a seeder has the tractor ECU's function code in another device class
	isobus::NAME otherDevice = tractor_name(0);
	otherDevice.set_function_code(TRACTOR_ECU_FUNCTION_CODE + 1);
	isobus::NAME productLevelSensor = tractor_name(0);
	productLevelSensor.set_device_class(static_cast<std::uint8_t>(isobus::NAME::DeviceClass::PlanterSeeder));

	ASSERT_TRUE(claim(tractor_name(1), OTHER_ADDRESS));
	ASSERT_TRUE(claim(otherDevice, OTHER_ADDRESS + 1));
	ASSERT_TRUE(claim(productLevelSensor, OTHER_ADDRESS + 2));
	send_language_command(OTHER_ADDRESS, answer);
	send_language_command(OTHER_ADDRESS + 1, answer);
	send_language_command(OTHER_ADDRESS + 2, answer);
	ASSERT_TRUE(claim(tractor_name(0), TRACTOR_ADDRESS));

	// The tractor ECU is asked once its address is known, which is after the other three commands went through
	EXPECT_TRUE(wait_for([this] {
		update();
		return 0 < count_requests();
	}));
	EXPECT_FALSE(answered);
	EXPECT_EQ("en", vtLanguage.get_language_code());
	EXPECT_EQ("US", vtLanguage.get_country_code());
}

/*******************************************************************************
** @file       vt_core_tests.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "VTCore.hpp"

#include "isobus/isobus/can_network_manager.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <random>
#include <string>
#include <system_error>
#include <vector>

using Bytes = std::vector<std::uint8_t>;

const Bytes LABEL_7 = { 'M', 'y', 'P', 'o', 'o', 'l', '1' };
const isobus::NAME SERVER_NAME{ 0x8000000000000000ULL };

class FakeWindow : public VTCoreWindow
{
public:
	void request_update() override
	{
	}

	std::uint16_t abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>) override
	{
		return isobus::NULL_OBJECT_ID;
	}

	void identify_vt() override
	{
	}

	ScreenCaptureResult screen_capture(std::uint8_t, std::uint8_t) override
	{
		return { 0, 0 };
	}

	void object_pool_parse_finished(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>, bool) override
	{
	}

	void select_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>) override
	{
	}

	void stop_presenting_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>) override
	{
	}
};

// The core is only driven through its hooks here, so no CAN hardware is started.
// Each test gets a fresh folder, with a random name so two runs of the binary at once never share one.
class VTCoreTests : public ::testing::Test
{
protected:
	void TearDown() override
	{
		isobus::CANNetworkManager::CANNetwork.deactivate_control_function(serverControlFunction);
		std::error_code error;
		std::filesystem::remove_all(appData, error);
	}

	std::filesystem::path appData = std::filesystem::path(testing::TempDir()) / ("agisovt_tests_" + std::to_string(std::random_device{}()));
	FakeWindow window;
	std::shared_ptr<isobus::InternalControlFunction> serverControlFunction = isobus::CANNetworkManager::CANNetwork.create_internal_control_function(SERVER_NAME, 0);
	VTCore core{ serverControlFunction, window, appData };
	isobus::NAME clientNAME{ 0xA00082000F01ABCDULL };
};

TEST_F(VTCoreTests, ReportsTheVersionInItsSettings)
{
	core.get_settings().version = isobus::VirtualTerminalBase::VTVersion::Version6;

	EXPECT_EQ(isobus::VirtualTerminalBase::VTVersion::Version6, core.get_version());
}

TEST_F(VTCoreTests, ReportsTheDataMaskSizeInItsSettings)
{
	core.get_settings().dataMaskSize = 240;

	EXPECT_EQ(240, core.get_data_mask_area_size_x_pixels());
	EXPECT_EQ(240, core.get_data_mask_area_size_y_pixels());
}

TEST_F(VTCoreTests, StoresAndLoadsAVersionUnderIsoData)
{
	const Bytes pool = { 1, 2, 3 };

	ASSERT_TRUE(core.save_version(pool, LABEL_7, clientNAME));

	EXPECT_TRUE(std::filesystem::exists(appData / "iso_data" / "a00082000f01abcd"));
	const auto versions = core.get_versions(clientNAME);
	ASSERT_EQ(1U, versions.size());
	EXPECT_EQ(LABEL_7, Bytes(versions.front().begin(), versions.front().end()));
	EXPECT_EQ(pool, core.load_version(LABEL_7, clientNAME));
}

/*******************************************************************************
** @file       vt_core_tests.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "VTCore.hpp"

#include "VersionStorage.hpp"
#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/hardware_integration/virtual_can_plugin.hpp"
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
#include <filesystem>
#include <functional>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

using Bytes = std::vector<std::uint8_t>;
using WorkingSetPtr = std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>;

const Bytes LABEL_7 = { 'M', 'y', 'P', 'o', 'o', 'l', '1' };
const isobus::NAME SERVER_NAME{ 0x8000000000000000ULL };

// clang-format off
const Bytes TEST_POOL = {
	// Working Set 0: selectable, active mask 1000, no children, macros or languages
	0x00, 0x00, 0x00, 0x00, 0x01, 0xE8, 0x03, 0x00, 0x00, 0x00,
	// Data Mask 1000: no soft key mask, no children or macros
	0xE8, 0x03, 0x01, 0x00, 0xFF, 0xFF, 0x00, 0x00,
	// Alarm Mask 2000: high priority, highest acoustic signal, no soft key mask, children or macros
	0xD0, 0x07, 0x02, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00,
	// Alarm Mask 2001: high priority, medium acoustic signal
	0xD1, 0x07, 0x02, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x00, 0x00,
	// Alarm Mask 2002: high priority, highest acoustic signal
	0xD2, 0x07, 0x02, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00,
	// Soft Key Mask 3000: no keys or macros
	0xB8, 0x0B, 0x04, 0x00, 0x00, 0x00,
	// Button 4000: 40 by 40, key code 1, no children or macros
	0xA0, 0x0F, 0x06, 0x28, 0x00, 0x28, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
	// Button 4001: key code 2
	0xA1, 0x0F, 0x06, 0x28, 0x00, 0x28, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00
};

const Bytes INPUT_POOL = {
	// Working Set 0: selectable, active mask 1000
	0x00, 0x00, 0x00, 0x00, 0x01, 0xE8, 0x03, 0x00, 0x00, 0x00,
	// Data Mask 1000: Input List 5000 at 0,0 and Input List 5001 at 48,0
	0xE8, 0x03, 0x01, 0x00, 0xFF, 0xFF, 0x02, 0x00, 0x88, 0x13, 0x00, 0x00, 0x00, 0x00, 0x89, 0x13, 0x30, 0x00, 0x00, 0x00,
	// Input List 5000: 40 by 40, no variable or items, enabled
	0x88, 0x13, 0x0A, 0x28, 0x00, 0x28, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0x01, 0x00,
	// Input List 5001: 40 by 40, no variable, item Output String 6001, enabled
	0x89, 0x13, 0x0A, 0x28, 0x00, 0x28, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x01, 0x00, 0x71, 0x17,
	// Font Attributes 6000: black, 6x8
	0x70, 0x17, 0x17, 0x00, 0x00, 0x00, 0x00, 0x00,
	// Output String 6001: 40 by 16, "A"
	0x71, 0x17, 0x0B, 0x28, 0x00, 0x10, 0x00, 0x01, 0x70, 0x17, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x00, 0x41, 0x00
};
const Bytes NULL_ITEM_POOL = {
	// Working Set 0: selectable, active mask 1000
	0x00, 0x00, 0x00, 0x00, 0x01, 0xE8, 0x03, 0x00, 0x00, 0x00,
	// Data Mask 1000: Input List 5000 at 0,0
	0xE8, 0x03, 0x01, 0x00, 0xFF, 0xFF, 0x01, 0x00, 0x88, 0x13, 0x00, 0x00, 0x00, 0x00,
	// Input List 5000: 40 by 40, no variable, one NULL item, enabled
	0x88, 0x13, 0x0A, 0x28, 0x00, 0x28, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x01, 0x00, 0xFF, 0xFF
};
const Bytes FIRST_INPUT_POOL = {
	// Working Set 0: selectable, active mask 1000
	0x00, 0x00, 0x00, 0x00, 0x01, 0xE8, 0x03, 0x00, 0x00, 0x00,
	// Data Mask 1000: Object Pointer 7000, hidden Container 3001, Input List 5000, Container 3002
	0xE8, 0x03, 0x01, 0x00, 0xFF, 0xFF, 0x04, 0x00,
	0x58, 0x1B, 0x00, 0x00, 0x00, 0x00, 0xB9, 0x0B, 0x00, 0x00, 0x00, 0x00, 0x88, 0x13, 0x00, 0x00, 0x00, 0x00, 0xBA, 0x0B, 0x30, 0x00, 0x00, 0x00,
	// Object Pointer 7000: Container 3000
	0x58, 0x1B, 0x1B, 0xB8, 0x0B,
	// Container 3000: 40 by 40, shown, Object Pointer 7001
	0xB8, 0x0B, 0x03, 0x28, 0x00, 0x28, 0x00, 0x00, 0x01, 0x00, 0x59, 0x1B, 0x00, 0x00, 0x00, 0x00,
	// Object Pointer 7001: back to Container 3000
	0x59, 0x1B, 0x1B, 0xB8, 0x0B,
	// Container 3001: 40 by 40, hidden, Input List 5002
	0xB9, 0x0B, 0x03, 0x28, 0x00, 0x28, 0x00, 0x01, 0x01, 0x00, 0x8A, 0x13, 0x00, 0x00, 0x00, 0x00,
	// Container 3002: 40 by 40, shown, Input List 5001
	0xBA, 0x0B, 0x03, 0x28, 0x00, 0x28, 0x00, 0x00, 0x01, 0x00, 0x89, 0x13, 0x00, 0x00, 0x00, 0x00,
	// Input List 5000: 40 by 40, no variable, one NULL item, enabled
	0x88, 0x13, 0x0A, 0x28, 0x00, 0x28, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x01, 0x00, 0xFF, 0xFF,
	// Input List 5001: 40 by 40, no variable, item Output String 6001, enabled
	0x89, 0x13, 0x0A, 0x28, 0x00, 0x28, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x01, 0x00, 0x71, 0x17,
	// Input List 5002: 40 by 40, no variable, item Output String 6001, enabled
	0x8A, 0x13, 0x0A, 0x28, 0x00, 0x28, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x01, 0x00, 0x71, 0x17,
	// Font Attributes 6000: black, 6x8
	0x70, 0x17, 0x17, 0x00, 0x00, 0x00, 0x00, 0x00,
	// Output String 6001: 40 by 16, "A"
	0x71, 0x17, 0x0B, 0x28, 0x00, 0x10, 0x00, 0x01, 0x70, 0x17, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x00, 0x41, 0x00
};
const Bytes OUTPUT_LIST_INPUT_POOL = {
	// Working Set 0: selectable, active mask 1000
	0x00, 0x00, 0x00, 0x00, 0x01, 0xE8, 0x03, 0x00, 0x00, 0x00,
	// Data Mask 1000: Output List 4000, Input List 5002
	0xE8, 0x03, 0x01, 0x00, 0xFF, 0xFF, 0x02, 0x00,
	0xA0, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x8A, 0x13, 0x00, 0x00, 0x30, 0x00,
	// Output List 4000: 40 by 40, Number Variable 9000, items Input List 5000 and Container 3000
	0xA0, 0x0F, 0x25, 0x28, 0x00, 0x28, 0x00, 0x28, 0x23, 0x00, 0x02, 0x00, 0x88, 0x13, 0xB8, 0x0B,
	// Number Variable 9000: 1
	0x28, 0x23, 0x15, 0x01, 0x00, 0x00, 0x00,
	// Container 3000: 40 by 40, shown, Input List 5001
	0xB8, 0x0B, 0x03, 0x28, 0x00, 0x28, 0x00, 0x00, 0x01, 0x00, 0x89, 0x13, 0x00, 0x00, 0x00, 0x00,
	// Input Lists 5000, 5001 and 5002: 40 by 40, no variable, item Output String 6001, enabled
	0x88, 0x13, 0x0A, 0x28, 0x00, 0x28, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x01, 0x00, 0x71, 0x17,
	0x89, 0x13, 0x0A, 0x28, 0x00, 0x28, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x01, 0x00, 0x71, 0x17,
	0x8A, 0x13, 0x0A, 0x28, 0x00, 0x28, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x01, 0x00, 0x71, 0x17,
	// Font Attributes 6000: black, 6x8
	0x70, 0x17, 0x17, 0x00, 0x00, 0x00, 0x00, 0x00,
	// Output String 6001: 40 by 16, "A"
	0x71, 0x17, 0x0B, 0x28, 0x00, 0x10, 0x00, 0x01, 0x70, 0x17, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x00, 0x41, 0x00
};
// clang-format on

class RecordingWindow : public VTCoreWindow
{
public:
	struct Call
	{
		std::string name;
		WorkingSetPtr workingSet;
		std::uint32_t value; ///< The bool, signal or object ID that came with the call
	};

	void request_update() override
	{
		updateRequests++;
	}

	std::uint16_t abort_input(WorkingSetPtr workingSet) override
	{
		record("abort_input", workingSet, abortedObjectID);
		return abortedObjectID;
	}

	void identify_vt() override
	{
		record("identify_vt");
	}

	ScreenCaptureResult screen_capture(std::uint8_t, std::uint8_t) override
	{
		record("screen_capture");
		return { 0, 0 };
	}

	void show_active_mask(WorkingSetPtr workingSet, bool maskReplaced) override
	{
		record("show_active_mask", workingSet, maskReplaced);
	}

	void show_active_soft_key_mask(WorkingSetPtr workingSet, bool maskReplaced) override
	{
		record("show_active_soft_key_mask", workingSet, maskReplaced);
	}

	void working_set_cleared() override
	{
		record("working_set_cleared");
	}

	void repaint_data_and_soft_key_mask() override
	{
		record("repaint_data_and_soft_key_mask");
	}

	void update_drawn_working_sets(const std::vector<WorkingSetPtr> &workingSets) override
	{
		drawnWorkingSets = workingSets;
		record("update_drawn_working_sets", nullptr, static_cast<std::uint32_t>(workingSets.size()));
	}

	void close_replaced_input_dialog(WorkingSetPtr workingSet) override
	{
		record("close_replaced_input_dialog", workingSet);
	}

	void on_working_set_disconnect(WorkingSetPtr workingSet) override
	{
		record("on_working_set_disconnect", workingSet);
	}

	void update_ack_button_visibility() override
	{
		record("update_ack_button_visibility");
	}

	void open_input(WorkingSetPtr workingSet, std::uint16_t objectID) override
	{
		record("open_input", workingSet, objectID);
	}

	void set_alarm_sound(isobus::AlarmMask::AcousticSignal signal) override
	{
		record("set_alarm_sound", nullptr, static_cast<std::uint32_t>(signal));
		alarmSoundPlaying = (isobus::AlarmMask::AcousticSignal::None != signal);
	}

	bool is_alarm_sound_playing() const override
	{
		return alarmSoundPlaying;
	}

	void play_audio_signal(std::uint8_t, std::uint16_t, std::uint16_t, std::uint16_t, std::uint8_t volumePercent) override
	{
		record("play_audio_signal", nullptr, volumePercent);
	}

	void stop_audio_signal() override
	{
		record("stop_audio_signal");
	}

	void set_audio_signal_volume(std::uint8_t volumePercent) override
	{
		record("set_audio_signal_volume", nullptr, volumePercent);
	}

	void on_alarm_shown() override
	{
		record("on_alarm_shown");
	}

	void show_operator_notice(WorkingSetPtr workingSet, OperatorNotice notice, std::uint8_t errorCodes, std::uint16_t faultingObjectID) override
	{
		record("show_operator_notice", workingSet, static_cast<std::uint32_t>(notice));
		lastNoticeErrorCodes = errorCodes;
		lastNoticeFaultingObjectID = faultingObjectID;
	}

	void post(std::function<void()> work) override
	{
		posted.push_back(std::move(work));
	}

	void run_posted()
	{
		while (!posted.empty())
		{
			std::vector<std::function<void()>> work;
			work.swap(posted);
			for (const auto &item : work)
			{
				item();
			}
		}
	}

	std::size_t count(const std::string &name) const
	{
		return static_cast<std::size_t>(std::count_if(calls.begin(), calls.end(), [&name](const Call &call) { return name == call.name; }));
	}

	std::size_t count(const std::string &name, const WorkingSetPtr &workingSet) const
	{
		return static_cast<std::size_t>(std::count_if(calls.begin(), calls.end(), [&](const Call &call) { return (name == call.name) && (workingSet == call.workingSet); }));
	}

	std::ptrdiff_t index_of(const std::string &name, const WorkingSetPtr &workingSet) const
	{
		const auto position = std::find_if(calls.begin(), calls.end(), [&](const Call &call) { return (name == call.name) && (workingSet == call.workingSet); });
		return (calls.end() == position) ? -1 : (position - calls.begin());
	}

	std::vector<std::uint32_t> values_of(const std::string &name) const
	{
		std::vector<std::uint32_t> values;
		for (const auto &call : calls)
		{
			if (name == call.name)
			{
				values.push_back(call.value);
			}
		}
		return values;
	}

	std::vector<Call> calls;
	std::vector<WorkingSetPtr> drawnWorkingSets; ///< The list the last update_drawn_working_sets call got
	std::vector<std::function<void()>> posted;
	std::uint16_t abortedObjectID = isobus::NULL_OBJECT_ID;
	std::uint8_t lastNoticeErrorCodes = 0;
	std::uint16_t lastNoticeFaultingObjectID = isobus::NULL_OBJECT_ID;
	bool alarmSoundPlaying = false; ///< Until the test ends the clip, as a real one would
	std::atomic<std::uint32_t> updateRequests{ 0 }; ///< The only call that comes from the CAN thread

private:
	void record(const std::string &name, WorkingSetPtr workingSet = nullptr, std::uint32_t value = 0)
	{
		calls.push_back({ name, std::move(workingSet), value });
	}
};

// Follows real time until frozen, so the stack's time source never changes while the CAN thread runs.
class ManualClock : public isobus::TimeSource
{
public:
	std::uint32_t get_current_time_ms() const override
	{
		return frozen ? static_cast<std::uint32_t>(microseconds / 1000) : realTime.get_current_time_ms();
	}

	std::uint64_t get_current_time_us() const override
	{
		return frozen ? microseconds.load() : realTime.get_current_time_us();
	}

	void freeze()
	{
		microseconds = realTime.get_current_time_us();
		frozen = true;
	}

	void advance_ms(std::uint32_t milliseconds)
	{
		microseconds += static_cast<std::uint64_t>(milliseconds) * 1000;
	}

	std::atomic<std::uint64_t> microseconds{ 0 }; ///< The CAN threads read it
	std::atomic<bool> frozen{ false };

private:
	isobus::ChronoTimeSource realTime;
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
	RecordingWindow window;
	std::shared_ptr<isobus::InternalControlFunction> serverControlFunction = isobus::CANNetworkManager::CANNetwork.create_internal_control_function(SERVER_NAME, 0);
	VTCore core{ serverControlFunction, window, appData };
	isobus::NAME clientNAME{ 0xA00082000F01ABCDULL };
};

TEST_F(VTCoreTests, ReportsTheVersionInItsSettings)
{
	core.get_settings().version = isobus::VirtualTerminalBase::VTVersion::Version6;

	EXPECT_EQ(isobus::VirtualTerminalBase::VTVersion::Version6, core.get_version());
}

TEST_F(VTCoreTests, ListsTheExtendedInputAttributesAsSupported)
{
	const auto supportedObjects = core.get_supported_objects();

	EXPECT_EQ(1, std::count(supportedObjects.begin(), supportedObjects.end(), static_cast<std::uint8_t>(isobus::VirtualTerminalObjectType::ExtendedInputAttributes)));
}

TEST_F(VTCoreTests, ListsTheSpecialControlsObjectAsSupportedFromVersion6On)
{
	constexpr auto SPECIAL_CONTROLS = static_cast<std::uint8_t>(isobus::VirtualTerminalObjectType::WorkingSetSpecialControls);

	core.get_settings().version = isobus::VirtualTerminalBase::VTVersion::Version5;
	auto supportedObjects = core.get_supported_objects();
	EXPECT_EQ(0, std::count(supportedObjects.begin(), supportedObjects.end(), SPECIAL_CONTROLS));

	core.get_settings().version = isobus::VirtualTerminalBase::VTVersion::Version6;
	supportedObjects = core.get_supported_objects();
	EXPECT_EQ(1, std::count(supportedObjects.begin(), supportedObjects.end(), SPECIAL_CONTROLS));
}

TEST_F(VTCoreTests, ListsTheAuxiliaryType2ObjectsAsSupported)
{
	const auto supportedObjects = core.get_supported_objects();

	EXPECT_EQ(1, std::count(supportedObjects.begin(), supportedObjects.end(), static_cast<std::uint8_t>(isobus::VirtualTerminalObjectType::AuxiliaryFunctionType2)));
	EXPECT_EQ(1, std::count(supportedObjects.begin(), supportedObjects.end(), static_cast<std::uint8_t>(isobus::VirtualTerminalObjectType::AuxiliaryInputType2)));
	EXPECT_TRUE(std::is_sorted(supportedObjects.begin(), supportedObjects.end()));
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

TEST_F(VTCoreTests, ReportsTheMinimumCharacterSetAsSupportedWideChars)
{
	std::uint8_t numberOfRanges = 0;
	Bytes ranges;

	EXPECT_EQ(0, static_cast<int>(core.get_supported_wide_chars(0, 0x0000, 0x3FFF, numberOfRanges, ranges)));

	// The example of ISO 11783-6:2018 D.11
	const Bytes expected = { 0x20, 0x00, 0x7E, 0x00, 0xA0, 0x00, 0x7E, 0x01, 0xC6, 0x02, 0xC7, 0x02, 0xC9, 0x02, 0xC9, 0x02, 0xD8, 0x02, 0xDD, 0x02, 0x7E, 0x03, 0x7E, 0x03, 0x84, 0x03, 0x8A, 0x03, 0x8C, 0x03, 0x8C, 0x03, 0x8E, 0x03, 0xA1, 0x03, 0xA3, 0x03, 0xCE, 0x03, 0x01, 0x04, 0x0C, 0x04, 0x0E, 0x04, 0x4F, 0x04, 0x51, 0x04, 0x5C, 0x04, 0x5E, 0x04, 0x5F, 0x04, 0xAC, 0x20, 0xAC, 0x20 };
	EXPECT_EQ(15, numberOfRanges);
	EXPECT_EQ(expected, ranges);
}

TEST_F(VTCoreTests, CutsTheSupportedWideCharsToTheInquiryRange)
{
	std::uint8_t numberOfRanges = 0;
	Bytes ranges;

	EXPECT_EQ(0, static_cast<int>(core.get_supported_wide_chars(0, 0x0041, 0x00A5, numberOfRanges, ranges)));

	const Bytes expected = { 0x41, 0x00, 0x7E, 0x00, 0xA0, 0x00, 0xA5, 0x00 };
	EXPECT_EQ(2, numberOfRanges);
	EXPECT_EQ(expected, ranges);
}

TEST_F(VTCoreTests, ChecksTheCodePlaneAndInquiryRangeOfSupportedWideChars)
{
	using ErrorCode = isobus::VirtualTerminalBase::SupportedWideCharsErrorCode;
	std::uint8_t numberOfRanges = 0;
	Bytes ranges;

	EXPECT_EQ(0, static_cast<int>(core.get_supported_wide_chars(16, 0x0000, 0xFFFF, numberOfRanges, ranges)));
	EXPECT_EQ(0, numberOfRanges);
	EXPECT_TRUE(ranges.empty());

	EXPECT_EQ(ErrorCode::ErrorInCodePlane, core.get_supported_wide_chars(17, 0x0000, 0xFFFF, numberOfRanges, ranges));
	EXPECT_EQ(ErrorCode::AnyOtherError, core.get_supported_wide_chars(0, 0x0100, 0x00FF, numberOfRanges, ranges));
}

TEST_F(VTCoreTests, ForwardsIdentifyVtToTheWindow)
{
	core.identify_vt();

	EXPECT_EQ(1U, window.count("identify_vt"));
}

TEST_F(VTCoreTests, AnUpdateNeededRequestsOneUpdateFromTheWindow)
{
	core.on_update_needed();

	EXPECT_EQ(1U, window.updateRequests);
}

class VTCoreBusTests : public VTCoreTests
{
protected:
	void SetUp() override
	{
		isobus::SystemTiming::override_time_source(&clock);
		isobus::CANHardwareInterface::set_number_of_can_channels(1);
		isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, std::make_shared<isobus::VirtualCANPlugin>());
		ASSERT_TRUE(isobus::CANHardwareInterface::start());
		clientBus.open();

		ASSERT_TRUE(wait_for([this] { return serverControlFunction->get_address_valid(); }, std::chrono::seconds(1)));
		// The server claims an address of 128 or more, so the stack holds its messages back for 250 ms after the
		// claim (ISO 11783-5). A test that freezes the clock during that time would never see them.
		ASSERT_TRUE(wait_for([this] { return !serverControlFunction->is_in_post_claim_quiet_period(); }, std::chrono::seconds(1)));
	}

	void TearDown() override
	{
		isobus::CANHardwareInterface::stop();
		isobus::SystemTiming::override_time_source(nullptr);
		core.join_parsing_threads();
		VTCoreTests::TearDown();
	}

	static bool wait_for(const std::function<bool()> &condition, std::chrono::milliseconds limit)
	{
		const auto deadline = std::chrono::steady_clock::now() + limit;
		bool reached = condition();

		while (!reached && (std::chrono::steady_clock::now() < deadline))
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			reached = condition();
		}
		return reached;
	}

	bool pump_until(const std::function<bool()> &condition)
	{
		return wait_for([this, &condition] {
			core.update();
			return condition();
		},
		                std::chrono::seconds(2));
	}

	void send_to_server(std::uint32_t pduFormat, std::uint8_t clientAddress, const std::array<std::uint8_t, 8> &data)
	{
		isobus::CANMessageFrame frame = {};

		frame.channel = 0;
		frame.identifier = (7U << 26) | (pduFormat << 16) | (static_cast<std::uint32_t>(serverControlFunction->get_address()) << 8) | clientAddress;
		frame.isExtendedFrame = true;
		frame.dataLength = 8;
		std::copy(data.begin(), data.end(), frame.data);
		clientBus.write_frame(frame);
	}

	void send(std::uint8_t clientAddress, const std::array<std::uint8_t, 8> &data)
	{
		constexpr std::uint32_t ECU_TO_VT_PDU_FORMAT = 0xE7;
		send_to_server(ECU_TO_VT_PDU_FORMAT, clientAddress, data);
	}

	// The network manager only handles received frames once the time moved 4 ms, so send everything before this
	void freeze_clock()
	{
		clock.freeze();
	}

	void drain_client_bus()
	{
		isobus::CANMessageFrame frame = {};

		while (clientBus.read_frame(frame, 5))
		{
		}
	}

	static std::uint8_t destination_of(const isobus::CANMessageFrame &frame)
	{
		return static_cast<std::uint8_t>((frame.identifier >> 8) & 0xFF);
	}

	static std::uint16_t word_at(const isobus::CANMessageFrame &frame, std::size_t index)
	{
		return static_cast<std::uint16_t>(frame.data[index] | (frame.data[index + 1] << 8));
	}

	// The server transmits its frames in order, so everything it sent before the marker arrives before it
	std::vector<isobus::CANMessageFrame> read_all_from_server(std::uint8_t function)
	{
		constexpr std::uint32_t VT_TO_ECU_PDU_FORMAT = 0xE6;
		constexpr std::uint32_t MARKER_PGN = 0xFF7F;
		const std::array<std::uint8_t, 8> marker = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, ++markerCount };
		std::vector<isobus::CANMessageFrame> frames;
		isobus::CANMessageFrame frame = {};
		bool markerSeen = false;

		EXPECT_TRUE(isobus::CANNetworkManager::CANNetwork.send_can_message(MARKER_PGN, marker.data(), marker.size(), serverControlFunction));
		while (!markerSeen && clientBus.read_frame(frame, 1000))
		{
			markerSeen = (MARKER_PGN == ((frame.identifier >> 8) & 0xFFFF)) && std::equal(marker.begin(), marker.end(), frame.data);
			if ((VT_TO_ECU_PDU_FORMAT == ((frame.identifier >> 16) & 0xFF)) && (function == frame.data[0]))
			{
				frames.push_back(frame);
			}
		}
		EXPECT_TRUE(markerSeen);
		return frames;
	}

	bool read_from_server(std::uint8_t function, isobus::CANMessageFrame &frame)
	{
		constexpr std::uint32_t VT_TO_ECU_PDU_FORMAT = 0xE6;
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(20);

		while (std::chrono::steady_clock::now() < deadline)
		{
			// Address claims are on the bus too, and a NAME can start with the function code
			if (clientBus.read_frame(frame, 5) && (VT_TO_ECU_PDU_FORMAT == ((frame.identifier >> 16) & 0xFF)) && (function == frame.data[0]))
			{
				return true;
			}
		}
		return false;
	}

	// Returns once the server has acknowledged the whole message
	bool send_over_tp(std::uint8_t clientAddress, const Bytes &message)
	{
		constexpr std::uint32_t TP_CM_PDU_FORMAT = 0xEC;
		const auto size = static_cast<std::uint16_t>(message.size());
		bool acknowledged = false;

		send_to_server(TP_CM_PDU_FORMAT, clientAddress, { 0x10, static_cast<std::uint8_t>(size), static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>((message.size() + 6) / 7), 0xFF, 0x00, 0xE7, 0x00 });
		pump_until([&] { return answer_tp_handshake(clientAddress, message, acknowledged); });
		return acknowledged;
	}

	/// Sends the data packets the server asks for with Clear To Send, until it acknowledges the end of the message
	bool answer_tp_handshake(std::uint8_t clientAddress, const Bytes &message, bool &acknowledged)
	{
		constexpr std::uint32_t TP_CM_PDU_FORMAT = 0xEC;
		constexpr std::uint32_t TP_DT_PDU_FORMAT = 0xEB;
		constexpr std::uint8_t CLEAR_TO_SEND = 0x11;
		constexpr std::uint8_t END_OF_MESSAGE_ACK = 0x13;
		isobus::CANMessageFrame frame = {};

		while (!acknowledged && clientBus.read_frame(frame, 5) && (TP_CM_PDU_FORMAT == ((frame.identifier >> 16) & 0xFF)))
		{
			acknowledged = (END_OF_MESSAGE_ACK == frame.data[0]);
			if (CLEAR_TO_SEND == frame.data[0])
			{
				for (std::uint8_t packet = frame.data[2]; packet < (frame.data[2] + frame.data[1]); packet++)
				{
					std::array<std::uint8_t, 8> data = { packet, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
					const std::size_t offset = static_cast<std::size_t>(packet - 1) * 7;

					std::copy(message.begin() + offset, message.begin() + std::min(offset + 7, message.size()), data.begin() + 1);
					send_to_server(TP_DT_PDU_FORMAT, clientAddress, data);
				}
			}
		}
		return acknowledged;
	}

	void send_load_version(std::uint8_t clientAddress)
	{
		std::array<std::uint8_t, 8> command = { 0xD1 };
		std::copy(LABEL_7.begin(), LABEL_7.end(), command.begin() + 1);
		send(clientAddress, command);
	}

	// Returns as soon as the server cleared the pool, while the stored one is still being parsed
	bool start_pool_reload(std::uint8_t clientAddress, const WorkingSetPtr &workingSet)
	{
		// A small pool can be parsed before the update() that starts the parsing returns, and then the reload is never seen
		bool isReloading = false;
		for (int attempt = 0; (!isReloading) && (attempt < 5); attempt++)
		{
			send_load_version(clientAddress);
			isReloading = pump_until([&workingSet] { return nullptr == workingSet->get_working_set_object(); });
		}
		return isReloading;
	}

	// Returns once the deferred display change is queued in the window
	bool change_active_mask(std::uint8_t clientAddress, std::uint16_t mask)
	{
		window.posted.clear();
		send(clientAddress, { 0xAD, 0x00, 0x00, static_cast<std::uint8_t>(mask), static_cast<std::uint8_t>(mask >> 8), 0xFF, 0xFF, 0xFF });
		return pump_until([this] { return !window.posted.empty(); });
	}

	bool send_select_active_working_set(std::uint8_t clientAddress, std::uint8_t targetAddress)
	{
		const std::uint64_t name = client_name(targetAddress).get_full_name();
		Bytes command = { 0x90 };

		for (std::uint32_t i = 0; i < 8; i++)
		{
			command.push_back(static_cast<std::uint8_t>(name >> (8 * i)));
		}
		return send_over_tp(clientAddress, command);
	}

	// Returns the error bits of the server's response, or 0xFF when there was none
	std::uint8_t send_audio_command(std::uint8_t clientAddress, const std::array<std::uint8_t, 8> &command)
	{
		isobus::CANMessageFrame response = {};

		response.data[1] = 0xFF;
		send(clientAddress, command);
		EXPECT_TRUE(pump_until([&] { return read_from_server(command[0], response); }));
		EXPECT_EQ(clientAddress, destination_of(response));
		return response.data[1];
	}

	std::uint8_t control_audio_signal(std::uint8_t clientAddress, std::uint8_t activations, std::uint16_t onTimeMs, std::uint16_t offTimeMs)
	{
		constexpr std::uint16_t FREQUENCY_HZ = 3000;

		return send_audio_command(clientAddress, { 0xA3, activations, static_cast<std::uint8_t>(FREQUENCY_HZ), static_cast<std::uint8_t>(FREQUENCY_HZ >> 8), static_cast<std::uint8_t>(onTimeMs), static_cast<std::uint8_t>(onTimeMs >> 8), static_cast<std::uint8_t>(offTimeMs), static_cast<std::uint8_t>(offTimeMs >> 8) });
	}

	std::uint8_t set_audio_volume(std::uint8_t clientAddress, std::uint8_t volumePercent)
	{
		return send_audio_command(clientAddress, { 0xA4, volumePercent, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	}

	static isobus::NAME client_name(std::uint8_t address)
	{
		return isobus::NAME{ 0xA00082000F010000ULL | address };
	}

	bool claim_address(std::uint8_t address)
	{
		const isobus::NAME name = client_name(address);
		isobus::CANMessageFrame claim = {};

		claim.channel = 0;
		claim.identifier = 0x18EEFF00U | address;
		claim.isExtendedFrame = true;
		claim.dataLength = 8;
		for (std::uint8_t i = 0; i < 8; i++)
		{
			claim.data[i] = static_cast<std::uint8_t>(name.get_full_name() >> (8 * i));
		}
		clientBus.write_frame(claim);

		if (!wait_for([address] { return nullptr != isobus::CANNetworkManager::CANNetwork.get_control_function(0, address); }, std::chrono::seconds(1)))
		{
			ADD_FAILURE() << "The server did not see the address claim of " << static_cast<int>(address);
			return false;
		}
		return true;
	}

	void send_working_set_master(std::uint8_t address)
	{
		constexpr std::uint32_t WORKING_SET_MASTER_PGN = 0xFE0D;
		isobus::CANMessageFrame announcement = {};

		announcement.channel = 0;
		announcement.identifier = (7U << 26) | (WORKING_SET_MASTER_PGN << 8) | address;
		announcement.isExtendedFrame = true;
		announcement.dataLength = 8;
		std::fill(std::begin(announcement.data), std::end(announcement.data), static_cast<std::uint8_t>(0xFF));
		announcement.data[0] = 1;
		clientBus.write_frame(announcement);
	}

	// A version of 0xFF is a client of version 2 or older
	bool start_client(std::uint8_t address, std::uint8_t version = 5)
	{
		if (!claim_address(address))
		{
			return false;
		}
		// The server ignores the maintenance message of a version 2 client that didn't announce itself
		send_working_set_master(address);
		send(address, { 0xFF, static_cast<std::uint8_t>((0xFF == version) ? 0xFF : 0x01), version, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
		return true;
	}

	// Claims the member's address after its master announced it with a Working Set Member message
	bool start_member(std::uint8_t masterAddress, std::uint8_t memberAddress)
	{
		constexpr std::uint32_t WORKING_SET_MEMBER_PGN = 0xFE0C;
		const isobus::NAME name = client_name(memberAddress);
		isobus::CANMessageFrame announcement = {};

		announcement.channel = 0;
		announcement.identifier = (6U << 26) | (WORKING_SET_MEMBER_PGN << 8) | masterAddress;
		announcement.isExtendedFrame = true;
		announcement.dataLength = 8;
		for (std::uint8_t i = 0; i < 8; i++)
		{
			announcement.data[i] = static_cast<std::uint8_t>(name.get_full_name() >> (8 * i));
		}
		clientBus.write_frame(announcement);
		return claim_address(memberAddress);
	}

	// Returns the client's working set, or nullptr if its object pool did not parse
	WorkingSetPtr connect_client(std::uint8_t address, const Bytes &pool = TEST_POOL, std::uint8_t version = 5)
	{
		const isobus::NAME name = client_name(address);

		if (!core.save_version(pool, LABEL_7, name))
		{
			ADD_FAILURE() << "Could not store the test pool";
			return nullptr;
		}

		if (!start_client(address, version))
		{
			return nullptr;
		}
		send_load_version(address);

		// The core remembers a client's name only when its object pool parsed
		const bool parsedSuccessfully = pump_until([&] { return 0 < core.get_loaded_names().count(VersionStorage::get_client_folder_name(name)); });
		const auto found = std::find_if(window.drawnWorkingSets.begin(), window.drawnWorkingSets.end(), [address](const WorkingSetPtr &workingSet) { return address == workingSet->get_control_function()->get_address(); });

		return (parsedSuccessfully && (window.drawnWorkingSets.end() != found)) ? *found : nullptr;
	}

	void send_get_memory(std::uint8_t address, std::uint32_t size)
	{
		send(address, { 0xC0, 0xFF, static_cast<std::uint8_t>(size), static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>(size >> 16), static_cast<std::uint8_t>(size >> 24), 0xFF, 0xFF });
	}

	static bool is_tp_session_active()
	{
		return !isobus::CANNetworkManager::CANNetwork.get_active_transport_protocol_sessions(0).empty();
	}

	// Sends the first packet of an Object Pool Transfer session, then aborts it once the core saw its progress
	bool break_pool_transfer(std::uint8_t address, const Bytes &pool)
	{
		constexpr std::uint32_t TP_CM_PDU_FORMAT = 0xEC;
		constexpr std::uint32_t TP_DT_PDU_FORMAT = 0xEB;
		const std::size_t size = pool.size() + 1;

		send_get_memory(address, static_cast<std::uint32_t>(pool.size()));
		send_to_server(TP_CM_PDU_FORMAT, address, { 0x10, static_cast<std::uint8_t>(size), static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>((size + 6) / 7), 0xFF, 0x00, 0xE7, 0x00 });
		if (!pump_until([] { return is_tp_session_active(); }))
		{
			return false;
		}
		send_to_server(TP_DT_PDU_FORMAT, address, { 0x01, 0x11, pool[0], pool[1], pool[2], pool[3], pool[4], pool[5] });
		// Returns true from its second call on with the progress above 0 %
		const bool progressSeen = pump_until([this] { return core.update_object_pool_transfers(); });
		send_to_server(TP_CM_PDU_FORMAT, address, { 0xFF, 0x03, 0xFF, 0xFF, 0xFF, 0x00, 0xE7, 0x00 });
		return progressSeen && pump_until([] { return !is_tp_session_active(); });
	}

	// Sends Get Memory for the whole pool, then the first transferredSize bytes of it in one Object Pool Transfer
	bool start_pool_transfer(std::uint8_t address, const Bytes &pool, std::size_t transferredSize)
	{
		Bytes transfer = { 0x11 };

		send_get_memory(address, static_cast<std::uint32_t>(pool.size()));
		transfer.insert(transfer.end(), pool.begin(), pool.begin() + static_cast<std::ptrdiff_t>(transferredSize));
		return send_over_tp(address, transfer);
	}

	isobus::VirtualCANPlugin clientBus;
	std::uint8_t markerCount = 0;
	ManualClock clock;
};

TEST_F(VTCoreBusTests, ReloadingTheActivePoolWithTheSameMaskClosesTheInputDialog)
{
	const auto workingSet = connect_client(0x31);
	ASSERT_NE(nullptr, workingSet);
	ASSERT_EQ(workingSet, core.get_active_working_set());
	window.calls.clear();

	send_load_version(0x31);
	ASSERT_TRUE(pump_until([&] { return 1U <= window.count("repaint_data_and_soft_key_mask"); }));

	const auto closed = window.index_of("close_replaced_input_dialog", workingSet);
	const auto repainted = window.index_of("repaint_data_and_soft_key_mask", nullptr);
	EXPECT_LE(0, closed);
	EXPECT_LT(closed, repainted);
	EXPECT_LT(repainted, window.index_of("update_ack_button_visibility", nullptr));
}

TEST_F(VTCoreBusTests, ReloadingTheSameMaskReportsOnlyChangedSoftKeys)
{
	const auto workingSet = connect_client(0x50);
	ASSERT_NE(nullptr, workingSet);
	drain_client_bus();

	// Replace Data Mask 1000 with one that uses Soft Key Mask 3000.
	std::uint8_t mask[] = { 0xE8, 0x03, 0x01, 0x00, 0xB8, 0x0B, 0x00, 0x00 };
	ASSERT_TRUE(workingSet->parse_iop_into_objects(mask, sizeof(mask)));
	core.object_pool_parse_finished(workingSet, true);

	const auto status = read_all_from_server(0xFE);
	ASSERT_EQ(1U, status.size());
	EXPECT_EQ(1000, word_at(status.front(), 2));
	EXPECT_EQ(3000, word_at(status.front(), 4));

	core.object_pool_parse_finished(workingSet, true);
	EXPECT_TRUE(read_all_from_server(0xFE).empty());
}

TEST_F(VTCoreBusTests, DeletingAnInactivePoolReleasesItsButtonsAndTellsTheRenderers)
{
	const auto active = connect_client(0x32);
	const auto inactive = connect_client(0x33);
	ASSERT_NE(nullptr, active);
	ASSERT_NE(nullptr, inactive);
	ASSERT_EQ(active, core.get_active_working_set());
	core.set_button_held(active, 7, 1000, 1, VTCore::HeldKind::Button);
	core.set_button_held(inactive, 8, 1000, 1, VTCore::HeldKind::Button);
	window.calls.clear();
	drain_client_bus();

	send(0x33, { 0xB2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([&] { return 1U <= window.count("on_working_set_disconnect", inactive); }));

	const auto released = read_all_from_server(0x01);
	ASSERT_EQ(1U, released.size());
	EXPECT_EQ(0x33, destination_of(released.front()));
	EXPECT_EQ(0, released.front().data[1]);
	EXPECT_EQ(8, released.front().data[2]);
	const auto disconnected = window.index_of("on_working_set_disconnect", inactive);
	EXPECT_LT(disconnected, window.index_of("update_drawn_working_sets", nullptr));
	EXPECT_LT(disconnected, window.index_of("update_ack_button_visibility", nullptr));
	EXPECT_EQ(active, core.get_active_working_set());
	EXPECT_EQ(0U, window.count("working_set_cleared"));

	core.release_held_buttons(VTCore::HeldKind::Button, VTCore::ReleaseReason::Released);
	const auto keptReleased = read_all_from_server(0x01);
	ASSERT_EQ(1U, keptReleased.size());
	EXPECT_EQ(0x32, destination_of(keptReleased.front()));
	EXPECT_EQ(7, keptReleased.front().data[2]);
}

TEST_F(VTCoreBusTests, DeletingThePoolWhoseAlarmIsShownSilencesItAndShowsTheOtherWorkingSet)
{
	const auto none = static_cast<std::uint32_t>(isobus::AlarmMask::AcousticSignal::None);
	const auto dataWorkingSet = connect_client(0x3A);
	const auto alarmWorkingSet = connect_client(0x3B);
	ASSERT_NE(nullptr, dataWorkingSet);
	ASSERT_NE(nullptr, alarmWorkingSet);
	ASSERT_TRUE(change_active_mask(0x3B, 2000));
	window.run_posted();
	ASSERT_EQ(alarmWorkingSet, core.get_active_working_set());
	window.calls.clear();

	send(0x3B, { 0xB2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([&] { return 1U <= window.count("on_working_set_disconnect", alarmWorkingSet); }));

	EXPECT_EQ(dataWorkingSet, core.get_active_working_set());
	EXPECT_EQ(1U, window.count("show_active_mask", dataWorkingSet));
	EXPECT_EQ((std::vector<std::uint32_t>{ none }), window.values_of("set_alarm_sound"));
}

TEST_F(VTCoreBusTests, OnlyTheWorkingSetWhoseToneIsPlayingCanReplaceIt)
{
	constexpr std::uint8_t AUDIO_DEVICE_IS_BUSY = 0x01;
	ASSERT_NE(nullptr, connect_client(0x3A));
	ASSERT_NE(nullptr, connect_client(0x3B));
	drain_client_bus();

	EXPECT_EQ(0, control_audio_signal(0x3A, 2, 1000, 500));
	EXPECT_EQ(AUDIO_DEVICE_IS_BUSY, control_audio_signal(0x3B, 2, 1000, 500));
	EXPECT_EQ(0, control_audio_signal(0x3A, 1, 1000, 0));
	EXPECT_EQ(2U, window.count("play_audio_signal"));
	EXPECT_EQ(0U, window.count("stop_audio_signal"));

	EXPECT_EQ(0, control_audio_signal(0x3A, 0, 0, 0));
	EXPECT_EQ(1U, window.count("stop_audio_signal"));
	EXPECT_EQ(0, control_audio_signal(0x3B, 2, 1000, 500));
	EXPECT_EQ(3U, window.count("play_audio_signal"));
}

TEST_F(VTCoreBusTests, TheAudioDeviceIsFreeOnceTheTonePlayedOut)
{
	const auto first = connect_client(0x3A);
	const auto second = connect_client(0x3B);
	ASSERT_NE(nullptr, first);
	ASSERT_NE(nullptr, second);
	freeze_clock();

	core.control_audio_signal(2, 3000, 40, 10, first->get_control_function());
	clock.advance_ms(99);
	EXPECT_TRUE(core.get_is_audio_device_busy(second->get_control_function()));
	clock.advance_ms(1);
	EXPECT_FALSE(core.get_is_audio_device_busy(second->get_control_function()));
}

TEST_F(VTCoreBusTests, TheToneOfAMemberBelongsToItsWorkingSet)
{
	constexpr std::uint8_t AUDIO_DEVICE_IS_BUSY = 0x01;
	ASSERT_NE(nullptr, connect_client(0x3A));
	ASSERT_NE(nullptr, connect_client(0x3B));
	ASSERT_TRUE(start_member(0x3A, 0x5A));
	drain_client_bus();

	EXPECT_EQ(0, set_audio_volume(0x3A, 30));
	EXPECT_EQ(0, control_audio_signal(0x5A, 1, 10000, 0));
	EXPECT_EQ((std::vector<std::uint32_t>{ 30 }), window.values_of("play_audio_signal"));
	EXPECT_EQ(AUDIO_DEVICE_IS_BUSY, control_audio_signal(0x3B, 1, 1000, 0));
	EXPECT_EQ(0, control_audio_signal(0x3A, 0, 0, 0));
	EXPECT_EQ(1U, window.count("stop_audio_signal"));

	EXPECT_EQ(0, control_audio_signal(0x5A, 1, 10000, 0));
	send(0x3A, { 0xB2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	EXPECT_TRUE(pump_until([this] { return 2U <= window.count("stop_audio_signal"); }));
}

TEST_F(VTCoreBusTests, TheVolumeOfAWorkingSetAppliesToItsPlayingAndNextTones)
{
	ASSERT_NE(nullptr, connect_client(0x3A));
	ASSERT_NE(nullptr, connect_client(0x3B));
	drain_client_bus();

	EXPECT_EQ(0, control_audio_signal(0x3A, 1, 10000, 0));
	EXPECT_EQ(0, set_audio_volume(0x3B, 20));
	EXPECT_EQ(0, set_audio_volume(0x3A, 40));
	EXPECT_EQ((std::vector<std::uint32_t>{ 40 }), window.values_of("set_audio_signal_volume"));

	EXPECT_EQ(0, control_audio_signal(0x3A, 1, 10000, 0));
	EXPECT_EQ(0, set_audio_volume(0x3A, 150));
	EXPECT_EQ(0, control_audio_signal(0x3A, 0, 0, 0));
	EXPECT_EQ(0, control_audio_signal(0x3B, 1, 10000, 0));
	EXPECT_EQ((std::vector<std::uint32_t>{ 100, 40, 20 }), window.values_of("play_audio_signal"));
	EXPECT_EQ((std::vector<std::uint32_t>{ 40, 100 }), window.values_of("set_audio_signal_volume"));
}

TEST_F(VTCoreBusTests, AnAudibleAlarmEndsTheToneAndTellsItsWorkingSet)
{
	constexpr std::uint8_t AUDIO_DEVICE_IS_BUSY = 0x01;
	constexpr std::uint8_t AUDIO_SIGNAL_TERMINATION = 0x0A;
	ASSERT_NE(nullptr, connect_client(0x3A));
	ASSERT_NE(nullptr, connect_client(0x3B));
	drain_client_bus();
	EXPECT_EQ(0, control_audio_signal(0x3A, 1, 10000, 0));

	ASSERT_TRUE(change_active_mask(0x3B, 2000));
	window.run_posted();

	EXPECT_EQ(1U, window.count("stop_audio_signal"));
	const auto terminations = read_all_from_server(AUDIO_SIGNAL_TERMINATION);
	ASSERT_EQ(1U, terminations.size());
	EXPECT_EQ(0x3A, destination_of(terminations.front()));
	EXPECT_EQ(0x01, terminations.front().data[1]);
	EXPECT_EQ(AUDIO_DEVICE_IS_BUSY, control_audio_signal(0x3A, 1, 1000, 0));

	window.alarmSoundPlaying = false;
	EXPECT_EQ(0, control_audio_signal(0x3A, 1, 1000, 0));
}

TEST_F(VTCoreBusTests, DeletingThePoolOfTheWorkingSetWhoseToneIsPlayingStopsIt)
{
	ASSERT_NE(nullptr, connect_client(0x3A));
	drain_client_bus();
	EXPECT_EQ(0, control_audio_signal(0x3A, 1, 10000, 0));

	send(0x3A, { 0xB2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	EXPECT_TRUE(pump_until([this] { return 1U <= window.count("stop_audio_signal"); }));
}

TEST_F(VTCoreBusTests, SwitchingBetweenAudibleAlarmsRestartsTheRightClip)
{
	const auto highest = static_cast<std::uint32_t>(isobus::AlarmMask::AcousticSignal::Highest);
	const auto medium = static_cast<std::uint32_t>(isobus::AlarmMask::AcousticSignal::Medium);
	const auto none = static_cast<std::uint32_t>(isobus::AlarmMask::AcousticSignal::None);
	const auto workingSet = connect_client(0x34);
	ASSERT_NE(nullptr, workingSet);
	window.calls.clear();

	ASSERT_TRUE(change_active_mask(0x34, 2000));
	EXPECT_EQ(0U, window.count("set_alarm_sound"));
	window.run_posted();
	EXPECT_EQ((std::vector<std::uint32_t>{ highest }), window.values_of("set_alarm_sound"));

	ASSERT_TRUE(change_active_mask(0x34, 2001));
	window.run_posted();
	EXPECT_EQ((std::vector<std::uint32_t>{ highest, medium }), window.values_of("set_alarm_sound"));

	ASSERT_TRUE(change_active_mask(0x34, 2002));
	window.run_posted();
	EXPECT_EQ((std::vector<std::uint32_t>{ highest, medium, highest }), window.values_of("set_alarm_sound"));

	ASSERT_TRUE(change_active_mask(0x34, 1000));
	window.run_posted();
	EXPECT_EQ((std::vector<std::uint32_t>{ highest, medium, highest, none }), window.values_of("set_alarm_sound"));
	EXPECT_EQ((std::vector<std::uint32_t>{ 1, 1, 1, 1 }), window.values_of("show_active_mask"));
	EXPECT_EQ(4U, window.count("update_ack_button_visibility"));
	EXPECT_EQ(3U, window.count("on_alarm_shown"));
}

TEST_F(VTCoreBusTests, OfTwoEqualAlarmsTheFirstStaysShownUntilItEnds)
{
	const auto first = connect_client(0x3C);
	const auto second = connect_client(0x3D);
	ASSERT_NE(nullptr, first);
	ASSERT_NE(nullptr, second);

	ASSERT_TRUE(change_active_mask(0x3C, 2000));
	window.run_posted();
	ASSERT_EQ(first, core.get_active_working_set());

	ASSERT_TRUE(change_active_mask(0x3D, 2000));
	window.run_posted();
	EXPECT_EQ(first, core.get_active_working_set());

	ASSERT_TRUE(change_active_mask(0x3C, 2000));
	window.run_posted();
	EXPECT_EQ(first, core.get_active_working_set());

	ASSERT_TRUE(change_active_mask(0x3C, 1000));
	window.run_posted();
	EXPECT_EQ(second, core.get_active_working_set());
}

TEST_F(VTCoreBusTests, TheAuxiliaryPageStaysUntilTheOperatorSelectsAWorkingSet)
{
	const auto first = connect_client(0x3C);
	const auto second = connect_client(0x3D);
	ASSERT_NE(nullptr, first);
	ASSERT_NE(nullptr, second);

	core.show_auxiliary_page();
	EXPECT_TRUE(core.get_is_auxiliary_page_shown());
	EXPECT_EQ(nullptr, core.get_active_working_set());
	EXPECT_EQ(1U, window.count("working_set_cleared"));

	core.select_working_set(second);
	EXPECT_TRUE(core.get_is_auxiliary_page_shown());
	EXPECT_EQ(nullptr, core.get_active_working_set());

	core.change_selected_working_set(0);
	EXPECT_FALSE(core.get_is_auxiliary_page_shown());
	EXPECT_EQ(core.get_working_sets().front(), core.get_active_working_set());
}

TEST_F(VTCoreBusTests, ClosingTheAuxiliaryPageShowsThePreviousWorkingSet)
{
	const auto first = connect_client(0x3C);
	const auto second = connect_client(0x3D);
	ASSERT_NE(nullptr, first);
	ASSERT_NE(nullptr, second);
	core.change_selected_working_set(1);
	const auto previous = core.get_active_working_set();
	ASSERT_EQ(core.get_working_sets().at(1), previous);

	core.show_auxiliary_page();
	core.close_auxiliary_page();
	EXPECT_FALSE(core.get_is_auxiliary_page_shown());
	EXPECT_EQ(previous, core.get_active_working_set());
}

TEST_F(VTCoreBusTests, TheAuxiliaryPageClosesWithoutASelectableWorkingSet)
{
	Bytes unselectablePool = TEST_POOL;
	unselectablePool.at(4) = 0x00;
	ASSERT_NE(nullptr, connect_client(0x3C, unselectablePool));

	core.show_auxiliary_page();
	ASSERT_TRUE(core.get_is_auxiliary_page_shown());
	core.close_auxiliary_page();
	EXPECT_FALSE(core.get_is_auxiliary_page_shown());
	EXPECT_EQ(nullptr, core.get_active_working_set());
}

TEST_F(VTCoreBusTests, AnAlarmTakesTheScreenFromTheAuxiliaryPage)
{
	const auto workingSet = connect_client(0x3C);
	ASSERT_NE(nullptr, workingSet);
	core.show_auxiliary_page();
	ASSERT_TRUE(core.get_is_auxiliary_page_shown());

	ASSERT_TRUE(change_active_mask(0x3C, 2000));
	window.run_posted();
	EXPECT_FALSE(core.get_is_auxiliary_page_shown());
	EXPECT_EQ(workingSet, core.get_active_working_set());

	core.show_auxiliary_page();
	EXPECT_FALSE(core.get_is_auxiliary_page_shown());
	EXPECT_EQ(workingSet, core.get_active_working_set());
}

TEST_F(VTCoreBusTests, SelectingAnotherWorkingSetShowsItsMask)
{
	const auto first = connect_client(0x36);
	const auto second = connect_client(0x37);
	ASSERT_NE(nullptr, first);
	ASSERT_NE(nullptr, second);
	ASSERT_EQ(first, core.get_active_working_set());
	const auto index = std::find(window.drawnWorkingSets.begin(), window.drawnWorkingSets.end(), second) - window.drawnWorkingSets.begin();
	window.calls.clear();

	core.change_selected_working_set(static_cast<std::uint8_t>(index));

	EXPECT_EQ(second, core.get_active_working_set());
	EXPECT_EQ(1U, window.count("show_active_mask", second));
	EXPECT_EQ((std::vector<std::uint32_t>{ 0 }), window.values_of("show_active_mask"));
	EXPECT_EQ(1U, window.count("update_ack_button_visibility"));
}

// Both pools use Data Mask 1000, with different macros, so a mask looked up in the wrong pool shows
TEST_F(VTCoreBusTests, SwitchingWorkingSetsHidesAndShowsTheMasksOfTheirOwnPools)
{
	// clang-format off
	const Bytes hiddenPool = {
		// Working Set 0: selectable, active mask 1000
		0x00, 0x00, 0x00, 0x00, 0x01, 0xE8, 0x03, 0x00, 0x00, 0x00,
		// Data Mask 1000: On Hide runs macro 10
		0xE8, 0x03, 0x01, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x04, 0x0A,
		// Macro 10: background colour of Data Mask 1000 to 5
		0x0A, 0x00, 0x1C, 0x08, 0x00, 0xA7, 0xE8, 0x03, 0x05, 0xFF, 0xFF, 0xFF, 0xFF
	};
	const Bytes shownPool = {
		// Working Set 0: selectable, active mask 1000
		0x00, 0x00, 0x00, 0x00, 0x01, 0xE8, 0x03, 0x00, 0x00, 0x00,
		// Data Mask 1000: On Hide runs macro 20, On Show macro 21
		0xE8, 0x03, 0x01, 0x00, 0xFF, 0xFF, 0x00, 0x02, 0x04, 0x14, 0x03, 0x15,
		// Macro 20: background colour of Data Mask 1000 to 6
		0x14, 0x00, 0x1C, 0x08, 0x00, 0xA7, 0xE8, 0x03, 0x06, 0xFF, 0xFF, 0xFF, 0xFF,
		// Macro 21: background colour of Data Mask 1000 to 7
		0x15, 0x00, 0x1C, 0x08, 0x00, 0xA7, 0xE8, 0x03, 0x07, 0xFF, 0xFF, 0xFF, 0xFF
	};
	// clang-format on
	const auto first = connect_client(0x36, hiddenPool);
	const auto second = connect_client(0x37, shownPool);
	ASSERT_NE(nullptr, first);
	ASSERT_NE(nullptr, second);
	ASSERT_EQ(first, core.get_active_working_set());
	const auto index = std::find(window.drawnWorkingSets.begin(), window.drawnWorkingSets.end(), second) - window.drawnWorkingSets.begin();

	core.change_selected_working_set(static_cast<std::uint8_t>(index));

	EXPECT_EQ(second, core.get_active_working_set());
	EXPECT_EQ(5, first->get_object_by_id(1000)->get_background_color());
	EXPECT_EQ(7, second->get_object_by_id(1000)->get_background_color());
}

TEST_F(VTCoreBusTests, AnotherWorkingSetCanBeSelectedWhileTheActiveOneReloads)
{
	// clang-format off
	const Bytes shownPool = {
		// Working Set 0: selectable, active mask 1000
		0x00, 0x00, 0x00, 0x00, 0x01, 0xE8, 0x03, 0x00, 0x00, 0x00,
		// Data Mask 1000: On Show runs macro 21
		0xE8, 0x03, 0x01, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x03, 0x15,
		// Macro 21: background colour of Data Mask 1000 to 7
		0x15, 0x00, 0x1C, 0x08, 0x00, 0xA7, 0xE8, 0x03, 0x07, 0xFF, 0xFF, 0xFF, 0xFF
	};
	// clang-format on
	const auto first = connect_client(0x63);
	const auto second = connect_client(0x64, shownPool);
	ASSERT_NE(nullptr, first);
	ASSERT_NE(nullptr, second);
	ASSERT_EQ(first, core.get_active_working_set());
	const auto index = std::find(window.drawnWorkingSets.begin(), window.drawnWorkingSets.end(), second) - window.drawnWorkingSets.begin();
	ASSERT_TRUE(start_pool_reload(0x63, first));

	core.change_selected_working_set(static_cast<std::uint8_t>(index));

	EXPECT_EQ(second, core.get_active_working_set());
	EXPECT_EQ(7, second->get_object_by_id(1000)->get_background_color());

	ASSERT_TRUE(pump_until([&first] { return nullptr != first->get_working_set_object(); }));
	EXPECT_EQ(second, core.get_active_working_set());
}

TEST_F(VTCoreBusTests, TheAckKeySendsNothingWhileTheActiveWorkingSetReloads)
{
	const auto workingSet = connect_client(0x65);
	ASSERT_NE(nullptr, workingSet);
	ASSERT_EQ(workingSet, core.get_active_working_set());
	ASSERT_TRUE(start_pool_reload(0x65, workingSet));

	core.send_alarm_ack_command(isobus::VirtualTerminalBase::KeyActivationCode::ButtonPressedOrLatched);
	core.send_alarm_ack_command(isobus::VirtualTerminalBase::KeyActivationCode::ButtonUnlatchedOrReleased);

	EXPECT_TRUE(read_all_from_server(0x00).empty());
}

// The stack runs the macros of the masks when a client asks for the switch
TEST_F(VTCoreBusTests, SelectActiveWorkingSetRunsTheMaskMacrosOnce)
{
	// clang-format off
	const Bytes tonePool = {
		// Working Set 0: selectable, active mask 1000
		0x00, 0x00, 0x00, 0x00, 0x01, 0xE8, 0x03, 0x00, 0x00, 0x00,
		// Data Mask 1000: On Show and On Hide run macro 10
		0xE8, 0x03, 0x01, 0x00, 0xFF, 0xFF, 0x00, 0x02, 0x03, 0x0A, 0x04, 0x0A,
		// Macro 10: plays a tone
		0x0A, 0x00, 0x1C, 0x08, 0x00, 0xA3, 0x01, 0xB8, 0x0B, 0xE8, 0x03, 0x00, 0x00
	};
	// clang-format on
	core.get_settings().version = isobus::VirtualTerminalBase::VTVersion::Version6;
	const auto first = connect_client(0x36, tonePool);
	const auto second = connect_client(0x37);
	ASSERT_NE(nullptr, first);
	ASSERT_NE(nullptr, second);
	ASSERT_EQ(first, core.get_active_working_set());
	window.calls.clear();

	ASSERT_TRUE(send_select_active_working_set(0x36, 0x37));
	ASSERT_TRUE(pump_until([&] { return second == core.get_active_working_set(); }));
	EXPECT_EQ(1U, window.count("play_audio_signal"));

	ASSERT_TRUE(send_select_active_working_set(0x37, 0x36));
	ASSERT_TRUE(pump_until([&] { return first == core.get_active_working_set(); }));
	EXPECT_EQ(2U, window.count("play_audio_signal"));
}

TEST_F(VTCoreBusTests, FirstStatusAfterAMaskChangeIncludesTheNewSoftKeyMask)
{
	// clang-format off
	const Bytes pool = {
		// Working Set 0, active mask 1000
		0x00, 0x00, 0x00, 0x00, 0x01, 0xE8, 0x03, 0x00, 0x00, 0x00,
		// Data Mask 1000 with Soft Key Mask 3000
		0xE8, 0x03, 0x01, 0x00, 0xB8, 0x0B, 0x00, 0x00,
		// Alarm Mask 2000 with Soft Key Mask 3001
		0xD0, 0x07, 0x02, 0x00, 0xB9, 0x0B, 0x00, 0x00, 0x00, 0x00,
		// Soft Key Masks 3000 and 3001
		0xB8, 0x0B, 0x04, 0x00, 0x00, 0x00,
		0xB9, 0x0B, 0x04, 0x00, 0x00, 0x00
	};
	// clang-format on
	ASSERT_NE(nullptr, connect_client(0x3F, pool));

	ASSERT_TRUE(change_active_mask(0x3F, 2000));
	drain_client_bus();
	window.run_posted();
	const auto alarmStatus = read_all_from_server(0xFE);
	ASSERT_FALSE(alarmStatus.empty());
	EXPECT_EQ(2000, word_at(alarmStatus.front(), 2));
	EXPECT_EQ(3001, word_at(alarmStatus.front(), 4));

	ASSERT_TRUE(change_active_mask(0x3F, 1000));
	drain_client_bus();
	window.run_posted();
	const auto dataStatus = read_all_from_server(0xFE);
	ASSERT_FALSE(dataStatus.empty());
	EXPECT_EQ(1000, word_at(dataStatus.front(), 2));
	EXPECT_EQ(3000, word_at(dataStatus.front(), 4));
}

TEST_F(VTCoreBusTests, AHiddenSoftKeyMaskIsReportedOnlyWhenItsAlarmIsShown)
{
	ASSERT_NE(nullptr, connect_client(0x51));
	window.posted.clear();

	// Give hidden Alarm Mask 2000 Soft Key Mask 3000, then activate it before the display catches up.
	send(0x51, { 0xAE, 0x02, 0xD0, 0x07, 0xB8, 0x0B, 0xFF, 0xFF });
	send(0x51, { 0xAD, 0x00, 0x00, 0xD0, 0x07, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([this] { return 2U <= window.posted.size(); }));
	drain_client_bus();
	window.run_posted();

	const auto status = read_all_from_server(0xFE);
	ASSERT_FALSE(status.empty());
	EXPECT_EQ(1U, status.size());
	EXPECT_EQ(2000, word_at(status.front(), 2));
	EXPECT_EQ(3000, word_at(status.front(), 4));
}

TEST_F(VTCoreBusTests, ChangingTheShownSoftKeyMaskRedrawsTheSoftKeys)
{
	const auto workingSet = connect_client(0x38);
	ASSERT_NE(nullptr, workingSet);
	window.calls.clear();
	window.posted.clear();

	send(0x38, { 0xAE, 0x01, 0xE8, 0x03, 0xB8, 0x0B, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([this] { return !window.posted.empty(); }));
	EXPECT_EQ(0U, window.count("show_active_soft_key_mask"));
	window.run_posted();

	EXPECT_EQ(1U, window.count("show_active_soft_key_mask", workingSet));
	EXPECT_EQ((std::vector<std::uint32_t>{ 1 }), window.values_of("show_active_soft_key_mask"));
}

TEST_F(VTCoreBusTests, AnInputTheWorkingSetOpensIsOpenedAfterTheCommand)
{
	const auto workingSet = connect_client(0x3A, INPUT_POOL);
	ASSERT_NE(nullptr, workingSet);
	window.calls.clear();
	window.posted.clear();

	send(0x3A, { 0xA2, 0x89, 0x13, 0x00, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([this] { return !window.posted.empty(); }));
	EXPECT_EQ(0U, window.count("open_input"));
	window.run_posted();

	EXPECT_EQ(1U, window.count("open_input", workingSet));
	EXPECT_EQ((std::vector<std::uint32_t>{ 5001 }), window.values_of("open_input"));
	// A container the command showed is drawn before the input opens
	const auto repainted = window.index_of("repaint_data_and_soft_key_mask", nullptr);
	EXPECT_LE(0, repainted);
	EXPECT_LT(repainted, window.index_of("open_input", workingSet));
}

TEST_F(VTCoreBusTests, AnInputClosedByEscBeforeItOpensIsNotOpened)
{
	const auto workingSet = connect_client(0x48, INPUT_POOL);
	ASSERT_NE(nullptr, workingSet);
	window.calls.clear();
	window.posted.clear();
	isobus::CANMessageFrame response = {};

	send(0x48, { 0xA2, 0x89, 0x13, 0x00, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([this] { return !window.posted.empty(); }));
	send(0x48, { 0x92, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([&] { return read_from_server(0x92, response); }));
	window.run_posted();

	EXPECT_EQ(0U, window.count("open_input"));
	EXPECT_EQ(isobus::NULL_OBJECT_ID, workingSet->get_object_open_for_input());
}

TEST_F(VTCoreBusTests, AnInputWithoutAnEditorIsOnlySelected)
{
	const auto workingSet = connect_client(0x3A, INPUT_POOL);
	ASSERT_NE(nullptr, workingSet);

	// An Input List without items has nothing to open
	send(0x3A, { 0xA2, 0x88, 0x13, 0x00, 0xFF, 0xFF, 0xFF, 0xFF });
	isobus::CANMessageFrame response = {};
	ASSERT_TRUE(pump_until([&] { return read_from_server(0xA2, response); }));
	EXPECT_EQ(1, response.data[3]);
	EXPECT_EQ(0, response.data[4]);
	EXPECT_EQ(isobus::NULL_OBJECT_ID, workingSet->get_object_open_for_input());

	// So another input can still be opened
	send(0x3A, { 0xA2, 0x89, 0x13, 0x00, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([&] { return read_from_server(0xA2, response); }));
	EXPECT_EQ(0x89, response.data[1]);
	EXPECT_EQ(2, response.data[3]);
	EXPECT_EQ(0, response.data[4]);
	EXPECT_EQ(5001, workingSet->get_object_open_for_input());
}

TEST_F(VTCoreBusTests, TheFirstEnabledInputFieldIsFoundInChildOrder)
{
	const auto workingSet = connect_client(0x40, FIRST_INPUT_POOL);
	ASSERT_NE(nullptr, workingSet);

	// The pointer loop ends, and the hidden container and NULL-item list are skipped
	EXPECT_EQ(5001, VTCore::find_first_input(workingSet, 1000));

	// A shown container comes first in child order
	std::static_pointer_cast<isobus::Container>(workingSet->get_object_by_id(3001))->set_hidden(false);
	EXPECT_EQ(5002, VTCore::find_first_input(workingSet, 1000));

	// A disabled field is skipped
	std::static_pointer_cast<isobus::InputList>(workingSet->get_object_by_id(5002))->set_option(isobus::InputList::Options::Enabled, false);
	EXPECT_EQ(5001, VTCore::find_first_input(workingSet, 1000));
	std::static_pointer_cast<isobus::InputList>(workingSet->get_object_by_id(5001))->set_option(isobus::InputList::Options::Enabled, false);
	EXPECT_EQ(isobus::NULL_OBJECT_ID, VTCore::find_first_input(workingSet, 1000));

	// Only a data mask has a first input field
	EXPECT_EQ(isobus::NULL_OBJECT_ID, VTCore::find_first_input(workingSet, 3002));
	EXPECT_EQ(isobus::NULL_OBJECT_ID, VTCore::find_first_input(workingSet, isobus::NULL_OBJECT_ID));
}

TEST_F(VTCoreBusTests, OnlyTheShownItemOfAnOutputListIsSearched)
{
	const auto workingSet = connect_client(0x61, OUTPUT_LIST_INPUT_POOL);
	ASSERT_NE(nullptr, workingSet);
	const auto variable = std::static_pointer_cast<isobus::NumberVariable>(workingSet->get_object_by_id(9000));

	// The variable picks the Container, so the list in the first item is skipped
	EXPECT_EQ(5001, VTCore::find_first_input(workingSet, 1000));
	variable->set_value(0);
	EXPECT_EQ(5000, VTCore::find_first_input(workingSet, 1000));

	// An index past the end shows nothing
	variable->set_value(255);
	EXPECT_EQ(5002, VTCore::find_first_input(workingSet, 1000));
}

TEST_F(VTCoreBusTests, AnInputListWithNoItemIsNotTheFirstInputField)
{
	const auto workingSet = connect_client(0x60, INPUT_POOL);
	ASSERT_NE(nullptr, workingSet);
	EXPECT_EQ(5001, VTCore::find_first_input(workingSet, 1000));
}

TEST_F(VTCoreBusTests, AnInputListWithOnlyNullItemsIsOnlySelected)
{
	const auto workingSet = connect_client(0x3C, NULL_ITEM_POOL);
	ASSERT_NE(nullptr, workingSet);

	send(0x3C, { 0xA2, 0x88, 0x13, 0x00, 0xFF, 0xFF, 0xFF, 0xFF });
	isobus::CANMessageFrame response = {};
	ASSERT_TRUE(pump_until([&] { return read_from_server(0xA2, response); }));
	EXPECT_EQ(1, response.data[3]);
	EXPECT_EQ(0, response.data[4]);
	EXPECT_EQ(isobus::NULL_OBJECT_ID, workingSet->get_object_open_for_input());
}

TEST_F(VTCoreBusTests, AnInputAnotherWorkingSetsAlarmHidesBeforeItOpensIsClosed)
{
	const auto inputWorkingSet = connect_client(0x3D, INPUT_POOL);
	const auto alarmWorkingSet = connect_client(0x3E);
	ASSERT_NE(nullptr, inputWorkingSet);
	ASSERT_NE(nullptr, alarmWorkingSet);
	ASSERT_EQ(inputWorkingSet, core.get_active_working_set());
	window.calls.clear();

	// The alarm is queued first, so the input is still on screen when the VT answers
	ASSERT_TRUE(change_active_mask(0x3E, 2000));
	send(0x3D, { 0xA2, 0x89, 0x13, 0x00, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([this] { return 2U <= window.posted.size(); }));
	drain_client_bus();
	window.run_posted();

	EXPECT_EQ(alarmWorkingSet, core.get_active_working_set());
	EXPECT_EQ(0U, window.count("open_input"));
	isobus::CANMessageFrame esc = {};
	ASSERT_TRUE(pump_until([&] { return read_from_server(0x04, esc); }));
	EXPECT_EQ(0x3D, destination_of(esc));
	EXPECT_EQ(0x89, esc.data[1]);
	EXPECT_EQ(0x13, esc.data[2]);
	// So the working set can open an input again once it is back
	EXPECT_EQ(isobus::NULL_OBJECT_ID, inputWorkingSet->get_object_open_for_input());
}

TEST_F(VTCoreBusTests, AnInputTheWorkingSetOnlySelectsIsNotOpened)
{
	const auto workingSet = connect_client(0x3B, INPUT_POOL);
	ASSERT_NE(nullptr, workingSet);
	window.calls.clear();
	window.posted.clear();

	send(0x3B, { 0xA2, 0x88, 0x13, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([this] { return !window.posted.empty(); }));
	window.run_posted();

	EXPECT_EQ(0U, window.count("open_input"));
	EXPECT_EQ(5000, workingSet->get_object_focus());
}

TEST_F(VTCoreBusTests, AMaskChangeQueuedBeforeThePoolWasDeletedIsIgnored)
{
	const auto workingSet = connect_client(0x3E);
	ASSERT_NE(nullptr, workingSet);
	ASSERT_TRUE(change_active_mask(0x3E, 2000));

	send(0x3E, { 0xB2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([&] { return 1U <= window.count("on_working_set_disconnect", workingSet); }));
	window.calls.clear();
	window.run_posted();

	EXPECT_EQ(0U, window.count("show_active_mask"));
	EXPECT_EQ(0U, window.count("set_alarm_sound"));
}

TEST_F(VTCoreBusTests, TheEndOfAnUnselectableWorkingSetsAlarmClearsTheScreen)
{
	core.get_settings().version = isobus::VirtualTerminalBase::VTVersion::Version6;
	Bytes unselectablePool = TEST_POOL;
	unselectablePool.at(4) = 0x00;
	const auto workingSet = connect_client(0x39, unselectablePool);
	ASSERT_NE(nullptr, workingSet);
	ASSERT_EQ(nullptr, core.get_active_working_set());

	ASSERT_TRUE(change_active_mask(0x39, 2000));
	window.run_posted();
	ASSERT_EQ(workingSet, core.get_active_working_set());
	window.calls.clear();

	ASSERT_TRUE(change_active_mask(0x39, 1000));
	window.run_posted();

	EXPECT_EQ(nullptr, core.get_active_working_set());
	const auto cleared = window.index_of("working_set_cleared", nullptr);
	EXPECT_LE(0, cleared);
	EXPECT_LT(cleared, window.index_of("update_ack_button_visibility", nullptr));
}

TEST_F(VTCoreBusTests, AnEscReturnsTheAbortedObjectId)
{
	const auto workingSet = connect_client(0x35);
	ASSERT_NE(nullptr, workingSet);
	window.abortedObjectID = 3;
	isobus::CANMessageFrame response = {};

	send(0x35, { 0x92, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });

	ASSERT_TRUE(pump_until([&] { return read_from_server(0x92, response); }));
	EXPECT_EQ(3, response.data[1]);
	EXPECT_EQ(0, response.data[2]);
	EXPECT_EQ(0, response.data[3]);
}

TEST_F(VTCoreBusTests, AHeldButtonRepeatsEvery200Milliseconds)
{
	const auto workingSet = connect_client(0x41);
	ASSERT_NE(nullptr, workingSet);
	drain_client_bus();
	freeze_clock();

	core.set_button_held(workingSet, 5, 1000, 1, VTCore::HeldKind::Button);
	clock.advance_ms(199);
	core.repeat_held_buttons();
	EXPECT_TRUE(read_all_from_server(0x01).empty());

	clock.advance_ms(1);
	core.repeat_held_buttons();
	const auto repeated = read_all_from_server(0x01);
	ASSERT_EQ(1U, repeated.size());
	EXPECT_EQ(0x41, destination_of(repeated.front()));
	EXPECT_EQ(2, repeated.front().data[1]);
	EXPECT_EQ(5, repeated.front().data[2]);
	EXPECT_EQ(1000, repeated.front().data[4] | (repeated.front().data[5] << 8));

	clock.advance_ms(199);
	core.repeat_held_buttons();
	EXPECT_TRUE(read_all_from_server(0x01).empty());

	clock.advance_ms(1);
	core.repeat_held_buttons();
	EXPECT_EQ(1U, read_all_from_server(0x01).size());

	clock.advance_ms(150);
	core.set_button_held(workingSet, 5, 1000, 1, VTCore::HeldKind::Button);
	clock.advance_ms(199);
	core.repeat_held_buttons();
	EXPECT_TRUE(read_all_from_server(0x01).empty());

	clock.advance_ms(1);
	core.repeat_held_buttons();
	EXPECT_EQ(1U, read_all_from_server(0x01).size());
}

TEST_F(VTCoreBusTests, AReleasedButtonStopsRepeating)
{
	const auto workingSet = connect_client(0x42);
	ASSERT_NE(nullptr, workingSet);
	drain_client_bus();
	freeze_clock();

	core.set_button_held(workingSet, 6, 1000, 1, VTCore::HeldKind::Button);
	core.release_held_buttons(VTCore::HeldKind::Button, VTCore::ReleaseReason::Released);
	const auto released = read_all_from_server(0x01);
	ASSERT_EQ(1U, released.size());
	EXPECT_EQ(0, released.front().data[1]);
	EXPECT_EQ(6, released.front().data[2]);

	clock.advance_ms(200);
	core.repeat_held_buttons();
	EXPECT_TRUE(read_all_from_server(0x01).empty());
}

TEST_F(VTCoreBusTests, AnAbortedPressIsSentAsAbortedFromVersion4)
{
	const auto workingSet = connect_client(0x43);
	ASSERT_NE(nullptr, workingSet);
	drain_client_bus();

	core.get_settings().version = isobus::VirtualTerminalBase::VTVersion::Version3;
	core.set_button_held(workingSet, 5, 1000, 1, VTCore::HeldKind::Button);
	core.release_held_buttons(VTCore::HeldKind::Button, VTCore::ReleaseReason::Aborted);
	const auto version3 = read_all_from_server(0x01);
	ASSERT_EQ(1U, version3.size());
	EXPECT_EQ(0, version3.front().data[1]);

	core.get_settings().version = isobus::VirtualTerminalBase::VTVersion::Version4;
	core.set_button_held(workingSet, 5, 1000, 1, VTCore::HeldKind::Button);
	core.release_held_buttons(VTCore::HeldKind::Button, VTCore::ReleaseReason::Aborted);
	const auto version4 = read_all_from_server(0x01);
	ASSERT_EQ(1U, version4.size());
	EXPECT_EQ(3, version4.front().data[1]);
}

TEST_F(VTCoreBusTests, AnAbortedPressIsSentAsReleasedToAClientBelowVersion4)
{
	const auto version2 = connect_client(0x69, TEST_POOL, 0xFF);
	const auto version3 = connect_client(0x6A, TEST_POOL, 3);
	const auto version4 = connect_client(0x6E, TEST_POOL, 4);
	ASSERT_NE(nullptr, version2);
	ASSERT_NE(nullptr, version3);
	ASSERT_NE(nullptr, version4);
	drain_client_bus();

	core.set_button_held(version2, 5, 1000, 1, VTCore::HeldKind::Button);
	core.set_button_held(version3, 5, 1000, 1, VTCore::HeldKind::Button);
	core.set_button_held(version4, 5, 1000, 1, VTCore::HeldKind::Button);
	core.release_held_buttons(VTCore::HeldKind::Button, VTCore::ReleaseReason::Aborted);

	const auto released = read_all_from_server(0x01);
	ASSERT_EQ(3U, released.size());
	EXPECT_EQ(0x69, destination_of(released.at(0)));
	EXPECT_EQ(0, released.at(0).data[1]);
	EXPECT_EQ(0x6A, destination_of(released.at(1)));
	EXPECT_EQ(0, released.at(1).data[1]);
	EXPECT_EQ(0x6E, destination_of(released.at(2)));
	EXPECT_EQ(3, released.at(2).data[1]);
}

TEST_F(VTCoreBusTests, ReleasingAButtonKeepsTheSoftKeyHeld)
{
	const auto workingSet = connect_client(0x62);
	ASSERT_NE(nullptr, workingSet);
	drain_client_bus();
	freeze_clock();
	core.set_button_held(workingSet, 5, 1000, 1, VTCore::HeldKind::Button);
	core.set_button_held(workingSet, 3001, 1000, 1, VTCore::HeldKind::SoftKey);

	core.release_held_buttons(VTCore::HeldKind::Button, VTCore::ReleaseReason::Released);
	const auto released = read_all_from_server(0x01);
	ASSERT_EQ(1U, released.size());
	EXPECT_EQ(0, released.front().data[1]);
	EXPECT_EQ(5, released.front().data[2]);

	clock.advance_ms(200);
	core.repeat_held_buttons();
	const auto repeated = read_all_from_server(0x00);
	ASSERT_EQ(1U, repeated.size());
	EXPECT_EQ(2, repeated.front().data[1]);
	EXPECT_EQ(3001, word_at(repeated.front(), 2));

	core.release_held_buttons(VTCore::HeldKind::SoftKey, VTCore::ReleaseReason::Released);
	const auto softKeyReleased = read_all_from_server(0x00);
	ASSERT_EQ(1U, softKeyReleased.size());
	EXPECT_EQ(0, softKeyReleased.front().data[1]);
	EXPECT_EQ(3001, word_at(softKeyReleased.front(), 2));
}

TEST_F(VTCoreBusTests, TheAckKeyKeepsItsPressDestinationAndMask)
{
	const auto first = connect_client(0x44);
	const auto second = connect_client(0x45);
	ASSERT_NE(nullptr, first);
	ASSERT_NE(nullptr, second);
	ASSERT_EQ(first, core.get_active_working_set());
	const auto index = std::find(window.drawnWorkingSets.begin(), window.drawnWorkingSets.end(), second) - window.drawnWorkingSets.begin();
	drain_client_bus();

	core.send_alarm_ack_command(isobus::VirtualTerminalBase::KeyActivationCode::ButtonPressedOrLatched);
	core.change_selected_working_set(static_cast<std::uint8_t>(index));
	ASSERT_EQ(second, core.get_active_working_set());
	core.send_alarm_ack_command(isobus::VirtualTerminalBase::KeyActivationCode::ButtonUnlatchedOrReleased);

	const auto frames = read_all_from_server(0x00);
	ASSERT_EQ(2U, frames.size());
	for (std::size_t i = 0; i < frames.size(); i++)
	{
		EXPECT_EQ(0 == i ? 1 : 0, frames.at(i).data[1]);
		EXPECT_EQ(0xFFFF, frames.at(i).data[2] | (frames.at(i).data[3] << 8));
		EXPECT_EQ(1000, frames.at(i).data[4] | (frames.at(i).data[5] << 8));
		EXPECT_EQ(0, frames.at(i).data[6]);
		EXPECT_EQ(0x44, destination_of(frames.at(i)));
	}

	core.send_alarm_ack_command(isobus::VirtualTerminalBase::KeyActivationCode::ButtonPressedOrLatched);
	ASSERT_TRUE(change_active_mask(0x45, 2000));
	core.send_alarm_ack_command(isobus::VirtualTerminalBase::KeyActivationCode::ButtonUnlatchedOrReleased);

	const auto afterMaskChange = read_all_from_server(0x00);
	ASSERT_EQ(2U, afterMaskChange.size());
	EXPECT_EQ(0, afterMaskChange.back().data[1]);
	EXPECT_EQ(1000, afterMaskChange.back().data[4] | (afterMaskChange.back().data[5] << 8));
	EXPECT_EQ(0x45, destination_of(afterMaskChange.back()));

	core.send_alarm_ack_command(isobus::VirtualTerminalBase::KeyActivationCode::ButtonUnlatchedOrReleased);
	EXPECT_TRUE(read_all_from_server(0x00).empty());
}

TEST_F(VTCoreBusTests, AMaskChangeWhileHeldRepeatsTheOldMaskUntilReleased)
{
	const auto workingSet = connect_client(0x46);
	ASSERT_NE(nullptr, workingSet);
	core.set_button_held(workingSet, 3001, 1000, 1, VTCore::HeldKind::SoftKey);
	ASSERT_TRUE(change_active_mask(0x46, 2000));
	freeze_clock();

	clock.advance_ms(200);
	core.repeat_held_buttons();
	const auto repeated = read_all_from_server(0x00);
	ASSERT_EQ(1U, repeated.size());
	EXPECT_EQ(2, repeated.front().data[1]);
	EXPECT_EQ(1000, repeated.front().data[4] | (repeated.front().data[5] << 8));
	EXPECT_EQ(0x46, destination_of(repeated.front()));

	drain_client_bus();
	window.run_posted();
	clock.advance_ms(1000);
	core.update();
	const auto status = read_all_from_server(0xFE);
	ASSERT_FALSE(status.empty());
	EXPECT_EQ(2000, status.back().data[2] | (status.back().data[3] << 8));

	core.release_held_buttons(VTCore::HeldKind::SoftKey, VTCore::ReleaseReason::Released);
	const auto released = read_all_from_server(0x00);
	ASSERT_EQ(1U, released.size());
	EXPECT_EQ(0, released.front().data[1]);
	EXPECT_EQ(1000, released.front().data[4] | (released.front().data[5] << 8));
	EXPECT_EQ(0x46, destination_of(released.front()));
}

TEST_F(VTCoreBusTests, IdentifyVtIsSkippedWhileAnAlarmIsShown)
{
	const auto workingSet = connect_client(0x47);
	ASSERT_NE(nullptr, workingSet);
	core.identify_vt();
	EXPECT_EQ(1U, window.count("identify_vt"));

	ASSERT_TRUE(change_active_mask(0x47, 2000));
	window.run_posted();
	window.calls.clear();

	core.identify_vt();

	EXPECT_EQ(0U, window.count("identify_vt"));
}

TEST_F(VTCoreBusTests, AnUploadedPoolIsParsedShownAndStored)
{
	constexpr std::uint8_t ADDRESS = 0x40;
	Bytes transfer = { 0x11 };
	transfer.insert(transfer.end(), TEST_POOL.begin(), TEST_POOL.end());
	const auto size = static_cast<std::uint32_t>(transfer.size());
	isobus::CANMessageFrame response = {};

	ASSERT_TRUE(start_client(ADDRESS));
	send(ADDRESS, { 0xC0, 0xFF, static_cast<std::uint8_t>(size), static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>(size >> 16), static_cast<std::uint8_t>(size >> 24), 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([&] { return read_from_server(0xC0, response); }));
	EXPECT_EQ(ADDRESS, destination_of(response));
	EXPECT_EQ(0, response.data[2]);

	ASSERT_TRUE(send_over_tp(ADDRESS, transfer));

	EXPECT_FALSE(core.has_loaded_object_pool());
	window.calls.clear();
	bool transferRunning = true;
	// The server queues the finished transfer after it sent the acknowledgement
	ASSERT_TRUE(pump_until([&] {
		transferRunning = core.update_object_pool_transfers();
		return 1U <= window.count("update_drawn_working_sets");
	}));
	EXPECT_FALSE(transferRunning);
	EXPECT_EQ(1U, window.count("update_drawn_working_sets"));
	EXPECT_TRUE(core.update_object_pool_transfers());
	EXPECT_EQ(1U, window.count("update_drawn_working_sets"));

	send(ADDRESS, { 0x12, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([&] { return read_from_server(0x12, response); }));
	EXPECT_EQ(ADDRESS, destination_of(response));
	EXPECT_EQ(0, response.data[1]);
	EXPECT_EQ(0, response.data[6]);
	ASSERT_TRUE(pump_until([this] { return core.has_loaded_object_pool() && (nullptr != core.get_active_working_set()); }));
	EXPECT_EQ(ADDRESS, core.get_active_working_set()->get_control_function()->get_address());
	EXPECT_EQ(1U, window.count("show_active_mask", core.get_active_working_set()));

	std::array<std::uint8_t, 8> store = { 0xD0 };
	std::copy(LABEL_7.begin(), LABEL_7.end(), store.begin() + 1);
	send(ADDRESS, store);
	ASSERT_TRUE(pump_until([&] { return read_from_server(0xD0, response); }));
	EXPECT_EQ(ADDRESS, destination_of(response));
	EXPECT_EQ(0, response.data[5]);

	const isobus::NAME name = client_name(ADDRESS);
	const auto versions = core.get_versions(name);
	ASSERT_EQ(1U, versions.size());
	EXPECT_EQ(LABEL_7, Bytes(versions.front().begin(), versions.front().end()));
	EXPECT_EQ(TEST_POOL, core.load_version(LABEL_7, name));
}

class VTCoreTouchTests : public VTCoreBusTests
{
protected:
	using Messages = std::vector<std::array<std::uint16_t, 4>>;

	bool connect_touched_client(std::uint8_t address, std::uint8_t version = 5)
	{
		workingSet = connect_client(address, TEST_POOL, version);
		return nullptr != workingSet;
	}

	void press(std::uint16_t x, std::uint16_t y)
	{
		core.press_pointing_event(workingSet, workingSet->get_object_by_id(1000), x, y);
	}

	void touch(std::uint16_t objectID)
	{
		core.focus_touched_object(workingSet, workingSet->get_object_by_id(objectID), false);
	}

	// Each Pointing Event as destination, touch state, X and Y
	Messages read_pointing_events()
	{
		Messages messages;

		for (const auto &frame : read_all_from_server(0x02))
		{
			messages.push_back({ destination_of(frame), frame.data[5], word_at(frame, 1), word_at(frame, 3) });
		}
		return messages;
	}

	// Each VT Select Input Object as destination, object ID, selected and open for input
	Messages read_selections()
	{
		Messages messages;

		for (const auto &frame : read_all_from_server(0x03))
		{
			messages.push_back({ destination_of(frame), word_at(frame, 1), frame.data[3], frame.data[4] });
		}
		return messages;
	}

	WorkingSetPtr workingSet;
};

TEST_F(VTCoreTouchTests, AHeldTouchRepeatsEvery200Milliseconds)
{
	ASSERT_TRUE(connect_touched_client(0x48));
	freeze_clock();

	press(100, 300);
	EXPECT_EQ((Messages{ { 0x48, 1, 100, 300 } }), read_pointing_events());

	clock.advance_ms(199);
	core.repeat_pointing_event();
	EXPECT_TRUE(read_pointing_events().empty());

	clock.advance_ms(1);
	core.repeat_pointing_event();
	EXPECT_EQ((Messages{ { 0x48, 2, 100, 300 } }), read_pointing_events());

	clock.advance_ms(199);
	core.repeat_pointing_event();
	EXPECT_TRUE(read_pointing_events().empty());
}

TEST_F(VTCoreTouchTests, ATouchIsReleasedOnlyOnce)
{
	ASSERT_TRUE(connect_touched_client(0x49));
	freeze_clock();
	press(100, 300);
	read_pointing_events();

	core.release_pointing_event();
	EXPECT_EQ((Messages{ { 0x49, 0, 100, 300 } }), read_pointing_events());

	core.release_pointing_event();
	clock.advance_ms(200);
	core.repeat_pointing_event();
	EXPECT_TRUE(read_pointing_events().empty());
}

TEST_F(VTCoreTouchTests, DeletingTheTouchedPoolEndsTheTouch)
{
	ASSERT_TRUE(connect_touched_client(0x4A));
	press(100, 300);
	read_pointing_events();

	send(0x4A, { 0xB2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([this] { return 1U <= window.count("on_working_set_disconnect", workingSet); }));
	freeze_clock();
	clock.advance_ms(200);
	core.repeat_pointing_event();

	EXPECT_TRUE(read_pointing_events().empty());
}

TEST_F(VTCoreTouchTests, TouchingAnotherButtonMovesTheFocus)
{
	ASSERT_TRUE(connect_touched_client(0x4B));

	touch(4000);
	EXPECT_EQ((Messages{ { 0x4B, 4000, 1, 0 } }), read_selections());

	touch(4000);
	EXPECT_TRUE(read_selections().empty());

	touch(4001);
	EXPECT_EQ((Messages{ { 0x4B, 4000, 0, 0 }, { 0x4B, 4001, 1, 0 } }), read_selections());
	EXPECT_EQ(4001, workingSet->get_object_focus());
}

TEST_F(VTCoreTouchTests, DroppingTheTouchedFocusDeselectsTheObject)
{
	ASSERT_TRUE(connect_touched_client(0x4C));
	touch(4000);
	read_selections();

	core.drop_touched_focus(workingSet, isobus::NULL_OBJECT_ID);

	EXPECT_EQ((Messages{ { 0x4C, 4000, 0, 0 } }), read_selections());
	EXPECT_EQ(isobus::NULL_OBJECT_ID, workingSet->get_object_focus());
}

TEST_F(VTCoreTouchTests, AnAlreadyReportedDeselectionIsNotSentAgain)
{
	ASSERT_TRUE(connect_touched_client(0x4D));
	touch(4000);
	read_selections();

	core.drop_touched_focus(workingSet, 4000);

	EXPECT_TRUE(read_selections().empty());
	EXPECT_EQ(isobus::NULL_OBJECT_ID, workingSet->get_object_focus());
}

TEST_F(VTCoreTouchTests, AFocusSetByTheWorkingSetIsKept)
{
	ASSERT_TRUE(connect_touched_client(0x4E));
	touch(4000);
	read_selections();
	workingSet->set_object_focus(4001);

	core.drop_touched_focus(workingSet, isobus::NULL_OBJECT_ID);

	EXPECT_TRUE(read_selections().empty());
	EXPECT_EQ(4001, workingSet->get_object_focus());
}

TEST_F(VTCoreTouchTests, AVersion3VTDoesNotFocusATouchedButton)
{
	ASSERT_TRUE(connect_touched_client(0x4F));
	core.get_settings().version = isobus::VirtualTerminalBase::VTVersion::Version3;

	touch(4000);

	EXPECT_TRUE(read_selections().empty());
	EXPECT_EQ(isobus::NULL_OBJECT_ID, workingSet->get_object_focus());
}

TEST_F(VTCoreTouchTests, ATouchedButtonOfAVersion3ClientIsNotFocused)
{
	ASSERT_TRUE(connect_touched_client(0x6C, 3));

	touch(4000);

	EXPECT_TRUE(read_selections().empty());
	EXPECT_EQ(isobus::NULL_OBJECT_ID, workingSet->get_object_focus());
}

class VTCoreLanguageTests : public VTCoreBusTests
{
protected:
	void SetUp() override
	{
		VTCoreBusTests::SetUp();
		core.get_settings().version = isobus::VirtualTerminalBase::VTVersion::Version6;
	}

	// Working Set 0 and Data Mask 1000, with the raw bytes of the Working Set's language list (2 per code), and a
	// Working Set Special Controls object with the raw bytes of its language and country pairs (4 per pair) if given
	static Bytes pool_with_languages(const std::string &workingSetLanguages, const std::optional<std::string> &specialControlsPairs = std::nullopt)
	{
		Bytes pool = { 0x00, 0x00, 0x00, 0x00, 0x01, 0xE8, 0x03, 0x00, 0x00, static_cast<std::uint8_t>(workingSetLanguages.size() / 2) };

		pool.insert(pool.end(), workingSetLanguages.begin(), workingSetLanguages.end());
		pool.insert(pool.end(), { 0xE8, 0x03, 0x01, 0x00, 0xFF, 0xFF, 0x00, 0x00 });
		if (specialControlsPairs)
		{
			const auto bytesToFollow = static_cast<std::uint8_t>(5 + specialControlsPairs->size());

			// Object 5000, type 47, no Colour Map or Colour Palette
			pool.insert(pool.end(), { 0x88, 0x13, 0x2F, bytesToFollow, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, static_cast<std::uint8_t>(specialControlsPairs->size() / 4) });
			pool.insert(pool.end(), specialControlsPairs->begin(), specialControlsPairs->end());
		}
		return pool;
	}
};

TEST_F(VTCoreLanguageTests, TheLanguagesOfAllWorkingSetsAreCombined)
{
	ASSERT_NE(nullptr, connect_client(0x50, pool_with_languages("ende")));
	ASSERT_NE(nullptr, connect_client(0x51, pool_with_languages("fren")));

	EXPECT_EQ((std::set<std::string>{ "de", "en", "fr" }), core.get_working_set_languages());
}

TEST_F(VTCoreLanguageTests, TheSpecialControlsPairsReplaceTheWorkingSetLanguages)
{
	// A pair with two spaces as its country has no country
	ASSERT_NE(nullptr, connect_client(0x52, pool_with_languages("en", "deDEfr  ")));

	EXPECT_EQ((std::set<std::string>{ "de-DE", "fr" }), core.get_working_set_languages());
}

TEST_F(VTCoreLanguageTests, AVersion5VTIgnoresTheSpecialControlsPairs)
{
	core.get_settings().version = isobus::VirtualTerminalBase::VTVersion::Version5;
	ASSERT_NE(nullptr, connect_client(0x5A, pool_with_languages("en", "deDE")));

	EXPECT_EQ((std::set<std::string>{ "en" }), core.get_working_set_languages());
}

TEST_F(VTCoreLanguageTests, TheLanguageIsLowerCaseAndTheCountryUpperCase)
{
	ASSERT_NE(nullptr, connect_client(0x53, pool_with_languages("DE")));
	ASSERT_NE(nullptr, connect_client(0x54, pool_with_languages("", "ENus")));

	EXPECT_EQ((std::set<std::string>{ "de", "en-US" }), core.get_working_set_languages());
}

TEST_F(VTCoreLanguageTests, CodesThatAreNotTwoLettersAreLeftOut)
{
	ASSERT_NE(nullptr, connect_client(0x55, pool_with_languages(std::string("en\xFF\xFF"
	                                                                        "d1  ",
	                                                                        8))));
	ASSERT_NE(nullptr, connect_client(0x56, pool_with_languages("", std::string("de\xFF\xFF"
	                                                                            "1xUSfr1x",
	                                                                            12))));

	EXPECT_EQ((std::set<std::string>{ "de", "en", "fr" }), core.get_working_set_languages());
}

TEST_F(VTCoreLanguageTests, ASpecialControlsObjectWithoutPairsLeavesTheWorkingSetLanguages)
{
	ASSERT_NE(nullptr, connect_client(0x57, pool_with_languages("es", std::string())));

	EXPECT_EQ((std::set<std::string>{ "es" }), core.get_working_set_languages());
}

TEST_F(VTCoreLanguageTests, AWorkingSetWithoutAnObjectPoolHasNoLanguages)
{
	ASSERT_TRUE(start_client(0x58));
	ASSERT_NE(nullptr, connect_client(0x59, pool_with_languages("it")));

	EXPECT_EQ((std::set<std::string>{ "it" }), core.get_working_set_languages());
}

TEST_F(VTCoreBusTests, ARejectedPoolTellsTheOperatorWhy)
{
	// Data Mask 1000 gets an object type that doesn't exist
	Bytes faultyPool = TEST_POOL;
	faultyPool[12] = 0x7F;
	ASSERT_TRUE(start_client(0x5A));
	ASSERT_TRUE(start_pool_transfer(0x5A, faultyPool, faultyPool.size()));

	send(0x5A, { 0x12, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([&] { return 1U == window.count("show_operator_notice"); }));

	EXPECT_EQ(static_cast<std::uint32_t>(VTCoreWindow::OperatorNotice::ObjectPoolRejected), window.values_of("show_operator_notice").front());
	EXPECT_EQ(0x01, window.lastNoticeErrorCodes);
	EXPECT_EQ(1000, window.lastNoticeFaultingObjectID);
}

TEST_F(VTCoreBusTests, ALostWorkingSetTellsTheOperator)
{
	const auto workingSet = connect_client(0x5B);
	ASSERT_NE(nullptr, workingSet);
	freeze_clock();

	clock.advance_ms(3100);
	ASSERT_TRUE(pump_until([&] { return 1U == window.count("on_working_set_disconnect", workingSet); }));

	EXPECT_EQ(1U, window.count("show_operator_notice", workingSet));
	EXPECT_EQ(static_cast<std::uint32_t>(VTCoreWindow::OperatorNotice::ConnectionLost), window.values_of("show_operator_notice").front());
}

TEST_F(VTCoreBusTests, AWorkingSetLostAfterDeletingItsPoolIsNoNotice)
{
	const auto workingSet = connect_client(0x5C);
	ASSERT_NE(nullptr, workingSet);
	send(0x5C, { 0xB2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
	ASSERT_TRUE(pump_until([&] { return 1U == window.count("on_working_set_disconnect", workingSet); }));
	freeze_clock();

	clock.advance_ms(3100);
	ASSERT_TRUE(pump_until([&] { return 2U == window.count("on_working_set_disconnect", workingSet); }));

	EXPECT_EQ(0U, window.count("show_operator_notice"));
}

TEST_F(VTCoreBusTests, AStoppedPoolTransferTellsTheOperatorOnce)
{
	ASSERT_TRUE(start_client(0x5D));
	ASSERT_TRUE(start_pool_transfer(0x5D, TEST_POOL, 20));
	freeze_clock();
	core.update_object_pool_transfers();

	clock.advance_ms(5900);
	core.update_object_pool_transfers();
	EXPECT_EQ(0U, window.count("show_operator_notice"));

	clock.advance_ms(200);
	core.update_object_pool_transfers();
	clock.advance_ms(10000);
	core.update_object_pool_transfers();

	EXPECT_EQ(1U, window.count("show_operator_notice"));
	EXPECT_EQ(static_cast<std::uint32_t>(VTCoreWindow::OperatorNotice::ObjectPoolTransferAborted), window.values_of("show_operator_notice").front());
}

TEST_F(VTCoreBusTests, ABrokenPoolTransferSessionTellsTheOperator)
{
	ASSERT_TRUE(start_client(0x5E));
	ASSERT_TRUE(break_pool_transfer(0x5E, TEST_POOL));
	freeze_clock();
	EXPECT_FALSE(core.update_object_pool_transfers());

	clock.advance_ms(6100);
	core.update_object_pool_transfers();

	ASSERT_EQ(1U, window.count("show_operator_notice"));
	EXPECT_EQ(static_cast<std::uint32_t>(VTCoreWindow::OperatorNotice::ObjectPoolTransferAborted), window.values_of("show_operator_notice").front());
}

TEST_F(VTCoreBusTests, ATransferredPoolWithoutItsEndTellsTheOperator)
{
	ASSERT_TRUE(start_client(0x5F));
	ASSERT_TRUE(start_pool_transfer(0x5F, TEST_POOL, TEST_POOL.size()));
	freeze_clock();
	core.update_object_pool_transfers();

	clock.advance_ms(6100);
	core.update_object_pool_transfers();

	ASSERT_EQ(1U, window.count("show_operator_notice"));
	EXPECT_EQ(static_cast<std::uint32_t>(VTCoreWindow::OperatorNotice::ObjectPoolTransferAborted), window.values_of("show_operator_notice").front());
}

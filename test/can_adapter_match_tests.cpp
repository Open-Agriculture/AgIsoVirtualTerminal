/*******************************************************************************
** @file       can_adapter_match_tests.cpp
** @author     AhmedWasmi
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "CANAdapterMatch.hpp"

#include <gtest/gtest.h>

class CANAdapterMatchTests : public ::testing::Test
{
protected:
	static isobus::CANDeviceInfo device(const std::string &name, const std::string &serial, bool isVirtual = false)
	{
		isobus::CANDeviceInfo info;
		info.name = name;
		info.serial = serial;
		info.description = "Adapter " + name;
		info.isVirtual = isVirtual;
		return info;
	}

	static SavedCANAdapter saved_by_serial(const std::string &name, const std::string &serial)
	{
		SavedCANAdapter saved;
		saved.name = name;
		saved.serial = serial;
		return saved;
	}

	static SavedCANAdapter saved_virtual(const std::string &name)
	{
		SavedCANAdapter saved;
		saved.name = name;
		saved.isVirtual = true;
		return saved;
	}
};

TEST_F(CANAdapterMatchTests, NothingSavedIsNotSet)
{
	EXPECT_FALSE(SavedCANAdapter().is_set());
	EXPECT_TRUE(saved_by_serial("0", "").is_set());
	EXPECT_TRUE(saved_by_serial("", "A").is_set());
}

TEST_F(CANAdapterMatchTests, RenumberedDeviceIsFoundBySerial)
{
	// The Leaf was channel 0 when it was picked; after plugging it in again, the virtual channels come first
	const std::vector<isobus::CANDeviceInfo> devices = { device("0", "", true), device("1", "", true), device("2", "73-30130-00685-0/26840") };
	isobus::CANDeviceInfo match;

	ASSERT_EQ(CANAdapterMatchResult::Found, find_saved_can_adapter(devices, saved_by_serial("0", "73-30130-00685-0/26840"), match));
	EXPECT_EQ("2", match.name);
}

TEST_F(CANAdapterMatchTests, MissingDeviceIsNotFound)
{
	const std::vector<isobus::CANDeviceInfo> devices = { device("0", "", true), device("1", "OTHER") };
	isobus::CANDeviceInfo match;

	EXPECT_EQ(CANAdapterMatchResult::NotFound, find_saved_can_adapter(devices, saved_by_serial("1", "LEAF"), match));
	EXPECT_EQ(CANAdapterMatchResult::NotFound, find_saved_can_adapter({}, saved_by_serial("1", "LEAF"), match));
}

TEST_F(CANAdapterMatchTests, SameSerialIsDecidedByName)
{
	const std::vector<isobus::CANDeviceInfo> devices = { device("0", "SAME"), device("1", "SAME") };
	isobus::CANDeviceInfo match;

	ASSERT_EQ(CANAdapterMatchResult::Found, find_saved_can_adapter(devices, saved_by_serial("1", "SAME"), match));
	EXPECT_EQ("1", match.name);
	// Neither has the saved name, so the VT can't tell which one was picked
	EXPECT_EQ(CANAdapterMatchResult::Ambiguous, find_saved_can_adapter(devices, saved_by_serial("2", "SAME"), match));
}

TEST_F(CANAdapterMatchTests, VirtualChannelOnlyMatchesVirtualChannel)
{
	// Channel 0 is now a real device without a readable serial, and the virtual channel moved to 1
	const std::vector<isobus::CANDeviceInfo> devices = { device("0", ""), device("1", "", true) };
	isobus::CANDeviceInfo match;

	ASSERT_EQ(CANAdapterMatchResult::Found, find_saved_can_adapter(devices, saved_virtual("1"), match));
	EXPECT_EQ("1", match.name);
	EXPECT_EQ(CANAdapterMatchResult::NotFound, find_saved_can_adapter(devices, saved_virtual("0"), match));
}

TEST_F(CANAdapterMatchTests, RealDeviceNeverMatchesVirtualChannel)
{
	// A real device whose serial couldn't be read is matched by name, but only among real devices
	const std::vector<isobus::CANDeviceInfo> devices = { device("0", "", true), device("1", "") };
	isobus::CANDeviceInfo match;

	EXPECT_EQ(CANAdapterMatchResult::NotFound, find_saved_can_adapter(devices, saved_by_serial("0", ""), match));
	ASSERT_EQ(CANAdapterMatchResult::Found, find_saved_can_adapter(devices, saved_by_serial("1", ""), match));
	EXPECT_EQ("1", match.name);
}

TEST_F(CANAdapterMatchTests, ChannelDriversMatchByName)
{
	// Two PCAN-USB with the same device ID: the channel decides
	const std::vector<isobus::CANDeviceInfo> devices = { device("81", "PCAN-USB/255"), device("82", "PCAN-USB/255") };
	SavedCANAdapter saved;
	saved.name = "82";
	saved.serial = "PCAN-USB/255";
	saved.matchBy = SavedCANAdapter::MatchBy::Name;
	isobus::CANDeviceInfo match;

	ASSERT_EQ(CANAdapterMatchResult::Found, find_saved_can_adapter(devices, saved, match));
	EXPECT_EQ("82", match.name);

	saved.name = "83";
	EXPECT_EQ(CANAdapterMatchResult::NotFound, find_saved_can_adapter(devices, saved, match));
}

TEST_F(CANAdapterMatchTests, APickedDeviceIsSavedWithAllItsFields)
{
	const SavedCANAdapter saved = make_saved_can_adapter(device("3", "", true), SavedCANAdapter::MatchBy::Serial);

	EXPECT_EQ("3", saved.name);
	EXPECT_EQ("", saved.serial);
	EXPECT_EQ("Adapter 3", saved.description);
	EXPECT_TRUE(saved.isVirtual);
	EXPECT_EQ(SavedCANAdapter::MatchBy::Serial, saved.matchBy);
	EXPECT_EQ(SavedCANAdapter::MatchBy::Name, make_saved_can_adapter(device("81", "PCAN-USB/1"), SavedCANAdapter::MatchBy::Name).matchBy);
}

TEST_F(CANAdapterMatchTests, TheSerialIsShownOnlyWhenTwoAdaptersReadTheSame)
{
	// Two candleLight adapters of the same model, and a third of another model
	isobus::CANDeviceInfo first = device("0", "004100405946570A20393630");
	isobus::CANDeviceInfo second = device("1", "002100445946570F20393630");
	isobus::CANDeviceInfo other = device("2", "OTHER");
	first.description = "candleLight USB to CAN adapter";
	second.description = "candleLight USB to CAN adapter";
	const std::vector<isobus::CANDeviceInfo> devices = { first, second, other };

	EXPECT_EQ("candleLight USB to CAN adapter", can_adapter_text(first));
	isobus::CANDeviceInfo unnamed = device("7", "");
	unnamed.description.clear();
	EXPECT_EQ("7", can_adapter_text(unnamed));

	// Two interfaces of the same model are told apart by their names
	EXPECT_EQ("can0 (mcp251x)", can_interface_text("can0", "mcp251x"));
	EXPECT_EQ("can1", can_interface_text("can1", ""));
	EXPECT_EQ("vcan0", can_interface_text("vcan0", "vcan0"));
	EXPECT_TRUE(can_adapter_needs_serial(devices, first));
	EXPECT_TRUE(can_adapter_needs_serial(devices, second));
	EXPECT_FALSE(can_adapter_needs_serial(devices, other));

	// Alone in the list, an adapter is shown without its serial
	EXPECT_FALSE(can_adapter_needs_serial({ first, other }, first));

	// A saved adapter that isn't listed shows its serial when a listed one of the same model reads the same
	EXPECT_TRUE(can_adapter_needs_serial({ second, other }, first));

	// Without a serial there's nothing to show
	first.serial.clear();
	EXPECT_FALSE(can_adapter_needs_serial(devices, first));
}

TEST_F(CANAdapterMatchTests, APickIsFoundAgainAfterTheChannelsAreRenumbered)
{
	// Picked in the dialog, then a second Kvaser is plugged in before Refresh and takes the picked channel number
	const SavedCANAdapter picked = make_saved_can_adapter(device("2", "LEAF"), SavedCANAdapter::MatchBy::Serial);
	const std::vector<isobus::CANDeviceInfo> devices = { device("0", "", true), device("1", "", true), device("2", "OTHER"), device("3", "LEAF") };
	isobus::CANDeviceInfo match;

	ASSERT_EQ(CANAdapterMatchResult::Found, find_saved_can_adapter(devices, picked, match));
	EXPECT_EQ("3", match.name);
}

TEST_F(CANAdapterMatchTests, SocketCANInterfacesAreFoundAgain)
{
	// The second channel of a USB adapter, picked as can1, comes back as can3 after replugging
	const SavedCANAdapter picked = make_saved_can_adapter(device("can1", "0042003A:1"), SavedCANAdapter::MatchBy::Serial);
	const std::vector<isobus::CANDeviceInfo> devices = { device("can0", ""), device("can2", "0042003A"), device("can3", "0042003A:1"), device("vcan0", "") };
	isobus::CANDeviceInfo match;

	ASSERT_EQ(CANAdapterMatchResult::Found, find_saved_can_adapter(devices, picked, match));
	EXPECT_EQ("can3", match.name);

	// Interfaces without a serial, like vcan or a built-in controller, are found by name
	ASSERT_EQ(CANAdapterMatchResult::Found, find_saved_can_adapter(devices, make_saved_can_adapter(device("vcan0", ""), SavedCANAdapter::MatchBy::Serial), match));
	EXPECT_EQ("vcan0", match.name);
	EXPECT_EQ(CANAdapterMatchResult::NotFound, find_saved_can_adapter(devices, make_saved_can_adapter(device("vcan1", ""), SavedCANAdapter::MatchBy::Serial), match));
}

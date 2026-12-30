/*******************************************************************************
** @file       vt_settings_tests.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "VTSettings.hpp"

#include <gtest/gtest.h>

class VTSettingsTests : public ::testing::Test
{
protected:
	VTSettings settings;
};

TEST_F(VTSettingsTests, DataMaskSizeDefaultsTo480)
{
	EXPECT_EQ(480, settings.get_data_mask_area_size());
}

TEST_F(VTSettingsTests, DataMaskSizeIsReported)
{
	settings.dataMaskSize = 600;

	EXPECT_EQ(600, settings.get_data_mask_area_size());
}

TEST_F(VTSettingsTests, ClearedDataMaskSizeReports480)
{
	settings.dataMaskSize = 0;

	EXPECT_EQ(480, settings.get_data_mask_area_size());
}

TEST_F(VTSettingsTests, SoftKeyWidthMinimumIs32BeforeVersion6)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version5;
	settings.softKeys.keyWidth = 20;

	EXPECT_EQ(32, settings.get_soft_key_descriptor_x_pixel_width());
}

TEST_F(VTSettingsTests, SoftKeyWidthMinimumIs60OnVersion6)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version6;
	settings.softKeys.keyWidth = 20;

	EXPECT_EQ(60, settings.get_soft_key_descriptor_x_pixel_width());
}

TEST_F(VTSettingsTests, WiderSoftKeyIsReported)
{
	settings.softKeys.keyWidth = 80;

	EXPECT_EQ(80, settings.get_soft_key_descriptor_x_pixel_width());
}

TEST_F(VTSettingsTests, SoftKeyHeightMinimumIs60)
{
	settings.softKeys.keyHeight = 20;

	EXPECT_EQ(60, settings.get_soft_key_descriptor_y_pixel_height());
}

TEST_F(VTSettingsTests, TallerSoftKeyIsReported)
{
	settings.softKeys.keyHeight = 80;

	EXPECT_EQ(80, settings.get_soft_key_descriptor_y_pixel_height());
}

TEST_F(VTSettingsTests, Version4HasAtLeastSixPhysicalSoftKeys)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version4;
	settings.softKeys.rowCount = 2;
	settings.softKeys.columnCount = 2;

	EXPECT_EQ(6, settings.get_number_of_physical_soft_keys());
}

TEST_F(VTSettingsTests, Version3PhysicalSoftKeysMatchLayout)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version3;
	settings.softKeys.rowCount = 2;
	settings.softKeys.columnCount = 2;

	EXPECT_EQ(4, settings.get_number_of_physical_soft_keys());
}

TEST_F(VTSettingsTests, Version3HasExactly64VirtualSoftKeys)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version3;
	settings.softKeys.rowCount = 2;
	settings.softKeys.columnCount = 2;

	EXPECT_EQ(64, settings.get_number_of_possible_virtual_soft_keys_in_soft_key_mask());
}

TEST_F(VTSettingsTests, Version2VirtualSoftKeysMatchLayout)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version2OrOlder;
	settings.softKeys.rowCount = 6;
	settings.softKeys.columnCount = 2;

	EXPECT_EQ(12, settings.get_number_of_possible_virtual_soft_keys_in_soft_key_mask());
}

TEST_F(VTSettingsTests, Version2VirtualSoftKeysCapAt64)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version2OrOlder;
	settings.softKeys.rowCount = 40;
	settings.softKeys.columnCount = 2;

	EXPECT_EQ(64, settings.get_number_of_possible_virtual_soft_keys_in_soft_key_mask());
}

TEST_F(VTSettingsTests, Version2HasAtLeastSixVirtualSoftKeys)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version2OrOlder;
	settings.set_soft_key_layout(1, 1);

	EXPECT_EQ(1, settings.get_number_of_physical_soft_keys());
	EXPECT_EQ(6, settings.get_number_of_possible_virtual_soft_keys_in_soft_key_mask());
}

TEST_F(VTSettingsTests, SwitchingToVersion4AddsRowsToTheSavedLayout)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version3;
	settings.set_soft_key_layout(4, 1);
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version4;
	settings.set_soft_key_layout(settings.softKeys.columnCount, settings.softKeys.rowCount);

	EXPECT_EQ(2, settings.softKeys.rowCount);
	EXPECT_EQ(8, settings.get_number_of_physical_soft_keys());
}

TEST_F(VTSettingsTests, EmptyLayoutReportsOneRowAndColumn)
{
	settings.softKeys.rowCount = 0;
	settings.softKeys.columnCount = 0;

	EXPECT_EQ(1, settings.get_physical_soft_key_rows());
	EXPECT_EQ(1, settings.get_physical_soft_key_columns());
}

TEST_F(VTSettingsTests, ZeroColumnsAndRowsBecomeOne)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version3;
	settings.set_soft_key_layout(0, 0);

	EXPECT_EQ(1, settings.softKeys.columnCount);
	EXPECT_EQ(1, settings.softKeys.rowCount);
}

TEST_F(VTSettingsTests, ZeroColumnsOnVersion4HoldSixKeys)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version4;
	settings.set_soft_key_layout(0, 0);

	EXPECT_EQ(1, settings.softKeys.columnCount);
	EXPECT_EQ(6, settings.softKeys.rowCount);
}

TEST_F(VTSettingsTests, Version4AddsRowsToHoldSixKeys)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version4;
	settings.set_soft_key_layout(4, 1);

	EXPECT_EQ(4, settings.softKeys.columnCount);
	EXPECT_EQ(2, settings.softKeys.rowCount);
	EXPECT_EQ(8, settings.get_number_of_physical_soft_keys());
}

TEST_F(VTSettingsTests, LayoutWithEnoughKeysIsKept)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version5;
	settings.set_soft_key_layout(2, 6);

	EXPECT_EQ(2, settings.softKeys.columnCount);
	EXPECT_EQ(6, settings.softKeys.rowCount);
}

TEST_F(VTSettingsTests, UniversalTerminalGenerationFollowsTheVersion)
{
	settings.version = isobus::VirtualTerminalBase::VTVersion::Version2OrOlder;
	EXPECT_EQ(1, settings.get_universal_terminal_generation());

	settings.version = isobus::VirtualTerminalBase::VTVersion::Version3;
	EXPECT_EQ(2, settings.get_universal_terminal_generation());

	settings.version = isobus::VirtualTerminalBase::VTVersion::Version4;
	EXPECT_EQ(2, settings.get_universal_terminal_generation());

	settings.version = isobus::VirtualTerminalBase::VTVersion::Version5;
	EXPECT_EQ(2, settings.get_universal_terminal_generation());

	settings.version = isobus::VirtualTerminalBase::VTVersion::Version6;
	EXPECT_EQ(3, settings.get_universal_terminal_generation());
}

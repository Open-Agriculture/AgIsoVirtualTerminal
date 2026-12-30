/*******************************************************************************
** @file       VTSettings.cpp
** @author     Adrian Del Grosso, Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "VTSettings.hpp"

#include <algorithm>

std::uint8_t VTSettings::get_soft_key_descriptor_x_pixel_width() const
{
	std::uint8_t retVal = 32;

	if (isobus::VirtualTerminalBase::VTVersion::Version6 == version)
	{
		retVal = 60; // 60x60 is the minimum size for VT Version 6+
	}
	if (softKeys.keyWidth > retVal)
	{
		retVal = softKeys.keyWidth;
	}
	return retVal;
}

std::uint8_t VTSettings::get_soft_key_descriptor_y_pixel_height() const
{
	std::uint8_t retVal = 60;

	if (softKeys.keyHeight > retVal)
	{
		retVal = softKeys.keyHeight;
	}
	return retVal;
}

std::uint8_t VTSettings::get_number_of_possible_virtual_soft_keys_in_soft_key_mask() const
{
	constexpr int MIN_VIRTUAL_SOFT_KEYS = 6;
	constexpr int MAX_VIRTUAL_SOFT_KEYS = 64;
	std::uint8_t retVal;

	// Up to VT version 3 a Soft Key Mask holds 6 to 64 virtual Soft Keys, at least the physical ones, and from
	// version 4 exactly 64, so version 3 reporting 64 is valid for both
	if (version < isobus::VirtualTerminalBase::VTVersion::Version3)
	{
		const int keys = std::max({ softKeys.key_count(), static_cast<int>(get_number_of_physical_soft_keys()), MIN_VIRTUAL_SOFT_KEYS });
		retVal = static_cast<std::uint8_t>(std::min(keys, MAX_VIRTUAL_SOFT_KEYS));
	}
	else
	{
		retVal = MAX_VIRTUAL_SOFT_KEYS;
	}
	return retVal;
}

std::uint8_t VTSettings::get_number_of_physical_soft_keys() const
{
	constexpr std::uint8_t MIN_PHYSICAL_SOFT_KEYS = 6;

	if (version >= isobus::VirtualTerminalBase::VTVersion::Version4)
	{
		// VT Version 4 and later VTs shall provide at least 6 physical Soft Keys.
		return softKeys.key_count() < MIN_PHYSICAL_SOFT_KEYS ? MIN_PHYSICAL_SOFT_KEYS : softKeys.key_count();
	}
	else
	{
		return softKeys.key_count();
	}
}

std::uint8_t VTSettings::get_physical_soft_key_rows() const
{
	return softKeys.rowCount < 1 ? 1 : softKeys.rowCount;
}

std::uint8_t VTSettings::get_physical_soft_key_columns() const
{
	return softKeys.columnCount < 1 ? 1 : softKeys.columnCount;
}

void VTSettings::set_soft_key_layout(int columns, int rows)
{
	softKeys.columnCount = std::max(1, columns);
	softKeys.rowCount = std::max(1, rows);

	const int physicalKeys = get_number_of_physical_soft_keys();

	if (softKeys.key_count() < physicalKeys)
	{
		softKeys.rowCount = (physicalKeys + softKeys.columnCount - 1) / softKeys.columnCount;
	}
}

std::uint16_t VTSettings::get_data_mask_area_size() const
{
	return 0 == dataMaskSize ? 480 : dataMaskSize;
}

std::uint8_t VTSettings::get_universal_terminal_generation() const
{
	if (isobus::VirtualTerminalBase::VTVersion::Version2OrOlder == version)
	{
		return 1;
	}
	if (isobus::VirtualTerminalBase::VTVersion::Version6 == version)
	{
		return 3;
	}
	return 2;
}

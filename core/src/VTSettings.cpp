/*******************************************************************************
** @file       VTSettings.cpp
** @author     Adrian Del Grosso, Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "VTSettings.hpp"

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
	constexpr std::uint8_t MAX_VIRTUAL_SOFT_KEYS = 64;
	std::uint8_t retVal = softKeys.key_count();

	// VT versions before 3 shall support a maximum of 64 virtual Soft Keys per Soft Key Mask and shall
	// support as a minimum the number of reported physical Soft Keys
	if (version < isobus::VirtualTerminalBase::VTVersion::Version3)
	{
		if (retVal > MAX_VIRTUAL_SOFT_KEYS)
		{
			retVal = MAX_VIRTUAL_SOFT_KEYS;
		}
		else if (retVal < get_number_of_physical_soft_keys())
		{
			retVal = get_number_of_physical_soft_keys();
		}
	}
	else
	{
		retVal = MAX_VIRTUAL_SOFT_KEYS; // VT Version 4 and later shall support exactly 64 virtual Soft Keys per Soft Key Mask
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

std::uint16_t VTSettings::get_data_mask_area_size() const
{
	return 0 == dataMaskSize ? 480 : dataMaskSize;
}

//================================================================================================
/// @file VTSettings.hpp
///
/// @brief Declares the hardware values the VT reports to its clients.
/// @author Adrian Del Grosso, Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef VT_SETTINGS_HPP
#define VT_SETTINGS_HPP

#include "SoftKeyMaskDimensions.hpp"
#include "isobus/isobus/isobus_virtual_terminal_base.hpp"

#include <cstdint>

/// @brief The VT version, data mask size and soft key layout the VT reports, and what it derives from them
class VTSettings
{
public:
	/// @brief Returns the soft key designator width to report
	/// @returns The configured key width, but at least 32 pixels (60 from VT version 6)
	std::uint8_t get_soft_key_descriptor_x_pixel_width() const;

	/// @brief Returns the soft key designator height to report
	/// @returns The configured key height, but at least 60 pixels
	std::uint8_t get_soft_key_descriptor_y_pixel_height() const;

	/// @brief Returns how many soft keys a soft key mask may hold
	/// @returns Exactly 64 from VT version 3 on, else the key count capped at 64 and not below the physical key count
	std::uint8_t get_number_of_possible_virtual_soft_keys_in_soft_key_mask() const;

	/// @brief Returns how many physical soft keys to report
	/// @returns The key count of the layout, but at least 6 from VT version 4 on
	std::uint8_t get_number_of_physical_soft_keys() const;

	/// @brief Returns the number of physical soft key rows
	/// @returns The configured row count, but at least 1
	std::uint8_t get_physical_soft_key_rows() const;

	/// @brief Returns the number of physical soft key columns
	/// @returns The configured column count, but at least 1
	std::uint8_t get_physical_soft_key_columns() const;

	/// @brief Sets the physical soft key layout
	/// @param[in] columns The number of soft key columns, at least 1 is used
	/// @param[in] rows The number of soft key rows, at least 1 is used
	/// @details Rows are added if the layout holds fewer keys than get_number_of_physical_soft_keys()
	void set_soft_key_layout(int columns, int rows);

	/// @brief Returns the width and height of the data mask area to report
	/// @returns dataMaskSize, or 480 when it is 0
	std::uint16_t get_data_mask_area_size() const;

	/// @brief Returns the Universal Terminal generation that matches the reported VT version
	/// @returns 1 for VT version 2 or older, 2 for versions 3 to 5, 3 for version 6
	std::uint8_t get_universal_terminal_generation() const;

	isobus::VirtualTerminalBase::VTVersion version = isobus::VirtualTerminalBase::VTVersion::Version5; ///< The VT version to report
	std::uint16_t dataMaskSize = 480; ///< 0 when the menu field is left empty; see get_data_mask_area_size()
	SoftKeyMaskDimensions softKeys; ///< The soft key layout and key sizes
	bool scalePoolsToDataMask = false; ///< Scale pools drawn for another data mask size to the reported one
	bool saveIopBeforeParse = false; ///< Save each transferred object pool to debug.iop before it is parsed
	bool frameFirstInput = false; ///< Frame the first input field of a shown data mask until something has focus
};

#endif // VT_SETTINGS_HPP

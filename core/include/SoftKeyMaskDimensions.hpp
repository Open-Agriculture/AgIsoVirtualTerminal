//================================================================================================
/// @file SoftKeyMaskDimensions.hpp
///
/// @brief Sizes and layout of the soft key mask
/// @author Miklos Marton
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef SOFT_KEY_MASK_DIMENSIONS_HPP
#define SOFT_KEY_MASK_DIMENSIONS_HPP

#include <cstdint>

class SoftKeyMaskDimensions
{
public:
	/// @brief The top left corner of a key position
	struct KeyPosition
	{
		int x;
		int y;
	};

	SoftKeyMaskDimensions() = default;

	/**
	 * @brief total_width
	 * @return The total width of the softkeymask (including inner and outer column paddings)
	 */
	int total_width() const;

	/**
   * @brief total_height
   * @return The total height of the softkeymask (including inner and outer column paddings)
   */
	int total_height() const;

	/**
	 * @brief key_count
	 * @return the number of the possible key positions in the softkey mask
	 */
	int key_count() const;

	/**
	 * @brief key_position
	 * @param slot The key position, counted down each column from the right
	 * @return The top left corner of that key position
	 */
	KeyPosition key_position(int slot) const;

	int keyHeight = 60;
	int keyWidth = 60;
	int rowCount = 6;
	int columnCount = 2;
	int height = 480;
	static constexpr std::uint8_t PADDING = 10;
};

#endif // SOFT_KEY_MASK_DIMENSIONS_HPP

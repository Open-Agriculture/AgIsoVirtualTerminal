/*******************************************************************************
** @file       SoftKeyMaskDimensions.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "SoftKeyMaskDimensions.hpp"

int SoftKeyMaskDimensions::key_count() const
{
	return columnCount * rowCount;
}

SoftKeyMaskDimensions::KeyPosition SoftKeyMaskDimensions::key_position(int slot) const
{
	return { PADDING + (columnCount - 1 - (slot / rowCount)) * (PADDING + keyWidth),
		       PADDING + (slot % rowCount) * (PADDING + keyHeight) };
}

int SoftKeyMaskDimensions::total_width() const
{
	return PADDING + (columnCount * (keyWidth + PADDING));
}

int SoftKeyMaskDimensions::total_height() const
{
	return PADDING + (rowCount * (keyHeight + PADDING));
}

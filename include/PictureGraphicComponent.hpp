//================================================================================================
/// @file PictureGraphicComponent.hpp
///
/// @brief Defines a GUI component to draw a picture graphic.
/// @author Adrian Del Grosso
///
/// @copyright 2023 Adrian Del Grosso
//================================================================================================
#ifndef PICTURE_GRAPHIC_COMPONENT_HPP
#define PICTURE_GRAPHIC_COMPONENT_HPP

#include "isobus/isobus/isobus_virtual_terminal_objects.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include "JuceHeader.h"

#include <array>
#include <optional>

class PictureGraphicComponent : public isobus::PictureGraphic
  , public Component
  , private juce::Timer
{
public:
	PictureGraphicComponent(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, isobus::PictureGraphic sourceObject);

	/// @brief Returns what an output shape is filled with, or nothing if it is not filled
	/// @param lineColour The colour of the shape's line, if it has Line Attributes
	static std::optional<FillType> get_shape_fill(const Component &shape, std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t fillAttributesId, std::optional<Colour> lineColour);

	void generate_and_store_image();

	void paint(Graphics &g) override;

	void visibilityChanged() override;

	void timerCallback() override;

	/// @brief Sets whether pictures use software images
	static void set_use_software_images(bool useSoftware);

	/// @brief Returns the image type for new images
	static const ImageType &get_image_type();

private:
	static bool useSoftwareImages;
	static std::array<Colour, 256> get_palette(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::optional<std::uint8_t> transparentIndex);
	static FillType get_fill_pattern(const Component &shape, std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t pictureId);

	/// @brief Returns the ImageCache key of this picture: a hash of its pixels, both of its sizes, its colours and the image type
	juce::int64 get_image_cache_key(const std::array<Colour, 256> &palette);

	/// @brief Returns the picture scaled down to the size it is drawn at, or the whole picture if it is drawn at two thirds of its size or more
	/// @param drawnWidth The width in physical pixels that the picture is painted at
	Image get_image_for_width(float drawnWidth);

	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> parentWorkingSet;
	Image reconstructedImage;
	Image scaledImage;
	juce::int64 imageCacheKey = 0;
	bool visible = false;
	bool showImage = true;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PictureGraphicComponent)
};

#endif // PICTURE_GRAPHIC_COMPONENT_HPP

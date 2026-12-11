/*******************************************************************************
** @file       PictureGraphicComponent.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "PictureGraphicComponent.hpp"

#include <functional>
#include <string_view>

bool PictureGraphicComponent::useSoftwareImages = false;

PictureGraphicComponent::PictureGraphicComponent(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, isobus::PictureGraphic sourceObject) :
  isobus::PictureGraphic(sourceObject),
  parentWorkingSet(workingSet)
{
	generate_and_store_image();
	setSize(PictureGraphic::get_width(), PictureGraphic::get_height());
}

std::optional<FillType> PictureGraphicComponent::get_shape_fill(const Component &shape, std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t fillAttributesId, std::optional<Colour> lineColour)
{
	std::optional<FillType> retVal;
	const auto object = workingSet->get_object_by_id(fillAttributesId);

	if ((nullptr != object) && (isobus::VirtualTerminalObjectType::FillAttributes == object->get_object_type()))
	{
		const auto fill = std::static_pointer_cast<isobus::FillAttributes>(object);

		switch (fill->get_type())
		{
			case isobus::FillAttributes::FillType::FillWithLineColor:
			{
				if (lineColour.has_value())
				{
					retVal = FillType(lineColour.value());
				}
			}
			break;

			case isobus::FillAttributes::FillType::FillWithSpecifiedColorInFillColorAttribute:
			{
				const auto vtColour = workingSet->get_colour(fill->get_background_color());
				retVal = FillType(Colour::fromFloatRGBA(vtColour.r, vtColour.g, vtColour.b, 1.0f));
			}
			break;

			case isobus::FillAttributes::FillType::FillWithPatternGivenByFillPatternAttribute:
			{
				retVal = get_fill_pattern(shape, workingSet, fill->get_fill_pattern());
			}
			break;

			case isobus::FillAttributes::FillType::NoFill:
			default:
				break;
		}
	}
	return retVal;
}

FillType PictureGraphicComponent::get_fill_pattern(const Component &shape, std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::uint16_t pictureId)
{
	FillType retVal(Colours::transparentBlack);
	const auto object = get_object_by_id(pictureId, workingSet->get_object_tree());

	if ((nullptr != object) && (isobus::VirtualTerminalObjectType::PictureGraphic == object->get_object_type()))
	{
		const auto picture = std::static_pointer_cast<isobus::PictureGraphic>(object);
		const int width = picture->get_actual_width();
		const int height = picture->get_actual_height();
		const auto &rawData = picture->get_raw_data();

		if ((0 < width) && (0 < height) && (rawData.size() >= static_cast<std::size_t>(width) * height))
		{
			// Tiled at its actual size, ignoring transparency and flashing
			const auto palette = get_palette(workingSet, std::nullopt);
			Image decodedPattern(Image::PixelFormat::RGB, width, height, false, SoftwareImageType());
			{
				Image::BitmapData pixels(decodedPattern, Image::BitmapData::writeOnly);
				for (int y = 0; y < height; y++)
				{
					for (int x = 0; x < width; x++)
					{
						pixels.setPixelColour(x, y, palette[rawData[static_cast<std::size_t>(y) * width + x]]);
					}
				}
			}
			const auto pattern = get_image_type().convert(decodedPattern);

			// Tiles start at the outermost pool object, so they line up across objects. Each soft key is its own
			// designator.
			const Component *anchor = &shape;
			for (auto parent = shape.getParentComponent(); nullptr != parent; parent = parent->getParentComponent())
			{
				const auto parentObject = dynamic_cast<const isobus::VTObject *>(parent);
				if (nullptr == parentObject)
				{
					break;
				}
				anchor = parent;
				if (isobus::VirtualTerminalObjectType::Key == parentObject->get_object_type())
				{
					break;
				}
			}
			retVal = FillType(pattern, AffineTransform::translation(shape.getLocalPoint(anchor, Point<float>())));
		}
	}
	return retVal;
}

std::array<Colour, 256> PictureGraphicComponent::get_palette(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, std::optional<std::uint8_t> transparentIndex)
{
	std::array<Colour, 256> palette;
	for (std::size_t i = 0; i < palette.size(); i++)
	{
		const auto vtColour = workingSet->get_colour(static_cast<std::uint8_t>(i));
		const bool transparent = transparentIndex.has_value() && (transparentIndex.value() == i);
		palette[i] = Colour::fromFloatRGBA(vtColour.r, vtColour.g, vtColour.b, transparent ? 0.0f : 1.0f);
	}
	return palette;
}

juce::int64 PictureGraphicComponent::get_image_cache_key(const std::array<Colour, 256> &palette)
{
	const auto &rawData = get_raw_data();
	std::uint64_t key = std::hash<std::string_view>{}(std::string_view(reinterpret_cast<const char *>(rawData.data()), rawData.size()));
	const auto combine = [&key](std::uint64_t value) { key ^= value + 0x9e3779b97f4a7c15 + (key << 6) + (key >> 2); };

	combine(get_actual_width());
	combine(get_actual_height());
	combine(get_width());
	combine(get_height());
	combine(useSoftwareImages);
	for (const auto &colour : palette)
	{
		combine(colour.getARGB());
	}
	return static_cast<juce::int64>(key);
}

void PictureGraphicComponent::generate_and_store_image()
{
	std::optional<std::uint8_t> transparentIndex;

	if (get_option(Options::Transparent))
	{
		transparentIndex = get_transparency_colour();
	}
	const auto palette = get_palette(parentWorkingSet, transparentIndex);

	// Every rebuild of a mask builds its pictures again, so the finished image is shared through ImageCache. The key
	// covers everything the image is made from, so a new colour map or a reloaded pool makes a new image, and the cache
	// frees an image a few seconds after no component holds it.
	const auto cacheKey = get_image_cache_key(palette);
	reconstructedImage = ImageCache::getFromHashCode(cacheKey);

	if (!reconstructedImage.isValid())
	{
		const auto &rawPictureGraphicData = get_raw_data();
		std::size_t pixelIndex = 0;

		// Image::setPixelAt() maps the image for each pixel, which is very slow for a native image on Windows, so the
		// pixels are written through one BitmapData of a software image, which is converted once at the end.
		Image decodedImage(Image::PixelFormat::ARGB, get_actual_width(), get_actual_height(), true, SoftwareImageType());
		{
			Image::BitmapData pixels(decodedImage, Image::BitmapData::writeOnly);

			for (std::uint_fast16_t i = 0; i < get_actual_height(); i++)
			{
				for (std::uint_fast16_t j = 0; j < get_actual_width(); j++)
				{
					pixels.setPixelColour(j, i, palette[rawPictureGraphicData.at(pixelIndex)]);
					pixelIndex++;
				}
			}
		}

		if ((get_actual_height() != get_height()) || (get_actual_width() != get_width()))
		{
			decodedImage = decodedImage.rescaled(get_width(), get_height());
		}
		reconstructedImage = get_image_type().convert(decodedImage);
		ImageCache::addImageToCache(reconstructedImage, cacheKey);
	}
}

void PictureGraphicComponent::paint(Graphics &g)
{
	if (!get_option(isobus::PictureGraphic::Options::Flashing))
	{
		stopTimer();
		showImage = true;
	}

	if (showImage)
	{
		// Smoothing blurs an enlarged bitmap, so its pixels are just repeated instead
		const auto pixelsPerImagePixel = g.getInternalContext().getPhysicalPixelScaleFactor() * static_cast<float>(getWidth()) / static_cast<float>(juce::jmax(1, reconstructedImage.getWidth()));

		if (pixelsPerImagePixel > 1.0f)
		{
			g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
		}
		g.drawImage(reconstructedImage, getLocalBounds().toFloat());
	}
}

void PictureGraphicComponent::visibilityChanged()
{
	if (visible != isVisible())
	{
		visible = isVisible();
		if (visible && get_option(isobus::PictureGraphic::Options::Flashing))
		{
			startTimer(500);
		}
		else
		{
			stopTimer();
		}
	}
}

void PictureGraphicComponent::set_use_software_images(bool useSoftware)
{
	useSoftwareImages = useSoftware;
}

const ImageType &PictureGraphicComponent::get_image_type()
{
	static const SoftwareImageType softwareImageType;
	static const NativeImageType nativeImageType;

	if (useSoftwareImages)
	{
		return softwareImageType;
	}
	return nativeImageType;
}

void PictureGraphicComponent::timerCallback()
{
	showImage = !showImage;
	repaint();
}

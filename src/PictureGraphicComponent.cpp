/*******************************************************************************
** @file       PictureGraphicComponent.cpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "PictureGraphicComponent.hpp"
#include "JuceManagedWorkingSetCache.hpp"

#include <cmath>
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
	const auto fill = std::dynamic_pointer_cast<isobus::FillAttributes>(workingSet->get_object_by_id(fillAttributesId));

	if (nullptr != fill)
	{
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
				retVal = FillType(JuceManagedWorkingSetCache::get_colour(workingSet, fill->get_background_color()));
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
		const auto colour = JuceManagedWorkingSetCache::get_colour(workingSet, static_cast<std::uint8_t>(i));
		const bool transparent = transparentIndex.has_value() && (transparentIndex.value() == i);
		palette[i] = transparent ? colour.withAlpha(0.0f) : colour;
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

Image PictureGraphicComponent::get_image_for_width(float drawnWidth)
{
	const int fullWidth = reconstructedImage.getWidth();

	if (static_cast<float>(fullWidth) <= (1.5f * drawnWidth))
	{
		return reconstructedImage;
	}

	const int width = juce::jmax(1, static_cast<int>(std::ceil(drawnWidth)));

	if (scaledImage.getWidth() != width)
	{
		const auto cacheKey = imageCacheKey + width;
		scaledImage = ImageCache::getFromHashCode(cacheKey);

		if (!scaledImage.isValid())
		{
			const int height = juce::jmax(1, juce::roundToInt(static_cast<float>(reconstructedImage.getHeight()) * static_cast<float>(width) / static_cast<float>(fullWidth)));
			int factor = 1;

			while ((width * factor) < fullWidth)
			{
				factor *= 2;
			}

			// The height of a very flat picture is rounded up to one pixel, so with the factor of the width it would grow
			// to many times the bitmap.
			int heightFactor = 1;

			while ((heightFactor < factor) && ((height * heightFactor) < reconstructedImage.getHeight()))
			{
				heightFactor *= 2;
			}

			// Smoothing reads only the four nearest pixels, so one big step down skips pixels and loses thin lines. Going up
			// to a power of two times the final size first makes every step down an exact half, which uses every pixel.
			scaledImage = reconstructedImage;
			for (; factor > 0; factor /= 2)
			{
				scaledImage = scaledImage.rescaled(width * factor, height * juce::jmin(factor, heightFactor));
			}
			ImageCache::addImageToCache(scaledImage, cacheKey);
		}
	}
	return scaledImage;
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
	imageCacheKey = get_image_cache_key(palette);
	reconstructedImage = ImageCache::getFromHashCode(imageCacheKey);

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

		// A smaller picture keeps all its pixels until it is painted, because a designator or the screen may enlarge it
		if (get_width() > get_actual_width())
		{
			decodedImage = decodedImage.rescaled(get_width(), get_height());
		}
		reconstructedImage = get_image_type().convert(decodedImage);
		ImageCache::addImageToCache(reconstructedImage, imageCacheKey);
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
		const auto drawnWidth = g.getInternalContext().getPhysicalPixelScaleFactor() * static_cast<float>(getWidth());
		const auto image = get_image_for_width(drawnWidth);

		// Smoothing blurs an enlarged bitmap, so its pixels are just repeated instead
		if (drawnWidth > static_cast<float>(image.getWidth()))
		{
			g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
		}
		g.drawImage(image, getLocalBounds().toFloat());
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

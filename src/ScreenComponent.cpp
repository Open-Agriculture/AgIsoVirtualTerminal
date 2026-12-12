/*******************************************************************************
** @file       ScreenComponent.cpp
** @author     Adrian Del Grosso, Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "ScreenComponent.hpp"

#include "VTCore.hpp"

ScreenComponent::ScreenComponent(VTCore &vtCore) :
  workingSetSelector(vtCore),
  dataMaskRenderer(vtCore),
  softKeyMaskRenderer(vtCore),
  core(vtCore)
{
	// Clicks beside the areas go to the window behind
	setInterceptsMouseClicks(false, true);
	addAndMakeVisible(workingSetSelector);
	addAndMakeVisible(dataMaskRenderer);
	addAndMakeVisible(softKeyMaskRenderer);
}

void ScreenComponent::set_scale(float newMaskScale, float newSelectorScale)
{
	maskScale = newMaskScale;
	selectorScale = newSelectorScale;
	resized();
}

juce::Image ScreenComponent::capture_masks()
{
	// A software image, so a capture draws the same on every platform
	juce::Image image(juce::Image::PixelFormat::ARGB, dataMaskRenderer.getWidth() + softKeyMaskRenderer.getWidth(), dataMaskRenderer.getHeight(), true, juce::SoftwareImageType());
	juce::Graphics g(image);
	g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
	dataMaskRenderer.paintEntireComponent(g, false);
	g.setOrigin(dataMaskRenderer.getWidth(), 0);
	softKeyMaskRenderer.paintEntireComponent(g, false);
	return image;
}

std::uint16_t ScreenComponent::abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	return dataMaskRenderer.abort_input(workingSet);
}

void ScreenComponent::show_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced)
{
	dataMaskRenderer.on_change_active_mask(workingSet, maskReplaced);
	softKeyMaskRenderer.on_change_active_mask(workingSet, maskReplaced);
}

void ScreenComponent::show_active_soft_key_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced)
{
	softKeyMaskRenderer.on_change_active_mask(workingSet, maskReplaced);
}

void ScreenComponent::working_set_cleared()
{
	dataMaskRenderer.on_change_active_mask(nullptr);
	softKeyMaskRenderer.on_change_active_mask(nullptr);
	workingSetSelector.repaint();
}

void ScreenComponent::repaint_data_and_soft_key_mask()
{
	dataMaskRenderer.on_change_active_mask(core.get_active_working_set());
	softKeyMaskRenderer.on_change_active_mask(core.get_active_working_set());
	workingSetSelector.redraw(core.get_active_working_set());
}

void ScreenComponent::update_drawn_working_sets(const std::vector<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> &workingSets)
{
	workingSetSelector.update_drawn_working_sets(workingSets);
}

void ScreenComponent::close_replaced_input_dialog(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	dataMaskRenderer.close_replaced_input_dialog(workingSet);
}

void ScreenComponent::on_working_set_disconnect(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet)
{
	dataMaskRenderer.on_working_set_disconnect(workingSet);
	softKeyMaskRenderer.on_working_set_disconnect(workingSet);
}

void ScreenComponent::resized()
{
	const int dataMaskWidth = core.get_data_mask_area_size_x_pixels();
	const int dataMaskHeight = core.get_data_mask_area_size_y_pixels();
	const int dataMaskLeft = juce::roundToInt(WorkingSetSelectorComponent::WIDTH * selectorScale);
	const int softKeyLeft = dataMaskLeft + juce::roundToInt(dataMaskWidth * maskScale);

	// Derived from the scaled mask height, so the selector lines up with the masks whatever its own scale
	workingSetSelector.setBounds(0, 0, WorkingSetSelectorComponent::WIDTH, juce::roundToInt((dataMaskHeight * maskScale) / selectorScale));
	workingSetSelector.setTransform(juce::AffineTransform::scale(selectorScale));

	dataMaskRenderer.setBounds(dataMaskLeft, 0, dataMaskWidth, dataMaskHeight);
	dataMaskRenderer.setTransform(juce::AffineTransform::scale(maskScale, maskScale, static_cast<float>(dataMaskLeft), 0.0f));

	softKeyMaskRenderer.setBounds(softKeyLeft, 0, core.get_settings().softKeys.total_width(), dataMaskHeight);
	softKeyMaskRenderer.setTransform(juce::AffineTransform::scale(maskScale, maskScale, static_cast<float>(softKeyLeft), 0.0f));
}

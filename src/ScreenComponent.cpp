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
	workingSetViewport.setViewedComponent(&workingSetSelector, false);
	workingSetViewport.setScrollBarsShown(true, false);
	workingSetViewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all);
	// Otherwise the viewport would handle the arrow keys
	workingSetViewport.setWantsKeyboardFocus(false);
	addAndMakeVisible(workingSetViewport);
	ackButton.onStateChange = [this]() { on_ack_button_state_change(); };
	addChildComponent(ackButton);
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

	if (workingSet != shownWorkingSet.lock())
	{
		shownWorkingSet = workingSet;
		// Later, because the core updates the active working set, the list and the ACK button after this call
		triggerAsyncUpdate();
	}
}

void ScreenComponent::show_active_soft_key_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced)
{
	softKeyMaskRenderer.on_change_active_mask(workingSet, maskReplaced);
}

void ScreenComponent::working_set_cleared()
{
	dataMaskRenderer.on_change_active_mask(nullptr);
	softKeyMaskRenderer.on_change_active_mask(nullptr);
	shownWorkingSet.reset();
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
	layout_working_set_column();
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

void ScreenComponent::release_lost_presses()
{
	dataMaskRenderer.release_lost_press();
	softKeyMaskRenderer.release_lost_press();
}

void ScreenComponent::set_ack_button_visible(bool shouldBeVisible)
{
	if (!shouldBeVisible && ackButtonPressed)
	{
		ackButtonPressed = false;
		core.send_alarm_ack_command(isobus::VirtualTerminalBase::KeyActivationCode::ButtonUnlatchedOrReleased);
	}
	if (shouldBeVisible && !ackButton.isVisible())
	{
		triggerAsyncUpdate();
	}
	ackButton.setVisible(shouldBeVisible);
	layout_working_set_column();
}

void ScreenComponent::resized()
{
	const int dataMaskWidth = core.get_data_mask_area_size_x_pixels();
	const int dataMaskHeight = core.get_data_mask_area_size_y_pixels();
	const int dataMaskLeft = juce::roundToInt(WorkingSetSelectorComponent::WIDTH * selectorScale);
	const int softKeyLeft = dataMaskLeft + juce::roundToInt(dataMaskWidth * maskScale);

	layout_working_set_column();

	dataMaskRenderer.setBounds(dataMaskLeft, 0, dataMaskWidth, dataMaskHeight);
	dataMaskRenderer.setTransform(juce::AffineTransform::scale(maskScale, maskScale, static_cast<float>(dataMaskLeft), 0.0f));

	softKeyMaskRenderer.setBounds(softKeyLeft, 0, core.get_settings().softKeys.total_width(), dataMaskHeight);
	softKeyMaskRenderer.setTransform(juce::AffineTransform::scale(maskScale, maskScale, static_cast<float>(softKeyLeft), 0.0f));
}

ScreenComponent::AckButton::AckButton() :
  juce::TextButton("ACK")
{
}

void ScreenComponent::AckButton::paintButton(juce::Graphics &g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown)
{
	auto backgroundColour = findColour(getToggleState() ? juce::TextButton::buttonOnColourId : juce::TextButton::buttonColourId);
	getLookAndFeel().drawButtonBackground(g, *this, backgroundColour, shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);
	g.setColour(juce::Colours::deepskyblue.withAlpha(0.75f));
	g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(2.0f), 4.0f, 4.0f);

	auto textBounds = getLocalBounds().withSizeKeepingCentre(juce::roundToInt(static_cast<float>(getWidth()) * LABEL_WIDTH_RATIO), getHeight());
	juce::Font font(juce::FontOptions(1.0f));
	juce::GlyphArrangement glyphs;
	glyphs.addLineOfText(font, getButtonText(), 0.0f, 0.0f);
	const auto textWidthAtUnitHeight = glyphs.getBoundingBox(0, -1, true).getWidth();
	if (textWidthAtUnitHeight > 0.0f)
	{
		font.setHeight(static_cast<float>(textBounds.getWidth()) / textWidthAtUnitHeight);
	}
	font.setHeight(std::min(font.getHeight(), static_cast<float>(textBounds.getHeight()) * LABEL_WIDTH_RATIO));

	g.setColour(findColour(getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId));
	g.setFont(font);
	g.drawText(getButtonText(), textBounds, juce::Justification::centred, false);
}

void ScreenComponent::handleAsyncUpdate()
{
	const auto bounds = workingSetSelector.get_working_set_bounds(core.get_active_working_set());

	if (!bounds.isEmpty())
	{
		const int lowestTop = bounds.getBottom() - workingSetViewport.getViewHeight();

		workingSetViewport.setViewPosition(0, std::min(bounds.getY(), std::max(lowestTop, workingSetViewport.getViewPositionY())));
	}
}

void ScreenComponent::layout_working_set_column()
{
	// Derived from the scaled mask height, so the column lines up with the masks whatever its own scale
	const int columnHeight = juce::roundToInt((core.get_data_mask_area_size_y_pixels() * maskScale) / selectorScale);
	const auto firstButton = WorkingSetSelectorComponent::button_bounds(0);

	ackButton.setBounds(firstButton.withY(std::max(0, columnHeight - firstButton.getBottom())));
	ackButton.setTransform(juce::AffineTransform::scale(selectorScale));

	const int listHeight = ackButton.isVisible() ? ackButton.getY() : columnHeight;
	const int contentHeight = workingSetSelector.get_content_height();
	// Narrower beside the scroll bar, or a drag could also move the list sideways
	const int listWidth = WorkingSetSelectorComponent::WIDTH - ((contentHeight > listHeight) ? workingSetViewport.getScrollBarThickness() : 0);

	workingSetViewport.setBounds(0, 0, WorkingSetSelectorComponent::WIDTH, listHeight);
	workingSetViewport.setTransform(juce::AffineTransform::scale(selectorScale));
	workingSetSelector.setSize(listWidth, std::max(contentHeight, listHeight));
}

void ScreenComponent::on_ack_button_state_change()
{
	const auto isPressed = ackButton.isDown();
	if (ackButtonPressed != isPressed)
	{
		ackButtonPressed = isPressed;
		core.send_alarm_ack_command(isPressed ? isobus::VirtualTerminalBase::KeyActivationCode::ButtonPressedOrLatched : isobus::VirtualTerminalBase::KeyActivationCode::ButtonUnlatchedOrReleased);
	}
}

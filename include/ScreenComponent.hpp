//================================================================================================
/// @file ScreenComponent.hpp
///
/// @brief Declares the VT screen: the working set selector, the data mask area and the soft key area.
/// @author Adrian Del Grosso, Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef SCREEN_COMPONENT_HPP
#define SCREEN_COMPONENT_HPP

#include "DataMaskRenderAreaComponent.hpp"
#include "JuceHeader.h"
#include "SoftKeyMaskRenderAreaComponent.hpp"
#include "WorkingSetSelectorComponent.hpp"

/// @brief The VT screen: the working set selector, the data mask area and the soft key area, laid out from the VT's settings
class ScreenComponent : public juce::Component
  , private juce::AsyncUpdater
{
public:
	/// @brief Creates the three areas
	/// @param[in] vtCore The core whose working sets the areas draw, which must outlive this component
	explicit ScreenComponent(VTCore &vtCore);

	/// @brief Magnifies the areas, each around its own top left corner
	/// @param[in] newMaskScale The data mask and soft key areas' scale
	/// @param[in] newSelectorScale The selector's scale
	void set_scale(float newMaskScale, float newSelectorScale);

	/// @brief Draws the data mask and soft key areas at their reported size, as a Screen Capture sends them
	/// @returns The image
	juce::Image capture_masks();

	/// @brief Closes the input dialog of the working set in the data mask area
	/// @param[in] workingSet The working set whose input is aborted
	/// @returns The object ID of the aborted input object
	std::uint16_t abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);

	/// @brief Shows the working set's active mask in both areas
	/// @param[in] workingSet The working set to show
	/// @param[in] maskReplaced True if the mask is a different one than before
	void show_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced);

	/// @brief Shows the working set's active soft key mask in the soft key area
	/// @param[in] workingSet The working set to show
	/// @param[in] maskReplaced True if the mask is a different one than before
	void show_active_soft_key_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced);

	/// @brief Empties both areas
	void working_set_cleared();

	/// @brief Redraws the active working set in both areas and the selector
	void repaint_data_and_soft_key_mask();

	/// @brief Gives the selector the working sets to list
	/// @param[in] workingSets The working sets in the order they are listed
	void update_drawn_working_sets(const std::vector<std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>> &workingSets);

	/// @brief Closes the working set's input dialog because another input replaced it
	/// @param[in] workingSet The working set whose dialog is closed
	void close_replaced_input_dialog(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);

	/// @brief Drops the working set from both areas
	/// @param[in] workingSet The working set that disconnected
	void on_working_set_disconnect(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);

	/// @brief Releases any held Button or Soft Key whose touch is gone
	void release_lost_presses();

	/// @brief Shows or hides the alarm ACK button below the working set selector
	/// @param[in] shouldBeVisible True to show the button
	void set_ack_button_visible(bool shouldBeVisible);

	void resized() override;

	/// @brief The working set selector
	WorkingSetSelectorComponent workingSetSelector;

	/// @brief The data mask area
	DataMaskRenderAreaComponent dataMaskRenderer;

private:
	class AckButton : public juce::TextButton
	{
	public:
		AckButton();

		void paintButton(juce::Graphics &g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

	private:
		static constexpr float LABEL_WIDTH_RATIO = 0.8f;
	};

	/// @brief Scrolls the list just far enough to show the active working set
	void handleAsyncUpdate() override;

	/// @brief Sizes the ACK button and the list above it to the data mask area's height
	void layout_working_set_column();

	/// @brief Sends the alarm ACK command when the ACK button is pressed or released
	void on_ack_button_state_change();

	juce::Viewport workingSetViewport;
	std::weak_ptr<isobus::VirtualTerminalServerManagedWorkingSet> shownWorkingSet;
	SoftKeyMaskRenderAreaComponent softKeyMaskRenderer;
	VTCore &core;
	AckButton ackButton;
	bool ackButtonPressed = false;
	float maskScale = 1.0f;
	float selectorScale = 1.0f;
};

#endif // SCREEN_COMPONENT_HPP

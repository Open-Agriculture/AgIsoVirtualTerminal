//================================================================================================
/// @file SoftKeyMaskRenderAreaComponent.hpp
///
/// @brief A component to hold all the data mask render components.
/// @author Adrian Del Grosso
///
/// @copyright 2023 Adrian Del Grosso
//================================================================================================
#ifndef SOFT_KEY_MASK_RENDER_AREA_COMPONENT_HPP
#define SOFT_KEY_MASK_RENDER_AREA_COMPONENT_HPP

#include "isobus/isobus/isobus_virtual_terminal_objects.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include "SoftKeyPageBar.hpp"

#include "JuceHeader.h"

#include <optional>
#include <vector>

class VTCore;

class SoftKeyMaskRenderAreaComponent : public Component
{
public:
	SoftKeyMaskRenderAreaComponent(VTCore &parentServer);

	void on_change_active_mask(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet, bool maskReplaced = false);

	void on_working_set_disconnect(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> workingSet);

	void paint(Graphics &g) override;

	void paintOverChildren(Graphics &g) override;

	// Used to calculate button press events
	void mouseDown(const MouseEvent &event) override;

	void mouseDrag(const MouseEvent &event) override;

	// Used to calculate button release events
	void mouseUp(const MouseEvent &event) override;

	/// @brief Releases the held Soft Key if its touch is gone. JUCE sends no mouseUp for a touch that ends behind a dialog.
	void release_lost_press();

private:
	static constexpr int PRESSED_RING_WIDTH = 3;

	void change_page(int delta);
	void update_page_bar(int pageCount);
	/// @brief Returns true if a Soft Key is held by another touch, so this one is ignored (ISO 11783-6 4.6.18)
	bool is_held_by_other_touch(const MouseEvent &event) const;
	/// @brief Releases the held Soft Key and runs its On Key Release macro
	void release_press();
	std::shared_ptr<isobus::VTObject> getClickedChildRecursive(std::shared_ptr<isobus::VTObject> object, int x, int y, std::vector<std::uint16_t> path = {});
	static bool objectCanBeClicked(std::shared_ptr<isobus::VTObject> object);
	static bool isClickWithinBounds(int clickXRelative, int clickYRelative, int objectX, int objectY, int objectWidth, int objectHeight);

	std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> parentWorkingSet;
	std::vector<std::shared_ptr<Component>> childComponents;
	VTCore &ownerServer;
	SoftKeyPageBar pageBar;
	juce::Rectangle<int> pressedKeyBounds;
	std::uint16_t pressedKeyID = isobus::NULL_OBJECT_ID;
	std::optional<juce::MouseInputSource> pressedTouch; ///< The touch or mouse that holds pressedKeyID
	juce::Time pressedTime; ///< When pressedTouch went down, as JUCE reuses a lifted finger's source for the next one
	std::uint16_t currentPage = 0;
	std::uint16_t previousActiveMaskID = isobus::NULL_OBJECT_ID;
	std::uint16_t previousSoftKeyMaskID = isobus::NULL_OBJECT_ID;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoftKeyMaskRenderAreaComponent)
};

#endif // SOFT_KEY_MASK_RENDER_AREA_COMPONENT_HPP

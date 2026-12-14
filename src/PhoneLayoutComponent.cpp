/*******************************************************************************
** @file       PhoneLayoutComponent.cpp
** @author     Gunics Balázs
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "PhoneLayoutComponent.hpp"

PhoneLayoutComponent::PhoneLayoutComponent(ServerMainComponent *serverToOwn) :
  server(serverToOwn)
{
	viewport.setViewedComponent(server.get(), false);
	viewport.setScrollBarsShown(true, false);
	viewport.setScrollOnDragMode(Viewport::ScrollOnDragMode::never);
	viewport.setScrollBarThickness(SCROLL_BAR_THICKNESS);
	addAndMakeVisible(viewport);

	// The cutout's insets can arrive after the first layout
	startTimer(500);
}

void PhoneLayoutComponent::paint(Graphics &graphics)
{
	graphics.fillAll(getLookAndFeel().findColour(ResizableWindow::backgroundColourId));
}

void PhoneLayoutComponent::resized()
{
	lay_out();
}

ApplicationCommandTarget *PhoneLayoutComponent::getNextCommandTarget()
{
	return server.get();
}

void PhoneLayoutComponent::getAllCommands(Array<CommandID> &)
{
}

void PhoneLayoutComponent::getCommandInfo(CommandID, ApplicationCommandInfo &)
{
}

bool PhoneLayoutComponent::perform(const InvocationInfo &)
{
	return false;
}

Rectangle<int> PhoneLayoutComponent::safe_area() const
{
	if (auto *display = Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds()))
	{
		const auto safeOnScreen = display->safeAreaInsets.subtractedFrom(display->logicalBounds.toNearestInt());
		return getLocalArea(nullptr, safeOnScreen).getIntersection(getLocalBounds());
	}
	return {};
}

void PhoneLayoutComponent::lay_out()
{
	lastSafeArea = safe_area();
	logShown = server->is_log_shown();
	viewport.setBounds(lastSafeArea.isEmpty() ? getLocalBounds() : lastSafeArea);

	// The masks fit the screen, and the log, when shown, gets a page of its own below them
	const int visibleHeight = viewport.getHeight();
	const int width = viewport.getWidth() - (logShown ? viewport.getScrollBarThickness() : 0);
	server->set_fitting_height(visibleHeight);
	server->setSize(width, logShown ? (2 * visibleHeight) : visibleHeight);
}

void PhoneLayoutComponent::timerCallback()
{
	if ((safe_area() != lastSafeArea) || (server->is_log_shown() != logShown))
	{
		lay_out();
	}
}

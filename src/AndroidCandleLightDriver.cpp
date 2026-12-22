/*******************************************************************************
** @file       AndroidCandleLightDriver.cpp
** @author     Gunics Balazs
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "AndroidCandleLightDriver.hpp"

#include "JuceHeader.h"

// JUCE looks these up on the Java main thread at startup, as other native threads can't find the app's classes
#define JNI_CLASS_MEMBERS(METHOD, STATICMETHOD, FIELD, STATICFIELD, CALLBACK) \
	STATICMETHOD(open, "open", "(Landroid/content/Context;)I")                  \
	STATICMETHOD(close, "close", "()V")

DECLARE_JNI_CLASS(CandleLightUsb, "org/openagriculture/agisovt/CandleLightUsb")
#undef JNI_CLASS_MEMBERS

AndroidCandleLightDriver::~AndroidCandleLightDriver()
{
	AndroidCandleLightDriver::close();
}

std::string AndroidCandleLightDriver::get_name() const
{
	return "candleLight / gs_usb (Android)";
}

bool AndroidCandleLightDriver::get_is_valid() const
{
	return (nullptr != adapter) && adapter->get_is_valid();
}

void AndroidCandleLightDriver::close()
{
	if (nullptr != adapter)
	{
		adapter->close();
		adapter.reset();
		juce::getEnv()->CallStaticVoidMethod(CandleLightUsb, CandleLightUsb.close);
	}
}

void AndroidCandleLightDriver::open()
{
	close();
	lastError.clear();

	const int fileDescriptor = juce::getEnv()->CallStaticIntMethod(CandleLightUsb, CandleLightUsb.open, juce::getAppContext().get());
	if (fileDescriptor < 0)
	{
		lastError = TRANS("No {adapter} adapter, or no permission to use it yet. Allow it when asked, or plug it in again to be asked again.").replace("{adapter}", "candleLight").toStdString();
		return;
	}

	adapter.reset(new isobus::AndroidCandleLightPlugin(fileDescriptor, BITRATE));
	adapter->open();
	if (!adapter->get_is_valid())
	{
		lastError = adapter->get_last_error();
		close();
	}
}

bool AndroidCandleLightDriver::read_frame(isobus::CANMessageFrame &canFrame)
{
	return (nullptr != adapter) && adapter->read_frame(canFrame);
}

bool AndroidCandleLightDriver::write_frame(const isobus::CANMessageFrame &canFrame)
{
	return (nullptr != adapter) && adapter->write_frame(canFrame);
}

std::string AndroidCandleLightDriver::get_last_error() const
{
	return (nullptr != adapter) ? adapter->get_last_error() : lastError;
}

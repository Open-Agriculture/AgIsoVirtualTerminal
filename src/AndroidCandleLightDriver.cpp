/*******************************************************************************
** @file       AndroidCandleLightDriver.cpp
** @author     Gunics Balazs
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#define JUCE_CORE_INCLUDE_JNI_HELPERS 1
#include "AndroidCandleLightDriver.hpp"

#include "JuceHeader.h"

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
		call_usb_helper("close", "()I");
	}
}

void AndroidCandleLightDriver::open()
{
	close();
	lastError.clear();

	const int fileDescriptor = call_usb_helper("open", "(Landroid/content/Context;)I");
	if (fileDescriptor < 0)
	{
		lastError = TRANS("No {adapter} adapter, or its USB permission is pending. Allow it, then start again.").replace("{adapter}", "candleLight").toStdString();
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

int AndroidCandleLightDriver::call_usb_helper(const char *method, const char *signature)
{
	// The app's class loader, so this works from any thread
	JNIEnv *env = juce::getEnv();
	const auto context = juce::getAppContext();
	const juce::LocalRef<jclass> contextClass(env->GetObjectClass(context.get()));
	const juce::LocalRef<jobject> loader(env->CallObjectMethod(context.get(), env->GetMethodID(contextClass.get(), "getClassLoader", "()Ljava/lang/ClassLoader;")));
	const juce::LocalRef<jclass> loaderClass(env->GetObjectClass(loader.get()));
	const juce::LocalRef<jstring> className(env->NewStringUTF("org.openagriculture.agisovt.CandleLightUsb"));
	const juce::LocalRef<jclass> usbClass(static_cast<jclass>(env->CallObjectMethod(loader.get(), env->GetMethodID(loaderClass.get(), "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;"), className.get())));

	int result = -1;
	if ((!env->ExceptionCheck()) && (nullptr != usbClass.get()))
	{
		const jmethodID methodId = env->GetStaticMethodID(usbClass.get(), method, signature);
		const bool takesContext = (')' != signature[1]);
		if (nullptr != methodId)
		{
			result = takesContext ? env->CallStaticIntMethod(usbClass.get(), methodId, context.get()) : env->CallStaticIntMethod(usbClass.get(), methodId);
		}
	}
	if (env->ExceptionCheck())
	{
		env->ExceptionClear();
		result = -1;
	}
	return result;
}

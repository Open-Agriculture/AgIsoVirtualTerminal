/*******************************************************************************
** @file       Main.hpp
** @author     Adrian Del Grosso
** @copyright  The Open-Agriculture Developers
*******************************************************************************/

#ifndef MAIN_HPP
#define MAIN_HPP

#include <JuceHeader.h>
#include "ASCIILogFile.hpp"
#include "AppImages.h"
#include "ServerMainComponent.hpp"
#include "TouchLookAndFeel.hpp"
#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/isobus/can_internal_control_function.hpp"
#include "isobus/isobus/can_network_manager.hpp"

//==============================================================================
class AgISOVirtualTerminalApplication : public juce::JUCEApplication
{
public:
	//==============================================================================
	AgISOVirtualTerminalApplication() {}

	const juce::String getApplicationName() override
	{
		return ProjectInfo::projectName;
	}

	const juce::String getApplicationVersion() override
	{
		return ProjectInfo::versionString;
	}

	static std::string getApplicationBuildInfo();
	static std::string getApplicationNameWithBuildInfo();

	bool moreThanOneInstanceAllowed() override
	{
		return true;
	}

	//==============================================================================
	void initialise(const juce::String &commandLineParameters) override
	{
		SystemStats::setApplicationCrashHandler(onCrash);

		// This has to happen before any window is created, because the main component sizes
		// itself from the menu bar height it gets from the look and feel.
		juce::LookAndFeel::setDefaultLookAndFeel(&touchLookAndFeel);

		juce::StringArray args;
		args.addTokens(commandLineParameters, true);

		std::uint8_t vtNumber = 0;
		std::string screenCaptureDir;
		for (const auto &arg : args)
		{
			if (arg.startsWith("--vt-number"))
			{
				vtNumber = arg.fromFirstOccurrenceOf("--vt-number=", false, false).getIntValue();
				if (0 == vtNumber || vtNumber > 32)
				{
					std::cout << "The VT number must be between 1 and 32";
					vtNumber = 0;
				}
			}

			if (arg.startsWith("--screen-capture-dir="))
			{
				screenCaptureDir = arg.fromFirstOccurrenceOf("--screen-capture-dir=", false, false).toStdString();
			}
		}

		mainWindow.reset(new MainWindow(getApplicationNameWithBuildInfo(), logFile, vtNumber, screenCaptureDir));
	}

	void shutdown() override
	{
		// The CAN and parsing threads call into the window, and not every quit goes through closeButtonPressed
		if (isobus::CANHardwareInterface::is_running())
		{
			isobus::CANHardwareInterface::stop();
		}
		if (nullptr != mainWindow)
		{
			mainWindow->get_server().save_window_state();
			mainWindow->get_server().join_parsing_threads();
		}
		mainWindow = nullptr;

		// The windows are gone, so nothing can reference the look and feel anymore. It has to be
		// cleared before it is destroyed with this application object.
		juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
	}

	//==============================================================================
	void systemRequestedQuit() override
	{
		// This is called when the app is being asked to quit: you can ignore this
		// request and let the app carry on running, or call quit() to allow the app to close.
		quit();
	}

	void anotherInstanceStarted(const juce::String &) override
	{
		// When another instance of the app is launched while this one is running,
		// this method is invoked, and the commandLine parameter tells you what
		// the other instance's command-line arguments were.
	}

	static void onCrash(void *)
	{
		auto stackTrace = SystemStats::getStackBacktrace();
		auto appDataDir = File(File::getSpecialLocation(File::userApplicationDataDirectory).getFullPathName() +
		                       File::getSeparatorString() +
		                       "Open-Agriculture" +
		                       File::getSeparatorString());
		auto currentTime = Time::getCurrentTime().toString(true, true, true, false);
		auto fileNameTime = currentTime;
		fileNameTime = currentTime.replaceCharacter(' ', '_');
		fileNameTime = currentTime.replaceCharacter(':', '_');

		if (!appDataDir.exists())
		{
			appDataDir.createDirectory();
		}

		auto outputFile = appDataDir.getChildFile(JUCEApplication::getInstance()->getApplicationName() + "_crash_" + currentTime + ".txt");
		outputFile.appendText(stackTrace);
	}

	//==============================================================================
	/*
        This class implements the desktop window that contains an instance of
        our MainComponent class.
    */
	class MainWindow : public juce::DocumentWindow
	{
	public:
		/**
     * @brief MainWindow
     * @param name - window name to be displayed in the window title
     * @param vtNumberCmdLineArg - in the range of 1 - 32
     * @param screenCaptureDir - path to the directory where the screen capture results will be saved
     */
		MainWindow(juce::String name, ASCIILogFile &canLog, int vtNumberCmdLineArg = 0, std::string screenCaptureDir = "");

		/* Note: Be careful if you override any DocumentWindow methods - the base
           class uses a lot of them, so by overriding you might break its functionality.
           It's best to do all your work in your content component instead, but if
           you really have to override any DocumentWindow methods, make sure your
           subclass also calls the superclass's method.
        */
		void closeButtonPressed() override;

		/// @brief Returns the VT, which on Android is inside the window's content
		/// @returns The VT
		ServerMainComponent &get_server() const;

	private:
		ServerMainComponent *server = nullptr; ///< Owned by the window's content
		std::shared_ptr<isobus::InternalControlFunction> serverInternalControlFunction;
		std::vector<std::shared_ptr<isobus::CANHardwarePlugin>> canDrivers;

		JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
	};

private:
	TouchLookAndFeel touchLookAndFeel;
	std::unique_ptr<MainWindow> mainWindow;
	ASCIILogFile logFile;
};

#endif // MAIN_HPP

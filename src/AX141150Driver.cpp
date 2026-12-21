/*******************************************************************************
** @file       AX141150Driver.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "AX141150Driver.hpp"

#include "isobus/isobus/can_stack_logger.hpp"

#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <csignal>

// JUCE looks these up on the Java main thread at startup, as other native threads can't find the app's classes
#define JNI_CLASS_MEMBERS(METHOD, STATICMETHOD, FIELD, STATICFIELD, CALLBACK)                                          \
	STATICMETHOD(pairedDevices, "pairedDevices", "(Landroid/content/Context;)[Ljava/lang/String;")                       \
	STATICMETHOD(prepare, "prepare", "(Landroid/content/Context;Ljava/lang/String;)Landroid/bluetooth/BluetoothSocket;") \
	STATICMETHOD(connect, "connect", "(Landroid/bluetooth/BluetoothSocket;I)Z")                                          \
	STATICMETHOD(close, "close", "(Ljava/io/Closeable;)V")

DECLARE_JNI_CLASS(BluetoothLink, "org/openagriculture/agisovt/BluetoothLink")
#undef JNI_CLASS_MEMBERS

/// @brief Makes a descriptor refer to what another one does, as dup3() does, but also when a signal interrupts it
/// @param[in] source The descriptor to copy
/// @param[in] target The descriptor to replace
/// @returns `true` if the target now refers to what the source does
static bool replace_descriptor(int source, int target)
{
	int result = -1;

	do
	{
		result = dup3(source, target, O_CLOEXEC);
	} while ((-1 == result) && (EINTR == errno));
	return -1 != result;
}

/// @brief Connects the Java side of the app to a device, and to the driver's end of a socket pair
/// @param[in] bluetoothSocket The Java socket from prepare(), or nullptr if it could not be made
/// @param[in] driverEnd The Java side's end of the socket pair, which it owns from here on, whether it connects or not
/// @returns `true` once connected
static bool connect_link(jobject bluetoothSocket, int driverEnd)
{
	if (nullptr == bluetoothSocket)
	{
		::close(driverEnd);
		return false;
	}
	auto *env = getEnv();
	const jboolean connected = env->CallStaticBooleanMethod(BluetoothLink, BluetoothLink.connect, bluetoothSocket, driverEnd);

	if (env->ExceptionCheck())
	{
		env->ExceptionClear();
		return false;
	}
	return JNI_FALSE != connected;
}

AX141150Driver::AX141150Driver(const std::string &address) :
  AX141150Driver(address, ::open("/dev/null", O_RDWR | O_CLOEXEC))
{
}

AX141150Driver::AX141150Driver(const std::string &address, int reservedDescriptor) :
  AX141150Plugin("fd:" + std::to_string(reservedDescriptor)),
  Thread("AX141150 connect"),
  address(address),
  reservedDescriptor(reservedDescriptor)
{
	// So a dropped link fails the driver's writes with EPIPE instead of killing the app
	std::signal(SIGPIPE, SIG_IGN);
}

AX141150Driver::~AX141150Driver()
{
	cancel_connect();

	if (reservedDescriptor >= 0)
	{
		::close(reservedDescriptor);
	}
}

void AX141150Driver::connect(std::function<void()> onFinished)
{
	auto *env = getEnv();
	LocalRef<jobject> socket(env->CallStaticObjectMethod(BluetoothLink, BluetoothLink.prepare, getAppContext().get(), javaString(String(address)).get()));

	if (env->ExceptionCheck())
	{
		env->ExceptionClear();
		socket.clear();
	}
	bluetoothSocket = GlobalRef(socket);
	onConnectFinished = std::move(onFinished);
	startThread();
}

void AX141150Driver::cancel_connect()
{
	if (isThreadRunning())
	{
		getEnv()->CallStaticVoidMethod(BluetoothLink, BluetoothLink.close, bluetoothSocket.get()); // Ends the blocking connect
		stopThread(-1);
	}
	close();
}

void AX141150Driver::open()
{
}

std::string AX141150Driver::get_last_error() const
{
	if (connectFailed)
	{
		return TRANS("Could not connect to the Bluetooth device. Check that it is on and in range.").toStdString();
	}
	return AX141150Plugin::get_last_error();
}

std::vector<isobus::CANDeviceInfo> AX141150Driver::get_available_devices()
{
	std::vector<isobus::CANDeviceInfo> result;
	auto *env = getEnv();
	LocalRef<jobjectArray> devices(static_cast<jobjectArray>(env->CallStaticObjectMethod(BluetoothLink, BluetoothLink.pairedDevices, getAppContext().get())));

	if (env->ExceptionCheck() || (nullptr == devices.get()))
	{
		env->ExceptionClear();
		return result;
	}

	for (jsize i = 0; i < env->GetArrayLength(devices.get()); i++)
	{
		LocalRef<jstring> entry(static_cast<jstring>(env->GetObjectArrayElement(devices.get(), i)));
		const String text = juceString(entry.get());
		const int separator = text.lastIndexOfChar('\n'); // "name\naddress", and the name can hold anything but the address can't hold a newline

		if (separator < 0)
		{
			continue;
		}
		isobus::CANDeviceInfo device;
		device.name = text.substring(separator + 1).toStdString();
		device.serial = device.name;
		device.description = text.substring(0, separator).toStdString();
		result.push_back(device);
	}
	return result;
}

void AX141150Driver::run()
{
	open_link();
	juce::MessageManager::callAsync(onConnectFinished);
}

void AX141150Driver::open_link()
{
	connectFailed = false;

	const int nullDevice = ::open("/dev/null", O_RDWR | O_CLOEXEC);
	int ends[2] = { -1, -1 };

	if ((reservedDescriptor < 0) || (nullDevice < 0) || (0 != socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends)))
	{
		isobus::CANStackLogger::error("[AX141150]: Could not make the connection to the Bluetooth link, errno " + std::to_string(errno));
		connectFailed = true;
		if (nullDevice >= 0)
		{
			::close(nullDevice);
		}
		return;
	}

	bool connected = false;

	if (replace_descriptor(ends[1], reservedDescriptor))
	{
		connected = connect_link(bluetoothSocket.get(), ends[0]);
	}
	else
	{
		isobus::CANStackLogger::error("[AX141150]: Could not hand the connection to the driver, errno " + std::to_string(errno));
		::close(ends[0]);
	}
	::close(ends[1]);
	connectFailed = !connected;

	if (connected)
	{
		AX141150Plugin::open();
	}

	// So the driver closing its own copy is what ends the connection
	if (!replace_descriptor(nullDevice, reservedDescriptor))
	{
		isobus::CANStackLogger::error("[AX141150]: Could not release the connection, errno " + std::to_string(errno));
	}
	::close(nullDevice);
}

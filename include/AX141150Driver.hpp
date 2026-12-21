//================================================================================================
/// @file AX141150Driver.hpp
///
/// @brief The AX141150 driver of this app: the stack's driver on desktops, and on Android one that
/// connects through the Java side of the app.
/// @author Sujan Dumaru
///
/// @copyright 2026 The Open-Agriculture Contributors
//================================================================================================
#ifndef AX141150_DRIVER_HPP
#define AX141150_DRIVER_HPP

#include "isobus/hardware_integration/axiomatic_ax141150_plugin.hpp"

#include <JuceHeader.h>

#include <atomic>
#include <functional>
#include <string>
#include <vector>

#if JUCE_ANDROID
/// @brief Android gives apps no native Bluetooth sockets, so org.openagriculture.agisovt.BluetoothLink pumps the
/// bytes between a Java BluetoothSocket and a socket pair, which the stack's driver opens as the port "fd:N".
/// Connecting blocks for seconds while the device is off, so connect() does it on a thread before the CAN interface is started.
class AX141150Driver : public isobus::AX141150Plugin
  , private juce::Thread
{
public:
	/// @brief Constructor
	/// @param[in] address The Bluetooth address of the paired AX141150 to connect to
	explicit AX141150Driver(const std::string &address);

	/// @brief Cancels a connect() in progress, and closes the descriptor that the connection is handed to the stack's driver in
	~AX141150Driver() override;

	AX141150Driver(const AX141150Driver &) = delete;
	AX141150Driver &operator=(const AX141150Driver &) = delete;

	/// @brief Connects to the device and opens the stack's driver on the connection, on another thread
	/// @details Call it once per driver, before the CAN interface is started.
	/// @param[in] onFinished Called on the message thread when done. get_is_valid() then tells if it worked.
	void connect(std::function<void()> onFinished);

	/// @brief Ends a connect() in progress and closes the connection
	void cancel_connect();

	/// @brief Does nothing, as connect() has already opened the driver
	void open() override;

	/// @brief Returns why the last connect() failed
	/// @returns That the device could not be connected, or else the stack's driver's last error
	std::string get_last_error() const override;

	/// @brief Lists the paired Bluetooth devices
	/// @details Other paired devices are listed too, as a device doesn't tell what it is. The list is empty
	/// until the app is allowed to use nearby devices.
	/// @returns A device per paired device, with its Bluetooth address as `name` and `serial`, and its Bluetooth name as `description`
	static std::vector<isobus::CANDeviceInfo> get_available_devices();

private:
	/// @brief Constructor that gets the descriptor first, because the stack's driver is given its port in its constructor
	/// @param[in] address The Bluetooth address of the paired AX141150 to connect to
	/// @param[in] reservedDescriptor The descriptor N of the port "fd:N", or -1 if none could be made
	AX141150Driver(const std::string &address, int reservedDescriptor);

	/// @brief Runs connect() on this driver's thread
	void run() override;

	/// @brief Connects to the device, then opens the stack's driver on the connection
	void open_link();

	std::string address; ///< The Bluetooth address to connect to
	int reservedDescriptor; ///< The descriptor N of the stack's driver's port "fd:N"
	GlobalRef bluetoothSocket; ///< The Java socket of connect(), which closing from another thread ends
	std::function<void()> onConnectFinished; ///< Called on the message thread when connect() is done
	std::atomic<bool> connectFailed{ false }; ///< `true` if the last connect() could not connect, read when the VT asks why
};
#else
using AX141150Driver = isobus::AX141150Plugin;
#endif

#endif // AX141150_DRIVER_HPP

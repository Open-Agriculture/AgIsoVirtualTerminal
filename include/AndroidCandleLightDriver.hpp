//================================================================================================
/// @file       AndroidCandleLightDriver.hpp
///
/// @brief      Opens a candleLight adapter through Android's USB manager for the stack's driver
/// @author     Gunics Balazs
///
/// @copyright  The Open-Agriculture Developers
//================================================================================================

#ifndef ANDROID_CANDLELIGHT_DRIVER_HPP
#define ANDROID_CANDLELIGHT_DRIVER_HPP

#include "isobus/hardware_integration/candlelight_android_plugin.hpp"

#include <memory>
#include <string>

class AndroidCandleLightDriver : public isobus::CANHardwarePlugin
{
public:
	/// @brief Closes the adapter
	~AndroidCandleLightDriver() override;

	/// @brief Returns the driver's name
	/// @returns The name
	std::string get_name() const override;

	/// @brief Returns if the adapter is open
	/// @returns `true` if open
	bool get_is_valid() const override;

	/// @brief Closes the adapter, then its USB connection
	void close() override;

	/// @brief Asks Android for the adapter and opens it at 250 kbit/s
	void open() override;

	/// @brief Reads a frame
	/// @param[in, out] canFrame The frame read
	/// @returns `true` if a frame was read
	bool read_frame(isobus::CANMessageFrame &canFrame) override;

	/// @brief Writes a frame
	/// @param[in] canFrame The frame to write
	/// @returns `true` if the frame was written
	bool write_frame(const isobus::CANMessageFrame &canFrame) override;

	/// @brief Returns why the adapter isn't open
	/// @returns The last error
	std::string get_last_error() const override;

private:
	/// @brief Calls a static method of the Java CandleLightUsb class
	/// @param[in] method The method's name
	/// @param[in] signature The method's JNI signature
	/// @returns The method's int result, or -1 if it couldn't be called
	static int call_usb_helper(const char *method, const char *signature);

	static constexpr std::uint32_t BITRATE = 250000; ///< ISOBUS

	std::unique_ptr<isobus::AndroidCandleLightPlugin> adapter; ///< Set while open
	std::string lastError; ///< Why opening failed
};

#endif // ANDROID_CANDLELIGHT_DRIVER_HPP

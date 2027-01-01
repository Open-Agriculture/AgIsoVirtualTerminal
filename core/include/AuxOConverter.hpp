//================================================================================================
/// @file AuxOConverter.hpp
///
/// @brief Declares the converter that shows AUX-O buttons as AUX-N inputs.
/// @author Gunics Balázs
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef AUX_O_CONVERTER_HPP
#define AUX_O_CONVERTER_HPP

#include "isobus/hardware_integration/can_hardware_plugin.hpp"
#include "isobus/isobus/can_internal_control_function.hpp"
#include "isobus/isobus/isobus_virtual_terminal_client.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

/// @brief One button of an AUX-O unit, with the values of an AUX-N button (ISO 11783-6 J.7.4 and Table J.5 type 2)
class AuxOButton
{
public:
	/// @brief Takes a status that the unit sent
	/// @param[in] status 0 is off, 1 pressed and 2 held
	void on_status(std::uint8_t status);

	/// @brief Lets go of the button if the unit stopped repeating its status
	/// @param[in] elapsed_ms The time since the last call
	void update(std::uint32_t elapsed_ms);

	/// @brief Returns the state of the button
	/// @returns 0 is off, 1 pressed and 2 held
	std::uint8_t get_state() const;

	/// @brief Returns how often the button was pressed
	/// @returns The count, which rolls over
	std::uint16_t get_transitions() const;

	/// @brief Returns if the unit does not send the button's status
	/// @returns True if it was not received for TIMEOUT_MS
	bool get_is_silent() const;

	static constexpr std::uint32_t TIMEOUT_MS = 2500; ///< The unit repeats each status once per second

private:
	std::uint32_t silent_ms = TIMEOUT_MS;
	std::uint16_t transitions = 0;
	std::uint8_t state = 0;
	bool isReady = false; ///< A button that is held when it is first seen has to be let go once
};

/// @brief An AUX-N input unit, whose inputs are the buttons of an AUX-O unit on the bus
/// @details A version 3 VT may not assign AUX-O inputs (ISO 11783-6 J.4.1). The converter is a unit of its own on the
/// bus, so working sets see its inputs like any other. It connects to the primary VT, which is this one or another on the bus.
class AuxOConverter
{
public:
	/// @brief Constructor
	/// @param[in] serverControlFunction The control function of this VT, whose identity number the converter shares
	explicit AuxOConverter(std::shared_ptr<isobus::InternalControlFunction> serverControlFunction);

	/// @brief Destructor. Stop the CAN interface first.
	~AuxOConverter();

	AuxOConverter(const AuxOConverter &) = delete;
	AuxOConverter &operator=(const AuxOConverter &) = delete;

	/// @brief Switches the converter on or off, also while the CAN interface runs
	/// @param[in] shouldBeEnabled True to switch it on
	void set_enabled(bool shouldBeEnabled);

	/// @brief Returns if the converter is switched on
	/// @returns True if it is on
	bool get_is_enabled() const;

	/// @brief Joins the CAN interface. Call it before each start of the interface, which needs two channels.
	void attach();

	static constexpr std::uint8_t CHANNEL = 1; ///< The CAN channel inside the program
	static constexpr std::uint8_t NUMBER_OF_BUTTONS = 8;

private:
	class InternalChannel;

	static constexpr std::uint8_t BUS_CHANNEL = 0;
	static constexpr std::uint8_t NO_UNIT = 255; ///< As the mask shows it
	static constexpr std::uint8_t PREFERRED_ADDRESS = 0xA0;

	// These run on the thread of the CAN interface
	void on_bus_frame(const isobus::CANMessageFrame &frame);
	void on_transmitted_frame(const isobus::CANMessageFrame &frame);
	void update();
	void connect();
	void disconnect();
	void show(std::uint16_t objectID, std::uint32_t value, std::uint32_t &shownValue);

	std::shared_ptr<isobus::InternalControlFunction> server;
	std::shared_ptr<InternalChannel> channel;
	std::shared_ptr<isobus::InternalControlFunction> controlFunction;
	std::shared_ptr<isobus::PartneredControlFunction> terminal;
	std::unique_ptr<isobus::VirtualTerminalClient> client; ///< nullptr while the converter is off
	std::array<AuxOButton, NUMBER_OF_BUTTONS> buttons;
	std::array<std::uint32_t, NUMBER_OF_BUTTONS> shownStates{};
	std::uint32_t receivedMessages = 0;
	std::uint32_t shownMessages = 0;
	std::uint32_t shownUnit = NO_UNIT;
	std::uint32_t lastUpdate_ms = 0;
	std::uint8_t unitAddress = NO_UNIT; ///< The AUX-O unit that is converted, the first one heard
	std::atomic_bool isEnabled{ false };
};

#endif // AUX_O_CONVERTER_HPP

/*******************************************************************************
** @file       AuxOConverter.cpp
** @author     Gunics Balázs
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "AuxOConverter.hpp"
#include "AuxOConverterPool.hpp"

#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/isobus/can_network_manager.hpp"
#include "isobus/isobus/can_stack_logger.hpp"
#include "isobus/utility/system_timing.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>

void AuxOButton::on_status(std::uint8_t status)
{
	const std::uint8_t newState = (2 >= status) ? status : 0;

	silent_ms = 0;
	isReady = isReady || (0 == newState);
	if (isReady)
	{
		if ((0 == state) && (0 != newState))
		{
			transitions++;
		}
		state = newState;
	}
}

void AuxOButton::update(std::uint32_t elapsed_ms)
{
	silent_ms = std::min(TIMEOUT_MS, silent_ms + elapsed_ms);
	if (get_is_silent())
	{
		state = 0;
		isReady = false;
	}
}

std::uint8_t AuxOButton::get_state() const
{
	return state;
}

std::uint16_t AuxOButton::get_transitions() const
{
	return transitions;
}

bool AuxOButton::get_is_silent() const
{
	return TIMEOUT_MS <= silent_ms;
}

/// @brief The converter's side of the bus. The stack does not give a control function the frames of another one
/// on its channel, so the converter and the VT are on two channels that pass their frames to each other.
class AuxOConverter::InternalChannel : public isobus::CANHardwarePlugin
{
public:
	std::string get_name() const override
	{
		return "AUX-O converter";
	}

	bool get_is_valid() const override
	{
		return isOpen;
	}

	void open() override
	{
		isOpen = true;
	}

	void close() override
	{
		isOpen = false;
		const std::lock_guard<std::mutex> lock(framesMutex);
		frames.clear();
	}

	bool read_frame(isobus::CANMessageFrame &frame) override
	{
		std::unique_lock<std::mutex> lock(framesMutex);
		const bool hasFrame = frameArrived.wait_for(lock, std::chrono::milliseconds(50), [this]() { return !frames.empty(); });

		if (hasFrame)
		{
			frame = frames.front();
			frames.pop_front();
		}
		return hasFrame;
	}

	bool write_frame(const isobus::CANMessageFrame &frame) override
	{
		const bool isSent = (nullptr != busDriver) && busDriver->get_is_valid() && busDriver->write_frame(frame);

		if (isSent)
		{
			auto received = frame;
			received.channel = BUS_CHANNEL;
			isobus::CANNetworkManager::CANNetwork.process_receive_can_message_frame(received);
		}
		return isSent;
	}

	void add_frame(const isobus::CANMessageFrame &frame)
	{
		const std::lock_guard<std::mutex> lock(framesMutex);
		frames.push_back(frame);
		frameArrived.notify_one();
	}

	std::shared_ptr<isobus::CANHardwarePlugin> busDriver; ///< Only changed while the CAN interface is stopped

private:
	std::mutex framesMutex;
	std::condition_variable frameArrived;
	std::deque<isobus::CANMessageFrame> frames;
	std::atomic_bool isOpen{ false };
};

AuxOConverter::AuxOConverter(std::shared_ptr<isobus::InternalControlFunction> serverControlFunction) :
  server(std::move(serverControlFunction)), channel(std::make_shared<InternalChannel>())
{
}

AuxOConverter::~AuxOConverter()
{
	disconnect();
}

void AuxOConverter::set_enabled(bool shouldBeEnabled)
{
	isEnabled = shouldBeEnabled;
}

bool AuxOConverter::get_is_enabled() const
{
	return isEnabled;
}

void AuxOConverter::attach()
{
	using Hardware = isobus::CANHardwareInterface;

	channel->busDriver = Hardware::get_assigned_can_channel_frame_handler(BUS_CHANNEL);
	if (nullptr == Hardware::get_assigned_can_channel_frame_handler(CHANNEL))
	{
		Hardware::assign_can_channel_frame_handler(CHANNEL, channel);
	}
	// Stopping the interface removes its listeners
	Hardware::get_can_frame_received_event_dispatcher().add_listener([this](const isobus::CANMessageFrame &frame) { on_bus_frame(frame); });
	Hardware::get_can_frame_transmitted_event_dispatcher().add_listener([this](const isobus::CANMessageFrame &frame) { on_transmitted_frame(frame); });
	Hardware::get_periodic_update_event_dispatcher().add_listener([this]() { update(); });
}

void AuxOConverter::on_bus_frame(const isobus::CANMessageFrame &frame)
{
	constexpr std::uint32_t PGN_MASK = 0x3FFFF00;
	constexpr std::uint32_t STATUS_TO_ALL = 0xE6FF00;
	constexpr std::uint8_t FIRST_BROADCAST_FORMAT = 0xF0;
	constexpr std::uint8_t AUXILIARY_INPUT_TYPE_1_STATUS = 0x21;

	if ((nullptr == client) || (BUS_CHANNEL != frame.channel) || (!frame.isExtendedFrame))
	{
		return;
	}

	const auto destination = static_cast<std::uint8_t>((frame.identifier >> 8) & 0xFF);
	if ((STATUS_TO_ALL == (frame.identifier & PGN_MASK)) && (isobus::CAN_DATA_LENGTH == frame.dataLength) && (AUXILIARY_INPUT_TYPE_1_STATUS == frame.data[0]))
	{
		const auto sender = static_cast<std::uint8_t>(frame.identifier & 0xFF);

		if (NO_UNIT == unitAddress)
		{
			unitAddress = sender;
			isobus::CANStackLogger::info("[AUX-O]: Converting the buttons of the unit at address " + std::to_string(sender));
		}
		if ((sender == unitAddress) && (NUMBER_OF_BUTTONS > frame.data[1]))
		{
			buttons.at(frame.data[1]).on_status(frame.data[6]);
			receivedMessages++;
		}
	}
	else if ((FIRST_BROADCAST_FORMAT > ((frame.identifier >> 16) & 0xFF)) &&
	         ((isobus::BROADCAST_CAN_ADDRESS == destination) || (controlFunction->get_address() == destination)))
	{
		// Address claims, requests and the messages of a primary VT that is not this one
		channel->add_frame(frame);
	}
}

void AuxOConverter::on_transmitted_frame(const isobus::CANMessageFrame &frame)
{
	if ((nullptr != client) && (BUS_CHANNEL == frame.channel))
	{
		channel->add_frame(frame);
	}
}

void AuxOConverter::update()
{
	const std::uint32_t now_ms = isobus::SystemTiming::get_timestamp_ms();
	const std::uint32_t elapsed_ms = now_ms - lastUpdate_ms;
	lastUpdate_ms = now_ms;

	if (isEnabled && (nullptr == client))
	{
		connect();
	}
	else if ((!isEnabled) && (nullptr != client))
	{
		disconnect();
	}

	if (nullptr != client)
	{
		for (std::uint8_t i = 0; i < NUMBER_OF_BUTTONS; i++)
		{
			auto &button = buttons.at(i);
			button.update(elapsed_ms);
			client->update_auxiliary_input(static_cast<std::uint16_t>(AuxOConverterPool::FIRST_INPUT + i), button.get_state(), button.get_transitions());
			show(static_cast<std::uint16_t>(AuxOConverterPool::FIRST_STATE + i), button.get_state(), shownStates.at(i));
		}
		if ((NO_UNIT != unitAddress) && std::all_of(buttons.begin(), buttons.end(), [](const AuxOButton &button) { return button.get_is_silent(); }))
		{
			isobus::CANStackLogger::warn("[AUX-O]: The unit does not send its buttons any more, so they are let go");
			unitAddress = NO_UNIT;
		}
		show(AuxOConverterPool::UNIT_ADDRESS, unitAddress, shownUnit);
		show(AuxOConverterPool::MESSAGE_COUNT, receivedMessages - (receivedMessages % NUMBER_OF_BUTTONS), shownMessages);
		client->update();
	}
}

void AuxOConverter::connect()
{
	using Parameter = isobus::NAME::NAMEParameters;
	const auto serverNAME = server->get_NAME();
	auto &network = isobus::CANNetworkManager::CANNetwork;

	// The same in each session, as working sets remember the unit of an assignment by its NAME
	isobus::NAME converterNAME(0);
	converterNAME.set_arbitrary_address_capable(true);
	converterNAME.set_industry_group(2);
	converterNAME.set_function_code(static_cast<std::uint8_t>(isobus::NAME::Function::IOController));
	converterNAME.set_identity_number(serverNAME.get_identity_number());
	converterNAME.set_manufacturer_code(serverNAME.get_manufacturer_code());

	const std::vector<isobus::NAMEFilter> filters = {
		isobus::NAMEFilter(Parameter::FunctionCode, static_cast<std::uint8_t>(isobus::NAME::Function::VirtualTerminal)),
		isobus::NAMEFilter(Parameter::FunctionInstance, 0) // Only the primary VT assigns inputs
	};

	controlFunction = network.create_internal_control_function(converterNAME, CHANNEL, PREFERRED_ADDRESS);
	terminal = network.create_partnered_control_function(CHANNEL, filters);
	client = std::make_unique<isobus::VirtualTerminalClient>(terminal, controlFunction);
	client->set_object_pool(0, AuxOConverterPool::DATA.data(), static_cast<std::uint32_t>(AuxOConverterPool::DATA.size()), AuxOConverterPool::VERSION);
	client->set_object_pool_scaling(0, 480, 60);
	client->set_auxiliary_input_model_identification_code(1);
	for (std::uint8_t i = 0; i < NUMBER_OF_BUTTONS; i++)
	{
		client->add_auxiliary_input_object_id(static_cast<std::uint16_t>(AuxOConverterPool::FIRST_INPUT + i));
	}
	client->initialize(false);
}

void AuxOConverter::disconnect()
{
	if (nullptr != client)
	{
		client->terminate();
		client.reset();
		isobus::CANNetworkManager::CANNetwork.deactivate_control_function(terminal);
		isobus::CANNetworkManager::CANNetwork.deactivate_control_function(controlFunction);
		terminal.reset();
		controlFunction.reset();
		buttons = {};
		shownStates = {};
		receivedMessages = 0;
		shownMessages = 0;
		shownUnit = NO_UNIT;
		unitAddress = NO_UNIT;
	}
}

void AuxOConverter::show(std::uint16_t objectID, std::uint32_t value, std::uint32_t &shownValue)
{
	if ((shownValue != value) && client->get_is_connected() && client->send_change_numeric_value(objectID, value))
	{
		shownValue = value;
	}
}

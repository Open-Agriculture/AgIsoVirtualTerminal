//================================================================================================
/// @file DiagnosticsComponent.cpp
///
/// @brief Implements a GUI component to display the active (DM1) and previously active (DM2)
/// diagnostic trouble codes reported by control functions on the bus.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#include "DiagnosticsComponent.hpp"

#include "ManufacturerMap.hpp"

#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/isobus/can_general_parameter_group_numbers.hpp"
#include "isobus/isobus/can_network_manager.hpp"
#include "isobus/isobus/can_parameter_group_number_request_protocol.hpp"

#include <algorithm>

/// @brief Returns coloured labels for the lamps a DM1 message reports as on
/// @param[in] lampStatus The first byte of the DM1 payload (lamp status)
/// @param[in] lampFlash The second byte of the DM1 payload (lamp flash)
/// @param[in] font The font used to render each lamp label
static AttributedString lamp_summary(std::uint8_t lampStatus, std::uint8_t lampFlash, const Font &font)
{
	AttributedString retVal;

	if ((0xFF == lampStatus) && (0xFF == lampFlash))
	{
		// ISO 11783 mode sends 0xFF for both lamp bytes, meaning "not available"
		retVal.append(" [LAMPS N/A]", font, Colours::grey);
	}
	else
	{
		if (0x01 == ((lampStatus >> 6) & 0x03))
		{
			retVal.append(" [MIL]", font, Colours::orange);
		}
		if (0x01 == ((lampStatus >> 4) & 0x03))
		{
			retVal.append(" [STOP]", font, Colours::red);
		}
		if (0x01 == ((lampStatus >> 2) & 0x03))
		{
			retVal.append(" [WARN]", font, Colours::yellow);
		}
		if (0x01 == (lampStatus & 0x03))
		{
			retVal.append(" [PROTECT]", font, Colours::orange);
		}
	}
	return retVal;
}

DiagnosticsComponent::DiagnosticsComponent(std::shared_ptr<isobus::InternalControlFunction> serverControlFunction, const isobus::LanguageCommandInterface &languageCommandInterface) :
  serverControlFunction(std::move(serverControlFunction)),
  languageCommandInterface(languageCommandInterface)
{
	setSize(WIDTH, LINE_HEIGHT);
	isobus::CANNetworkManager::CANNetwork.add_any_control_function_parameter_group_number_callback(static_cast<std::uint32_t>(isobus::CANLibParameterGroupNumber::DiagnosticMessage1), process_dm1_message, this);
	isobus::CANNetworkManager::CANNetwork.add_any_control_function_parameter_group_number_callback(static_cast<std::uint32_t>(isobus::CANLibParameterGroupNumber::DiagnosticMessage2), process_dm2_message, this);
	isobus::CANNetworkManager::CANNetwork.add_any_control_function_parameter_group_number_callback(static_cast<std::uint32_t>(isobus::CANLibParameterGroupNumber::Acknowledge), process_acknowledgement, this);
	startTimer(1000);
}

DiagnosticsComponent::~DiagnosticsComponent()
{
	stopTimer();
	isobus::CANNetworkManager::CANNetwork.remove_any_control_function_parameter_group_number_callback(static_cast<std::uint32_t>(isobus::CANLibParameterGroupNumber::DiagnosticMessage1), process_dm1_message, this);
	isobus::CANNetworkManager::CANNetwork.remove_any_control_function_parameter_group_number_callback(static_cast<std::uint32_t>(isobus::CANLibParameterGroupNumber::DiagnosticMessage2), process_dm2_message, this);
	isobus::CANNetworkManager::CANNetwork.remove_any_control_function_parameter_group_number_callback(static_cast<std::uint32_t>(isobus::CANLibParameterGroupNumber::Acknowledge), process_acknowledgement, this);
}

void DiagnosticsComponent::paint(Graphics &g)
{
	g.fillAll(Colours::black);
	g.setFont(FONT_HEIGHT);

	draw_heading(g, TRANS("Active codes"), 0);

	int line = 1;

	if (sources.empty())
	{
		g.setColour(Colours::grey);
		g.drawFittedText(TRANS("No active DTCs"), 4, line * LINE_HEIGHT, getWidth() - 4, LINE_HEIGHT, Justification::centredLeft, 1);
	}

	for (const auto &source : sources)
	{
		const auto &entry = source.second;

		const auto sourceLayout = source_summary_layout(entry.address, entry.manufacturerName, lamp_summary(entry.lampStatus, entry.lampFlash, Font{ FontOptions(FONT_HEIGHT) }), getWidth());
		const auto sourceHeight = jmax(1, sourceLayout.getNumLines()) * LINE_HEIGHT;
		sourceLayout.draw(g, Rectangle<float>(4.0f, static_cast<float>(line * LINE_HEIGHT), static_cast<float>(getWidth() - 4), static_cast<float>(sourceHeight)));
		line = draw_code_table(g, entry.activeDTCs, Colours::yellow, line + (sourceHeight / LINE_HEIGHT));
	}

	if (0 != previousCodesReadNumber)
	{
		draw_previous_codes(g);
	}
}

void DiagnosticsComponent::update_content_height()
{
	int numberOfLines = sources.empty() ? 2 : 1;

	for (const auto &source : sources)
	{
		const auto &entry = source.second;
		const auto sourceLayout = source_summary_layout(entry.address, entry.manufacturerName, lamp_summary(entry.lampStatus, entry.lampFlash, Font{ FontOptions(FONT_HEIGHT) }), getWidth());

		numberOfLines += jmax(1, sourceLayout.getNumLines()) + 1 + static_cast<int>(entry.activeDTCs.size());
	}

	if (0 != previousCodesReadNumber)
	{
		previousCodesLine = numberOfLines + 1;
		numberOfLines = previousCodesLine + (previousCodes.empty() ? 2 : 1);

		for (const auto &device : previousCodes)
		{
			const auto &entry = device.second;

			numberOfLines += jmax(1, previous_codes_layout(entry).getNumLines());
			numberOfLines += entry.codes.empty() ? 0 : (1 + static_cast<int>(entry.codes.size()));
		}
	}

	int newHeight = numberOfLines * LINE_HEIGHT;
	auto *parentViewport = findParentComponentOfClass<Viewport>();

	if (nullptr != parentViewport)
	{
		newHeight = jmax(newHeight, parentViewport->getMaximumVisibleHeight());
	}
	setSize(getWidth(), newHeight);
	repaint();
}

void DiagnosticsComponent::read_previous_codes()
{
	if (is_reading_previous_codes())
	{
		return;
	}

	previousCodesReadNumber++;
	isLastTry = false;
	previousCodesReadTime = Time::getCurrentTime();
	wasRunningAtRead = isobus::CANHardwareInterface::is_running();
	previousCodes.clear();

	for (const auto &controlFunction : isobus::CANNetworkManager::CANNetwork.get_control_functions(false))
	{
		// The stack still lists the devices while CAN is stopped, but they can't be asked
		if (wasRunningAtRead &&
		    (nullptr != controlFunction) &&
		    (serverControlFunction->get_can_port() == controlFunction->get_can_port()) &&
		    (isobus::ControlFunction::Type::Internal != controlFunction->get_type()))
		{
			previousCodes[controlFunction->get_NAME().get_full_name()] = { controlFunction->get_address(), manufacturer_name(controlFunction->get_NAME()), PreviousCodesStatus::Waiting, {} };
		}
	}
	previous_codes_changed();

	if (is_reading_previous_codes())
	{
		request_previous_codes();
	}
}

int DiagnosticsComponent::get_previous_codes_y() const
{
	return previousCodesLine * LINE_HEIGHT;
}

void DiagnosticsComponent::process_dm1_message(const isobus::CANMessage &message, void *parent)
{
	auto *component = static_cast<DiagnosticsComponent *>(parent);
	auto source = message.get_source_control_function();
	const auto &data = message.get_data();

	if ((nullptr == component) ||
	    (nullptr == source) ||
	    (isobus::ControlFunction::Type::Internal == source->get_type()) ||
	    (data.size() < 8))
	{
		// The VT's own DM1 broadcasts are not shown; the panel is for the other devices on the bus
		return;
	}

	SourceEntry entry;
	entry.address = source->get_address();
	entry.manufacturerName = manufacturer_name(source->get_NAME());
	entry.lampStatus = data.at(0);
	entry.lampFlash = data.at(1);
	entry.lastSeenTimestamp = Time::getMillisecondCounter();
	entry.activeDTCs = parse_trouble_codes(data);

	// DM1 arrives on the CAN thread, and the sources are only touched on the message thread
	MessageManager::callAsync([safeComponent = SafePointer<DiagnosticsComponent>(component), sourceNAME = source->get_NAME().get_full_name(), entry = std::move(entry)]() mutable {
		if (nullptr != safeComponent)
		{
			safeComponent->update_source(sourceNAME, std::move(entry));
		}
	});
}

void DiagnosticsComponent::update_source(std::uint64_t sourceNAME, SourceEntry entry)
{
	if (entry.activeDTCs.empty())
	{
		sources.erase(sourceNAME);
	}
	else
	{
		sources[sourceNAME] = std::move(entry);
	}
	update_content_height();
}

void DiagnosticsComponent::process_dm2_message(const isobus::CANMessage &message, void *parent)
{
	auto *component = static_cast<DiagnosticsComponent *>(parent);
	const auto source = message.get_source_control_function();
	const auto &data = message.get_data();

	if ((nullptr == component) ||
	    (nullptr == source) ||
	    (isobus::ControlFunction::Type::Internal == source->get_type()) ||
	    (data.size() < 8))
	{
		return;
	}

	MessageManager::callAsync([safeComponent = SafePointer<DiagnosticsComponent>(component), sourceNAME = source->get_NAME().get_full_name(), codes = parse_trouble_codes(data)]() mutable {
		if (nullptr != safeComponent)
		{
			safeComponent->update_previous_codes(sourceNAME, PreviousCodesStatus::Answered, std::move(codes));
		}
	});
}

void DiagnosticsComponent::process_acknowledgement(const isobus::CANMessage &message, void *parent)
{
	auto *component = static_cast<DiagnosticsComponent *>(parent);
	const auto source = message.get_source_control_function();
	const auto &data = message.get_data();

	if ((nullptr == component) ||
	    (nullptr == source) ||
	    (isobus::ControlFunction::Type::Internal == source->get_type()) ||
	    (data.size() < 8) ||
	    (static_cast<std::uint32_t>(isobus::CANLibParameterGroupNumber::DiagnosticMessage2) != message.get_uint24_at(5)))
	{
		return;
	}

	// A global acknowledgement says in its fifth byte which address it is meant for
	if ((nullptr == message.get_destination_control_function()) &&
	    (component->serverControlFunction->get_address() != data.at(4)))
	{
		return;
	}

	PreviousCodesStatus status;

	switch (static_cast<isobus::AcknowledgementType>(data.at(0) & 0x0F))
	{
		case isobus::AcknowledgementType::Negative:
		{
			status = PreviousCodesStatus::NotSupported;
		}
		break;

		case isobus::AcknowledgementType::AccessDenied:
		{
			status = PreviousCodesStatus::AccessDenied;
		}
		break;

		case isobus::AcknowledgementType::CannotRespond:
		{
			status = PreviousCodesStatus::Busy;
		}
		break;

		default:
			return;
	}

	MessageManager::callAsync([safeComponent = SafePointer<DiagnosticsComponent>(component), sourceNAME = source->get_NAME().get_full_name(), status]() {
		if (nullptr != safeComponent)
		{
			safeComponent->update_previous_codes(sourceNAME, status, {});
		}
	});
}

void DiagnosticsComponent::update_previous_codes(std::uint64_t sourceNAME, PreviousCodesStatus status, std::vector<DiagnosticTroubleCode> codes)
{
	const auto device = previousCodes.find(sourceNAME);

	if ((previousCodes.end() == device) ||
	    ((PreviousCodesStatus::Waiting != device->second.status) &&
	     (PreviousCodesStatus::Busy != device->second.status) &&
	     (PreviousCodesStatus::NoAnswer != device->second.status)))
	{
		return;
	}

	// Busy means "try again later", so the device keeps waiting for the second request
	if ((PreviousCodesStatus::Busy == status) && !isLastTry)
	{
		return;
	}

	device->second.status = status;
	device->second.codes = std::move(codes);
	previous_codes_changed();
}

void DiagnosticsComponent::request_previous_codes()
{
	for (const auto &controlFunction : isobus::CANNetworkManager::CANNetwork.get_control_functions(false))
	{
		if ((nullptr == controlFunction) || (serverControlFunction->get_can_port() != controlFunction->get_can_port()))
		{
			continue;
		}

		const auto device = previousCodes.find(controlFunction->get_NAME().get_full_name());

		if ((previousCodes.end() != device) && (PreviousCodesStatus::Waiting == device->second.status))
		{
			isobus::ParameterGroupNumberRequestProtocol::request_parameter_group_number(static_cast<std::uint32_t>(isobus::CANLibParameterGroupNumber::DiagnosticMessage2), serverControlFunction, controlFunction);
		}
	}

	Timer::callAfterDelay(PREVIOUS_CODES_TIMEOUT_MS, [safeComponent = SafePointer<DiagnosticsComponent>(this), readNumber = previousCodesReadNumber]() {
		if (nullptr != safeComponent)
		{
			safeComponent->on_previous_codes_timeout(readNumber);
		}
	});
}

void DiagnosticsComponent::on_previous_codes_timeout(std::uint32_t readNumber)
{
	if ((readNumber != previousCodesReadNumber) || !is_reading_previous_codes())
	{
		return;
	}

	if (!isLastTry)
	{
		isLastTry = true;
		request_previous_codes();
		return;
	}

	const auto silentStatus = isobus::CANHardwareInterface::is_running() ? PreviousCodesStatus::NoAnswer : PreviousCodesStatus::CanStopped;

	for (auto &device : previousCodes)
	{
		if (PreviousCodesStatus::Waiting == device.second.status)
		{
			device.second.status = silentStatus;
		}
	}
	previous_codes_changed();
}

bool DiagnosticsComponent::is_reading_previous_codes() const
{
	return std::any_of(previousCodes.begin(), previousCodes.end(), [](const auto &device) { return PreviousCodesStatus::Waiting == device.second.status; });
}

void DiagnosticsComponent::previous_codes_changed()
{
	update_content_height();

	if (onReadingPreviousCodesChanged)
	{
		onReadingPreviousCodesChanged(is_reading_previous_codes());
	}
}

std::string DiagnosticsComponent::manufacturer_name(isobus::NAME name)
{
	const auto manufacturer = manufacturerMap.find(name.get_manufacturer_code());

	return (manufacturerMap.end() != manufacturer) ? manufacturer->second : std::string();
}

TextLayout DiagnosticsComponent::source_summary_layout(std::uint8_t address, const std::string &manufacturerName, const AttributedString &details, int width)
{
	const Font diagnosticsFont{ FontOptions(FONT_HEIGHT) };
	AttributedString sourceSummary;
	sourceSummary.setWordWrap(AttributedString::WordWrap::byWord);
	sourceSummary.setJustification(Justification::centredLeft);
	sourceSummary.append(String("#" + std::to_string(address) + " " + manufacturerName).trimEnd(), diagnosticsFont, Colours::white);
	sourceSummary.append(details);

	TextLayout retVal;
	retVal.createLayout(sourceSummary, static_cast<float>(jmax(1, width - 4 - RIGHT_MARGIN)));
	return retVal;
}

TextLayout DiagnosticsComponent::previous_codes_layout(const PreviousCodesEntry &entry) const
{
	AttributedString reply;

	if (entry.codes.empty())
	{
		reply.append(": " + previous_codes_status_text(entry.status), Font{ FontOptions(FONT_HEIGHT) }, Colours::grey);
	}
	return source_summary_layout(entry.address, entry.manufacturerName, reply, getWidth());
}

void DiagnosticsComponent::draw_heading(Graphics &g, const String &text, int line) const
{
	const Rectangle<int> area(0, line * LINE_HEIGHT, getWidth(), LINE_HEIGHT);
	g.setColour(getLookAndFeel().findColour(ResizableWindow::backgroundColourId));
	g.fillRect(area);
	g.setColour(Colours::white);
	g.drawText(text, area.withTrimmedLeft(4), Justification::centredLeft);
}

int DiagnosticsComponent::draw_code_table(Graphics &g, const std::vector<DiagnosticTroubleCode> &codes, Colour colour, int line) const
{
	g.setColour(Colours::grey);
	g.drawText("SPN", SPN_COLUMN_X, line * LINE_HEIGHT, FMI_COLUMN_X - SPN_COLUMN_X, LINE_HEIGHT, Justification::centredLeft);
	g.drawText("FMI", FMI_COLUMN_X, line * LINE_HEIGHT, COUNT_COLUMN_X - FMI_COLUMN_X, LINE_HEIGHT, Justification::centredLeft);
	g.drawText(TRANS("Count"), COUNT_COLUMN_X, line * LINE_HEIGHT, getWidth() - COUNT_COLUMN_X, LINE_HEIGHT, Justification::centredLeft);
	line++;

	g.setColour(colour);

	for (const auto &dtc : codes)
	{
		g.drawText(String(std::to_string(dtc.suspectParameterNumber)), SPN_COLUMN_X, line * LINE_HEIGHT, FMI_COLUMN_X - SPN_COLUMN_X, LINE_HEIGHT, Justification::centredLeft);
		g.drawText(String(std::to_string(dtc.failureModeIdentifier)), FMI_COLUMN_X, line * LINE_HEIGHT, COUNT_COLUMN_X - FMI_COLUMN_X, LINE_HEIGHT, Justification::centredLeft);
		g.drawText((DiagnosticTroubleCode::OCCURRENCE_COUNT_NOT_AVAILABLE == dtc.occurrenceCount) ? String("-") : String(dtc.occurrenceCount), COUNT_COLUMN_X, line * LINE_HEIGHT, getWidth() - COUNT_COLUMN_X, LINE_HEIGHT, Justification::centredLeft);
		line++;
	}
	return line;
}

void DiagnosticsComponent::draw_previous_codes(Graphics &g) const
{
	int line = previousCodesLine;
	const bool use24HourClock = (isobus::LanguageCommandInterface::TimeFormats::TwelveHourAmPm != languageCommandInterface.get_commanded_time_format());
	draw_heading(g, TRANS("Previous codes") + ", " + previousCodesReadTime.toString(false, true, false, use24HourClock), line);
	line++;

	if (previousCodes.empty())
	{
		g.setColour(Colours::grey);
		g.drawText(wasRunningAtRead ? TRANS("No devices on the bus") : TRANS("CAN Stopped"), 4, line * LINE_HEIGHT, getWidth() - 4, LINE_HEIGHT, Justification::centredLeft);
	}

	for (const auto &device : previousCodes)
	{
		const auto &entry = device.second;

		const auto deviceLayout = previous_codes_layout(entry);
		const auto deviceHeight = jmax(1, deviceLayout.getNumLines()) * LINE_HEIGHT;
		deviceLayout.draw(g, Rectangle<float>(4.0f, static_cast<float>(line * LINE_HEIGHT), static_cast<float>(getWidth() - 4), static_cast<float>(deviceHeight)));
		line += deviceHeight / LINE_HEIGHT;

		if (!entry.codes.empty())
		{
			line = draw_code_table(g, entry.codes, Colours::white, line);
		}
	}
}

String DiagnosticsComponent::previous_codes_status_text(PreviousCodesStatus status)
{
	switch (status)
	{
		case PreviousCodesStatus::Waiting:
			return TRANS("Waiting for an answer");
		case PreviousCodesStatus::NotSupported:
			return TRANS("Not supported");
		case PreviousCodesStatus::AccessDenied:
			return TRANS("Access denied");
		case PreviousCodesStatus::Busy:
			return TRANS("Busy");
		case PreviousCodesStatus::NoAnswer:
			return TRANS("No answer");
		case PreviousCodesStatus::CanStopped:
			return TRANS("CAN Stopped");
		case PreviousCodesStatus::Answered:
			break;
	}
	return TRANS("No previous codes");
}

void DiagnosticsComponent::timerCallback()
{
	const auto currentTimestamp = Time::getMillisecondCounter();
	bool removedSource = false;

	for (auto source = sources.begin(); source != sources.end();)
	{
		if ((currentTimestamp - source->second.lastSeenTimestamp) >= STALE_TIMEOUT_MS)
		{
			source = sources.erase(source);
			removedSource = true;
		}
		else
		{
			++source;
		}
	}

	if (removedSource)
	{
		update_content_height();
	}
}

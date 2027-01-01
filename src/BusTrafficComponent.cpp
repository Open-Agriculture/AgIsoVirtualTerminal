//================================================================================================
/// @file BusTrafficComponent.cpp
///
/// @brief Implements a GUI component that lists the messages on the bus by source, destination and message.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#include "BusTrafficComponent.hpp"

#include "BusTrafficNames.hpp"
#include "ManufacturerMap.hpp"

#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/isobus/can_constants.hpp"
#include "isobus/isobus/can_network_manager.hpp"
#include "isobus/utility/system_timing.hpp"

#include <algorithm>

BusTrafficComponent::BusTrafficComponent(BusTraffic &traffic) :
  busTraffic(traffic)
{
	auto &header = table.getHeader();
	header.addColumn({}, SourceColumn, 200);
	header.addColumn({}, DestinationColumn, 200);
	header.addColumn({}, MessageColumn, 280);
	header.addColumn({}, ParameterGroupNumberColumn, 70);
	header.addColumn({}, CountColumn, 60);
	header.addColumn({}, RateColumn, 85);
	header.addColumn({}, SizeColumn, 100);
	header.addColumn({}, AbortsColumn, 60);
	header.addColumn({}, LastSeenColumn, 75);
	header.setSortColumnId(SourceColumn, true);
	header.setColumnVisible(ParameterGroupNumberColumn, false);
	table.setAutoSizeMenuOptionShown(false);
	table.setRowHeight(ROW_HEIGHT);
	table.setModel(this);

	clearButton.onClick = [this]() { on_clear_clicked(); };
	pauseButton.onClick = [this]() { on_pause_clicked(); };

	addAndMakeVisible(busLoadLabel);
	addAndMakeVisible(notShownLabel);
	addAndMakeVisible(clearButton);
	addAndMakeVisible(pauseButton);
	addAndMakeVisible(table);
	update_texts();
}

void BusTrafficComponent::set_active(bool isActive)
{
	if (isActive)
	{
		busTraffic.set_enabled(true);
		isPaused = false;
		pauseButton.setButtonText(TRANS("Pause"));
		refresh();
		startTimer(REFRESH_INTERVAL_MS);
	}
	else
	{
		stopTimer();
		busTraffic.set_enabled(false);
	}
}

void BusTrafficComponent::update_texts()
{
	auto &header = table.getHeader();
	header.setColumnName(SourceColumn, TRANS("From"));
	header.setColumnName(DestinationColumn, TRANS("To"));
	header.setColumnName(ParameterGroupNumberColumn, "PGN");
	header.setColumnName(MessageColumn, TRANS("Message"));
	header.setColumnName(CountColumn, TRANS("Count"));
	header.setColumnName(RateColumn, TRANS("Per second"));
	header.setColumnName(SizeColumn, TRANS("Size"));
	header.setColumnName(AbortsColumn, TRANS("Aborts"));
	header.setColumnName(LastSeenColumn, TRANS("Last seen"));
	clearButton.setButtonText(TRANS("Clear"));
	pauseButton.setButtonText(isPaused ? TRANS("Resume") : TRANS("Pause"));
	update_labels();
	table.repaint();
}

void BusTrafficComponent::resized()
{
	auto bounds = getLocalBounds();
	auto topLine = bounds.removeFromTop(TOP_LINE_HEIGHT);
	pauseButton.setBounds(topLine.removeFromRight(BUTTON_WIDTH).reduced(2));
	clearButton.setBounds(topLine.removeFromRight(BUTTON_WIDTH).reduced(2));
	busLoadLabel.setBounds(topLine.removeFromLeft(BUS_LOAD_WIDTH));
	notShownLabel.setBounds(topLine);
	table.setBounds(bounds);
}

int BusTrafficComponent::getNumRows()
{
	return static_cast<int>(rows.size());
}

void BusTrafficComponent::paintRowBackground(juce::Graphics &g, int, int, int, bool rowIsSelected)
{
	if (rowIsSelected)
	{
		g.fillAll(findColour(juce::TextEditor::highlightColourId));
	}
}

void BusTrafficComponent::paintCell(juce::Graphics &g, int rowNumber, int columnId, int width, int height, bool)
{
	if ((0 > rowNumber) || (getNumRows() <= rowNumber))
	{
		return;
	}

	const auto &row = rows.at(static_cast<std::size_t>(rowNumber));
	const bool isAbortCount = (AbortsColumn == columnId) && (0 < row.abortCount);
	g.setColour(isAbortCount ? juce::Colours::orange : findColour(juce::ListBox::textColourId));
	g.setFont(juce::FontOptions(FONT_HEIGHT));
	g.drawText(cell_text(row, columnId), 4, 0, width - 8, height, juce::Justification::centredLeft, true);
}

juce::String BusTrafficComponent::getCellTooltip(int rowNumber, int columnId)
{
	if ((0 > rowNumber) || (getNumRows() <= rowNumber))
	{
		return {};
	}

	const auto &row = rows.at(static_cast<std::size_t>(rowNumber));

	if (MessageColumn == columnId)
	{
		return cell_text(row, columnId);
	}
	if ((SourceColumn != columnId) && (DestinationColumn != columnId))
	{
		return {};
	}

	juce::String tooltip = cell_text(row, columnId);
	const auto manufacturer = manufacturerNames.find((SourceColumn == columnId) ? row.source : row.destination);
	if ((manufacturerNames.end() != manufacturer) && !tooltip.endsWith(manufacturer->second))
	{
		tooltip += ", " + manufacturer->second;
	}
	return tooltip;
}

void BusTrafficComponent::sortOrderChanged(int, bool)
{
	sort_rows();
}

void BusTrafficComponent::selectedRowsChanged(int lastRowSelected)
{
	if ((0 <= lastRowSelected) && (getNumRows() > lastRowSelected))
	{
		selectedRow = rows.at(static_cast<std::size_t>(lastRowSelected));
	}
	else
	{
		selectedRow.reset();
	}
}

void BusTrafficComponent::timerCallback()
{
	refresh();
}

void BusTrafficComponent::refresh()
{
	readTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
	rows = busTraffic.get_rows(readTimestamp_ms);
	notShownFrames = busTraffic.get_number_of_frames_not_shown();
	// The stack keeps its last bus load while CAN is stopped
	busLoadPercent.reset();
	if (isobus::CANHardwareInterface::is_running())
	{
		busLoadPercent = juce::roundToInt(isobus::CANNetworkManager::CANNetwork.get_estimated_busload(0));
	}

	// Not cleared first, so a device that left keeps its name
	for (const auto &controlFunction : isobus::CANNetworkManager::CANNetwork.get_control_functions(false))
	{
		const std::uint8_t address = controlFunction->get_address();
		juce::String manufacturerName;
		if (const auto manufacturer = manufacturerMap.find(controlFunction->get_NAME().get_manufacturer_code()); manufacturerMap.end() != manufacturer)
		{
			manufacturerName = manufacturer->second;
		}

		const juce::String name = (isobus::ControlFunction::Type::Internal == controlFunction->get_type()) ? TRANS("This VT") : juce::String(BusTrafficNames::get_device_name(controlFunction->get_NAME()));
		deviceNames[address] = name.isEmpty() ? manufacturerName : name;
		manufacturerNames[address] = manufacturerName;
	}

	update_labels();
	sort_rows();
}

void BusTrafficComponent::sort_rows()
{
	const int columnId = table.getHeader().getSortColumnId();
	const bool isForwards = table.getHeader().isSortedForwards();
	std::stable_sort(rows.begin(), rows.end(), [this, columnId, isForwards](const BusTraffic::Row &first, const BusTraffic::Row &second) {
		return isForwards ? is_before(first, second, columnId) : is_before(second, first, columnId);
	});

	// Copied first, as updateContent() can call selectedRowsChanged()
	const auto selected = selectedRow;
	table.updateContent();

	if (selected.has_value())
	{
		const auto found = std::find_if(rows.begin(), rows.end(), [&selected](const BusTraffic::Row &row) {
			return (selected->source == row.source) && (selected->destination == row.destination) && (selected->parameterGroupNumber == row.parameterGroupNumber) && (selected->command == row.command) && (selected->transfer == row.transfer);
		});

		if (rows.end() != found)
		{
			table.selectRow(static_cast<int>(found - rows.begin()), true, true);
		}
		else
		{
			table.deselectAllRows();
		}
	}
	table.repaint();
}

void BusTrafficComponent::on_pause_clicked()
{
	isPaused = !isPaused;

	if (isPaused)
	{
		stopTimer();
	}
	else
	{
		refresh();
		startTimer(REFRESH_INTERVAL_MS);
	}
	pauseButton.setButtonText(isPaused ? TRANS("Resume") : TRANS("Pause"));
}

void BusTrafficComponent::on_clear_clicked()
{
	busTraffic.clear();
	deviceNames.clear();
	manufacturerNames.clear();
	refresh();
}

void BusTrafficComponent::update_labels()
{
	busLoadLabel.setText(busLoadPercent.has_value() ? TRANS("Bus load {percent} %").replace("{percent}", juce::String(busLoadPercent.value())) : TRANS("CAN Stopped"), juce::dontSendNotification);
	notShownLabel.setText((0 != notShownFrames) ? TRANS("{count} frames not shown").replace("{count}", juce::String(notShownFrames)) : juce::String(), juce::dontSendNotification);
}

bool BusTrafficComponent::is_before(const BusTraffic::Row &first, const BusTraffic::Row &second, int columnId) const
{
	switch (columnId)
	{
		case SourceColumn:
			return first.source < second.source;

		case DestinationColumn:
			return first.destination < second.destination;

		case ParameterGroupNumberColumn:
			return first.parameterGroupNumber < second.parameterGroupNumber;

		case MessageColumn:
			return cell_text(first, columnId) < cell_text(second, columnId);

		case CountColumn:
			return first.messageCount < second.messageCount;

		case RateColumn:
			return first.messagesPerSecond < second.messagesPerSecond;

		case SizeColumn:
			return first.size < second.size;

		case AbortsColumn:
			return first.abortCount < second.abortCount;

		case LastSeenColumn:
			return milliseconds_since_seen(first) < milliseconds_since_seen(second);

		default:
			return false;
	}
}

int BusTrafficComponent::milliseconds_since_seen(const BusTraffic::Row &row) const
{
	// A frame can arrive after the refresh took its timestamp
	return juce::jmax(0, static_cast<int>(readTimestamp_ms - row.lastSeenTimestamp_ms));
}

juce::String BusTrafficComponent::cell_text(const BusTraffic::Row &row, int columnId) const
{
	switch (columnId)
	{
		case SourceColumn:
			return device_name(row.source);

		case DestinationColumn:
			return (isobus::BROADCAST_CAN_ADDRESS == row.destination) ? TRANS("All") : device_name(row.destination);

		case ParameterGroupNumberColumn:
			return "0x" + juce::String::toHexString(static_cast<int>(row.parameterGroupNumber)).paddedLeft('0', 4).toUpperCase();

		case MessageColumn:
		{
			const juce::String name = BusTrafficNames::get_message_name(row.parameterGroupNumber, row.command);
			return name.isEmpty() ? ("PGN " + cell_text(row, ParameterGroupNumberColumn)) : name;
		}

		case CountColumn:
			return juce::String(row.messageCount);

		case RateColumn:
			return juce::String(row.messagesPerSecond, 1);

		case SizeColumn:
		{
			juce::String size(row.size);
			if (BusTraffic::Transfer::TransportProtocol == row.transfer)
			{
				size += " (TP)";
			}
			else if (BusTraffic::Transfer::ExtendedTransportProtocol == row.transfer)
			{
				size += " (ETP)";
			}
			return size;
		}

		case AbortsColumn:
			return juce::String(row.abortCount);

		case LastSeenColumn:
			return TRANS("{seconds} s ago").replace("{seconds}", juce::String(milliseconds_since_seen(row) / 1000));

		default:
			return {};
	}
}

juce::String BusTrafficComponent::device_name(std::uint8_t address) const
{
	const auto found = deviceNames.find(address);
	juce::String name = (deviceNames.end() != found) ? found->second : juce::String();
	if (isobus::NULL_CAN_ADDRESS == address)
	{
		name = TRANS("No address yet");
	}
	// The address goes first, as a long name is cut at its end
	return ("#" + juce::String(static_cast<int>(address)) + " " + name).trimEnd();
}

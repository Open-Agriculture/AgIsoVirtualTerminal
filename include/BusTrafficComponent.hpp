//================================================================================================
/// @file BusTrafficComponent.hpp
///
/// @brief Defines a GUI component that lists the messages on the bus by source, destination and message.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#pragma once

#include "BusTraffic.hpp"

#include "JuceHeader.h"

#include <map>
#include <optional>
#include <vector>

/// @brief A table of the bus traffic, with the bus load above it
class BusTrafficComponent : public juce::Component
  , private juce::TableListBoxModel
  , private juce::Timer
{
public:
	/// @brief Creates the component, which counts and shows nothing until set_active(true)
	/// @param[in] traffic The traffic counts to show, which must outlive the component
	explicit BusTrafficComponent(BusTraffic &traffic);

	/// @brief Turns the counting and the refreshing on or off
	/// @param[in] isActive True to count from zero and refresh every second
	void set_active(bool isActive);

	/// @brief Sets the column names, buttons and labels in the current language
	void update_texts();

	void resized() override;

private:
	/// @brief The column IDs of the table, which JUCE requires to start at 1
	enum ColumnId
	{
		SourceColumn = 1,
		DestinationColumn,
		ParameterGroupNumberColumn,
		MessageColumn,
		CountColumn,
		RateColumn,
		SizeColumn,
		AbortsColumn,
		LastSeenColumn
	};

	int getNumRows() override;
	void paintRowBackground(juce::Graphics &g, int rowNumber, int width, int height, bool rowIsSelected) override;
	void paintCell(juce::Graphics &g, int rowNumber, int columnId, int width, int height, bool rowIsSelected) override;
	juce::String getCellTooltip(int rowNumber, int columnId) override;
	void sortOrderChanged(int newSortColumnId, bool isForwards) override;
	void selectedRowsChanged(int lastRowSelected) override;
	void timerCallback() override;

	/// @brief Reads the counts, the device names and the bus load, and shows them
	void refresh();

	/// @brief Sorts the rows as the table header says, and keeps the selected row selected
	void sort_rows();

	/// @brief Stops or resumes the refreshing. The counting goes on.
	void on_pause_clicked();

	/// @brief Starts the counts from zero
	void on_clear_clicked();

	/// @brief Writes the last read bus load and number of frames not shown into their labels
	void update_labels();

	/// @brief Tells if a row goes before another one in ascending order of a column
	bool is_before(const BusTraffic::Row &first, const BusTraffic::Row &second, int columnId) const;

	/// @brief Returns how long before the last refresh a row was last seen
	int milliseconds_since_seen(const BusTraffic::Row &row) const;

	/// @brief Returns the text of a row in a column
	juce::String cell_text(const BusTraffic::Row &row, int columnId) const;

	/// @brief Returns the address of a device and what it is called
	juce::String device_name(std::uint8_t address) const;

	static constexpr int TOP_LINE_HEIGHT = 30;
	static constexpr int BUTTON_WIDTH = 90;
	static constexpr int BUS_LOAD_WIDTH = 140;
	static constexpr int ROW_HEIGHT = 22;
	static constexpr int REFRESH_INTERVAL_MS = 1000;
	static constexpr float FONT_HEIGHT = 15.0f;

	BusTraffic &busTraffic;
	juce::Label busLoadLabel;
	juce::Label notShownLabel;
	juce::TextButton clearButton;
	juce::TextButton pauseButton;
	juce::TableListBox table;
	std::vector<BusTraffic::Row> rows;
	std::map<std::uint8_t, juce::String> deviceNames;
	std::map<std::uint8_t, juce::String> manufacturerNames;
	std::optional<BusTraffic::Row> selectedRow; ///< Kept by value, as its index changes with each refresh and sort
	std::uint32_t readTimestamp_ms = 0;
	std::uint32_t notShownFrames = 0;
	std::optional<int> busLoadPercent; ///< Empty while CAN is stopped
	bool isPaused = false;
	juce::TooltipWindow tooltipWindow{ this };

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BusTrafficComponent)
};

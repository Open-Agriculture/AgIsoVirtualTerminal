//================================================================================================
/// @file DiagnosticsComponent.hpp
///
/// @brief Defines a GUI component to display the active (DM1) and previously active (DM2)
/// diagnostic trouble codes reported by control functions on the bus.
/// @author Sujan Dumaru
///
/// @copyright 2026 The Open-Agriculture Developers
//================================================================================================
#pragma once

#include "DiagnosticTroubleCode.hpp"

#include "isobus/isobus/can_internal_control_function.hpp"
#include "isobus/isobus/can_message.hpp"
#include "isobus/isobus/isobus_language_command_interface.hpp"

#include "JuceHeader.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

/// @brief Defines a GUI component that lists active DTCs (DM1) grouped per source control function,
/// and each device's previously active DTCs (DM2) when asked
class DiagnosticsComponent : public Component
  , private Timer
{
public:
	DiagnosticsComponent(std::shared_ptr<isobus::InternalControlFunction> serverControlFunction, const isobus::LanguageCommandInterface &languageCommandInterface);
	~DiagnosticsComponent() override;

	void paint(Graphics &g) override;
	void update_content_height();

	/// @brief Asks every device on the bus for its previously active DTCs (DM2), unless a read is under way
	void read_previous_codes();

	/// @brief Returns where the previous codes start in the list, in pixels from its top
	int get_previous_codes_y() const;

	/// @brief Called when the previous codes change, with whether a device still has to answer
	std::function<void(bool isReading)> onReadingPreviousCodesChanged;

	static constexpr int WIDTH = 300;

private:
	/// @brief What a device has replied to the request for its previously active DTCs
	enum class PreviousCodesStatus
	{
		Waiting,
		Answered,
		NotSupported,
		AccessDenied,
		Busy,
		NoAnswer,
		CanStopped
	};

	/// @brief The diagnostic state most recently reported by one source control function
	struct SourceEntry
	{
		std::uint8_t address;
		std::string manufacturerName;
		std::uint8_t lampStatus;
		std::uint8_t lampFlash;
		std::uint32_t lastSeenTimestamp;
		std::vector<DiagnosticTroubleCode> activeDTCs;
	};

	/// @brief The previously active DTCs of one device, as of the last read
	struct PreviousCodesEntry
	{
		std::uint8_t address;
		std::string manufacturerName;
		PreviousCodesStatus status;
		std::vector<DiagnosticTroubleCode> codes;
	};

	/// @brief Decodes a received DM1 message and updates the DTC list of its source control function
	static void process_dm1_message(const isobus::CANMessage &message, void *parent);

	/// @brief Stores the latest DM1 state of one source, or drops it when no DTC is active. Runs on the message thread.
	/// @param[in] sourceNAME The full NAME of the source control function
	/// @param[in] entry The decoded DM1 state
	void update_source(std::uint64_t sourceNAME, SourceEntry entry);

	/// @brief Decodes a received DM2 message
	static void process_dm2_message(const isobus::CANMessage &message, void *parent);

	/// @brief Handles a device that acknowledges the request for DM2 instead of sending it
	static void process_acknowledgement(const isobus::CANMessage &message, void *parent);

	/// @brief Stores what a device replied, if it was on the bus at the last read. Runs on the message thread.
	/// @param[in] sourceNAME The full NAME of the device
	/// @param[in] status The reply. The first one of a read counts, as the list shows the time of the read, but a device that was busy or silent can still answer.
	/// @param[in] codes The previously active DTCs of an answer
	void update_previous_codes(std::uint64_t sourceNAME, PreviousCodesStatus status, std::vector<DiagnosticTroubleCode> codes);

	/// @brief Requests DM2 from each device without a final reply, and starts the wait for the replies
	void request_previous_codes();

	/// @brief Ends one wait for replies
	/// @param[in] readNumber The read the wait belongs to
	void on_previous_codes_timeout(std::uint32_t readNumber);

	bool is_reading_previous_codes() const;
	void previous_codes_changed();
	static std::string manufacturer_name(isobus::NAME name);
	static TextLayout source_summary_layout(std::uint8_t address, const std::string &manufacturerName, const AttributedString &details, int width);

	/// @brief Lays out the line of a device in the previous codes, with its reply behind it if there are no codes to list
	TextLayout previous_codes_layout(const PreviousCodesEntry &entry) const;

	/// @brief Draws a heading that stands out from the rows
	void draw_heading(Graphics &g, const String &text, int line) const;

	/// @brief Draws a header row and one row per trouble code
	/// @returns The line after the table
	int draw_code_table(Graphics &g, const std::vector<DiagnosticTroubleCode> &codes, Colour colour, int line) const;

	void draw_previous_codes(Graphics &g) const;
	static String previous_codes_status_text(PreviousCodesStatus status);
	void timerCallback() override;

	static constexpr int LINE_HEIGHT = 20;
	static constexpr float FONT_HEIGHT = 17.0f;
	static constexpr int RIGHT_MARGIN = 12; ///< Keeps a full line clear of the scroll bar
	static constexpr int SPN_COLUMN_X = 16;
	static constexpr int FMI_COLUMN_X = 120;
	static constexpr int COUNT_COLUMN_X = 190;
	static constexpr std::uint32_t STALE_TIMEOUT_MS = 7000;
	static constexpr int PREVIOUS_CODES_TIMEOUT_MS = 1250;

	const std::shared_ptr<isobus::InternalControlFunction> serverControlFunction;
	const isobus::LanguageCommandInterface &languageCommandInterface;
	std::map<std::uint64_t, SourceEntry> sources;
	std::map<std::uint64_t, PreviousCodesEntry> previousCodes;
	juce::Time previousCodesReadTime;
	std::uint32_t previousCodesReadNumber = 0;
	int previousCodesLine = 0;
	bool wasRunningAtRead = false;
	bool isLastTry = false; ///< A device that is silent or busy is asked twice in a read

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DiagnosticsComponent)
};

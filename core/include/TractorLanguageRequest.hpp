//================================================================================================
/// @file TractorLanguageRequest.hpp
///
/// @brief Declares the request for the language and units that the tractor ECU commands.
/// @author Sujan Dumaru
///
/// @copyright The Open-Agriculture Developers
//================================================================================================
#ifndef TRACTOR_LANGUAGE_REQUEST_HPP
#define TRACTOR_LANGUAGE_REQUEST_HPP

#include "isobus/isobus/isobus_language_command_interface.hpp"

#include <cstdint>
#include <memory>
#include <string>

/// @brief Asks the tractor ECU for the language and units, for a VT whose operator has not chosen them
class TractorLanguageRequest
{
public:
	/// @brief Starts to listen for the language command of the tractor ECU
	/// @param[in] vtControlFunction The control function the request is sent from
	explicit TractorLanguageRequest(std::shared_ptr<isobus::InternalControlFunction> vtControlFunction);

	TractorLanguageRequest(const TractorLanguageRequest &) = delete;
	TractorLanguageRequest &operator=(const TractorLanguageRequest &) = delete;

	/// @brief Stops listening, and releases the tractor ECU's partner
	~TractorLanguageRequest();

	/// @brief Takes over the tractor ECU's language and units if it sent them, and otherwise asks for them
	/// @details The request goes out as soon as the tractor ECU and the VT have an address, then every 2 s,
	/// at most 3 times each time the tractor ECU gets an address.
	/// Call it from the thread that owns the language interface. It sends no language command itself.
	/// @param[in,out] vtLanguage The VT's language interface. Units that the tractor ECU left as "no action" or reserved stay as they are.
	/// @returns True if the tractor ECU's language was copied into vtLanguage. False if a newer command arrived during the copy: the next call copies that one.
	bool update(isobus::LanguageCommandInterface &vtLanguage);

	/// @brief Tells if a language or country code from the bus is two ASCII letters
	/// @param[in] code The code to check
	/// @returns True if the code is two letters from a to z, in either case
	static bool is_letter_code(const std::string &code);

	/// @brief Changes the case of the letters of a code
	/// @param[in] code The code to change
	/// @param[in] upperCase True to return upper case letters, false for lower case
	/// @returns The code in the requested case
	static std::string convert_letter_case(std::string code, bool upperCase);

private:
	/// @brief Tells if a character is an ASCII letter
	/// @param[in] character The character to check
	/// @returns True if the character is a letter from a to z, in either case
	static bool is_ascii_letter(char character);

	/// @brief Copies each unit and format the tractor ECU defined, as a reserved value or "no action" means to keep ours
	/// @param[in,out] vtLanguage The VT's language interface
	void copy_defined_units(isobus::LanguageCommandInterface &vtLanguage) const;

	static constexpr std::uint32_t REQUEST_INTERVAL_MS = 2000;
	static constexpr std::uint8_t MAX_REQUESTS = 3;

	std::shared_ptr<isobus::InternalControlFunction> vtControlFunction;
	std::shared_ptr<isobus::PartneredControlFunction> tractorEcu;
	isobus::LanguageCommandInterface tractorLanguage;
	std::uint32_t requestTimestamp_ms = 0;
	std::uint8_t requestCount = 0;
};

#endif // TRACTOR_LANGUAGE_REQUEST_HPP

/*******************************************************************************
** @file       TractorLanguageRequest.cpp
** @author     Sujan Dumaru
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "TractorLanguageRequest.hpp"

#include "isobus/isobus/can_NAME_filter.hpp"
#include "isobus/isobus/can_internal_control_function.hpp"
#include "isobus/isobus/can_network_manager.hpp"
#include "isobus/isobus/can_partnered_control_function.hpp"
#include "isobus/utility/system_timing.hpp"

#include <algorithm>
#include <cctype>

static bool is_ascii_letter(char character)
{
	return (('a' <= character) && ('z' >= character)) || (('A' <= character) && ('Z' >= character));
}

TractorLanguageRequest::TractorLanguageRequest(std::shared_ptr<isobus::InternalControlFunction> vtControlFunction) :
  vtControlFunction(vtControlFunction),
  // Device class 0: in other classes, the same function code is another function, such as a product level sensor.
  // Function instance 0: the primary tractor ECU answers the language command.
  tractorEcu(isobus::CANNetworkManager::CANNetwork.create_partnered_control_function(0, { isobus::NAMEFilter(isobus::NAME::NAMEParameters::FunctionCode, static_cast<std::uint32_t>(isobus::NAME::Function::TractorECU)), isobus::NAMEFilter(isobus::NAME::NAMEParameters::IndustryGroup, static_cast<std::uint32_t>(isobus::NAME::IndustryGroup::AgriculturalAndForestryEquipment)), isobus::NAMEFilter(isobus::NAME::NAMEParameters::DeviceClass, static_cast<std::uint32_t>(isobus::NAME::DeviceClass::NonSpecific)), isobus::NAMEFilter(isobus::NAME::NAMEParameters::FunctionInstance, 0) })),
  tractorLanguage(vtControlFunction, tractorEcu)
{
	tractorLanguage.initialize();
}

TractorLanguageRequest::~TractorLanguageRequest()
{
	isobus::CANNetworkManager::CANNetwork.deactivate_control_function(tractorEcu);
}

bool TractorLanguageRequest::update(isobus::LanguageCommandInterface &vtLanguage)
{
	const std::uint32_t commandTimestamp_ms = tractorLanguage.get_language_command_timestamp();
	const std::string language = tractorLanguage.get_language_code();
	bool received = is_letter_code(language);

	if (received)
	{
		const std::string country = tractorLanguage.get_country_code();

		vtLanguage.set_language_code(convert_letter_case(language, false));
		vtLanguage.set_country_code(is_letter_code(country) ? convert_letter_case(country, true) : std::string());
		copy_defined_units(vtLanguage);

		// A command that came in during the copy may have mixed its values with the previous ones, so copy again next time
		received = (commandTimestamp_ms == tractorLanguage.get_language_command_timestamp());
	}
	else if (!tractorEcu->get_address_valid())
	{
		requestCount = 0;
	}
	else if (vtControlFunction->get_address_valid() && (MAX_REQUESTS > requestCount) && ((0 == requestCount) || isobus::SystemTiming::time_expired_ms(requestTimestamp_ms, REQUEST_INTERVAL_MS)) && tractorLanguage.send_request_language_command())
	{
		requestTimestamp_ms = isobus::SystemTiming::get_timestamp_ms();
		requestCount++;
	}
	return received;
}

bool TractorLanguageRequest::is_letter_code(const std::string &code)
{
	return (2 == code.size()) && is_ascii_letter(code[0]) && is_ascii_letter(code[1]);
}

std::string TractorLanguageRequest::convert_letter_case(std::string code, bool upperCase)
{
	std::transform(code.begin(), code.end(), code.begin(), [upperCase](char letter) {
		return static_cast<char>(upperCase ? std::toupper(static_cast<unsigned char>(letter)) : std::tolower(static_cast<unsigned char>(letter)));
	});
	return code;
}

void TractorLanguageRequest::copy_defined_units(isobus::LanguageCommandInterface &vtLanguage) const
{
	using Language = isobus::LanguageCommandInterface;

	if (const auto timeFormat = tractorLanguage.get_commanded_time_format(); timeFormat <= Language::TimeFormats::TwelveHourAmPm)
	{
		vtLanguage.set_commanded_time_format(timeFormat);
	}
	if (const auto decimalSymbol = tractorLanguage.get_commanded_decimal_symbol(); decimalSymbol <= Language::DecimalSymbols::Point)
	{
		vtLanguage.set_commanded_decimal_symbol(decimalSymbol);
	}
	if (const auto dateFormat = tractorLanguage.get_commanded_date_format(); dateFormat <= Language::DateFormats::yyyyddmm)
	{
		vtLanguage.set_commanded_date_format(dateFormat);
	}
	if (const auto distanceUnits = tractorLanguage.get_commanded_distance_units(); distanceUnits <= Language::DistanceUnits::ImperialUS)
	{
		vtLanguage.set_commanded_distance_units(distanceUnits);
	}
	if (const auto areaUnits = tractorLanguage.get_commanded_area_units(); areaUnits <= Language::AreaUnits::ImperialUS)
	{
		vtLanguage.set_commanded_area_units(areaUnits);
	}
	if (const auto volumeUnits = tractorLanguage.get_commanded_volume_units(); volumeUnits <= Language::VolumeUnits::US)
	{
		vtLanguage.set_commanded_volume_units(volumeUnits);
	}
	if (const auto massUnits = tractorLanguage.get_commanded_mass_units(); massUnits <= Language::MassUnits::US)
	{
		vtLanguage.set_commanded_mass_units(massUnits);
	}
	if (const auto temperatureUnits = tractorLanguage.get_commanded_temperature_units(); temperatureUnits <= Language::TemperatureUnits::ImperialUS)
	{
		vtLanguage.set_commanded_temperature_units(temperatureUnits);
	}
	if (const auto pressureUnits = tractorLanguage.get_commanded_pressure_units(); pressureUnits <= Language::PressureUnits::ImperialUS)
	{
		vtLanguage.set_commanded_pressure_units(pressureUnits);
	}
	if (const auto forceUnits = tractorLanguage.get_commanded_force_units(); forceUnits <= Language::ForceUnits::ImperialUS)
	{
		vtLanguage.set_commanded_force_units(forceUnits);
	}
	if (const auto genericUnits = tractorLanguage.get_commanded_generic_units(); genericUnits <= Language::UnitSystem::US)
	{
		vtLanguage.set_commanded_generic_units(genericUnits);
	}
}

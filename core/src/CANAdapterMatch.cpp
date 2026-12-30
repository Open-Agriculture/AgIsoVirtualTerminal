//================================================================================================
/// @file CANAdapterMatch.cpp
///
/// @brief Finds the CAN adapter the user picked in a fresh listing of the attached adapters
/// @author AhmedWasmi
///
/// @copyright 2026 The Open-Agriculture Developers
//================================================================================================
#include "CANAdapterMatch.hpp"

bool SavedCANAdapter::is_set() const
{
	return !name.empty() || !serial.empty();
}

CANAdapterMatchResult find_saved_can_adapter(const std::vector<isobus::CANDeviceInfo> &devices, const SavedCANAdapter &saved, isobus::CANDeviceInfo &match)
{
	const bool bySerial = (SavedCANAdapter::MatchBy::Serial == saved.matchBy) && (!saved.isVirtual) && (!saved.serial.empty());
	std::vector<const isobus::CANDeviceInfo *> candidates;

	for (const isobus::CANDeviceInfo &device : devices)
	{
		if (device.isVirtual != saved.isVirtual)
		{
			continue;
		}

		if (bySerial ? (device.serial == saved.serial) : (device.name == saved.name))
		{
			candidates.push_back(&device);
		}
	}

	if (candidates.size() > 1)
	{
		// Adapters the driver can't tell apart share a serial, so the saved name decides
		std::vector<const isobus::CANDeviceInfo *> sameName;

		for (const isobus::CANDeviceInfo *candidate : candidates)
		{
			if (candidate->name == saved.name)
			{
				sameName.push_back(candidate);
			}
		}
		candidates = sameName;

		if (candidates.size() != 1)
		{
			return CANAdapterMatchResult::Ambiguous;
		}
	}

	if (candidates.empty())
	{
		return CANAdapterMatchResult::NotFound;
	}
	match = *candidates.front();
	return CANAdapterMatchResult::Found;
}

SavedCANAdapter make_saved_can_adapter(const isobus::CANDeviceInfo &device, SavedCANAdapter::MatchBy matchBy)
{
	SavedCANAdapter adapter;
	adapter.name = device.name;
	adapter.serial = device.serial;
	adapter.description = device.description;
	adapter.isVirtual = device.isVirtual;
	adapter.matchBy = matchBy;
	return adapter;
}

std::string can_adapter_text(const isobus::CANDeviceInfo &device)
{
	return device.description.empty() ? device.name : device.description;
}

std::string can_interface_text(const std::string &name, const std::string &description)
{
	if (description.empty() || (description == name))
	{
		return name;
	}
	return name + " (" + description + ")";
}

bool can_adapter_needs_serial(const std::vector<isobus::CANDeviceInfo> &devices, const isobus::CANDeviceInfo &device)
{
	if (device.serial.empty())
	{
		return false;
	}

	const std::string text = can_adapter_text(device);

	for (const isobus::CANDeviceInfo &other : devices)
	{
		const bool sameAdapter = (other.name == device.name) && (other.serial == device.serial);

		if ((!sameAdapter) && (can_adapter_text(other) == text))
		{
			return true;
		}
	}
	return false;
}

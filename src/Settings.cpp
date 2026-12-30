/*******************************************************************************
** @file       Settings.cpp
** @author     Miklos Marton
** @copyright  The Open-Agriculture Developers
*******************************************************************************/
#include "Settings.hpp"

#include "ServerMainComponent.hpp"

Settings::Settings()
{
	m_settings = std::make_shared<ValueTree>("Settings");
}

Settings::~Settings()
{
}

bool Settings::load_settings()
{
	File dataDirectory(ServerMainComponent::getAppDataDir());
	bool lCanLoadSettings = false;

	if (dataDirectory.exists() && dataDirectory.isDirectory())
	{
		lCanLoadSettings = true;
	}
	else
	{
		auto result = dataDirectory.createDirectory();
	}

	if (lCanLoadSettings)
	{
		const File settingsFile = get_settings_file();

		if (settingsFile.existsAsFile())
		{
			auto xml(XmlDocument::parse(settingsFile));

			if (nullptr != xml)
			{
				m_settings->copyPropertiesAndChildrenFrom(ValueTree::fromXml(*xml), nullptr);

				int index = 0;
				auto child = m_settings->getChild(index);

				while (child.isValid())
				{
					if (Identifier("Hardware") == child.getType() && !child.getProperty("VT_Number").isVoid())
					{
						m_vtNumber = static_cast<std::uint8_t>(static_cast<int>(child.getProperty("VT_Number")));
						if (m_vtNumber == 0 || m_vtNumber > 32)
						{
							m_vtNumber = 1;
						}
						break;
					}
					index++;
					child = m_settings->getChild(index);
				}

				return true;
			}
		}
	}
	return false;
}

std::shared_ptr<ValueTree> Settings::settingsValueTree()
{
	return m_settings;
}

File Settings::get_settings_file()
{
	return File(ServerMainComponent::getAppDataDir()).getChildFile("vt_settings.xml");
}

bool Settings::ensure_serial_number()
{
	auto identification = m_settings->getOrCreateChildWithName("Identification", nullptr);

	// "*" and "#" are delimiters in the ISO 11783-12 messages, so they are dropped when it's reported
	if (identification.getProperty("SerialNumber").toString().removeCharacters("*#").isNotEmpty())
	{
		return true;
	}

	identification.setProperty("SerialNumber", Uuid().toString().toUpperCase(), nullptr);
	return m_settings->createXml()->writeTo(get_settings_file());
}

std::uint32_t Settings::identity_number() const
{
	const auto serialNumber = m_settings->getChildWithName("Identification").getProperty("SerialNumber").toString();
	return static_cast<std::uint32_t>(serialNumber.getHexValue32()) & 0x1FFFFF;
}

std::uint8_t Settings::preferred_address(std::uint64_t name) const
{
	constexpr int DEFAULT_ADDRESS = 0x26;
	constexpr int MAX_ADDRESS = 0xFD;
	const auto identification = m_settings->getChildWithName("Identification");
	const auto claimedAddress = identification.getProperty("ClaimedAddress");
	const auto claimedName = identification.getProperty("ClaimedAddressNAME").toString();

	// A claimed address is the initial one at the next power-up (ISO 11783-5:2019 4.5.1)
	if ((!claimedAddress.isVoid()) &&
	    (static_cast<int>(claimedAddress) >= 0) &&
	    (static_cast<int>(claimedAddress) <= MAX_ADDRESS) &&
	    (static_cast<std::uint64_t>(claimedName.getHexValue64()) == name))
	{
		return static_cast<std::uint8_t>(static_cast<int>(claimedAddress));
	}
	return DEFAULT_ADDRESS;
}

bool Settings::save_claimed_address(int address, const String &name)
{
	// Read again, as the settings may have been saved since the start
	const auto xml = XmlDocument::parse(get_settings_file());

	if (nullptr == xml)
	{
		return false;
	}

	auto settings = ValueTree::fromXml(*xml);
	auto identification = settings.getOrCreateChildWithName("Identification", nullptr);
	identification.setProperty("ClaimedAddress", address, nullptr);
	identification.setProperty("ClaimedAddressNAME", name, nullptr);
	return settings.createXml()->writeTo(get_settings_file());
}

bool Settings::save_window_state(const String &windowState)
{
	const auto xml = XmlDocument::parse(get_settings_file());

	if (nullptr == xml)
	{
		return false;
	}

	auto settings = ValueTree::fromXml(*xml);
	settings.getOrCreateChildWithName("Window", nullptr).setProperty("State", windowState, nullptr);
	return settings.createXml()->writeTo(get_settings_file());
}

int Settings::vt_number() const
{
	return m_vtNumber;
}

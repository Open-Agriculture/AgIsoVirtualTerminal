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
		String lFilePath = (ServerMainComponent::getAppDataDir() + File::getSeparatorString() + "vt_settings.xml");
		File settingsFile = File(lFilePath);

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

bool Settings::ensure_serial_number()
{
	auto identification = m_settings->getOrCreateChildWithName("Identification", nullptr);

	// "*" and "#" are delimiters in the ISO 11783-12 messages, so they are dropped when it's reported
	if (identification.getProperty("SerialNumber").toString().removeCharacters("*#").isNotEmpty())
	{
		return true;
	}

	identification.setProperty("SerialNumber", Uuid().toString().toUpperCase(), nullptr);
	return m_settings->createXml()->writeTo(File(ServerMainComponent::getAppDataDir()).getChildFile("vt_settings.xml"));
}

std::uint32_t Settings::identity_number() const
{
	const auto serialNumber = m_settings->getChildWithName("Identification").getProperty("SerialNumber").toString();
	return static_cast<std::uint32_t>(serialNumber.getHexValue32()) & 0x1FFFFF;
}

int Settings::vt_number() const
{
	return m_vtNumber;
}

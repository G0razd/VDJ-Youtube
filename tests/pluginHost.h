#pragma once

#define NODLLEXPORT
#include "../vdjOnlineSource.h"
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

struct HostString : IVdjString
{
	std::string value;
	void VDJ_API operator=(const char *text) override { value = text; }
};

struct HostTracks : IVdjTracksList
{
	struct Track
	{
		std::string id, title;
	};
	std::vector<Track> tracks;
	void VDJ_API add(const char *uniqueId, const char *title, const char *, const char *, const char *, const char *, const char *, const char *, const char *, float, float, int, int, bool, bool) override
	{
		tracks.push_back({uniqueId, title});
	}
	void VDJ_API finish() override {}
};

struct HostMenu : IVdjContextMenu
{
	std::vector<std::string> entries;
	void VDJ_API add(const char *entry) override { entries.push_back(entry); }
};

class PluginHost
{
public:
	explicit PluginHost(const std::string &dllPath)
	{
		using Factory = HRESULT(VDJ_API *)(const GUID &, const GUID &, void **);
		m_module = LoadLibraryA(dllPath.c_str());
		const auto factory = m_module ? (Factory)GetProcAddress(m_module, "DllGetClassObject") : nullptr;
		if (!factory || factory(CLSID_VdjPlugin8, IID_IVdjPluginOnlineSource, (void **)&plugin) != S_OK)
			throw std::runtime_error("cannot load plugin " + dllPath);
		plugin->OnLoad();
	}

	~PluginHost()
	{
		plugin->Release();
		FreeLibrary(m_module);
	}

	std::vector<std::string> Menu(const std::string &id)
	{
		HostMenu menu;
		plugin->GetContextMenu(id.c_str(), &menu);
		return menu.entries;
	}

	std::string Download(const std::string &id, const std::string &cacheFile, int timeoutSeconds)
	{
		plugin->OnContextMenu(id.c_str(), 0);
		for (int i = 0; i < timeoutSeconds * 20; ++i)
		{
			const auto menu = Menu(id);
			if (menu.size() > 1)
				return menu[1];
			if (GetFileAttributesA(cacheFile.c_str()) != INVALID_FILE_ATTRIBUTES)
				return "saved";
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		}
		return "timed out";
	}

	IVdjPluginOnlineSource *plugin = nullptr;

private:
	HMODULE m_module;
};

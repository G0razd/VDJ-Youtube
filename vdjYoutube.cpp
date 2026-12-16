#include "vdjYoutube.h"
#include <windows.h>
#include <shlwapi.h>
#include <fstream>
#include <sstream>
#include <filesystem>
#include "json.hpp"
#include "resource.h"
#include "ytDlp.h"

#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "user32.lib")

namespace fs = std::filesystem;

using json = nlohmann::json;

HINSTANCE g_hInst = NULL;

namespace
{
	const int OutdatedYtDlpDays = 14;
	const auto YtDlpCheckInterval = std::chrono::minutes(10);
	const auto YtDlpRetryInterval = std::chrono::minutes(1);

	std::wstring ToWide(const std::string &text, UINT codePage)
	{
		const int length = MultiByteToWideChar(codePage, 0, text.data(), (int)text.size(), NULL, 0);
		std::wstring wide(length, L'\0');
		MultiByteToWideChar(codePage, 0, text.data(), (int)text.size(), &wide[0], length);
		return wide;
	}

	std::string PathToUtf8(const std::string &path)
	{
		const std::wstring wide = ToWide(path, CP_ACP);
		const int length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), (int)wide.size(), NULL, 0, NULL, NULL);
		std::string utf8(length, '\0');
		WideCharToMultiByte(CP_UTF8, 0, wide.data(), (int)wide.size(), &utf8[0], length, NULL, NULL);
		return utf8;
	}
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID)
{
	if (reason == DLL_PROCESS_ATTACH)
	{
		g_hInst = hInst;
	}
	return TRUE;
}

HRESULT VDJ_API DllGetClassObject(const GUID &rclsid, const GUID &riid, void **ppObject)
{
	if (memcmp(&riid, &IID_IVdjPluginOnlineSource, sizeof(GUID)) == 0)
	{
		*ppObject = new VdjYoutube();
		return S_OK;
	}

	return CLASS_E_CLASSNOTAVAILABLE;
}

VdjYoutube::VdjYoutube() : m_workerRunning(true)
{
	char path[MAX_PATH];
	if (GetModuleFileNameA(g_hInst, path, MAX_PATH))
	{
		PathRemoveFileSpecA(path);
		m_pluginPath = path;
		m_cachePath = m_pluginPath + "\\Cache";
		CreateDirectoryA(m_cachePath.c_str(), NULL);
	}
	m_workerThread = std::thread(&VdjYoutube::DownloadWorker, this);
}

VdjYoutube::~VdjYoutube()
{
	{
		std::lock_guard<std::mutex> lock(m_queueMutex);
		m_workerRunning = false;
	}
	m_queueCv.notify_all();
	if (m_workerThread.joinable())
		m_workerThread.join();
}

HRESULT VDJ_API VdjYoutube::OnLoad()
{
	return S_OK;
}

HRESULT VDJ_API VdjYoutube::OnGetPluginInfo(TVdjPluginInfo8 *infos)
{
	infos->PluginName = "Youtube";
	infos->Author = "g0razd";
	infos->Description = "YouTube Source with Caching";
	infos->Version = "1.5";
	infos->Flags = 0;

	// Load icon from resource
	infos->Bitmap = (HBITMAP)LoadImageA(g_hInst, MAKEINTRESOURCEA(IDB_ICON1), IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);

	return S_OK;
}

ULONG VDJ_API VdjYoutube::Release()
{
	delete this;
	return 0;
}

HRESULT VDJ_API VdjYoutube::OnSearch(const char *searchString, IVdjTracksList *tracksList)
{
	m_stopSearch = false;
	const CommandResult result = RunYtDlp({"--flat-playlist", "-j", "--no-warnings", std::string("ytsearch20:") + searchString});
	if (result.exitCode != 0)
		Log("Search failed: " + DescribeFailure(result));

	std::istringstream iss(result.output);
	std::string line;

	while (std::getline(iss, line) && !m_stopSearch)
	{
		try
		{
			auto j = json::parse(line);
			std::string id = j.value("id", "");
			std::string title = j.value("title", "Unknown");
			std::string artist = j.value("uploader", "YouTube");
			std::string thumbnail = j.value("thumbnail", "");
			int duration = j.value("duration", 0);

			if (!id.empty())
			{
				const char *streamUrl = nullptr;
				std::string cachePath;
				if (IsCached(id))
				{
					cachePath = GetCacheFilePath(id);
					streamUrl = cachePath.c_str();
				}

				// uniqueId, title, artist, remix, genre, label, comment, coverUrl, streamUrl, length
				tracksList->add(id.c_str(), title.c_str(), artist.c_str(), nullptr, nullptr, nullptr, nullptr, thumbnail.empty() ? nullptr : thumbnail.c_str(), streamUrl, (float)duration);

				// Queue metadata for potential download (source="search")
				SaveMetadata(id, title, artist, duration, "search");
			}
		}
		catch (...)
		{
		}
	}

	return S_OK;
}

HRESULT VDJ_API VdjYoutube::OnSearchCancel()
{
	m_stopSearch = true;
	return S_OK;
}

HRESULT VDJ_API VdjYoutube::GetStreamUrl(const char *uniqueId, IVdjString &url, IVdjString &errorMessage)
{
	if (IsCached(uniqueId))
	{
		std::string path = GetCacheFilePath(uniqueId);
		url = path.c_str();
		return S_OK;
	}

	// Not cached, stream it and queue download
	QueueDownload(uniqueId);

	const CommandResult result = RunYtDlp({"-f", ytdlp::StreamFormat(), "--no-warnings", "-g", ytdlp::VideoUrl(uniqueId)});

	std::string cleanUrl;
	std::istringstream iss(result.output);
	std::string line;
	while (std::getline(iss, line))
	{
		// Trim
		line.erase(0, line.find_first_not_of(" \t\r\n"));
		line.erase(line.find_last_not_of(" \t\r\n") + 1);
		if (line.find("http") == 0)
		{
			cleanUrl = line;
			break;
		}
	}

	if (cleanUrl.empty())
	{
		const std::string reason = "YouTube: " + DescribeFailure(result);
		errorMessage = reason.c_str();
		Log("GetStreamUrl failed for: " + std::string(uniqueId) + " Reason: " + reason);
		return E_FAIL;
	}

	url = cleanUrl.c_str();
	return S_OK;
}

HRESULT VDJ_API VdjYoutube::GetFolderList(IVdjSubfoldersList *subfoldersList)
{
	subfoldersList->add("cached_songs", "History");

	std::string playlistFile = m_pluginPath + "\\playlists.txt";
	std::ifstream file(playlistFile);
	std::string line;

	while (std::getline(file, line))
	{
		size_t delimiter = line.find('|');
		if (delimiter != std::string::npos)
		{
			std::string name = line.substr(0, delimiter);
			std::string url = line.substr(delimiter + 1);
			subfoldersList->add(url.c_str(), name.c_str());
		}
	}
	return S_OK;
}

HRESULT VDJ_API VdjYoutube::GetFolder(const char *folderUniqueId, IVdjTracksList *tracksList)
{
	if (std::string(folderUniqueId) == "cached_songs")
	{
		if (!fs::exists(m_cachePath))
			return S_OK;

		for (const auto &entry : fs::directory_iterator(m_cachePath))
		{
			if (entry.path().extension() == ".json")
			{
				try
				{
					std::ifstream f(entry.path());
					json j = json::parse(f);

					std::string id = j.value("id", "");
					std::string title = j.value("title", "Unknown");
					std::string artist = j.value("artist", "YouTube");
					int duration = j.value("duration", 0);
					std::string source = j.value("source", "search");

					// Only show if it's not from a playlist (unless user wants all)
					// User request: "songs that are in playlists dont need to show up in the cached section"
					if (source == "playlist")
						continue;

					if (!id.empty() && IsCached(id.c_str()))
					{
						std::string cachePath = GetCacheFilePath(id);
						tracksList->add(id.c_str(), title.c_str(), artist.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, cachePath.c_str(), (float)duration);
					}
				}
				catch (...)
				{
				}
			}
		}
		return S_OK;
	}

	// folderUniqueId is the URL
	const CommandResult result = RunYtDlp({"--flat-playlist", "-j", "--no-warnings", folderUniqueId});
	if (result.exitCode != 0)
		Log("Playlist failed: " + DescribeFailure(result));

	std::istringstream iss(result.output);
	std::string line;

	while (std::getline(iss, line))
	{
		try
		{
			auto j = json::parse(line);
			std::string id = j.value("id", "");
			std::string title = j.value("title", "Unknown");
			std::string artist = j.value("uploader", "YouTube");
			std::string thumbnail = j.value("thumbnail", "");
			int duration = j.value("duration", 0);

			if (!id.empty())
			{
				const char *streamUrl = nullptr;
				std::string cachePath;
				if (IsCached(id))
				{
					cachePath = GetCacheFilePath(id);
					streamUrl = cachePath.c_str();
				}
				tracksList->add(id.c_str(), title.c_str(), artist.c_str(), nullptr, nullptr, nullptr, nullptr, thumbnail.empty() ? nullptr : thumbnail.c_str(), streamUrl, (float)duration);
			}
		}
		catch (...)
		{
		}
	}
	return S_OK;
}

HRESULT VDJ_API VdjYoutube::GetContextMenu(const char *uniqueId, IVdjContextMenu *contextMenu)
{
	contextMenu->add("Download Now");

	std::lock_guard<std::mutex> lock(m_queueMutex);
	const auto failure = m_downloadFailures.find(uniqueId);
	if (failure != m_downloadFailures.end())
		contextMenu->add(("Last download failed: " + failure->second).c_str());
	return S_OK;
}

HRESULT VDJ_API VdjYoutube::OnContextMenu(const char *uniqueId, size_t menuIndex)
{
	if (menuIndex == 0)
	{
		QueueDownload(uniqueId);
	}
	return S_OK;
}

HRESULT VDJ_API VdjYoutube::GetFolderContextMenu(const char *folderUniqueId, IVdjContextMenu *contextMenu)
{
	contextMenu->add("Cache Playlist");
	return S_OK;
}

HRESULT VDJ_API VdjYoutube::OnFolderContextMenu(const char *folderUniqueId, size_t menuIndex)
{
	if (menuIndex == 0)
	{
		std::string url = folderUniqueId;
		// Spawn a thread to parse playlist and queue items
		std::thread([this, url]()
					{
            const CommandResult result = RunYtDlp({"--flat-playlist", "-j", "--no-warnings", url});
            std::istringstream iss(result.output);
            std::string line;
            while (std::getline(iss, line)) {
                try {
                    auto j = json::parse(line);
                    std::string id = j.value("id", "");
                    if (!id.empty()) {
                        // Pass source="playlist"
                        QueueDownload(id, j.value("title", ""), j.value("uploader", ""), j.value("duration", 0), "playlist");
                    }
                } catch (...) {}
            } })
			.detach();
	}
	return S_OK;
}

// Private Methods

void VdjYoutube::Log(const std::string &message)
{
	std::ofstream logFile(m_pluginPath + "\\vdj_youtube_debug.log", std::ios::app);
	if (logFile.is_open())
	{
		logFile << message << std::endl;
	}
}

void VdjYoutube::DownloadWorker()
{
	while (m_workerRunning)
	{
		DownloadTask task;
		{
			std::unique_lock<std::mutex> lock(m_queueMutex);
			m_queueCv.wait(lock, [this]
						   { return !m_downloadQueue.empty() || !m_workerRunning; });

			if (!m_workerRunning)
				break;

			task = m_downloadQueue.front();
			m_downloadQueue.pop();
		}

		const std::string failure = IsCached(task.id) ? "" : Download(task);

		std::lock_guard<std::mutex> lock(m_queueMutex);
		m_queuedIds.erase(task.id);
		if (failure.empty())
			m_downloadFailures.erase(task.id);
		else
			m_downloadFailures[task.id] = failure;
	}
}

std::string VdjYoutube::Download(const DownloadTask &task)
{
	if (!task.title.empty())
		SaveMetadata(task.id, task.title, task.artist, task.duration, task.source);

	const std::string finalFile = GetCacheFilePath(task.id);
	const std::string tempFile = m_cachePath + "\\" + task.id + ".download.mp4";
	const bool canMerge = HasFfmpeg();

	std::vector<std::string> arguments = {"-f", ytdlp::DownloadFormat(canMerge), "--no-warnings", "--force-overwrites"};
	if (canMerge)
		arguments.insert(arguments.end(), {"--merge-output-format", "mp4", "--ffmpeg-location", PathToUtf8(m_pluginPath)});
	arguments.insert(arguments.end(), {"-o", PathToUtf8(tempFile), ytdlp::VideoUrl(task.id)});

	Log("Starting download for: " + task.id);
	const CommandResult result = RunYtDlp(arguments);

	std::string failure;
	if (result.exitCode != 0)
		failure = DescribeFailure(result);
	else if (!ytdlp::IsMp4File(tempFile))
		failure = "the downloaded file is not a playable MP4";
	else if (!MoveFileExA(tempFile.c_str(), finalFile.c_str(), MOVEFILE_REPLACE_EXISTING))
		failure = "the file could not be saved to the cache folder";

	if (failure.empty())
	{
		Log("Download saved to: " + finalFile);
		return "";
	}

	RemoveDownloadLeftovers(task.id);
	Log("Download failed: " + task.id + " Reason: " + failure);
	return failure;
}

void VdjYoutube::RemoveDownloadLeftovers(const std::string &id)
{
	const std::string prefix = id + ".download.";
	std::vector<fs::path> leftovers;
	std::error_code error;
	for (const auto &entry : fs::directory_iterator(m_cachePath, error))
	{
		if (entry.path().filename().wstring().rfind(ToWide(prefix, CP_UTF8), 0) == 0)
			leftovers.push_back(entry.path());
	}
	for (const auto &path : leftovers)
		fs::remove(path, error);
}

void VdjYoutube::QueueDownload(const std::string &id, const std::string &title, const std::string &artist, int duration, const std::string &source)
{
	std::lock_guard<std::mutex> lock(m_queueMutex);
	if (m_queuedIds.find(id) == m_queuedIds.end() && !IsCached(id))
	{
		m_queuedIds.insert(id);
		m_downloadQueue.push({id, title, artist, duration, source});
		m_queueCv.notify_one();
	}
}

bool VdjYoutube::IsCached(const std::string &id)
{
	std::string path = GetCacheFilePath(id);
	return PathFileExistsA(path.c_str());
}

std::string VdjYoutube::GetCacheFilePath(const std::string &id)
{
	return m_cachePath + "\\" + id + ".mp4";
}

std::string VdjYoutube::GetYtDlpPath()
{
	std::string bundled = m_pluginPath + "\\yt-dlp.exe";
	if (fs::exists(bundled))
		return bundled;
	return "yt-dlp";
}

VdjYoutube::CommandResult VdjYoutube::RunYtDlp(const std::vector<std::string> &arguments)
{
	std::vector<std::string> allArguments = {"--encoding", "utf-8"};
	allArguments.insert(allArguments.end(), arguments.begin(), arguments.end());

	const int generation = m_ytDlpGeneration;
	const CommandResult result = Execute(ytdlp::CommandLine(PathToUtf8(GetYtDlpPath()), allArguments));
	if (result.exitCode == 0 || !m_workerRunning || !RefreshYtDlp(generation) || !m_workerRunning)
		return result;
	return Execute(ytdlp::CommandLine(PathToUtf8(GetYtDlpPath()), allArguments));
}

bool VdjYoutube::RefreshYtDlp(int failedGeneration)
{
	std::lock_guard<std::mutex> lock(m_ytDlpMutex);
	if (m_ytDlpGeneration != failedGeneration)
		return true;

	const auto now = std::chrono::steady_clock::now();
	if (now < m_nextYtDlpCheck || !fs::exists(m_pluginPath + "\\yt-dlp.exe"))
		return false;
	m_nextYtDlpCheck = now + YtDlpCheckInterval;
	m_ytDlpNote.clear();

	const std::string program = PathToUtf8(GetYtDlpPath());
	const std::string before = Execute(ytdlp::CommandLine(program, {"--version"})).output;
	SYSTEMTIME today;
	GetSystemTime(&today);
	const std::optional<int> age = ytdlp::VersionAgeInDays(before, today.wYear, today.wMonth, today.wDay);
	if (age && *age <= OutdatedYtDlpDays)
		return false;

	Log("Updating yt-dlp, installed version: " + before);
	const CommandResult update = Execute(ytdlp::CommandLine(program, {"-U"}));
	const std::string after = Execute(ytdlp::CommandLine(program, {"--version"})).output;
	if (update.exitCode == 0 && after != before)
	{
		Log("Updated yt-dlp to: " + after);
		++m_ytDlpGeneration;
		return true;
	}

	if (update.exitCode != 0)
	{
		m_nextYtDlpCheck = now + YtDlpRetryInterval;
		m_ytDlpNote = " (yt-dlp.exe is out of date and could not be updated)";
	}
	Log("yt-dlp was not updated: " + update.output);
	return false;
}

std::string VdjYoutube::DescribeFailure(const CommandResult &result)
{
	if (!result.started)
		return "yt-dlp.exe could not be started, check that it is in the plugin folder";

	std::lock_guard<std::mutex> lock(m_ytDlpMutex);
	return ytdlp::FailureReason(result.output) + m_ytDlpNote;
}

VdjYoutube::CommandResult VdjYoutube::Execute(const std::string &commandLine)
{
	CommandResult result;
	static std::mutex inheritableHandles;
	std::unique_lock<std::mutex> handlesLock(inheritableHandles);
	HANDLE hPipeRead, hPipeWrite;
	SECURITY_ATTRIBUTES saAttr = {sizeof(SECURITY_ATTRIBUTES), NULL, TRUE};

	if (!CreatePipe(&hPipeRead, &hPipeWrite, &saAttr, 0))
		return result;
	SetHandleInformation(hPipeRead, HANDLE_FLAG_INHERIT, 0);

	STARTUPINFOW si = {sizeof(STARTUPINFOW)};
	si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
	si.hStdOutput = hPipeWrite;
	si.hStdError = hPipeWrite; // Capture stderr too
	si.wShowWindow = SW_HIDE;

	PROCESS_INFORMATION pi = {0};
	std::wstring wideCommandLine = ToWide(commandLine, CP_UTF8);

	result.started = CreateProcessW(NULL, &wideCommandLine[0], NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi) != FALSE;
	CloseHandle(hPipeWrite);
	handlesLock.unlock();
	if (result.started)
	{
		char buffer[4096];
		DWORD bytesRead;
		while (ReadFile(hPipeRead, buffer, sizeof(buffer), &bytesRead, NULL) && bytesRead > 0)
			result.output.append(buffer, bytesRead);

		WaitForSingleObject(pi.hProcess, INFINITE);
		GetExitCodeProcess(pi.hProcess, &result.exitCode);
		CloseHandle(pi.hProcess);
		CloseHandle(pi.hThread);
	}
	CloseHandle(hPipeRead);
	return result;
}

void VdjYoutube::SaveMetadata(const std::string &id, const std::string &title, const std::string &artist, int duration, const std::string &source)
{
	if (id.empty())
		return;

	std::string path = m_cachePath + "\\" + id + ".json";
	// We overwrite if it exists to update the source if needed, or just check if we want to preserve "search" over "playlist"
	// For now, let's just write it.

	json j;
	if (fs::exists(path))
	{
		try
		{
			std::ifstream f(path);
			j = json::parse(f);
		}
		catch (...)
		{
		}
	}

	j["id"] = id;
	if (!title.empty())
		j["title"] = title;
	if (!artist.empty())
		j["artist"] = artist;
	if (duration > 0)
		j["duration"] = duration;
	if (!source.empty())
		j["source"] = source;

	std::ofstream file(path);
	file << j.dump(4);
}

bool VdjYoutube::HasFfmpeg()
{
	return fs::exists(m_pluginPath + "\\ffmpeg.exe");
}

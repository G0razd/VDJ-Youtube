#include "check.h"
#include "pluginHost.h"
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace
{
	fs::path InstallPlugin(const char *name, const char *dll, const char *fakeYtDlp, const char *version)
	{
		const fs::path folder = fs::current_path() / name;
		fs::remove_all(folder);
		fs::create_directories(folder);
		fs::copy_file(dll, folder / "Youtube.dll");
		if (fakeYtDlp)
			fs::copy_file(fakeYtDlp, folder / "yt-dlp.exe");
		std::ofstream(folder / "version.txt") << version;
		return folder;
	}

	size_t FilesInCache(const fs::path &folder, const std::string &prefix)
	{
		size_t count = 0;
		for (const auto &entry : fs::directory_iterator(folder / "Cache"))
			count += entry.path().filename().string().rfind(prefix, 0) == 0;
		return count;
	}

	std::string VersionFromDaysAgo(int days)
	{
		const std::time_t date = std::time(nullptr) - days * 86400;
		char version[16];
		std::strftime(version, sizeof(version), "%Y.%m.%d", std::gmtime(&date));
		return version;
	}

	bool LoadsWithinTwoSeconds(PluginHost &host, const char *id)
	{
		HostString url, error;
		const auto start = std::chrono::steady_clock::now();
		host.plugin->GetStreamUrl(id, url, error);
		return std::chrono::steady_clock::now() - start < std::chrono::seconds(2);
	}

	std::string Download(PluginHost &host, const fs::path &folder, const std::string &id)
	{
		return host.Download(id, (folder / "Cache" / (id + ".mp4")).string(), 20);
	}
}

int main(int, char **argv)
{
	const char *dll = argv[1];
	const char *fakeYtDlp = argv[2];

	{
		const fs::path folder = InstallPlugin("current yt-dlp", dll, fakeYtDlp, "2099.01.01");
		PluginHost host((folder / "Youtube.dll").string());

		CheckEqual("a good video is saved", Download(host, folder, "-dashFirst"), "saved");
		CheckEqual("a broken download says why", Download(host, folder, "interrupted"), "Last download failed: [youtube] interrupted: connection lost");
		CheckEqual("a broken download leaves no file", FilesInCache(folder, "interrupted"), 0u);
		CheckEqual("a web page is not kept as a song", Download(host, folder, "webpage"), "Last download failed: the downloaded file is not a playable MP4");
		CheckEqual("a web page leaves no file", FilesInCache(folder, "webpage"), 0u);

		HostTracks found;
		host.plugin->OnSearch("Dvo\xC5\x99\xC3\xA1k", &found);
		CheckEqual("a search lists the song", found.tracks.size(), 1u);
		CheckEqual("a search keeps its accents", found.tracks.empty() ? "" : found.tracks[0].title, "Humoresque");
		CheckEqual("a search result fails to download once", Download(host, folder, "interruptedOnce"), "Last download failed: [youtube] interruptedOnce: connection lost");
		host.plugin->OnContextMenu("interruptedOnce", 0);
		for (int i = 0; i < 400 && FilesInCache(folder, "interruptedOnce.mp4") == 0; ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		HostTracks history;
		host.plugin->GetFolder("cached_songs", &history);
		CheckEqual("a song saved on the second try is in History", history.tracks.size() == 1 && history.tracks[0].title == "Humoresque", true);

		CheckEqual("without ffmpeg no merge is asked for", Download(host, folder, "merged"), "Last download failed: [youtube] merged: asked for a single file");

		HostString url, error;
		CheckEqual("an unavailable video is refused", host.plugin->GetStreamUrl("unavailable", url, error) == S_OK, false);
		CheckEqual("an unavailable video says why", error.value, "YouTube: [youtube] unavailable: This video is unavailable");
	}
	{
		const fs::path folder = InstallPlugin("slow download", dll, fakeYtDlp, "2099.01.01");
		std::ofstream(folder / "ffmpeg.exe") << "present";
		PluginHost host((folder / "Youtube.dll").string());

		CheckEqual("with ffmpeg a merge is asked for", Download(host, folder, "merged"), "saved");
		CheckEqual("a song streams before its download ends", LoadsWithinTwoSeconds(host, "slowSong"), true);
		CheckEqual("a failed load does not wait for a running download", LoadsWithinTwoSeconds(host, "unavailable"), true);
	}
	{
		const fs::path folder = InstallPlugin("old yt-dlp updates", dll, fakeYtDlp, VersionFromDaysAgo(15).c_str());
		std::ofstream(folder / "update.txt") << "yes";
		PluginHost host((folder / "Youtube.dll").string());

		HostString url, error;
		CheckEqual("an old yt-dlp is updated and the song loads", host.plugin->GetStreamUrl("needsUpdate", url, error) == S_OK, true);
		CheckEqual("the stream comes from the updated yt-dlp", url.value, "https://example.test/needsUpdate");
	}
	{
		const fs::path folder = InstallPlugin("old yt-dlp stuck", dll, fakeYtDlp, "2025.12.08");
		PluginHost host((folder / "Youtube.dll").string());

		CheckEqual("an old yt-dlp that cannot update is named", Download(host, folder, "needsUpdate"), "Last download failed: [youtube] needsUpdate: Requested format is not available (yt-dlp.exe is out of date and could not be updated)");

		std::ofstream(folder / "version.txt") << "2099.01.01";
		host.plugin->OnContextMenu("needsUpdate", 0);
		for (int i = 0; i < 400 && FilesInCache(folder, "needsUpdate.mp4") == 0; ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		CheckEqual("a failed download can be tried again", FilesInCache(folder, "needsUpdate.mp4"), 1u);
	}

	return failedChecks == 0 ? 0 : 1;
}

#include "check.h"
#include "pluginHost.h"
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

		HostString url, error;
		CheckEqual("an unavailable video is refused", host.plugin->GetStreamUrl("unavailable", url, error) == S_OK, false);
		CheckEqual("an unavailable video says why", error.value, "YouTube: [youtube] unavailable: This video is unavailable");
	}
	{
		const fs::path folder = InstallPlugin("old yt-dlp updates", dll, fakeYtDlp, "2025.12.08");
		std::ofstream(folder / "update.txt") << "yes";
		PluginHost host((folder / "Youtube.dll").string());

		HostString url, error;
		CheckEqual("an old yt-dlp is updated and the song loads", host.plugin->GetStreamUrl("needsUpdate", url, error) == S_OK, true);
		CheckEqual("the stream comes from the updated yt-dlp", url.value, "https://example.test/needsUpdate");
	}
	{
		const fs::path folder = InstallPlugin("old yt-dlp stuck", dll, fakeYtDlp, "2025.12.08");
		PluginHost host((folder / "Youtube.dll").string());

		CheckEqual("an old yt-dlp that cannot update is named", Download(host, folder, "needsUpdate"), "Last download failed: [youtube] needsUpdate: Requested format is not available (yt-dlp.exe is outdated and could not update itself, replace it in the plugin folder)");

		std::ofstream(folder / "version.txt") << "2099.01.01";
		host.plugin->OnContextMenu("needsUpdate", 0);
		for (int i = 0; i < 400 && FilesInCache(folder, "needsUpdate.mp4") == 0; ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		CheckEqual("a failed download can be tried again", FilesInCache(folder, "needsUpdate.mp4"), 1u);
	}

	return failedChecks == 0 ? 0 : 1;
}

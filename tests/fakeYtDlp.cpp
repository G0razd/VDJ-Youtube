#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{
	int Fail(const std::string &reason)
	{
		std::cerr << "ERROR: [youtube] " << reason << std::endl;
		return 1;
	}

	std::string ReadVersion(const fs::path &folder)
	{
		std::string version;
		std::getline(std::ifstream(folder / "version.txt"), version);
		return version;
	}
}

int main(int argc, char **argv)
{
	wchar_t self[MAX_PATH];
	GetModuleFileNameW(NULL, self, MAX_PATH);
	const fs::path folder = fs::path(self).parent_path();
	const std::vector<std::string> arguments(argv + 1, argv + argc);

	if (arguments[0] == "--version")
	{
		std::cout << ReadVersion(folder) << std::endl;
		return 0;
	}
	if (arguments[0] == "-U")
	{
		if (!fs::exists(folder / "update.txt"))
			return Fail("Unable to update");
		std::ofstream(folder / "version.txt") << "2099.01.01";
		return 0;
	}

	if (arguments[0] != "--encoding" || arguments[1] != "utf-8")
		return Fail("output would not be UTF-8");

	const std::string target = arguments.back();
	if (target.rfind("ytsearch20:", 0) == 0)
	{
		const bool sentAsUnicode = std::wstring(GetCommandLineW()).find(L"Dvo\u0159\u00e1k") != std::wstring::npos;
		std::cout << "{\"id\": \"interruptedOnce\", \"title\": \"" << (sentAsUnicode ? "Humoresque" : "garbled search") << "\", \"duration\": 180}" << std::endl;
		return 0;
	}
	const std::string videoId = target.substr(target.find("v=") + 2);
	if (videoId == "needsUpdate" && ReadVersion(folder) != "2099.01.01")
		return Fail("needsUpdate: Requested format is not available");

	std::string output, format, ffmpegFolder;
	for (size_t i = 0; i + 1 < arguments.size(); ++i)
	{
		if (arguments[i] == "-o")
			output = arguments[i + 1];
		if (arguments[i] == "--ffmpeg-location")
			ffmpegFolder = arguments[i + 1];
		if (arguments[i] == "-f")
			format = arguments[i + 1];
	}

	if (output.empty())
	{
		if (videoId == "unavailable")
			return Fail("unavailable: This video is unavailable");
		std::cout << "https://example.test/" << videoId << std::endl;
		return 0;
	}

	std::ofstream file(output, std::ios::binary);
	if (videoId.rfind("slow", 0) == 0)
		Sleep(5000);
	if (videoId == "interruptedOnce" && !fs::exists(folder / "interrupted.txt"))
	{
		std::ofstream(folder / "interrupted.txt") << "yes";
		return Fail("interruptedOnce: connection lost");
	}
	if (videoId == "merged" && format.find('+') == std::string::npos)
		return Fail("merged: asked for a single file");
	if (videoId == "merged" && !fs::exists(fs::path(ffmpegFolder) / "ffmpeg.exe"))
		return Fail("merged: ffmpeg not found");
	if (videoId == "interrupted")
	{
		file.write("\0\0\0\x18" "ftypmp42", 12);
		std::ofstream(output + ".part") << "half";
		return Fail("interrupted: connection lost");
	}
	if (videoId == "webpage")
		file << "<html>not a video</html>";
	else
		file.write("\0\0\0\x18" "ftypmp42", 12);
	return 0;
}

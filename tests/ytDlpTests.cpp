#include "../ytDlp.h"
#include "check.h"
#include <fstream>

int main()
{
	CheckEqual("an id starting with a dash is sent as a URL", ytdlp::VideoUrl("-Ea_1vStswA"), "https://www.youtube.com/watch?v=-Ea_1vStswA");

	CheckEqual("quotes in a search stay inside the argument", ytdlp::QuoteArgument("say \"hi\""), "\"say \\\"hi\\\"\"");
	CheckEqual("a trailing backslash does not escape the closing quote", ytdlp::QuoteArgument("C:\\music\\"), "\"C:\\music\\\\\"");
	CheckEqual("program and arguments are quoted separately", ytdlp::CommandLine("C:\\a b\\yt-dlp.exe", {"-g", "x y"}), "\"C:\\a b\\yt-dlp.exe\" \"-g\" \"x y\"");

	CheckEqual("streaming falls back to audio", ytdlp::StreamFormat(), "22/18/best[ext=mp4][vcodec!=none][acodec!=none]/bestaudio[ext=m4a]");
	CheckEqual("without ffmpeg nothing needs merging", ytdlp::DownloadFormat(false).find('+') == std::string::npos, true);
	CheckEqual("with ffmpeg video and audio are merged", ytdlp::DownloadFormat(true).rfind("bestvideo[height<=1080][vcodec^=avc1]+bestaudio[ext=m4a]/", 0), 0u);

	CheckEqual("the last error line is the reason", ytdlp::FailureReason("WARNING: old\r\nERROR: [youtube] a: first\r\nERROR: [youtube] b: This video is unavailable\r\n"), "[youtube] b: This video is unavailable");
	CheckEqual("output without an error line", ytdlp::FailureReason("[youtube] a: Downloading webpage"), "yt-dlp stopped without an error message");

	CheckEqual("age across a year boundary", ytdlp::VersionAgeInDays("2025.12.08\r\n", 2026, 12, 16).value_or(-1), 373);
	CheckEqual("age across a leap day", ytdlp::VersionAgeInDays("2028.02.28", 2028, 3, 1).value_or(-1), 2);
	CheckEqual("a nightly build counts by its date", ytdlp::VersionAgeInDays("2026.12.10.232815", 2026, 12, 16).value_or(-1), 6);
	CheckEqual("an unreadable version has no age", ytdlp::VersionAgeInDays("ERROR", 2026, 12, 16).has_value(), false);
	CheckEqual("a version ahead of the clock is not unreadable", ytdlp::VersionAgeInDays("2026.12.17", 2026, 12, 16).has_value(), true);

	std::ofstream("good.mp4", std::ios::binary).write("\0\0\0\x18" "ftypmp42", 12);
	std::ofstream("bad.mp4", std::ios::binary) << "<html>not a video</html>";
	std::ofstream("empty.mp4", std::ios::binary);
	CheckEqual("an MP4 header is accepted", ytdlp::IsMp4File("good.mp4"), true);
	CheckEqual("a web page saved as mp4 is refused", ytdlp::IsMp4File("bad.mp4"), false);
	CheckEqual("an empty file is refused", ytdlp::IsMp4File("empty.mp4"), false);
	CheckEqual("a missing file is refused", ytdlp::IsMp4File("missing.mp4"), false);

	return failedChecks == 0 ? 0 : 1;
}

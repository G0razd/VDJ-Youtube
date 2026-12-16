#include "ytDlp.h"
#include <cstring>
#include <fstream>
#include <sstream>

namespace
{
	long DaysFromCivil(int year, int month, int day)
	{
		year -= month <= 2;
		const long era = (year >= 0 ? year : year - 399) / 400;
		const long yearOfEra = year - era * 400;
		const long dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
		const long dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
		return era * 146097 + dayOfEra - 719468;
	}
}

namespace ytdlp
{
	std::string VideoUrl(const std::string &videoId)
	{
		return "https://www.youtube.com/watch?v=" + videoId;
	}

	std::string QuoteArgument(const std::string &argument)
	{
		std::string quoted = "\"";
		size_t backslashes = 0;
		for (char c : argument)
		{
			if (c == '\\')
			{
				++backslashes;
				continue;
			}
			quoted.append(c == '"' ? backslashes * 2 + 1 : backslashes, '\\');
			backslashes = 0;
			quoted += c;
		}
		quoted.append(backslashes * 2, '\\');
		return quoted + "\"";
	}

	std::string CommandLine(const std::string &program, const std::vector<std::string> &arguments)
	{
		std::string line = QuoteArgument(program);
		for (const auto &argument : arguments)
			line += " " + QuoteArgument(argument);
		return line;
	}

	std::string StreamFormat()
	{
		return "22/18/best[ext=mp4][vcodec!=none][acodec!=none]/bestaudio[ext=m4a]";
	}

	std::string DownloadFormat(bool canMerge)
	{
		if (canMerge)
			return "bestvideo[height<=1080][vcodec^=avc1]+bestaudio[ext=m4a]/" + StreamFormat();
		return StreamFormat();
	}

	std::string FailureReason(const std::string &output)
	{
		std::istringstream lines(output);
		std::string line;
		std::string reason;
		while (std::getline(lines, line))
		{
			const size_t error = line.find("ERROR: ");
			if (error != std::string::npos)
				reason = line.substr(error + std::strlen("ERROR: "));
		}
		while (!reason.empty() && (reason.back() == '\r' || reason.back() == ' '))
			reason.pop_back();
		return reason.empty() ? "yt-dlp stopped without an error message" : reason;
	}

	std::optional<int> VersionAgeInDays(const std::string &version, int year, int month, int day)
	{
		int versionYear, versionMonth, versionDay;
		char dot;
		std::istringstream parts(version);
		if (!(parts >> versionYear >> dot >> versionMonth >> dot >> versionDay))
			return std::nullopt;
		return static_cast<int>(DaysFromCivil(year, month, day) - DaysFromCivil(versionYear, versionMonth, versionDay));
	}

	bool IsMp4File(const std::string &path)
	{
		std::ifstream file(path, std::ios::binary);
		char header[8];
		return file.read(header, sizeof(header)) && std::memcmp(header + 4, "ftyp", 4) == 0;
	}
}

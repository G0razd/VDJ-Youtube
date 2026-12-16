#pragma once

#include <optional>
#include <string>
#include <vector>

namespace ytdlp
{
	std::string VideoUrl(const std::string &videoId);
	std::string QuoteArgument(const std::string &argument);
	std::string CommandLine(const std::string &program, const std::vector<std::string> &arguments);

	std::string StreamFormat();
	std::string DownloadFormat(bool canMerge);

	std::string FailureReason(const std::string &output);
	std::optional<int> VersionAgeInDays(const std::string &version, int year, int month, int day);
	bool IsMp4File(const std::string &path);
}

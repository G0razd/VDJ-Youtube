#include "pluginHost.h"
#include <iostream>

int main(int argc, char **argv)
{
	if (argc != 4)
	{
		std::cerr << "usage: pluginProbe <full path of Youtube.dll> search|stream|download <text or video id>\n";
		return 2;
	}
	const std::string dll = argv[1], action = argv[2], subject = argv[3];
	PluginHost host(dll);

	if (action == "search")
	{
		HostTracks list;
		host.plugin->OnSearch(subject.c_str(), &list);
		for (const auto &track : list.tracks)
			std::cout << track.id << " " << track.title << "\n";
		return list.tracks.empty() ? 1 : 0;
	}
	if (action == "stream")
	{
		HostString url, error;
		const bool loaded = host.plugin->GetStreamUrl(subject.c_str(), url, error) == S_OK;
		std::cout << (loaded ? url.value : error.value) << "\n";
		return loaded ? 0 : 1;
	}

	const std::string cacheFile = dll.substr(0, dll.find_last_of("\\/")) + "\\Cache\\" + subject + ".mp4";
	const std::string outcome = host.Download(subject, cacheFile, 300);
	std::cout << outcome << "\n";
	return outcome == "saved" ? 0 : 1;
}

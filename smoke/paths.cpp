#include <boost/filesystem.hpp>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
int main()
{
	for(const char *p : {".", "", "./config", "config", "VCMI:", "VCMI:config", "VCMI:/config", "/VCMI/config", "Data/../config"})
	{
		struct stat st; errno = 0; int r = stat(p, &st);
		boost::system::error_code ec; bool d = boost::filesystem::is_directory(p, ec);
		std::printf("%-16s stat=%d errno=%-3d isdir=%d ec=%d (%s)\n", (std::string("\"") + p + "\"").c_str(), r, errno, d, ec.value(), ec.message().c_str());
	}
	std::printf("cwd/\"config\" = %s\n", (boost::filesystem::current_path() / "config").string().c_str());
	return 0;
}

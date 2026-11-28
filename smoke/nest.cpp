#include <boost/filesystem.hpp>
#include <cerrno>
#include <cstdio>
#include <stdexcept>
#include <thread>
#include <sys/stat.h>
int main(int argc, char **)
{
	if(argc > 5) { std::thread t([]{}); t.join(); }
	struct stat st; errno = 0; int r = stat("data", &st);
	std::printf("stat(\"data\") = %d errno = %d (ENOENT=%d)\n", r, errno, ENOENT);
	try { std::printf("exists(data) = %d\n", (int)boost::filesystem::exists("data")); }
	catch(const std::exception &e) { std::printf("exists threw: %s\n", e.what()); }
	try {
		try { throw std::runtime_error("inner"); }
		catch(const std::exception &e) { throw std::logic_error(std::string("outer from ") + e.what()); }
	} catch(const std::exception &e) { std::printf("nested ok: %s\n", e.what()); }
	return 0;
}

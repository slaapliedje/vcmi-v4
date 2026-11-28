#include <boost/filesystem.hpp>
#include <cstdio>
int main(int argc, char **argv)
{
	for(int i = 1; i < argc; ++i)
	{
		try { boost::filesystem::current_path(argv[i]); std::printf("cd %s ok -> %s\n", argv[i], boost::filesystem::current_path().string().c_str()); }
		catch(const std::exception &e) { std::printf("cd %s threw: %s\n", argv[i], e.what()); }
	}
	return 0;
}

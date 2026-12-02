// threadseek FILE [nothread]: the start of VCMI on the Apollo V4 in miniature. A std::thread reads
// std::cin (VCMI's console handler) while the main thread reads a Heroes III .lod index through
// std::ifstream (seekg/tellg/read per field, as CFileInputStream does). Prints progress; on
// ApolloOS VCMI hangs in this phase.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

static double now()
{
	using namespace std::chrono;
	return duration<double>(steady_clock::now().time_since_epoch()).count();
}

int main(int argc, char ** argv)
{
	if(argc < 2)
	{
		std::printf("usage: threadseek FILE [nothread]\n");
		return 20;
	}
	std::thread console;
	if(argc < 3 || std::strcmp(argv[2], "nothread"))
	{
		console = std::thread([] {
			std::string line;
			while(std::getline(std::cin, line))
				std::printf("console: %s\n", line.c_str());
			std::printf("console: end of input\n");
			std::fflush(stdout);
		});
	}
	std::ifstream f(argv[1], std::ios::binary);
	if(!f)
	{
		std::printf("cannot open %s\n", argv[1]);
		return 20;
	}
	auto tell = [&] { return static_cast<long>(f.tellg()); };
	unsigned char b[16];
	f.seekg(8);
	f.read(reinterpret_cast<char *>(b), 4);
	unsigned total = b[0] | b[1] << 8 | b[2] << 16 | unsigned(b[3]) << 24;
	std::printf("%s: %u entries\n", argv[1], total);
	std::fflush(stdout);
	f.seekg(0x5c);
	double t0 = now();
	for(unsigned i = 0; i < total; i++)
	{
		tell();
		f.read(reinterpret_cast<char *>(b), 16); // name
		for(int field = 0; field < 4; field++)
		{
			long p = tell();
			if(field == 2)
				f.seekg(4, std::ios::cur); // unused
			tell();
			f.read(reinterpret_cast<char *>(b), 4);
			(void)p;
		}
		if(!f)
		{
			std::printf("read failed at entry %u\n", i);
			return 10;
		}
		if((i + 1) % 500 == 0)
		{
			std::printf("%5u entries %.2f s\n", i + 1, now() - t0);
			std::fflush(stdout);
		}
	}
	std::printf("done: %u entries in %.2f s\n", total, now() - t0);
	std::fflush(stdout);
	if(console.joinable())
		console.detach();
	return 0;
}

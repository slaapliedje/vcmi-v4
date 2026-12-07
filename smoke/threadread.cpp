// threadread FILE1 FILE2 [nothread]: two threads reading files at the same time, as VCMI's music
// player does when a track ends (the poller thread reads the rest of the track while the main thread
// opens the track again). A std::thread reads FILE1 in 64 KB pieces, over and over; the main thread
// opens FILE2 with std::ifstream, reads 4 KB, seeks, and closes it, 200 times. Prints progress.
// With "nothread" the main thread's part runs alone. ASCII only.
#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>
#include <vector>

static std::atomic<bool> done{false};
static std::atomic<long> threadReads{0};

int main(int argc, char ** argv)
{
	if(argc < 3)
	{
		std::printf("usage: threadread FILE1 FILE2 [nothread]\n");
		return 5;
	}
	const bool withThread = !(argc > 3 && std::strcmp(argv[3], "nothread") == 0);
	std::thread reader;
	if(withThread)
		reader = std::thread([&]() {
			std::vector<char> buf(65536);
			while(!done)
			{
				std::ifstream f(argv[1], std::ios::binary);
				while(!done && f.read(buf.data(), buf.size()))
					threadReads++;
			}
		});
	std::vector<char> buf(4096);
	for(int i = 0; i < 200; i++)
	{
		std::ifstream f(argv[2], std::ios::binary);
		f.read(buf.data(), buf.size());
		f.seekg((i * 7919L) % 100000, std::ios::beg);
		f.read(buf.data(), buf.size());
		if(i % 20 == 0)
		{
			std::printf("main: %d opens, thread: %ld reads\n", i, threadReads.load());
			std::fflush(stdout);
		}
	}
	done = true;
	if(reader.joinable())
		reader.join();
	std::printf("finished: thread %ld reads\n", threadReads.load());
	return 0;
}

// Allocation patterns like VCMI's: many small blocks of mixed lifetime, strings, maps, growth.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>
using Clock = std::chrono::steady_clock;
static unsigned rng = 12345;
static unsigned rnd() { rng = rng * 1103515245 + 12345; return rng >> 8; }
static double ms(Clock::time_point a) { return std::chrono::duration<double, std::milli>(Clock::now() - a).count(); }

static void churn(int rounds)
{
	std::vector<void *> live(4096, nullptr);
	for (int i = 0; i < rounds; i++) {
		unsigned k = rnd() % live.size();
		std::free(live[k]);
		unsigned r = rnd() % 100;
		size_t sz = r < 70 ? 8 + rnd() % 56 : r < 95 ? 64 + rnd() % 448 : 512 + rnd() % 8192;
		live[k] = std::malloc(sz);
		std::memset(live[k], 1, 8);
	}
	for (void * p : live) std::free(p);
}

int main(int argc, char ** argv)
{
	int scale = argc > 1 ? std::atoi(argv[1]) : 1;
	auto t = Clock::now();
	churn(400000 * scale);
	std::printf("churn          %8.1f ms\n", ms(t));

	t = Clock::now();
	for (int j = 0; j < 20 * scale; j++) {
		std::map<std::string, std::string> m;
		for (int i = 0; i < 5000; i++)
			m["key.core.something." + std::to_string(rnd())] = std::string("value number ") + std::to_string(i);
	}
	std::printf("map<string>    %8.1f ms\n", ms(t));

	t = Clock::now();
	for (int j = 0; j < 200 * scale; j++) {
		std::vector<int> v;
		for (int i = 0; i < 20000; i++) v.push_back(i);
		char * s = nullptr; size_t n = 0;
		for (int i = 0; i < 300; i++) { n += 37; s = (char *)std::realloc(s, n); s[n - 1] = 0; }
		std::free(s);
	}
	std::printf("growth         %8.1f ms\n", ms(t));

	t = Clock::now();
	std::thread a([&] { churn(150000 * scale); }), b([&] { churn(150000 * scale); });
	churn(150000 * scale);
	a.join(); b.join();
	std::printf("3 threads      %8.1f ms\n", ms(t));
	return 0;
}

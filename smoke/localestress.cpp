#include <cstdio>
#include <locale>
#include <sstream>
#include <thread>
#include <vector>
static void work(int n) { for (int i = 0; i < n; i++) { std::ostringstream s; s << i; std::locale l = s.getloc(); } }
int main(int argc, char ** argv)
{
	int n = argc > 1 ? atoi(argv[1]) : 20000;
	std::vector<std::thread> t;
	for (int i = 0; i < 4; i++) t.emplace_back(work, n);
	for (auto & x : t) x.join();
	std::puts("stress done");
	return 0;
}
